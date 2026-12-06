add_executable(kalgebra)
target_sources(kalgebra PRIVATE
    askname.h
    consolehtml.cpp
    consolehtml.h
    consolemodel.cpp
    consolemodel.h
    dictionary.cpp
    dictionary.h
    formulainput.cpp
    formulainput.h
    formulalist.cpp
    formulalist.h
    plotparameters.cpp
    plotparameters.h
    functionedit.cpp
    functionedit.h
    kalgebra.cpp
    graphdocument.cpp
    kalgebra.h
    main.cpp
    varedit.cpp
    varedit.h
    variablesdelegate.cpp
    variablesdelegate.h
    viewportwidget.cpp
    viewportwidget.h
)

file(GLOB ICONS_SRCS "${CMAKE_CURRENT_SOURCE_DIR}/../icons/*-apps-kalgebra.png")
ecm_add_app_icon(kalgebra ICONS ${ICONS_SRCS})

find_package(Qt6 REQUIRED COMPONENTS WebChannel)

target_link_libraries(kalgebra Qt6::WebChannel Qt::Widgets Qt::PrintSupport Qt::WebEngineWidgets KF6::I18n
                               KF6::CoreAddons KF6::WidgetsAddons KF6::ConfigWidgets
                               KF6::XmlGui # HelpMenu
                               KF6::KIOCore
                               KF6::I18n
                               KF6::Analitza KF6::AnalitzaWidgets KF6::AnalitzaGui KF6::AnalitzaPlot Qt6::OpenGLWidgets)

install(TARGETS kalgebra ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(PROGRAMS org.kde.kalgebra.desktop DESTINATION ${KDE_INSTALL_APPDIR} )
install(FILES org.kde.kalgebra.Local.xml DESTINATION ${KDE_INSTALL_DATADIR}/mime/packages)
install(FILES kalgebra.xml DESTINATION ${KDE_INSTALL_DATADIR}/katepart5/syntax )
install(FILES org.kde.kalgebra.appdata.xml DESTINATION ${KDE_INSTALL_METAINFODIR})


# Local regression check exercises the actual KAlgebra actions and graph rendering.
if(KALGEBRA_LOCAL_UI_TEST)
    get_target_property(local_sources kalgebra SOURCES)
    list(REMOVE_ITEM local_sources main.cpp)
    add_executable(kalgebra-grid-check ${local_sources} grid-check.cpp)
    get_target_property(local_libraries kalgebra LINK_LIBRARIES)
    target_link_libraries(kalgebra-grid-check PRIVATE ${local_libraries})
    add_executable(kalgebra-graphfile-check ${local_sources} graphfile-check.cpp)
    target_link_libraries(kalgebra-graphfile-check PRIVATE ${local_libraries})
    add_executable(kalgebra-grid-spacing-check grid-spacing-check.cpp)
    target_link_libraries(kalgebra-grid-spacing-check PRIVATE Qt::Widgets KF6::AnalitzaWidgets KF6::AnalitzaPlot)
    add_executable(kalgebra-trace-check trace-check.cpp)
    target_link_libraries(kalgebra-trace-check PRIVATE Qt::Widgets KF6::AnalitzaWidgets KF6::AnalitzaPlot KF6::Analitza)
    add_executable(kalgebra-implicit-check implicit-check.cpp)
    target_link_libraries(kalgebra-implicit-check PRIVATE Qt::Gui KF6::AnalitzaPlot KF6::Analitza)
    add_executable(kalgebra-parameter-refresh-check parameter-refresh-check.cpp formulalist.cpp formulalist.h plotparameters.cpp plotparameters.h)
    target_link_libraries(kalgebra-parameter-refresh-check PRIVATE ${local_libraries})
    add_executable(kalgebra-surface-domain-check surface-domain-check.cpp)
    target_link_libraries(kalgebra-surface-domain-check PRIVATE Qt::Widgets KF6::AnalitzaPlot KF6::Analitza)
    add_executable(kalgebra-lighting-check lighting-check.cpp)
    target_link_libraries(kalgebra-lighting-check PRIVATE Qt::Widgets Qt6::OpenGLWidgets KF6::AnalitzaWidgets KF6::AnalitzaPlot KF6::Analitza)
    add_executable(kalgebra-dictionary-check dictionary-check.cpp dictionary.cpp dictionary.h)
    target_link_libraries(kalgebra-dictionary-check PRIVATE Qt::Widgets KF6::I18n KF6::AnalitzaWidgets KF6::AnalitzaGui KF6::AnalitzaPlot KF6::Analitza)
    add_executable(kalgebra-fullscreen-check ${local_sources} fullscreen-check.cpp)
    target_link_libraries(kalgebra-fullscreen-check PRIVATE ${local_libraries})
endif()

install(DIRECTORY formula-assets/ DESTINATION ${KDE_INSTALL_DATADIR}/kalgebra/formula)

if(KALGEBRA_LOCAL_UI_TEST)
    add_executable(kalgebra-formula-check formula-check.cpp formulainput.cpp formulainput.h)
    target_link_libraries(kalgebra-formula-check PRIVATE Qt::Widgets Qt::WebEngineWidgets Qt6::WebChannel KF6::I18n KF6::Analitza)
endif()
