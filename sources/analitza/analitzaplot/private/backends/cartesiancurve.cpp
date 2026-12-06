/*************************************************************************************
 *  Copyright (C) 2007-2009 by Aleix Pol <aleixpol@kde.org>                          *
 *  Copyright (C) 2010-2012 by Percy Camilo T. Aucahuasi <percy.camilo.ta@gmail.com> *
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

#include "private/abstractplanecurve.h"
#include "private/functiongraphfactory.h"
#include <private/utils/mathutils.h>

#include <QRectF>
#include <QLineF>
#include <algorithm>
#include "analitza/value.h"
#include "analitza/variable.h"

using namespace Analitza;

class FunctionCartesian : public AbstractPlaneCurve
{
    public:
        FunctionCartesian(const Analitza::Expression &functionExpression, const QSharedPointer<Analitza::Variables>& variables)
            : AbstractPlaneCurve(functionExpression, variables) { }

        void update(const QRectF& viewport) override;
        QPair<QPointF, QString> image(const QPointF &mousepos) override;
        QLineF tangent(const QPointF &mousepos) override ;
        Analitza::Cn* arg() { return AbstractPlaneCurve::arg(parameters().at(0)); }
        int scalarAxis() const override { return 0; }
        bool evaluateScalar(double coordinate, double &value) override;

    protected:
        void initDerivative() {
            if(!analyzer->isCorrect())
                return;
            
            m_deriv = analyzer->derivative(parameters().at(0));
            if(!analyzer->isCorrect() || !m_deriv.isCorrect()) {
                m_deriv.clear();
                analyzer->flushErrors();
            }
        }
        void optimizeJump();
        void calculateValues(double, double);
        Analitza::Expression m_deriv;
};

///Functions where the x is bounding. like x->sin(x)
class FunctionY : public FunctionCartesian
{
public:
    FunctionY(const Analitza::Expression &functionExpression, const QSharedPointer<Analitza::Variables>& variables)
        : FunctionCartesian(functionExpression, variables) { initDerivative(); }
    TYPE_NAME(QT_TRANSLATE_NOOP("Function type", "Plane Curve F(y)"))
    EXPRESSION_TYPE(Analitza::ExpressionType(Analitza::ExpressionType::Lambda).addParameter(
                   Analitza::ExpressionType(Analitza::ExpressionType::Value)).addParameter(
                   Analitza::ExpressionType(Analitza::ExpressionType::Value)))
    COORDDINATE_SYSTEM(Cartesian)
    PARAMETERS(QStringList(QStringLiteral("x")))
    ICON_NAME(QStringLiteral("newfunction"))
    EXAMPLES(QStringList(QStringLiteral("x")) << QStringLiteral("x*x") << QStringLiteral("x+4"))
};

///Functions where the y is bounding. like y->sin(y). FunctionY mirrored
class FunctionX : public FunctionCartesian
{
public:
    FunctionX(const Analitza::Expression &functionExpression, const QSharedPointer<Analitza::Variables>& variables)
        : FunctionCartesian(functionExpression, variables) { initDerivative(); }
    TYPE_NAME(QT_TRANSLATE_NOOP("Function type", "Plane Curve F(x)"))
    EXPRESSION_TYPE(Analitza::ExpressionType(Analitza::ExpressionType::Lambda).addParameter(
                   Analitza::ExpressionType(Analitza::ExpressionType::Value)).addParameter(
                   Analitza::ExpressionType(Analitza::ExpressionType::Value)))
    COORDDINATE_SYSTEM(Cartesian)
    PARAMETERS(QStringList(QStringLiteral("y")))
    ICON_NAME(QStringLiteral("newfunction"))
    EXAMPLES(QStringList(QStringLiteral("y")) << QStringLiteral("y*y") << QStringLiteral("y+4"))
    
    void update(const QRectF& viewport) override;
    
    QPair<QPointF, QString> image(const QPointF &mousepos) override;
    QLineF tangent(const QPointF &mousepos) override;
    
    qreal resolution() const { return 5000; }
    int scalarAxis() const override { return 1; }
};

bool FunctionCartesian::evaluateScalar(double coordinate, double &value)
{
    if (!std::isfinite(coordinate)) {
        return false;
    }
    if (hasIntervals()) {
        const auto bounds = interval(parameters().at(0));
        if (coordinate < bounds.first || coordinate > bounds.second) {
            return false;
        }
    }
    arg()->setValue(coordinate);
    const auto result = analyzer->calculateLambda();
    if (!result.isCorrect() || !result.isReal()) {
        return false;
    }
    const auto number = result.toReal();
    value = number.value();
    return !number.isComplex() && std::isfinite(value);
}

void FunctionCartesian::update(const QRectF& viewport)
{
    double l_lim=0, r_lim=0;
    
    if (!hasIntervals()) {
        l_lim=viewport.left();
        r_lim=viewport.right();
    } else {
        QPair< double, double> limits = interval(parameters().at(0));
        l_lim = limits.first;
        r_lim = limits.second;
    }

    if(!points.isEmpty()
            && isSimilar(points.first().x(), l_lim)
            && isSimilar(points.last().x(), r_lim)) {
        return;
    }
    
    calculateValues(l_lim, r_lim);
//  qDebug() << "end." << jumps;
}

QPair<QPointF, QString> FunctionCartesian::image(const QPointF &p)
{
    QPointF dp=p;
    QString pos;

    if (hasIntervals())
    {
        QPair<double, double> intervalx = interval(parameters().at(0));
    
        if (intervalx.first >=dp.x() || dp.x() >= intervalx.second)
            return QPair<QPointF, QString>(QPointF(), QString());
    }

    arg()->setValue(dp.x());
    Analitza::Expression r=analyzer->calculateLambda();

    if(!r.isReal())
        appendError(QCoreApplication::tr("We can only draw Real results."));

    dp.setY(r.toReal().value());
    pos = QStringLiteral("x=%1 y=%2").arg(dp.x(),3,'f',2).arg(dp.y(),3,'f',2);
    return QPair<QPointF, QString>(dp, pos);
}

QLineF FunctionCartesian::tangent(const QPointF &mousepos)
{
    Analitza::Analyzer a(analyzer->variables());
    double ret = 0;
    if(m_deriv.isCorrect()) {
        arg()->setValue(mousepos.x());
        QVector<Analitza::Object*> runStack;
        runStack += arg();

        a.setExpression(m_deriv);
        a.setStack(runStack);
        if(a.isCorrect())
            ret = a.calculateLambda().toReal().value();

        if(!a.isCorrect()) {
            qDebug() << "Derivative error: " <<  a.errors();
            ret = 0;
        }
    }

    if(ret==0) {
        QVector<Analitza::Object*> vars;
        vars.append(new Analitza::Cn(mousepos.x()));
        a.setExpression(analyzer->expression());
        ret=a.derivative(vars);
        qDeleteAll(vars);
    }
    return slopeToLine(ret);
}

void FunctionCartesian::optimizeJump()
{
    QPointF before = points.at(points.count()-2), after=points.last();
    qreal x1=before.x(), x2=after.x();
    qreal y1=before.y(), y2=after.y();
    int iterations=5;

//  qDebug() << "+++++++++" << before << after;
    for(; iterations>0; --iterations) {
        qreal dist = x2-x1;
        qreal x=x1+dist/2;

        arg()->setValue(x);
        qreal y = analyzer->calculateLambda().toReal().value();

        if(fabs(y1-y)<fabs(y2-y)) {
            before.setX(x);
            before.setY(y);
            x1=x;
            y1=y;
        } else {
            after.setX(x);
            after.setY(y);
            x2=x;
            y2=y;
        }
    }
//  qDebug() << "---------" << before << after;
    points[points.count()-2]=before;
    points.last()=after;
}

void FunctionCartesian::calculateValues(double l_lim, double r_lim)
{
    jumps.clear();
    points.clear();
    points.reserve(m_resolution);

    const double step = (r_lim - l_lim) / m_resolution;
    int segmentStart = 0;
    auto sample = [this](double x, QPointF &point, bool &discrete) {
        arg()->setValue(x);
        const Analitza::Expression result = analyzer->calculateLambda();
        if (!result.isCorrect() || !result.isReal()) {
            return false;
        }
        const Analitza::Cn y = result.toReal();
        if (y.isComplex() || !std::isfinite(y.value())) {
            return false;
        }
        point = QPointF(x, y.value());
        discrete = y.format() != Analitza::Cn::Real;
        return true;
    };
    auto appendSample = [&](const QPointF &point, bool discrete) {
        // Never simplify across an undefined interval.
        if (points.size() - segmentStart < 2) {
            if (points.size() == segmentStart && !points.isEmpty()) {
                jumps.append(points.size());
            }
            points.append(point);
            return;
        }
        if (!addPoint(point)) {
            return;
        }
        const double previousY = points[points.size() - 2].y();
        if (discrete && previousY != point.y()) {
            jumps.append(points.size() - 1);
        } else if (points.size() - segmentStart > 3
            && traverse(points[points.size() - 3].y(), previousY, point.y())) {
            optimizeJump();
            jumps.append(points.size() - 1);
        }
    };
    auto boundarySamples = [&](double invalidX, double validX) {
        QVector<QPointF> refined;
        // Refine only where validity changes. A uniform step misses the steep
        // end of ln(x), log(x), shifted logarithms and similar domain boundaries.
        // The cap and adjacent-double check bound the work and stop at precision.
        for (int depth = 0; depth < 96; ++depth) {
            const double middle = invalidX + (validX - invalidX) / 2;
            if (middle == invalidX || middle == validX) {
                break;
            }
            QPointF point;
            bool discrete = false;
            if (sample(middle, point, discrete)) {
                validX = middle;
                refined.append(point);
            } else {
                invalidX = middle;
            }
        }
        return refined;
    };
    bool havePrevious = false;
    bool previousValid = false;
    double previousX = l_lim;
    // Include both bounds exactly: filled arcs close along their endpoint chord.
    // Dropping the right endpoint leaves a visible wedge between paired arcs.
    for (int index = 0; index <= m_resolution; ++index) {
        const double x = index == m_resolution ? r_lim : l_lim + index * step;
        QPointF point;
        bool discrete = false;
        const bool valid = sample(x, point, discrete);
        if (havePrevious && valid != previousValid) {
            auto refined = valid ? boundarySamples(previousX, x) : boundarySamples(x, previousX);
            if (valid) {
                // Samples approach the boundary from the right, but geometry
                // must still be emitted in increasing parameter order.
                std::reverse(refined.begin(), refined.end());
            }
            for (const auto &boundaryPoint : refined) {
                appendSample(boundaryPoint, false);
            }
        }
        havePrevious = true;
        previousValid = valid;
        previousX = x;
        if (valid) {
            appendSample(point, discrete);
        } else {
            segmentStart = points.size();
        }
    }
}

QPair<QPointF, QString> FunctionX::image(const QPointF& p)
{
    QPointF dp=p;
    arg()->setValue(dp.y());
    Analitza::Expression r=analyzer->calculateLambda();

    if(!r.isReal())
        appendError(QCoreApplication::tr("We can only draw Real results."));
    
    dp.setX(r.toReal().value());
    return QPair<QPointF, QString>(dp, QCoreApplication::tr("x=%1 y=%2").arg(dp.x()).arg(dp.y()));
}

void FunctionX::update(const QRectF& viewport)
{
    double l_lim=0, r_lim=0;
    
    if (!hasIntervals()) {
        l_lim = qMin(viewport.top(), viewport.bottom());
        r_lim = qMax(viewport.top(), viewport.bottom());
    } else {
        QPair< double, double> limits = interval(parameters().at(0));
        l_lim = limits.first;
        r_lim = limits.second;
    }

    calculateValues(l_lim, r_lim);
    
    for(int i=0; i<points.size(); i++) {
        QPointF p=points[i];
        points[i]=QPointF(p.y(), p.x());
    }
}

QLineF FunctionX::tangent(const QPointF &p) 
{
    QPointF p1(p.y(), p.x());
    QLineF ret=FunctionCartesian::tangent(p1);
    return mirrorXY(ret);
}

REGISTER_PLANECURVE(FunctionY)
REGISTER_PLANECURVE(FunctionX)
