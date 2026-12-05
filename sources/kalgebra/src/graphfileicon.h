#pragma once
#include <QApplication>
#include <QIconEngine>
#include <QPainter>
#include <QPainterPath>

// Draw symbolic file icons with the current palette at the requested device scale.
class GraphFileIcon final : public QIconEngine {
public:
    explicit GraphFileIcon(bool save)
        : m_save(save)
    {
    }
    QIconEngine *clone() const override
    {
        return new GraphFileIcon(m_save);
    }
    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State) override
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->translate(rect.topLeft());
        painter->scale(rect.width() / 20.0, rect.height() / 20.0);
        const auto group = mode == QIcon::Disabled ? QPalette::Disabled : QPalette::Active;
        painter->setPen(QPen(QApplication::palette().color(group, QPalette::ButtonText), 1.5, Qt::SolidLine,
            Qt::RoundCap, Qt::RoundJoin));
        painter->setBrush(Qt::NoBrush);
        QPainterPath outline;
        if (m_save) {
            outline.moveTo(3, 2);
            outline.lineTo(15, 2);
            outline.lineTo(18, 5);
            outline.lineTo(18, 18);
            outline.lineTo(3, 18);
            outline.closeSubpath();
            painter->drawPath(outline);
            painter->drawRect(QRectF(6, 2, 7, 5));
            painter->drawRect(QRectF(6, 11, 8, 7));
        } else {
            outline.moveTo(2, 17);
            outline.lineTo(2, 4);
            outline.lineTo(8, 4);
            outline.lineTo(10, 7);
            outline.lineTo(18, 7);
            outline.lineTo(18, 17);
            outline.closeSubpath();
            painter->drawPath(outline);
            painter->drawLine(QPointF(2, 9), QPointF(18, 9));
        }
        painter->restore();
    }
    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        return scaledPixmap(size, mode, state, 1);
    }
    QPixmap scaledPixmap(const QSize &size, QIcon::Mode mode, QIcon::State state, qreal scale) override
    {
        QPixmap result(qCeil(size.width() * scale), qCeil(size.height() * scale));
        result.setDevicePixelRatio(scale);
        result.fill(Qt::transparent);
        QPainter painter(&result);
        paint(&painter, QRect(QPoint(), size), mode, state);
        return result;
    }

private:
    bool m_save;
};
