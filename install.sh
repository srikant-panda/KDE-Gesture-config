#!/usr/bin/env bash
# User-level, distro-independent installer/uninstaller for KDE-gesture-plugin.
# Never requires root/sudo; installs into ~/.local/.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="${SCRIPT_DIR}/build"
INSTALL_PREFIX="${INSTALL_PREFIX:-${HOME}/.local}"
EFFECT_ID="kde-gesture-plugin"
OVERRIDE_PLUGIN="kde_gesture_override"

ACTION="install"
RUN_TESTS=0
SKIP_CACHE_CLEAR=0
CHECK_ONLY=0

# Output helpers (respect NO_COLOR / non-TTY)
if [[ -t 1 && -z "${NO_COLOR:-}" ]]; then
    C_RESET=$'\033[0m'
    C_BOLD=$'\033[1m'
    C_GREEN=$'\033[32m'
    C_YELLOW=$'\033[33m'
    C_RED=$'\033[31m'
    C_CYAN=$'\033[36m'
else
    C_RESET=""
    C_BOLD=""
    C_GREEN=""
    C_YELLOW=""
    C_RED=""
    C_CYAN=""
fi

log()  { printf '%s[KDE-gesture-plugin]%s %s\n' "$C_CYAN" "$C_RESET" "$*"; }
ok()   { printf '  %s[OK]%s      %s\n' "$C_GREEN" "$C_RESET" "$*"; }
miss() { printf '  %s[MISSING]%s %s\n' "$C_RED" "$C_RESET" "$*"; }
opt()  { printf '  %s[OPTIONAL]%s %s\n' "$C_YELLOW" "$C_RESET" "$*"; }
warn() { printf '%s[KDE-gesture-plugin] WARNING:%s %s\n' "$C_YELLOW" "$C_RESET" "$*" >&2; }
err()  { printf '%s[KDE-gesture-plugin] ERROR:%s %s\n' "$C_RED" "$C_RESET" "$*" >&2; }

usage() {
    cat <<'EOF'
Usage: ./install.sh [OPTIONS]

Options:
  --install            Check dependencies, build, and install to ~/.local (default)
  --check-deps         Only check build & runtime dependencies and print fixes
  --test               Build with unit tests enabled and run CTest
  --uninstall          Unload and remove installed plugin files from ~/.local
  --skip-cache-clear   Do not clear ~/.cache/kwin/qmlcache/
  --help, -h           Show this help message

Environment:
  INSTALL_PREFIX       Override install prefix (default: ~/.local)
  NO_COLOR             Disable colored output
EOF
}

# Detect distribution family from /etc/os-release
DISTRO_ID="unknown"
DISTRO_NAME="Linux"
DISTRO_FAMILY="unknown"

detect_distro() {
    if [[ -r /etc/os-release ]]; then
        # shellcheck disable=SC1091
        . /etc/os-release
        DISTRO_ID="${ID:-unknown}"
        DISTRO_NAME="${PRETTY_NAME:-${NAME:-Linux}}"
        local like="${ID_LIKE:-}"
        case " ${DISTRO_ID} ${like} " in
            *" arch "*|*" manjaro "*|*" endeavouros "*|*" cachyos "*)
                DISTRO_FAMILY="arch"
                ;;
            *" fedora "*|*" nobara "*|*" rhel "*|*" centos "*|*" almalinux "*|*" rocky "*)
                DISTRO_FAMILY="fedora"
                ;;
            *" debian "*|*" ubuntu "*|*" kubuntu "*|*" neon "*|*" linuxmint "*|*" pop "*)
                DISTRO_FAMILY="debian"
                ;;
            *" opensuse "*|*" suse "*|*" tumbleweed "*|*" leap "*)
                DISTRO_FAMILY="suse"
                ;;
            *" void "*)
                DISTRO_FAMILY="void"
                ;;
            *)
                DISTRO_FAMILY="unknown"
                ;;
        esac
    fi
}

