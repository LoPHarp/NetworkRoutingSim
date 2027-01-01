#include "controller.h"
#include "strings.h"

#include <QFile>
#include <QFileDialog>
#include <algorithm>

using namespace net;

Controller::Controller(QObject *parent) : QObject(parent), sim(std::random_device{}())
{
    wall_.start();
    connect(&timer_, &QTimer::timeout, this, [this] {
        const qint64 ms = wall_.elapsed();
        const double dt = std::min<qint64>(ms - lastMs_, 50);
        lastMs_ = ms;
        tick(dt);
    });
    analysisTimer_.setSingleShot(true);
    analysisTimer_.setInterval(250);
    connect(&analysisTimer_, &QTimer::timeout, this, &Controller::recompute);
    connect(this, &Controller::paramsChanged, this, [this] {
        // redo the analysis only when something it depends on has changed
        static QString last;
        const QString key = QString("%1 %2 %3 %4 %5 %6 %7").arg(src_).arg(dst_).arg(message_).arg(mtu_)
                                .arg(window_).arg(sim.errorPercent).arg(int(sim.metric));
        if (key != last) { last = key; analysisTimer_.start(); }
    });
    generate(3, 9);
    timer_.start(16);
}

QVariantMap Controller::strings() const { return textsFor(lang_); }

void Controller::setLang(int l)
{
    if (l == lang_) return;
    lang_ = l;
    log_.clear();
    emit langChanged();
    emit statsChanged();
}

void Controller::setErrors(int e)
{
    e = std::clamp(e, 0, 60);
    if (e == sim.errorPercent) return;
    sim.errorPercent = e;
    emit paramsChanged();
}

void Controller::setMetric(int m)
{
    if (m == int(sim.metric)) return;
    sim.setMetric(Metric(m));
    emit paramsChanged();
    emit statsChanged();
}

void Controller::restart()
{
    sim.reset();
    glows.clear();
    job_ = {};
    packet_.clear();
    console_.clear();
    log_.clear();
    history_.clear();
    useful_.clear(); overhead_.clear(); delay_.clear(); okRate_.clear(); lostRate_.clear();
    live_.clear();
    explainStart = -1;
    sampleClock_ = 0;
    selNode_ = selLink_ = 0;
    if (!sim.net.node(src_) && !sim.net.nodes.empty()) src_ = sim.net.nodes.front().id;
    if (!sim.net.node(dst_) && !sim.net.nodes.empty()) dst_ = sim.net.nodes.back().id;
    emit devicesChanged();
    emit consoleChanged();
    emit packetChanged();
    emit topologyReset();
    emit selectionChanged();
    emit paramsChanged();
    emit statsChanged();
    analysisTimer_.start();
}

void Controller::generate(int regions, int perRegion)
{
    sim.net.generate(regions, perRegion, rng_, true);
    src_ = sim.net.find("PC1");
    dst_ = sim.net.find(regions > 1 ? "PC3" : "SRV1");
    restart();
}

void Controller::edited()
{
    // transfers were stopped before the edit; every router gets the new map
    const double now = sim.now;
    sim.reset();
    sim.now = now;
    job_ = {};
    emit devicesChanged();
    emit selectionChanged();
    emit statsChanged();
    analysisTimer_.start();
}

void Controller::send()
{
    paused_ = false;
    if (!sim.send(src_, dst_, Mode(mode_), message_, mtu_, window_))
        log_.prepend(strings()["e_noPath"].toString());
    explainStart = -1;
    emit paramsChanged();
    drain();
    emit statsChanged();
}

void Controller::relearn()
{
    sim.relearn();
    explainStart = -1;
    emit statsChanged();
}

void Controller::explain()
{
    const int from = selNode_ ? selNode_ : src_;
    explainRoutes = sim.routes(from);
    explainStart = clock();
}

void Controller::repair()
{
    chaos_ = false;
    for (const auto &n : sim.net.nodes) sim.setNodeUp(n.id, true);
    for (const auto &l : sim.net.links) sim.setLinkUp(l.id, true);
    emit paramsChanged();
}

