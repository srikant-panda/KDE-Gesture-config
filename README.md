# KDE-gesture-plugin

An independent, native KWin gesture customization plugin for **KDE Plasma 6 (Wayland)**.

- **Developer:** Srikant Panda
- **Project directory:** `/home/srikant/Documents/my_kde_config/KDE-gesture-plugin`
- **Target desktop:** KDE Plasma 6 (validated on Plasma 6.8.4 / KWin 6.8.4)
- **Primary protocol:** Wayland
- **Languages:** QML and C++
- **UI framework:** Qt 6 and Kirigami
- **Build system:** CMake and Extra CMake Modules (ECM)
- **Status:** Phase 2 complete (Full 8-gesture touchpad recognition engine implemented, verified in isolated KWin `6.8.4` virtual session; no actions executed yet)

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

## Build, Install & Usage (Phase 2)

Phase 2 implements a modular headless declarative KWin Desktop Effect (`kde-gesture-plugin`) with `GestureRecognizerSet.qml` recognizing all eight required touchpad gestures (without executing any desktop actions yet):

| Fingers | Gesture | Expected Log Message |
|---------|---------|----------------------|
| 3 | Swipe left | `KDE-gesture-plugin: Three-finger swipe left detected` |
| 3 | Swipe right | `KDE-gesture-plugin: Three-finger swipe right detected` |
| 3 | Swipe up | `KDE-gesture-plugin: Three-finger swipe up detected` |
| 3 | Swipe down | `KDE-gesture-plugin: Three-finger swipe down detected` |
| 4 | Swipe left | `KDE-gesture-plugin: Four-finger swipe left detected` |
| 4 | Swipe right | `KDE-gesture-plugin: Four-finger swipe right detected` |
| 4 | Pinch inward | `KDE-gesture-plugin: Four-finger pinch in detected` |
| 4 | Pinch outward | `KDE-gesture-plugin: Four-finger pinch out detected` |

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

### Enable, Disable & Test

**Transient live load/unload (does not modify `kwinrc`):**

```bash
# Load and check
qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.loadEffect kde-gesture-plugin
qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.isEffectLoaded kde-gesture-plugin

# Watch logs while performing each of the 8 gestures on the touchpad
journalctl --user -u plasma-kwin_wayland -f | grep "KDE-gesture-plugin"

# Unload cleanly
qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.unloadEffect kde-gesture-plugin
```

> **QML cache note when upgrading in an active session:** If KWin already loaded an earlier version of `main.qml` during the same login session, it may keep the old compiled component in memory / `~/.cache/kwin/qmlcache/`. Log out and back in (or clear `~/.cache/kwin/qmlcache/` before restarting KWin) if the load message does not show `(8 gesture recognizers registered)`.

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
