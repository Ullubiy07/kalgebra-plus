#pragma once
#include <QWidget>
#include <QPointer>
#include <QSharedPointer>
#include <QList>
namespace Analitza { class PlotsModel; class Variables; }
class QVBoxLayout;
class FormulaRow;
class FormulaList : public QWidget {
    Q_OBJECT
public:
    FormulaList(Analitza::PlotsModel *model, const QSharedPointer<Analitza::Variables> &variables, QWidget *parent=nullptr);
    void refresh();
private:
    friend class FormulaRow;
    void append();
    void navigate(FormulaRow *row, int direction);
    void activate(FormulaRow *row);
    void insert(const QString &value, bool function);
    bool eventFilter(QObject *watched, QEvent *event) override;
    void sync();
    void update(FormulaRow *row);
    void remove(FormulaRow *row);
    Analitza::PlotsModel *m_model;
    QSharedPointer<Analitza::Variables> m_variables;
    QVBoxLayout *m_layout;
    QList<FormulaRow *> m_rows;
    QPointer<FormulaRow> m_active;
    bool m_changing=false;
};