void Controller::stop()
{
    traffic_ = chaos_ = false;
    sim.stopFlows();
    emit paramsChanged();
}

void Controller::select(int node, int link)
{
    selNode_ = node;
    selLink_ = link;
    explainStart = -1;
    emit selectionChanged();
    emit consoleChanged();
    emit statsChanged();
}

QVariantMap Controller::linkInfo() const
{
    const Link *l = sim.net.link(selLink_);
    if (!l) return {};
    return {{"a", nameOf(l->a)}, {"b", nameOf(l->b)}, {"weight", l->weight}, {"half", l->half}};
}

void Controller::setLinkWeight(int weight)
{
    Link *l = sim.net.link(selLink_);
    if (!l || l->weight == weight) return;
    l->weight = std::clamp(weight, 1, 99);
    sim.topologyChanged(l->id);
    analysisTimer_.start();
    emit selectionChanged();
}

void Controller::setLinkHalf(bool half)
{
    Link *l = sim.net.link(selLink_);
    if (!l || l->half == half) return;
    l->half = half;
    sim.topologyChanged(l->id);
    analysisTimer_.start();
    emit selectionChanged();
}

// The path that is lit on the map: the route from the sender to the receiver.
std::vector<int> Controller::highlightPath()
{
    return sim.path(src_, dst_);
}

QVariantList Controller::table()
{
    QVariantList rows;
    if (!selNode_) return rows;
    for (const auto &n : sim.net.nodes) {
        const auto path = sim.path(selNode_, n.id);
        if (path.size() < 2 || n.type == Device::Switch) continue;
        QStringList p;
        for (int v : path) p << nameOf(v);
        rows << QVariantMap{{"dst", nameOf(n.id)}, {"path", p.join(" › ")}, {"metric", sim.distance(selNode_, n.id)}};
    }
    return rows;
}

QVariantMap Controller::counters() const
{
    int queued = 0, down = 0;
    for (const auto &l : sim.net.links) {
        queued += sim.queued(l.id);
        down += !sim.net.usable(l);
    }
    return {{"flows", sim.activeFlows()}, {"packets", int(sim.flying.size())}, {"queued", queued}, {"down", down},
            {"nodes", int(sim.net.nodes.size())}, {"links", int(sim.net.links.size())}};
}

// one slice of simulated time
void Controller::advance(double dt)
{
    std::vector<int> ends;
    for (const auto &n : sim.net.nodes)
        if (n.host()) ends.push_back(n.id);
    if (ends.size() < 2)
        for (const auto &n : sim.net.nodes) ends.push_back(n.id);
    if (traffic_ && (trafficClock_ += dt) > 260 && ends.size() > 1 && sim.activeFlows() < 14) {
        trafficClock_ = 0;
        sim.send(ends[rng_() % ends.size()], ends[rng_() % ends.size()], Mode(rng_() % 2),
                 600 + int(rng_() % 2400), mtu_, window_, true);
    }
    if (chaos_ && (chaosClock_ += dt) > 2600 && !sim.net.links.empty()) {
        chaosClock_ = 0;
        std::vector<int> broken, trunks;
        for (const auto &l : sim.net.links) {
            if (!l.up) broken.push_back(l.id);
            if (sim.net.node(l.a)->type == Device::Router && sim.net.node(l.b)->type == Device::Router)
                trunks.push_back(l.id);
        }
        if (broken.size() >= 3 || (!broken.empty() && rng_() % 2))
            sim.setLinkUp(broken[rng_() % broken.size()], true);
        else if (!trunks.empty())
            sim.setLinkUp(trunks[rng_() % trunks.size()], false);
    }
    runJob();
    sim.step(dt);
    drain();
    if ((sampleClock_ += dt) >= 250) { sample(sampleClock_); sampleClock_ = 0; }
}

void Controller::step()
{
    if (!paused_) return;
    advance(5);
    emit statsChanged();
    emit frame();
}

void Controller::tick(double ms)
{
    if (!paused_) advance(ms * speed_);
    const double now = clock();
    for (auto it = glows.begin(); it != glows.end();)
        it = now - it->second.born > 0.6 ? glows.erase(it) : std::next(it);
    if ((uiClock_ += ms) >= 250) { uiClock_ = 0; emit statsChanged(); }
    emit frame();
}

