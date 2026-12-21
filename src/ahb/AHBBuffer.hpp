#pragma once

struct wl_display;

namespace AHBBuffer {
    void registerGlobal(wl_display* display);
    void drainPendingFences();
}
