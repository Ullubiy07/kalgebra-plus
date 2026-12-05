/*************************************************************************************
 *  Copyright (C) 2012 by Percy Camilo T. Aucahuasi <percy.camilo.ta@gmail.com>      *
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


#include "abstractsurface.h"

#include <QVector3D>
#include <cmath>

// A denser mesh keeps smooth lighting and curved silhouettes from looking faceted.
static const int MAXAROUND = 64;
static const int MAXALONG = 64;

using namespace Analitza;

AbstractSurface::AbstractSurface(const Analitza::Expression& e, const QSharedPointer<Analitza::Variables>& v)
: AbstractFunctionGraph(e, v)
{}

AbstractSurface::~AbstractSurface()
{}

bool AbstractSurface::buildParametricSurface()
{
    double tmpsize = 4.0;
    qreal umin = -tmpsize;
    qreal umax = tmpsize;
    qreal vmin = -tmpsize;
    qreal vmax = tmpsize;    
    
    if (hasIntervals())
    {
        QStringList bvars = parameters();

        //TODO remove the assert en el caso de implicitas se deberia tratar siempre de crear la superficies parametrica primero
        Q_ASSERT(bvars.size() == 2); // solo para superficies que puedan ser parametrizadas
        
        QPair<double, double> intervalx = interval(bvars.at(0));
        QPair<double, double> intervaly = interval(bvars.at(1));

        umin = intervalx.first;
        umax = intervalx.second;
        vmin = intervaly.first;
        vmax = intervaly.second;
    }
    
    int usteps = MAXALONG;
    int vsteps = MAXAROUND;
    
    vertices.clear();
    normals.clear();
    indexes.clear();

    SurfaceSample surface[MAXALONG][MAXAROUND];
    for (int i = 0; i < usteps; ++i) {
        for (int j = 0; j < vsteps; ++j) {
            const double u = umin + (umax - umin) * i / (usteps - 1);
            const double v = vmin + (vmax - vmin) * j / (vsteps - 1);
            surface[i][j] = sampleAt(u, v);
        }
    }

    for (int i = 0; i < usteps - 1; ++i) {
        for (int j = 0; j < vsteps - 1; ++j) {
            createClippedFace(surface[i][j], surface[i + 1][j], surface[i][j + 1]);
            createClippedFace(surface[i + 1][j], surface[i + 1][j + 1], surface[i][j + 1]);
        }
    }

    return !indexes.isEmpty();
}

AbstractSurface::SurfaceSample AbstractSurface::sampleAt(double u, double v)
{
    const auto point = fromParametricArgs(u, v);
    const bool valid = std::isfinite(point.x()) && std::isfinite(point.y()) && std::isfinite(point.z());
    return { u, v, point, valid };
}

AbstractSurface::SurfaceSample AbstractSurface::boundarySample(SurfaceSample inside, SurfaceSample outside)
{
    // Refine only edges crossing the real domain. Keeping the last valid sample
    // lets independently drawn halves meet without extending outside the domain.
    for (int i = 0; i < 40; ++i) {
        const double u = (inside.u + outside.u) / 2;
        const double v = (inside.v + outside.v) / 2;
        if ((u == inside.u && v == inside.v) || (u == outside.u && v == outside.v)) {
            break;
        }
        const auto middle = sampleAt(u, v);
        if (middle.valid) {
            inside = middle;
        } else {
            outside = middle;
        }
    }
    return inside;
}

void AbstractSurface::createClippedFace(const SurfaceSample &a, const SurfaceSample &b, const SurfaceSample &c)
{
    if (a.valid && b.valid && c.valid) {
        QVector3D face[] = { a.point, b.point, c.point };
        createFace(face);
        return;
    }
    if (!a.valid && !b.valid && !c.valid) {
        return;
    }

    const SurfaceSample corners[] = { a, b, c };
    QVector3D polygon[4];
    int count = 0;
    for (int i = 0; i < 3; ++i) {
        const auto &previous = corners[(i + 2) % 3];
        const auto &current = corners[i];
        if (previous.valid != current.valid) {
            polygon[count++] = current.valid ? boundarySample(current, previous).point
                                             : boundarySample(previous, current).point;
        }
        if (current.valid) {
            polygon[count++] = current.point;
        }
    }
    for (int i = 1; i + 1 < count; ++i) {
        QVector3D face[] = { polygon[0], polygon[i], polygon[i + 1] };
        createFace(face);
    }
}

void AbstractSurface::createFace(QVector3D *buffer)
{
    // Undefined/complex samples leave a gap, never a fabricated plane.
    for (int i = 0; i < 3; ++i) {
        const auto &point = buffer[i];
        if (!std::isfinite(point.x()) || !std::isfinite(point.y()) || !std::isfinite(point.z())) {
            return;
        }
    }
    QVector3D n = QVector3D::normal(buffer[0], buffer[1], buffer[2]);

    vertices << buffer[0] << buffer[1] << buffer[2];

    normals << n;

    indexes.append(indexes.size());
    indexes.append(indexes.size());
    indexes.append(indexes.size());
}

QVector3D AbstractSurface::fromParametricArgs(double, double)
{
    return QVector3D();
}