void Controller::drain()
{
    if (sim.events.empty()) return;
    const QVariantMap s = strings();
    // which of %2 and %3 are devices: they are shown by name
    auto say = [&](const char *key, const Event &e, int args) {
        QString line = s[key].toString();
        if (args & 1) line = line.replace("%1", QString::number(e.flow));
        line.replace("%2", args & 2 ? nameOf(e.a) : QString::number(e.a))
            .replace("%3", args & 4 ? nameOf(e.b) : QString::number(e.b));
        log_.prepend(QString("%1  %2").arg(e.time / 1000.0, 6, 'f', 2).arg(line));
    };
    for (const Event &e : sim.events) {
        if (e.type == Ev::Delivered) glows[e.b] = {Flash::Delivered, clock()};
        if (e.type == Ev::Lost) glows[e.b] = {Flash::Lost, clock()};
        if (e.type == Ev::Passed) {
            auto it = glows.find(e.a);
            if (it == glows.end() || it->second.kind == Flash::Passed) glows[e.a] = {Flash::Passed, clock()};
        }
        if (e.type == Ev::Reply || e.type == Ev::TimeExceeded || e.type == Ev::ProbeLost) { jobEvent(e); continue; }
        if (e.type == Ev::Passed) continue;
        if (e.quiet && e.flow) continue;
        switch (e.type) {
        case Ev::FlowStart: {
            QString line = s["e_start"].toString();
            int total = 0;
            for (const auto &f : sim.flows)
                if (f.id == e.flow) total = f.total;
            log_.prepend(QString("%1  %2").arg(e.time / 1000.0, 6, 'f', 2)
                             .arg(line.arg(e.flow).arg(nameOf(e.a), nameOf(e.b)).arg(total)));
            break;
        }
        case Ev::Connected: say("e_conn", e, 1); break;
        case Ev::Delivered: say("e_got", e, 1); break;
        case Ev::Lost: {
            static const char *why[] = {"e_noise", "e_queue", "e_noroute", "e_down", "e_ttl"};
            say(why[int(e.why)], e, 5);
            break;
        }
        case Ev::Retry: say("e_retry", e, 1); break;
        case Ev::Reroute: say("e_reroute", e, 1); break;
        case Ev::FlowDone:
        case Ev::FlowFail:
            say(e.type == Ev::FlowDone ? "e_done" : "e_fail", e, 1);
            for (const auto &f : sim.flows) {
                if (f.id != e.flow) continue;
                QStringList p;
                for (int v : f.path) p << nameOf(v);
                history_.prepend(QVariantMap{{"id", f.id}, {"src", nameOf(f.src)}, {"dst", nameOf(f.dst)},
                                             {"mode", f.mode == Mode::Virtual ? 1 : 0}, {"time", qRound(f.end - f.start)},
                                             {"service", f.serviceBytes}, {"got", f.delivered}, {"total", f.total},
                                             {"size", f.message}, {"path", p.join(">")}});
            }
            break;
        case Ev::LinkDown: say("e_linkDown", e, 6); break;
        case Ev::LinkUp: say("e_linkUp", e, 6); break;
        case Ev::NodeDown: say("e_nodeDown", e, 2); break;
        case Ev::NodeUp: say("e_nodeUp", e, 2); break;
        case Ev::Converged: say("e_converged", e, 0); break;
        default: break;
        }
    }
    sim.events.clear();
    while (log_.size() > 120) log_.removeLast();
    while (history_.size() > 100) history_.removeLast();
}

