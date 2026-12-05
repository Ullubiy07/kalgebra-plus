#include "formulalist.h"
#include "formulainput.h"
#include <QCheckBox>
#include <QColorDialog>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <analitza/analyzer.h>
#include <analitza/expression.h>
#include <analitza/value.h>
#include <analitzagui/expressionedit.h>
#include <analitzaplot/plotsmodel.h>
#include <analitzaplot/plotsfactory.h>
#include <analitzaplot/planecurve.h>
#include <KLocalizedString>
#include <memory>
#include <cmath>

class FormulaRow : public QFrame {
public:
    FormulaRow(FormulaList *owner):QFrame(owner),panel(owner) {
        setFrameShape(QFrame::StyledPanel);
        auto *layout=new QVBoxLayout(this);
        auto *bar=new QHBoxLayout;
        visible=new QCheckBox(this);visible->setChecked(true);visible->setToolTip(i18n("Show graph"));
        colorButton=new QPushButton(this);colorButton->setFixedWidth(30);colorButton->setToolTip(i18n("Color"));
        static const QColor colors[]={QColor("#3daee9"),QColor("#e74c3c"),QColor("#2ecc71"),QColor("#f39c12")};
        color=colors[owner->m_rows.size()%4];paintColor();
        auto *textMode=new QCheckBox(i18n("Text"),this);
        range=new QCheckBox(i18n("Range"),this);
        range->setObjectName(QStringLiteral("row_range"));
        auto *erase=new QPushButton(QStringLiteral("×"),this);erase->setFixedWidth(28);erase->setToolTip(i18n("Remove"));
        bar->addWidget(visible);bar->addWidget(colorButton);bar->addStretch();bar->addWidget(textMode);bar->addWidget(range);bar->addWidget(erase);layout->addLayout(bar);
        stack=new QStackedWidget(this);
        formula=new FormulaInput(stack);stack->addWidget(formula);
        text=new Analitza::ExpressionEdit(stack);text->setMaximumHeight(80);stack->addWidget(text);layout->addWidget(stack);
        bounds=new QWidget(this);auto *limits=new QHBoxLayout(bounds);limits->setContentsMargins(0,0,0,0);
        from=new QLineEdit(QStringLiteral("0"),bounds);to=new QLineEdit(QStringLiteral("2*pi"),bounds);
        from->setObjectName(QStringLiteral("row_from"));to->setObjectName(QStringLiteral("row_to"));
        limits->addWidget(new QLabel(i18n("From:")));limits->addWidget(from);limits->addWidget(new QLabel(i18n("To:")));limits->addWidget(to);layout->addWidget(bounds);bounds->hide();
        error=new QLabel(this);error->setWordWrap(true);error->setTextFormat(Qt::PlainText);error->setStyleSheet(QStringLiteral("color:#e58b73"));layout->addWidget(error);error->hide();
        timer=new QTimer(this);timer->setSingleShot(true);timer->setInterval(160);
        connect(timer,&QTimer::timeout,this,[this]{panel->update(this);});
        connect(formula,&FormulaInput::expressionEdited,this,[this](const QString &value){if(stack->currentIndex()==0){source=value;timer->start();}});
        connect(text,&QPlainTextEdit::textChanged,this,[this]{if(stack->currentIndex()==1){source=text->toPlainText();timer->start();}});
        connect(textMode,&QCheckBox::toggled,this,[this](bool on){stack->setCurrentIndex(on?1:0);if(on)text->setText(source);else formula->setExpression(source);});
        connect(formula,&FormulaInput::sourceNotSupported,this,[textMode]{textMode->setChecked(true);});
        connect(range,&QCheckBox::toggled,this,[this](bool on){bounds->setVisible(on);timer->start();});
        for(auto *limit:{from,to})connect(limit,&QLineEdit::textChanged,this,[this]{timer->start();});
        connect(visible,&QCheckBox::toggled,this,[this](bool shown){
            if(panel->m_changing)return;
            QScopedValueRollback<bool> guard(panel->m_changing,true);
            const auto index=panel->m_model->indexForName(id);
            if(index.isValid())panel->m_model->setData(index,shown?Qt::Checked:Qt::Unchecked,Qt::CheckStateRole);
        });
        connect(colorButton,&QPushButton::clicked,this,[this]{
            auto chosen=QColorDialog::getColor(color,this);if(!chosen.isValid())return;
            color=chosen;paintColor();QScopedValueRollback<bool> guard(panel->m_changing,true);
            const auto index=panel->m_model->indexForName(id);
            if(index.isValid())index.data(Analitza::PlotsModel::PlotRole).value<Analitza::PlotItem *>()->setColor(color);
        });
        connect(erase,&QPushButton::clicked,this,[this]{panel->remove(this);});
    }
    void paintColor(){colorButton->setStyleSheet(QStringLiteral("background:%1").arg(color.name()));}
    FormulaList *panel;
    QString id,source;
    QColor color;
    QCheckBox *visible,*range;
    QPushButton *colorButton;
    FormulaInput *formula;
    Analitza::ExpressionEdit *text;
    QStackedWidget *stack;
    QWidget *bounds;
    QLineEdit *from,*to;
    QLabel *error;
    QTimer *timer;
};

