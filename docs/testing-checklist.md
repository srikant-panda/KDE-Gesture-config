# Manual QA & Release Testing Checklist — KDE-gesture-plugin v1.0.0

Use this checklist before tagging or publishing a release on KDE Plasma 6 (Wayland).

## 1. Automated & Build Checks
- [ ] `./install.sh --test` succeeds without root privileges.
- [ ] `ctest --test-dir build --output-on-failure` passes:
  - [ ] `test_command_validator` (100% pass)
  - [ ] `test_action_registry_config` (100% pass)
- [ ] `ldd ~/.local/lib/plugins/plasma/kcms/systemsettings/kcm_kde_gesture_plugin.so | grep -i kwin` returns empty.
- [ ] `ldd ~/.local/bin/kde-gesture-command-runner | grep -i kwin` returns empty.
- [ ] `desktop-file-validate ~/.local/share/applications/kcm_kde_gesture_plugin.desktop` reports no errors.
- [ ] `grep '"Version"' ~/.local/share/kwin/effects/kde-gesture-plugin/metadata.json` reports `"1.0.0"`.

## 2. Clean Session Load & QML Cache Behavior
- [ ] Clear `~/.cache/kwin/qmlcache/*`, log out, and log back in.
- [ ] Enable or load `kde-gesture-plugin`.
- [ ] Confirm journal shows:
  `KDE-gesture-plugin: Plugin loaded v1.0.0 (8 gesture recognizers, 8/8 actions enabled, global=true, swipe=100%, pinch=100%, debounce=150ms, commands=false)`
- [ ] Confirm zero QML errors or warnings in `journalctl --user -u plasma-kwin_wayland`.

## 3. All 8 Default Gestures
- [ ] Three-finger swipe left → `PreviousWindow` (`Walk Through Windows (Reverse)`)
- [ ] Three-finger swipe right → `NextWindow` (`Walk Through Windows`)
- [ ] Three-finger swipe up → `Overview`
- [ ] Three-finger swipe down → `ShowDesktop`
- [ ] Four-finger swipe left → `Previous` virtual desktop
- [ ] Four-finger swipe right → `Next` virtual desktop
- [ ] Four-finger pinch in → `Minimize` active window
- [ ] Four-finger pinch out → `Maximize` / restore active window
- [ ] Verify whether built-in KWin 3-finger horizontal desktop switching overlaps with custom 3-finger left/right mapping and note expected behavior.

## 4. KCM Interface (`kcmshell6 kcm_kde_gesture_plugin`)
- [ ] Opens cleanly from both `kcmshell6` and **System Settings → Window Management → Touchpad Gestures (KDE Plugin)**.
- [ ] Master **Gesture engine** switch pauses and resumes all actions live after clicking **Apply**.
- [ ] Per-gesture Enable/Disable switch disables only that gesture live after **Apply**.
- [ ] Changing **Action type** (`WindowManagement`, `KWinEffect`, `VirtualDesktop`, `Shortcut`, `Command`) updates preset values cleanly without focus loss or binding-loop warnings.
- [ ] Typing a custom KWin shortcut name under `Shortcut` saves and executes properly.
- [ ] **Reset to Defaults** restores master switch, thresholds, `AllowCustomCommands=false`, and all 8 default mappings.
- [ ] Warning banner appears when `kde-gesture-plugin` is unloaded.

## 5. Sensitivity, Thresholds & Live Test Page
- [ ] Lowering **Swipe threshold** (e.g., to `60%`) triggers swipes noticeably earlier with only one execution per swipe.
- [ ] Lowering **Pinch threshold** (e.g., to `60%`) triggers pinches earlier with only one execution per pinch.
- [ ] Increasing **Gesture debounce** (e.g., to `400 ms`) prevents double-firing on rapid swipes.
- [ ] **Test Gestures** page lights up the matching gesture card, increments its hit counter, updates its timestamp, and appends to Recent Detections.
- [ ] Leaving **Test Gestures** or closing the KCM terminates the `journalctl` background process cleanly (`pgrep -a journalctl`).

## 6. Custom Command Security
- [ ] With `AllowCustomCommands=false`, a gesture mapped to `Command` logs a warning and does **not** run.
- [ ] Turning on **Custom commands** shows the `Kirigami.PromptDialog` confirmation; clicking Cancel keeps it `false`.
- [ ] Invalid commands (`true; id`, `bash -c id`, `/nonexistent/bin`) display an inline error in the KCM and are rejected by `kde-gesture-command-runner`.
- [ ] Calling `ExecuteGestureCommand` with an unknown `gestureId` via `qdbus6` returns `false`.
- [ ] A valid safe executable (e.g., `/usr/bin/true` or `/usr/bin/kwrite`) launches cleanly when confirmed and saved.

## 7. Edge Cases & Resilience
- [ ] **Rapid / bouncy gestures:** Perform 5 quick consecutive swipes; no duplicate executions inside `DebounceMs`, no KWin stalls.
- [ ] **Incomplete / cancelled gestures:** Touch down with 3 fingers and lift without moving, or wiggle slightly; no accidental actions fire.
- [ ] **Touchpad disconnected / disabled:** Disable touchpad via hardware toggle/Fn key or disconnect external touchpad; KWin and plugin remain responsive with zero crashes/errors.
- [ ] **Invalid / corrupted `kwinrc` entries:** Set `Swipe3UpActionType=BogusType`, `SwipeThreshold=999`, or `CustomMappings={bad-json` and run `reconfigureEffect`; plugin logs warnings, clamps/falls back to defaults, and keeps working.
- [ ] **Sleep / resume & screen lock:** Suspend/resume and lock/unlock; gestures continue working afterward.
- [ ] **No active window:** Perform 4-finger pinch in/out on empty desktop; no crash or error dialog.
- [ ] **Multi-monitor:** Trigger Overview, Show Desktop, and Minimize/Maximize across monitors.
- [ ] **Clean uninstall & recovery:** Run `./install.sh --uninstall`, confirm effect is unloaded, files removed from `~/.local/`, and stock KWin behavior is fully restored.
