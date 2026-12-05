#include "formulalist.h"
#include "formulainput.h"
#include <QAction>
#include <QAbstractItemView>
#include <QComboBox>
#include <QEvent>
#include <QMenu>
#include <QPainter>
#include <QScrollArea>
#include <QToolButton>
#include <QColorDialog>
#include <QFrame>
#include <QFontMetrics>
#include <QLabel>
#include <QKeyEvent>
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
        setFrameShape(QFrame::NoFrame);
        auto *layout=new QVBoxLayout(this);
        layout->setContentsMargins(5,6,5,7);
        setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Maximum);
        auto *bar=new QHBoxLayout;
        auto *menu=new QMenu(this);
        visible=new QAction(i18n("Show graph"),this);visible->setCheckable(true);visible->setChecked(true);
        colorButton=new QPushButton(this);colorButton->setFixedSize(20,20);colorButton->setCheckable(true);colorButton->setChecked(true);colorButton->setFocusPolicy(Qt::NoFocus);colorButton->setToolTip(i18n("Show/hide graph"));
        colorButton->setObjectName(QStringLiteral("row_color"));colorButton->hide();
        static const QColor colors[]={QColor("#3daee9"),QColor("#e74c3c"),QColor("#2ecc71"),QColor("#f39c12")};
        color=colors[owner->m_rows.size()%4];paintColor();
        auto *textMode=menu->addAction(i18n("Text"));textMode->setCheckable(true);
        range=menu->addAction(i18n("Range"));range->setCheckable(true);
        range->setObjectName(QStringLiteral("row_range"));
        menu->addSeparator();
        auto *chooseColor=menu->addAction(i18n("Color…"));
        auto *erase=menu->addAction(i18n("Remove"));
        erase->setObjectName(QStringLiteral("row_remove"));
        auto *more=new QToolButton(this);more->setText(QStringLiteral("⋮"));more->setAutoRaise(true);more->setFixedSize(24,24);
        more->setToolTip(i18n("Options"));
        connect(more,&QToolButton::clicked,this,[more,menu]{menu->exec(more->mapToGlobal(QPoint(0,more->height())));});
        stack=new QStackedWidget(this);
        formula=new FormulaInput(stack,true);stack->addWidget(formula);
        stack->setFixedHeight(formula->height());
        connect(formula,&FormulaInput::sizeChanged,this,[this]{if(stack->currentIndex()==0)stack->setFixedHeight(formula->height());});
        text=new Analitza::ExpressionEdit(stack);text->setFixedHeight(58);text->installEventFilter(panel);stack->addWidget(text);
        bar->addWidget(stack,1);bar->addWidget(colorButton,0,Qt::AlignVCenter);bar->addWidget(more,0,Qt::AlignVCenter);layout->addLayout(bar);
        connect(formula,&FormulaInput::focused,this,[this]{panel->activate(this);});
        connect(formula,&FormulaInput::contentChanged,this,[this](bool hasContent){if(stack->currentIndex()==0)colorButton->setVisible(hasContent);});
        connect(formula,&FormulaInput::navigationRequested,this,[this](int direction){panel->navigate(this,direction);});
        bounds=new QWidget(this);auto *limits=new QHBoxLayout(bounds);limits->setContentsMargins(0,0,0,0);
        from=new QLineEdit(QStringLiteral("0"),bounds);to=new QLineEdit(QStringLiteral("2*pi"),bounds);
        from->setObjectName(QStringLiteral("row_from"));to->setObjectName(QStringLiteral("row_to"));
        limits->addWidget(new QLabel(i18n("From:")));limits->addWidget(from);limits->addWidget(new QLabel(i18n("To:")));limits->addWidget(to);layout->addWidget(bounds);bounds->hide();
        error=new QLabel(this);error->setWordWrap(true);error->setTextFormat(Qt::PlainText);error->setStyleSheet(QStringLiteral("color:#e58b73"));layout->addWidget(error);error->hide();
        timer=new QTimer(this);timer->setSingleShot(true);timer->setInterval(160);
        connect(timer,&QTimer::timeout,this,[this]{panel->update(this);});
        connect(formula,&FormulaInput::expressionEdited,this,[this](const QString &value){if(stack->currentIndex()==0){source=value;timer->start();}});
        connect(text,&QPlainTextEdit::textChanged,this,[this]{if(stack->currentIndex()==1){source=text->toPlainText();colorButton->setVisible(!source.trimmed().isEmpty());timer->start();}});
        connect(textMode,&QAction::toggled,this,[this](bool on){
            panel->activate(this);if(on)formula->blurEditor();stack->setCurrentIndex(on?1:0);
            stack->setFixedHeight(on?text->height():formula->height());
            if(on){text->setText(source);text->setFocus();}else {formula->setExpression(source);formula->focusEditor();}
        });
        connect(formula,&FormulaInput::sourceNotSupported,this,[textMode]{textMode->setChecked(true);});
        connect(range,&QAction::toggled,this,[this](bool on){bounds->setVisible(on);timer->start();});
        for(auto *limit:{from,to})connect(limit,&QLineEdit::textChanged,this,[this]{timer->start();});
        connect(visible,&QAction::toggled,this,[this](bool shown){
            if(panel->m_changing)return;
            QScopedValueRollback<bool> guard(panel->m_changing,true);
            const auto index=panel->m_model->indexForName(id);
            if(index.isValid())panel->m_model->setData(index,shown?Qt::Checked:Qt::Unchecked,Qt::CheckStateRole);
        });
        connect(colorButton,&QPushButton::toggled,visible,&QAction::setChecked);
        connect(visible,&QAction::toggled,colorButton,&QPushButton::setChecked);
        connect(chooseColor,&QAction::triggered,this,[this]{
            auto chosen=QColorDialog::getColor(color,this);if(!chosen.isValid())return;
            color=chosen;paintColor();QScopedValueRollback<bool> guard(panel->m_changing,true);
            const auto index=panel->m_model->indexForName(id);
            if(index.isValid())index.data(Analitza::PlotsModel::PlotRole).value<Analitza::PlotItem *>()->setColor(color);
        });
        connect(erase,&QAction::triggered,this,[this]{panel->remove(this);});
    }
    void paintEvent(QPaintEvent *event) override {
        QFrame::paintEvent(event);
        QPainter painter(this);
        QColor separator=palette().color(QPalette::Text);separator.setAlpha(85);
        painter.fillRect(0,height()-1,width(),1,separator);
    }
    bool event(QEvent *event) override {
        const bool result=QFrame::event(event);
        if(event->type()==QEvent::LayoutRequest&&layout()){
            const int desired=layout()->sizeHint().height();
            if(height()!=desired)setFixedHeight(desired);
        }
        return result;
    }
    void paintColor(){colorButton->setStyleSheet(QStringLiteral("QPushButton{border:2px solid %1;border-radius:10px;background:transparent}QPushButton:checked{background:%1}").arg(color.name()));}
    FormulaList *panel;
    QString id,source;
    QColor color;
    QAction *visible,*range;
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
    :QWidget(parent),m_model(model),m_variables(variables) {
    setObjectName(QStringLiteral("formula_list"));setMinimumWidth(310);
    auto *outer=new QVBoxLayout(this);outer->setContentsMargins(0,0,0,0);
    auto *tools=new QHBoxLayout;
    auto *functions=new QComboBox(this);functions->setObjectName(QStringLiteral("shared_functions"));functions->addItem(i18n("Functions…"));
    const QStringList names=QStringLiteral("sin cos tan sqrt exp ln abs sec csc cot sinh cosh tanh sech csch coth arcsin arccos arctan arccot arccosh arccsc arccsch arcsec arcsech arcsinh arctanh log floor ceiling factorial min max gcd lcm").split(QLatin1Char(' '));
    functions->addItems(names);
    functions->view()->setMinimumWidth(qMax(180,functions->fontMetrics().horizontalAdvance(QStringLiteral("Functions…"))+55));
    functions->setMinimumContentsLength(8);
    tools->addWidget(functions);
    connect(functions,&QComboBox::activated,this,[this,functions](int index){if(index>0)insert(functions->itemText(index),true);functions->setCurrentIndex(0);});
    const QList<QPair<QString,QString>> buttons={{QStringLiteral("a/b"),QStringLiteral("\\frac{#?}{#?}")},{QStringLiteral("x²"),QStringLiteral("{#0}^{#?}")},{QStringLiteral("√"),QStringLiteral("\\sqrt{#0}")},{QStringLiteral("sin"),QStringLiteral("\\sin\\left(#0\\right)")},{QStringLiteral("cos"),QStringLiteral("\\cos\\left(#0\\right)")},{QStringLiteral("π"),QStringLiteral("\\pi")}};
    for(const auto &item:buttons){auto *button=new QToolButton(this);button->setText(item.first);button->setFocusPolicy(Qt::NoFocus);tools->addWidget(button);connect(button,&QToolButton::clicked,this,[this,item]{insert(item.second,false);});}
    auto *add=new QToolButton(this);add->setText(QStringLiteral("+"));add->setToolTip(i18n("Add function"));
    add->setObjectName(QStringLiteral("add_formula_row"));
    connect(add,&QToolButton::clicked,this,[this]{append();navigate(m_rows.last(),0);});
    tools->addWidget(add);tools->addStretch();outer->addLayout(tools);
    auto *scroll=new QScrollArea(this);scroll->setWidgetResizable(true);outer->addWidget(scroll);
    auto *body=new QWidget(this);m_layout=new QVBoxLayout(body);m_layout->setContentsMargins(0,0,0,0);m_layout->setSpacing(0);m_layout->addStretch();scroll->setWidget(body);
    connect(model,&QAbstractItemModel::rowsInserted,this,[this]{sync();});
    connect(model,&QAbstractItemModel::rowsRemoved,this,[this]{sync();});
    connect(model,&QAbstractItemModel::modelReset,this,[this]{sync();});
    connect(model,&QAbstractItemModel::dataChanged,this,[this]{sync();});
    sync();
}
void FormulaList::append(){auto *row=new FormulaRow(this);m_rows.append(row);if(!m_active)m_active=row;m_layout->insertWidget(m_layout->count()-1,row);}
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
        if(row->id.isEmpty())return;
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
    if(m_active==row){row->formula->blurEditor();m_active=nullptr;}
}
void FormulaList::refresh(){for(auto *row:QList<FormulaRow *>(m_rows))if(!row->source.isEmpty())update(row);}

