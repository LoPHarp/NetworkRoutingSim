#include "sim.h"

#include <algorithm>
#include <cmath>

namespace net {

int Flow::payload(int seq) const
{
    const int room = mtu - HeaderBytes;
    return seq == total ? message - (total - 1) * room : room;
}

static bool routing(const Packet &p) { return p.kind == Kind::Lsa || p.kind == Kind::Rip; }
static bool probing(const Packet &p)
{
    return p.kind == Kind::Echo || p.kind == Kind::EchoReply || p.kind == Kind::TimeExceeded;
}

Sim::Sim(unsigned seed) : rng_(seed) {}

LinkState Sim::truth(const Link &l, int cost)
{
    return {lsaSeq_[l.id], net.usable(l), cost, true};
}

void Sim::reset()
{
    flying.clear(); flows.clear(); events.clear(); queue_.clear(); busy_.clear();
    db_.clear(); cache_.clear(); lsaSeq_.clear(); advertised_.clear();
    linkBytes.clear(); linkLoad.clear(); busyTime_.clear();
    queuedTotal_ = lsaInAir_ = 0;
    flooding_ = false;
    sample_ = {};
    now = 0;
    loadClock_ = 0;
    routingBytes = 0;
    lastChange = 0;
    probes_.clear();
    int top = 0;
    for (const auto &l : net.links) top = std::max(top, l.id);
    for (const auto &l : net.links) { lsaSeq_[l.id] = 1; advertised_[l.id] = l.weight; }
    for (const auto &n : net.nodes) {
        auto &db = db_[n.id];
        db.assign(top + 1, {});
        for (const auto &l : net.links) db[l.id] = truth(l, l.weight);
    }
    ripInit(true);
}

void Sim::relearn()
{
    lastChange = now;
    if (protocol_ == Protocol::Rip) {
        ripInit(false);
        flooding_ = true;
        return;
    }
    for (auto &[id, db] : db_) std::fill(db.begin(), db.end(), LinkState{});
    cache_.clear();
    flooding_ = true;
    for (const auto &l : net.links) announce(l.id);
}

const std::vector<LinkState> &Sim::database(int node) const
{
    static const std::vector<LinkState> empty;
    const Node *n = net.node(node);
    if (n && n->host())   // a computer only knows its gateway, which knows the rest
        if (const int g = net.gateway(node)) node = g;
    auto it = db_.find(node);
    return it == db_.end() ? empty : it->second;
}

const Routes &Sim::routes(int node)
{
    auto it = cache_.find(node);
    if (it == cache_.end())
        it = cache_.emplace(node, dijkstra(net, database(node), node, metric)).first;
    return it->second;
}

void Sim::setMetric(Metric m)
{
    if (m == metric) return;
    metric = m;
    cache_.clear();
    if (m != Metric::Load)
        for (const auto &l : net.links)
            if (advertised_[l.id] != l.weight) { advertised_[l.id] = l.weight; announce(l.id); }
}

// Both ends of a cable notice the change and tell the rest of the network.
void Sim::announce(int linkId)
{
    const Link *l = net.link(linkId);
    if (!l) return;
    ++lsaSeq_[linkId];
    const LinkState s = truth(*l, advertised_[linkId]);
    flooding_ = true;
    if (protocol_ == Protocol::Rip) {   // both ends notice and fix their own tables
        lastChange = now;
        for (int end : {l->a, l->b}) {
            if (!net.node(end)->up) continue;
            bool changed = false;
            for (auto &[dst, e] : rip_[end])
                if (e.via == l->other(end) && !net.usable(*l) && e.hops < RipInfinity) {
                    e.hops = RipInfinity;
                    changed = true;
                }
            ripConnected(end);
            if (changed || net.usable(*l)) ripChanged(end);
        }
        return;
    }
    for (int end : {l->a, l->b})
        if (net.node(end)->up) learn(end, linkId, s, 0);
}

void Sim::learn(int nodeId, int linkId, const LinkState &s, int except)
{
    auto &db = db_[nodeId];
    if (linkId >= int(db.size())) db.resize(linkId + 1);
    if (db[linkId].known && db[linkId].seq >= s.seq) return;
    db[linkId] = s;
    cache_.clear();
    lastChange = now;
    for (int id : net.linksOf(nodeId)) {
        const Link *l = net.link(id);
        const int to = l->other(nodeId);
        if (to == except || !net.usable(*l) || net.node(to)->host()) continue;
        Packet p;
        p.kind = Kind::Lsa;
        p.bytes = LsaBytes;
        p.src = nodeId;
        p.dst = to;
        p.state = s;
        p.about = linkId;
        p.born = now;
        enqueue(p, nodeId, to, now);
    }
}

bool Sim::enqueue(Packet p, int from, int to, double at)
{
    Link *l = net.between(from, to);
    if (!l || !net.usable(*l)) { drop(p, Drop::Down, at); return false; }
    const std::pair<int, int> key{l->id, (l->half || from == l->a) ? 0 : 1};
    auto &q = queue_[key];
    p.from = from;
    p.to = to;
    p.link = l->id;
    p.ready = at;
    if (!p.uid) p.uid = nextUid_++;
    if (routing(p)) {
        ++lsaInAir_;
        q.push_front(p);   // routing messages go first and are never refused
    } else {
        if (int(q.size()) >= QueueLimit) { drop(p, Drop::Queue, at); return false; }
        q.push_back(p);
    }
    ++queuedTotal_;
    return true;
}

void Sim::transmit()
{
    for (auto &[key, q] : queue_) {
        while (!q.empty()) {
            const double start = std::max(busy_[key], q.front().ready);
            if (start > now) break;
            Packet p = q.front();
            q.pop_front();
            --queuedTotal_;
            const Link *l = net.link(p.link);
            if (!l || !net.usable(*l)) {
                if (routing(p)) --lsaInAir_;
                drop(p, Drop::Down, start);
                continue;
            }
            const double tx = p.bytes / BytesPerMs;
            busy_[key] = start + tx;
            busyTime_[l->id] += tx / (l->half ? 1.0 : 2.0);
            linkBytes[l->id] += p.bytes;
            if (routing(p)) routingBytes += p.bytes;
            const int useful = p.kind == Kind::Data ? p.bytes - HeaderBytes : 0;
            sample_.payload += useful;
            sample_.service += p.bytes - useful;
            p.depart = start;
            p.arrive = start + tx + l->weight * PropagationMsPerWeight;
            // routing messages are protected, everything else can be hit by noise
            p.lostAt = (!routing(p) && int(rng_() % 100) < errorPercent)
                           ? 0.25 + double(rng_() % 50) / 100.0 : -1;
            flying.push_back(p);
        }
    }
}

Flow *Sim::flow(int id)
{
    for (auto &f : flows)
        if (f.id == id) return &f;
    return nullptr;
}

void Sim::drop(const Packet &p, Drop why, double time)
{
    if (routing(p)) return;
    ++sample_.lost;
    if (probing(p)) return;   // the sender notices by timeout
    Flow *f = flow(p.flow);
    events.push_back({Ev::Lost, time, p.flow, p.kind == Kind::Data ? p.seq : 0, p.to ? p.to : p.src, why,
                      !f || f->quiet});
    // a datagram is simply gone; a circuit notices it by timeout
    if (f && !f->done && f->mode == Mode::Datagram && p.kind == Kind::Data) {
        ++f->lost;
        if (f->delivered + f->lost >= f->total) finish(*f, f->lost == 0, time);
    }
}

void Sim::forward(Packet p, int at, double time)
{
    int next = 0;
    if (!p.route.empty()) {
        if (p.hop + 1 < p.route.size()) next = p.route[++p.hop];
    } else {
        next = nextHop(at, p.dst);
    }
    if (!next) { p.to = at; drop(p, Drop::NoRoute, time); return; }
    enqueue(p, at, next, time);
}

void Sim::arrive(Packet p)
{
    const double t = p.arrive;
    const Node *n = net.node(p.to);
    const Link *l = net.link(p.link);
    if (routing(p)) {
        --lsaInAir_;
        if (n && l && net.usable(*l)) {
            if (p.kind == Kind::Lsa) learn(p.to, p.about, p.state, p.from);
            else ripReceive(p);
        }
        return;
    }
    if (!n || !l || !net.usable(*l)) { drop(p, Drop::Down, t); return; }
    if (p.to != p.dst) {
        if (n->host()) { drop(p, Drop::NoRoute, t); return; }
        if (n->type == Device::Router && --p.ttl <= 0) {
            if (p.kind == Kind::Echo) sendProbeReply(p, p.to, Kind::TimeExceeded);
            else drop(p, Drop::Ttl, t);
            return;
        }
        events.push_back({Ev::Passed, t, p.flow, p.to, 0, Drop::Noise, true});
        forward(p, p.to, t);
        return;
    }
    if (p.kind == Kind::Echo) { sendProbeReply(p, p.to, Kind::EchoReply); return; }
    if (p.kind == Kind::EchoReply || p.kind == Kind::TimeExceeded) {
        auto it = probes_.find(p.flow);
        if (it == probes_.end()) return;
        events.push_back({p.kind == Kind::EchoReply ? Ev::Reply : Ev::TimeExceeded, t, p.flow, p.src, p.ttl,
                          Drop::Noise, false, t - it->second.sent});
        probes_.erase(it);
        return;
    }
    Flow *f = flow(p.flow);
    if (!f || f->done) return;
    std::vector<int> back(p.route.rbegin(), p.route.rend());
    switch (p.kind) {
    case Kind::ConnReq:
        sendControl(*f, Kind::ConnAck, 0, f->dst, f->src, back, t);
        break;
    case Kind::ConnAck:
        if (!f->connected) {
            f->connected = true;
            f->waiting.erase(0);
            events.push_back({Ev::Connected, t, f->id, f->src, f->dst, Drop::Noise, f->quiet});
            pump(*f, t);
        }
        break;
    case Kind::Data:
        if (f->received.insert(p.seq).second) {
            ++f->delivered;
            ++sample_.delivered;
            sample_.delaySum += t - p.born;
            sample_.goodput += p.bytes - HeaderBytes;
            events.push_back({Ev::Delivered, t, f->id, p.seq, p.dst, Drop::Noise, f->quiet});
        }
        if (f->mode == Mode::Virtual)
            sendControl(*f, Kind::Ack, p.seq, f->dst, f->src, back, t);
        else if (f->delivered + f->lost >= f->total)
            finish(*f, f->lost == 0, t);
        break;
    case Kind::Ack:
        if (f->acked.insert(p.seq).second) {
            f->waiting.erase(p.seq);
            if (int(f->acked.size()) >= f->total) {
                sendControl(*f, Kind::Fin, 0, f->src, f->dst, f->path, t);
                finish(*f, true, t);
            } else {
                pump(*f, t);
            }
        }
        break;
    default:
        break;
    }
}

void Sim::sendControl(Flow &f, Kind kind, int seq, int from, int to, std::vector<int> route, double time)
{
    if (route.size() < 2) return;
    Packet p;
    p.kind = kind;
    p.flow = f.id;
    p.seq = seq;
    p.src = from;
    p.dst = to;
    p.route = std::move(route);
    p.born = time;
    f.serviceBytes += HeaderBytes;
    f.sentBytes += HeaderBytes;
    forward(p, from, time);
}

void Sim::sendData(Flow &f, int seq, double time)
{
    Packet p;
    p.flow = f.id;
    p.seq = seq;
    p.bytes = f.payload(seq) + HeaderBytes;
    p.src = f.src;
    p.dst = f.dst;
    p.born = time;
    if (f.mode == Mode::Virtual) {
        p.route = f.path;
        f.waiting[seq] = time + timeout(f);
    }
    f.serviceBytes += HeaderBytes;
    f.sentBytes += p.bytes;
    forward(p, f.src, time);
}

double Sim::timeout(const Flow &f) const
{
    double one = 0;
    for (size_t i = 0; i + 1 < f.path.size(); ++i)
        if (const Link *l = const_cast<Network &>(net).between(f.path[i], f.path[i + 1]))
            one += l->weight * PropagationMsPerWeight + f.mtu / BytesPerMs;
    return 2 * one + 2 * f.window * f.mtu / BytesPerMs + 250;
}

// Keep at most `window` packets unconfirmed.
void Sim::pump(Flow &f, double time)
{
    while (!f.done && f.next <= f.total && f.next - 1 - int(f.acked.size()) < f.window)
        sendData(f, f.next++, time);
}

void Sim::openCircuit(Flow &f, double time)
{
    f.connected = false;
    f.waiting[0] = time + timeout(f);
    sendControl(f, Kind::ConnReq, 0, f.src, f.dst, f.path, time);
}

int Sim::send(int src, int dst, Mode mode, int message, int mtu, int window, bool quiet)
{
    const Node *a = net.node(src), *b = net.node(dst);
    if (!a || !b || !a->up || !b->up || src == dst || mtu <= HeaderBytes || message <= 0) return 0;
    Flow f;
    f.id = nextFlow_++;
    f.src = src;
    f.dst = dst;
    f.mode = mode;
    f.message = message;
    f.mtu = mtu;
    f.window = std::max(1, window);
    f.total = (message + mtu - HeaderBytes - 1) / (mtu - HeaderBytes);
    f.quiet = quiet;
    f.start = f.nextAt = now;
    f.path = path(src, dst);
    if (f.path.size() < 2) return 0;
    if (flows.size() > 400)
        flows.erase(std::remove_if(flows.begin(), flows.end(), [](const Flow &x) { return x.done; }),
                    flows.end());
    flows.push_back(f);
    events.push_back({Ev::FlowStart, now, f.id, src, dst, Drop::Noise, quiet});
    if (mode == Mode::Virtual) openCircuit(flows.back(), now);
    return f.id;
}

void Sim::finish(Flow &f, bool ok, double time)
{
    if (f.done) return;
    f.done = true;
    f.ok = ok;
    f.end = time;
    f.waiting.clear();
    events.push_back({ok ? Ev::FlowDone : Ev::FlowFail, time, f.id, f.delivered, f.total, Drop::Noise, f.quiet});
}

void Sim::stopFlows()
{
    for (auto &f : flows) { f.done = true; f.waiting.clear(); }
    flows.clear();
    // routing messages stay: without them some routers would keep an old map
    auto data = [](const Packet &p) { return !routing(p); };
    flying.erase(std::remove_if(flying.begin(), flying.end(), data), flying.end());
    for (auto &[key, q] : queue_) {
        const size_t before = q.size();
        q.erase(std::remove_if(q.begin(), q.end(), data), q.end());
        queuedTotal_ -= int(before - q.size());
    }
}

void Sim::setLinkUp(int linkId, bool up)
{
    Link *l = net.link(linkId);
    if (!l || l->up == up) return;
    l->up = up;
    events.push_back({up ? Ev::LinkUp : Ev::LinkDown, now, 0, l->a, l->b});
    announce(linkId);
}

void Sim::setNodeUp(int nodeId, bool up)
{
    Node *n = net.node(nodeId);
    if (!n || n->up == up) return;
    n->up = up;
    events.push_back({up ? Ev::NodeUp : Ev::NodeDown, now, 0, nodeId, 0});
    for (int id : net.linksOf(nodeId)) announce(id);
    if (up && protocol_ == Protocol::Rip) {
        rip_[nodeId].clear();
        ripConnected(nodeId);
        ripChanged(nodeId);
    }
    if (up) {   // a router that comes back gets the database from a neighbour
        for (int id : net.linksOf(nodeId)) {
            const Link *l = net.link(id);
            if (net.usable(*l)) { db_[nodeId] = db_[l->other(nodeId)]; cache_.erase(nodeId); break; }
        }
    }
}

void Sim::topologyChanged(int linkId)
{
    const Link *l = net.link(linkId);
    if (!l) return;
    advertised_[linkId] = l->weight;
    announce(linkId);
}

int Sim::queued(int linkId) const
{
    int n = 0;
    for (int dir = 0; dir < 2; ++dir) {
        auto it = queue_.find({linkId, dir});
        if (it != queue_.end())
            n += int(std::count_if(it->second.begin(), it->second.end(),
                                   [](const Packet &p) { return !routing(p); }));
    }
    return n;
}

int Sim::activeFlows() const
{
    return int(std::count_if(flows.begin(), flows.end(), [](const Flow &f) { return !f.done; }));
}

Sample Sim::takeSample()
{
    Sample s = sample_;
    sample_ = {};
    return s;
}

void Sim::updateLoad()
{
    const double span = now - loadClock_;
    loadClock_ = now;
    for (const auto &l : net.links) {
        const double used = std::min(1.0, busyTime_[l.id] / span);
        linkLoad[l.id] = 0.5 * linkLoad[l.id] + 0.5 * used;
        busyTime_[l.id] = 0;
        if (metric == Metric::Load && protocol_ == Protocol::Ospf) {
            // a busy cable announces a higher price, so new traffic goes around it
            const int cost = int(std::lround(l.weight * (1 + 3 * linkLoad[l.id]) + queued(l.id)));
            if (std::abs(cost - advertised_[l.id]) >= std::max(3, advertised_[l.id] / 4)) {
                advertised_[l.id] = cost;
                announce(l.id);
            }
        }
    }
}

void Sim::step(double dt)
{
    now += dt;
    // arrivals in time order, each may start new transmissions
    for (int guard = 0; guard < 20000; ++guard) {
        transmit();
        size_t best = flying.size();
        double bestTime = now;
        for (size_t i = 0; i < flying.size(); ++i) {
            const Packet &p = flying[i];
            const double t = p.lostAt >= 0 ? p.depart + p.lostAt * (p.arrive - p.depart) : p.arrive;
            if (t <= bestTime) { bestTime = t; best = i; }
        }
        if (best == flying.size()) break;
        Packet p = flying[best];
        flying[best] = flying.back();
        flying.pop_back();
        if (p.lostAt >= 0) drop(p, Drop::Noise, bestTime);
        else arrive(std::move(p));
    }
    // datagrams leave the source one after another
    for (size_t i = 0; i < flows.size(); ++i) {
        Flow &f = flows[i];
        while (!f.done && f.mode == Mode::Datagram && f.next <= f.total && f.nextAt <= now) {
            const double at = f.nextAt;
            f.nextAt += 1.5 * f.mtu / BytesPerMs;
            sendData(f, f.next++, at);
        }
    }
    // retransmissions
    for (size_t i = 0; i < flows.size(); ++i) {
        Flow &f = flows[i];
        if (f.done || f.mode != Mode::Virtual) continue;
        std::vector<int> late;
        for (const auto &[seq, when] : f.waiting)
            if (when <= now) late.push_back(seq);
        if (late.empty()) continue;
        // before sending again, check that the circuit is still the best path
        const std::vector<int> path = this->path(f.src, f.dst);
        bool broken = false;
        for (size_t k = 0; k + 1 < f.path.size(); ++k) {
            const Link *l = net.between(f.path[k], f.path[k + 1]);
            broken |= !l || !net.usable(*l);
        }
        bool failed = false;
        for (int seq : late) failed |= ++f.tries[seq] > MaxRetries;
        if (failed) { finish(f, false, now); continue; }
        if (broken) {
            if (path.size() >= 2) {
                f.path = path;
                f.waiting.clear();
                events.push_back({Ev::Reroute, now, f.id, f.src, f.dst, Drop::Noise, f.quiet});
                openCircuit(f, now);
                // unconfirmed packets go again once the new circuit is open
                for (int s = 1; s < f.next; ++s)
                    if (!f.acked.count(s)) f.waiting[s] = now + timeout(f);
            } else {
                for (int seq : late) f.waiting[seq] = now + timeout(f);
            }
            continue;
        }
        for (int seq : late) {
            if (f.done) break;
            if (seq == 0) {
                openCircuit(f, now);
            } else if (f.connected) {
                ++f.retransmits;
                events.push_back({Ev::Retry, now, f.id, seq, f.src, Drop::Noise, f.quiet});
                sendData(f, seq, now);
            } else {
                f.waiting[seq] = now + timeout(f);
            }
        }
    }
    if (now - loadClock_ >= 500) updateLoad();
    if (protocol_ == Protocol::Rip) ripTick();
    for (auto it = probes_.begin(); it != probes_.end();) {
        if (now - it->second.sent < ProbeTimeoutMs) { ++it; continue; }
        events.push_back({Ev::ProbeLost, now, it->first, it->second.dst});
        it = probes_.erase(it);
    }
    if (flooding_ && (protocol_ == Protocol::Ospf ? lsaInAir_ == 0 : now - lastChange > 1.5 * RipPeriodMs)) {
        flooding_ = false;
        if (metric != Metric::Load) events.push_back({Ev::Converged, now});
    }
}

bool Sim::idle() const
{
    if (activeFlows() || !probes_.empty()) return false;
    for (const auto &p : flying)
        if (protocol_ == Protocol::Ospf || !routing(p)) return false;
    return protocol_ == Protocol::Rip || queuedTotal_ == 0;
}

bool Sim::converging() const { return flooding_; }

void Sim::setProtocol(Protocol p)
{
    if (p == protocol_) return;
    stopFlows();
    flying.clear();
    queue_.clear();
    probes_.clear();
    queuedTotal_ = lsaInAir_ = 0;
    flooding_ = false;
    protocol_ = p;
    // the new protocol starts with what it would know after running for a while
    for (auto &[id, db] : db_)
        for (const auto &l : net.links)
            if (l.id < int(db.size())) db[l.id] = truth(l, advertised_[l.id]);
    cache_.clear();
    ripInit(true);
}

int Sim::nextHop(int at, int dst)
{
    const Node *n = net.node(at);
    if (!n || at == dst) return 0;
    if (n->host()) {   // everything goes to the one cable it has
        for (int id : net.linksOf(at))
            if (net.usable(*net.link(id))) return net.link(id)->other(at);
        return 0;
    }
    if (protocol_ == Protocol::Ospf) return routes(at).nextHop(at, dst);
    auto t = rip_.find(at);
    if (t == rip_.end()) return 0;
    auto e = t->second.find(dst);
    return e == t->second.end() || e->second.hops >= RipInfinity ? 0 : e->second.via;
}

std::vector<int> Sim::path(int src, int dst)
{
    if (protocol_ == Protocol::Ospf) return routes(src).pathTo(dst);
    std::vector<int> way{src};
    std::set<int> seen{src};
    while (way.back() != dst) {
        const int next = nextHop(way.back(), dst);
        if (!next || !seen.insert(next).second) return {};
        way.push_back(next);
    }
    return way;
}

int Sim::distance(int src, int dst)
{
    const auto way = path(src, dst);
    if (way.empty()) return -1;
    if (protocol_ == Protocol::Rip) {
        int hops = 0;
        for (int v : way) hops += v != src && net.node(v)->type == Device::Router;
        return hops;
    }
    return routes(src).dist[dst];
}

int Sim::probe(int src, int dst, int ttl)
{
    const Node *a = net.node(src), *b = net.node(dst);
    if (!a || !b || !a->up || src == dst) return 0;
    const int first = nextHop(src, dst);
    if (!first) return 0;
    const int id = nextProbe_++;
    probes_[id] = {src, dst, now};
    Packet p;
    p.kind = Kind::Echo;
    p.flow = id;
    p.bytes = 64;
    p.src = src;
    p.dst = dst;
    p.ttl = ttl;
    p.born = now;
    enqueue(p, src, first, now);
    return id;
}

void Sim::sendProbeReply(const Packet &echo, int from, Kind kind)
{
    Packet p;
    p.kind = kind;
    p.flow = echo.flow;
    p.bytes = 64;
    p.src = from;
    p.dst = echo.src;
    p.born = echo.arrive;
    forward(p, from, echo.arrive);
}

// ---- RIP: every router tells its neighbours how far everything is ----

// Computers plugged straight into a router or a switch are known without asking.
void Sim::ripConnected(int node)
{
    rip_[node][node] = {0, node, now};
    for (int id : net.linksOf(node)) {
        const Link *l = net.link(id);
        const Node *o = net.node(l->other(node));
        if (net.usable(*l) && o->host()) rip_[node][o->id] = {0, o->id, now};
    }
}

void Sim::ripInit(bool learnAll)
{
    rip_.clear();
    ripDue_.clear();
    int k = 0;
    for (const auto &n : net.nodes) {
        if (n.host() || !n.up) continue;
        ripConnected(n.id);
        ripDue_[n.id] = now + (learnAll ? 200 + k * 97 % int(RipPeriodMs) : k * 53 % 400);
        ++k;
    }
    if (!learnAll) return;
    // Bellman-Ford rounds, as if the updates had already travelled everywhere
    for (int round = 0; round < RipInfinity; ++round)
        for (const auto &l : net.links) {
            if (!net.usable(l)) continue;
            for (int dir = 0; dir < 2; ++dir) {
                const int from = dir ? l.b : l.a, to = dir ? l.a : l.b;
                const Node *f = net.node(from);
                if (f->host() || net.node(to)->host()) continue;
                for (const auto &[dst, e] : rip_[from]) {
                    if (e.via == to) continue;
                    const int hops = e.hops + (f->type == Device::Router ? 1 : 0);
                    auto &mine = rip_[to][dst];
                    if (hops < mine.hops) mine = {hops, from, now};
                }
            }
        }
}

void Sim::ripSend(int node)
{
    for (int id : net.linksOf(node)) {
        const Link *l = net.link(id);
        const int to = l->other(node);
        if (!net.usable(*l) || net.node(to)->host()) continue;
        Packet p;
        p.kind = Kind::Rip;
        p.src = node;
        p.dst = to;
        p.born = now;
        for (const auto &[dst, e] : rip_[node])   // split horizon with poisoned reverse
            p.vector.push_back({dst, e.via == to ? RipInfinity : e.hops});
        p.bytes = 32 + 8 * int(p.vector.size());
        enqueue(p, node, to, now);
    }
}

void Sim::ripChanged(int node)
{
    flooding_ = true;
    ripDue_[node] = std::min(ripDue_.count(node) ? ripDue_[node] : now + RipPeriodMs, now + 150);
}

void Sim::ripReceive(const Packet &p)
{
    const Node *from = net.node(p.from), *me = net.node(p.to);
    if (!from || me->host()) return;
    const int step = from->type == Device::Router ? 1 : 0;
    bool changed = false;
    for (const auto &[dst, theirs] : p.vector) {
        if (dst == p.to) continue;
        const int hops = std::min(RipInfinity, theirs + step);
        auto &mine = rip_[p.to][dst];
        if (mine.via == p.from) {
            mine.heard = now;
            if (mine.hops != hops) { mine.hops = hops; changed = true; }
        } else if (hops < mine.hops) {
            mine = {hops, p.from, now};
            changed = true;
        }
    }
    if (changed) {
        lastChange = now;
        ripChanged(p.to);
    }
}

void Sim::ripTick()
{
    for (const auto &n : net.nodes) {
        if (n.host() || !n.up) continue;
        auto due = ripDue_.find(n.id);
        if (due == ripDue_.end()) due = ripDue_.emplace(n.id, now + 100).first;
        if (due->second > now) continue;
        due->second = now + RipPeriodMs;
        for (auto &[dst, e] : rip_[n.id])   // a route nobody repeats dies
            if (e.via != n.id && e.via != dst && e.hops < RipInfinity && now - e.heard > 3.2 * RipPeriodMs) {
                e.hops = RipInfinity;
                lastChange = now;
                flooding_ = true;
            }
        ripConnected(n.id);
        ripSend(n.id);
    }
}

} // namespace net
