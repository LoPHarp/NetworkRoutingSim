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
    bursts.clear();
    log_.clear();
    history_.clear();
    useful_.clear(); overhead_.clear(); delay_.clear(); okRate_.clear(); lostRate_.clear();
    live_.clear();
    explainStart = -1;
    sampleClock_ = 0;
    selNode_ = selLink_ = 0;
    if (!sim.net.node(src_) && !sim.net.nodes.empty()) src_ = sim.net.nodes.front().id;
    if (!sim.net.node(dst_) && !sim.net.nodes.empty()) dst_ = sim.net.nodes.back().id;
    emit topologyReset();
    emit selectionChanged();
    emit paramsChanged();
    emit statsChanged();
    analysisTimer_.start();
}

void Controller::generate(int regions, int perRegion)
{
    sim.net.generate(regions, perRegion, rng_);
    src_ = 2;
    dst_ = int(sim.net.nodes.size()) * 5 / 9;
    restart();
}

void Controller::edited()
{
    // transfers were stopped before the edit; every router gets the new map
    const double now = sim.now;
    sim.reset();
    sim.now = now;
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
    emit statsChanged();
}

QVariantMap Controller::linkInfo() const
{
    const Link *l = sim.net.link(selLink_);
    if (!l) return {};
    return {{"a", l->a}, {"b", l->b}, {"weight", l->weight}, {"half", l->half}};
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
    return sim.routes(src_).pathTo(dst_);
}

QVariantList Controller::table()
{
    QVariantList rows;
    if (!selNode_) return rows;
    const Routes &r = sim.routes(selNode_);
    for (const auto &n : sim.net.nodes) {
        const auto path = r.pathTo(n.id);
        if (path.size() < 2) continue;
        QStringList p;
        for (int v : path) p << QString::number(v);
        rows << QVariantMap{{"dst", n.id}, {"next", path[1]}, {"path", p.join(" › ")}, {"metric", r.dist[n.id]}};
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

void Controller::tick(double ms)
{
    if (!paused_) {
        const double dt = ms * speed_;
        if (traffic_ && (trafficClock_ += dt) > 260 && sim.net.nodes.size() > 1 && sim.activeFlows() < 14) {
            trafficClock_ = 0;
            const auto &ns = sim.net.nodes;
            sim.send(ns[rng_() % ns.size()].id, ns[rng_() % ns.size()].id, Mode(rng_() % 2),
                     600 + int(rng_() % 2400), mtu_, window_, true);
        }
        if (chaos_ && (chaosClock_ += dt) > 2600 && !sim.net.links.empty()) {
            chaosClock_ = 0;
            std::vector<int> broken;
            for (const auto &l : sim.net.links)
                if (!l.up) broken.push_back(l.id);
            if (broken.size() >= 3 || (!broken.empty() && rng_() % 2))
                sim.setLinkUp(broken[rng_() % broken.size()], true);
            else
                sim.setLinkUp(sim.net.links[rng_() % sim.net.links.size()].id, false);
        }
        sim.step(dt);
        drain();
        if ((sampleClock_ += dt) >= 250) { sample(sampleClock_); sampleClock_ = 0; }
    }
    const double now = clock();
    bursts.erase(std::remove_if(bursts.begin(), bursts.end(), [now](const Burst &b) { return now - b.born > 0.7; }),
                 bursts.end());
    if ((uiClock_ += ms) >= 250) { uiClock_ = 0; emit statsChanged(); }
    emit frame();
}

void Controller::drain()
{
    if (sim.events.empty()) return;
    const QVariantMap s = strings();
    auto say = [&](const char *key, const Event &e, int args) {
        QString line = s[key].toString();
        if (args & 1) line = line.replace("%1", QString::number(e.flow));
        line.replace("%2", QString::number(e.a)).replace("%3", QString::number(e.b));
        log_.prepend(QString("%1  %2").arg(e.time / 1000.0, 6, 'f', 2).arg(line));
    };
    for (const Event &e : sim.events) {
        if (e.type == Ev::Delivered || e.type == Ev::Lost) {
            const Node *n = sim.net.node(e.type == Ev::Delivered ? e.b : e.b);
            if (n && bursts.size() < 60) bursts.push_back({{n->x, n->y}, clock(), e.type == Ev::Delivered});
        }
        if (e.quiet && e.flow) continue;
        switch (e.type) {
        case Ev::FlowStart: {
            QString line = s["e_start"].toString();
            int total = 0;
            for (const auto &f : sim.flows)
                if (f.id == e.flow) total = f.total;
            log_.prepend(QString("%1  %2").arg(e.time / 1000.0, 6, 'f', 2)
                             .arg(line.arg(e.flow).arg(e.a).arg(e.b).arg(total)));
            break;
        }
        case Ev::Connected: say("e_conn", e, 1); break;
        case Ev::Delivered: say("e_got", e, 1); break;
        case Ev::Lost: {
            static const char *why[] = {"e_noise", "e_queue", "e_noroute", "e_down", "e_ttl"};
            say(why[int(e.why)], e, 1);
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
                for (int v : f.path) p << QString::number(v);
                history_.prepend(QVariantMap{{"id", f.id}, {"src", f.src}, {"dst", f.dst},
                                             {"mode", f.mode == Mode::Virtual ? 1 : 0}, {"time", qRound(f.end - f.start)},
                                             {"service", f.serviceBytes}, {"got", f.delivered}, {"total", f.total},
                                             {"size", f.message}, {"path", p.join(">")}});
            }
            break;
        case Ev::LinkDown: say("e_linkDown", e, 0); break;
        case Ev::LinkUp: say("e_linkUp", e, 0); break;
        case Ev::NodeDown: say("e_nodeDown", e, 0); break;
        case Ev::NodeUp: say("e_nodeUp", e, 0); break;
        case Ev::Converged: say("e_converged", e, 0); break;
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
        names << QString("%1–%2").arg(l->a).arg(l->b);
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
                    .arg(m["id"].toInt()).arg(m["src"].toInt()).arg(m["dst"].toInt())
                    .arg(m["mode"].toInt() ? "virtual" : "datagram").arg(m["time"].toInt())
                    .arg(m["service"].toLongLong()).arg(m["got"].toInt()).arg(m["total"].toInt())
                    .arg(m["size"].toInt()).arg(m["path"].toString()).toUtf8());
    }
}
