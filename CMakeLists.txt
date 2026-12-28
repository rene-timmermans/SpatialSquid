cmake_minimum_required(VERSION 3.22)

project(spatialsquid VERSION 0.1.1 LANGUAGES CXX)

set(QT_MIN_VERSION "6.8.0")
set(KF_MIN_VERSION "6.11.0")

find_package(ECM ${KF_MIN_VERSION} REQUIRED NO_MODULE)
set(CMAKE_MODULE_PATH ${ECM_MODULE_PATH})

include(KDEInstallDirs)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)
include(ECMSetupVersion)
include(ECMInstallIcons)
include(FeatureSummary)
include(KDEClangFormat)

option(SPATIALSQUID_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
if(SPATIALSQUID_SANITIZE)
    add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Core Gui Widgets)
if(BUILD_TESTING)
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Test)
endif()
find_package(KF6 ${KF_MIN_VERSION} REQUIRED COMPONENTS
    Config
    ConfigWidgets
    CoreAddons
    Crash
    I18n
    IconThemes
    WidgetsAddons
    XmlGui
)
find_package(PkgConfig REQUIRED)
pkg_check_modules(MYSOFA REQUIRED IMPORTED_TARGET libmysofa)

ecm_setup_version(${PROJECT_VERSION} VARIABLE_PREFIX SPATIALSQUID VERSION_HEADER ${CMAKE_CURRENT_BINARY_DIR}/spatialsquid_version.h)

add_subdirectory(src)
ki18n_install(po)
if(BUILD_TESTING)
    add_subdirectory(autotests)
endif()

file(GLOB_RECURSE ALL_CLANG_FORMAT_SOURCE_FILES src/*.cpp src/*.h autotests/*.cpp)
kde_clang_format(${ALL_CLANG_FORMAT_SOURCE_FILES})

file(GLOB ICONS icons/*-apps-com.infodatek.spatialsquid.png)
ecm_install_icons(ICONS ${ICONS} DESTINATION ${KDE_INSTALL_ICONDIR} THEME hicolor)
install(FILES icons/spatialsquid.svg DESTINATION ${KDE_INSTALL_ICONDIR}/hicolor/scalable/apps RENAME com.infodatek.spatialsquid.svg)
install(FILES com.infodatek.spatialsquid.desktop DESTINATION ${KDE_INSTALL_APPDIR})
install(FILES com.infodatek.spatialsquid.metainfo.xml DESTINATION ${KDE_INSTALL_METAINFODIR})
install(FILES com.infodatek.spatialsquid.mime.xml DESTINATION ${KDE_INSTALL_MIMEDIR} RENAME com.infodatek.spatialsquid.xml)

feature_summary(WHAT ALL INCLUDE_QUIET_PACKAGES FATAL_ON_MISSING_REQUIRED_PACKAGES)
