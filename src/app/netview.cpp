#include "netview.h"

#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <cmath>

using namespace net;

static const QColor Cyan(45, 226, 230), Blue(77, 159, 255), Pink(255, 61, 142), Amber(255, 190, 60),
    Green(70, 240, 150), Red(255, 76, 86), Violet(160, 120, 255), Dim(90, 112, 150);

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
    zoom_ = std::min((width() - 90) / std::max(200.0, x1 - x0), (height() - 90) / std::max(150.0, y1 - y0));
    zoom_ = std::clamp(zoom_, 0.25, 1.6);
    pan_ = QPointF(width() / 2, height() / 2) - QPointF((x0 + x1) / 2, (y0 + y1) / 2) * zoom_;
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
    const double k = std::clamp(zoom_ * 1.4, 0.85, 1.6);   // size of things
    p->setRenderHint(QPainter::Antialiasing);
    p->setRenderHint(QPainter::SmoothPixmapTransform);

    // grid
    const double step = 60 * zoom_;
    p->setPen(QPen(QColor(40, 70, 120, 38), 1));
    for (double x = std::fmod(pan_.x(), step); x < width(); x += step) p->drawLine(QPointF(x, 0), QPointF(x, height()));
    for (double y = std::fmod(pan_.y(), step); y < height(); y += step) p->drawLine(QPointF(0, y), QPointF(width(), y));

    // soft cloud behind every region
    std::map<int, std::pair<QPointF, int>> regions;
    for (const auto &n : sim.net.nodes) {
        regions[n.region].first += toScreen(n);
        ++regions[n.region].second;
    }
    static const QColor regionColor[] = {Blue, Violet, Cyan, Green, Pink};
    for (const auto &[id, r] : regions)
        glow(p, r.first / r.second, 330 * zoom_, regionColor[unsigned(id) % 5], 0.16);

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
        QColor c = load < 0.5 ? mix(Dim, Amber, load * 2) : mix(Amber, Pink, load * 2 - 1);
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
        p->setPen(QPen(alpha(alive ? c : Red, 0.7), 1));
        p->setBrush(QColor(8, 14, 28, 235));
        p->drawRoundedRect(box, 5 * k, 5 * k);
        p->setBrush(Qt::NoBrush);
        p->setPen(alive ? QColor(210, 226, 255) : Red);
        p->setFont(QFont("Inter", std::max(1, int(8.5 * k)), QFont::DemiBold));
        p->drawText(box, Qt::AlignCenter, QString::number(l.weight));
        if (const int q = sim.queued(l.id); q > 1) {
            p->setPen(Amber);
            p->drawText(QRectF(box.x() - 10, box.bottom(), box.width() + 20, 14 * k), Qt::AlignCenter,
                        QString("▮").repeated(std::min(q / 2, 8)));
        }
    }

    // packets
    for (const Packet &pk : sim.flying) {
        const Node *a = sim.net.node(pk.from), *b = sim.net.node(pk.to);
        if (!a || !b) continue;
        const double f = std::clamp((sim.now - pk.depart) / (pk.arrive - pk.depart), 0.0, 1.0);
        const QPointF p1 = toScreen(*a), p2 = toScreen(*b), d = p2 - p1;
        const double len = std::max(1.0, std::hypot(d.x(), d.y()));
        const QPointF side(-d.y() / len * 4 * k, d.x() / len * 4 * k);   // two directions do not overlap
        const QPointF at = p1 + d * f + side;
        if (pk.kind == Kind::Lsa) {
            const double rr = (4 + 2 * std::sin(t * 12)) * k;
            p->setPen(QPen(alpha(Green, 0.9), 1.4 * k));
            p->drawEllipse(at, rr, rr);
            continue;
        }
        const QColor c = pk.kind == Kind::Data ? Amber : pk.kind == Kind::Ack ? Green
                         : pk.kind == Kind::Fin ? Pink : Violet;
        const double fade = pk.lostAt >= 0 ? 1 - f / std::max(0.05, pk.lostAt) * 0.6 : 1;
        const QPointF tail = p1 + d * std::max(0.0, f - 26 * k / len) + side;
        QLinearGradient g(tail, at);
        g.setColorAt(0, alpha(c, 0));
        g.setColorAt(1, alpha(c, 0.9 * fade));
        p->setPen(QPen(QBrush(g), (pk.kind == Kind::Data ? 5 : 3) * k, Qt::SolidLine, Qt::RoundCap));
        p->drawLine(tail, at);
        glow(p, at, (pk.kind == Kind::Data ? 15 : 10) * k, c, fade);
        p->setPen(Qt::NoPen);
        p->setBrush(alpha(mix(c, Qt::white, 0.5), fade));
        const double r = (pk.kind == Kind::Data ? 4 : 2.8) * k;
        p->drawEllipse(at, r, r);
        p->setBrush(Qt::NoBrush);
    }

    // routers
    for (const auto &n : sim.net.nodes) {
        const QPointF c = toScreen(n);
        const bool isSrc = n.id == app_->srcNode(), isDst = n.id == app_->dstNode();
        const bool seen = settled >= 0 && n.id < int(done.size()) && done[n.id];
        QColor col = !n.up ? Red : isSrc ? Cyan : isDst ? Pink : seen ? Green : Blue;
        const double r = 15 * k;
        glow(p, c, r * (isSrc || isDst || n.id == app_->selectedNode() ? 3.1 : 2.2), col, 0.75);
        QPainterPath hex;
        for (int i = 0; i < 6; ++i) {
            const double a = M_PI / 3 * i + M_PI / 6;
            const QPointF v = c + QPointF(std::cos(a), std::sin(a)) * r;
            i ? hex.lineTo(v) : hex.moveTo(v);
        }
        hex.closeSubpath();
        p->setBrush(QColor(9, 16, 34));
        p->setPen(QPen(col, 2 * k));
        p->drawPath(hex);
        p->setBrush(Qt::NoBrush);
        p->setPen(n.up ? QColor(235, 244, 255) : Red);
        p->setFont(QFont("Inter", std::max(1, int(9 * k)), QFont::Bold));
        p->drawText(QRectF(c.x() - r, c.y() - r, 2 * r, 2 * r), Qt::AlignCenter, n.up ? QString::number(n.id) : "✕");
        if (n.id == app_->selectedNode() || n.id == linkFrom_) {   // turning ring
            QPen ring(Qt::white, 1.5 * k);
            ring.setDashPattern({6, 5});
            ring.setDashOffset(t * 10);
            p->setPen(ring);
            p->drawEllipse(c, r * 1.55, r * 1.55);
        }
        if (seen) {
            p->setPen(Green);
            p->drawText(QRectF(c.x() - 30, c.y() - r - 17 * k, 60, 14 * k), Qt::AlignCenter,
                        QString::number(app_->explainRoutes.dist[n.id]));
        }
    }

    // arrivals and losses
    for (const Burst &b : app_->bursts) {
        const double age = (t - b.born) / 0.7;
        const QColor col = b.good ? Green : Red;
        p->setPen(QPen(alpha(col, 1 - age), 2));
        const double r = (14 + 26 * age) * k;
        p->drawEllipse(toScreen(b.at.x(), b.at.y()), r, r);
    }
}

int NetView::nodeAt(QPointF s) const
{
    for (const auto &n : app_->sim.net.nodes)
        if (QLineF(s, toScreen(n)).length() < 22) return n.id;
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
    } else if (tool == "addNode" && !node) {
        if (sim.net.nodes.size() < 99) {
            app_->stop();
            const QPointF w = toWorld(s);
            sim.net.addNode(w.x(), w.y(), 3);
            app_->edited();
        }
    } else if (tool == "addLink" && node) {
        if (!linkFrom_) linkFrom_ = node;
        else {
            if (linkFrom_ != node && !sim.net.between(linkFrom_, node)) {
                app_->stop();
                sim.net.addLink(linkFrom_, node, 10, false);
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
