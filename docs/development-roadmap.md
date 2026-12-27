# Development Roadmap — KDE-gesture-plugin

- **Project:** KDE-gesture-plugin
- **Developer:** Srikant Panda
- **Current Status:** `v1.0.0` stable release complete (Phases 0–7 finished).

---

## Phase 0 — Environment Discovery & Architecture Validation *(Completed)*
- Inspect OS, session protocol, Plasma/KWin/Qt/KF6/CMake/ECM versions, headers, and tools.
- Research official KWin declarative effect APIs (`SceneEffect`, `SwipeGestureHandler`, `PinchGestureHandler`, `ShortcutHandler`, `DBusCall`, `Workspace`) and C++ internals (`gestures.h`, `globalshortcuts.h`, `input.h`, `input_event_spy.h`, `plugin.h`).
- Study `gbytedev/kwin-gestures` strictly for architectural reference.
- Validate QML vs C++ responsibilities, conflict behavior, and ABI trade-offs.
- Produce `README.md`, `docs/architecture.md`, `docs/requirements.md`, and `docs/development-roadmap.md`.
- **Exit gate:** Architecture and scope approved by developer.

---

## Phase 1 — Minimal Declarative Effect Prototype *(Implemented — awaiting manual touchpad verification)*
**Goal:** Prove KWin discovery, loading, clean lifecycle, and three-finger horizontal swipe logging without executing desktop actions or altering user configuration.

- Created `.gitignore`, `CMakeLists.txt` (ECM + `KF6Package`), `effect/metadata.json`, and minimal headless `effect/contents/ui/main.qml` (`SceneEffect`, `visible: false`).
- Registered `SwipeGestureHandler` instances for 3-finger touchpad swipe left and right, logging via `console.info`.
- Verified user-local install to `~/.local/share/kwin/effects/kde-gesture-plugin`, KWin discovery, `isEffectSupported`, transient `loadEffect`/`unloadEffect`, and zero QML warnings in `plasma-kwin_wayland` journal logs.
- **Pending manual verification:** Physical 3-finger horizontal touchpad swipe logging and confirming existing Plasma gestures continue to work.
- **Note:** Remaining 6 default gestures, `contents/config/main.xml`, action dispatch, and `reconfigureEffect` validation are deferred to Phase 2.

---

## Phase 2 — Complete Gesture Recognition Engine *(Implemented — awaiting manual touchpad verification)*
**Goal:** Recognize all eight required touchpad gestures natively and modularly, completely decoupled from action execution.

- Added `effect/contents/ui/GestureRecognizerSet.qml` using `Instantiator` over deduplicated declarative models for `SwipeGestureHandler` (6 swipe gestures) and `PinchGestureHandler` (2 pinch gestures).
- Added registration deduplication, `150 ms` duplicate/overlap debounce guards, and safe cancellation handling (`gestureCancelled`).
- Updated `effect/contents/ui/main.qml` to stay a thin headless `SceneEffect` logger connected to `GestureRecognizerSet`.
- Verified runtime behavior in isolated `dbus-run-session -- kwin_wayland --virtual` (`8 gesture recognizers registered`, clean load/unload/reload cycle, zero errors).
- Caught and fixed two real KWin `6.8.4` / Qt `6.12.1` issues: `QtObject` default property rejected with `Instantiator` (switched to `Item` with `visible: false`), and `PinchGestureHandler` lacks a writable `deviceType` QML property.
- **Pending manual verification:** Physical execution of all 8 touchpad gestures and confirming normal touchpad/Plasma gestures remain functional.

---

## Phase 3 — Action Registry & Executor *(Implemented — awaiting manual live action verification)*
**Goal:** Execute native KWin/Plasma desktop actions for all eight recognized gestures without a KCM, raw input simulation, or shell execution.

