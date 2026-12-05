#pragma once
#include <QScrollArea>
#include <QSharedPointer>
#include <QList>
namespace Analitza { class PlotsModel; class Variables; }
class QVBoxLayout;
class FormulaRow;
class FormulaList : public QScrollArea {
    Q_OBJECT
public:
    FormulaList(Analitza::PlotsModel *model, const QSharedPointer<Analitza::Variables> &variables, QWidget *parent=nullptr);
    void refresh();
private:
    friend class FormulaRow;
    void append();
    void sync();
    void update(FormulaRow *row);
    void remove(FormulaRow *row);
    Analitza::PlotsModel *m_model;
    QSharedPointer<Analitza::Variables> m_variables;
    QVBoxLayout *m_layout;
    QList<FormulaRow *> m_rows;
    bool m_changing=false;
};
