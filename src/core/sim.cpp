#include "sim.h"

#include <algorithm>
#include <cmath>

namespace net {

int Flow::payload(int seq) const
{
    const int room = mtu - HeaderBytes;
    return seq == total ? message - (total - 1) * room : room;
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
    int top = 0;
    for (const auto &l : net.links) top = std::max(top, l.id);
    for (const auto &l : net.links) { lsaSeq_[l.id] = 1; advertised_[l.id] = l.weight; }
    for (const auto &n : net.nodes) {
        auto &db = db_[n.id];
        db.assign(top + 1, {});
        for (const auto &l : net.links) db[l.id] = truth(l, l.weight);
    }
}

void Sim::relearn()
{
    for (auto &[id, db] : db_) std::fill(db.begin(), db.end(), LinkState{});
    cache_.clear();
    flooding_ = true;
    for (const auto &l : net.links) announce(l.id);
}

const std::vector<LinkState> &Sim::database(int node) const
{
    static const std::vector<LinkState> empty;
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
    for (int end : {l->a, l->b})
        if (net.node(end)->up) learn(end, linkId, s, 0);
}

void Sim::learn(int nodeId, int linkId, const LinkState &s, int except)
{
    auto &db = db_[nodeId];
    if (linkId >= int(db.size())) db.resize(linkId + 1);
    if (db[linkId].known && db[linkId].seq >= s.seq) return;
    db[linkId] = s;
    cache_.erase(nodeId);
    for (int id : net.linksOf(nodeId)) {
        const Link *l = net.link(id);
        const int to = l->other(nodeId);
        if (to == except || !net.usable(*l)) continue;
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
    if (p.kind == Kind::Lsa) {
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
                if (p.kind == Kind::Lsa) --lsaInAir_;
                drop(p, Drop::Down, start);
                continue;
            }
            const double tx = p.bytes / BytesPerMs;
            busy_[key] = start + tx;
            busyTime_[l->id] += tx / (l->half ? 1.0 : 2.0);
            linkBytes[l->id] += p.bytes;
            const int useful = p.kind == Kind::Data ? p.bytes - HeaderBytes : 0;
            sample_.payload += useful;
            sample_.service += p.bytes - useful;
            p.depart = start;
            p.arrive = start + tx + l->weight * PropagationMsPerWeight;
            // routing messages are protected, everything else can be hit by noise
            p.lostAt = (p.kind != Kind::Lsa && int(rng_() % 100) < errorPercent)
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
    if (p.kind == Kind::Lsa) return;
    ++sample_.lost;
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
        next = routes(at).nextHop(at, p.dst);
    }
    if (!next) { p.to = at; drop(p, Drop::NoRoute, time); return; }
    enqueue(p, at, next, time);
}

void Sim::arrive(Packet p)
{
    const double t = p.arrive;
    const Node *n = net.node(p.to);
    const Link *l = net.link(p.link);
    if (p.kind == Kind::Lsa) {
        --lsaInAir_;
        if (n && l && net.usable(*l)) learn(p.to, p.about, p.state, p.from);
        return;
    }
    if (!n || !l || !net.usable(*l)) { drop(p, Drop::Down, t); return; }
    if (p.to != p.dst) {
        if (--p.ttl <= 0) { drop(p, Drop::Ttl, t); return; }
        forward(p, p.to, t);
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
    f.path = routes(src).pathTo(dst);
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
    auto data = [](const Packet &p) { return p.kind != Kind::Lsa; };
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
                                   [](const Packet &p) { return p.kind != Kind::Lsa; }));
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
        if (metric == Metric::Load) {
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
        const std::vector<int> path = routes(f.src).pathTo(f.dst);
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
    if (flooding_ && lsaInAir_ == 0) {
        flooding_ = false;
        if (metric != Metric::Load) events.push_back({Ev::Converged, now});
    }
}

} // namespace net
