#include "netview.h"

#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <cmath>

using namespace net;

// Bright neon on dark navy.
static const QColor Cyan(45, 226, 230), Blue(77, 159, 255), Pink(255, 61, 142), Amber(255, 190, 60),
    Green(70, 240, 150), Red(255, 76, 86), Violet(160, 120, 255), Dim(90, 112, 150), Ink(234, 244, 255),
    Card(10, 19, 38);

static QFont mono(double px, bool bold = false)
{
    QFont f("JetBrains Mono");
    f.setPixelSize(std::max(7, int(std::lround(px))));
    f.setBold(bold);
    return f;
}

static QColor alpha(QColor c, double a)
{
    c.setAlphaF(std::clamp(a, 0.0, 1.0));
    return c;
}

static QColor mix(QColor a, QColor b, double t)
{
    t = std::clamp(t, 0.0, 1.0);
    return QColor(int(a.red() + (b.red() - a.red()) * t), int(a.green() + (b.green() - a.green()) * t),
                  int(a.blue() + (b.blue() - a.blue()) * t));
}

// How a device looks right now: its colour, how brightly it is lit, the blink phase.
struct Look { QColor color; double lit; double time; int seed; bool up; };

static void lamps(QPainter *p, QPointF first, double gap, int count, double r, const Look &l)
{
    p->setPen(Qt::NoPen);
    for (int i = 0; i < count; ++i) {
        // a lit device blinks its lamps like a real one
        const bool on = l.up && (l.lit < 0.05 ? i == 0 : std::sin(l.time * 14 + i * 2.1 + l.seed) > -0.35);
        p->setBrush(on ? mix(l.color, Qt::white, 0.35 + 0.5 * l.lit) : alpha(l.color, 0.22));
        p->drawEllipse(first + QPointF(gap * i, 0), r, r);
    }
    p->setBrush(Qt::NoBrush);
}

static QBrush shell(const QRectF &r, const Look &l)
{
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0, mix(QColor(20, 34, 66), l.color, 0.2 + 0.65 * l.lit));
    g.setColorAt(1, mix(QColor(9, 16, 34), l.color, 0.06 + 0.4 * l.lit));
    return g;
}

// A wide flat box with three antennas, a row of lamps and a power mark.
static void drawRouter(QPainter *p, QPointF c, double k, const Look &l)
{
    const QRectF body(c.x() - 22 * k, c.y() - 3 * k, 44 * k, 17 * k);
    const QColor line = mix(l.color, Qt::white, 0.45 * l.lit);
    p->setPen(Qt::NoPen);
    for (int a = -1; a <= 1; ++a) {   // antennas widen towards the foot
        const QPointF foot(c.x() + a * 12 * k, body.top()), tip(c.x() + a * 17 * k, body.top() - 18 * k);
        const QPointF d = tip - foot;
        const double len = std::hypot(d.x(), d.y());
        const QPointF n(-d.y() / len, d.x() / len);
        p->setBrush(line);
        p->drawPolygon(QPolygonF({foot + n * 2.4 * k, tip + n * 1.2 * k, tip - n * 1.2 * k, foot - n * 2.4 * k}));
        p->drawEllipse(tip, 1.3 * k, 1.3 * k);
    }
    p->setBrush(shell(body, l));
    p->setPen(QPen(line, 1.7 * k));
    p->drawRoundedRect(body, 4.5 * k, 4.5 * k);
    p->setBrush(Qt::NoBrush);
    lamps(p, QPointF(body.left() + 8 * k, body.center().y()), 6.2 * k, 4, 1.7 * k, l);
    const QPointF power(body.right() - 8 * k, body.center().y());
    p->setPen(QPen(line, 1.3 * k, Qt::SolidLine, Qt::RoundCap));
    p->drawArc(QRectF(power.x() - 3.4 * k, power.y() - 3.4 * k, 6.8 * k, 6.8 * k), 125 * 16, 290 * 16);
    p->drawLine(power + QPointF(0, -4.6 * k), power + QPointF(0, -0.8 * k));
}