print_install_commands() {
    local mode="${1:-required}" # required | optional | all

    local arch_req="sudo pacman -S --needed cmake ninja gcc extra-cmake-modules qt6-base qt6-declarative qt6-tools kconfig kcoreaddons ki18n kcmutils kpackage kservice"
    local arch_opt="sudo pacman -S --needed kwin vulkan-headers"

    local fed_req="sudo dnf install cmake ninja-build gcc-c++ extra-cmake-modules qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qttools kf6-kconfig-devel kf6-kcoreaddons-devel kf6-ki18n-devel kf6-kcmutils-devel kf6-kpackage-devel kf6-kservice"
    local fed_opt="sudo dnf install kwin-devel vulkan-headers"

    local deb_req="sudo apt update && sudo apt install cmake ninja-build g++ extra-cmake-modules qt6-base-dev qt6-declarative-dev qt6-tools-dev-tools qdbus-qt6 libkf6config-dev libkf6coreaddons-dev libkf6i18n-dev libkf6kcmutils-dev libkf6package-dev libkf6config-bin libkf6service-bin"
    local deb_opt="sudo apt install kwin-dev libvulkan-dev"

    local suse_req="sudo zypper install cmake ninja gcc-c++ extra-cmake-modules qt6-base-devel qt6-declarative-devel qt6-tools-qdbus kf6-kconfig-devel kf6-kcoreaddons-devel kf6-ki18n-devel kf6-kcmutils-devel kf6-kpackage-devel kf6-kservice"
    local suse_opt="sudo zypper install kwin6-devel vulkan-headers"

    local void_req="sudo xbps-install -S cmake ninja gcc extra-cmake-modules qt6-base-devel qt6-declarative-devel qt6-tools kf6-kconfig-devel kf6-kcoreaddons-devel kf6-ki18n-devel kf6-kcmutils-devel kf6-kpackage-devel kf6-kservice"
    local void_opt="sudo xbps-install -S kwin-devel Vulkan-Headers"

    print_one_distro() {
        local title="$1" req="$2" opt_cmd="$3"
        printf '\n%s%s:%s\n' "$C_BOLD" "$title" "$C_RESET"
        if [[ "$mode" == "required" || "$mode" == "all" ]]; then
            printf '  Required: %s\n' "$req"
        fi
        if [[ "$mode" == "optional" || "$mode" == "all" ]]; then
            printf '  Optional (native override plugin): %s\n' "$opt_cmd"
        fi
    }

    case "$DISTRO_FAMILY" in
        arch)
            print_one_distro "Fix on ${DISTRO_NAME}" "$arch_req" "$arch_opt"
            ;;
        fedora)
            print_one_distro "Fix on ${DISTRO_NAME}" "$fed_req" "$fed_opt"
            ;;
        debian)
            print_one_distro "Fix on ${DISTRO_NAME}" "$deb_req" "$deb_opt"
            ;;
        suse)
            print_one_distro "Fix on ${DISTRO_NAME}" "$suse_req" "$suse_opt"
            ;;
        void)
            print_one_distro "Fix on ${DISTRO_NAME}" "$void_req" "$void_opt"
            ;;
        *)
            printf '\nInstall the equivalent packages for your distribution (%s):\n' "$DISTRO_NAME"
            print_one_distro "Arch / Manjaro / EndeavourOS" "$arch_req" "$arch_opt"
            print_one_distro "Fedora / Nobara" "$fed_req" "$fed_opt"
            print_one_distro "Ubuntu / Kubuntu / KDE neon / Debian" "$deb_req" "$deb_opt"
            print_one_distro "openSUSE Tumbleweed / Leap" "$suse_req" "$suse_opt"
            print_one_distro "Void Linux" "$void_req" "$void_opt"
            ;;
    esac
    printf '\n'
}

find_qdbus() {
    if command -v qdbus6 >/dev/null 2>&1; then
        command -v qdbus6
    elif command -v qdbus-qt6 >/dev/null 2>&1; then
        command -v qdbus-qt6
    else
        return 1
    fi
}

