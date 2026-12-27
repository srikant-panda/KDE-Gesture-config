# KDE-gesture-plugin

An independent, native KWin gesture customization plugin for **KDE Plasma 6 (Wayland)** with a Kirigami System Settings module, persistent KConfig storage, sensitivity controls, live gesture testing, and opt-in validated custom commands.

- **Version:** `1.0.0`
- **Developer:** Srikant Panda
- **Target:** KDE Plasma 6 / KWin (Wayland-first; validated on KWin `6.8.4`, Qt `6.12.1`, KF6 `6.33.0`)
- **License:** GPL-2.0-or-later

---

## Screenshots

> *Placeholders — add screenshots from your Plasma session under `docs/screenshots/`.*

- **System Settings — Main Configuration Page:** `docs/screenshots/kcm-main.png` *(placeholder)*
- **System Settings — Sensitivity & Thresholds:** `docs/screenshots/kcm-sensitivity.png` *(placeholder)*
- **System Settings — Live Test Gestures Page:** `docs/screenshots/kcm-test-page.png` *(placeholder)*

---

## Features

- **Native KWin Wayland Integration:** Pure declarative `KWin/Effect` (`org.kde.kwin` `SceneEffect`, `SwipeGestureHandler`, `PinchGestureHandler`) — zero `libkwin` C++ ABI coupling, survives Plasma updates without recompilation.
- **Persistent KConfig Storage:** Native KConfigXT schema (`~/.config/kwinrc` group `[Effect-kde-gesture-plugin]`) with instant live reload via `reconfigureEffect`.
- **Native KDE System Settings Module (`kcm_kde_gesture_plugin`):** Built with `KQuickConfigModule`, Qt 6, KF6, and Kirigami.
- **Sensitivity & Debounce Controls:** Adjust swipe threshold (`30–100%`), pinch threshold (`30–100%`), and activation debounce (`50–1000 ms`).
- **Live Gesture Testing Page:** Visually confirm recognized gestures in real time before saving.
- **Opt-In Safe Custom Commands:** Dedicated D-Bus command runner (`kde-gesture-command-runner`), disabled by default, requires explicit UI confirmation, validates strictly, blocks shell interpreters/metacharacters, and never invokes `/bin/sh -c`.
- **No Root Required:** Builds, installs, and uninstalls entirely under `~/.local/`.

---

## Supported Gestures & Default Actions

| Gesture ID | Touchpad Gesture | Default Action Type | Default Action Value | Invoked Plasma Action |
|------------|------------------|---------------------|----------------------|-----------------------|
| `swipe-3-left` | 3-finger swipe left | `WindowManagement` | `PreviousWindow` | `Walk Through Windows (Reverse)` |
| `swipe-3-right` | 3-finger swipe right | `WindowManagement` | `NextWindow` | `Walk Through Windows` |
| `swipe-3-up` | 3-finger swipe up | `KWinEffect` | `Overview` | `Overview` |
| `swipe-3-down` | 3-finger swipe down | `KWinEffect` | `ShowDesktop` | `Show Desktop` |
| `swipe-4-left` | 4-finger swipe left | `VirtualDesktop` | `Previous` | `Switch to Previous Desktop` |
| `swipe-4-right` | 4-finger swipe right | `VirtualDesktop` | `Next` | `Switch to Next Desktop` |
| `pinch-4-in` | 4-finger pinch in | `WindowManagement` | `Minimize` | `Window Minimize` |
| `pinch-4-out` | 4-finger pinch out | `WindowManagement` | `Maximize` | `Window Maximize` |

### Supported Action Types

| `ActionType` | Behavior |
|--------------|----------|
| `WindowManagement` | `PreviousWindow`, `NextWindow`, `Minimize`, `Maximize` via `org.kde.kglobalaccel` |
| `KWinEffect` | `Overview`, `ShowDesktop` via `org.kde.kglobalaccel`, or any toggleable KWin effect plugin ID via `org.kde.KWin /Effects` |
| `VirtualDesktop` | `Previous`, `Next` via `org.kde.kglobalaccel` |
| `Shortcut` | Any KWin global shortcut name (live-populated in the KCM from `org.kde.kglobalaccel /component/kwin`) |
| `Command` | Opt-in validated local executable via `kde-gesture-command-runner` (`AllowCustomCommands=true` required) |

---

## Installation (No Root Required)

### Quick Install via `install.sh`

```bash
chmod +x install.sh
./install.sh
```

To also run the automated QTest suite during installation:

```bash
./install.sh --test
```

