# Architecture & Validation — KDE-gesture-plugin

- **Project:** KDE-gesture-plugin
- **Developer:** Srikant Panda
- **Phase:** Phase 0 — Environment Discovery & Architecture Validation
- **Target:** KDE Plasma 6 / KWin (Wayland) — validated against KWin `6.8.4`, Qt `6.12.1`, KF6 `6.33.0`

---

## 1. Environment Discovery Summary

Inspected directly on the target development host without installing packages or modifying system configuration:

| Category | Item | Detected Version / Status |
|----------|------|---------------------------|
| Distribution | Arch Linux (rolling) | Kernel `7.3.11-arch1-2` (`x86_64`) |
| Session | Display protocol / Desktop | Wayland (`wayland-1`), KDE Plasma (`KDE_SESSION_VERSION=6`, XWayland `:1`) |
| Compositor | `kwin` | `6.8.4` (`libkwin.so.6.8.4`, `KWIN_PLUGIN_VERSION_STRING "6.8.4"`) |
| Desktop | `plasma-workspace` / `plasma-desktop` | `6.8.4` |
| Qt | `qt6-base`, `qt6-declarative`, `qt6-tools`, `qt6-svg`, `qt6-5compat` | `6.12.1` |
| KF6 | `kcoreaddons`, `kconfig`, `kconfigwidgets`, `kguiaddons`, `kcmutils`, `kglobalaccel`, `ki18n`, `kirigami`, `kpackage`, `kwindowsystem`, `kio`, `kdbusaddons`, `kdeclarative` | `6.33.0` (`kirigami-addons` `1.16.2`) |
| Build | `cmake` / `ninja` / `gcc` / `extra-cmake-modules` | `4.5.2` / `1.13.2` / `16.2.1` / `6.33.0` |
| Graphics / Input | `libinput` / `libepoxy` / `libdrm` / `wayland` / `libxkbcommon` | `1.33.1` / `1.5.10` / `2.4.134` / `1.26.0` / `1.13.3` |
| KWin CMake | `/usr/lib/cmake/KWin/KWinConfig.cmake` & `KWinDBusInterfaceConfig.cmake` | Present (`6.8.4`) |
| KWin Headers | `/usr/include/kwin/` (`effect/`, `core/`, `gestures.h`, `globalshortcuts.h`, `input.h`, `input_event.h`, `input_event_spy.h`, `plugin.h`) | Present |
| CLI Tools | `kpackagetool6`, `kreadconfig6`, `kwriteconfig6`, `qdbus6`, `dbus-send`, `kbuildsycoca6`, `desktop-file-validate`, `qmlscene6`, `qmlls6` | In `PATH` |
| Qt6 Tools (un-symlinked) | `qmllint`, `qmlformat`, `qml`, `qmltestrunner`, `qtpaths6`, `qdbusxml2cpp`, `qdbuscpp2xml` | Present in `/usr/lib/qt6/bin/` (not directly in `PATH`) |
| Missing | `vulkan-headers` | **Not installed** (`/usr/include/vulkan` absent; `cmake --find-package -DNAME=Vulkan` reports not found). Note: `KWinConfig.cmake` executes `find_dependency(Vulkan)` unconditionally. |
| Missing (non-essential) | `yaml-cpp`, `wayland-protocols`, `qt6-wayland` (not packaged separately on Arch Qt 6.12) | Not needed for the recommended architecture. |

> **Built-in plugin note:** KWin 6.8.4 ships and loads `TouchpadShortcutsPlugin` (`org.kde.touchpad`), which manages hardware touchpad enable/disable toggle shortcuts (e.g., Fn/Meta keys). It is **not** a customizable multi-finger gesture engine.

---

## 2. Official KWin API Research (Verified Against Installed KWin 6.8.4)

### 2.1 Declarative KWin Desktop Effects (`KWin/Effect`, `X-Plasma-API: declarativescript`)

Confirmed from `/usr/share/kwin/effects/cube/` and `libkwin.so.6.8.4` meta-object introspection:

- **Package structure:** Installed under `~/.local/share/kwin/effects/<id>/` (user-local) or `/usr/share/kwin/effects/<id>/` (system), with:
  - `metadata.json` (`"KPackageStructure": "KWin/Effect"`, `"X-Plasma-API": "declarativescript"`)
  - `contents/ui/main.qml`
  - `contents/config/main.xml` (KConfigXT schema)
