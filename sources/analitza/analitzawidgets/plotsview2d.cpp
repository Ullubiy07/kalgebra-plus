/*************************************************************************************
 *  Copyright (C) 2007-2008 by Aleix Pol <aleixpol@kde.org>                          *
 *  Copyright (C) 2012-2013 by Percy Camilo T. Aucahuasi <percy.camilo.ta@gmail.com> *
 *                                                                                   *
 *  This program is free software; you can redistribute it and/or                    *
 *  modify it under the terms of the GNU General Public License                      *
 *  as published by the Free Software Foundation; either version 2                   *
 *  of the License, or (at your option) any later version.                           *
 *                                                                                   *
 *  This program is distributed in the hope that it will be useful,                  *
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of                   *
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the                    *
 *  GNU General Public License for more details.                                     *
 *                                                                                   *
 *  You should have received a copy of the GNU General Public License                *
 *  along with this program; if not, write to the Free Software                      *
 *  Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA   *
 *************************************************************************************/

#include "plotsview2d.h"
#include "scalarintersections_p.h"

#include <QSvgGenerator>
#include <QList>
#include <QFile>
#include <QDebug>
#include <QTimer>
#include <QTabWidget>
#include <QPropertyAnimation>
#include <QItemSelectionModel>
#include <QCoreApplication>
#include <QApplication>
#include <QClipboard>
#include <QNativeGestureEvent>
#include <QSet>
#include <QFontMetricsF>
#include <QFocusEvent>

#include <analitza/analyzer.h>
#include <analitzaplot/plotsmodel.h>
#include <analitzaplot/planecurve.h>
#include <cmath>
#include <limits>

using namespace Analitza;

PlotsView2D::PlotsView2D(QWidget *parent)
    : QWidget(parent)
    , Plotter2D(size())
    , valid(false)
    , mode(None)
    , m_framed(false)
    , m_readonly(false)
    , m_selection(nullptr)
{
    this->setFocusPolicy(Qt::ClickFocus);
    this->setCursor(Qt::OpenHandCursor);
    
    this->setMouseTracking(!m_readonly);
    this->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    this->setMinimumSize(128, 128);
    
    //BEGIN setup plotter2d grid
    defViewport = QRectF(QPointF(-8.75, 8.75), QSizeF(17.5, -17.5));
    resetViewport();
    
    //colors
    QColor bgcolor = palette().color(QPalette::Base);
    setBackgroundColor(bgcolor);
    
    QColor gridcolor = palette().color(QPalette::Midlight);
    setGridColor(gridcolor);
    setShowMinorGrid(true);
    //END
    
    this->setAutoFillBackground(false);

    if (qEnvironmentVariableIsSet("KALGEBRA_START_2D")) {
        if (auto *tabs = qobject_cast<QTabWidget *>(parent)) {
            QTimer::singleShot(0, this, [this, tabs] {
                if (tabs->indexOf(this) >= 0) {
                    tabs->setCurrentWidget(this);
                    setFocus();
                }
            });
        }
    }
}

PlotsView2D::~PlotsView2D() {}