// A low box with a row of ports and two opposite arrows.
static void drawSwitch(QPainter *p, QPointF c, double k, const Look &l)
{
    const QRectF body(c.x() - 22 * k, c.y() - 10 * k, 44 * k, 21 * k);
    const QColor line = mix(l.color, Qt::white, 0.45 * l.lit);
    p->setBrush(shell(body, l));
    p->setPen(QPen(line, 1.7 * k, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p->drawRoundedRect(body, 4.5 * k, 4.5 * k);
    for (int dir : {1, -1}) {
        const double y = c.y() - 3.5 * k - dir * 2.2 * k, tip = c.x() + dir * 10 * k;
        p->drawLine(QPointF(c.x() - dir * 10 * k, y), QPointF(tip, y));
        p->drawLine(QPointF(tip, y), QPointF(tip - dir * 3 * k, y - 2 * k));
        p->drawLine(QPointF(tip, y), QPointF(tip - dir * 3 * k, y + 2 * k));
    }
    p->setBrush(Qt::NoBrush);
    lamps(p, QPointF(body.left() + 7 * k, c.y() + 6 * k), 6 * k, 6, 1.4 * k, l);
}

static void drawPc(QPainter *p, QPointF c, double k, const Look &l)
{
    const QRectF screen(c.x() - 17 * k, c.y() - 17 * k, 34 * k, 23 * k);
    const QColor line = mix(l.color, Qt::white, 0.45 * l.lit);
    p->setBrush(shell(screen, l));
    p->setPen(QPen(line, 1.7 * k, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p->drawRoundedRect(screen, 3.5 * k, 3.5 * k);
    p->drawLine(QPointF(c.x(), screen.bottom()), QPointF(c.x(), screen.bottom() + 5 * k));
    p->drawLine(QPointF(c.x() - 9 * k, screen.bottom() + 5 * k), QPointF(c.x() + 9 * k, screen.bottom() + 5 * k));
    p->setPen(QPen(alpha(line, 0.8), 1.4 * k, Qt::SolidLine, Qt::RoundCap));   // lines of text
    for (int i = 0; i < 3; ++i)
        p->drawLine(QPointF(screen.left() + 5 * k, screen.top() + (6 + 5 * i) * k),
                    QPointF(screen.left() + (i == 1 ? 24 : 17) * k, screen.top() + (6 + 5 * i) * k));
    p->setBrush(Qt::NoBrush);
}

static void drawServer(QPainter *p, QPointF c, double k, const Look &l)
{
    const QColor line = mix(l.color, Qt::white, 0.45 * l.lit);
    for (int i = 0; i < 3; ++i) {
        const QRectF unit(c.x() - 15 * k, c.y() - (18 - 12 * i) * k, 30 * k, 10 * k);
        p->setBrush(shell(unit, l));
        p->setPen(QPen(line, 1.5 * k));
        p->drawRoundedRect(unit, 2.5 * k, 2.5 * k);
        p->setPen(QPen(alpha(line, 0.7), 1.2 * k, Qt::SolidLine, Qt::RoundCap));
        p->drawLine(QPointF(unit.left() + 5 * k, unit.center().y()), QPointF(unit.left() + 13 * k, unit.center().y()));
        p->setBrush(Qt::NoBrush);
        lamps(p, QPointF(unit.right() - 10 * k, unit.center().y()), 4.6 * k, 2, 1.3 * k,
              {l.color, l.lit, l.time, l.seed + i, l.up});
    }
}

NetView::NetView(QQuickItem *parent) : QQuickPaintedItem(parent)
{
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton);
    setRenderTarget(QQuickPaintedItem::FramebufferObject);
    setAntialiasing(true);
}

void NetView::setApp(Controller *app)
{
    app_ = app;
    connect(app, &Controller::frame, this, [this] { update(); });
    connect(app, &Controller::topologyReset, this, [this] { userView_ = false; fit(); });
    fit();
}

void NetView::geometryChange(const QRectF &n, const QRectF &o)
{
    QQuickPaintedItem::geometryChange(n, o);
    if (!userView_) fit();
}

void NetView::fit()
{
    if (!app_ || app_->sim.net.nodes.empty() || width() < 50) return;
    double x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9;
    for (const auto &n : app_->sim.net.nodes) {
        x0 = std::min(x0, n.x); y0 = std::min(y0, n.y);
        x1 = std::max(x1, n.x); y1 = std::max(y1, n.y);
    }
    zoom_ = std::min((width() - 100) / std::max(200.0, x1 - x0), (height() - 150) / std::max(150.0, y1 - y0));
    zoom_ = std::clamp(zoom_, 0.25, 1.6);
    pan_ = QPointF(width() / 2, height() / 2 + 18) - QPointF((x0 + x1) / 2, (y0 + y1) / 2) * zoom_;
    userView_ = false;
    update();
}

void NetView::glow(QPainter *p, QPointF at, double radius, QColor color, double strength)
{
    QPixmap &pm = glows_[color.rgb()];
    if (pm.isNull()) {
        pm = QPixmap(64, 64);
        pm.fill(Qt::transparent);
        QPainter g(&pm);
        QRadialGradient grad(32, 32, 32);
        grad.setColorAt(0, alpha(color, 0.75));
        grad.setColorAt(0.35, alpha(color, 0.28));
        grad.setColorAt(1, alpha(color, 0));
        g.fillRect(pm.rect(), grad);
    }
    p->setOpacity(std::clamp(strength, 0.0, 1.0));
    p->drawPixmap(QRectF(at.x() - radius, at.y() - radius, radius * 2, radius * 2), pm, QRectF(0, 0, 64, 64));
    p->setOpacity(1);
}

void NetView::paint(QPainter *p)
{
    if (!app_) return;
    Sim &sim = app_->sim;
    const double t = app_->clock();
    const double k = scale();   // size of things
    p->setRenderHint(QPainter::Antialiasing);
    p->setRenderHint(QPainter::SmoothPixmapTransform);

    // grid
    const double step = 60 * zoom_;
    p->setPen(QPen(QColor(40, 70, 120, 38), 1));
    for (double x = std::fmod(pan_.x(), step); x < width(); x += step) p->drawLine(QPointF(x, 0), QPointF(x, height()));
    for (double y = std::fmod(pan_.y(), step); y < height(); y += step) p->drawLine(QPointF(0, y), QPointF(width(), y));

    // every regional network gets its own labelled area
    std::map<int, QRectF> regions;
    for (const auto &n : sim.net.nodes) {
        const QPointF c = toScreen(n);
        const QRectF r(c.x() - 34, c.y() - 34, 68, 72);
        auto it = regions.find(n.region);
        if (it == regions.end()) regions.emplace(n.region, r);
        else it->second = it->second.united(r);
    }
    static const QColor regionColor[] = {Blue, Violet, Cyan, Amber, Pink};
    for (const auto &[id, r] : regions) {
        if (!app_->zones() || id > 4 || (id == 3 && r.width() < 90)) continue;
        const QColor c = regionColor[unsigned(id) % 5];
        p->setPen(QPen(alpha(c, 0.45), 1));
        p->setBrush(alpha(c, 0.07));
        p->drawRoundedRect(r, 16, 16);
        p->setBrush(Qt::NoBrush);
        p->setPen(alpha(c, 0.85));
        p->setFont(mono(10, true));
        p->drawText(r.adjusted(12, 8, -8, -8), Qt::AlignLeft | Qt::AlignTop, QString("LAN %1").arg(id + 1));
    }

    // which cables are on the chosen route
    const std::vector<int> path = app_->highlightPath();
    auto onPath = [&path](const Link &l) {
        for (size_t i = 0; i + 1 < path.size(); ++i)
            if ((path[i] == l.a && path[i + 1] == l.b) || (path[i] == l.b && path[i + 1] == l.a))
                return path[i] == l.a ? 1 : -1;
        return 0;
    };

    // Dijkstra playback
    int settled = -1;
    std::vector<bool> done;
    if (app_->explainStart >= 0) {
        const Routes &r = app_->explainRoutes;
        settled = std::min<int>(int((t - app_->explainStart) * 4) + 1, int(r.order.size()));
        done.assign(r.dist.size(), false);
        for (int i = 0; i < settled; ++i) done[r.order[i]] = true;
    }

    // cables
    for (const auto &l : sim.net.links) {
        const Node *a = sim.net.node(l.a), *b = sim.net.node(l.b);
        const QPointF p1 = toScreen(*a), p2 = toScreen(*b);
        const bool alive = sim.net.usable(l);
        const double load = sim.linkLoad[l.id];
        QColor c = load < 0.5 ? mix(Dim, Amber, load * 2) : mix(Amber, Red, load * 2 - 1);
        const int route = settled < 0 ? onPath(l) : 0;
        bool tree = false;
        if (settled >= 0) {
            const auto &r = app_->explainRoutes;
            tree = (l.b < int(done.size()) && done[l.b] && r.parent[l.b] == l.a)
                   || (l.a < int(done.size()) && done[l.a] && r.parent[l.a] == l.b);
            if (tree) c = Green;
        }
        if (!alive) {
            const QPointF mid = (p1 + p2) / 2, gap = (p2 - p1) * 0.09;
            p->setPen(QPen(alpha(Red, 0.65), 2 * k, Qt::DashLine, Qt::RoundCap));
            p->drawLine(p1, mid - gap);
            p->drawLine(mid + gap, p2);
            for (int s = 0; s < 2; ++s) {   // sparks at the torn ends
                const QPointF end = s ? mid + gap : mid - gap;
                glow(p, end, (10 + 5 * std::sin(t * 13 + s * 2 + l.id)) * k, Red, 0.9);
            }
        } else {
            QPen pen(alpha(c, 0.16 + 0.2 * load), (9 + 7 * load) * k, Qt::SolidLine, Qt::RoundCap);
            if (route || tree) pen = QPen(alpha(tree ? Green : Cyan, 0.24), 13 * k, Qt::SolidLine, Qt::RoundCap);
            p->setPen(pen);
            p->drawLine(p1, p2);
            pen = QPen(alpha(c, 0.8), (1.6 + 1.6 * load) * k, Qt::SolidLine, Qt::RoundCap);
            if (l.half) pen.setDashPattern({5, 4});
            if (tree) pen.setColor(Green);
            p->setPen(pen);
            p->drawLine(p1, p2);
            if (route) {   // light running along the route, in its direction
                QPen run(Cyan, 2.8 * k, Qt::SolidLine, Qt::RoundCap);
                run.setDashPattern({2, 5});
                run.setDashOffset(-route * t * 14);
                p->setPen(run);
                p->drawLine(p1, p2);
            }
        }
        if (l.id == app_->selectedLink()) {
            p->setPen(QPen(Qt::white, 1.5 * k, Qt::DotLine));
            p->drawLine(p1, p2);
        }
        // weight label
        const QPointF mid = (p1 + p2) / 2;
        const QRectF box(mid.x() - 11 * k, mid.y() - 8 * k, 22 * k, 16 * k);
        if (!app_->addresses()) {   // addresses need the room
            p->setPen(QPen(alpha(alive ? c : Red, 0.7), 1));
            p->setBrush(QColor(8, 14, 28, 235));
            p->drawRoundedRect(box, 5 * k, 5 * k);
            p->setBrush(Qt::NoBrush);
            p->setPen(alive ? Ink : Red);
            p->setFont(mono(10 * k));
            p->drawText(box, Qt::AlignCenter, QString::number(l.weight));
        }
        if (const int q = sim.queued(l.id); q > 1) {
            p->setPen(Amber);
            p->drawText(QRectF(box.x() - 10, box.bottom(), box.width() + 20, 14 * k), Qt::AlignCenter,
                        QString("▮").repeated(std::min(q / 2, 8)));
        }
    }

    // packets
    for (const Packet &pk : sim.flying) {
        if (!sim.net.node(pk.from) || !sim.net.node(pk.to)) continue;
        double f = 0;
        const QPointF at = packetPos(pk, &f);
        const QPointF p1 = toScreen(*sim.net.node(pk.from)), d = toScreen(*sim.net.node(pk.to)) - p1;
        const double len = std::max(1.0, std::hypot(d.x(), d.y()));
        const QPointF side(-d.y() / len * 4 * k, d.x() / len * 4 * k);
        if (pk.uid == app_->inspected()) {
            p->setPen(QPen(Qt::white, 1.5 * k, Qt::DashLine));
            p->drawEllipse(at, 14 * k, 14 * k);
        }
        if (pk.kind == Kind::Lsa || pk.kind == Kind::Rip) {   // routing news: a small ring
            p->setPen(QPen(Green, 1.5 * k));
            p->drawEllipse(at, 3.6 * k, 3.6 * k);
            continue;
        }
        const bool echo = pk.kind == Kind::Echo || pk.kind == Kind::EchoReply || pk.kind == Kind::TimeExceeded;
        const QColor c = pk.kind == Kind::Data ? Amber : pk.kind == Kind::Ack ? Green : echo ? Cyan
                         : pk.kind == Kind::Fin ? Pink : Violet;
        const double fade = pk.lostAt >= 0 ? 1 - f / std::max(0.05, pk.lostAt) * 0.6 : 1;
        const QPointF tail = p1 + d * std::max(0.0, f - 24 * k / len) + side;
        QLinearGradient g(tail, at);
        g.setColorAt(0, alpha(c, 0));
        g.setColorAt(1, alpha(c, 0.7 * fade));
        p->setPen(QPen(QBrush(g), 3 * k, Qt::SolidLine, Qt::RoundCap));
        p->drawLine(tail, at);
        glow(p, at, (pk.kind == Kind::Data ? 17 : 12) * k, c, fade);
        p->setPen(QPen(alpha(Card, fade), 1));
        p->setBrush(alpha(c, fade));
        if (pk.kind == Kind::Data) {   // an envelope
            const QRectF env(at.x() - 7 * k, at.y() - 5 * k, 14 * k, 10 * k);
            p->drawRoundedRect(env, 2 * k, 2 * k);
            p->setPen(QPen(alpha(Card, fade), 1.2 * k));
            p->drawLine(env.topLeft(), QPointF(at.x(), at.y() + 1 * k));
            p->drawLine(env.topRight(), QPointF(at.x(), at.y() + 1 * k));
        } else if (pk.kind == Kind::Ack || echo) {   // a dot
            p->drawEllipse(at, 3.6 * k, 3.6 * k);
        } else {   // connection control: a diamond
            const double r = 5 * k;
            p->drawPolygon(QPolygonF({at + QPointF(0, -r), at + QPointF(r, 0), at + QPointF(0, r), at + QPointF(-r, 0)}));
        }
        p->setBrush(Qt::NoBrush);
    }

    // devices
    for (const auto &n : sim.net.nodes) {
        const QPointF c = toScreen(n);
        const bool isSrc = n.id == app_->srcNode(), isDst = n.id == app_->dstNode();
        const bool seen = settled >= 0 && n.id < int(done.size()) && done[n.id];
        QColor col = n.type == Device::Router ? Blue : n.type == Device::Switch ? Violet
                     : n.type == Device::Pc ? QColor(90, 200, 255) : QColor(190, 130, 255);
        double lit = n.id == app_->selectedNode() ? 0.35 : 0;
        if (isSrc) { col = Cyan; lit = 0.55; }
        if (isDst) { col = Pink; lit = 0.55; }
        if (seen) { col = Green; lit = 0.6; }
        bool lost = false;
        if (auto it = app_->glows.find(n.id); it != app_->glows.end()) {
            const double fresh = 1 - (t - it->second.born) / 0.6;
            if (fresh > 0) {
                lost = it->second.kind == Flash::Lost;
                col = lost ? Red : it->second.kind == Flash::Delivered ? Green : Amber;
                lit = std::max(lit, fresh);
            }
        }
        if (!n.up) { col = Red; lit = 0; }
        glow(p, c, (32 + 26 * lit) * k, col, 0.3 + 0.65 * lit);
        const Look look{col, lit, t, n.id, n.up};
        switch (n.type) {
        case Device::Router: drawRouter(p, c, k, look); break;
        case Device::Switch: drawSwitch(p, c, k, look); break;
        case Device::Pc: drawPc(p, c, k, look); break;
        case Device::Server: drawServer(p, c, k, look); break;
        }
        if (!n.up || lost) {   // trouble is a cross too, not only red
            p->setPen(QPen(Red, 2.4 * k, Qt::SolidLine, Qt::RoundCap));
            const QPointF u = c + QPointF(21 * k, -15 * k);
            p->drawLine(u + QPointF(-4 * k, -4 * k), u + QPointF(4 * k, 4 * k));
            p->drawLine(u + QPointF(-4 * k, 4 * k), u + QPointF(4 * k, -4 * k));
        }

        const QString name = QString::fromStdString(sim.net.name(n.id)) + (isSrc ? " ▲" : isDst ? " ▼" : "");
        p->setFont(mono(10 * k, true));
        const double w = p->fontMetrics().horizontalAdvance(name) + 8 * k;
        const QRectF tag(c.x() - w / 2, c.y() + 17 * k, w, 13 * k);
        p->setPen(Qt::NoPen);
        p->setBrush(isSrc || isDst ? (isSrc ? Cyan : Pink) : QColor(8, 14, 28, 220));
        p->drawRoundedRect(tag, 4 * k, 4 * k);
        p->setBrush(Qt::NoBrush);
        p->setPen(isSrc || isDst ? QColor(3, 18, 26) : Ink);
        p->drawText(tag, Qt::AlignCenter, name);
        if (app_->addresses()) {
            p->setFont(mono(8.5 * k));
            p->setPen(QColor(142, 166, 207));
            p->drawText(QRectF(c.x() - 60, tag.bottom() + 1, 120, 12 * k), Qt::AlignCenter,
                        QString::fromStdString(sim.net.ip(n.id)));
        }

        if (n.id == app_->selectedNode() || n.id == linkFrom_) {   // turning ring
            QPen ring(Qt::white, 1.4 * k);
            ring.setDashPattern({6, 5});
            ring.setDashOffset(t * 10);
            p->setPen(ring);
            p->drawEllipse(c, 31 * k, 31 * k);
        }
        if (seen) {
            p->setPen(Green);
            p->drawText(QRectF(c.x() - 30, c.y() - 36 * k, 60, 12 * k), Qt::AlignCenter,
                        QString::number(app_->explainRoutes.dist[n.id]));
        }
    }
}

QPointF NetView::packetPos(const Packet &pk, double *share) const
{
    const Node *a = app_->sim.net.node(pk.from), *b = app_->sim.net.node(pk.to);
    if (!a || !b) return {-1e9, -1e9};
    const double f = std::clamp((app_->sim.now - pk.depart) / (pk.arrive - pk.depart), 0.0, 1.0);
    if (share) *share = f;
    const QPointF p1 = toScreen(*a), d = toScreen(*b) - p1;
    const double len = std::max(1.0, std::hypot(d.x(), d.y()));
    // two directions do not overlap
    return p1 + d * f + QPointF(-d.y() / len, d.x() / len) * 4 * scale();
}

int NetView::packetAt(QPointF s) const
{
    for (const auto &p : app_->sim.flying)
        if (QLineF(s, packetPos(p)).length() < 13) return p.uid;
    return 0;
}

int NetView::nodeAt(QPointF s) const
{
    for (const auto &n : app_->sim.net.nodes)
        if (QLineF(s, toScreen(n)).length() < 24 * scale()) return n.id;
    return 0;
}

int NetView::linkAt(QPointF s) const
{
    int best = 0;
    double bestD = 9;
    for (const auto &l : app_->sim.net.links) {
        const QPointF a = toScreen(*app_->sim.net.node(l.a)), b = toScreen(*app_->sim.net.node(l.b)), d = b - a;
        const double t = std::clamp(QPointF::dotProduct(s - a, d) / std::max(1.0, QPointF::dotProduct(d, d)), 0.0, 1.0);
        const double dist = QLineF(s, a + d * t).length();
        if (dist < bestD) { bestD = dist; best = l.id; }
    }
    return best;
}

void NetView::mousePressEvent(QMouseEvent *e)
{
    if (!app_) return;
    Sim &sim = app_->sim;
    const QPointF s = e->position();
    press_ = s;
    moved_ = false;
    if (e->button() == Qt::LeftButton && app_->toolName() == "select" && !nodeAt(s))
        if (const int uid = packetAt(s)) { app_->inspect(uid); update(); return; }
    const int node = nodeAt(s), link = node ? 0 : linkAt(s);
    QString tool = app_->toolName();
    if (e->button() == Qt::RightButton) tool = "cut";

    if (tool == "cut") {
        if (node) sim.setNodeUp(node, !sim.net.node(node)->up);
        else if (link) sim.setLinkUp(link, !sim.net.link(link)->up);
    } else if (tool == "erase") {
        if (node || link) {
            app_->stop();
            if (node) sim.net.removeNode(node);
            else sim.net.removeLink(link);
            linkFrom_ = 0;
            app_->select(0, 0);
            app_->edited();
        }
    } else if (tool.startsWith("add") && tool != "addLink" && !node) {
        if (sim.net.nodes.size() < 99) {
            app_->stop();
            const QPointF w = toWorld(s);
            sim.net.addNode(w.x(), w.y(), 3, tool == "addSwitch" ? Device::Switch : tool == "addPc" ? Device::Pc
                                             : tool == "addServer" ? Device::Server : Device::Router);
            app_->edited();
        }
    } else if (tool == "addLink" && node) {
        if (!linkFrom_) linkFrom_ = node;
        else {
            // a computer or a server has a single network card
            auto full = [&sim](int id) { return sim.net.node(id)->host() && !sim.net.linksOf(id).empty(); };
            if (linkFrom_ != node && !sim.net.between(linkFrom_, node) && !full(linkFrom_) && !full(node)) {
                app_->stop();
                const bool access = sim.net.node(linkFrom_)->type != Device::Router || sim.net.node(node)->type != Device::Router;
                sim.net.addLink(linkFrom_, node, access ? 1 : 10, false);
                app_->edited();
            }
            linkFrom_ = 0;
        }
    } else {
        if (node) {
            dragNode_ = node;
            grab_ = toScreen(*sim.net.node(node)) - s;
            app_->select(node, 0);
        } else if (link) {
            app_->select(0, link);
        } else {
            panning_ = true;
            grab_ = pan_ - s;
        }
    }
    update();
}

void NetView::mouseMoveEvent(QMouseEvent *e)
{
    const QPointF s = e->position();
    if (QLineF(s, press_).length() > 4) moved_ = true;
    if (!moved_) return;
    if (dragNode_) {
        if (Node *n = app_->sim.net.node(dragNode_)) {
            const QPointF w = toWorld(s + grab_);
            n->x = w.x();
            n->y = w.y();
        }
    } else if (panning_) {
        pan_ = s + grab_;
        userView_ = true;
    }
    update();
}

void NetView::mouseReleaseEvent(QMouseEvent *)
{
    if (panning_ && !moved_) app_->select(0, 0);
    dragNode_ = 0;
    panning_ = false;
}

void NetView::wheelEvent(QWheelEvent *e)
{
    const QPointF before = toWorld(e->position());
    zoom_ = std::clamp(zoom_ * std::pow(1.0015, e->angleDelta().y()), 0.25, 3.0);
    pan_ = e->position() - before * zoom_;
    userView_ = true;
    update();
}
