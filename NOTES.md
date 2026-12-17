
# Session log — 2026-12-17

## State
- CI run 50134433212 (hyprtoolkit `sed` shader fix) built green; installed on device but **still crashes**:
  `compileShader() failed! GL_COMPILE_STATUS not OK!` (hyprtoolkit OpenGL.cpp:82), thread Hyprland-Main.
- Embedded shaders in installed `libhyprtoolkit.so.0.8.0` have no `GL_ARB_shading_language_include` line.
- All hyprtoolkit shaders (tex300.vert, CM/border/passthru/quad/rgba.frag) **compile OK** on Mali-G68 (GLES 3.2)
  in a standalone pbuffer context via `tools/shader-check` -> failure is context-specific, not shader source.
- Suspects: hyprtoolkit's "borrowed context" ctor (`COpenGLRenderer()` uses eglGetCurrentContext) — no/invalid
  current context on that thread (glCreateShader returns 0 -> status false), or a GLES 3.0 vs 3.2 context difference.

## Added (commit "Add headless mode ... shader-check tool")
- `tools/shader-check.cpp` (built locally to ~/.local/bin/shader-check; not yet in CI tarball).
- `hypr-android --headless`: `HYPR_ANDROID_HEADLESS=1` -> pbuffer output (`attachPbuffer`), HyprLauncher skips
  the Activity. Size via HYPR_ANDROID_WIDTH/HEIGHT. Untested; needs CI artifact from that push.

## Next
1. Download latest CI artifact, run `hypr-android --headless`, reproduce the crash without the screen.
2. Check eglGetCurrentContext() is non-null at hyprtoolkit renderer creation; get real info log
   (gdb python hook in $PREFIX/tmp/g.py printed nothing — verify glGetShaderInfoLog runs with context current).
3. Add shader-check to CI tarball; make scripts/apply-patches.sh fail on rejected hunks.
4. Then: hyprctl checks, input, FPS, Y-flip, cursor.

## Gotchas
- `pkill -f <pattern>` kills your own shell if the pattern is in the command line; use pgrep -x / `[x]` trick.
- `rish -c 'am force-stop ...'` inside Termux may hit Termux's `am`; check output.
- Screen sleep => "Timed out waiting for ANativeWindow".