Installed user-local files:
- KWin effect: `~/.local/share/kwin/effects/kde-gesture-plugin/`
- KCM plugin: `~/.local/lib/plugins/plasma/kcms/systemsettings/kcm_kde_gesture_plugin.so`
- Desktop launcher: `~/.local/share/applications/kcm_kde_gesture_plugin.desktop`
- Command runner: `~/.local/bin/kde-gesture-command-runner`
- D-Bus service: `~/.local/share/dbus-1/services/org.kde.gestureplugin.CommandRunner.service`

### Manual CMake Build & Test

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$HOME/.local" -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
cmake --install build
kbuildsycoca6 --noincremental
```

### Enable & Open Settings

1. If upgrading from a previously loaded version, **log out and log back in once** (see QML Cache troubleshooting below).
2. Enable **KDE Gesture Plugin** in **System Settings → Window Management → Desktop Effects**, or run:
   ```bash
   kwriteconfig6 --file kwinrc --group Plugins --key kde-gesture-pluginEnabled true
   qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.loadEffect kde-gesture-plugin
   ```
3. Open settings via **System Settings → Window Management → Touchpad Gestures (KDE Plugin)** or:
   ```bash
   kcmshell6 kcm_kde_gesture_plugin
   ```

---

## Uninstallation

```bash
./install.sh --uninstall
```

This unloads the effect, deletes `kde-gesture-pluginEnabled` from `kwinrc`, removes all installed files from `~/.local/`, clears `~/.cache/kwin/qmlcache/`, and refreshes `kbuildsycoca6`. User mappings in `[Effect-kde-gesture-plugin]` are preserved in case you reinstall later.

---

## Troubleshooting

### Updated QML code does not take effect (KWin QML Cache)

KWin caches compiled QML bytecode in **two** places:
1. **On disk:** `~/.cache/kwin/qmlcache/`
2. **In memory:** inside the running `kwin_wayland` process (`QQmlEngine` component cache)

Clearing only the disk cache and running `unloadEffect` / `loadEffect` will still execute the old version from RAM. **Full fix:**

```bash
qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.unloadEffect kde-gesture-plugin
rm -rf ~/.cache/kwin/qmlcache/*
# Log out of KDE Plasma and log back in once
```

After logging back in, confirm the active version:

```bash
qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.loadEffect kde-gesture-plugin
journalctl --user -u plasma-kwin_wayland -f | grep "KDE-gesture-plugin"
```

Expected line:
```text
KDE-gesture-plugin: Plugin loaded v1.0.0 (8 gesture recognizers, 8/8 actions enabled, ...)
```

### KCM does not appear in System Settings

```bash
kbuildsycoca6 --noincremental
kcmshell6 --list | grep kde_gesture
```

If your session does not include `~/.local/lib/plugins` in `QT_PLUGIN_PATH`:

```bash
QT_PLUGIN_PATH="$HOME/.local/lib/plugins:${QT_PLUGIN_PATH}" kcmshell6 kcm_kde_gesture_plugin
```

### 3-finger horizontal swipe also switches virtual desktops

KWin `6.8.4`'s declarative QML API cannot suppress built-in compositor gestures; both handlers fire concurrently. See [docs/architecture.md](docs/architecture.md) for trade-offs and the optional future C++ `InputEventFilter` design.

### Hold gestures are unavailable

Verified against `libkwin.so.6.8.4`: KWin's public QML API exposes only `SwipeGestureHandler` and `PinchGestureHandler` (no `HoldGestureHandler`).

### Custom command does not run

- Ensure **Custom commands** is toggled **on** in the KCM and confirmed in the security dialog (`AllowCustomCommands=true`).
- Confirm the command has no shell metacharacters (`; & | \` $ ( ) < > \r \n`) and does not invoke a shell (`sh`, `bash`, `zsh`, etc.).
- Check runner logs: `journalctl --user -f | grep "KDE-gesture-command-runner"`.

### Recovery if an effect misbehaves

```bash
qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.unloadEffect kde-gesture-plugin
kwriteconfig6 --file kwinrc --group Plugins --key kde-gesture-pluginEnabled false
```

---

## Documentation

- [docs/architecture.md](docs/architecture.md) — Environment validation, KWin API research, architecture, and trade-offs.
- [docs/requirements.md](docs/requirements.md) — Functional and non-functional requirements.
- [docs/development-roadmap.md](docs/development-roadmap.md) — Complete Phase 0–7 development history.
- [docs/testing-checklist.md](docs/testing-checklist.md) — Full manual QA checklist for `v1.0.0`.

## Independence & License

Independently authored by **Srikant Panda** under the **GPL-2.0-or-later** license. External projects (such as `gbytedev/kwin-gestures`) were studied strictly for architectural lessons and are neither copied nor used as runtime dependencies.