- Added `effect/contents/ui/ActionRegistry.qml` mapping `gestureId` → `{ actionType, actionValue }` with duplicate/validation checks and `schemaVersion: "1.0"`.
- Added `effect/contents/ui/ActionExecutor.qml` using dynamic async `KWinComponents.DBusCall` (`QDBusPendingCallWatcher`, zero deadlock risk) with `150 ms` debounce, error logging, and safe cleanup.
- Wired `effect/contents/ui/main.qml` to connect `GestureRecognizerSet.gestureDetected` → `ActionExecutor.executeGesture` and gated noisy cancellation debug logs behind `verboseCancelLogs: false`.
- Bumped `effect/metadata.json` (`"Version": "0.3.0"`) and `CMakeLists.txt` (`0.3.0`).
- Preserved `GestureRecognizerSet.qml` untouched.
- Verified clean build, install, and repeated load/unload cycles in isolated `dbus-run-session -- kwin_wayland --virtual` (`Plugin loaded v0.3.0 (8 gesture recognizers, 8 action mappings)`, zero errors).

---

## Phase 4 — Persistent KConfig Configuration Engine *(Implemented — verified in virtual KWin)*
**Goal:** Replace hardcoded gesture-to-action mappings with persistent native KDE KConfig storage and live dynamic reload without restarting KWin.

- Added `effect/contents/config/main.xml` (KConfigXT schema for `~/.config/kwinrc` group `[Effect-kde-gesture-plugin]`), defining `SchemaVersion`, `Enabled`, per-gesture `<Prefix>Enabled` / `<Prefix>ActionType` / `<Prefix>ActionValue` for all 8 gestures, and optional `CustomMappings` JSON override array.
- Updated `effect/contents/ui/ActionRegistry.qml` to bind `effect.configuration` (`KConfigPropertyMap`), validate every key safely, and fall back to Phase 3 defaults on missing/invalid entries or malformed JSON.
- Updated `effect/contents/ui/ActionExecutor.qml` to skip disabled gestures and global-disabled state cleanly (all Phase 3 execution logic preserved).
- Updated `effect/contents/ui/main.qml` to bind `config: effect.configuration` and call `actionRegistry.reloadFromConfig()` inside `onConfigurationChanged`.
- Bumped version to `0.4.0` in `effect/metadata.json` and `CMakeLists.txt`.
- Verified 5/5 scenarios in isolated `dbus-run-session -- kwin_wayland --virtual`: missing config defaults (`8/8`), live disable (`7/8`), invalid `actionType` fallback, malformed `CustomMappings` JSON fallback, and global disable (`global=false`).

---

## Phase 5 — Native Kirigami System Settings Module (KCM) *(Implemented — verified via `kcmshell6`)*
**Goal:** Deliver a polished, standalone KDE System Settings UI with zero `libkwin` coupling.

- Added `kcm/` (`kcm_kde_gesture_plugin`) using `KQuickConfigModule`, Qt 6, KF6 (`Config`, `CoreAddons`, `I18n`, `KCMUtils`), and Kirigami / QtQuick Controls 2.
- Added `"Shortcut"` action type support in `ActionRegistry.qml` and `ActionExecutor.qml` (invoking `org.kde.kglobalaccel /component/kwin invokeShortcut`).
- Bumped version to `0.5.0` in `CMakeLists.txt`, `effect/metadata.json`, and `effect/contents/ui/main.qml`.
- Added master engine switch, 8-gesture list with enable/disable, Action Type selector (`WindowManagement`, `KWinEffect`, `VirtualDesktop`, `Shortcut`), editable Action Value selector (populated live via `org.kde.kglobalaccel`), **Reset to Defaults** button, and instant save → `reconfigureEffect`.
- Fixed KF6.33 `KConfigGroup::sync()` deprecation warning (`syncNow()` on KF6 >= 6.33) and QML `Repeater` binding loop during edits.
- Verified clean compile, zero `libkwin` linkage (`ldd`), valid `.desktop` file (`desktop-file-validate`), discovery via `kcmshell6 --list`, warning-free offscreen QML load, and `v0.5.0` effect load/unload in isolated `kwin_wayland --virtual`.

---

