#include "plotparameters.h"
#include <analitza/object.h>
#include <analitza/variables.h>
#include <cmath>

namespace {
double sliderValue(const PlotParameter &parameter, double value, int dimension)
{
    value = qBound(parameter.minimum, value, parameter.maximum);
    const double step = parameter.stepForDimension(dimension);
    if (step > 0) {
        value = parameter.minimum + std::round((value - parameter.minimum) / step) * step;
    }
    return qBound(parameter.minimum, value, parameter.maximum);
}
}

PlotParameters::PlotParameters(const QSharedPointer<Analitza::Variables> &variables, QObject *parent)
    : QObject(parent)
    , m_variables(variables)
{
}

bool PlotParameters::validName(const QString &name)
{
    return name.size() == 1
        && ((name[0] >= QLatin1Char('a') && name[0] <= QLatin1Char('w') && name != QStringLiteral("e")
                && name != QStringLiteral("i"))
            || (name[0] >= QLatin1Char('A') && name[0] <= QLatin1Char('Z')));
}

const QMap<QString, PlotParameter> &PlotParameters::values() const
{
    return m_values;
}

bool PlotParameters::define(const QString &name, double value, const QString &previousName)
{
    if (!validName(name) || !std::isfinite(value)) {
        return false;
    }
    if (!previousName.isEmpty() && previousName != name && m_values.contains(name)) {
        return false;
    }
    const bool renamed = !previousName.isEmpty() && previousName != name;
    const bool created = !m_values.contains(name);
    PlotParameter parameter = renamed ? m_values.value(previousName) : m_values.value(name);
    parameter.minimum = qMin(parameter.minimum, value);
    parameter.maximum = qMax(parameter.maximum, value);
    const bool changedValue = parameter.value != value;
    parameter.value = value;
    if (!created && !renamed && !changedValue) {
        return true;
    }
    if (renamed) {
        m_values.remove(previousName);
        delete m_variables->take(previousName);
    }
    m_values.insert(name, parameter);
    m_variables->modify(name, value);
    const QStringList changedNames = renamed ? QStringList { previousName, name } : QStringList { name };
    Q_EMIT changed();
    Q_EMIT valuesChanged(changedNames);
    return true;
}

bool PlotParameters::setValue(const QString &name, double value, int dimension)
{
    auto it = m_values.find(name);
    if (it == m_values.end() || !std::isfinite(value) || (dimension != 2 && dimension != 3)) {
        return false;
    }
    value = sliderValue(it.value(), value, dimension);
    if (it->value != value) {
        it->value = value;
        m_variables->modify(name, value);
        const QStringList changedNames { name };
        Q_EMIT changed();
        Q_EMIT valuesChanged(changedNames);
    }
    return true;
}

bool PlotParameters::setRange(const QString &name, double minimum, double maximum, double step, int dimension)
{
    auto it = m_values.find(name);
    if (it == m_values.end() || !std::isfinite(minimum) || !std::isfinite(maximum) || !std::isfinite(step)
        || minimum >= maximum || !std::isfinite(maximum - minimum) || step < 0 || step > maximum - minimum
        || (dimension != 2 && dimension != 3)) {
        return false;
    }
    const double previousValue = it->value;
    it->minimum = minimum;
    it->maximum = maximum;
    if (dimension == 3) {
        it->step3d = step;
    } else {
        it->step2d = step;
    }
    // A slider step controls future gestures, not a value supplied by the other
    // graph editor or restored from a document. Only new bounds clamp it.
    it->value = qBound(minimum, it->value, maximum);
    m_variables->modify(name, it->value);
    const bool valueChanged = it->value != previousValue;
    const QStringList changedNames { name };
    Q_EMIT changed();
    if (valueChanged) {
        Q_EMIT valuesChanged(changedNames);
    }
    return true;
}

void PlotParameters::remove(const QString &name)
{
    const QStringList changedNames { name };
    if (m_values.remove(name)) {
        // Plot backends own copies of Variables, so their last valid curves
        // remain safe until the editors rebuild them or report an undefined name.
        delete m_variables->take(name);
        Q_EMIT changed();
        Q_EMIT valuesChanged(changedNames);
    }
}
