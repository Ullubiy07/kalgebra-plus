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

bool PlotsView2D::startTrace(const QPointF &position)
{
    if (!model()) {
        return false;
    }
    // Grabbing the existing dot must retain its curve at an intersection.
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
    QPointF point;
    if (std::isfinite(nearestTracePoint(m_traceIndex, position, point))) {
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
    m_traceIndex = QPersistentModelIndex();
    forceRepaint();
}

void PlotsView2D::paintTrace(QPainter &painter)
{
    const auto *curve = m_hasTrace ? traceCurve(m_traceIndex) : nullptr;
    const QPointF position = toWidget(m_tracePoint);
    if (!curve || !QRectF(rect()).contains(position)) {
        return;
    }
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(backgroundColor(), 2));
    painter.setBrush(curve->color());
    painter.drawEllipse(position, 5, 5);

    const QString text = QStringLiteral("(%1; %2)").arg(m_tracePoint.x(), 0, 'g', 5).arg(m_tracePoint.y(), 0, 'g', 5);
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