void PlotsView2D::paintEvent(QPaintEvent * )
{
    if (!valid)
    {
        if (m_hasTrace) {
            QPointF point;
            if (std::isfinite(nearestTracePoint(m_traceIndex, toWidget(m_tracePoint), point))) {
                m_tracePoint = point;
            } else {
                m_hasTrace = false;
            }
        }
        updateIntersections();
        const qreal dpr = devicePixelRatioF();
        const QSize pixelSize = (QSizeF(size()) * dpr).toSize();
        if (buffer.isNull() || buffer.size() != pixelSize || buffer.devicePixelRatioF() != dpr) {
            buffer = QPixmap(pixelSize);
            buffer.setDevicePixelRatio(dpr);
        }
        buffer.fill(backgroundColor());
    
        drawFunctions(&buffer);

        valid=true;
    }
    QPainter p(this);
    p.drawPixmap(QRect(QPoint(0,0), size()), buffer);
    paintTrace(p);
    
    QPen ccursor;
    
//  finestra.setRenderHint(QPainter::Antialiasing, true);
    
    //NOTE GSOC 2012 better guards : model()->rowCount() > 0 && !mark.isNull() ... si no se cumplen que no dibuje las lineas rojas
    if(!m_readonly && !m_hasTrace && mode==None && !qEnvironmentVariableIsSet("KALGEBRA_HIDE_GUIDES")) {
        //QPointF ultim = toWidget(mark);
        QPointF ultim(cursorPos);
        
        //Draw derivative
        if (!mark.isNull()) 
        {
            ultim = toWidget(mark); // si no es nulo apunto al lugar del punto de pendiente
            
            ccursor.setColor(palette().color(QPalette::Active, QPalette::Link));
            ccursor.setStyle(Qt::SolidLine);
            QLineF sl=slope(mark);
            sl.translate(mark);
            
            p.setPen(ccursor);
            p.setRenderHint(QPainter::Antialiasing, true);
    #ifndef Q_CC_MSVC
            if(!sl.isNull() && !std::isnan(sl.length()))
    #else
            if(!sl.isNull() && !_isnan(sl.length()))
    #endif
                p.drawLine(toWidget(sl));
            p.setRenderHint(QPainter::Antialiasing, false);
        }
        //EOderivative
        
        ccursor.setColor(QColor(0xc0,0,0));
        ccursor.setStyle(Qt::SolidLine);
        
        p.setPen(ccursor);
        p.drawLine(QPointF(0.,ultim.y()), QPointF(size().width(), ultim.y()));
        p.drawLine(QPointF(ultim.x(),0.), QPointF(ultim.x(), size().height()));
        
        int w=p.fontMetrics().boundingRect(m_posText).width()+15, h=p.fontMetrics().height();
        
        if(ultim.x()+w > size().width())
            ultim.setX(size().width()-w);
        if(ultim.y()+h > size().height())
            ultim.setY(size().height()-h);
        if(ultim.y() < 0.)
            ultim.setY(0.);
        
        p.setPen(QPen(Qt::black));
        p.drawText(QPointF(ultim.x()+15., ultim.y()+15.), m_posText);
    } else if(!m_readonly && mode==Selection) {
           //NOTE GSOC 2012 accessibility code, the selection follow system rules :)

//         ccursor.setColor(QColor(0xc0,0,0));
        QColor selcol = QPalette().highlight().color();
        ccursor.setColor(QPalette().highlightedText().color());
        ccursor.setStyle(Qt::SolidLine);
        p.setPen(ccursor);
//         p.setBrush(QColor(0xff,0xff, 0,0x90));
        selcol.setAlpha(0x90);
        p.setBrush(selcol);
        p.drawRect(QRect(press,last));
    }
    
    if(m_framed) {
        QPen bord(Qt::black);
        p.setPen(bord);
        p.drawRect(QRect(QPoint(0,0), size()-QSize(2,2)));
    }
    p.end();
    
//  qDebug() << "xxx2 " << viewport;
}

bool PlotsView2D::event(QEvent *event)
{
    if (event->type() == QEvent::Leave && m_hoveredIntersection >= 0) {
        m_hoveredIntersection = -1;
        update();
    }
    if (event->type() == QEvent::NativeGesture) {
        auto *gesture = static_cast<QNativeGestureEvent *>(event);
        if (gesture->gestureType() == Qt::ZoomNativeGesture) {
            const qreal factor = 1 + gesture->value();
            if (std::isfinite(factor) && factor > 0) {
                scaleViewport(1 / factor, gesture->position().toPoint());
            }
            event->accept();
            return true;
        }
    }
    return QWidget::event(event);
}

void PlotsView2D::wheelEvent(QWheelEvent *e)
{
    const qreal steps = e->pixelDelta().isNull() ? e->angleDelta().y() / 120.0 : e->pixelDelta().y() / 40.0;
    if (qFuzzyIsNull(steps)) {
        e->ignore();
        return;
    }
    const qreal factor = std::pow(0.97, steps);
    if (std::isfinite(factor) && factor > 0) {
        scaleViewport(factor, e->position().toPoint());
    }
    e->accept();
}

