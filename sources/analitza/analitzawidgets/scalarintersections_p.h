// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Ullubiy Saygitov

#ifndef ANALITZA_SCALARINTERSECTIONS_P_H
#define ANALITZA_SCALARINTERSECTIONS_P_H

#include <algorithm>
#include <analitzaplot/planecurve.h>
#include <cmath>
#include <limits>

namespace {

class ScalarIntersectionSearch {
public:
    ScalarIntersectionSearch(Analitza::PlaneCurve *first, Analitza::PlaneCurve *second)
        : m_first(first)
        , m_second(second)
        , m_axis(first->scalarAxis())
    {
    }

    QVector<QPointF> find(const QRectF &viewport)
    {
        const auto bounds = viewport.normalized();
        double lower = m_axis == 0 ? bounds.left() : bounds.top();
        double upper = m_axis == 0 ? bounds.right() : bounds.bottom();
        for (auto *curve : { m_first, m_second }) {
            if (curve->hasIntervals()) {
                const auto interval = curve->interval(m_axis == 0 ? QStringLiteral("x") : QStringLiteral("y"));
                lower = std::max(lower, interval.first);
                upper = std::min(upper, interval.second);
            }
        }
        if (!std::isfinite(lower) || !std::isfinite(upper) || lower >= upper) {
            return { };
        }

        // Bound the broad search independently of rendering quality. Reuse
        // distributed curve coordinates as well, including domain boundaries.
        QVector<double> coordinates;
        for (int i = 0; i <= 512; ++i) {
            coordinates.append(i == 512 ? upper : lower + (upper - lower) * (i / 512.0));
        }
        if (lower < 0 && upper > 0) {
            coordinates.append(0);
        }
        for (auto *curve : { m_first, m_second }) {
            const auto &points = curve->points();
            const int stride = std::max(1, int(points.size() / 256));
            for (int i = 0; i < points.size(); i += stride) {
                const double coordinate = m_axis == 0 ? points[i].x() : points[i].y();
                if (std::isfinite(coordinate) && coordinate >= lower && coordinate <= upper) {
                    coordinates.append(coordinate);
                }
            }
        }
        std::sort(coordinates.begin(), coordinates.end());
        coordinates.erase(std::unique(coordinates.begin(), coordinates.end()), coordinates.end());
        QVector<Sample> samples;
        bool coincident = true;
        int validCount = 0;
        for (double coordinate : coordinates) {
            const auto sample = evaluate(coordinate);
            samples.append(sample);
            if (sample.valid) {
                ++validCount;
                coincident &= isRoot(sample);
            }
        }
        if (validCount == 0 || (validCount >= 7 && coincident)) {
            return { };
        }

        for (int i = 0; i < samples.size() && m_budget > 0 && m_roots.size() < 128; ++i) {
            const auto &center = samples[i];
            if (!center.valid) {
                continue;
            }
            // A run of equal samples is not an isolated intersection.
            if (isRoot(center)) {
                if ((i == 0 || !isRoot(samples[i - 1])) && (i + 1 == samples.size() || !isRoot(samples[i + 1]))) {
                    append(center, bounds);
                }
                continue;
            }
            if (i > 0 && samples[i - 1].valid && !isRoot(samples[i - 1]) && oppositeSigns(samples[i - 1], center)) {
                append(bisect(samples[i - 1], center), bounds);
            }
            if (i == 0 || i + 1 == samples.size()) {
                continue;
            }
            const auto &left = samples[i - 1];
            const auto &right = samples[i + 1];
            if (left.valid && right.valid && !oppositeSigns(left, center) && !oppositeSigns(center, right)
                && std::abs(center.difference) < std::abs(left.difference)
                && std::abs(center.difference) < std::abs(right.difference)) {
                append(minimize(left, center, right), bounds);
            }
        }
        return m_roots;
    }

private:
    struct Sample {
        double coordinate = 0;
        double first = 0;
        double second = 0;
        double difference = 0;
        bool valid = false;
    };

    Sample evaluate(double coordinate)
    {
        Sample sample;
        sample.coordinate = coordinate;
        if (m_budget-- <= 0 || !m_first->evaluateScalar(coordinate, sample.first)
            || !m_second->evaluateScalar(coordinate, sample.second)) {
            return sample;
        }
        sample.difference = sample.first - sample.second;
        sample.valid = std::isfinite(sample.difference);
        return sample;
    }

    static bool isRoot(const Sample &sample)
    {
        const double scale = std::max({ 1.0, std::abs(sample.first), std::abs(sample.second) });
        return sample.valid && std::abs(sample.difference) <= 64 * std::numeric_limits<double>::epsilon() * scale;
    }

    static bool oppositeSigns(const Sample &first, const Sample &second)
    {
        return std::signbit(first.difference) != std::signbit(second.difference);
    }

    Sample bisect(Sample left, Sample right)
    {
        Sample best = std::abs(left.difference) < std::abs(right.difference) ? left : right;
        for (int iteration = 0; iteration < 64 && m_budget > 0; ++iteration) {
            const double middle = left.coordinate + (right.coordinate - left.coordinate) / 2;
            if (middle == left.coordinate || middle == right.coordinate) {
                break;
            }
            const auto sample = evaluate(middle);
            if (!sample.valid) {
                return { }; // An undefined point is not a root bracket.
            }
            if (std::abs(sample.difference) < std::abs(best.difference)) {
                best = sample;
            }
            if (sample.difference == 0) {
                return sample;
            }
            if (oppositeSigns(left, sample)) {
                right = sample;
            } else {
                left = sample;
            }
        }
        // A pole or finite jump can change sign without ever attaining zero.
        return isRoot(best) ? best : Sample { };
    }

    Sample minimize(const Sample &left, const Sample &center, const Sample &right)
    {
        double lower = left.coordinate;
        double upper = right.coordinate;
        constexpr double ratio = 0.6180339887498948482;
        auto first = evaluate(upper - ratio * (upper - lower));
        auto second = evaluate(lower + ratio * (upper - lower));
        Sample best = center;
        for (int iteration = 0; iteration < 64 && m_budget > 0; ++iteration) {
            if (!first.valid || !second.valid) {
                return { };
            }
            for (const auto &sample : { first, second }) {
                if (std::abs(sample.difference) < std::abs(best.difference)) {
                    best = sample;
                }
            }
            const double tolerance
                = 8 * std::numeric_limits<double>::epsilon() * std::max({ 1.0, std::abs(lower), std::abs(upper) });
            if (upper - lower <= tolerance) {
                break;
            }
            if (std::abs(first.difference) < std::abs(second.difference)) {
                upper = second.coordinate;
                second = first;
                first = evaluate(upper - ratio * (upper - lower));
            } else {
                lower = first.coordinate;
                first = second;
                second = evaluate(lower + ratio * (upper - lower));
            }
        }
        // Proximity on screen alone is insufficient: require agreement of the
        // actual function values, including at a tangency without a sign change.
        return isRoot(best) ? best : Sample { };
    }

    void append(const Sample &sample, const QRectF &bounds)
    {
        if (!isRoot(sample)) {
            return;
        }
        const double value = sample.first / 2 + sample.second / 2;
        const QPointF point = m_axis == 0 ? QPointF(sample.coordinate, value) : QPointF(value, sample.coordinate);
        if (!bounds.contains(point)) {
            return;
        }
        m_roots.append(point);
    }

    Analitza::PlaneCurve *m_first;
    Analitza::PlaneCurve *m_second;
    int m_axis;
    int m_budget = 8192; // Function-pair evaluations, including all refinement.
    QVector<QPointF> m_roots;
};

}

#endif
