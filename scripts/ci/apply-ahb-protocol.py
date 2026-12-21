#!/usr/bin/env python3
"""Wire zwp_ahb_buffer_manager_v1 + zero-copy AHB import into Hyprland."""
import sys
from pathlib import Path


def replace_once(path: Path, old: str, new: str, label: str) -> None:
    text = path.read_text()
    count = text.count(old)
    if count != 1:
        raise RuntimeError(f"{path}: anchor '{label}' matched {count} times (expected 1)")
    path.write_text(text.replace(old, new, 1))
    print(f"[+] {path.name}: applied {label}")


def main(hypr_dir: str) -> None:
    root = Path(hypr_dir)

    # 1. CMakeLists.txt: compile AHBBuffer.cpp + zwp-ahb-buffer-v1-protocol.c into hyprland_lib
    replace_once(
        root / "CMakeLists.txt",
        "add_library(hyprland_lib STATIC ${SRCFILES})\n",
        "add_library(hyprland_lib STATIC ${SRCFILES}\n"
        "    src/ahb/AHBBuffer.cpp\n"
        "    src/ahb/zwp-ahb-buffer-v1-protocol.c\n"
        ")\n"
        "target_include_directories(hyprland_lib PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/ahb)\n",
        "add AHBBuffer sources to hyprland_lib",
    )

    # 2. ProtocolManager.cpp: register zwp_ahb_buffer_manager_v1 global
    pm = root / "src/protocols/ProtocolManager.cpp"
    replace_once(
        pm,
        '#include "ProtocolManager.hpp"\n',
        '#include "ProtocolManager.hpp"\n#include "../ahb/AHBBuffer.hpp"\n',
        "include AHBBuffer.hpp",
    )
    replace_once(
        pm,
        '    } else\n        LOG(Log::WARN, "ProtocolManager: Not binding linux-dmabuf and MesaDRM: DMABUF not available");\n',
        '    } else\n        LOG(Log::WARN, "ProtocolManager: Not binding linux-dmabuf and MesaDRM: DMABUF not available");\n\n'
        '    AHBBuffer::registerGlobal(Core::compositor()->m_wlDisplay);\n',
        "register zwp_ahb_buffer_manager_v1",
    )

    # 3. OpenGL.cpp: drain pending PanVK acquire sync_file FDs on GPU in begin()
    gl = root / "src/render/OpenGL.cpp"
    replace_once(
        gl,
        '#include "OpenGL.hpp"\n',
        '#include "OpenGL.hpp"\n#include "../ahb/AHBBuffer.hpp"\n',
        "include AHBBuffer.hpp in OpenGL.cpp",
    )
    replace_once(
        gl,
        "bool CHyprOpenGLImpl::begin(CRenderContext& ctx, PHLMONITOR pMonitor, const CRegion& damage_, SP<IFramebuffer> fb, std::optional<CRegion> finalDamage) {\n",
        "bool CHyprOpenGLImpl::begin(CRenderContext& ctx, PHLMONITOR pMonitor, const CRegion& damage_, SP<IFramebuffer> fb, std::optional<CRegion> finalDamage) {\n"
        "    makeEGLCurrent();\n"
        "    AHBBuffer::drainPendingFences();\n",
        "drain pending AHB sync_file fences in begin()",
    )


if __name__ == "__main__":
    main(sys.argv[1])