namespace {
bool clipTraceSegment(QLineF &line, const QRectF &bounds)
{
    auto outside = [&](const QPointF &point) {
        return (point.x() < bounds.left()           ? 1
                       : point.x() > bounds.right() ? 2
                                                    : 0)
            | (point.y() < bounds.top()           ? 4
                    : point.y() > bounds.bottom() ? 8
                                                  : 0);
    };
    for (int step = 0; step < 8; ++step) {
        const auto a = line.p1();
        const auto b = line.p2();
        if (!std::isfinite(a.x()) || !std::isfinite(a.y()) || !std::isfinite(b.x()) || !std::isfinite(b.y())) {
            return false;
        }
        const int first = outside(a);
        const int second = outside(b);
        if (!(first | second)) {
            return true;
        }
        if (first & second) {
            return false;
        }
        const int side = first ? first : second;
        // Anchor at the opposite endpoint, avoiding cancellation when the
        // clipped endpoint is very far away near an asymptote.
        const QPointF reference = first ? b : a;
        const QPointF other = first ? a : b;
        QPointF clipped;
        if (side & (4 | 8)) {
            const qreal y = side & 4 ? bounds.top() : bounds.bottom();
            clipped = QPointF(
                reference.x() + (other.x() - reference.x()) / (other.y() - reference.y()) * (y - reference.y()), y);
        } else {
            const qreal x = side & 1 ? bounds.left() : bounds.right();
            clipped = QPointF(
                x, reference.y() + (other.y() - reference.y()) / (other.x() - reference.x()) * (x - reference.x()));
        }
        if (first) {
            line.setP1(clipped);
        } else {
            line.setP2(clipped);
        }
    }
    return false;
}
}

PlaneCurve *PlotsView2D::traceCurve(const QModelIndex &index) const
{
    if (!index.isValid() || index.model() != model()) {
        return nullptr;
    }
    auto *curve = dynamic_cast<PlaneCurve *>(index.data(PlotsModel::PlotRole).value<PlotItem *>());
    return curve && curve->isVisible() ? curve : nullptr;
}

qreal PlotsView2D::nearestTracePoint(const QModelIndex &index, const QPointF &position, QPointF &point) const
{
    qreal nearest = std::numeric_limits<qreal>::infinity();
    const auto *curve = traceCurve(index);
    if (!curve) {
        return nearest;
    }
    const auto &points = curve->points();
    const auto jumps = curve->jumps();
    const QSet<int> breaks(jumps.begin(), jumps.end());
    auto consider = [&](const QPointF &candidate) {
        const qreal distance = QLineF(toWidget(candidate), position).length();
        if (std::isfinite(candidate.x()) && std::isfinite(candidate.y()) && distance < nearest) {
            nearest = distance;
            point = candidate;
        }
    };
    for (int i = 0; i < points.size(); ++i) {
        consider(points[i]);
        if (i == 0 || breaks.contains(i)) {
            continue;
        }
        // Project onto the same segments that are actually painted. Never join
        // samples across a domain gap, or evaluate an undefined cursor position.
        const QPointF start = toWidget(points[i - 1]);
        const QPointF delta = toWidget(points[i]) - start;
        const qreal length = std::hypot(delta.x(), delta.y());
        if (!std::isfinite(length) || length == 0) {
            continue;
        }
        const QPointF direction = delta / length;
        const qreal fraction = qBound(qreal(0), QPointF::dotProduct(position - start, direction) / length, qreal(1));
        consider(points[i - 1] * (1 - fraction) + points[i] * fraction);
    }
    return nearest;
}

