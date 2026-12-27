# KDE-gesture-plugin

An independent, native KWin gesture customization plugin for **KDE Plasma 6 (Wayland)**.

- **Developer:** Srikant Panda
- **Project directory:** `/home/srikant/Documents/my_kde_config/KDE-gesture-plugin`
- **Target desktop:** KDE Plasma 6 (validated on Plasma 6.8.4 / KWin 6.8.4)
- **Primary protocol:** Wayland
- **Languages:** QML and C++
- **UI framework:** Qt 6 and Kirigami
- **Build system:** CMake and Extra CMake Modules (ECM)
- **Status:** Phase 6 complete (`v0.6.0` — Sensitivity & thresholds, live Test Gestures page in KCM, and strictly validated opt-in custom command runner; hold gestures documented as unsupported in KWin `6.8.4` QML API)

## Project Objective

Provide a configurable gesture-to-action engine for KWin on Wayland where users can assign any supported action to any supported gesture through a native KDE System Settings module.

### Default Gesture Assignments

These are initial **default mappings** (stored in user configuration, never hardcoded):

| # | Gesture | Fingers | Direction | Default Action |
|---|---------|---------|-----------|----------------|
| 1 | Swipe | 3 | Left | Previous window |
| 2 | Swipe | 3 | Right | Next window |
| 3 | Swipe | 3 | Up | Overview |
| 4 | Swipe | 3 | Down | Show desktop |
| 5 | Swipe | 4 | Left | Previous virtual desktop |
| 6 | Swipe | 4 | Right | Next virtual desktop |
| 7 | Pinch | 4 | In (Contracting) | Minimize window |
| 8 | Pinch | 4 | Out (Expanding) | Maximize window |

## Recommended Architecture (Summary)

Following Phase 0 validation against the installed **KWin 6.8.4** headers, binary QML metadata, and official KDE APIs, the project adopts a **layered hybrid architecture**:

1. **Core Gesture Engine (Declarative QML KWin Desktop Effect)** — Uses KWin's public `org.kde.kwin` QML module (`SceneEffect` with `visible: false`, `SwipeGestureHandler`, `PinchGestureHandler`, `DBusCall`, and `Workspace`). Zero coupling to `libkwin` private/ABI-versioned internals, so it survives KWin point/minor upgrades on rolling distributions like Arch Linux without recompilation.
2. **Action Dispatcher (QML/JS)** — Decouples gestures from actions via a versioned JSON mapping stored in KConfigXT (`kwinrc`, group `[Effect-kde-gesture-plugin]`). Supports KWin `Workspace` slots, KDE global shortcuts via `org.kde.kglobalaccel`, and curated D-Bus calls.
3. **Settings UI (Qt 6 + Kirigami KCM)** — A standalone C++ / QML KDE Control Module linking only Qt 6 and KF6 (not `libkwin`). Provides dynamic gesture editing, live global shortcut discovery over D-Bus, conflict detection/warnings, and instant effect reload via `org.kde.kwin.Effects.reconfigureEffect`.
4. **Optional Native C++ Backend (Future / Deferred)** — Only if later phases require overriding/blocking KWin's built-in gestures, hold gestures, or custom thresholds, an opt-in `KWin::Plugin` using `InputEventFilter` can be added behind the same configuration schema.

See [docs/architecture.md](docs/architecture.md) for full details and trade-offs.

## Validated Baseline Environment

| Component | Detected Value |
|-----------|----------------|
| OS | Arch Linux (rolling), kernel `7.3.11-arch1-2` |
| Session | Wayland (`XDG_SESSION_TYPE=wayland`, `XDG_CURRENT_DESKTOP=KDE`) |
| Plasma / KWin | `6.8.4` (`KWIN_PLUGIN_VERSION_STRING="6.8.4"`) |
| Qt | `6.12.1` |
| KDE Frameworks (KF6) / ECM | `6.33.0` |
| CMake / Ninja / GCC | `4.5.2` / `1.13.2` / `16.2.1` |
| Missing optional dependency | `vulkan-headers` (only required if linking C++ against `KWin::kwin`; **not** needed for QML effect or Qt/KF6 KCM) |

## Documentation

- [docs/architecture.md](docs/architecture.md) — Environment validation, KWin API analysis, reference study (`gbytedev/kwin-gestures`), component architecture, conflict strategy, and installation/recovery plan.
- [docs/requirements.md](docs/requirements.md) — Functional, non-functional, configuration, UI, compatibility, and safety requirements.
- [docs/development-roadmap.md](docs/development-roadmap.md) — Phased implementation roadmap with entry/exit criteria and verification checkpoints.

## Build, Install & Usage (Phase 6 — v0.6.0)

Phase 6 adds:
- **Sensitivity & thresholds** (`SwipeThreshold` `30–100%`, `PinchThreshold` `30–100%`, `DebounceMs` `50–1000 ms`) in KConfigXT, `GestureRecognizerSet.qml`, `ActionExecutor.qml`, and KCM sliders.
- **Live "Test Gestures" page** (`kcm/ui/TestPage.qml`) reading live detections from `journalctl --user -u plasma-kwin_wayland` strictly while open.
- **Opt-in safe custom commands** (`ActionType = Command`) via `kde-gesture-command-runner` (D-Bus activated, **disabled by default**, explicit KCM security confirmation dialog, no shell interpreter, no arbitrary D-Bus command strings).
- **Hold gestures investigation:** Verified directly against `libkwin.so.6.8.4` that KWin's QML API exposes only `SwipeGestureHandler` and `PinchGestureHandler` (`HoldGestureHandler` does **not** exist in QML; hold events exist only in C++ `InputEventFilter`/`InputEventSpy`, which requires `libkwin` ABI coupling and `vulkan-headers`).

