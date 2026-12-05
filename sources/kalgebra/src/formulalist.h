#pragma once
#include <QList>
#include <QPointer>
#include <QSharedPointer>
#include <QWidget>
namespace Analitza {
class PlotsModel;
class Variables;
}
class QVBoxLayout;
class QMimeData;
class FormulaRow;
class FormulaList : public QWidget {
    Q_OBJECT
public:
    FormulaList(
        Analitza::PlotsModel *model, const QSharedPointer<Analitza::Variables> &variables, QWidget *parent = nullptr);
    ~FormulaList() override;
    void refresh();

private:
    friend class FormulaRow;
    void appendEmptyRow();
    void focusAdjacentRow(FormulaRow *row, int direction);
    void setActiveRow(FormulaRow *row);
    void insertIntoActiveRow(const QString &value, bool function);
    bool eventFilter(QObject *watched, QEvent *event) override;
    void syncRowsFromModel();
    void updatePlotForRow(FormulaRow *row);
    void removeRow(FormulaRow *row);
    void removeEmptyRow(FormulaRow *row);
    FormulaRow *draggedRow(const QMimeData *data) const;
    void moveRow(FormulaRow *row, FormulaRow *target, bool before);
    Analitza::PlotsModel *m_plotModel;
    QSharedPointer<Analitza::Variables> m_variables;
    QVBoxLayout *m_rowsLayout;
    QList<FormulaRow *> m_rows;
    QPointer<FormulaRow> m_activeRow;
    bool m_updatingModel = false;
    bool m_controlsOnLeft = false;
};
