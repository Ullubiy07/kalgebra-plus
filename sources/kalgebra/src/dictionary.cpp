/*************************************************************************************
 *  Copyright (C) 2007 by Aleix Pol <aleixpol@kde.org>                               *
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

#include "dictionary.h"
#include "functionnames.h"
#include <analitza/expression.h>
#include <analitza/variables.h>
#include <analitzagui/operatorsmodel.h>
#include <analitzagui/plotsview2d.h>
#include <analitzaplot/functiongraph.h>
#include <analitzaplot/plotsfactory.h>
#include <analitzaplot/plotsmodel.h>

#include <QAction>
#include <QFormLayout>
#include <QGroupBox>
#include <QKeySequence>
#include <QLabel>
#include <QResizeEvent>
#include <QVBoxLayout>
#include <klocalizedstring.h>

namespace {
class DictionarySortProxy final : public QSortFilterProxyModel {
public:
    using QSortFilterProxyModel::QSortFilterProxyModel;

protected:
    bool lessThan(const QModelIndex &left, const QModelIndex &right) const override
    {
        const QString leftName = left.siblingAtColumn(0).data().toString();
        const QString rightName = right.siblingAtColumn(0).data().toString();
        static const auto names = scalarFunctionNames();
        auto rank = [&](const QString &name) {
            // Analitza exposes the general root operator instead of sqrt.
            const int index = names.indexOf(name == QStringLiteral("root") ? QStringLiteral("sqrt") : name);
            return index < 0 ? names.size() : index;
        };
        const auto leftRank = rank(leftName);
        const auto rightRank = rank(rightName);
        return leftRank == rightRank ? QString::localeAwareCompare(leftName, rightName) < 0 : leftRank < rightRank;
    }
};
}

Dictionary::Dictionary(QWidget *p)
    : QWidget(p)
{
    m_ops = new OperatorsModel(this);
    m_sortProxy = new DictionarySortProxy(this);
    m_sortProxy->setSourceModel(m_ops);
    m_sortProxy->sort(0, Qt::AscendingOrder);
    m_sortProxy->setFilterKeyColumn(0);
    m_sortProxy->setFilterCaseSensitivity(Qt::CaseInsensitive);

    m_vars = QSharedPointer<Analitza::Variables>(new Analitza::Variables);

    m_information = new QGroupBox(i18n("Information"), this);
    auto *descr = m_information;
    descr->setObjectName(QStringLiteral("dictionary_information"));
    descr->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    descr->setAutoFillBackground(true);
    QFormLayout *descrLayo = new QFormLayout;
    QVBoxLayout *graphLayo = new QVBoxLayout(this);
    m_name = new QLabel(descr);
    m_descr = new QLabel(descr);
    m_descr->setWordWrap(true);
    m_sample = new QLabel(descr);
    m_example = new QLabel(descr);
    m_sample->setWordWrap(true);
    m_example->setWordWrap(true);
    m_funcs = new Analitza::PlotsModel(descr);
    m_graph = new Analitza::PlotsView2D(this);
    m_graph->setObjectName(QStringLiteral("dictionary_plot"));
    m_graph->setTicksShown(Qt::Horizontal | Qt::Vertical);
    m_graph->setModel(m_funcs);
    m_graph->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    descr->setParent(m_graph);
    for (auto *label : { m_name, m_descr, m_sample, m_example }) {
        label->setWordWrap(true);
        label->setTextFormat(Qt::PlainText);
    }

    m_name->setIndent(10);
    m_descr->setIndent(10);
    m_sample->setIndent(10);
    m_example->setIndent(10);

    m_example->setTextInteractionFlags(Qt::TextSelectableByMouse);

    descrLayo->addRow(i18n("<b>%1</b>", m_ops->headerData(0, Qt::Horizontal).toString()), m_name);
    descrLayo->addRow(i18n("<b>%1</b>", m_ops->headerData(1, Qt::Horizontal).toString()), m_descr);
    descrLayo->addRow(i18n("<b>%1</b>", m_ops->headerData(2, Qt::Horizontal).toString()), m_sample);
    descrLayo->addRow(i18n("<b>%1</b>", m_ops->headerData(3, Qt::Horizontal).toString()), m_example);
    descrLayo->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    graphLayo->setContentsMargins(0, 0, 0, 0);
    graphLayo->addWidget(m_graph);
    descr->setLayout(descrLayo);

    m_graph->setContextMenuPolicy(Qt::ActionsContextMenu);
    auto *grid = new QAction(i18n("Grid"), m_graph);
    grid->setCheckable(true);
    grid->setChecked(m_graph->showGrid());
    connect(grid, &QAction::toggled, m_graph, [this](bool shown) {
        m_graph->setShowGrid(shown);
    });
    auto *labels = new QAction(i18n("Axis Labels"), m_graph);
    labels->setCheckable(true);
    labels->setChecked(true);
    connect(labels, &QAction::toggled, m_graph, [this](bool shown) {
        m_graph->setTicksShown(shown ? Qt::Horizontal | Qt::Vertical : Qt::Orientations());
    });
    auto *reset = new QAction(i18n("Reset View"), m_graph);
    reset->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_0));
    reset->setShortcutContext(Qt::WidgetShortcut);
    connect(reset, &QAction::triggered, m_graph, &Analitza::PlotsView2D::resetViewport);
    m_graph->addActions({ grid, labels, reset });

    m_funcs->clear();
    resizeInformation();
    //     connect(m_list, SIGNAL(clicked(QModelIndex)), this, SLOT(activated(QModelIndex)));
}

Dictionary::~Dictionary() { }

void Dictionary::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    resizeInformation();
}

void Dictionary::resizeInformation()
{
    if (!m_information || !m_information->layout() || !layout()) {
        return;
    }
    constexpr int inset = 10;
    auto *informationLayout = m_information->layout();
    const int availableWidth = qMax(1, QWidget::width() - 2 * inset);
    const int naturalWidth = informationLayout->totalSizeHint().width();
    const int width = qMin(availableWidth, qMin(420, naturalWidth));
    m_information->setFixedWidth(width);
    for (auto *label : { m_name, m_descr, m_sample, m_example }) {
        label->setMinimumHeight(0);
    }
    informationLayout->invalidate();
    informationLayout->activate();
    // QFormLayout otherwise uses the one-line minimum of wrapped labels when
    // the card is compact. Reserve the actual text height at its current width.
    for (auto *label : { m_name, m_descr, m_sample, m_example }) {
        label->setMinimumHeight(qMax(label->fontMetrics().height(), label->heightForWidth(label->width())));
    }
    informationLayout->invalidate();
    m_information->setFixedHeight(informationLayout->totalMinimumSize().height());
    informationLayout->activate();
    m_information->move(inset, inset);
    m_information->raise();
}

void Dictionary::activated(const QModelIndex &idx, const QModelIndex &prev)
{
    Q_UNUSED(prev);

    m_funcs->clear();
    if (idx.isValid()) {
        QModelIndex nameIdx, descriptionIdx, sampleIdx, exampleIdx;
        nameIdx = idx.sibling(idx.row(), 0);
        descriptionIdx = idx.sibling(idx.row(), 1);
        sampleIdx = idx.sibling(idx.row(), 2);
        exampleIdx = idx.sibling(idx.row(), 3);

        QString name = m_sortProxy->data(nameIdx).toString();
        QString description = m_sortProxy->data(descriptionIdx).toString();
        QString sample = m_sortProxy->data(sampleIdx).toString();
        QString example = m_sortProxy->data(exampleIdx).toString();

        Analitza::Expression e(example, false);

        m_name->setText(name);
        m_descr->setText(description);
        m_sample->setText(sample);
        m_example->setText(example);

        const auto request = Analitza::PlotsFactory::self()->requestPlot(e, Analitza::Dim2D, m_vars);
        if (request.canDraw()) {
            m_funcs->addPlot(request.create(QColor(0, 150, 0), QStringLiteral("dict")));
        }
    } else {
        m_name->setText(QString());
        m_descr->setText(QString());
        m_sample->setText(QString());
        m_example->setText(QString());
    }
    resizeInformation();
}

void Dictionary::setFilter(const QString &filter)
{
    m_sortProxy->setFilterFixedString(filter);
}

#include "moc_dictionary.cpp"