- **`SceneEffect` (`KWin::ScriptedQuickSceneEffect` in `org.kde.kwin`):**
  - Properties: `visible` (`bool`), `configuration` (`KConfigPropertyMap*`), default property `data`.
  - Signals: `visibleChanged()`, `configurationChanged()`.
  - Keeping `visible: false` allows an effect to stay resident as a headless gesture listener with no fullscreen overlay and no input grab.
- **`SwipeGestureHandler` (`org.kde.kwin`):**
  - Properties: `direction` (`Direction`: `Invalid`, `Down`, `Left`, `Up`, `Right`), `fingerCount` (`int`), `progress` (`qreal`, normalized `0.0–1.0`), `deviceType` (`Device`: `Touchpad`, `Touchscreen`).
  - Signals: `activated()`, `cancelled()`, `progressChanged()`, `directionChanged()`, `fingerCountChanged()`, `deviceTypeChanged()`.
- **`PinchGestureHandler` (`org.kde.kwin`):**
  - Properties: `direction` (`Direction`: `Expanding`, `Contracting`), `fingerCount` (`int`), `progress` (`qreal`). *(Validated at runtime on KWin `6.8.4`: `PinchGestureHandler` does **not** expose a writable `deviceType` QML property, even though `Device` enum and `deviceTypeChanged` appear in meta-object symbols — pinch gestures are touchpad-only in KWin.)*
  - Signals: `activated()`, `cancelled()`, `progressChanged()`, `directionChanged()`, `fingerCountChanged()`, `deviceTypeChanged()`.
- **`ShortcutHandler` (`org.kde.kwin`):**
  - Properties: `name` (`QString`), `text` (`QString`), `sequence` (`QVariant`).
  - Signals: `activated()`.
  - Useful for registering global keyboard triggers for the effect itself, not for invoking third-party shortcuts.
- **`DBusCall` (`org.kde.kwin`):**
  - Properties: `service`, `path`, `dbusInterface`, `method`, `arguments`.
  - Methods/signals: `call()`, `finished(QVariantList returnValue)`, `failed()`.
  - Enables asynchronous invocation of KDE global shortcuts and KWin/Plasma D-Bus endpoints directly from QML.
- **`Workspace` (`KWin::QtScriptWorkspaceWrapper` in `org.kde.kwin`):**
  - Confirmed slots relevant to gesture actions include:
    - Desktops: `slotSwitchDesktopNext`, `slotSwitchDesktopPrevious`, `slotSwitchDesktopLeft`, `slotSwitchDesktopRight`, `slotSwitchDesktopUp`, `slotSwitchDesktopDown`
    - Windows: `slotWindowMinimize`, `slotWindowMaximize`, `slotWindowMaximizeHorizontal`, `slotWindowMaximizeVertical`, `slotWindowRestore`, `slotWindowClose`, `slotWindowFullScreen`, `slotWindowCenter`, `slotWindowAbove`, `slotWindowBelow`, `slotWindowQuickTileLeft/Right/Top/Bottom*`
    - Window navigation: `slotWalkThroughWindows`, `slotWalkThroughWindowsAlternative`, `slotWalkThroughCurrentAppWindows`, `slotSwitchWindowLeft/Right/Up/Down`
- **KGlobalAccel D-Bus (`org.kde.kglobalaccel`, `/component/kwin`, interface `org.kde.kglobalaccel.Component`):**
  - Methods confirmed in `/usr/share/dbus-1/interfaces/kf6_org.kde.kglobalaccel.Component.xml`: `shortcutNames()`, `allShortcutInfos()`, `getShortcutContexts()`, `invokeShortcut(QString actionName)`.
  - Verified live `kwin` shortcut names include: `Overview`, `Cycle Overview`, `Cycle Overview Opposite`, `Grid View`, `Show Desktop`, `Switch to Next Desktop`, `Switch to Previous Desktop`, `Walk Through Windows`, `Walk Through Windows (Reverse)`, `Window Minimize`, `Window Maximize`, `Window Restore`, `Window Close`, `Window Fullscreen`, `Window Quick Tile *`, and many more.