void PlotsView2D::updateIntersections()
{
    if (!m_intersectionsDirty) {
        return;
    }
    m_intersectionsDirty = false;
    m_intersections.clear();
    m_hoveredIntersection = -1;
    auto *selected = m_hasTrace ? traceCurve(m_traceIndex) : nullptr;
    if (!selected || !model()) {
        return;
    }
    const QRectF visible(0, 0, QWidget::width(), QWidget::height());
    auto segments = [&](const PlaneCurve *curve) {
        QVector<QLineF> lines;
        const auto &points = curve->points();
        const auto jumps = curve->jumps();
        const QSet<int> breaks(jumps.begin(), jumps.end());
        for (int i = 1; i < points.size(); ++i) {
            if (breaks.contains(i)) {
                continue;
            }
            QLineF line(toWidget(points[i - 1]), toWidget(points[i]));
            if (clipTraceSegment(line, visible) && line.length() > 1e-8) {
                lines.append(line);
            }
        }
        return lines;
    };
    const auto selectedLines = segments(selected);
    if (selectedLines.isEmpty()) {
        return;
    }
    // Index by small screen regions rather than comparing every pair of
    // segments. This keeps Very Fine and multiple visible graphs usable.
    const int cellSize = 32;
    const int columns = qMax(1, (QWidget::width() + cellSize - 1) / cellSize);
    const int rows = qMax(1, (QWidget::height() + cellSize - 1) / cellSize);
    QVector<QVector<int>> cells(columns * rows);
    auto cellsFor = [&](const QLineF &line) {
        const QRectF box = QRectF(line.p1(), line.p2()).normalized();
        return QRect(
            QPoint(qBound(0, int(box.left() / cellSize), columns - 1), qBound(0, int(box.top() / cellSize), rows - 1)),
            QPoint(qBound(0, int(box.right() / cellSize), columns - 1),
                qBound(0, int(box.bottom() / cellSize), rows - 1)));
    };
    for (int i = 0; i < selectedLines.size(); ++i) {
        const auto box = cellsFor(selectedLines[i]);
        for (int y = box.top(); y <= box.bottom(); ++y) {
            for (int x = box.left(); x <= box.right(); ++x) {
                cells[y * columns + x].append(i);
            }
        }
    }
    QSet<QPair<int, int>> seenPoints;
    const auto viewport = currentViewport();
    for (int row = 0; row < model()->rowCount(); ++row) {
        const auto index = model()->index(row, 0);
        auto *other = traceCurve(index);
        if (!other || index == m_traceIndex) {
            continue;
        }
        if (selected->scalarAxis() >= 0 && selected->scalarAxis() == other->scalarAxis()) {
            for (const auto &point : ScalarIntersectionSearch(selected, other).find(viewport)) {
                const auto screen = toWidget(point);
                const auto key = qMakePair(qRound(screen.x() * 2), qRound(screen.y() * 2));
                if (!seenPoints.contains(key)) {
                    seenPoints.insert(key);
                    m_intersections.append(point);
                }
            }
            continue;
        }
        // Coincident curves have no isolated intersection points. Check several
        // distributed positions, also covering equivalent expressions like x*x.
        bool coincident = true;
        for (int probe = 0; probe < 7; ++probe) {
            const qreal offset = (probe + 0.37) * selectedLines.size() / 7;
            const int segment = qMin(int(offset), int(selectedLines.size()) - 1);
            QPointF point;
            if (nearestTracePoint(index, selectedLines[segment].pointAt(offset - segment), point) > 1e-4) {
                coincident = false;
                break;
            }
        }
        if (coincident) {
            continue;
        }
        for (const auto &line : segments(other)) {
            const auto box = cellsFor(line);
            QSet<int> tested;
            for (int y = box.top(); y <= box.bottom(); ++y) {
                for (int x = box.left(); x <= box.right(); ++x) {
                    for (int candidate : cells[y * columns + x]) {
                        if (tested.contains(candidate)) {
                            continue;
                        }
                        tested.insert(candidate);
                        QPointF crossing;
                        if (selectedLines[candidate].intersects(line, &crossing) != QLineF::BoundedIntersection) {
                            continue;
                        }
                        const auto key = qMakePair(qRound(crossing.x() * 2), qRound(crossing.y() * 2));
                        if (seenPoints.contains(key)) {
                            continue;
                        }
                        seenPoints.insert(key);
                        m_intersections.append(
                            QPointF(viewport.left() + crossing.x() * viewport.width() / QWidget::width(),
                                viewport.top() + crossing.y() * viewport.height() / QWidget::height()));
                    }
                }
            }
        }
    }
}

int PlotsView2D::intersectionAt(const QPointF &position) const
{
    int nearest = -1;
    qreal distance = 8;
    for (int i = 0; i < m_intersections.size(); ++i) {
        const qreal candidate = QLineF(position, toWidget(m_intersections[i])).length();
        if (candidate < distance) {
            nearest = i;
            distance = candidate;
        }
    }
    return nearest;
}