bool FormulaList::eventFilter(QObject *watched,QEvent *event){
    if(event->type()==QEvent::FocusIn)for(auto *row:m_rows)if(row->text==watched)activate(row);
    if(event->type()==QEvent::KeyPress){
        auto *key=static_cast<QKeyEvent *>(event);
        if(key->modifiers()==Qt::NoModifier&&(key->key()==Qt::Key_Up||key->key()==Qt::Key_Down))
            for(auto *row:m_rows)if(row->text==watched){navigate(row,key->key()==Qt::Key_Down?1:-1);return true;}
    }
    return QWidget::eventFilter(watched,event);
}
void FormulaList::navigate(FormulaRow *row,int direction){
    const int current=m_rows.indexOf(row);
    if(current<0 || (direction!=1&&direction!=-1&&direction!=0))return;
    const int next=current+direction;
    if(next<0)return;
    if(next==m_rows.size())append();
    auto *target=m_rows[next];activate(target);
    if(target->stack->currentIndex()==0)target->formula->focusEditor();else target->text->setFocus();
    auto *scroll=findChild<QScrollArea *>();
    if(scroll)QTimer::singleShot(0,target,[scroll,target]{scroll->ensureWidgetVisible(target,0,8);});
}
void FormulaList::activate(FormulaRow *row){
    if(m_active&&m_active!=row)m_active->formula->blurEditor();
    m_active=row;
    row->formula->markActive();
}
void FormulaList::insert(const QString &value,bool function){
    if(m_rows.isEmpty())append();
    if(!m_active&&!m_rows.isEmpty())activate(m_rows.first());
    if(!m_active)return;
    if(m_active->stack->currentIndex()==0){if(function)m_active->formula->insertFunction(value);else m_active->formula->insertLatex(value);}
    else {
        QString source=value;
        if(function)source+=QStringLiteral("()");
        else if(value.contains(QStringLiteral("frac")))source=QStringLiteral("()/()");
        else if(value.contains(QStringLiteral("sqrt")))source=QStringLiteral("sqrt()");
        else if(value.contains(QStringLiteral("sin")))source=QStringLiteral("sin()");
        else if(value.contains(QStringLiteral("cos")))source=QStringLiteral("cos()");
        else if(value.contains(QStringLiteral("pi")))source=QStringLiteral("pi");
        else source=QStringLiteral("^()");
        m_active->text->setFocus();m_active->text->insertPlainText(source);
    }
}