- **Effect lifecycle & configuration reload (`org.kde.kwin.Effects` at `/Effects`):**
  - Confirmed in `/usr/share/dbus-1/interfaces/org.kde.kwin.Effects.xml`: `loadEffect(name)`, `unloadEffect(name)`, `reconfigureEffect(name)`, `isEffectLoaded(name)`, `isEffectSupported(name)`, `toggleEffect(name)`, properties `activeEffects`, `loadedEffects`, `listOfEffects`.
  - KWin invokes config reload via `reconfigureEffect("kde-gesture-plugin")`, emitting `configurationChanged` inside `SceneEffect` (or cycling `unloadEffect` / `loadEffect` during development).

### 2.2 Lower-Level C++ KWin APIs (Inspected for Reference & Limits)

Confirmed from `/usr/include/kwin/`:

- **`gestures.h`:**
  - `KWin::GestureRecognizer` is exported (`KWIN_EXPORT`).
  - `KWin::SwipeGesture` and `KWin::PinchGesture` are **not** marked `KWIN_EXPORT`.
  - Activation thresholds are compile-time constants: `SwipeGesture::s_minimumDelta = 200` and `PinchGesture::s_minimumScaleDelta = 0.2`.
- **`globalshortcuts.h`:**
  - `KWin::GlobalShortcutsManager` is **not** marked `KWIN_EXPORT`.
  - Internally, `add()` registers gestures onto `m_touchpadGestureRecognizer` / `m_touchscreenGestureRecognizer` and appends to `m_shortcuts` without conflict blocking or priority override.
- **`effect/effecthandler.h`:**
  - `KWin::EffectsHandler` is exported (`KWIN_EXPORT`) and exposes `registerTouchpadSwipeShortcut`, `registerTouchpadPinchShortcut`, `registerTouchscreenSwipeShortcut`, `reconfigure()`, and `config()`.
- **`input.h` & `input_event_spy.h`:**
  - `KWin::InputEventSpy` (`KWIN_EXPORT`): passive observer; cannot stop or consume events.
  - `KWin::InputEventFilter` (`KWIN_EXPORT`): ordered filter chain via `InputFilterOrder::Order` (`TabBox` < `GlobalShortcut` < `Effects` < ...). Returning `true` consumes an event and stops propagation.
  - Supports swipe, pinch, and **hold** gesture events (`holdGestureBegin`, `holdGestureEnd`, `holdGestureCancelled`).
- **`plugin.h` & `config-kwin.h`:**
  - `KWin::Plugin` explicitly warns: *"a binary extension must be recompiled with every new KWin release."*
  - `PluginFactory_iid` embeds `KWIN_PLUGIN_VERSION_STRING` (`"6.8.4"`), making binary plugins incompatible across KWin upgrades until rebuilt.

---

## 3. Reference Study: `gbytedev/kwin-gestures`

Studied purely for architectural insight (no code copied, no dependency added):

### Useful Architectural Ideas
- Clear **gesture lifecycle model** (`begin` → `update` → `end` / `cancel`) separating detection from action execution.
- Clean **action dispatcher abstraction** mapping abstract gesture definitions to diverse action backends rather than hardcoding mappings.
- **Explicit awareness of built-in Plasma gesture conflicts**, surfacing override/collision behavior as a first-class concern.
- Support for **context/application-aware dispatch** as a future enhancement (checking active window class).

### Choices to Make Independently
- **Avoid `yaml-cpp`:** Use native KDE **KConfig / KConfigXT** (with a versioned JSON payload for structured gesture lists) to avoid external parsing dependencies and integrate naturally with `kwinrc` and System Settings.
- **Avoid mandatory `libkwin` binary coupling in v1:** `gbytedev/kwin-gestures` requires a C++ KWin plugin linked against `kwin-dev` and `libepoxy` to achieve hold gestures, input synthesis, shell command execution, and blocking built-in gestures. On rolling Arch Linux, that forces recompilation on every KWin release and requires `vulkan-headers`. Our v1 uses the public declarative QML API first and keeps a C++ `InputEventFilter` plugin strictly optional for a later phase.
- **Native System Settings GUI (Kirigami KCM):** Instead of relying solely on hand-edited config files, provide a dedicated KCM with live `kglobalaccel` shortcut browsing and conflict warnings.
- **No arbitrary shell command execution or input simulation inside the compositor in v1:** Safer security boundary and cleaner KDE-native design.

---

## 4. Architecture Validation: Is QML Sufficient? Is C++ Necessary?

