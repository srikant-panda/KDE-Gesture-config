# KDE-gesture-plugin

An independent, native KWin gesture customization plugin for **KDE Plasma 6 (Wayland)**.

- **Developer:** Srikant Panda
- **Project directory:** `/home/srikant/Documents/my_kde_config/KDE-gesture-plugin`
- **Target desktop:** KDE Plasma 6 (validated on Plasma 6.8.4 / KWin 6.8.4)
- **Primary protocol:** Wayland
- **Languages:** QML and C++
- **UI framework:** Qt 6 and Kirigami
- **Build system:** CMake and Extra CMake Modules (ECM)
- **Status:** Phase 3 complete (Action Registry & async D-Bus Action Executor v0.3.0 implemented and verified in isolated KWin `6.8.4` virtual session)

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

## Build, Install & Usage (Phase 3 — v0.3.0)

Phase 3 wires the Phase 2 eight-gesture recognition engine (`GestureRecognizerSet.qml`) to a structured `ActionRegistry.qml` and safe asynchronous `ActionExecutor.qml` using native KWin/Plasma D-Bus interfaces (no raw input simulation, no shell execution, no KCM yet).

| Gesture ID | Gesture | Action Type | Action Value | Invoked Target |
|------------|---------|-------------|--------------|----------------|
| `swipe-3-left` | 3-finger swipe left | `WindowManagement` | `PreviousWindow` | `org.kde.kglobalaccel` → `Walk Through Windows (Reverse)` |
| `swipe-3-right` | 3-finger swipe right | `WindowManagement` | `NextWindow` | `org.kde.kglobalaccel` → `Walk Through Windows` |
| `swipe-3-up` | 3-finger swipe up | `KWinEffect` | `Overview` | `org.kde.kglobalaccel` → `Overview` |
| `swipe-3-down` | 3-finger swipe down | `KWinEffect` | `ShowDesktop` | `org.kde.kglobalaccel` → `Show Desktop` |
| `swipe-4-left` | 4-finger swipe left | `VirtualDesktop` | `Previous` | `org.kde.kglobalaccel` → `Switch to Previous Desktop` |
| `swipe-4-right` | 4-finger swipe right | `VirtualDesktop` | `Next` | `org.kde.kglobalaccel` → `Switch to Next Desktop` |
| `pinch-4-in` | 4-finger pinch in | `WindowManagement` | `Minimize` | `org.kde.kglobalaccel` → `Window Minimize` |
| `pinch-4-out` | 4-finger pinch out | `WindowManagement` | `Maximize` | `org.kde.kglobalaccel` → `Window Maximize` |

### Build & User-Local Installation (No Root)

```bash
cmake -B build -G Ninja -DCMAKE_INSTALL_PREFIX="$HOME/.local"
cmake --build build
cmake --install build
```

This installs the effect to:

```text
~/.local/share/kwin/effects/kde-gesture-plugin/
```

Verify KPackage discovery:

```bash
kpackagetool6 --type KWin/Effect --list
```

### Mandatory QML Cache-Clearing & Reload Procedure

KWin caches compiled QML both **on disk** (`~/.cache/kwin/qmlcache/`) and **in RAM** inside the running `kwin_wayland` process (`QQmlEngine` component cache). After updating to `v0.3.0`:

```bash
# 1. Confirm installed metadata version is 0.3.0
grep '"Version"' ~/.local/share/kwin/effects/kde-gesture-plugin/metadata.json

# 2. Unload the effect if currently loaded
qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.unloadEffect kde-gesture-plugin

# 3. Clear KWin's on-disk QML bytecode cache
rm -rf ~/.cache/kwin/qmlcache/*

# 4. Log out of KDE Plasma and log back in (required to clear KWin's in-memory QML cache)
```

After logging back in:

```bash
# 5. Load the effect transiently (or enable persistently below)
qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.loadEffect kde-gesture-plugin

# 6. Verify version 0.3.0 loaded and watch executions live
journalctl --user -u plasma-kwin_wayland -f | grep "KDE-gesture-plugin"
```

Expected load line:

```text
KDE-gesture-plugin: Plugin loaded v0.3.0 (8 gesture recognizers, 8 action mappings)
```

Expected log lines when performing a gesture (e.g., 3-finger swipe up):

```text
KDE-gesture-plugin: Three-finger swipe up detected
KDE-gesture-plugin: Executing KWinEffect (Overview) for Three-finger swipe up
```

**Persistent enable / disable (updates `~/.config/kwinrc` `[Plugins]`):**

```bash
# Enable persistently (or toggle "KDE Gesture Plugin" in System Settings → Window Management → Desktop Effects)
kwriteconfig6 --file kwinrc --group Plugins --key kde-gesture-pluginEnabled true
qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.loadEffect kde-gesture-plugin

# Disable persistently
kwriteconfig6 --file kwinrc --group Plugins --key kde-gesture-pluginEnabled false
qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.unloadEffect kde-gesture-plugin
```

### Uninstallation

```bash
qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.unloadEffect kde-gesture-plugin
kwriteconfig6 --file kwinrc --group Plugins --key kde-gesture-pluginEnabled --delete
kpackagetool6 --type KWin/Effect --remove kde-gesture-plugin
```

## License & Independence

This is an independent implementation authored by **Srikant Panda**. External projects (such as `gbytedev/kwin-gestures`) were studied strictly for architectural lessons and are neither copied nor used as runtime dependencies.