### Build & User-Local Installation (No Root)

```bash
cmake -B build -G Ninja -DCMAKE_INSTALL_PREFIX="$HOME/.local"
cmake --build build
cmake --install build
kbuildsycoca6 --noincremental
```

Installed locations:
- **KWin effect:** `~/.local/share/kwin/effects/kde-gesture-plugin/`
- **KCM plugin:** `~/.local/lib/plugins/plasma/kcms/systemsettings/kcm_kde_gesture_plugin.so`
- **Desktop launcher:** `~/.local/share/applications/kcm_kde_gesture_plugin.desktop`
- **Command runner:** `~/.local/bin/kde-gesture-command-runner`
- **D-Bus activation file:** `~/.local/share/dbus-1/services/org.kde.gestureplugin.CommandRunner.service`

### Access the KCM & Test Gestures Page

- **System Settings:** **System Settings → Window Management → Touchpad Gestures (KDE Plugin)**
- **Standalone:**
  ```bash
  kcmshell6 kcm_kde_gesture_plugin
  ```
- Click **Test Gestures** in the top action bar to monitor live detections from KWin before saving changes.

### Custom Command Security Model

- `AllowCustomCommands` defaults to `false` in `kwinrc`.
- Enabling it in the KCM displays a confirmation prompt (`Kirigami.PromptDialog`).
- The D-Bus service (`org.kde.gestureplugin.CommandRunner`) accepts **only** a known `gestureId` (never an arbitrary command string), re-reads `~/.config/kwinrc` itself, rejects shell metacharacters (`; & | \` $ ( ) < > \r \n`) and direct shell interpreters (`sh`, `bash`, `zsh`, etc.), verifies the executable exists, and invokes `QProcess::startDetached(program, args)` with zero shell interpretation.

### Mandatory QML Cache-Clearing & Upgrade Procedure (Effect `v0.6.0`)

```bash
grep '"Version"' ~/.local/share/kwin/effects/kde-gesture-plugin/metadata.json
qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.unloadEffect kde-gesture-plugin
rm -rf ~/.cache/kwin/qmlcache/*
# Log out and log back in once if upgrading from an earlier loaded effect version
```

### Configuration File & Schema (`SchemaVersion = 2`)

- **File:** `~/.config/kwinrc`
- **Group:** `[Effect-kde-gesture-plugin]`
- **Global keys:** `SchemaVersion` (`2`), `Enabled` (`true`), `SwipeThreshold` (`100`), `PinchThreshold` (`100`), `DebounceMs` (`150`), `AllowCustomCommands` (`false`), `CustomMappings` (`""`)
- **Per-gesture keys** (`<Prefix>Enabled`, `<Prefix>ActionType`, `<Prefix>ActionValue`):

| Gesture ID | Config Prefix | Default `Enabled` | Default `ActionType` | Default `ActionValue` | Invoked Target |
|------------|---------------|-------------------|----------------------|-----------------------|----------------|
| `swipe-3-left` | `Swipe3Left` | `true` | `WindowManagement` | `PreviousWindow` | `Walk Through Windows (Reverse)` |
| `swipe-3-right` | `Swipe3Right` | `true` | `WindowManagement` | `NextWindow` | `Walk Through Windows` |
| `swipe-3-up` | `Swipe3Up` | `true` | `KWinEffect` | `Overview` | `Overview` |
| `swipe-3-down` | `Swipe3Down` | `true` | `KWinEffect` | `ShowDesktop` | `Show Desktop` |
| `swipe-4-left` | `Swipe4Left` | `true` | `VirtualDesktop` | `Previous` | `Switch to Previous Desktop` |
| `swipe-4-right` | `Swipe4Right` | `true` | `VirtualDesktop` | `Next` | `Switch to Next Desktop` |
| `pinch-4-in` | `Pinch4In` | `true` | `WindowManagement` | `Minimize` | `Window Minimize` |
| `pinch-4-out` | `Pinch4Out` | `true` | `WindowManagement` | `Maximize` | `Window Maximize` |

Supported `ActionType` values: `WindowManagement`, `KWinEffect`, `VirtualDesktop`, `Shortcut`, `Command`.

### Enable, Disable & Uninstall

```bash
# Enable persistently
kwriteconfig6 --file kwinrc --group Plugins --key kde-gesture-pluginEnabled true
qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.loadEffect kde-gesture-plugin

# Disable persistently
kwriteconfig6 --file kwinrc --group Plugins --key kde-gesture-pluginEnabled false
qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.unloadEffect kde-gesture-plugin

# Uninstall effect, KCM, and command runner
qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.unloadEffect kde-gesture-plugin
kwriteconfig6 --file kwinrc --group Plugins --key kde-gesture-pluginEnabled --delete
kpackagetool6 --type KWin/Effect --remove kde-gesture-plugin
rm -f ~/.local/lib/plugins/plasma/kcms/systemsettings/kcm_kde_gesture_plugin.so \
      ~/.local/share/applications/kcm_kde_gesture_plugin.desktop \
      ~/.local/bin/kde-gesture-command-runner \
      ~/.local/share/dbus-1/services/org.kde.gestureplugin.CommandRunner.service
kbuildsycoca6 --noincremental
```

## License & Independence

This is an independent implementation authored by **Srikant Panda**. External projects (such as `gbytedev/kwin-gestures`) were studied strictly for architectural lessons and are neither copied nor used as runtime dependencies.
