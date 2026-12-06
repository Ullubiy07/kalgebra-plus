#pragma once
#include <QList>
#include <QPointer>
#include <QSet>
#include <QSharedPointer>
#include <QWidget>
#include <functional>

namespace Analitza {
class PlotsModel;
class Variables;
}
class QJsonArray;
class QComboBox;
class QWebEngineView;
class FormulaRow;
class PlotParameters;
class QTimer;

// One WebEngine document owns all visual fields. The native side keeps plot
// state and evaluates expressions; rows never own a browser page or process.
class FormulaList : public QWidget {
    Q_OBJECT
public:
    enum class Dimension { TwoD, ThreeD };

    FormulaList(Analitza::PlotsModel *model, const QSharedPointer<Analitza::Variables> &variables,
        QWidget *parent = nullptr, Dimension dimension = Dimension::TwoD,
        const QSharedPointer<PlotParameters> &parameters = { });
    ~FormulaList() override;
    void refresh();
    void captureState(std::function<void(QJsonArray)> callback) const;
    void restoreState(const QJsonArray &rows);

    void ready();
    void edit(const QString &id, const QString &expression, const QString &error, bool hasContent);
    void activate(const QString &id);
    void navigate(const QString &id, int direction);
    void removeEmpty(const QString &id);
    void remove(const QString &id);
    void toggle(const QString &id);
    void options(const QString &id, int x, int y);
    void limits(const QString &id, const QString &from, const QString &to);
    void reorder(const QString &id, const QString &targetId, bool before);
    void useText(const QString &id);
    void addParameters(const QString &id, const QString &name);
    void parameterValue(const QString &name, double value);
    void parameterRange(const QString &id, double minimum, double maximum, double step);

private:
    FormulaRow *appendEmptyRow();
    FormulaRow *findRow(const QString &id) const;
    void syncRowsFromModel();
    void updatePlotForRow(FormulaRow *row);
    void removeRow(FormulaRow *row);
    void publishRows();
    void syncParameters();
    void refreshParameters();
    bool dependsOnParameters(const FormulaRow *row, const QSet<QString> &names) const;
    QStringList missingParameters(const FormulaRow *row) const;
    void focusRow(FormulaRow *row);
    void insertFunction(const QString &name);
    void updateFocus();
    bool eventFilter(QObject *watched, QEvent *event) override;
    void run(const QString &method, const QJsonArray &arguments);

    const Dimension m_dimension;
    QSharedPointer<PlotParameters> m_parameters;
    QTimer *m_parameterRefresh;
    QSet<QString> m_pendingParameters;
    QPointer<Analitza::PlotsModel> m_plotModel;
    QSharedPointer<Analitza::Variables> m_variables;
    QWebEngineView *m_view;
    QComboBox *m_functionSelector;
    QList<FormulaRow *> m_rows;
    QString m_activeId;
    bool m_ready = false;
    bool m_updatingModel = false;
    bool m_controlsOnLeft = false;
};

// Expose only editor messages to JavaScript, not QWidget's properties/slots.
class FormulaListBridge final : public QObject {
    Q_OBJECT
public:
    explicit FormulaListBridge(FormulaList *owner)
        : QObject(owner)
        , m_owner(owner)
    {
    }
    Q_INVOKABLE void ready()
    {
        m_owner->ready();
    }
    Q_INVOKABLE void edit(const QString &id, const QString &source, const QString &error, bool content)
    {
        m_owner->edit(id, source, error, content);
    }
    Q_INVOKABLE void activate(const QString &id)
    {
        m_owner->activate(id);
    }
    Q_INVOKABLE void navigate(const QString &id, int direction)
    {
        m_owner->navigate(id, direction);
    }
    Q_INVOKABLE void removeEmpty(const QString &id)
    {
        m_owner->removeEmpty(id);
    }
    Q_INVOKABLE void remove(const QString &id)
    {
        m_owner->remove(id);
    }
    Q_INVOKABLE void toggle(const QString &id)
    {
        m_owner->toggle(id);
    }
    Q_INVOKABLE void options(const QString &id, int x, int y)
    {
        m_owner->options(id, x, y);
    }
    Q_INVOKABLE void limits(const QString &id, const QString &from, const QString &to)
    {
        m_owner->limits(id, from, to);
    }
    Q_INVOKABLE void reorder(const QString &id, const QString &target, bool before)
    {
        m_owner->reorder(id, target, before);
    }
    Q_INVOKABLE void useText(const QString &id)
    {
        m_owner->useText(id);
    }

    Q_INVOKABLE void addParameters(const QString &id, const QString &name)
    {
        m_owner->addParameters(id, name);
    }
    Q_INVOKABLE void parameterValue(const QString &name, double value)
    {
        m_owner->parameterValue(name, value);
    }
    Q_INVOKABLE void parameterRange(const QString &id, double minimum, double maximum, double step)
    {
        m_owner->parameterRange(id, minimum, maximum, step);
    }

private:
    FormulaList *m_owner;
};