# Search distro-independent CMake config directories (Arch, Fedora, Debian/Ubuntu multiarch, openSUSE, Void, /usr/local)
find_cmake_pkg() {
    local pkg="$1"
    local candidate
    local dirs=(
        "/usr/share/${pkg}"
        "/usr/share/${pkg}/cmake"
        "/usr/share/cmake/${pkg}"
        "/usr/lib/cmake/${pkg}"
        "/usr/lib64/cmake/${pkg}"
        "/usr/local/share/${pkg}"
        "/usr/local/share/cmake/${pkg}"
        "/usr/local/lib/cmake/${pkg}"
        "/usr/local/lib64/cmake/${pkg}"
    )

    for candidate in "${dirs[@]}"; do
        if [[ -d "$candidate" ]]; then
            printf '%s\n' "$candidate"
            return 0
        fi
    done

    # Handle Debian/Ubuntu multiarch paths like /usr/lib/x86_64-linux-gnu/cmake/<Pkg>
    for candidate in /usr/lib/*-linux-gnu/cmake/"${pkg}" /usr/lib/*-linux-musl/cmake/"${pkg}"; do
        if [[ -d "$candidate" ]]; then
            printf '%s\n' "$candidate"
            return 0
        fi
    done

    return 1
}

find_header() {
    local rel="$1"
    local candidate
    for candidate in "/usr/include/${rel}" "/usr/local/include/${rel}"; do
        if [[ -f "$candidate" ]]; then
            printf '%s\n' "$candidate"
            return 0
        fi
    done
    return 1
}

# Map a dependency label to package hint for the detected distro
pkg_hint() {
    local id="$1"
    case "${DISTRO_FAMILY}:${id}" in
        arch:cmake) echo "cmake" ;;
        arch:cxx) echo "gcc" ;;
        arch:buildtool) echo "ninja" ;;
        arch:qdbus) echo "qt6-tools" ;;
        arch:kbuildsycoca6) echo "kservice" ;;
        arch:kwriteconfig6) echo "kconfig" ;;
        arch:kpackagetool6) echo "kpackage" ;;
        arch:ECM) echo "extra-cmake-modules" ;;
        arch:Qt6Core|arch:Qt6DBus|arch:Qt6Gui|arch:Qt6Test) echo "qt6-base" ;;
        arch:Qt6Quick) echo "qt6-declarative" ;;
        arch:KF6Config) echo "kconfig" ;;
        arch:KF6CoreAddons) echo "kcoreaddons" ;;
        arch:KF6I18n) echo "ki18n" ;;
        arch:KF6KCMUtils) echo "kcmutils" ;;
        arch:KF6Package) echo "kpackage" ;;
        arch:KWin) echo "kwin" ;;
        arch:vulkan) echo "vulkan-headers" ;;

        fedora:cmake) echo "cmake" ;;
        fedora:cxx) echo "gcc-c++" ;;
        fedora:buildtool) echo "ninja-build" ;;
        fedora:qdbus) echo "qt6-qttools" ;;
        fedora:kbuildsycoca6) echo "kf6-kservice" ;;
        fedora:kwriteconfig6) echo "kf6-kconfig" ;;
        fedora:kpackagetool6) echo "kf6-kpackage" ;;
        fedora:ECM) echo "extra-cmake-modules" ;;
        fedora:Qt6Core|fedora:Qt6DBus|fedora:Qt6Gui|fedora:Qt6Test) echo "qt6-qtbase-devel" ;;
        fedora:Qt6Quick) echo "qt6-qtdeclarative-devel" ;;
        fedora:KF6Config) echo "kf6-kconfig-devel" ;;
        fedora:KF6CoreAddons) echo "kf6-kcoreaddons-devel" ;;
        fedora:KF6I18n) echo "kf6-ki18n-devel" ;;
        fedora:KF6KCMUtils) echo "kf6-kcmutils-devel" ;;
        fedora:KF6Package) echo "kf6-kpackage-devel" ;;
        fedora:KWin) echo "kwin-devel" ;;
        fedora:vulkan) echo "vulkan-headers" ;;

        debian:cmake) echo "cmake" ;;
        debian:cxx) echo "g++" ;;
        debian:buildtool) echo "ninja-build" ;;
        debian:qdbus) echo "qdbus-qt6" ;;
        debian:kbuildsycoca6) echo "libkf6service-bin" ;;
        debian:kwriteconfig6) echo "libkf6config-bin" ;;
        debian:kpackagetool6) echo "libkf6package-dev" ;;
        debian:ECM) echo "extra-cmake-modules" ;;
        debian:Qt6Core|debian:Qt6DBus|debian:Qt6Gui|debian:Qt6Test) echo "qt6-base-dev" ;;
        debian:Qt6Quick) echo "qt6-declarative-dev" ;;
        debian:KF6Config) echo "libkf6config-dev" ;;
        debian:KF6CoreAddons) echo "libkf6coreaddons-dev" ;;
        debian:KF6I18n) echo "libkf6i18n-dev" ;;
        debian:KF6KCMUtils) echo "libkf6kcmutils-dev" ;;
        debian:KF6Package) echo "libkf6package-dev" ;;
        debian:KWin) echo "kwin-dev" ;;
        debian:vulkan) echo "libvulkan-dev" ;;

        suse:cmake) echo "cmake" ;;
        suse:cxx) echo "gcc-c++" ;;
        suse:buildtool) echo "ninja" ;;
        suse:qdbus) echo "qt6-tools-qdbus" ;;
        suse:kbuildsycoca6) echo "kf6-kservice" ;;
        suse:kwriteconfig6) echo "kf6-kconfig" ;;
        suse:kpackagetool6) echo "kf6-kpackage" ;;
        suse:ECM) echo "extra-cmake-modules" ;;
        suse:Qt6Core|suse:Qt6DBus|suse:Qt6Gui|suse:Qt6Test) echo "qt6-base-devel" ;;
        suse:Qt6Quick) echo "qt6-declarative-devel" ;;
        suse:KF6Config) echo "kf6-kconfig-devel" ;;
        suse:KF6CoreAddons) echo "kf6-kcoreaddons-devel" ;;
        suse:KF6I18n) echo "kf6-ki18n-devel" ;;
        suse:KF6KCMUtils) echo "kf6-kcmutils-devel" ;;
        suse:KF6Package) echo "kf6-kpackage-devel" ;;
        suse:KWin) echo "kwin6-devel" ;;
        suse:vulkan) echo "vulkan-headers" ;;

        void:cmake) echo "cmake" ;;
        void:cxx) echo "gcc" ;;
        void:buildtool) echo "ninja" ;;
        void:qdbus) echo "qt6-tools" ;;
        void:kbuildsycoca6) echo "kf6-kservice" ;;
        void:kwriteconfig6) echo "kf6-kconfig" ;;
        void:kpackagetool6) echo "kf6-kpackage" ;;
        void:ECM) echo "extra-cmake-modules" ;;
        void:Qt6Core|void:Qt6DBus|void:Qt6Gui|void:Qt6Test) echo "qt6-base-devel" ;;
        void:Qt6Quick) echo "qt6-declarative-devel" ;;
        void:KF6Config) echo "kf6-kconfig-devel" ;;
        void:KF6CoreAddons) echo "kf6-kcoreaddons-devel" ;;
        void:KF6I18n) echo "kf6-ki18n-devel" ;;
        void:KF6KCMUtils) echo "kf6-kcmutils-devel" ;;
        void:KF6Package) echo "kf6-kpackage-devel" ;;
        void:KWin) echo "kwin-devel" ;;
        void:vulkan) echo "Vulkan-Headers" ;;

        *) echo "$id" ;;
    esac
}

add_unique() {
    local -n arr="$1"
    local val="$2"
    local existing
    for existing in "${arr[@]:-}"; do
        [[ "$existing" == "$val" ]] && return 0
    done
    arr+=("$val")
}

check_dependencies() {
    detect_distro
    log "Detected OS: ${DISTRO_NAME} (family: ${DISTRO_FAMILY})"
    log "Checking build tools..."

    local missing_req=()
    local missing_req_pkgs=()
    local missing_opt=()
    local missing_opt_pkgs=()
    local path=""

    # --- Required build tools ---
    if path="$(command -v cmake 2>/dev/null)"; then
        ok "cmake ($(cmake --version | head -n1))"
    else
        miss "cmake -> install $(pkg_hint cmake)"
        missing_req+=("cmake")
        add_unique missing_req_pkgs "$(pkg_hint cmake)"
    fi

    if path="$(command -v c++ 2>/dev/null)"; then
        ok "c++ compiler (${path})"
    elif path="$(command -v g++ 2>/dev/null)"; then
        ok "c++ compiler (${path})"
    elif path="$(command -v clang++ 2>/dev/null)"; then
        ok "c++ compiler (${path})"
    else
        miss "C++20/23 compiler -> install $(pkg_hint cxx)"
        missing_req+=("c++ compiler")
        add_unique missing_req_pkgs "$(pkg_hint cxx)"
    fi

    if path="$(command -v ninja 2>/dev/null)"; then
        ok "ninja (${path})"
    elif path="$(command -v make 2>/dev/null)"; then
        ok "make (${path}) [ninja recommended for faster builds]"
    else
        miss "ninja or make -> install $(pkg_hint buildtool)"
        missing_req+=("ninja (or make)")
        add_unique missing_req_pkgs "$(pkg_hint buildtool)"
    fi

    # --- Required runtime KDE / Qt tools ---
    log "Checking KDE & Qt runtime tools..."
    if path="$(find_qdbus)"; then
        ok "qdbus (${path})"
    else
        miss "qdbus6 / qdbus-qt6 -> install $(pkg_hint qdbus)"
        missing_req+=("qdbus6 / qdbus-qt6")
        add_unique missing_req_pkgs "$(pkg_hint qdbus)"
    fi

    local rt
    for rt in kbuildsycoca6 kwriteconfig6 kpackagetool6; do
        if path="$(command -v "$rt" 2>/dev/null)"; then
            ok "${rt} (${path})"
        else
            miss "${rt} -> install $(pkg_hint "$rt")"
            missing_req+=("$rt")
            add_unique missing_req_pkgs "$(pkg_hint "$rt")"
        fi
    done

    # --- Required CMake development packages ---
    log "Checking required Qt 6 & KDE Frameworks 6 development packages..."
    local pkg
    local req_pkgs=(ECM Qt6Core Qt6DBus Qt6Gui Qt6Quick KF6Config KF6CoreAddons KF6I18n KF6KCMUtils KF6Package)
    if [[ "$RUN_TESTS" -eq 1 ]]; then
        req_pkgs+=(Qt6Test)
    fi

    for pkg in "${req_pkgs[@]}"; do
        if path="$(find_cmake_pkg "$pkg")"; then
            ok "${pkg} (${path})"
        else
            miss "${pkg} -> install $(pkg_hint "$pkg")"
            missing_req+=("$pkg")
            add_unique missing_req_pkgs "$(pkg_hint "$pkg")"
        fi
    done

    # --- Optional native C++ KWin override plugin ---
    log "Checking optional native KWin override plugin dependencies..."
    local has_kwin_dev=0
    local has_vulkan=0

    if path="$(find_cmake_pkg KWin)" && find_header "kwin/input.h" >/dev/null 2>&1; then
        ok "KWin dev package & headers (${path})"
        has_kwin_dev=1
    else
        opt "KWin dev headers not found -> install $(pkg_hint KWin)"
        missing_opt+=("KWin dev headers")
        add_unique missing_opt_pkgs "$(pkg_hint KWin)"
    fi

    if find_header "vulkan/vulkan.h" >/dev/null 2>&1; then
        ok "Vulkan headers (/usr/include/vulkan/vulkan.h)"
        has_vulkan=1
    else
        opt "Vulkan headers not found -> install $(pkg_hint vulkan)"
        missing_opt+=("vulkan-headers")
        add_unique missing_opt_pkgs "$(pkg_hint vulkan)"
    fi

    if [[ "$has_kwin_dev" -eq 1 && "$has_vulkan" -eq 1 ]]; then
        log "Native override plugin (kde_gesture_override.so) WILL be built."
        log "  Enables: built-in 3-finger swipe blocking, live Alt+Tab Task Switcher,"
        log "           Windows-style Overview, and smooth proportional brightness/volume."
    else
        warn "Optional native override plugin will be SKIPPED (missing: ${missing_opt[*]})."
        warn "The declarative QML effect + System Settings KCM will still build, but KDE's"
        warn "built-in 3-finger swipe and interactive Alt+Tab Task Switcher need it."
        case "$DISTRO_FAMILY" in
            arch)   warn "Install optional deps: sudo pacman -S --needed ${missing_opt_pkgs[*]}" ;;
            fedora) warn "Install optional deps: sudo dnf install ${missing_opt_pkgs[*]}" ;;
            debian) warn "Install optional deps: sudo apt install ${missing_opt_pkgs[*]}" ;;
            suse)   warn "Install optional deps: sudo zypper install ${missing_opt_pkgs[*]}" ;;
            void)   warn "Install optional deps: sudo xbps-install -S ${missing_opt_pkgs[*]}" ;;
            *)      print_install_commands optional >&2 ;;
        esac
    fi

    if [[ ${#missing_req[@]} -gt 0 ]]; then
        err "Missing ${#missing_req[@]} required dependenc(ies): ${missing_req[*]}"
        case "$DISTRO_FAMILY" in
            arch)   printf '\n%sRun this command to fix instantly:%s\n  sudo pacman -S --needed %s\n\n' "$C_BOLD" "$C_RESET" "${missing_req_pkgs[*]}" >&2 ;;
            fedora) printf '\n%sRun this command to fix instantly:%s\n  sudo dnf install %s\n\n' "$C_BOLD" "$C_RESET" "${missing_req_pkgs[*]}" >&2 ;;
            debian) printf '\n%sRun this command to fix instantly:%s\n  sudo apt update && sudo apt install %s\n\n' "$C_BOLD" "$C_RESET" "${missing_req_pkgs[*]}" >&2 ;;
            suse)   printf '\n%sRun this command to fix instantly:%s\n  sudo zypper install %s\n\n' "$C_BOLD" "$C_RESET" "${missing_req_pkgs[*]}" >&2 ;;
            void)   printf '\n%sRun this command to fix instantly:%s\n  sudo xbps-install -S %s\n\n' "$C_BOLD" "$C_RESET" "${missing_req_pkgs[*]}" >&2 ;;
            *)      print_install_commands required >&2 ;;
        esac
        exit 1
    fi

    log "All required dependencies are satisfied."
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
    local qdbus_bin
    if qdbus_bin="$(find_qdbus)"; then
        if "$qdbus_bin" org.kde.KWin /Effects org.kde.kwin.Effects.isEffectLoaded "$EFFECT_ID" 2>/dev/null | grep -q true; then
            log "Unloading running effect '${EFFECT_ID}'..."
            "$qdbus_bin" org.kde.KWin /Effects org.kde.kwin.Effects.unloadEffect "$EFFECT_ID" >/dev/null 2>&1 || true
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

    local qdbus_cmd="qdbus6"
    command -v qdbus6 >/dev/null 2>&1 || qdbus_cmd="qdbus-qt6"

    local found_kcm=""
    local found_override=""
    local p
    for p in "${INSTALL_PREFIX}/lib/plugins" "${INSTALL_PREFIX}/lib64/plugins" "${INSTALL_PREFIX}"/lib/*-linux-gnu/plugins; do
        [[ -f "${p}/plasma/kcms/systemsettings/kcm_kde_gesture_plugin.so" ]] && found_kcm="${p}/plasma/kcms/systemsettings/kcm_kde_gesture_plugin.so"
        [[ -f "${p}/kwin/plugins/${OVERRIDE_PLUGIN}.so" ]] && found_override="${p}/kwin/plugins/${OVERRIDE_PLUGIN}.so"
    done

    cat <<EOF

${C_GREEN}${C_BOLD}[KDE-gesture-plugin] Installation complete!${C_RESET}
  Effect:          ${INSTALL_PREFIX}/share/kwin/effects/${EFFECT_ID}/
  Task Switcher:   ${INSTALL_PREFIX}/share/kwin/tabbox/centered_thumbnail_grid/
  KCM:             ${found_kcm:-not found}
  Desktop entry:   ${INSTALL_PREFIX}/share/applications/kcm_kde_gesture_plugin.desktop
  Command runner:  ${INSTALL_PREFIX}/bin/kde-gesture-command-runner
  D-Bus service:   ${INSTALL_PREFIX}/share/dbus-1/services/org.kde.gestureplugin.CommandRunner.service
  Override plugin: ${found_override:-skipped (install KWin dev headers + vulkan-headers to enable)}

Next steps:
  1. Log out of KDE Plasma and log back in once so KWin loads the new plugin
     and clears its in-memory QML cache.
  2. (If you skipped the native override plugin) enable '${EFFECT_ID}' in:
       System Settings -> Window Management -> Desktop Effects
     or run:
       kwriteconfig6 --file kwinrc --group Plugins --key ${EFFECT_ID}Enabled true
       ${qdbus_cmd} org.kde.KWin /Effects org.kde.kwin.Effects.loadEffect ${EFFECT_ID}
  3. Open settings:
       kcmshell6 kcm_kde_gesture_plugin
     (or System Settings -> Window Management -> Touchpad Gestures (KDE Plugin))
EOF

    if [[ -n "$found_kcm" ]]; then
        local kcm_plugin_root="${found_kcm%/plasma/kcms/systemsettings/kcm_kde_gesture_plugin.so}"
        if [[ ":${QT_PLUGIN_PATH:-}:" != *":${kcm_plugin_root}:"* ]]; then
            printf '\n%sNote:%s Your current shell QT_PLUGIN_PATH does not list %s.\n' "$C_YELLOW" "$C_RESET" "$kcm_plugin_root"
            printf '  If System Settings does not show the page after logging back in, add to ~/.profile:\n'
            printf '    export QT_PLUGIN_PATH="%s${QT_PLUGIN_PATH:+:$QT_PLUGIN_PATH}"\n' "$kcm_plugin_root"
        fi
    fi
}

do_uninstall() {
    detect_distro
    log "Uninstalling KDE-gesture-plugin from ${INSTALL_PREFIX}..."
    unload_effect_if_running

    if command -v kwriteconfig6 >/dev/null 2>&1; then
        kwriteconfig6 --file kwinrc --group Plugins --key "${EFFECT_ID}Enabled" --delete >/dev/null 2>&1 || true
    fi

    if command -v kpackagetool6 >/dev/null 2>&1; then
        kpackagetool6 --type KWin/Effect --remove "$EFFECT_ID" >/dev/null 2>&1 || true
    fi

    rm -rf "${INSTALL_PREFIX}/share/kwin/effects/${EFFECT_ID}" \
           "${INSTALL_PREFIX}/share/kwin/tabbox/centered_thumbnail_grid"
    rm -f "${INSTALL_PREFIX}/share/applications/kcm_kde_gesture_plugin.desktop" \
          "${INSTALL_PREFIX}/bin/kde-gesture-command-runner" \
          "${INSTALL_PREFIX}/share/dbus-1/services/org.kde.gestureplugin.CommandRunner.service"

    local p
    for p in "${INSTALL_PREFIX}/lib/plugins" "${INSTALL_PREFIX}/lib64/plugins" "${INSTALL_PREFIX}"/lib/*-linux-gnu/plugins; do
        rm -f "${p}/plasma/kcms/systemsettings/kcm_kde_gesture_plugin.so" \
              "${p}/kwin/plugins/${OVERRIDE_PLUGIN}.so"
    done

    clear_qml_cache

    if command -v kbuildsycoca6 >/dev/null 2>&1; then
        kbuildsycoca6 --noincremental >/dev/null 2>&1 || true
    fi

    log "Uninstall complete. Saved mappings in ~/.config/kwinrc [Effect-kde-gesture-plugin] were kept."
    log "To delete saved settings too, remove the [Effect-kde-gesture-plugin] section from ~/.config/kwinrc."
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --install)
            ACTION="install"
            ;;
        --check-deps)
            CHECK_ONLY=1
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

if [[ "$CHECK_ONLY" -eq 1 ]]; then
    check_dependencies
elif [[ "$ACTION" == "uninstall" ]]; then
    do_uninstall
else
    do_install
fi
