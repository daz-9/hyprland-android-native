#!/data/data/com.termux/files/usr/bin/bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
UPSTREAM_DIR="${1:-$HOME/projects/hyprland-termux}"
INSTALL_PREFIX="${INSTALL_PREFIX:-$HOME/.local/hyprland}"
JOBS="${JOBS:-3}"

mkdir -p "$INSTALL_PREFIX/lib" "$INSTALL_PREFIX/include" "$INSTALL_PREFIX/bin"

echo "[1/3] Building libhypr_android_bridge.so..."
cmake -S "$REPO_ROOT/bridge-native" -B "$REPO_ROOT/bridge-native/build" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$INSTALL_PREFIX"
ninja -C "$REPO_ROOT/bridge-native/build" -j"$JOBS"
ninja -C "$REPO_ROOT/bridge-native/build" install

echo "[2/3] Applying patches to $UPSTREAM_DIR..."
bash "$REPO_ROOT/scripts/apply-patches.sh" "$UPSTREAM_DIR"

echo "[3/3] Building Aquamarine & Hyprland into $INSTALL_PREFIX..."
export PKG_CONFIG_PATH="$INSTALL_PREFIX/lib/pkgconfig:${PKG_CONFIG_PATH:-}"
export CMAKE_PREFIX_PATH="$INSTALL_PREFIX:${CMAKE_PREFIX_PATH:-}"
export CXXFLAGS="-I$INSTALL_PREFIX/include ${CXXFLAGS:-}"
export LDFLAGS="-L$INSTALL_PREFIX/lib -Wl,-rpath,$INSTALL_PREFIX/lib:$PREFIX/lib ${LDFLAGS:-}"

cmake -S "$UPSTREAM_DIR/aquamarine" -B "$UPSTREAM_DIR/aquamarine/build-android" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$INSTALL_PREFIX"
ninja -C "$UPSTREAM_DIR/aquamarine/build-android" -j"$JOBS"
ninja -C "$UPSTREAM_DIR/aquamarine/build-android" install

cmake -S "$UPSTREAM_DIR/Hyprland" -B "$UPSTREAM_DIR/Hyprland/build-android" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$INSTALL_PREFIX"
ninja -C "$UPSTREAM_DIR/Hyprland/build-android" -j"$JOBS"
ninja -C "$UPSTREAM_DIR/Hyprland/build-android" install

echo "Build complete! Installed to $INSTALL_PREFIX"
