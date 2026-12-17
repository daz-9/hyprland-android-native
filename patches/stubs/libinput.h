#pragma once

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

struct libinput_device;
struct libinput_tablet_tool;
struct libinput_config_accel;

enum libinput_config_status {
    LIBINPUT_CONFIG_STATUS_SUCCESS = 0,
    LIBINPUT_CONFIG_STATUS_UNSUPPORTED = 1,
    LIBINPUT_CONFIG_STATUS_INVALID = 2,
};

enum libinput_device_capability {
    LIBINPUT_DEVICE_CAP_KEYBOARD = 0,
    LIBINPUT_DEVICE_CAP_POINTER = 1,
    LIBINPUT_DEVICE_CAP_TOUCH = 2,
    LIBINPUT_DEVICE_CAP_TABLET_TOOL = 3,
    LIBINPUT_DEVICE_CAP_TABLET_PAD = 4,
    LIBINPUT_DEVICE_CAP_GESTURE = 5,
    LIBINPUT_DEVICE_CAP_SWITCH = 6,
};

enum libinput_config_tap_state {
    LIBINPUT_CONFIG_TAP_DISABLED = 0,
    LIBINPUT_CONFIG_TAP_ENABLED = 1,
};

enum libinput_config_tap_button_map {
    LIBINPUT_CONFIG_TAP_MAP_LRM = 0,
    LIBINPUT_CONFIG_TAP_MAP_LMR = 1,
};

enum libinput_config_drag_state {
    LIBINPUT_CONFIG_DRAG_DISABLED = 0,
    LIBINPUT_CONFIG_DRAG_ENABLED = 1,
};

enum libinput_config_drag_lock_state {
    LIBINPUT_CONFIG_DRAG_LOCK_DISABLED = 0,
    LIBINPUT_CONFIG_DRAG_LOCK_ENABLED = 1,
    LIBINPUT_CONFIG_DRAG_LOCK_ENABLED_TIMEOUT = 1,
    LIBINPUT_CONFIG_DRAG_LOCK_ENABLED_STICKY = 2,
};

enum libinput_config_3fg_drag_state {
    LIBINPUT_CONFIG_3FG_DRAG_DISABLED = 0,
    LIBINPUT_CONFIG_3FG_DRAG_ENABLED_3FG = 1,
    LIBINPUT_CONFIG_3FG_DRAG_ENABLED_4FG = 2,
};

enum libinput_config_send_events_mode {
    LIBINPUT_CONFIG_SEND_EVENTS_ENABLED = 0,
    LIBINPUT_CONFIG_SEND_EVENTS_DISABLED = (1 << 0),
    LIBINPUT_CONFIG_SEND_EVENTS_DISABLED_ON_EXTERNAL_MOUSE = (1 << 1),
};

enum libinput_config_accel_profile {
    LIBINPUT_CONFIG_ACCEL_PROFILE_NONE = 0,
    LIBINPUT_CONFIG_ACCEL_PROFILE_FLAT = (1 << 0),
    LIBINPUT_CONFIG_ACCEL_PROFILE_ADAPTIVE = (1 << 1),
    LIBINPUT_CONFIG_ACCEL_PROFILE_CUSTOM = (1 << 2),
};

enum libinput_config_accel_type {
    LIBINPUT_ACCEL_TYPE_FALLBACK = 0,
    LIBINPUT_ACCEL_TYPE_MOTION = 1,
    LIBINPUT_ACCEL_TYPE_SCROLL = 2,
};

enum libinput_config_click_method {
    LIBINPUT_CONFIG_CLICK_METHOD_NONE = 0,
    LIBINPUT_CONFIG_CLICK_METHOD_BUTTON_AREAS = (1 << 0),
    LIBINPUT_CONFIG_CLICK_METHOD_CLICKFINGER = (1 << 1),
};

enum libinput_config_middle_emulation_state {
    LIBINPUT_CONFIG_MIDDLE_EMULATION_DISABLED = 0,
    LIBINPUT_CONFIG_MIDDLE_EMULATION_ENABLED = 1,
};

enum libinput_config_scroll_method {
    LIBINPUT_CONFIG_SCROLL_NO_SCROLL = 0,
    LIBINPUT_CONFIG_SCROLL_2FG = (1 << 0),
    LIBINPUT_CONFIG_SCROLL_EDGE = (1 << 1),
    LIBINPUT_CONFIG_SCROLL_ON_BUTTON_DOWN = (1 << 2),
};

