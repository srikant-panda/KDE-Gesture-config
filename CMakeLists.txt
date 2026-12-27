cmake_minimum_required(VERSION 3.16)

project(KDE-gesture-plugin VERSION 0.2.0 LANGUAGES NONE)

set(KF6_MIN_VERSION "6.0.0")

find_package(ECM ${KF6_MIN_VERSION} REQUIRED NO_MODULE)
set(CMAKE_MODULE_PATH ${ECM_MODULE_PATH})

include(KDEInstallDirs)
include(FeatureSummary)

find_package(KF6Package ${KF6_MIN_VERSION} REQUIRED)

# Installs effect/ to ${KDE_INSTALL_DATADIR}/kwin/effects/kde-gesture-plugin
# For user-local installation without root:
#   cmake -B build -G Ninja -DCMAKE_INSTALL_PREFIX="$HOME/.local"
#   cmake --build build
#   cmake --install build
kpackage_install_package(effect kde-gesture-plugin effects kwin)

feature_summary(WHAT ALL INCLUDE_QUIET_PACKAGES FATAL_ON_MISSING_REQUIRED_PACKAGES)
