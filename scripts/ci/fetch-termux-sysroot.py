#!/usr/bin/env python3
"""Download and extract Termux aarch64/all .deb packages into / as a cross-compile sysroot."""

import concurrent.futures
import gzip
import hashlib
import os
import re
import subprocess
import sys
import tempfile
import urllib.request

MIRRORS = [
    "https://packages-cf.termux.dev/apt",
    "https://mirror.bouwhuis.network/termux",
]

REPO_SPECS = [
    ("termux-main", "dists/stable/main/binary-aarch64/Packages"),
    ("termux-x11", "dists/x11/main/binary-aarch64/Packages"),
]

ROOT_PACKAGES = [
    "abseil-cpp",
    "file",
    "gdk-pixbuf",
    "glib",
    "libandroid-glob",
    "libandroid-shmem",
    "libandroid-wordexp",
    "libcairo",
    "libcanberra",
    "libdisplay-info",
    "libdrm",
    "libei",
    "libevdev",
    "libexpat",
    "libffi",
    "libglvnd",
    "libglvnd-dev",
    "libiniparser",
    "libjpeg-turbo",
    "libjxl",
    "libpixman",
    "libpng",
    "librsvg",
    "libuuid",
    "libwayland",
    "libwayland-protocols",
    "libwebp",
    "libx11",
    "libxcb",
    "libxcursor",
    "libxext",
    "libxfixes",
    "libxkbcommon",
    "libxrandr",
    "libxshmfence",
    "libzip",
    "littlecms",
    "lua55",
    "mesa",
    "mesa-dev",
    "pango",
    "pcre2",
    "readline",
    "vulkan-headers",
    "vulkan-loader-generic",
    "xcb-util",
    "xcb-util-cursor",
    "xcb-util-image",
    "xcb-util-keysyms",
    "xcb-util-renderutil",
    "xcb-util-wm",
    "xcb-util-xrm",
    "zlib",
    "zstd",
]

SKIP_PACKAGES = {
    "bash",
    "busybox",
    "coreutils",
    "dash",
    "debianutils",
    "diffutils",
    "findutils",
    "gawk",
    "grep",
    "gzip",
    "ncurses",
    "python",
    "perl",
    "sed",
    "tar",
    "termux-tools",
    "xkeyboard-config",
}


def fetch_bytes(rel_path: str) -> bytes:
    last_err: Exception | None = None
    for base in MIRRORS:
        url = f"{base}/{rel_path}"
        req = urllib.request.Request(url, headers={"User-Agent": "hyprland-android-native-ci/1.0"})
        try:
            with urllib.request.urlopen(req, timeout=45) as resp:
                return resp.read()
        except Exception as e:
            last_err = e
    raise RuntimeError(f"Failed to fetch {rel_path}: {last_err}")


def parse_packages(text: str, repo_name: str, index: dict[str, dict[str, str]]) -> None:
    cur: dict[str, str] = {}
    for line in text.splitlines():
        if not line.strip():
            if "Package" in cur and "Filename" in cur:
                cur["_repo"] = repo_name
                index[cur["Package"]] = cur
            cur = {}
            continue
        if line[0].isspace():
            continue
        if ":" in line:
            k, v = line.split(":", 1)
            cur[k.strip()] = v.strip()
    if "Package" in cur and "Filename" in cur:
        cur["_repo"] = repo_name
        index[cur["Package"]] = cur


def parse_depends(dep_str: str) -> list[str]:
    result: list[str] = []
    if not dep_str:
        return result
    for group in dep_str.split(","):
        first_alt = group.split("|")[0].strip()
        pkg = re.sub(r"\s*\(.*\)", "", first_alt).strip()
        if pkg:
            result.append(pkg)
    return result


def main() -> int:
    extract_root = sys.argv[1] if len(sys.argv) > 1 else "/"
    index: dict[str, dict[str, str]] = {}

    for repo_name, pkg_path in REPO_SPECS:
        print(f"Fetching index: {repo_name}/{pkg_path}")
        try:
            raw = fetch_bytes(f"{repo_name}/{pkg_path}.gz")
            text = gzip.decompress(raw).decode("utf-8", errors="replace")
        except Exception:
            raw = fetch_bytes(f"{repo_name}/{pkg_path}")
            text = raw.decode("utf-8", errors="replace")
        parse_packages(text, repo_name, index)

    selected: list[str] = []
    seen: set[str] = set()
    queue = list(ROOT_PACKAGES)
    while queue:
        pkg = queue.pop(0)
        if pkg in seen or pkg in SKIP_PACKAGES:
            continue
        if pkg not in index:
            print(f"  [warn] package not found in index: {pkg}")
            continue
        seen.add(pkg)
        selected.append(pkg)
        for dep in parse_depends(index[pkg].get("Depends", "")):
            if dep not in seen and dep not in SKIP_PACKAGES:
                queue.append(dep)

    print(f"Downloading & extracting {len(selected)} Termux packages into {extract_root} ...")
    with tempfile.TemporaryDirectory() as tmpdir:
        def download_one(pkg: str) -> str:
            meta = index[pkg]
            rel = f"{meta['_repo']}/{meta['Filename']}"
            data = fetch_bytes(rel)
            expected_sha = meta.get("SHA256")
            if expected_sha:
                actual_sha = hashlib.sha256(data).hexdigest()
                if actual_sha != expected_sha:
                    raise RuntimeError(f"SHA256 mismatch for {pkg}: {actual_sha} != {expected_sha}")
            out_path = os.path.join(tmpdir, f"{pkg}.deb")
            with open(out_path, "wb") as f:
                f.write(data)
            return out_path

        with concurrent.futures.ThreadPoolExecutor(max_workers=12) as pool:
            deb_paths = list(pool.map(download_one, selected))

        for deb in deb_paths:
            subprocess.run(["dpkg-deb", "-x", deb, extract_root], check=True)

    print(f"Extracted {len(deb_paths)} packages successfully.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
