#pragma once
#include <QMap>
#include <QObject>
#include <QSharedPointer>
#include <QStringList>

namespace Analitza {
class Variables;
}

struct PlotParameter {
    double value = 1;
    double minimum = -10;
    double maximum = 10;
    double step = 1; // Zero explicitly selects a continuous slider.
};

// Both graph editors share definitions, bounds and values through this object.
class PlotParameters : public QObject {
    Q_OBJECT
public:
    PlotParameters(const QSharedPointer<Analitza::Variables> &variables, QObject *parent);
    static bool validName(const QString &name);
    const QMap<QString, PlotParameter> &values() const;
    bool define(const QString &name, double value, const QString &previousName = { });
    bool setValue(const QString &name, double value);
    bool setRange(const QString &name, double minimum, double maximum, double step);
    void remove(const QString &name);
Q_SIGNALS:
    void changed();
    void valuesChanged(const QStringList &names);

private:
    QSharedPointer<Analitza::Variables> m_variables;
    QMap<QString, PlotParameter> m_values;
};