## Phase 6 — Advanced Features & Refinement *(Implemented — `v0.6.0`)*
**Goal:** Add sensitivity/threshold controls, live gesture testing UI, safe custom commands, and verify hold gesture support.

- Added `SwipeThreshold` (`30–100%`), `PinchThreshold` (`30–100%`), `DebounceMs` (`50–1000 ms`), and `AllowCustomCommands` (`false` default) to KConfigXT (`SchemaVersion = 2`), `GestureRecognizerSet.qml`, `ActionRegistry.qml`, `ActionExecutor.qml`, and KCM sliders.
- Verified directly against `libkwin.so.6.8.4` that `HoldGestureHandler` does **not** exist in KWin's QML API (only `SwipeGestureHandler` and `PinchGestureHandler`); hold gestures require an optional future C++ `KWin::Plugin` using `InputEventFilter`/`InputEventSpy` plus `vulkan-headers`.
- Added `kcm/ui/TestPage.qml` providing live visual gesture detection feedback via read-only `journalctl --user -u plasma-kwin_wayland -n 0 -f -o cat` while the page is open.
- Added `command-runner/` (`kde-gesture-command-runner`, D-Bus activated) with shared `CommandValidator`: disabled by default, explicit `Kirigami.PromptDialog` confirmation, accepts only a known `gestureId`, re-reads `kwinrc` directly, blocks shell metacharacters and direct shells (`sh`/`bash`/etc.), and runs `QProcess::startDetached` with zero shell interpretation.
- Verified 5/5 security rejection/allow tests, zero `libkwin` linkage (`ldd`), warning-free builds, warning-free offscreen KCM load, and dynamic `v0.6.0` threshold reload in isolated `kwin_wayland --virtual`.

---

## Phase 7 — Testing, Packaging & Final Release *(Completed — `v1.0.0`)*
**Goal:** Finalize `v1.0.0` with automated QTest unit tests, a user-level installer/uninstaller, comprehensive documentation, and a manual QA checklist (no new features).

- Added `tests/` (`test_command_validator` and `test_action_registry_config` using `QTest` + `QQmlEngine` + `CTest`).
- Added user-level `install.sh` (dependency checks, Release build, `~/.local/` install, automatic QML cache cleanup, `--test`, and `--uninstall`).
- Bumped version to `1.0.0` in `CMakeLists.txt`, `effect/metadata.json`, and `effect/contents/ui/main.qml`.
- Finalized `README.md` (screenshot placeholders, supported gestures/actions, install/uninstall, QML cache troubleshooting) and added `docs/testing-checklist.md`.

---

## Optional Future — Native C++ `InputEventFilter` Backend
**Goal:** Production-grade reliability and distribution readiness.

- Optional advanced actions: curated `dbus_call` support, touchscreen swipe toggle, per-application conditional dispatch (`Workspace.activeWindow.resourceClass`).
- Localization hooks (`i18n` / `ki18n`) and accessibility pass on the Kirigami KCM.
- Documentation for installation, Arch Linux `PKGBUILD` template (optional), troubleshooting (`libinput debug-events`, KWin logging rules), and recovery.
- Verify behavior across screen lock, sleep/resume, multi-monitor, and KWin restarts.
- **Exit criteria:** Zero critical bugs, clean uninstall/recovery verified, v1.0 release ready.

---

## Phase 5 (Optional / Future) — Native C++ `InputEventFilter` Backend
**Trigger:** Only pursue if real-world usage confirms a hard requirement for features impossible in public QML APIs:
- Blocking/overriding KWin's built-in 3-finger and 4-finger gestures.
- Hold gestures or custom drag/scale activation thresholds.
- Velocity or mid-gesture direction-change triggers.

**Prerequisites:**
- Install `vulkan-headers` (required by `KWinConfig.cmake`).
- Accept maintenance cost of rebuilding against `KWIN_PLUGIN_VERSION_STRING` on every KWin release.
- Reuse the exact `GestureMappings` config schema and Kirigami KCM from Phases 2–3.