bool PlotsView2D::startTrace(const QPointF &position)
{
    if (!model()) {
        return false;
    }
    updateIntersections();
    // Grabbing the existing dot must retain its curve at an intersection.
    if (m_hasTrace && intersectionAt(position) >= 0) {
        moveTrace(position);
        return true;
    }
    if (m_hasTrace && traceCurve(m_traceIndex) && QLineF(toWidget(m_tracePoint), position).length() < 8) {
        moveTrace(position);
        return true;
    }
    qreal nearest = 8; // Logical pixels: the hit area follows the display scale.
    QModelIndex chosen;
    QPointF chosenPoint;
    for (int row = 0; row < model()->rowCount(); ++row) {
        const auto index = model()->index(row, 0);
        QPointF point;
        const qreal distance = nearestTracePoint(index, position, point);
        if (distance < nearest) {
            nearest = distance;
            chosen = index;
            chosenPoint = point;
        }
    }
    if (!chosen.isValid()) {
        return false;
    }
    m_traceIndex = chosen;
    m_intersections.clear();
    m_intersectionsDirty = true;
    m_hoveredIntersection = -1;
    m_tracePoint = chosenPoint;
    m_hasTrace = true;
    if (m_selection) {
        m_selection->setCurrentIndex(chosen, QItemSelectionModel::ClearAndSelect);
    }
    moveTrace(position);
    forceRepaint();
    return true;
}

void PlotsView2D::moveTrace(const QPointF &position)
{
    m_hoveredIntersection = -1;
    QPointF point;
    if (std::isfinite(nearestTracePoint(m_traceIndex, position, point))) {
        updateIntersections();
        const int intersection = intersectionAt(position);
        if (intersection >= 0) {
            point = m_intersections[intersection];
        }
        m_tracePoint = point;
        sendStatus(QStringLiteral("x=%1 y=%2").arg(point.x(), 0, 'g', 8).arg(point.y(), 0, 'g', 8));
        update();
    } else {
        clearTrace();
    }
}

void PlotsView2D::clearTrace()
{
    if (!m_hasTrace) {
        return;
    }
    if (m_selection && m_selection->currentIndex() == m_traceIndex) {
        m_selection->clearCurrentIndex();
    }
    m_hasTrace = false;
    m_intersections.clear();
    m_hoveredIntersection = -1;
    m_traceIndex = QPersistentModelIndex();
    forceRepaint();
}

void PlotsView2D::paintTrace(QPainter &painter)
{
    const auto *curve = m_hasTrace ? traceCurve(m_traceIndex) : nullptr;
    if (!curve) {
        return;
    }
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    for (int i = 0; i < m_intersections.size(); ++i) {
        painter.setPen(QPen(curve->color(), 2));
        painter.setBrush(i == m_hoveredIntersection ? curve->color() : backgroundColor());
        const qreal radius = i == m_hoveredIntersection ? 5 : 4;
        painter.drawEllipse(toWidget(m_intersections[i]), radius, radius);
    }
    const QPointF labelPoint = m_hoveredIntersection >= 0 ? m_intersections[m_hoveredIntersection] : m_tracePoint;
    const QPointF position = toWidget(labelPoint);
    if (!QRectF(rect()).contains(position)) {
        painter.restore();
        return;
    }
    painter.setPen(QPen(backgroundColor(), 2));
    painter.setBrush(curve->color());
    if (QRectF(rect()).contains(toWidget(m_tracePoint))) {
        painter.drawEllipse(toWidget(m_tracePoint), 5, 5);
    }

    const QString text = QStringLiteral("(%1; %2)").arg(labelPoint.x(), 0, 'g', 5).arg(labelPoint.y(), 0, 'g', 5);
    const QFontMetricsF metrics(painter.font());
    const qreal bubbleWidth = qMin(qreal(QWidget::width() - 4), metrics.horizontalAdvance(text) + 14);
    const qreal bubbleHeight = metrics.height() + 10;
    const qreal left = qBound(qreal(2), position.x() + 12, QWidget::width() - bubbleWidth - 2);
    const qreal top = qBound(qreal(2), position.y() - bubbleHeight - 10, QWidget::height() - bubbleHeight - 2);
    const QRectF bubble(left, top, bubbleWidth, bubbleHeight);
    painter.setPen(QPen(palette().color(QPalette::Mid), 1));
    painter.setBrush(backgroundColor());
    painter.drawRoundedRect(bubble, 4, 4);
    painter.setPen(palette().color(QPalette::Text));
    painter.drawText(
        bubble.adjusted(7, 0, -7, 0), Qt::AlignCenter, metrics.elidedText(text, Qt::ElideRight, bubbleWidth - 14));
    painter.restore();
}