| Requirement | Pure QML Effect (`SceneEffect`) | C++ `KWin::Plugin` (`InputEventFilter`) |
|-------------|---------------------------------|-----------------------------------------|
| Multiple configurable swipe & pinch handlers | **Yes** (`Instantiator` + `SwipeGestureHandler` / `PinchGestureHandler`) | Yes |
| User-selected gesture → action mapping | **Yes** (JSON config parsed in QML) | Yes |
| Invoke KDE global shortcuts | **Yes** (`DBusCall` → `org.kde.kglobalaccel`) | Yes |
| Trigger window & workspace ops | **Yes** (`Workspace.slot*` + `DBusCall`) | Yes |
| Persist configuration | **Yes** (KConfigXT `main.xml` → `kwinrc`) | Yes |
| Live config reload | **Yes** (`reconfigureEffect` → `configurationChanged`) | Yes |
| Separate Kirigami System Settings UI | **No** (`kcm_kwin4_genericscripted` only hosts basic `.ui` forms) | Standalone **Qt6/KF6 C++ KCM** (no `libkwin` link!) |
| Override/block built-in KWin gestures | **No** (all matching handlers fire simultaneously) | **Yes** (filter before `GlobalShortcut`) |
| Hold gestures / custom thresholds / velocity | **No** (`s_minimumDelta = 200`, `s_minimumScaleDelta = 0.2` fixed) | **Yes** |
| ABI stability across KWin upgrades | **Yes** (zero binary coupling) | **No** (recompile on every KWin release) |
| Requires `vulkan-headers` today | **No** | **Yes** (via `KWinConfig.cmake`) |

### Verdict

1. **For the gesture engine (v1 / Phases 1–3):** A declarative QML KWin Desktop Effect is **sufficient and strongly recommended** because it covers all core requirements with zero `libkwin` ABI fragility and no missing system build dependencies.
2. **For the settings interface (Phase 3):** **Yes, C++ is recommended** — specifically a lightweight **Qt 6 + KF6 + Kirigami KCM** (`KQuickManagedConfigModule` / `KCModule`). Crucially, it links **only** Qt 6 and KF6, **never** `libkwin`, so it remains ABI-stable across KWin updates and builds cleanly right now without `vulkan-headers`.
3. **For blocking built-in gestures / hold gestures / custom thresholds (Phase 5+ optional):** A C++ `KWin::Plugin` using `InputEventFilter` is the **only** supported path inside KWin, and should remain an opt-in backend sharing the same config schema.

---

## 5. Proposed Component Architecture

```
┌──────────────────────────────────────────────────────────────────────┐
│                   KDE System Settings (Kirigami KCM)                 │
│   Qt 6 + KF6 (KCMUtils, KConfig, Kirigami) — NO libkwin dependency   │
│  ┌────────────────┐  ┌──────────────────────┐  ┌──────────────────┐  │
│  │ Gesture Editor │  │ Shortcut Browser     │  │ Conflict Checker │  │
│  │ (QML/Kirigami) │  │ (D-Bus: kglobalaccel)│  │ (dup + built-in) │  │
│  └───────┬────────┘  └──────────┬───────────┘  └────────┬─────────┘  │
└──────────┼──────────────────────┼───────────────────────┼────────────┘
           │ Writes kwinrc [Effect-kde-gesture-plugin]    │
           │ + calls org.kde.kwin.Effects.reconfigureEffect
           ▼
┌──────────────────────────────────────────────────────────────────────┐
│             Configuration Store (KConfig / KConfigXT)                │
│     ~/.config/kwinrc  [Effect-kde-gesture-plugin]                    │
│     Enabled (bool), SchemaVersion (int), GestureMappings (JSON)      │
└──────────────────────────────┬───────────────────────────────────────┘
                               │ configurationChanged / readConfig
                               ▼
┌──────────────────────────────────────────────────────────────────────┐
│       Declarative KWin Desktop Effect (kde-gesture-plugin)           │
│     KWin/Effect (X-Plasma-API: declarativescript, zero C++ ABI)      │
│  ┌────────────────────────────────────────────────────────────────┐  │
│  │ SceneEffect (visible: false — headless resident host)          │  │
│  │  ├─ ConfigStore.qml (parse, validate, apply defaults)          │  │
│  │  ├─ GestureRegistry.qml (Instantiator -> Swipe/Pinch handlers) │  │
│  │  └─ ActionDispatcher.qml (pluggable action routing)            │  │
│  └──────────────┬─────────────────────────────────┬───────────────┘  │
└─────────────────┼─────────────────────────────────┼──────────────────┘
                  │                                 │
                  ▼                                 ▼
   ┌────────────────────────────┐    ┌────────────────────────────────┐
   │ KWinComponents.Workspace   │    │ DBusCall (async)               │
   │  • slotSwitchDesktop*      │    │  • org.kde.kglobalaccel        │
   │  • slotWindowMinimize      │    │    /component/<name>           │
   │  • slotWindowMaximize      │    │    invokeShortcut(action)      │
   │  • slotWalkThroughWindows  │    │  • org.kde.KWin /KWin          │
   │  • slotWindowQuickTile*    │    │    (showDesktop, etc.)         │
   └────────────────────────────┘    └────────────────────────────────┘

   [Optional Phase 5+ Backend]
   KWin::Plugin (C++, InputEventFilter < GlobalShortcut) — reads identical
   GestureMappings schema if gesture suppression / hold gestures are needed.
```