void Controller::sample(double span)
{
    const Sample s = sim.takeSample();
    const double per = 1000.0 / span;
    auto push = [](std::deque<double> &d, double v) {
        d.push_back(v);
        while (d.size() > 80) d.pop_front();
    };
    // light smoothing so the lines flow instead of jumping
    auto smooth = [&](std::deque<double> &d, double v) { push(d, d.empty() ? v : d.back() * 0.6 + v * 0.4); };
    smooth(useful_, s.payload * per);
    smooth(overhead_, s.service * per);
    push(delay_, s.delivered ? s.delaySum / s.delivered : (sim.idle() || delay_.empty() ? 0 : delay_.back()));
    smooth(okRate_, s.delivered * per);
    smooth(lostRate_, s.lost * per);
    auto list = [](const std::deque<double> &d) {
        QVariantList l;
        for (double v : d) l << v;
        return l;
    };
    std::vector<std::pair<double, int>> busy;
    for (const auto &l : sim.net.links) busy.push_back({sim.linkLoad[l.id] * 100, l.id});
    std::sort(busy.rbegin(), busy.rend());
    QVariantList bars, names;
    for (size_t i = 0; i < busy.size() && i < 6; ++i) {
        const Link *l = sim.net.link(busy[i].second);
        bars << busy[i].first;
        names << nameOf(l->a) + "–" + nameOf(l->b);
    }
    live_ = {{"useful", list(useful_)}, {"overhead", list(overhead_)}, {"delay", list(delay_)},
             {"ok", list(okRate_)}, {"lost", list(lostRate_)}, {"busy", bars}, {"busyNames", names}};
}

// Runs the same transfer on a hidden copy of the network, many times.
void Controller::recompute()
{
    struct Result { double overhead, count, time, traffic, got; };
    auto run = [this](Mode mode, int mtu, int errors, unsigned seed) {
        Sim s(seed);
        s.net = sim.net;
        for (auto &n : s.net.nodes) n.up = true;
        for (auto &l : s.net.links) l.up = true;
        s.metric = sim.metric == Metric::Load ? Metric::Cost : sim.metric;
        s.errorPercent = errors;
        s.reset();
        s.setProtocol(sim.protocol());
        Result r{0, 0, 0, 0, 0};
        if (!s.send(src_, dst_, mode, message_, mtu, window_, true)) return r;
        for (int i = 0; i < 20000 && s.activeFlows(); ++i) { s.step(40); s.events.clear(); }
        const Flow &f = s.flows.back();
        r = {double(f.serviceBytes), double(f.total), f.end - f.start, double(f.sentBytes),
             100.0 * f.delivered / f.total};
        return r;
    };
    QElapsedTimer cost;
    cost.start();
    QVariantList mtus, overDg, overVc, count, timeDg, timeVc, errs, trafficDg, trafficVc, gotDg, gotVc;
    for (int mtu : {80, 100, 130, 170, 220, 300, 400, 550, 750, 1000, 1500}) {
        Result d{0, 0, 0, 0, 0}, v{0, 0, 0, 0, 0};
        for (unsigned seed = 11; seed <= 13; ++seed) {
            const Result a = run(Mode::Datagram, mtu, sim.errorPercent, seed), b = run(Mode::Virtual, mtu, sim.errorPercent, seed);
            d.overhead += a.overhead / 3; d.count = a.count; d.time += a.time / 3;
            v.overhead += b.overhead / 3; v.time += b.time / 3;
        }
        mtus << mtu;
        overDg << d.overhead; overVc << v.overhead;
        count << d.count;
        timeDg << d.time; timeVc << v.time;
    }
    for (int e = 0; e <= 40; e += 5) {
        Result d{0, 0, 0, 0, 0}, v{0, 0, 0, 0, 0};
        for (unsigned seed = 1; seed <= 3; ++seed) {
            const Result a = run(Mode::Datagram, mtu_, e, seed), b = run(Mode::Virtual, mtu_, e, seed);
            d.traffic += a.traffic / 3; d.got += a.got / 3;
            v.traffic += b.traffic / 3; v.got += b.got / 3;
        }
        errs << e;
        trafficDg << d.traffic; trafficVc << v.traffic;
        gotDg << d.got; gotVc << v.got;
    }
    analysis_ = {{"mtu", mtus}, {"overDg", overDg}, {"overVc", overVc}, {"count", count}, {"timeDg", timeDg},
                 {"timeVc", timeVc}, {"err", errs}, {"trafficDg", trafficDg}, {"trafficVc", trafficVc},
                 {"gotDg", gotDg}, {"gotVc", gotVc}};
    if (qEnvironmentVariableIsSet("SIM_TIMING")) qInfo("analysis %lld ms", cost.elapsed());
    emit analysisChanged();
}