void PlotsView2D::mousePressEvent(QMouseEvent *e)
{
    if (!m_readonly && e->button() == Qt::LeftButton && e->modifiers() == Qt::NoModifier
        && startTrace(e->position())) {
        mode = Trace;
        setFocus(Qt::MouseFocusReason);
        setCursor(Qt::ClosedHandCursor);
        e->accept();
        return;
    }
    if(!m_readonly && (e->button()==Qt::LeftButton || e->button()==Qt::MiddleButton)) {
        last = press = e->pos();
        m_panStart = e->position();
        m_panViewport = lastUserViewport();
        m_panUnitsPerPixel = QPointF(currentViewport().width() / QWidget::width(),
                                    currentViewport().height() / QWidget::height());
        if(e->button()==Qt::MiddleButton || (e->button()==Qt::LeftButton && !(e->modifiers()&Qt::ControlModifier)))
            mode=Pan;
        else if(e->button()==Qt::LeftButton)
            mode=Selection;
        this->setCursor(mode == Pan ? Qt::ClosedHandCursor : Qt::CrossCursor);
    }
}

void PlotsView2D::mouseReleaseEvent(QMouseEvent *e)
{
    if (mode == Trace) {
        moveTrace(e->position());
        mode = None;
        setCursor(Qt::PointingHandCursor);
        e->accept();
        return;
    }
    if (mode == Pan && e->button() == Qt::LeftButton && QLineF(m_panStart, e->position()).length() < 3) {
        clearTrace();
    }
    if(m_readonly)
        this->setCursor(Qt::ArrowCursor);
    else
        this->setCursor(Qt::OpenHandCursor);
    
    if(!m_readonly && mode==Selection) {
        QPointF pd = toViewport(e->pos())-toViewport(press);
        
        QPoint pd2 = e->pos()-press;
        QRect rr(press, QSize(pd2.x(), pd2.y()));
        
        if(rr.width()>20 && rr.height()>20) { //if selection is not very small
            QRectF r(fromWidget(press), QSizeF(pd.x(), pd.y()));
            
            if(r.top()<r.bottom()) {
                double aux = r.bottom();
                r.setBottom(r.top());
                r.setTop(aux);
            }
            
            if(r.right()<r.left()) {
                double aux = r.left();
                r.setLeft(r.right());
                r.setRight(aux);
            }
            
            setViewport(r);
        } else
            sendStatus(QCoreApplication::tr("Selected viewport too small"));
    }
    
    mode = None;
    update();
}

void PlotsView2D::mouseMoveEvent(QMouseEvent *e)
{
    cursorPos = e->pos();
    if (!m_readonly && mode == Trace) {
        moveTrace(e->position());
        return;
    }
    if (!m_readonly && mode == Pan) {
        // Anchor to the press position, retaining fractional Wayland coordinates.
        // Incremental integer deltas lose precision at fractional display scales.
        const QPointF delta = e->position() - m_panStart;
        const QPointF offset(-delta.x() * m_panUnitsPerPixel.x(),
                             -delta.y() * m_panUnitsPerPixel.y());
        setViewport(m_panViewport.translated(offset));
        return;
    }
    if (m_hasTrace && mode == None && e->buttons() == Qt::NoButton) {
        updateIntersections();
        const int hovered = intersectionAt(e->position());
        if (hovered != m_hoveredIntersection) {
            m_hoveredIntersection = hovered;
            update();
        }
        if (hovered >= 0) {
            const auto &point = m_intersections[hovered];
            sendStatus(QStringLiteral("x=%1 y=%2").arg(point.x(), 0, 'g', 8).arg(point.y(), 0, 'g', 8));
            setCursor(Qt::PointingHandCursor);
            return;
        }
        QPointF point;
        const qreal distance = nearestTracePoint(m_traceIndex, e->position(), point);
        setCursor(distance < 8 ? Qt::PointingHandCursor : Qt::OpenHandCursor);
        return;
    }

    QPair<QPointF, QString> img=calcImage(fromWidget(e->pos()));
    mark=img.first;
    
    if(e->buttons()&Qt::LeftButton) {
        last = e->pos();
    } else if(e->buttons()==0) {
        if(img.second.isEmpty()) {
            mark = fromWidget(e->pos());
            sendStatus(QCoreApplication::tr("x=%1 y=%2").arg(mark.x()).arg(mark.y()));
        } else
            sendStatus(img.second);
    }
    
    update();
}

