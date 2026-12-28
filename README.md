# KDE-gesture-plugin

Native touchpad gesture customization plugin for **KDE Plasma 6 (Wayland)** with a clean Kirigami System Settings page, persistent KConfig storage, live reload, interactive Alt+Tab Task Switcher, Windows-style Overview behavior, and smooth vertical brightness/volume control.

- **Version:** `1.0.0`
- **Author:** Srikant Panda
- **Target:** KDE Plasma 6 / KWin on Wayland (works across Linux distributions)
- **License:** GPL-2.0-or-later

---

## Contents

- [Features](#features)
- [Default Gestures & Settings](#default-gestures--settings)
- [Dependencies](#dependencies)
- [Install Dependencies (by Distribution)](#install-dependencies-by-distribution)
  - [Arch / Manjaro / EndeavourOS / CachyOS](#arch-linux--manjaro--endeavouros--cachyos) · [Fedora / Nobara](#fedora--nobara) · [Ubuntu / Kubuntu / KDE neon / Debian](#ubuntu--kubuntu--kde-neon--debian) · [openSUSE](#opensuse-tumbleweed--leap) · [Void](#void-linux)
- [Quick Start (Installation)](#quick-start-github)
- [Manual CMake Build](#manual-cmake-build)
- [Updating](#updating-after-pulling-changes-or-upgrading-kwin)
- [Uninstalling](#uninstalling)
- [Troubleshooting](#troubleshooting)
- [Project Structure](#project-structure)
- [Documentation](#documentation)
- [License](#license)

---

## Features

- **Custom 3- and 4-finger touchpad gestures** (swipes + 4-finger pinch in/out).
- **Overrides conflicting KDE gestures** when the optional native KWin plugin (`kde_gesture_override`) is built (blocks built-in 3-finger horizontal desktop switching).
- **Interactive Alt+Tab Task Switcher** with smooth finger-by-finger stepping, dedicated **Task switcher sensitivity**, and **end-stop clamping** (stops at the first/last window instead of looping).
- **Windows-style context-aware Overview** (e.g. closing Overview cleanly on swipe down / minimize / maximize).
- **Merged 4-finger vertical swipe** card in System Settings (`Volume` or `Brightness`) with smooth proportional control (`0.30 %/px`, direct PowerDevil `setBrightness` for brightness).
- **Live configuration reload** via `KConfigBase::Notify` + `KConfigWatcher` (changes apply immediately on **Apply**, no restart needed).
- **Simple, responsive Kirigami UI** with click-anywhere dropdowns (`wheelEnabled: false`), friendly labels, and a **Test Gestures** page.
- **Opt-in safe custom commands** via a dedicated D-Bus runner (`kde-gesture-command-runner`) — disabled by default, no shell interpreter (`sh`/`bash`), strict argument validation.
- **User-level install (`~/.local/`)** — no `sudo` required to build, install, or uninstall.

---

## Default Gestures & Settings

### Feel & Timing Defaults

| Setting | Default | Config Key (`kwinrc`) |
|---------|---------|-----------------------|
| Swipe sensitivity | `50%` | `SwipeThreshold=65` |
| Pinch sensitivity | `57%` | `PinchThreshold=60` |
| Task switcher sensitivity | `50%` | `TaskSwitcherThreshold=65` |
| Repeat delay | `150 ms` | `DebounceMs=150` |
| Touchpad gestures | On | `Enabled=true` |
| Apps & commands | Off | `AllowCustomCommands=false` |

### Default Gesture Mappings

| Gesture | Action Type | Default Action |
|---------|-------------|----------------|
| Three-finger swipe left | `WindowManagement` | `PreviousWindow` (interactive `Alt+Shift+Tab`) |
| Three-finger swipe right | `WindowManagement` | `NextWindow` (interactive `Alt+Tab`) |
| Three-finger swipe up | `KWinEffect` | `Overview` |
| Three-finger swipe down | `WindowManagement` | `Minimize` |
| Four-finger swipe left | `VirtualDesktop` | `Next` (natural direction) |
| Four-finger swipe right | `VirtualDesktop` | `Previous` (natural direction) |
| Four-finger vertical swipe (up / down) | `SystemControl` | `Brightness` (`BrightnessUp` / `BrightnessDown`) |
| Four-finger pinch in | `WindowManagement` | `Maximize` |
| Four-finger pinch out | `WindowManagement` | `Maximize` |

### Supported Action Types

| UI Label | `ActionType` | Available Values |
|----------|--------------|------------------|
| Window | `WindowManagement` | `PreviousWindow`, `NextWindow`, `Minimize`, `Maximize`, `Close` |
| Desktop Effect | `KWinEffect` | `Overview`, `ShowDesktop` (or any effect ID) |
| Virtual Desktop | `VirtualDesktop` | `Next`, `Previous` |
| Volume / Brightness | `SystemControl` | `Volume`, `Brightness` (paired on 4-finger vertical), or `VolumeUp`, `VolumeDown`, `VolumeMute`, `BrightnessUp`, `BrightnessDown` |
| Shortcut | `Shortcut` | Any KWin global shortcut name from `org.kde.kglobalaccel /component/kwin` |
| App / Command | `Command` | Validated local executable path/command (requires enabling **Apps & commands**) |

---

## Dependencies

### Required (builds the QML effect, System Settings KCM, and command runner)

| Dependency | Purpose |
|------------|---------|
| `cmake` (>= 3.16), `ninja` (or `make`), C++20/23 compiler | Build system and compiler |
| Extra CMake Modules (`ECM` >= 6.0) | KDE CMake macros and install paths |
| Qt 6 (`Core`, `DBus`, `Gui`, `Quick`, `Test` for `--test`) >= 6.6 | UI, D-Bus, and unit tests |
| KDE Frameworks 6 (`Config`, `CoreAddons`, `I18n`, `KCMUtils`, `Package`) >= 6.0 | KConfig, KCM, translations, and packaging |
| Runtime tools: `qdbus6` / `qdbus-qt6`, `kbuildsycoca6`, `kwriteconfig6`, `kpackagetool6` | Effect loading, config CLI, and KDE cache refresh |

### Optional (recommended — builds native `kde_gesture_override.so`)

| Dependency | Purpose |
|------------|---------|
| KWin 6 development package (`kwin` / `kwin-devel` / `kwin-dev` / `kwin6-devel`) | Enables `InputEventFilter` to override conflicting KDE gestures, run the interactive Task Switcher, and drive smooth brightness/volume |
| Vulkan headers (`vulkan-headers` / `libvulkan-dev` / `Vulkan-Headers`) | Required by KWin's C++ headers during compilation |

> **Important:** `kde_gesture_override.so` links against your system's `libkwin`. Whenever your distro upgrades **KWin** to a new version (e.g. `6.8.4` → `6.9.0`), re-run `./install.sh` once and log out/in. The KCM and command runner have zero `libkwin` dependency.

---

## Install Dependencies (by Distribution)

### Arch Linux / Manjaro / EndeavourOS / CachyOS

```bash
# Required
sudo pacman -S --needed cmake ninja gcc extra-cmake-modules qt6-base qt6-declarative qt6-tools kconfig kcoreaddons ki18n kcmutils kpackage kservice

# Optional (recommended for full override + Task Switcher)
sudo pacman -S --needed kwin vulkan-headers
```

### Fedora / Nobara

```bash
# Required
sudo dnf install cmake ninja-build gcc-c++ extra-cmake-modules qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qttools kf6-kconfig-devel kf6-kcoreaddons-devel kf6-ki18n-devel kf6-kcmutils-devel kf6-kpackage-devel kf6-kservice

# Optional (recommended for full override + Task Switcher)
sudo dnf install kwin-devel vulkan-headers
```

### Ubuntu / Kubuntu / KDE neon / Debian

```bash
# Required
sudo apt update && sudo apt install cmake ninja-build g++ extra-cmake-modules qt6-base-dev qt6-declarative-dev qt6-tools-dev-tools qdbus-qt6 libkf6config-dev libkf6coreaddons-dev libkf6i18n-dev libkf6kcmutils-dev libkf6package-dev libkf6config-bin libkf6service-bin

# Optional (recommended for full override + Task Switcher)
sudo apt install kwin-dev libvulkan-dev
```

### openSUSE Tumbleweed / Leap

```bash
# Required
sudo zypper install cmake ninja gcc-c++ extra-cmake-modules qt6-base-devel qt6-declarative-devel qt6-tools-qdbus kf6-kconfig-devel kf6-kcoreaddons-devel kf6-ki18n-devel kf6-kcmutils-devel kf6-kpackage-devel kf6-kservice

# Optional (recommended for full override + Task Switcher)
sudo zypper install kwin6-devel vulkan-headers
```

### Void Linux

```bash
# Required
sudo xbps-install -S cmake ninja gcc extra-cmake-modules qt6-base-devel qt6-declarative-devel qt6-tools kf6-kconfig-devel kf6-kcoreaddons-devel kf6-ki18n-devel kf6-kcmutils-devel kf6-kpackage-devel kf6-kservice

# Optional (recommended for full override + Task Switcher)
sudo xbps-install -S kwin-devel Vulkan-Headers
```

---

## Quick Start (GitHub)

```bash
git clone https://github.com/srikant-panda/KDE-Gesture-config.git
cd KDE-Gesture-config
chmod +x install.sh

# Optional: verify dependencies first (prints exact fix commands if anything is missing)
./install.sh --check-deps

# Build, run unit tests, and install into ~/.local (no sudo)
./install.sh --test
```

`install.sh` automatically detects your distribution, checks every required and optional dependency verbosely, prints the exact install command if anything is missing, builds in `Release` mode, installs under `~/.local/`, refreshes `kbuildsycoca6`, and clears `~/.cache/kwin/qmlcache/`.

### After Installing

1. **Log out of KDE Plasma and log back in once** so KWin loads the plugin cleanly.
2. Open settings via **System Settings → Window Management → Touchpad Gestures (KDE Plugin)** or:
   ```bash
   kcmshell6 kcm_kde_gesture_plugin
   ```
3. *(Only if you skipped the optional native override plugin)* enable **KDE Gesture Plugin** under **System Settings → Window Management → Desktop Effects**, or run:
   ```bash
   kwriteconfig6 --file kwinrc --group Plugins --key kde-gesture-pluginEnabled true
   qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.loadEffect kde-gesture-plugin
   ```

*(On Fedora, use `qdbus-qt6` instead of `qdbus6` if needed.)*

---

## Manual CMake Build

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$HOME/.local" -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
cmake --install build
kbuildsycoca6 --noincremental
```

## Updating After Pulling Changes or Upgrading KWin

```bash
chmod +x update.sh
./update.sh
```

`update.sh` checks GitHub for new commits, safely pulls updates (without overwriting local edits), automatically rebuilds if KWin was upgraded, clears the QML cache, and reinstalls to `~/.local/`.

Useful flags:
- `./update.sh --rebuild` — force a rebuild/reinstall even if already up to date (e.g. after upgrading KWin).
- `./update.sh --test` — run the QTest suite during the update.

## Uninstalling

```bash
./install.sh --uninstall
```

This unloads the effect, removes plugin files from `~/.local/` (checking `lib`, `lib64`, and multiarch `lib/*-linux-gnu`), clears `~/.cache/kwin/qmlcache/`, and refreshes KDE caches. Your saved mappings in `~/.config/kwinrc` (`[Effect-kde-gesture-plugin]`) are preserved unless you delete that section manually.

---

## Troubleshooting

### Live logs

```bash
journalctl --user -u plasma-kwin_wayland -f | grep "KDE-gesture-plugin"
```

### Changes didn't apply / old code still runs in KWin

KWin caches QML on disk (`~/.cache/kwin/qmlcache/`) and in RAM inside `kwin_wayland`. Run:

```bash
qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.unloadEffect kde-gesture-plugin
rm -rf ~/.cache/kwin/qmlcache/*
# Log out and log back in once
```

### KCM does not appear in System Settings

```bash
kbuildsycoca6 --noincremental
kcmshell6 --list | grep kde_gesture
```

If your distro doesn't include `~/.local/lib/plugins` (or `lib64/plugins`, `lib/x86_64-linux-gnu/plugins`) in `QT_PLUGIN_PATH`, add it in `~/.profile` and log back in. `install.sh` will automatically print the exact line if needed.

### Emergency disable

```bash
qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.unloadEffect kde-gesture-plugin
kwriteconfig6 --file kwinrc --group Plugins --key kde-gesture-pluginEnabled false
```

### Custom commands don't run

- Turn on **Apps & commands** in System Settings and confirm the warning dialog (`AllowCustomCommands=true`).
- Shell interpreters (`sh`, `bash`, `zsh`) and shell metacharacters (`; & | \` $ ( ) < >`) are blocked for safety.
- Inspect runner logs: `journalctl --user -f | grep "KDE-gesture-command-runner"`.

---

## Project Structure

```text
KDE-gesture-plugin/
├── CMakeLists.txt            # Top-level CMake build (auto-enables native plugin if KWin dev found)
├── install.sh                # Distro-independent user-level installer, dep checker & uninstaller
├── update.sh                 # Safe one-command updater (git pull + rebuild + reinstall)
├── effect/                   # Declarative QML KWin fallback effect (KConfigXT + ActionRegistry)
├── kwin-plugin/              # Optional native C++ KWin InputEventFilter override plugin
├── kcm/                      # Kirigami System Settings module (kcm_kde_gesture_plugin)
├── command-runner/           # Opt-in D-Bus validated command executor (no shell)
├── tests/                    # QTest automated tests
└── docs/                     # Architecture, requirements, roadmap, and QA checklist
```

## Documentation

- [docs/architecture.md](docs/architecture.md)
- [docs/requirements.md](docs/requirements.md)
- [docs/development-roadmap.md](docs/development-roadmap.md)
- [docs/testing-checklist.md](docs/testing-checklist.md)

## License

**GPL-2.0-or-later** — independently authored by **Srikant Panda**.