void Controller::save()
{
    const QString name = QFileDialog::getSaveFileName(nullptr, strings()["save"].toString(), "network.json", "JSON (*.json)");
    if (name.isEmpty()) return;
    QFile f(name);
    if (f.open(QIODevice::WriteOnly)) f.write(QByteArray::fromStdString(sim.net.toJson()));
}

void Controller::open()
{
    const QString name = QFileDialog::getOpenFileName(nullptr, strings()["open"].toString(), {}, "JSON (*.json)");
    if (name.isEmpty()) return;
    QFile f(name);
    if (!f.open(QIODevice::ReadOnly) || f.size() > 200000) return;
    if (sim.net.fromJson(f.readAll().toStdString())) restart();
}

void Controller::exportCsv()
{
    const QString name = QFileDialog::getSaveFileName(nullptr, strings()["export"].toString(), "results.csv", "CSV (*.csv)");
    if (name.isEmpty()) return;
    QFile f(name);
    if (!f.open(QIODevice::WriteOnly)) return;
    f.write("id,from,to,mode,time_ms,overhead_bytes,arrived,packets,message_bytes,path\n");
    for (const QVariant &v : history_) {
        const QVariantMap m = v.toMap();
        f.write(QString("%1,%2,%3,%4,%5,%6,%7,%8,%9,%10\n")
                    .arg(m["id"].toInt()).arg(m["src"].toString(), m["dst"].toString())
                    .arg(m["mode"].toInt() ? "virtual" : "datagram").arg(m["time"].toInt())
                    .arg(m["service"].toLongLong()).arg(m["got"].toInt()).arg(m["total"].toInt())
                    .arg(m["size"].toInt()).arg(m["path"].toString()).toUtf8());
    }
}

// ---- devices for the two lists: computers first, then routers and switches ----
std::vector<int> Controller::order() const
{
    std::vector<int> ids;
    for (Device t : {Device::Pc, Device::Server, Device::Router, Device::Switch})
        for (const auto &n : sim.net.nodes)
            if (n.type == t) ids.push_back(n.id);
    return ids;
}

int Controller::indexOf(int id) const
{
    const auto ids = order();
    const auto it = std::find(ids.begin(), ids.end(), id);
    return it == ids.end() ? -1 : int(it - ids.begin());
}

QVariantList Controller::devices() const
{
    QVariantList list;
    for (int id : order()) list << QString(nameOf(id) + "   " + ipOf(id));
    return list;
}

void Controller::setSrcIndex(int i)
{
    const auto ids = order();
    if (i >= 0 && i < int(ids.size()) && ids[i] != src_) { src_ = ids[i]; emit paramsChanged(); }
}

void Controller::setDstIndex(int i)
{
    const auto ids = order();
    if (i >= 0 && i < int(ids.size()) && ids[i] != dst_) { dst_ = ids[i]; emit paramsChanged(); }
}

void Controller::setProtocol(int p)
{
    if (p == protocol()) return;
    sim.setProtocol(Protocol(p));
    job_ = {};
    explainStart = -1;
    emit paramsChanged();
    emit statsChanged();
    analysisTimer_.start();
}

// ---- console ----
int Controller::consoleDevice() const { return selNode_ && sim.net.node(selNode_) ? selNode_ : src_; }

QString Controller::prompt() const
{
    const Node *n = sim.net.node(consoleDevice());
    return n ? nameOf(n->id) + (n->host() ? ">" : "#") : "?";
}

void Controller::print(const QString &line)
{
    console_ << line;
    while (console_.size() > 250) console_.removeFirst();
    emit consoleChanged();
}

