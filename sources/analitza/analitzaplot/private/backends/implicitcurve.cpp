/*************************************************************************************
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

#include <QRect>
#include <qmath.h>
#include <QDebug>
#include <QBitArray>
#include <QLineF>

#include <analitza/value.h>
#include <analitza/expressiontype.h>
#include <analitza/variable.h>
#include <analitza/variables.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#ifndef M_PI
#define M_PI           3.14159265358979323846
#endif

using namespace Analitza;

class FunctionImplicit : public AbstractPlaneCurve
{
public:
    CONSTRUCTORS(FunctionImplicit)
    TYPE_NAME(QT_TRANSLATE_NOOP("Function type", "Implicit Curve"))
    EXPRESSION_TYPE(Analitza::ExpressionType(Analitza::ExpressionType::Lambda)
        .addParameter(Analitza::ExpressionType(Analitza::ExpressionType::Value))
        .addParameter(Analitza::ExpressionType(Analitza::ExpressionType::Value))
        .addParameter(Analitza::ExpressionType(Analitza::ExpressionType::Value)))
    COORDDINATE_SYSTEM(Cartesian)
    PARAMETERS(QStringList(QStringLiteral("x")) << QStringLiteral("y"))
    ICON_NAME(QStringLiteral("newimplicit"))
    EXAMPLES(QStringList(QStringLiteral("x^3-y^2+2")) << QStringLiteral("y^2*(y^2-10)-x^2*(x^2-9)"))

    void update(const QRectF& viewport) override;

    QPair<QPointF, QString> image(const QPointF &mousepos) override;
    QLineF tangent(const QPointF &mousepos) override ;

private:
    double getFValue(double xValue, double yValue);
    QRectF m_cachedViewport;
    int m_cachedResolution = -1;
};

void FunctionImplicit::update(const QRectF &vp)
{
    QRectF bounds = vp.normalized();
    const bool bounded = hasIntervals();
    if (bounded) {
        const auto x = interval(QStringLiteral("x"));
        const auto y = interval(QStringLiteral("y"));
        bounds = QRectF(QPointF(x.first, y.first), QPointF(x.second, y.second));
    }
    if (!bounded && m_cachedResolution == m_resolution && m_cachedViewport.contains(bounds)
        && bounds.width() >= m_cachedViewport.width() * 0.55
        && bounds.height() >= m_cachedViewport.height() * 0.55) {
        return;
    }
    points.clear();
    jumps.clear();
    if (!std::isfinite(bounds.left()) || !std::isfinite(bounds.right()) || !std::isfinite(bounds.top())
        || !std::isfinite(bounds.bottom()) || bounds.width() <= 0 || bounds.height() <= 0) {
        m_cachedResolution = -1;
        return;
    }
    // Keep an overscan region so small pan/zoom gestures only transform the
    // existing segments. Regenerate when leaving it or zooming in substantially.
    if (!bounded) {
        const auto expanded = bounds.adjusted(-bounds.width() * 0.2, -bounds.height() * 0.2,
            bounds.width() * 0.2, bounds.height() * 0.2);
        if (std::isfinite(expanded.left()) && std::isfinite(expanded.right())
            && std::isfinite(expanded.top()) && std::isfinite(expanded.bottom())) {
            bounds = expanded;
        }
    }
    m_cachedViewport = bounds;
    m_cachedResolution = m_resolution;

    const int density = std::clamp(m_resolution / 8, 64, 256);
    const int side = bounded ? density : density * 7 / 5;
    const double longest = std::max(bounds.width(), bounds.height());
    const int columns = std::max(8, int(std::ceil(side * bounds.width() / longest)));
    const int rows = std::max(8, int(std::ceil(side * bounds.height() / longest)));
    QVector<double> xs(columns + 1);
    QVector<double> ys(rows + 1);
    for (int x = 0; x <= columns; ++x) {
        xs[x] = x == columns ? bounds.right() : bounds.left() + bounds.width() * (double(x) / columns);
    }
    for (int y = 0; y <= rows; ++y) {
        ys[y] = y == rows ? bounds.bottom() : bounds.top() + bounds.height() * (double(y) / rows);
    }
    QVector<double> previous(columns + 1);
    QVector<double> current(columns + 1);
    for (int x = 0; x <= columns; ++x) {
        previous[x] = getFValue(xs[x], ys[0]);
    }
    auto append = [&](const QPointF &first, const QPointF &second) {
        if (first != second) {
            points.append(first);
            points.append(second);
            jumps.append(points.size());
        }
    };
    // A regular grid shares all edge vertices. Unlike pruning a coarse
    // quadtree by corner signs, it cannot drop a narrow cap of a visible circle.
    // Two cached rows evaluate each grid vertex exactly once, with bounded work
    // even when zooming far out to very large coordinate ranges.
    for (int y = 1; y <= rows; ++y) {
        for (int x = 0; x <= columns; ++x) {
            current[x] = getFValue(xs[x], ys[y]);
        }
        for (int x = 1; x <= columns; ++x) {
            const std::array<double, 4> values { previous[x - 1], previous[x], current[x], current[x - 1] };
            if (!std::all_of(values.begin(), values.end(), [](double value) { return std::isfinite(value); })) {
                continue;
            }
            const std::array<QPointF, 4> vertices { QPointF(xs[x - 1], ys[y - 1]), QPointF(xs[x], ys[y - 1]),
                QPointF(xs[x], ys[y]), QPointF(xs[x - 1], ys[y]) };
            std::array<QPointF, 4> crossings;
            int count = 0;
            for (int edge = 0; edge < 4; ++edge) {
                const int next = (edge + 1) % 4;
                if ((values[edge] > 0) == (values[next] > 0)) {
                    continue;
                }
                const double scale = std::max(std::abs(values[edge]), std::abs(values[next]));
                const double first = std::abs(values[edge]) / scale;
                const double second = std::abs(values[next]) / scale;
                const double fraction = first / (first + second);
                crossings[count++] = vertices[edge] * (1 - fraction) + vertices[next] * fraction;
            }
            if (count == 2) {
                append(crossings[0], crossings[1]);
            } else if (count == 4) {
                // Resolve saddle cells using the actual center sign, preserving
                // both branches instead of dropping half of an ambiguous cell.
                const double center = getFValue((xs[x - 1] + xs[x]) / 2, (ys[y - 1] + ys[y]) / 2);
                if (!std::isfinite(center)) {
                    continue;
                }
                if ((center > 0) == (values[0] > 0)) {
                    append(crossings[0], crossings[1]);
                    append(crossings[2], crossings[3]);
                } else {
                    append(crossings[0], crossings[3]);
                    append(crossings[1], crossings[2]);
                }
            }
        }
        previous.swap(current);
    }
}

//Own
QPair<QPointF, QString> FunctionImplicit::image(const QPointF &/*point*/)
{

    return qMakePair(QPointF(), QString());

    //TODO port

//     QVector<Analitza::Object*> vxStack;
//     vxStack.append(m_x);
//     QVector<Analitza::Object*> vyStack;
//     vyStack.append(m_y);
//
//     QString expLiteral = analyzer.expression().lambdaBody().toString();
//     expLiteral.replace("y", QString::number(point.y()));
//     expLiteral.prepend("x->");
//
//     Analitza::Analyzer f(analyzer.variables());
//     f.setExpression(Analitza::Expression(expLiteral, false));
//     f.setStack(vxStack);
//
//     Analitza::Analyzer df(analyzer.variables());
//     df.setExpression(f.derivative("x"));
//     df.setStack(vxStack);
//
//     const int MAX_I = 256;
//     const double E = 0.0001;
//     double x0 = point.x();
//     double x = x0;
//     double error = 1000.0;
//     int i = 0;
//     bool has_root_x = true;
//
//
//     if (!f.isCorrect() || !df.isCorrect())
//     {
//         return QPair<QPointF, QString>(QPointF(), QString());
//     }
//
//     while (true)
//     {
//         arg("x")->setValue(x0);
//
//         double r = f.calculateLambda().toReal().value();
//         double d = df.calculateLambda().toReal().value();
//
//         i++;
//         x = x0 - r/d;
//
//         if (error < E) break;
//         if (i > MAX_I)
//         {
//             has_root_x = false;
//             break;
//         }
//
//         error = fabs(x - x0);
//         x0 = x;
//     }
//
//
//     if (!has_root_x)
//     {
//         expLiteral = analyzer.expression().lambdaBody().toString();
//         expLiteral.replace("x", QString::number(point.x()));
//         expLiteral.prepend("y->");
//
//         Analitza::Analyzer f(analyzer.variables());
//         f.setExpression(Analitza::Expression(expLiteral, false));
//         f.setStack(vyStack);
//
//         Analitza::Analyzer df(analyzer.variables());
//         df.setExpression(f.derivative("y"));
//         df.setStack(vyStack);
//
//         double y0 = point.y();
//         double y = y0;
//         error = 1000.0;
//         i = 0;
//         bool has_root_y = true;
//
//         while (true)
//         {
//             arg("y")->setValue(y0);
//
//             double r = f.calculateLambda().toReal().value();
//             double d = df.calculateLambda().toReal().value();
//
//             i++;
//             y = y0 - r/d;
//
//             if (error < E) break;
//             if (i > MAX_I)
//             {
//                 has_root_y = false;
//                 break;
//             }
//
//             error = fabs(y - y0);
//             y0 = y;
//         }
//
//         if (has_root_y)
//             last_calc = QPointF(point.x(), y);
//         return QPair<QPointF, QString>(last_calc, QString());
//     }
//     else
//     {
//         last_calc = QPointF(x, point.y());
//
//         return QPair<QPointF, QString>(last_calc, QString());
//     }

}

QLineF FunctionImplicit::tangent(const QPointF &/*mousepos*/)
{
    return QLineF();
}

double FunctionImplicit::getFValue(double xValue, double yValue)
{
    arg(QStringLiteral("x"))->setValue(xValue);
    arg(QStringLiteral("y"))->setValue(yValue);
    const auto result = analyzer->calculateLambda();
    if (!result.isCorrect() || !result.isReal()) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    const auto number = result.toReal();
    return !number.isComplex() && std::isfinite(number.value())
        ? number.value() : std::numeric_limits<double>::quiet_NaN();
}

REGISTER_PLANECURVE(FunctionImplicit)