### Configuration Storage Design

- **Location:** Standard KWin effect config group `[Effect-kde-gesture-plugin]` inside `~/.config/kwinrc`, defined via KConfigXT `contents/config/main.xml`.
- **Keys:**
  - `Enabled` (`Bool`, default `true`) — global gesture processing toggle.
  - `SchemaVersion` (`Int`, default `1`) — enables safe forward migration.
  - `GestureMappings` (`String`, JSON array) — each entry contains:
    - `id` (stable UUID/slug)
    - `enabled` (`bool`)
    - `device` (`"touchpad"` | `"touchscreen"`)
    - `type` (`"swipe"` | `"pinch"`)
    - `fingers` (`3` | `4`, extensible)
    - `direction` (`"left"` | `"right"` | `"up"` | `"down"` for swipe; `"in"` | `"out"` for pinch)
    - `actionType` (`"global_shortcut"` | `"workspace_slot"` | `"dbus_call"` | `"none"`)
    - `actionTarget` (object with structured parameters: `{ component, shortcut }` or `{ slot }` or `{ service, path, interface, method, args }`)
    - `label` (optional human-readable name)
- **Defaults:** Seeded by `ConfigStore.qml` and the KCM when `GestureMappings` is empty, matching the 8 requested default gestures without hardcoding behavior.

### Action Registration Design

A declarative action catalog (`actions.json` or shared metadata between effect & KCM) defines:
1. **Built-in Window & Workspace Operations** (`workspace_slot` / `org.kde.KWin` D-Bus) — verified safe, zero external setup.
2. **Dynamic Global Shortcuts** (`global_shortcut`) — discovered live at runtime in the KCM via `org.kde.kglobalaccel` `/component/*` (`allShortcutInfos`), invoked asynchronously via `DBusCall`.
3. **Custom D-Bus Calls** (`dbus_call`) — optional power-user action type added in a later phase with explicit schema validation.

### Gesture Conflict Management

Because declarative QML handlers **cannot block** built-in KWin gestures:
1. **Internal duplicate detection:** The KCM and `ConfigStore` prevent two enabled mappings from binding the exact same `(device, type, fingers, direction)` tuple; duplicate entries are rejected/flagged and only the first active entry is instantiated.
2. **Built-in KWin collision warnings:** The KCM maintains a documented table of known Plasma 6 default touchpad gestures (e.g., 3-finger horizontal swipe for desktop switching, 4-finger vertical swipe for Overview/Grid View) and displays clear, non-blocking warnings when a user binds a colliding gesture.
3. **Future suppression path:** Documented upgrade path to the optional C++ `InputEventFilter` plugin (Phase 5+) if blocking built-in gestures becomes a hard requirement.

### Installation & Recovery Strategy

- **Development & testing (user-space, no root):**
  - Install declarative effect via `kpackagetool6 --type KWin/Effect --install` (and `--upgrade`) into `~/.local/share/kwin/effects/kde-gesture-plugin`.
  - Load/unload/reload via `qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.{loadEffect,unloadEffect,reconfigureEffect}`.
  - Test changes safely inside a nested `kwin_wayland` session before enabling in the primary session.
- **Packaged install (Phase 3+, CMake + ECM):**
  - Install effect package to `${KDE_INSTALL_DATADIR}/kwin/effects/kde-gesture-plugin`.
  - Install KCM module to `${KDE_INSTALL_PLUGINDIR}/plasma/kcms/systemsettings/` (via `kcoreaddons_add_plugin`).