void Controller::command(const QString &line)
{
    const QStringList w = line.simplified().split(' ', Qt::SkipEmptyParts);
    const int me = consoleDevice();
    const Node *dev = sim.net.node(me);
    if (w.isEmpty() || !dev) return;
    print(prompt() + " " + line.simplified());
    const QString cmd = w[0].toLower(), rest = w.mid(1).join(' ').toLower();
    auto target = [&](const QString &text) {
        const int id = sim.net.find(text.toStdString());
        if (!id) print("% Unknown device or address: " + text);
        return id;
    };
    if (cmd == "help" || cmd == "?") {
        print("ping <name|ip> [count]      echo to another device");
        print("traceroute <name|ip>        show every router on the way");
        print("show ip route               routing table");
        print("show ip interface           addresses and cable state");
        print("show neighbors              directly connected devices");
        print("show protocol               OSPF or RIP");
        print("shutdown <neighbor>         cut that cable");
        print("no shutdown <neighbor>      repair it");
        print("clear                       empty the console");
    } else if (cmd == "clear") {
        console_.clear();
        emit consoleChanged();
    } else if ((cmd == "ping" || cmd == "traceroute" || cmd == "tracert") && w.size() > 1) {
        const int to = target(w[1]);
        if (!to) return;
        if (to == me) { print("% That is this device"); return; }
        job_ = {};
        job_.from = me;
        job_.to = to;
        job_.active = true;
        job_.trace = cmd != "ping";
        if (!job_.trace && w.size() > 2) job_.count = std::clamp(w[2].toInt(), 1, 20);
        print(job_.trace ? QString("Tracing the route to %1 (%2), 30 hops max").arg(nameOf(to), ipOf(to))
                         : QString("Pinging %1 (%2) with 64 bytes:").arg(nameOf(to), ipOf(to)));
        paused_ = false;
        emit paramsChanged();
    } else if (cmd == "show" && rest == "ip route") {
        for (const auto &n : sim.net.nodes) {
            if (n.id == me || n.type == Device::Switch) continue;
            const auto way = sim.path(me, n.id);
            if (way.size() < 2) continue;
            const char *code = sim.protocol() == Protocol::Rip ? "R" : "O";
            print(QString("%1  %2 %3 [%4] via %5")
                      .arg(code, ipOf(n.id).leftJustified(15), nameOf(n.id).leftJustified(5))
                      .arg(sim.distance(me, n.id)).arg(nameOf(way[1])));
        }
    } else if ((cmd == "show" && rest.startsWith("ip int")) || cmd == "ipconfig") {
        for (int id : sim.net.linksOf(me)) {
            const Link *l = sim.net.link(id);
            print(QString("%1 to %2 %3")
                      .arg(QString::fromStdString(sim.net.linkIp(me, id)).leftJustified(15),
                           nameOf(l->other(me)).leftJustified(5), sim.net.usable(*l) ? "up" : "down"));
        }
        if (dev->host()) print("Default gateway  " + ipOf(sim.net.gateway(me)) + "  " + nameOf(sim.net.gateway(me)));
        print("MAC address      " + QString::fromStdString(sim.net.mac(me)));
    } else if (cmd == "show" && rest.startsWith("neigh")) {
        for (int id : sim.net.linksOf(me)) {
            const Link *l = sim.net.link(id);
            const int o = l->other(me);
            print(QString("%1 %2 cost %3 %4 %5").arg(nameOf(o).leftJustified(5), ipOf(o).leftJustified(15))
                      .arg(l->weight).arg(l->half ? "half-duplex" : "full-duplex", sim.net.usable(*l) ? "up" : "down"));
        }
    } else if (cmd == "show" && rest.startsWith("proto")) {
        print(sim.protocol() == Protocol::Rip
                  ? "Routing protocol: RIP (distance vector), metric: hops, update every 2.5 s, 16 = unreachable"
                  : "Routing protocol: OSPF (link state), metric: " +
                        QString(sim.metric == Metric::Hops ? "hops" : sim.metric == Metric::Load ? "load" : "cost"));
    } else if ((cmd == "shutdown" && w.size() > 1) || (cmd == "no" && w.size() > 2 && w[1].toLower() == "shutdown")) {
        const bool up = cmd == "no";
        const int other = target(w[up ? 2 : 1]);
        if (!other) return;
        if (Link *l = sim.net.between(me, other)) {
            sim.setLinkUp(l->id, up);
            print(QString("Link to %1 is %2").arg(nameOf(other), up ? "up" : "administratively down"));
        } else {
            print("% No cable between these devices");
        }
    } else {
        print("% Unknown command. Type help");
    }
}

