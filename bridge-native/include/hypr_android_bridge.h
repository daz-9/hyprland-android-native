#pragma once

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ANativeWindow ANativeWindow;

typedef enum {
    HYPR_BRIDGE_EV_NONE = 0,
    HYPR_BRIDGE_EV_SURFACE_CREATED,
    HYPR_BRIDGE_EV_SURFACE_CHANGED,
    HYPR_BRIDGE_EV_SURFACE_DESTROYED,
    HYPR_BRIDGE_EV_TOUCH,
    HYPR_BRIDGE_EV_POINTER_MOTION,
    HYPR_BRIDGE_EV_POINTER_BUTTON,
    HYPR_BRIDGE_EV_POINTER_SCROLL,
    HYPR_BRIDGE_EV_KEY,
    HYPR_BRIDGE_EV_FOCUS,
    HYPR_BRIDGE_EV_POINTER_MOTION_REL,
    HYPR_BRIDGE_EV_STYLUS,
    HYPR_BRIDGE_EV_IME_DELETE,
} hypr_bridge_event_type_t;

typedef enum {
    HYPR_BRIDGE_TOUCH_DOWN = 0,
    HYPR_BRIDGE_TOUCH_UP = 1,
    HYPR_BRIDGE_TOUCH_MOVE = 2,
    HYPR_BRIDGE_TOUCH_CANCEL = 3,
} hypr_bridge_touch_action_t;

typedef struct {
    hypr_bridge_event_type_t type;
    uint32_t                 time_ms;
    union {
        struct {
            int32_t width;
            int32_t height;
        } surface;
        struct {
            int32_t action;
            int32_t pointer_id;
            float   x;
            float   y;
        } touch;
        struct {
            float x;
            float y;
        } motion;
        struct {
            uint32_t linux_button;
            bool     pressed;
        } button;
        struct {
            float h_scroll;
            float v_scroll;
        } scroll;
        struct {
            uint32_t evdev_keycode;
            bool     pressed;
        } key;
        struct {
            bool focused;
        } focus;
        struct {
            float dx;
            float dy;
        } rel_motion;
        struct {
            int32_t  action;
            int32_t  tool_type;
            float    x;
            float    y;
            float    pressure;
            float    tilt_x;
            float    tilt_y;
            uint32_t buttons;
        } stylus;
        struct {
            int32_t before_length;
            int32_t after_length;
        } ime_delete;
    } data;
} hypr_bridge_event_t;

/**
 * Returns the pollable eventfd signaled whenever a new bridge event is queued.
 */
int hypr_bridge_get_event_fd(void);

/**
 * Blocks up to timeout_ms waiting for an ANativeWindow to arrive from HyprBridgeActivity.
 * Returns an acquired ANativeWindow* (caller must release via hypr_bridge_release_window)
 * or NULL on timeout.
 */
ANativeWindow* hypr_bridge_wait_for_window(int timeout_ms, int32_t* out_width, int32_t* out_height);

/**
 * Returns the currently active ANativeWindow* (acquired) or NULL if destroyed.
 */
ANativeWindow* hypr_bridge_acquire_window(int32_t* out_width, int32_t* out_height);

/**
 * Releases an ANativeWindow* previously returned by wait/acquire.
 */
void hypr_bridge_release_window(ANativeWindow* window);

/**
 * Pops the next pending event from the queue without blocking.
 * Returns true if an event was written to out_ev, false if queue is empty.
 */
bool hypr_bridge_poll_event(hypr_bridge_event_t* out_ev);

/**
 * Translates an Android KeyEvent keyCode (or raw scanCode if > 0) to a Linux evdev keycode.
 */
uint32_t hypr_bridge_android_key_to_evdev(int32_t android_keycode, int32_t scan_code);

/**
 * Pushes UTF-8 clipboard text from Wayland to Android via the companion bridge callback.
 */
void hypr_bridge_set_android_clipboard(const char* text);

/**
 * Cleanly closes HyprBridgeActivity (finishAndRemoveTask).
 */
void hypr_bridge_finish_activity(void);

/**
 * Opens a URL in Android's default browser / intent handler.
 */
void hypr_bridge_open_url(const char* url);

/**
 * Dynamically updates the Surface target refresh rate (Hz).
 */
void hypr_bridge_set_target_refresh_rate(float hz);

/**
 * Toggles FLAG_KEEP_SCREEN_ON on HyprBridgeActivity.
 */
void hypr_bridge_set_keep_screen_on(bool keep_on);

/**
 * Toggles relative pointer capture on the bridge SurfaceView (API 26+).
 */
void hypr_bridge_set_pointer_capture(bool captured);

/**
 * Shows or hides Android's soft keyboard (IME) on the bridge SurfaceView.
 */
void hypr_bridge_set_soft_keyboard_visible(bool visible);

/**
 * Sends rich clipboard data (e.g. image/png) from Wayland to Android using an owned fd.
 */
void hypr_bridge_set_android_clipboard_data(const char* mime_type, int fd);

/* Internal producer entrypoints called by JNI */
void hypr_bridge_push_surface(ANativeWindow* window, int32_t width, int32_t height, bool is_change);
void hypr_bridge_push_surface_destroyed(void);
void hypr_bridge_push_event(const hypr_bridge_event_t* ev);
void hypr_bridge_push_clipboard(const char* text);
void hypr_bridge_start_clipboard_server(void);

#ifdef __cplusplus
}
#endif
