#!/usr/bin/env bash
# User-level installer/uninstaller for KDE-gesture-plugin (v1.0.0)
# Never requires root/sudo; installs into ~/.local/.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="${SCRIPT_DIR}/build"
INSTALL_PREFIX="${HOME}/.local"
EFFECT_ID="kde-gesture-plugin"

ACTION="install"
RUN_TESTS=0
SKIP_CACHE_CLEAR=0

usage() {
    cat <<'EOF'
Usage: ./install.sh [OPTIONS]

Options:
  --install            Build and install to ~/.local (default)
  --uninstall          Unload and remove installed plugin files from ~/.local
  --test               Configure with tests enabled and run CTest after building
  --skip-cache-clear   Do not clear ~/.cache/kwin/qmlcache/
  --help, -h           Show this help message
EOF
}

log() {
    printf '[KDE-gesture-plugin] %s\n' "$*"
}

warn() {
    printf '[KDE-gesture-plugin] WARNING: %s\n' "$*" >&2
}

err() {
    printf '[KDE-gesture-plugin] ERROR: %s\n' "$*" >&2
}

check_dependencies() {
    local missing=()

    for cmd in cmake c++ qdbus6 kpackagetool6 kbuildsycoca6; do
        if ! command -v "$cmd" >/dev/null 2>&1; then
            missing+=("$cmd")
        fi
    done

    if ! command -v ninja >/dev/null 2>&1 && ! command -v make >/dev/null 2>&1; then
        missing+=("ninja (or make)")
    fi

    # Check required CMake config packages
    [[ -d /usr/share/ECM || -d /usr/lib/cmake/ECM ]] || missing+=("extra-cmake-modules (ECM)")
    [[ -d /usr/lib/cmake/Qt6Core || -d /usr/lib64/cmake/Qt6Core ]] || missing+=("Qt6 development files")
    [[ -d /usr/lib/cmake/Qt6Quick || -d /usr/lib64/cmake/Qt6Quick ]] || missing+=("Qt6Quick development files")
    [[ -d /usr/lib/cmake/KF6KCMUtils || -d /usr/lib64/cmake/KF6KCMUtils ]] || missing+=("KF6 KCMUtils")
    [[ -d /usr/lib/cmake/KF6Config || -d /usr/lib64/cmake/KF6Config ]] || missing+=("KF6 Config")
    [[ -d /usr/lib/cmake/KF6CoreAddons || -d /usr/lib64/cmake/KF6CoreAddons ]] || missing+=("KF6 CoreAddons")
    [[ -d /usr/lib/cmake/KF6I18n || -d /usr/lib64/cmake/KF6I18n ]] || missing+=("KF6 I18n")
    [[ -d /usr/lib/cmake/KF6Package || -d /usr/lib64/cmake/KF6Package ]] || missing+=("KF6 Package")

    # Informational check for KWin development package (not required for v1.0.0 QML/KCM build)
    if [[ -d /usr/include/kwin && ( -d /usr/lib/cmake/KWin || -d /usr/lib64/cmake/KWin ) ]]; then
        log "KWin dev headers detected (/usr/include/kwin)."
    else
        log "Note: KWin dev headers not found (not required for v1.0.0 declarative effect + KCM)."
    fi

    if [[ ${#missing[@]} -gt 0 ]]; then
        err "Missing required build/runtime dependencies:"
        for dep in "${missing[@]}"; do
            printf '  - %s\n' "$dep" >&2
        done
        exit 1
    fi

    log "All required dependencies found."
}

clear_qml_cache() {
    if [[ "$SKIP_CACHE_CLEAR" -eq 1 ]]; then
        log "Skipping QML cache cleanup (--skip-cache-clear)."
        return
    fi

    local cache_dir="${XDG_CACHE_HOME:-${HOME}/.cache}/kwin/qmlcache"
    if [[ -d "$cache_dir" ]]; then
        log "Clearing KWin on-disk QML cache: ${cache_dir}"
        rm -rf "${cache_dir:?}/"*
    fi
}

unload_effect_if_running() {
    if command -v qdbus6 >/dev/null 2>&1; then
        if qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.isEffectLoaded "$EFFECT_ID" 2>/dev/null | grep -q true; then
            log "Unloading running effect '${EFFECT_ID}'..."
            qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.unloadEffect "$EFFECT_ID" >/dev/null 2>&1 || true
        fi
    fi
}

do_install() {
    check_dependencies

    local generator="Ninja"
    if ! command -v ninja >/dev/null 2>&1; then
        generator="Unix Makefiles"
    fi

    local testing_flag="OFF"
    if [[ "$RUN_TESTS" -eq 1 ]]; then
        testing_flag="ON"
    fi

    log "Configuring build in ${BUILD_DIR} (prefix: ${INSTALL_PREFIX}, generator: ${generator})..."
    cmake -S "$SCRIPT_DIR" -B "$BUILD_DIR" -G "$generator" \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="$INSTALL_PREFIX" \
        -DBUILD_TESTING="$testing_flag"

    log "Building KDE-gesture-plugin..."
    cmake --build "$BUILD_DIR"

    if [[ "$RUN_TESTS" -eq 1 ]]; then
        log "Running automated unit tests (CTest)..."
        ctest --test-dir "$BUILD_DIR" --output-on-failure
    fi

    unload_effect_if_running

    log "Installing to ${INSTALL_PREFIX}..."
    cmake --install "$BUILD_DIR"

    log "Refreshing KDE service cache..."
    kbuildsycoca6 --noincremental >/dev/null 2>&1 || true

    clear_qml_cache

    cat <<EOF

[KDE-gesture-plugin] Installation complete!
  Effect:         ${INSTALL_PREFIX}/share/kwin/effects/${EFFECT_ID}/
  KCM:            ${INSTALL_PREFIX}/lib/plugins/plasma/kcms/systemsettings/kcm_kde_gesture_plugin.so
  Desktop entry:  ${INSTALL_PREFIX}/share/applications/kcm_kde_gesture_plugin.desktop
  Command runner: ${INSTALL_PREFIX}/bin/kde-gesture-command-runner
  D-Bus service:  ${INSTALL_PREFIX}/share/dbus-1/services/org.kde.gestureplugin.CommandRunner.service

Next steps:
  1. If upgrading from an already-loaded version, log out and log back in once
     so KWin clears its in-memory QML component cache.
  2. Enable the effect (System Settings -> Window Management -> Desktop Effects)
     or run:
       kwriteconfig6 --file kwinrc --group Plugins --key ${EFFECT_ID}Enabled true
       qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.loadEffect ${EFFECT_ID}
  3. Open settings:
       kcmshell6 kcm_kde_gesture_plugin
     (or System Settings -> Window Management -> Touchpad Gestures (KDE Plugin))
EOF
}

do_uninstall() {
    log "Uninstalling KDE-gesture-plugin from ${INSTALL_PREFIX}..."
    unload_effect_if_running

    if command -v kwriteconfig6 >/dev/null 2>&1; then
        kwriteconfig6 --file kwinrc --group Plugins --key "${EFFECT_ID}Enabled" --delete >/dev/null 2>&1 || true
    fi

    if command -v kpackagetool6 >/dev/null 2>&1; then
        kpackagetool6 --type KWin/Effect --remove "$EFFECT_ID" >/dev/null 2>&1 || true
    fi

    rm -rf "${INSTALL_PREFIX}/share/kwin/effects/${EFFECT_ID}"
    rm -f "${INSTALL_PREFIX}/lib/plugins/plasma/kcms/systemsettings/kcm_kde_gesture_plugin.so" \
          "${INSTALL_PREFIX}/lib64/plugins/plasma/kcms/systemsettings/kcm_kde_gesture_plugin.so" \
          "${INSTALL_PREFIX}/lib/plugins/kwin/plugins/kde_gesture_override.so" \
          "${INSTALL_PREFIX}/lib64/plugins/kwin/plugins/kde_gesture_override.so" \
          "${INSTALL_PREFIX}/share/applications/kcm_kde_gesture_plugin.desktop" \
          "${INSTALL_PREFIX}/bin/kde-gesture-command-runner" \
          "${INSTALL_PREFIX}/share/dbus-1/services/org.kde.gestureplugin.CommandRunner.service"

    clear_qml_cache

    if command -v kbuildsycoca6 >/dev/null 2>&1; then
        kbuildsycoca6 --noincremental >/dev/null 2>&1 || true
    fi

    log "Uninstall complete. User mappings in ~/.config/kwinrc [Effect-kde-gesture-plugin] were preserved."
    log "To remove saved mappings too: kwriteconfig6 --file kwinrc --group Effect-kde-gesture-plugin --key Enabled --delete"
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --install)
            ACTION="install"
            ;;
        --uninstall)
            ACTION="uninstall"
            ;;
        --test)
            RUN_TESTS=1
            ;;
        --skip-cache-clear)
            SKIP_CACHE_CLEAR=1
            ;;
        --help|-h)
            usage
            exit 0
            ;;
        *)
            err "Unknown option: $1"
            usage
            exit 1
            ;;
    esac
    shift
done

if [[ "${EUID}" -eq 0 ]]; then
    warn "This script is designed for user-level installation without root/sudo."
    warn "Running as root will install into /root/.local instead of your user account."
fi

if [[ "$ACTION" == "uninstall" ]]; then
    do_uninstall
else
    do_install
fi