// Sends the next echo of a running ping or traceroute.
void Controller::runJob()
{
    if (!job_.active || job_.waiting || sim.now < job_.nextAt) return;
    ++job_.seq;
    job_.waiting = sim.probe(job_.from, job_.to, job_.trace ? job_.seq : 64);
    if (!job_.waiting) {
        print("% Destination unreachable: no route");
        job_.active = false;
    }
}

void Controller::jobEvent(const Event &e)
{
    if (!job_.active || e.flow != job_.waiting) return;
    job_.waiting = 0;
    job_.nextAt = sim.now + (job_.trace ? 0 : 500);
    const int ms = qRound(e.value);
    if (job_.trace) {
        if (e.type == Ev::ProbeLost) print(QString("%1  *  request timed out").arg(job_.seq, 3));
        else print(QString("%1  %2 %3 %4 ms").arg(job_.seq, 3).arg(ipOf(e.a).leftJustified(15), nameOf(e.a).leftJustified(5)).arg(ms));
        if (e.type == Ev::Reply || job_.seq >= 30) { print("Trace complete."); job_.active = false; }
        return;
    }
    if (e.type == Ev::Reply) {
        ++job_.got;
        job_.sum += e.value;
        job_.best = std::min(job_.best, e.value);
        job_.worst = std::max(job_.worst, e.value);
        print(QString("Reply from %1: seq=%2 time=%3 ms").arg(ipOf(e.a)).arg(job_.seq).arg(ms));
    } else {
        print(QString("Request timed out (seq=%1)").arg(job_.seq));
    }
    if (job_.seq >= job_.count) {
        print(QString("%1 sent, %2 received, %3% loss").arg(job_.count).arg(job_.got)
                  .arg(100 * (job_.count - job_.got) / job_.count));
        if (job_.got)
            print(QString("round trip min/avg/max = %1/%2/%3 ms").arg(qRound(job_.best))
                      .arg(qRound(job_.sum / job_.got)).arg(qRound(job_.worst)));
        job_.active = false;
    }
}

// ---- what is inside a packet ----
void Controller::closePacket()
{
    packet_.clear();
    emit packetChanged();
}