void PlotsView2D::keyPressEvent(QKeyEvent * e)
{
    if (e->key() == Qt::Key_Escape && m_hasTrace) {
        clearTrace();
        mode = None;
        setCursor(Qt::OpenHandCursor);
        e->accept();
        return;
    }
    //TODO use grid info (inc) here, made a public method to return current scale increment
    const double xstep=currentViewport().width()/12., ystep=currentViewport().height()/10.;
    
    switch(e->key()) {
        case Qt::Key_Right:
            setViewport(lastUserViewport().translated(xstep, 0));
            break;
        case Qt::Key_Left:
            setViewport(lastUserViewport().translated(-xstep, 0));
            break;
        case Qt::Key_Down:
            setViewport(lastUserViewport().translated(0, -ystep));
            break;
        case Qt::Key_Up:
            setViewport(lastUserViewport().translated(0, ystep));
            break;
        case Qt::Key_Minus:
            zoomOut();
            break;
        case Qt::Key_Plus:
            zoomIn();
            break;
        default:
            return;
    }
}

void PlotsView2D::resizeEvent(QResizeEvent * ev)
{
    if (ev->size() != buffer.size()) {
        buffer = QPixmap((QSizeF(ev->size()) * devicePixelRatioF()).toSize());
        buffer.setDevicePixelRatio(devicePixelRatioF());
        setPaintedSize(ev->size());
    }
}

bool PlotsView2D::toImage(const QString &path, Format f)
{
    Q_ASSERT(!path.isEmpty());
    bool b=false;
    
    switch(f) {
        case SVG: {
            QFile f(path);
            QSvgGenerator gen;
            gen.setOutputDevice(&f);
            gen.setSize(this->size());
            drawFunctions(&gen);
            b=true;
            forceRepaint();
        }   break;
        case PNG:
            this->repaint();
            b=buffer.save(path, "PNG");
            break;
    }
    
    return b;
}

void PlotsView2D::snapshotToClipboard()
{
    QClipboard *cb = QApplication::clipboard();

    cb->setImage(buffer.toImage());
}

void Analitza::PlotsView2D::modelChanged()
{
    m_traceIndex = QPersistentModelIndex();
    m_hasTrace = false;
    m_intersections.clear();
    m_intersectionsDirty = true;
    m_hoveredIntersection = -1;
}

void PlotsView2D::focusOutEvent(QFocusEvent *event)
{
    clearTrace();
    mode = None;
    setCursor(m_readonly ? Qt::ArrowCursor : Qt::OpenHandCursor);
    QWidget::focusOutEvent(event);
}

void PlotsView2D::setReadOnly(bool ro)
{
    m_readonly=ro;
    setCursor(ro ? Qt::ArrowCursor : Qt::OpenHandCursor);
    setMouseTracking(!ro);
}

QRectF PlotsView2D::definedViewport() const
{
    return lastUserViewport();
}

void PlotsView2D::viewportChanged()
{
    QRectF userViewport=lastUserViewport(), viewport=currentViewport();
    
    sendStatus(QStringLiteral("(%1, %2)-(%3, %4)")
            .arg(viewport.left()).arg(viewport.top()).arg(viewport.right()).arg(viewport.bottom()));
    emit viewportChanged(userViewport);
}

int PlotsView2D::currentFunction() const
{
    if (m_hasTrace && m_traceIndex.isValid()) {
        return m_traceIndex.row();
    }
    if (!model())
        return -1;
    
    int ret=-1;
    if(m_selection) {
        ret=m_selection->currentIndex().row();
    }
    
    return ret;
}

void PlotsView2D::setSelectionModel(QItemSelectionModel* selection)
{
    Q_ASSERT(selection->model() == model());

    if (m_selection)
        disconnect(m_selection,SIGNAL(currentChanged(QModelIndex,QModelIndex)), this, SLOT(forceRepaint()));

    m_selection = selection;

    connect(m_selection,SIGNAL(currentChanged(QModelIndex,QModelIndex)), this, SLOT(forceRepaint()));
}

#include "moc_plotsview2d.cpp"
