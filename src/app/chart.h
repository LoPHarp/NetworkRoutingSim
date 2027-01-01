#pragma once
#include <QQuickPaintedItem>
#include <QPainter>
#include <QPainterPath>
#include <QVariantList>
#include <QLinearGradient>
#include <cmath>

// A small glowing chart: lines or bars. New data glides in instead of jumping.
class Chart : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(QString title MEMBER title_ NOTIFY changed)
    Q_PROPERTY(QVariantList a MEMBER a_ NOTIFY changed)
    Q_PROPERTY(QVariantList b MEMBER b_ NOTIFY changed)
    Q_PROPERTY(QString nameA MEMBER nameA_ NOTIFY changed)
    Q_PROPERTY(QString nameB MEMBER nameB_ NOTIFY changed)
    Q_PROPERTY(QVariantList labels MEMBER labels_ NOTIFY changed)
    Q_PROPERTY(bool bars MEMBER bars_ NOTIFY changed)
    Q_PROPERTY(QColor colorA MEMBER colorA_ NOTIFY changed)
    Q_PROPERTY(QColor colorB MEMBER colorB_ NOTIFY changed)
public:
    explicit Chart(QQuickItem *parent = nullptr) : QQuickPaintedItem(parent)
    {
        setRenderTarget(QQuickPaintedItem::FramebufferObject);
        setAntialiasing(true);
        connect(this, &Chart::changed, this, [this] { update(); });
    }

    void paint(QPainter *p) override
    {
        p->setRenderHint(QPainter::Antialiasing);
        const double w = width(), h = height();
        p->setFont(QFont("Inter", 9, QFont::DemiBold));
        p->setPen(QColor(214, 228, 255));
        p->drawText(QRectF(10, 6, w - 20, 16), Qt::AlignLeft | Qt::AlignVCenter, title_);

        // legend with the latest value of each line
        double right = w - 10;
        auto legend = [&](const QString &name, const QVariantList &d, QColor c) {
            if (name.isEmpty()) return;
            const QString text = labels_.isEmpty() && !d.isEmpty() ? name + " " + number(d.last().toDouble()) : name;
            const double tw = p->fontMetrics().horizontalAdvance(text);
            p->setPen(c);
            p->drawText(QRectF(right - tw, 22, tw + 2, 14), Qt::AlignRight, text);
            right -= tw + 12;
        };
        p->setFont(QFont("Inter", 8));
        legend(nameB_, b_, colorB_);
        legend(nameA_, a_, colorA_);

        double top = 0;
        for (const auto &v : a_) top = std::max(top, v.toDouble());
        for (const auto &v : b_) top = std::max(top, v.toDouble());
        top = nice(bars_ ? std::max(top, 10.0) : top);
        const QRectF r(38, 40, w - 48, h - (labels_.isEmpty() ? 48 : 58));
        p->setFont(QFont("Inter", 7));
        for (int i = 0; i <= 3; ++i) {
            const double y = r.bottom() - r.height() * i / 3;
            p->setPen(QColor(70, 100, 150, 60));
            p->drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
            p->setPen(QColor(130, 150, 185));
            p->drawText(QRectF(0, y - 7, r.left() - 5, 14), Qt::AlignRight | Qt::AlignVCenter, number(top * i / 3));
        }
        if (a_.isEmpty()) return;

        if (bars_) {
            const double slot = r.width() / std::max<int>(6, a_.size());
            for (int i = 0; i < a_.size(); ++i) {
                const double bh = r.height() * a_[i].toDouble() / top;
                const QRectF bar(r.left() + slot * i + slot * 0.2, r.bottom() - bh, slot * 0.6, bh);
                QLinearGradient g(bar.topLeft(), bar.bottomLeft());
                g.setColorAt(0, colorA_);
                QColor low = colorA_;
                low.setAlphaF(0.15);
                g.setColorAt(1, low);
                p->setPen(Qt::NoPen);
                p->setBrush(g);
                p->drawRoundedRect(bar, 3, 3);
                p->setPen(QColor(150, 170, 205));
                if (i < labels_.size())
                    p->drawText(QRectF(r.left() + slot * i - 5, r.bottom() + 3, slot + 10, 12), Qt::AlignCenter,
                                labels_[i].toString());
            }
            return;
        }
        // x axis labels for the analysis charts
        const bool live = labels_.isEmpty();
        const int n = live ? 80 : int(labels_.size());
        if (!live) {
            p->setPen(QColor(130, 150, 185));
            for (int i = 0; i < n; i += 2)
                p->drawText(QRectF(r.left() + r.width() * i / (n - 1) - 20, r.bottom() + 3, 40, 12), Qt::AlignCenter,
                            labels_[i].toString());
        }
        auto draw = [&](const QVariantList &d, QColor c) {
            if (d.size() < 2) return;
            QPainterPath line;
            const int shift = live ? n - int(d.size()) : 0;
            QPointF first, last;
            for (int i = 0; i < d.size(); ++i) {
                const QPointF pt(r.left() + r.width() * (i + shift) / (n - 1),
                                 r.bottom() - r.height() * std::min(1.0, d[i].toDouble() / top));
                if (i) line.lineTo(pt);
                else { line.moveTo(pt); first = pt; }
                last = pt;
            }
            QPainterPath area = line;
            area.lineTo(last.x(), r.bottom());
            area.lineTo(first.x(), r.bottom());
            QLinearGradient g(0, r.top(), 0, r.bottom());
            QColor c1 = c, c0 = c;
            c1.setAlphaF(0.28);
            c0.setAlphaF(0.0);
            g.setColorAt(0, c1);
            g.setColorAt(1, c0);
            p->fillPath(area, g);
            QColor soft = c;
            soft.setAlphaF(0.22);
            p->strokePath(line, QPen(soft, 6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p->strokePath(line, QPen(c, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p->setPen(Qt::NoPen);
            p->setBrush(c);
            p->drawEllipse(last, 2.8, 2.8);
        };
        draw(a_, colorA_);
        draw(b_, colorB_);
    }

signals:
    void changed();

private:
    static double nice(double v)
    {
        if (v <= 0) return 1;
        const double e = std::pow(10, std::floor(std::log10(v)));
        for (double m : {1.0, 1.5, 2.0, 3.0, 5.0, 6.0, 10.0})
            if (v <= m * e) return m * e;
        return v;
    }
    static QString number(double v)
    {
        if (v >= 10000) return QString::number(v / 1000, 'f', 0) + "k";
        if (v >= 1000) return QString::number(v / 1000, 'f', 1) + "k";
        return QString::number(v, 'f', v < 10 && v != std::floor(v) ? 1 : 0);
    }

    QString title_, nameA_, nameB_;
    QVariantList a_, b_, labels_;
    bool bars_ = false;
    QColor colorA_{45, 226, 230}, colorB_{255, 61, 142};
};