void Controller::inspect(int uid)
{
    const Packet *p = nullptr;
    for (const auto &x : sim.flying)
        if (x.uid == uid) p = &x;
    if (!p) return;
    const QVariantMap s = strings();
    QVariantList layers;
    auto row = [](const QString &k, const QString &v) { return QVariant(QStringList{k, v}); };
    auto layer = [&layers](const QString &name, const QVariantList &rows) {
        layers << QVariantMap{{"name", name}, {"rows", rows}};
    };
    auto mac = [this](int id) { return QString::fromStdString(sim.net.mac(id)); };
    const Link *l = sim.net.link(p->link);
    layer("Ethernet", {row("Src MAC", mac(p->from)), row("Dst MAC", mac(p->to)),
                       row("Hop", nameOf(p->from) + " → " + nameOf(p->to)),
                       row("Link", QString("cost %1, %2").arg(l ? l->weight : 0).arg(l && l->half ? "half-duplex" : "full-duplex"))});
    QString title;
    if (p->kind == Kind::Lsa) {
        title = "OSPF LSA";
        const Link *about = sim.net.link(p->about);
        layer("IP", {row("Src", ipOf(p->from)), row("Dst", "224.0.0.5"), row("Protocol", "OSPF (89)"), row("TTL", "1")});
        layer("OSPF", {row("Link", about ? nameOf(about->a) + " – " + nameOf(about->b) : "-"),
                       row("Sequence", QString::number(p->state.seq)), row("State", p->state.up ? "up" : "down"),
                       row("Cost", QString::number(p->state.cost))});
    } else if (p->kind == Kind::Rip) {
        title = "RIP update";
        layer("IP", {row("Src", ipOf(p->from)), row("Dst", "224.0.0.9"), row("TTL", "1")});
        layer("UDP", {row("Ports", "520 → 520")});
        QVariantList rows;
        for (const auto &[dst, hops] : p->vector) {
            if (rows.size() >= 6) break;
            rows << row(nameOf(dst), hops >= RipInfinity ? "16 (unreachable)" : QString::number(hops) + " hops");
        }
        rows << row("Entries", QString::number(p->vector.size()));
        layer("RIP", rows);
    } else {
        const bool icmp = p->kind == Kind::Echo || p->kind == Kind::EchoReply || p->kind == Kind::TimeExceeded;
        int mode = 1;
        for (const auto &f : sim.flows)
            if (f.id == p->flow) mode = int(f.mode);
        layer("IP", {row("Src", ipOf(p->src) + "  " + nameOf(p->src)), row("Dst", ipOf(p->dst) + "  " + nameOf(p->dst)),
                     row("TTL", QString::number(p->ttl)), row("Protocol", icmp ? "ICMP (1)" : mode ? "TCP (6)" : "UDP (17)"),
                     row("Length", QString::number(p->bytes - 20))});
        if (icmp) {
            title = p->kind == Kind::Echo ? "ICMP echo request" : p->kind == Kind::EchoReply ? "ICMP echo reply" : "ICMP time exceeded";
            layer("ICMP", {row("Type", p->kind == Kind::Echo ? "8" : p->kind == Kind::EchoReply ? "0" : "11")});
        } else {
            const char *flag = p->kind == Kind::ConnReq ? "SYN" : p->kind == Kind::ConnAck ? "SYN, ACK"
                               : p->kind == Kind::Fin ? "FIN" : p->kind == Kind::Ack ? "ACK" : "PSH";
            title = mode ? QString("TCP ") + flag : "UDP datagram";
            QVariantList rows{row("Ports", p->src == p->from || p->kind == Kind::Data ? "49152 → 80" : "80 → 49152")};
            if (mode) rows << row("Flags", flag) << row(p->kind == Kind::Ack ? "Ack" : "Seq", QString::number(p->seq));
            layer(mode ? "TCP" : "UDP", rows);
            if (p->kind == Kind::Data)
                layer(s["d_payload"].toString(), {row(s["d_bytes"].toString(), QString::number(p->bytes - HeaderBytes)),
                                                  row(s["d_part"].toString(), QString::number(p->seq))});
        }
    }
    packet_ = {{"uid", uid}, {"title", title}, {"layers", layers}};
    paused_ = true;
    emit packetChanged();
    emit paramsChanged();
}

// ---- OSPF against RIP, measured on hidden copies of the network ----
void Controller::runCompare()
{
    QVariantList cold, cut, bytes, cost, hops;
    for (Protocol proto : {Protocol::Ospf, Protocol::Rip}) {
        Sim s(3);
        s.net = sim.net;
        for (auto &n : s.net.nodes) n.up = true;
        for (auto &l : s.net.links) l.up = true;
        s.reset();
        s.setProtocol(proto);
        auto settle = [&s] {
            for (int i = 0; i < 6000 && s.converging(); ++i) { s.step(20); s.events.clear(); }
        };
        double from = s.now;
        s.relearn();
        settle();
        cold << qRound(s.lastChange - from);
        const long long before = s.routingBytes;
        for (int i = 0; i < 1000; ++i) { s.step(20); s.events.clear(); }
        bytes << double(s.routingBytes - before);
        const auto way = s.path(src_, dst_);
        int sum = 0, routers = 0, broken = 0;
        for (size_t i = 0; i + 1 < way.size(); ++i) {
            const Link *l = s.net.between(way[i], way[i + 1]);
            sum += l->weight;
            if (!broken && s.net.node(l->a)->type == Device::Router && s.net.node(l->b)->type == Device::Router)
                broken = l->id;
        }
        for (int v : way) routers += s.net.node(v)->type == Device::Router;
        cost << sum;
        hops << routers;
        from = s.now;
        if (broken) {
            s.setLinkUp(broken, false);
            settle();
        }
        cut << qRound(broken ? s.lastChange - from : 0);
    }
    compare_ = {{"cold", cold}, {"cut", cut}, {"bytes", bytes}, {"cost", cost}, {"hops", hops}};
    emit compareChanged();
}
