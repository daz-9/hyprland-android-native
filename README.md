# hyprland-android-native

Native **Hyprland (`v0.57.0`)** on Android/Termux using **Android Native EGL (`/system/lib64/lib{EGL,GLESv2}.so`) + direct `ANativeWindow` (`eglCreateWindowSurface` + `eglSwapBuffers`)** via a lightweight Kotlin/AIDL companion bridge.

No `Termux:X11`, no `virgl_test_server_android`, no `ANGLE`, no `glReadPixels`, and no Termux:GUI protobuf/socket frame hop.

## Architecture

```text
Wayland Clients (foot, quickshell, xorg-xwayland, etc.)
   │  wl_shm (Termux Mesa / PanVK / software — LD_LIBRARY_PATH restored before main())
   ▼
Hyprland v0.57.0 (CHyprOpenGLImpl -> FBO 0, Android vendor libEGL/libGLESv2)
   │  Aquamarine CAndroidBackend (AQ_BACKEND_ANDROID)
   │  eglCreateWindowSurface(ANativeWindow*) + eglSwapBuffers() (VSync + BufferQueue fences)
   ▼
libhypr_android_bridge.so (JNI ANativeWindow_fromSurface + eventfd input queue)
   ▲  Android Binder (IHyprSurfaceBridge.aidl)
   │
HyprBridgeActivity (Fullscreen SurfaceView + Touch/Mouse/Keyboard forwarding)
   ▼
Android SurfaceFlinger (Zero-Copy Direct Presentation)
```

## Layout

- `android-bridge/` — Standalone Kotlin + AIDL Android Companion APK (`dev.hyprandroid.bridge`) and `app_process` launcher (`HyprLauncher.java`).
- `bridge-native/` — `libhypr_android_bridge.so` C/JNI bridge (`ANativeWindow_fromSurface`, `eventfd` input queue, Android→evdev keycode mapper).
- `patches/aquamarine/` — `CAndroidBackend`, `CAndroidOutput`, `CAndroidPointer`, `CAndroidKeyboard`, `CAndroidTouch`, plus registration patch for `hyprland-termux/aquamarine`.
- `patches/hyprland/` — Minimal patch for `Hyprland/src/render/OpenGL.cpp` & `src/Compositor.cpp` (`AQ_BACKEND_ANDROID` selection + `LD_LIBRARY_PATH` constructor isolation).
- `scripts/` — Helper scripts (`setup-android-egl.sh`, `apply-patches.sh`, `build-local.sh`, `hypr-android`).
- `.github/workflows/build-bridge-apk.yml` — CI workflow to build `app-debug.apk`.

## Quick Start

1. **Build & install the Companion APK** via GitHub Actions (`.github/workflows/build-bridge-apk.yml`) or Android Studio / Gradle (`cd android-bridge && gradle :app:assembleDebug`).
2. **Create Android Native EGL symlinks:**
   ```bash
   ./scripts/setup-android-egl.sh
   ```
3. **Build `libhypr_android_bridge.so`, `aquamarine`, and `Hyprland`:**
   ```bash
   ./scripts/build-local.sh ~/projects/hyprland-termux
   ```
4. **Launch Hyprland (selectable 90 Hz / 60 Hz via `HyprBridgeActivity` / `hypr-android`):**
   ```bash
   ./scripts/hypr-android
   ```

> **Termux integration:** Prebuilt releases, `hypr-android`, and the companion APK are also installed automatically by [`daz-9/termux_reinstall`](https://github.com/daz-9/termux_reinstall) (`python3 configure.py --hyprland`), paired with `hypr/hyprland.lua` and `quickshell/hyprland.qml` from [`daz-9/termux-dotfiles`](https://github.com/daz-9/termux-dotfiles).

## Testing without taking over the screen

- `shader-check` (`tools/shader-check.cpp`): headless pbuffer GLES context on the vendor EGL; compiles `.vert/.frag`
  files (expanding `#include`) and prints driver logs. `LD_LIBRARY_PATH=/system/lib64 shader-check -I <dir> *.frag`
- `hypr-android --headless`: Hyprland renders into an offscreen pbuffer (`HYPR_ANDROID_WIDTH/HEIGHT`, default 2560x1600);
  no bridge Activity is launched, so `hyprctl`, config reloads and Wayland clients can be tested invisibly.

## Planned Features

- **Native Android ↔ Wayland Clipboard Bridge (Bidirectional AIDL/Binder):**
  Currently, clipboard sync uses a lightweight user-space script (`~/.local/bin/hypr-android-clipboard-sync`) bridging `wl-copy`/`wl-paste` with `termux-clipboard-get`/`termux-clipboard-set` (text-only, polling Android).
  The planned native replacement will eliminate polling and `termux-api` dependency by wiring Android's `ClipboardManager` directly into the companion bridge:
  - **Android → Wayland:** Read `ClipboardManager.primaryClip` in `HyprBridgeActivity.onWindowFocusChanged(true)` (allowed on Android 10+ for focused foreground apps) and forward it via a new `oneway void onClipboardChanged(String text)` (or `byte[]` + MIME type) method in `IHyprSurfaceBridge.aidl` → `HyprLauncher` → JNI → `hypr_android_bridge.h`.
  - **Wayland → Android:** Turn the bridge bidirectional by passing a small callback AIDL from `HyprBridgeActivity` to `HyprLauncher` that invokes `ClipboardManager.setPrimaryClip` on the Activity UI thread, driven by Wayland selection changes with an echo/hash guard to prevent feedback loops.
  - **Optional follow-ups:** Rich MIME / image clipboard support and built-in selection persistence (or pairing with `cliphist` / `wl-clip-persist`).

## License & Attribution

This repository is licensed under the **GNU General Public License v3.0** — see [LICENSE](LICENSE).

- The Android companion bridge (`android-bridge/` / `bridge-native/`) is derived from [`Xtr126/wlroots-android-bridge`](https://github.com/Xtr126/wlroots-android-bridge) (GPL v3); see also [`Xtr126/labwc-android`](https://github.com/Xtr126/labwc-android) for the companion `labwc` Android surface bridge integration.
- CI and local builds consume Termux/Bionic ports of `Hyprland`, `aquamarine`, `hyprutils`, `hyprtoolkit`, `hyprtoolkit-lua`, `hyprwayland-scanner`, and `re2` from [`xlients112/hyprland-termux`](https://github.com/xlients112/hyprland-termux).
- Patches target [`Hyprland`](https://github.com/hyprwm/Hyprland) (BSD 3-Clause, Copyright (c) 2022-2026, vaxerski) and [`aquamarine`](https://github.com/hyprwm/aquamarine) (BSD 3-Clause, Copyright (c) 2024, Hypr Development).