enum libinput_config_scroll_button_lock_state {
    LIBINPUT_CONFIG_SCROLL_BUTTON_LOCK_DISABLED = 0,
    LIBINPUT_CONFIG_SCROLL_BUTTON_LOCK_ENABLED = 1,
};

enum libinput_config_dwt_state {
    LIBINPUT_CONFIG_DWT_DISABLED = 0,
    LIBINPUT_CONFIG_DWT_ENABLED = 1,
};

enum libinput_config_eraser_button_mode {
    LIBINPUT_CONFIG_ERASER_BUTTON_DEFAULT = 0,
    LIBINPUT_CONFIG_ERASER_BUTTON_BUTTON = 1,
};

static inline int libinput_device_has_capability(struct libinput_device* d, enum libinput_device_capability cap) { (void)d; (void)cap; return 0; }
static inline int libinput_device_get_size(struct libinput_device* d, double* w, double* h) { (void)d; if (w) *w = 0; if (h) *h = 0; return -1; }
static inline const char* libinput_device_get_sysname(struct libinput_device* d) { (void)d; return "android"; }

static inline int libinput_device_config_tap_get_finger_count(struct libinput_device* d) { (void)d; return 0; }
static inline enum libinput_config_status libinput_device_config_tap_set_enabled(struct libinput_device* d, enum libinput_config_tap_state e) { (void)d; (void)e; return LIBINPUT_CONFIG_STATUS_SUCCESS; }
static inline enum libinput_config_status libinput_device_config_tap_set_button_map(struct libinput_device* d, enum libinput_config_tap_button_map m) { (void)d; (void)m; return LIBINPUT_CONFIG_STATUS_SUCCESS; }
static inline enum libinput_config_status libinput_device_config_tap_set_drag_enabled(struct libinput_device* d, enum libinput_config_drag_state e) { (void)d; (void)e; return LIBINPUT_CONFIG_STATUS_SUCCESS; }
static inline enum libinput_config_status libinput_device_config_tap_set_drag_lock_enabled(struct libinput_device* d, enum libinput_config_drag_lock_state e) { (void)d; (void)e; return LIBINPUT_CONFIG_STATUS_SUCCESS; }

static inline int libinput_device_config_3fg_drag_get_finger_count(struct libinput_device* d) { (void)d; return 0; }
static inline enum libinput_config_status libinput_device_config_3fg_drag_set_enabled(struct libinput_device* d, enum libinput_config_3fg_drag_state e) { (void)d; (void)e; return LIBINPUT_CONFIG_STATUS_SUCCESS; }

static inline int libinput_device_config_calibration_has_matrix(struct libinput_device* d) { (void)d; return 0; }
static inline enum libinput_config_status libinput_device_config_calibration_set_matrix(struct libinput_device* d, const float m[6]) { (void)d; (void)m; return LIBINPUT_CONFIG_STATUS_SUCCESS; }

static inline uint32_t libinput_device_config_send_events_get_mode(struct libinput_device* d) { (void)d; return LIBINPUT_CONFIG_SEND_EVENTS_ENABLED; }
static inline enum libinput_config_status libinput_device_config_send_events_set_mode(struct libinput_device* d, uint32_t m) { (void)d; (void)m; return LIBINPUT_CONFIG_STATUS_SUCCESS; }

static inline struct libinput_config_accel* libinput_config_accel_create(enum libinput_config_accel_profile p) { (void)p; return NULL; }
static inline void libinput_config_accel_destroy(struct libinput_config_accel* a) { (void)a; }
static inline enum libinput_config_status libinput_config_accel_set_points(struct libinput_config_accel* a, enum libinput_config_accel_type t, double step, size_t n, const double* pts) { (void)a; (void)t; (void)step; (void)n; (void)pts; return LIBINPUT_CONFIG_STATUS_SUCCESS; }
static inline enum libinput_config_status libinput_device_config_accel_apply(struct libinput_device* d, struct libinput_config_accel* a) { (void)d; (void)a; return LIBINPUT_CONFIG_STATUS_SUCCESS; }
static inline enum libinput_config_accel_profile libinput_device_config_accel_get_profile(struct libinput_device* d) { (void)d; return LIBINPUT_CONFIG_ACCEL_PROFILE_FLAT; }
static inline enum libinput_config_accel_profile libinput_device_config_accel_get_default_profile(struct libinput_device* d) { (void)d; return LIBINPUT_CONFIG_ACCEL_PROFILE_FLAT; }
static inline enum libinput_config_status libinput_device_config_accel_set_profile(struct libinput_device* d, enum libinput_config_accel_profile p) { (void)d; (void)p; return LIBINPUT_CONFIG_STATUS_SUCCESS; }
static inline double libinput_device_config_accel_get_speed(struct libinput_device* d) { (void)d; return 0.0; }
static inline double libinput_device_config_accel_get_default_speed(struct libinput_device* d) { (void)d; return 0.0; }
static inline enum libinput_config_status libinput_device_config_accel_set_speed(struct libinput_device* d, double s) { (void)d; (void)s; return LIBINPUT_CONFIG_STATUS_SUCCESS; }

