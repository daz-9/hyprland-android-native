# Implementation Notes

## Working Stack
- **Compositor:** Native Hyprland (`v0.57.0`) on Android vendor Mali-G68 EGL (`/system/lib64/lib{EGL,GLESv2}.so`) via `CAndroidBackend` (`AQ_BACKEND_ANDROID`) + `dev.hyprandroid.bridge` companion APK on Galaxy Tab S9 FE+ (`SM-X610`, 2560×1600 @ 90 Hz / 60 Hz selectable, `scale: 1`).
- **Frame pacing:** One-shot `timerfd` armed on demand by `CAndroidOutput::scheduleFrame()`. Live `ANativeWindow` wakes immediately (`1 ns`) so `eglSwapBuffers()` with `eglSwapInterval(1)` paces directly to SurfaceFlinger VSync; headless pbuffer paces to ~60 Hz from `m_uLastCommitNs`. `events.frame.emit()` is gated on `needsFrame` so idle compositing stops.
- **Zero-copy `zwp_ahb_buffer_v1`:** PanVK Wayland WSI clients share `AHardwareBuffer` swapchain images with vendor-EGL `hyprland-android-native` using real `mali-mali.timeline` `sync_file` acquire fences (`eglWaitSyncKHR`). `vkcube --wsi wayland --c 120`: **5.201 s / 23.1 FPS** (+26% over `wl_shm` 18.3 FPS). See `~/projects/termux-panvk-wayland/docs/ZWP_AHB_BUFFER_V1.md`.
- **Companion APK:** `defaultFocusHighlightEnabled` disabled on `surfaceView` and `window.decorView` in `HyprBridgeActivity.kt` to suppress Android's yellow keyboard focus outline.
- **Launcher (`scripts/hypr-android`):** Wraps non-headless sessions in `dbus-launch --exit-with-session` so `qs-native-go` connects over `DBUS_SESSION_BUS_ADDRESS`, and tears down `swaybg`, `quickshell`, `qs-native-go`, `qs-native`, `HyprLauncher`, and runtime sockets on exit.
- **Desktop config (`~/.config/hypr/hyprland.lua`):** `ALT` keybinds, Catppuccin Mocha borders, `gaps_in = 6`, `gaps_out = 12`, `rounding = 24`, `shadow.enabled = false`, static Dual Kawase wallpaper-only blur (`size = 5`, `passes = 2`, `xray = true`), `blur = true` (`ignore_alpha = 0.2`) on `qs-bar`/`qs-dock`, `blur = false` on drawers/backdrop.
- **Quickshell & Go daemon:** `quickshell/hyprland.qml` uses a 3-`PanelWindow` layout with `HyprlandFocusGrab` and native `Quickshell.Hyprland` IPC. `qs-native-go` (`internal/wlworkspaces/wlworkspaces.go`) supports Hyprland `.socket.sock` + `.socket2.sock`. `quit-wayland.sh` exits via `hyprctl dispatch exit`, kills `HyprLauncher`, and force-stops `dev.hyprandroid.bridge`.

## Gotchas
- **Initial scale = 2 override:** `CAndroidOutput` attaches `ANDROID-1` at `scale = 2` after config load, and `CMonitorRuleManager` treats re-applying `scale = 1` as a no-op; `hyprland.lua` nudges `1.25 -> 1` via `hyprctl eval` on `hyprland.start`.
- **`ext-background-effect-v1` + `foot`:** Without `blur=yes` under `[colors-dark]` in `~/.config/foot/foot.ini`, `foot` registers an empty blur region and `CWindow::shouldBlur()` returns `false`.
- **Keyring prompts:** Do not set `XDG_CURRENT_DESKTOP=Hyprland` in `hyprland.lua` — it causes browsers/`agy` to query `gnome-keyring-daemon` via `libsecret`.
- **APK signing:** Keep `ANDROID_DEBUG_KEYSTORE_B64` wired so updates use `pm install -r` in place. Keep `chmod 444` on `~/.local/hyprland/share/hyprland-android-bridge.apk` (Android 14+ read-only `CLASSPATH`).
- **`pkill -f`:** Matches your own shell if the pattern is in the command line; use `pgrep -x` or `[x]` trick.
- **Screen sleep:** Causes `"Timed out waiting for ANativeWindow"`.
