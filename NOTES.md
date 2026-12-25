# Session log — 2026-12-18

## Current State (Working Daily-Driver Stack)
- **Compositor:** Native Hyprland (`v0.57.0`) running on Android vendor Mali-G68 EGL (`/system/lib64/lib{EGL,GLESv2}.so`) via `CAndroidBackend` (`AQ_BACKEND_ANDROID`) + `dev.hyprandroid.bridge` companion APK on Galaxy Tab S9 FE+ (`SM-X610`, 2560×1600 @ 90 Hz / 60 Hz selectable, `scale: 1`).
- **Selectable 90 Hz / 60 Hz refresh rate (`3909fd6`):**
  - Added selectable 90 Hz / 60 Hz refresh rate support across `HyprBridgeActivity` (`Surface.setFrameRate`), `HyprLauncher`, `CAndroidOutput`, and `scripts/hypr-android`.
- **Frame pacing & idle CPU fix (`0d2f5ae`, CI run `50182207409` green & installed):**
  - Replaced free-running 60 Hz `timerfd` in `CAndroidBackend` with a one-shot `timerfd` armed on demand by `CAndroidOutput::scheduleFrame()`.
  - Live `ANativeWindow` wakes immediately (`1 ns`) so `eglSwapBuffers()` with `eglSwapInterval(1)` paces directly to SurfaceFlinger VSync without beat-frequency judder; headless pbuffer paces to ~60 Hz from `m_uLastCommitNs`.
  - Gated `events.frame.emit()` on `needsFrame` so idle compositing stops.
- **Companion APK (`37e16b2`, CI run `50186712861` green & installed):**
  - Disabled `defaultFocusHighlightEnabled` on `surfaceView` and `window.decorView` in `HyprBridgeActivity.kt` to remove the Android keyboard focus yellow outline around the screen.
- **Launcher & session lifecycle (`scripts/hypr-android`):**
  - Wraps non-headless sessions in `dbus-launch --exit-with-session` so `qs-native-go` connects over `DBUS_SESSION_BUS_ADDRESS`.
  - Startup & `EXIT`/`INT`/`TERM`/`HUP` cleanup trap tears down `swaybg`, `quickshell`, `qs-native-go`, `qs-native`, `HyprLauncher`, and runtime sockets.
- **Desktop config (`~/.config/hypr/hyprland.lua`):**
  - i3/SwayFX-style `ALT` keybinds, Catppuccin Mocha gradient borders, `gaps_in = 6`, `gaps_out = 12`, `rounding = 24` (matching `qs-dock`), `shadow.enabled = false`.
  - Static Dual Kawase wallpaper-only blur (`size = 5`, `passes = 2`, `xray = true`, `new_optimizations = true`); `blur = true` (`ignore_alpha = 0.2`) on `qs-bar`/`qs-dock`; `blur = false` on `qs-drawer`/`qs-session`/`qs-backdrop`.
  - `foot.ini` has `blur=yes` under `[colors-dark]` (required because Hyprland advertises `ext-background-effect-v1`).
- **Quickshell & Go daemon (`daz-9/termux-dotfiles`, `termux_reinstall/daemons/qs-native-go`):**
  - Split Quickshell into `wayland.qml` (Sway/SwayFX) and `hyprland.qml` (consolidated 3-`PanelWindow` layout with `HyprlandFocusGrab`, native `Quickshell.Hyprland` IPC, `HYPRLAND` badge, and QML drawer animations disabled so Hyprland animates `qs-drawer` `slide left` and `qs-session` `slide bottom` on GPU). `launch-wayland.sh` auto-selects based on `HYPRLAND_INSTANCE_SIGNATURE`.
  - `qs-native-go` (`internal/wlworkspaces/wlworkspaces.go`) now supports Hyprland `.socket.sock` + `.socket2.sock` natively for workspace/window tracking and dispatch.
  - `quit-wayland.sh` exits Hyprland via `hyprctl dispatch exit`, kills `HyprLauncher`, and force-stops `dev.hyprandroid.bridge`.

## Updates (2026-12-22)
- **Zero-copy `zwp_ahb_buffer_v1` + `set_acquire_fence` live:** PanVK Wayland WSI clients now share zero-copy `AHardwareBuffer` swapchain images with vendor-EGL `hyprland-android-native` using real `mali-mali.timeline` `sync_file` acquire fences (`eglWaitSyncKHR`). Verified with `vkcube --wsi wayland --c 120` (**`5.201 s / 23.1 FPS`**, `+26%` over `wl_shm` `18.3 FPS`). See `~/projects/termux-panvk-wayland/docs/ZWP_AHB_BUFFER_V1.md`.

## Gotchas
- **Initial scale = 2 override:** `CAndroidOutput` attaches `ANDROID-1` at `scale = 2` after config load, and `CMonitorRuleManager` treats re-applying `scale = 1` as a no-op; `hyprland.lua` works around this on `hyprland.start` by nudging `1.25 -> 1` via `hyprctl eval`.
- **`ext-background-effect-v1` + `foot`:** Without `blur=yes` in `~/.config/foot/foot.ini`, `foot` registers an empty blur region and `CWindow::shouldBlur()` returns `false`.
- **Keyring prompts:** Do not set `XDG_CURRENT_DESKTOP=Hyprland` in `hyprland.lua` — it causes browsers/`agy` to query `gnome-keyring-daemon` via `libsecret`.
- **APK signing:** If a CI workflow uses a fresh ephemeral debug keystore, reinstalling requires `pm uninstall dev.hyprandroid.bridge` before `pm install`. Prefer wiring a persistent keystore secret (`ANDROID_DEBUG_KEYSTORE_B64`) so updates can use `pm install -r` in place (see `android-ci-install` skill). Always keep `chmod 444` on `~/.local/hyprland/share/hyprland-android-bridge.apk` (Android 14+ read-only `CLASSPATH`).
- `pkill -f <pattern>` kills your own shell if the pattern is in the command line; use `pgrep -x` / `[x]` trick.
- Screen sleep => `"Timed out waiting for ANativeWindow"`.