static inline int libinput_device_config_scroll_has_natural_scroll(struct libinput_device* d) { (void)d; return 0; }
static inline enum libinput_config_status libinput_device_config_scroll_set_natural_scroll_enabled(struct libinput_device* d, int e) { (void)d; (void)e; return LIBINPUT_CONFIG_STATUS_SUCCESS; }
static inline enum libinput_config_scroll_method libinput_device_config_scroll_get_default_method(struct libinput_device* d) { (void)d; return LIBINPUT_CONFIG_SCROLL_NO_SCROLL; }
static inline enum libinput_config_status libinput_device_config_scroll_set_method(struct libinput_device* d, enum libinput_config_scroll_method m) { (void)d; (void)m; return LIBINPUT_CONFIG_STATUS_SUCCESS; }
static inline uint32_t libinput_device_config_scroll_get_default_button(struct libinput_device* d) { (void)d; return 0; }
static inline enum libinput_config_status libinput_device_config_scroll_set_button(struct libinput_device* d, uint32_t b) { (void)d; (void)b; return LIBINPUT_CONFIG_STATUS_SUCCESS; }
static inline enum libinput_config_status libinput_device_config_scroll_set_button_lock(struct libinput_device* d, enum libinput_config_scroll_button_lock_state s) { (void)d; (void)s; return LIBINPUT_CONFIG_STATUS_SUCCESS; }

static inline enum libinput_config_status libinput_device_config_left_handed_set(struct libinput_device* d, int lh) { (void)d; (void)lh; return LIBINPUT_CONFIG_STATUS_SUCCESS; }
static inline enum libinput_config_status libinput_device_config_click_set_method(struct libinput_device* d, enum libinput_config_click_method m) { (void)d; (void)m; return LIBINPUT_CONFIG_STATUS_SUCCESS; }
static inline int libinput_device_config_middle_emulation_is_available(struct libinput_device* d) { (void)d; return 0; }
static inline enum libinput_config_status libinput_device_config_middle_emulation_set_enabled(struct libinput_device* d, enum libinput_config_middle_emulation_state e) { (void)d; (void)e; return LIBINPUT_CONFIG_STATUS_SUCCESS; }
static inline int libinput_device_config_dwt_is_available(struct libinput_device* d) { (void)d; return 0; }
static inline enum libinput_config_status libinput_device_config_dwt_set_enabled(struct libinput_device* d, enum libinput_config_dwt_state e) { (void)d; (void)e; return LIBINPUT_CONFIG_STATUS_SUCCESS; }
static inline int libinput_device_config_rotation_is_available(struct libinput_device* d) { (void)d; return 0; }
static inline enum libinput_config_status libinput_device_config_rotation_set_angle(struct libinput_device* d, unsigned int a) { (void)d; (void)a; return LIBINPUT_CONFIG_STATUS_SUCCESS; }

static inline enum libinput_config_status libinput_tablet_tool_config_pressure_range_set(struct libinput_tablet_tool* t, double mn, double mx) { (void)t; (void)mn; (void)mx; return LIBINPUT_CONFIG_STATUS_SUCCESS; }
static inline double libinput_tablet_tool_config_pressure_range_get_default_minimum(struct libinput_tablet_tool* t) { (void)t; return 0.0; }
static inline double libinput_tablet_tool_config_pressure_range_get_default_maximum(struct libinput_tablet_tool* t) { (void)t; return 1.0; }
static inline uint32_t libinput_tablet_tool_config_eraser_button_get_default_button(struct libinput_tablet_tool* t) { (void)t; return 0; }
static inline enum libinput_config_status libinput_tablet_tool_config_eraser_button_set_button(struct libinput_tablet_tool* t, uint32_t b) { (void)t; (void)b; return LIBINPUT_CONFIG_STATUS_SUCCESS; }
static inline enum libinput_config_status libinput_tablet_tool_config_eraser_button_set_mode(struct libinput_tablet_tool* t, enum libinput_config_eraser_button_mode m) { (void)t; (void)m; return LIBINPUT_CONFIG_STATUS_SUCCESS; }

#ifdef __cplusplus
}
#endif
