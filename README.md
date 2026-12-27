# KDE-gesture-plugin

An independent, native KWin gesture customization plugin for **KDE Plasma 6 (Wayland)**.

- **Developer:** Srikant Panda
- **Project directory:** `/home/srikant/Documents/my_kde_config/KDE-gesture-plugin`
- **Target desktop:** KDE Plasma 6 (validated on Plasma 6.8.4 / KWin 6.8.4)
- **Primary protocol:** Wayland
- **Languages:** QML and C++
- **UI framework:** Qt 6 and Kirigami
- **Build system:** CMake and Extra CMake Modules (ECM)
- **Status:** Phase 5 complete (Native KDE System Settings Kirigami KCM `kcm_kde_gesture_plugin` + KConfig-backed effect `v0.5.0`, zero `libkwin` ABI coupling)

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

## Build, Install & Usage (Phase 5 — v0.5.0)

Phase 5 adds the native KDE System Settings module (**`kcm_kde_gesture_plugin`**) built with **C++ (`KQuickConfigModule`), Qt 6, KF6, and Kirigami** (zero `libkwin` dependency). It also adds `"Shortcut"` as a fourth supported `ActionType` in `ActionRegistry.qml` and `ActionExecutor.qml` (invoking `org.kde.kglobalaccel /component/kwin invokeShortcut`).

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

### Access the KCM in System Settings

- **Standalone:**
  ```bash
  kcmshell6 kcm_kde_gesture_plugin
  ```
- **Inside KDE System Settings:**
  Open **System Settings → Window Management → Touchpad Gestures (KDE Plugin)** (or search `"Touchpad Gestures"` in System Settings).
- **If a session doesn't have `~/.local/lib/plugins` in `QT_PLUGIN_PATH`:**
  ```bash
  QT_PLUGIN_PATH="$HOME/.local/lib/plugins:${QT_PLUGIN_PATH}" kcmshell6 kcm_kde_gesture_plugin
  ```

### Features in the KCM

- Master **Enable gesture actions** toggle (`Enabled` in `~/.config/kwinrc` `[Effect-kde-gesture-plugin]`).
- All 8 gestures listed with per-gesture Enable/Disable switch, **Action type** selector (`WindowManagement`, `KWinEffect`, `VirtualDesktop`, `Shortcut`), and editable **Action value** combo box (populated with verified presets, including live `org.kde.kglobalaccel` KWin shortcut names for `Shortcut`).
- **Reset to Defaults** button restoring all 8 gestures and the master switch to Phase 3 defaults.
- **Apply** writes `~/.config/kwinrc` and immediately triggers `org.kde.kwin.Effects.reconfigureEffect("kde-gesture-plugin")` for live reload without restarting KWin.
- Warning banner if the `kde-gesture-plugin` effect is not currently loaded.

### Mandatory QML Cache-Clearing & Upgrade Procedure (Effect `v0.5.0`)

```bash
grep '"Version"' ~/.local/share/kwin/effects/kde-gesture-plugin/metadata.json
qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.unloadEffect kde-gesture-plugin
rm -rf ~/.cache/kwin/qmlcache/*
# Log out and log back in once if upgrading from an earlier loaded effect version
```

### Configuration File & Schema

- **File:** `~/.config/kwinrc`
- **Group:** `[Effect-kde-gesture-plugin]`
- **Global keys:** `SchemaVersion` (`Int`, default `1`), `Enabled` (`Bool`, default `true`), `CustomMappings` (`String`, optional JSON array override)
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

### Enable, Disable & Uninstall

```bash
# Enable persistently
kwriteconfig6 --file kwinrc --group Plugins --key kde-gesture-pluginEnabled true
qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.loadEffect kde-gesture-plugin

# Disable persistently
kwriteconfig6 --file kwinrc --group Plugins --key kde-gesture-pluginEnabled false
qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.unloadEffect kde-gesture-plugin

# Uninstall effect and KCM
qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.unloadEffect kde-gesture-plugin
kwriteconfig6 --file kwinrc --group Plugins --key kde-gesture-pluginEnabled --delete
kpackagetool6 --type KWin/Effect --remove kde-gesture-plugin
rm -f ~/.local/lib/plugins/plasma/kcms/systemsettings/kcm_kde_gesture_plugin.so \
      ~/.local/share/applications/kcm_kde_gesture_plugin.desktop
kbuildsycoca6 --noincremental
```

## License & Independence

This is an independent implementation authored by **Srikant Panda**. External projects (such as `gbytedev/kwin-gestures`) were studied strictly for architectural lessons and are neither copied nor used as runtime dependencies.
