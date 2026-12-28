# Everything that does not need widgets, shared with the tests.
add_library(spatialsquid_core STATIC
    dsp.cpp
    pipewireconfig.cpp
    profilelibrary.cpp
    setup.cpp
    sofafile.cpp
)
target_include_directories(spatialsquid_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(spatialsquid_core PRIVATE TRANSLATION_DOMAIN="spatialsquid")
target_link_libraries(spatialsquid_core PUBLIC Qt6::Core KF6::I18n PkgConfig::MYSOFA)

add_library(spatialsquid_ui STATIC
    aboutdialog.cpp
    audioengine.cpp
    language.cpp
    mainwindow.cpp
    profileplots.cpp
    roomview.cpp
)
target_include_directories(spatialsquid_ui PUBLIC ${CMAKE_BINARY_DIR})
target_compile_definitions(spatialsquid_ui PRIVATE TRANSLATION_DOMAIN="spatialsquid")
target_link_libraries(spatialsquid_ui PUBLIC
    spatialsquid_core
    Qt6::Widgets
    KF6::ConfigCore
    KF6::ConfigWidgets
    KF6::CoreAddons
    KF6::IconThemes
    KF6::WidgetsAddons
    KF6::XmlGui
)

add_executable(spatialsquid main.cpp spatialsquid.qrc)
target_compile_definitions(spatialsquid PRIVATE TRANSLATION_DOMAIN="spatialsquid")
target_link_libraries(spatialsquid PRIVATE spatialsquid_ui KF6::Crash)
install(TARGETS spatialsquid ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
