#!/data/data/com.termux/files/usr/bin/bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
UPSTREAM_DIR="${1:-$HOME/projects/hyprland-termux}"

if [[ ! -d "$UPSTREAM_DIR/aquamarine" || ! -d "$UPSTREAM_DIR/Hyprland" ]]; then
    echo "Error: Expected hyprland-termux checkout at $UPSTREAM_DIR" >&2
    exit 1
fi

echo "[1/3] Copying Aquamarine CAndroidBackend sources..."
cp "$REPO_ROOT/patches/aquamarine/include/aquamarine/backend/Android.hpp" \
   "$UPSTREAM_DIR/aquamarine/include/aquamarine/backend/Android.hpp"
cp "$REPO_ROOT/patches/aquamarine/src/backend/Android.cpp" \
   "$UPSTREAM_DIR/aquamarine/src/backend/Android.cpp"

apply_patch() {
    local dir="$1"
    local patch_file="$2"
    if patch -d "$dir" -p1 -R --dry-run -s < "$patch_file" >/dev/null 2>&1; then
        echo "  (already applied: $(basename "$patch_file"))"
    else
        patch -d "$dir" -p1 --forward --batch < "$patch_file"
    fi
}

echo "[2/3] Patching Aquamarine..."
apply_patch "$UPSTREAM_DIR/aquamarine" \
   "$REPO_ROOT/patches/aquamarine/0001-add-android-anativewindow-backend.patch"

echo "[3/3] Patching Hyprland..."
apply_patch "$UPSTREAM_DIR/Hyprland" \
   "$REPO_ROOT/patches/hyprland/0001-android-anativewindow-native-egl.patch"

echo "Patches applied cleanly to $UPSTREAM_DIR."
