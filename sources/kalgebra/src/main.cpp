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

#include "kalgebra.h"
#include "kalgebra_version.h"
#include <KAboutData>
#include <KLocalizedString>
#include <QApplication>
#include <QAction>
#include <QMenuBar>
#include <QKeySequence>
#include <QCommandLineParser>
#include <QMessageBox>
#include <QTimer>
#include <QUrl>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    KLocalizedString::setApplicationDomain("kalgebra");
    KAboutData about(QStringLiteral("kalgebra"),
                     QStringLiteral("KAlgebra"),
                     QStringLiteral(KALGEBRA_VERSION_STRING),
                     i18n("A portable calculator"),
                     KAboutLicense::GPL,
                     i18n("(C) 2006-2016 Aleix Pol i Gonzalez"));
    about.addAuthor(i18n("Aleix Pol i Gonzalez"), QString(), QStringLiteral("aleixpol@kde.org"));
    about.setTranslator(i18nc("NAME OF TRANSLATORS", "Your names"), i18nc("EMAIL OF TRANSLATORS", "Your emails"));
    KAboutData::setApplicationData(about);

    QString graphFile;
    {
        QCommandLineParser parser;
        parser.addPositionalArgument(QStringLiteral("graph"), i18n("Graph file to open"));
        about.setupCommandLine(&parser);
        parser.process(app);
        about.processCommandLine(&parser);
        if (!parser.positionalArguments().isEmpty()) {
            const auto url = QUrl::fromUserInput(parser.positionalArguments().first());
            graphFile = url.isLocalFile() ? url.toLocalFile() : parser.positionalArguments().first();
        }
    }
    QApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral("kalgebra")));

    KAlgebra widget;
    auto *menu = widget.menuBar();
    auto *showMenu = new QAction(i18n("Show Menu Bar"), &widget);
    showMenu->setObjectName(QStringLiteral("kalgebraPlusShowMenuBar"));
    showMenu->setCheckable(true);
    showMenu->setChecked(false);
    showMenu->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_M));
    widget.addAction(showMenu);
    QObject::connect(showMenu, &QAction::toggled, menu, &QWidget::setVisible);
    menu->hide();
    widget.show();
    if (!graphFile.isEmpty()) {
        QTimer::singleShot(0, &widget, [&widget, graphFile] {
            QString error;
            if (!widget.openGraphFile(graphFile, &error)) QMessageBox::warning(&widget, i18n("Cannot Open Graph"), error);
        });
    }

    return app.exec();
}