- **Recovery (if an effect misbehaves or locks input):**
  1. Unload live: `qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.unloadEffect kde-gesture-plugin`
  2. Disable in config: `kwriteconfig6 --file kwinrc --group Plugins --key kde-gesture-pluginEnabled false`
  3. Remove user package: `kpackagetool6 --type KWin/Effect --remove kde-gesture-plugin`
  4. Because the v1 effect is pure QML with `visible: false`, it cannot crash KWin via C++ segfaults or ABI mismatch on Plasma updates.

---

## 6. Proposed Repository Directory Structure

```text
KDE-gesture-plugin/
├── README.md
├── CMakeLists.txt                     # Added in Phase 1/3 (ECM + KF6 + Qt6)
├── docs/
│   ├── architecture.md
│   ├── requirements.md
│   └── development-roadmap.md
├── effect/                            # Declarative KWin/Effect package (Phase 1+)
│   ├── metadata.json
│   └── contents/
│       ├── config/
│       │   └── main.xml               # KConfigXT schema
│       └── ui/
│           ├── main.qml               # SceneEffect root (visible: false)
│           ├── ConfigStore.qml        # JSON parsing, migration & defaults
│           ├── GestureRegistry.qml    # Dynamic Swipe/Pinch handler Instantiator
│           └── ActionDispatcher.qml   # Workspace slots & DBusCall execution
├── kcm/                               # Standalone Qt6/KF6/Kirigami KCM (Phase 3+)
│   ├── CMakeLists.txt
│   ├── kcm_gestures.json
│   ├── gestureskcm.h / .cpp           # KQuickConfigModule + KGlobalAccel browser
│   ├── conflictchecker.h / .cpp       # Internal + built-in collision warnings
│   └── ui/
│       ├── main.qml                   # Kirigami ScrollablePage / FormLayout
│       └── GestureRow.qml
├── shared/                            # Shared defaults & action catalog schema
│   └── default-gestures.json
└── tests/                             # Config validation & unit tests (Phase 2+)
```

---

## 7. Technical Risks & Unresolved Questions

1. **Built-in gesture collision (HIGH):** On Plasma 6, 3-finger horizontal swipe (desktop switching) and 4-finger vertical swipe (Overview/Grid View) are registered by KWin itself. A pure QML `SwipeGestureHandler` **cannot suppress** them — both handlers will fire unless built-in gestures are disabled or a C++ `InputEventFilter` plugin (Phase 5+) intercepts them first.
2. **Exact behavior of `Walk Through Windows` without held modifier (MEDIUM):** Triggering `"Walk Through Windows"` via `kglobalaccel` opens TabBox or switches immediately depending on KWin settings; verify in Phase 1 whether `"Walk Through Windows"` vs `slotSwitchWindowLeft/Right` vs a direct switcher call provides the cleanest "Previous window / Next window" UX.
3. **Toggle vs. strict state for Minimize / Maximize (LOW):** `slotWindowMaximize` toggles maximize rather than strictly maximizing; verify whether `activeWindow.setMaximize(true, true)` / `activeWindow.minimized = true` (or `slotWindowMaximize` / `slotWindowMinimize`) matches user expectations best.
4. **Live KWin `configurationChanged` emission on `Instantiator` rebuild (MEDIUM):** Verify in a nested `kwin_wayland` session that destroying and recreating `SwipeGestureHandler` / `PinchGestureHandler` instances dynamically on `reconfigureEffect` cleanly unregisters old gestures from `GestureRecognizer` without duplicate firing or leaks.
5. **Pinch gesture `activated` sensitivity and `s_minimumScaleDelta` (MEDIUM):** Pinch `s_minimumScaleDelta = 0.2` is hardcoded in KWin. Verify real-world trackpad ergonomics for 4-finger pinch in/out.
6. **Hardware/libinput multi-finger support (LOW):** Verify with user's touchpad that 3-finger and 4-finger swipe and 4-finger pinch events are emitted reliably by `libinput` (e.g., some laptops report max 3 fingers or disable 4-finger pinch).
7. **Missing `vulkan-headers` (ONLY relevant for Phase 5+):** Required only if a future C++ `KWin::Plugin` calls `find_package(KWin)`.
8. **Upstream KDE native gesture customization progress (WATCH):** Plasma developers are actively discussing native customizable gestures upstream. Keep our schema clean and modular so it stays easy to maintain or adapt if KWin adds public gesture-priority/override APIs.
