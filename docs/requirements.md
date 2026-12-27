# Requirements — KDE-gesture-plugin

- **Project:** KDE-gesture-plugin
- **Developer:** Srikant Panda
- **Target:** KDE Plasma 6 / KWin on Wayland

---

## 1. Functional Requirements

### 1.1 Gesture Support
- **FR-01:** Support multi-finger **swipe** gestures (`Left`, `Right`, `Up`, `Down`) on touchpads (and optionally touchscreens where `SwipeGestureHandler.Touchscreen` applies).
- **FR-02:** Support multi-finger **pinch** gestures (`In` / `Contracting`, `Out` / `Expanding`) on touchpads.
- **FR-03:** Support configurable finger counts (initially `3` and `4` fingers).
- **FR-04:** Allow enabling/disabling individual gesture bindings without deleting them.
- **FR-05:** Allow enabling/disabling the entire plugin globally.

### 1.2 Dynamic Mapping & Defaults
- **FR-06:** Gesture-to-action assignments **must** be data-driven and user-configurable; no gesture may be hardcoded to a single action.
- **FR-07:** When no user configuration exists, initialize with these 8 default mappings:
  1. Three-finger swipe left → Previous window
  2. Three-finger swipe right → Next window
  3. Three-finger swipe up → Overview
  4. Three-finger swipe down → Show desktop
  5. Four-finger swipe left → Previous virtual desktop
  6. Four-finger swipe right → Next virtual desktop
  7. Four-finger pinch in → Minimize window
  8. Four-finger pinch out → Maximize window
- **FR-08:** Provide a "Reset to Defaults" capability in the settings UI.

### 1.3 Action System
- **FR-09:** Support invoking **KWin window and workspace operations** (e.g., minimize, maximize, restore, close, fullscreen, quick-tile, next/previous virtual desktop, switch window).
- **FR-10:** Support invoking **KDE global shortcuts** registered with `org.kde.kglobalaccel` (e.g., `Overview`, `Grid View`, `Show Desktop`, and shortcuts from any registered KDE component).
- **FR-11:** (Post-MVP) Support optional **custom D-Bus method calls** for advanced actions.
- **FR-12:** (Future / Optional) Support per-application conditional action overrides using active window class metadata.

### 1.4 Configuration Persistence & Live Reload
- **FR-13:** Persist configuration using standard KDE configuration storage (`kwinrc`, group `[Effect-kde-gesture-plugin]`, KConfigXT schema `contents/config/main.xml`).
- **FR-14:** Include a `SchemaVersion` field to support future migrations without losing user bindings.
- **FR-15:** Apply configuration updates live via KWin's `org.kde.kwin.Effects.reconfigureEffect` D-Bus call — no logout or compositor restart required.
- **FR-16:** Validate loaded configuration defensively; malformed entries must be skipped with clear log messages rather than crashing or breaking other gestures.

### 1.5 Settings UI (KDE System Settings)
- **FR-17:** Provide a native **KDE System Settings module (KCM)** built with **Qt 6 and Kirigami** following KDE HIG conventions.
- **FR-18:** Allow adding, editing, reordering/toggling, removing, and resetting gesture mappings.
- **FR-19:** Provide a live global shortcut picker populated dynamically via `org.kde.kglobalaccel` D-Bus introspection.
- **FR-20:** Clearly detect and surface:
  - Duplicate bindings within `KDE-gesture-plugin`.
  - Known collisions with built-in KWin Plasma 6 touchpad gestures.

---

## 2. Non-Functional Requirements

- **NFR-01 (Wayland-first):** Target KDE Plasma 6 on Wayland as the primary compositor protocol. X11 is explicitly out of scope.
- **NFR-02 (Stability & Upgrade Resilience):** The core v1 engine must rely solely on KWin's public declarative QML API (`org.kde.kwin`) and avoid linking against `libkwin` internals so KWin point/minor updates do not break the plugin.
- **NFR-03 (Independence):** Zero runtime dependency on `gbytedev/kwin-gestures` or other third-party gesture daemons (`touchegg`, `fusuma`, `ydotool`, etc.).
- **NFR-04 (Low Overhead):** When idle (no gesture in progress), the headless `SceneEffect` (`visible: false`) must perform no continuous rendering, no timers/polling, and no fullscreen input grabbing.
- **NFR-05 (Security):** Do not execute arbitrary shell commands inside the KWin compositor process in v1. Do not require root privileges to install, configure, or run.
- **NFR-06 (Recoverability):** Provide documented single-command unload, disable, and uninstall procedures that cleanly restore stock KWin behavior.
- **NFR-07 (Modularity):** Decouple gesture registration, configuration storage, action dispatch, and settings UI so an optional C++ `InputEventFilter` backend can be introduced later without altering the UI or config format.
- **NFR-08 (Build Standard):** Use CMake + Extra CMake Modules (ECM) with Qt 6 and KDE Frameworks 6 conventions.

---

## 3. Out of Scope (v1)

- X11 session support.
- Arbitrary shell script execution from the compositor.
- Synthetic keyboard/mouse input injection (`uinput`, `EIS`, `libei`).
- Touchpad **hold** gestures, custom pixel/scale thresholds, or multi-direction mid-gesture state machines (deferred to optional Phase 5+ C++ backend).
- Automatic modification of user's built-in KWin shortcuts or global KWin settings without explicit user action.
