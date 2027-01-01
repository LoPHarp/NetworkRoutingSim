#pragma once
#include "controller.h"

#include <QQuickPaintedItem>
#include <QHash>
#include <QPixmap>

// The map of the network: drawing and mouse editing.
class NetView : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(Controller *app MEMBER app_ WRITE setApp)
public:
    explicit NetView(QQuickItem *parent = nullptr);
    void setApp(Controller *app);
    void paint(QPainter *p) override;
    Q_INVOKABLE void fit();

protected:
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    void geometryChange(const QRectF &n, const QRectF &o) override;
#endif

private:
    Controller *app_ = nullptr;
    double zoom_ = 1;
    QPointF pan_, press_, grab_;
    int dragNode_ = 0, linkFrom_ = 0;
    bool panning_ = false, moved_ = false, userView_ = false;
    QHash<QRgb, QPixmap> glows_;

    QPointF toScreen(double x, double y) const { return QPointF(x, y) * zoom_ + pan_; }
    QPointF toScreen(const net::Node &n) const { return toScreen(n.x, n.y); }
    QPointF toWorld(QPointF s) const { return (s - pan_) / zoom_; }
    int nodeAt(QPointF s) const;
    int linkAt(QPointF s) const;
    int packetAt(QPointF s) const;
    QPointF packetPos(const net::Packet &p, double *share = nullptr) const;
    double scale() const { return std::clamp(zoom_ * 1.6, 0.95, 1.7); }
    void glow(QPainter *p, QPointF at, double radius, QColor color, double strength = 1);
};
