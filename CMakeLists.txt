cmake_minimum_required(VERSION 3.16)

project(KDE-gesture-plugin VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

set(QT_MIN_VERSION "6.6.0")
set(KF6_MIN_VERSION "6.0.0")

find_package(ECM ${KF6_MIN_VERSION} REQUIRED NO_MODULE)
set(CMAKE_MODULE_PATH ${ECM_MODULE_PATH})

include(KDEInstallDirs)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)
include(FeatureSummary)
include(CTest)

find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS
    Core
    DBus
    Gui
    Quick
)

find_package(KF6 ${KF6_MIN_VERSION} REQUIRED COMPONENTS
    Config
    CoreAddons
    I18n
    KCMUtils
    Package
)

# Declarative KWin effect package -> ${KDE_INSTALL_DATADIR}/kwin/effects/kde-gesture-plugin
kpackage_install_package(effect kde-gesture-plugin effects kwin)

# Windows-style Centered Thumbnail Grid Task Switcher -> ${KDE_INSTALL_DATADIR}/kwin/tabbox/centered_thumbnail_grid
install(DIRECTORY tabbox/centered_thumbnail_grid DESTINATION ${KDE_INSTALL_DATADIR}/kwin/tabbox)

# Standalone Kirigami KCM -> ${KDE_INSTALL_PLUGINDIR}/plasma/kcms/systemsettings/
# (Links only Qt 6 and KF6; no libkwin dependency.)
add_subdirectory(kcm)

# Opt-in validated command runner -> ${KDE_INSTALL_BINDIR}/kde-gesture-command-runner
# (D-Bus activated; AllowCustomCommands defaults to false; no shell interpreter.)
add_subdirectory(command-runner)

# Optional native C++ KWin override plugin -> ${KDE_INSTALL_PLUGINDIR}/kwin/plugins/kde_gesture_override.so
# Built automatically when KWin dev headers + vulkan-headers are available.
# Intercepts enabled gestures BEFORE KWin's built-in GlobalShortcut filter and
# provides Windows 11-style context-aware Overview / Show Desktop behavior.
find_package(KWin QUIET)
if(KWin_FOUND)
    message(STATUS "KWin ${KWin_VERSION} found: building native kde_gesture_override plugin")
    add_subdirectory(kwin-plugin)
else()
    message(STATUS "KWin dev package or Vulkan headers not found: skipping optional kde_gesture_override plugin")
    message(STATUS "  Run './install.sh --check-deps' for distro-specific install commands.")
endif()

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

feature_summary(WHAT ALL INCLUDE_QUIET_PACKAGES FATAL_ON_MISSING_REQUIRED_PACKAGES)