FormulaList::FormulaList(Analitza::PlotsModel *model,const QSharedPointer<Analitza::Variables> &variables,QWidget *parent)
    :QScrollArea(parent),m_model(model),m_variables(variables) {
    setObjectName(QStringLiteral("formula_list"));setWidgetResizable(true);setMinimumWidth(310);
    auto *body=new QWidget(this);m_layout=new QVBoxLayout(body);m_layout->setContentsMargins(3,3,3,3);m_layout->addStretch();setWidget(body);
    connect(model,&QAbstractItemModel::rowsInserted,this,[this]{sync();});
    connect(model,&QAbstractItemModel::rowsRemoved,this,[this]{sync();});
    connect(model,&QAbstractItemModel::modelReset,this,[this]{sync();});
    connect(model,&QAbstractItemModel::dataChanged,this,[this]{sync();});
    sync();
}
void FormulaList::append(){auto *row=new FormulaRow(this);m_rows.append(row);m_layout->insertWidget(m_layout->count()-1,row);}
void FormulaList::sync(){
    if(m_changing)return;
    QScopedValueRollback<bool> guard(m_changing,true);
    for(auto *row:QList<FormulaRow *>(m_rows)){
        if(!row->id.isEmpty()&&!m_model->indexForName(row->id).isValid()){m_rows.removeOne(row);m_layout->removeWidget(row);row->deleteLater();}
    }
    for(int i=0;i<m_model->rowCount();++i){
        auto *plot=m_model->index(i).data(Analitza::PlotsModel::PlotRole).value<Analitza::PlotItem *>();
        FormulaRow *row=nullptr;
        for(auto *candidate:m_rows)if(candidate->id==plot->name()){row=candidate;break;}
        if(!row){append();row=m_rows.last();row->id=plot->name();row->setObjectName(QStringLiteral("formula_row_")+row->id);}
        if(auto *curve=dynamic_cast<Analitza::PlaneCurve *>(plot)){
            const QSignalBlocker blockRange(row->range),blockFrom(row->from),blockTo(row->to);
            row->range->setChecked(curve->hasIntervals());row->bounds->setVisible(curve->hasIntervals());
            if(curve->hasIntervals()&&!curve->parameters().isEmpty()){
                const auto limits=curve->interval(curve->parameters().first());
                row->from->setText(QString::number(limits.first,'g',16));row->to->setText(QString::number(limits.second,'g',16));
            }
        }
        const QString source=plot->expression().toString();
        if(row->source!=source){row->source=source;row->formula->setExpression(source);if(row->stack->currentIndex()==1)row->text->setText(source);}
        row->color=plot->color();row->paintColor();row->visible->setChecked(plot->isVisible());
    }
    // Keep the unused input at the bottom, including after console/advanced additions.
    for(auto *row:QList<FormulaRow *>(m_rows))if(row->id.isEmpty()&&row->source.isEmpty()){m_layout->removeWidget(row);m_layout->insertWidget(m_layout->count()-1,row);m_rows.removeOne(row);m_rows.append(row);return;}
    append();
}
void FormulaList::update(FormulaRow *row){
    if(m_changing)return;
    QScopedValueRollback<bool> guard(m_changing,true);
    if(row==m_rows.last()&&!row->source.trimmed().isEmpty())append();
    row->error->hide();
    const auto index=m_model->indexForName(row->id);
    if(row->source.trimmed().isEmpty()){
        if(index.isValid())m_model->removeRow(index.row());row->id.clear();
        for(auto *other:QList<FormulaRow *>(m_rows))if(other!=row&&other->id.isEmpty()&&other->source.isEmpty()){
            m_rows.removeOne(other);m_layout->removeWidget(other);other->deleteLater();
        }
        m_rows.removeOne(row);m_rows.append(row);m_layout->removeWidget(row);m_layout->insertWidget(m_layout->count()-1,row);
        return;
    }
    if(row->stack->currentIndex()==0&&!row->formula->isValid())return;
    auto fail=[row](const QString &message){row->error->setText(message);row->error->show();};
    auto request=Analitza::PlotsFactory::self()->requestPlot(Analitza::Expression(row->source),Analitza::Dim2D,m_variables);
    if(!request.canDraw()){fail(request.errors().join(QStringLiteral("\n")));return;}
    const QString id=index.isValid()?row->id:m_model->freeId();
    std::unique_ptr<Analitza::PlaneCurve> curve(static_cast<Analitza::PlaneCurve *>(request.create(row->color,id)));
    if(row->range->isChecked()){
        auto bound=[this](const QString &source,bool &ok){Analitza::Analyzer analyzer(m_variables);analyzer.setExpression(Analitza::Expression(source));const auto result=analyzer.calculate();ok=result.isCorrect()&&result.isReal();return ok?result.toReal().value():0.;};
        bool a=false,b=false;double from=bound(row->from->text(),a),to=bound(row->to->text(),b);
        if(!a||!b||!std::isfinite(from)||!std::isfinite(to)||from>=to){fail(i18n("Enter valid bounds: From must be less than To."));return;}
        for(const auto &parameter:curve->parameters())if(!curve->setInterval(parameter,from,to)){fail(i18n("Cannot apply this range."));return;}
    }
    curve->setVisible(row->visible->isChecked());
    row->id=id;
    if(index.isValid())m_model->updatePlot(index.row(),curve.release());else m_model->addPlot(curve.release());
}
void FormulaList::remove(FormulaRow *row){
    QScopedValueRollback<bool> guard(m_changing,true);
    const auto index=m_model->indexForName(row->id);if(index.isValid())m_model->removeRow(index.row());
    m_rows.removeOne(row);m_layout->removeWidget(row);row->deleteLater();
    if(m_rows.isEmpty()||!m_rows.last()->source.isEmpty())append();
}
void FormulaList::refresh(){for(auto *row:QList<FormulaRow *>(m_rows))if(!row->source.isEmpty())update(row);}
