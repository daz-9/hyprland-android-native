#!/data/data/com.termux/files/usr/bin/bash
set -euo pipefail

EGL_DIR="$HOME/.local/lib/android-egl"
mkdir -p "$EGL_DIR"

ln -sf /system/lib64/libEGL.so "$EGL_DIR/libEGL.so.1"
ln -sf /system/lib64/libGLESv2.so "$EGL_DIR/libGLESv2.so.2"

echo "Android Native EGL symlinks ready in $EGL_DIR"
ls -la "$EGL_DIR"
