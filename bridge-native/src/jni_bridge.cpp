#include "hypr_android_bridge.h"

#include <jni.h>
#include <android/native_window_jni.h>
#include <dlfcn.h>
#include <unistd.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {
JavaVM*   g_jvm                       = nullptr;
jclass    g_launcherClass             = nullptr;
jmethodID g_setClipboardMethod        = nullptr;
jmethodID g_setClipboardDataMethod    = nullptr;
jmethodID g_finishActivityMethod      = nullptr;
jmethodID g_openUrlMethod             = nullptr;
jmethodID g_setRefreshRateMethod      = nullptr;
jmethodID g_setKeepScreenOnMethod     = nullptr;
jmethodID g_setPointerCaptureMethod   = nullptr;
jmethodID g_setSoftKeyboardMethod     = nullptr;

struct ScopedJniEnv {
    JNIEnv* env      = nullptr;
    bool    attached = false;
    ScopedJniEnv() {
        if (!g_jvm) return;
        jint status = g_jvm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6);
        if (status == JNI_EDETACHED) {
            if (g_jvm->AttachCurrentThread(&env, nullptr) == JNI_OK && env)
                attached = true;
            else
                env = nullptr;
        } else if (status != JNI_OK) {
            env = nullptr;
        }
    }
    ~ScopedJniEnv() {
        if (attached && g_jvm)
            g_jvm->DetachCurrentThread();
    }
};
} // namespace

extern "C" {

JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void*) {
    g_jvm = vm;
    JNIEnv* env = nullptr;
    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK || !env)
        return JNI_VERSION_1_6;

    jclass localCls = env->FindClass("dev/hyprandroid/bridge/HyprLauncher");
    if (localCls) {
        g_launcherClass = static_cast<jclass>(env->NewGlobalRef(localCls));
        g_setClipboardMethod = env->GetStaticMethodID(
            g_launcherClass, "setAndroidClipboard", "(Ljava/lang/String;)V");
        g_setClipboardDataMethod = env->GetStaticMethodID(
            g_launcherClass, "setAndroidClipboardData", "(Ljava/lang/String;I)V");
        g_finishActivityMethod = env->GetStaticMethodID(
            g_launcherClass, "finishActivity", "()V");
        g_openUrlMethod = env->GetStaticMethodID(
            g_launcherClass, "openUrl", "(Ljava/lang/String;)V");
        g_setRefreshRateMethod = env->GetStaticMethodID(
            g_launcherClass, "setTargetRefreshRate", "(F)V");
        g_setKeepScreenOnMethod = env->GetStaticMethodID(
            g_launcherClass, "setKeepScreenOn", "(Z)V");
        g_setPointerCaptureMethod = env->GetStaticMethodID(
            g_launcherClass, "setPointerCapture", "(Z)V");
        g_setSoftKeyboardMethod = env->GetStaticMethodID(
            g_launcherClass, "setSoftKeyboardVisible", "(Z)V");
        env->DeleteLocalRef(localCls);
    }
    return JNI_VERSION_1_6;
}

void hypr_bridge_set_android_clipboard(const char* text) {
    if (!text || !g_launcherClass || !g_setClipboardMethod)
        return;
    ScopedJniEnv jni;
    if (!jni.env)
        return;
    jstring jText = jni.env->NewStringUTF(text);
    if (jText) {
        jni.env->CallStaticVoidMethod(g_launcherClass, g_setClipboardMethod, jText);
        jni.env->DeleteLocalRef(jText);
    }
}

void hypr_bridge_finish_activity(void) {
    if (!g_launcherClass || !g_finishActivityMethod)
        return;
    ScopedJniEnv jni;
    if (jni.env)
        jni.env->CallStaticVoidMethod(g_launcherClass, g_finishActivityMethod);
}

void hypr_bridge_open_url(const char* url) {
    if (!url || !*url || !g_launcherClass || !g_openUrlMethod)
        return;
    ScopedJniEnv jni;
    if (!jni.env)
        return;
    jstring jUrl = jni.env->NewStringUTF(url);
    if (jUrl) {
        jni.env->CallStaticVoidMethod(g_launcherClass, g_openUrlMethod, jUrl);
        jni.env->DeleteLocalRef(jUrl);
    }
}

void hypr_bridge_set_target_refresh_rate(float hz) {
    if (!g_launcherClass || !g_setRefreshRateMethod)
        return;
    ScopedJniEnv jni;
    if (jni.env)
        jni.env->CallStaticVoidMethod(g_launcherClass, g_setRefreshRateMethod, static_cast<jfloat>(hz));
}

void hypr_bridge_set_keep_screen_on(bool keep_on) {
    if (!g_launcherClass || !g_setKeepScreenOnMethod)
        return;
    ScopedJniEnv jni;
    if (jni.env)
        jni.env->CallStaticVoidMethod(g_launcherClass, g_setKeepScreenOnMethod, static_cast<jboolean>(keep_on ? JNI_TRUE : JNI_FALSE));
}

void hypr_bridge_set_pointer_capture(bool captured) {
    if (!g_launcherClass || !g_setPointerCaptureMethod)
        return;
    ScopedJniEnv jni;
    if (jni.env)
        jni.env->CallStaticVoidMethod(g_launcherClass, g_setPointerCaptureMethod, static_cast<jboolean>(captured ? JNI_TRUE : JNI_FALSE));
}

void hypr_bridge_set_soft_keyboard_visible(bool visible) {
    if (!g_launcherClass || !g_setSoftKeyboardMethod)
        return;
    ScopedJniEnv jni;
    if (jni.env)
        jni.env->CallStaticVoidMethod(g_launcherClass, g_setSoftKeyboardMethod, static_cast<jboolean>(visible ? JNI_TRUE : JNI_FALSE));
}

void hypr_bridge_set_android_clipboard_data(const char* mime_type, int fd) {
    if (!mime_type || fd < 0 || !g_launcherClass || !g_setClipboardDataMethod) {
        if (fd >= 0)
            close(fd);
        return;
    }
    ScopedJniEnv jni;
    if (!jni.env) {
        close(fd);
        return;
    }
    jstring jMime = jni.env->NewStringUTF(mime_type);
    if (jMime) {
        jni.env->CallStaticVoidMethod(g_launcherClass, g_setClipboardDataMethod, jMime, static_cast<jint>(fd));
        jni.env->DeleteLocalRef(jMime);
    } else {
        close(fd);
    }
}

JNIEXPORT void JNICALL
Java_dev_hyprandroid_bridge_HyprLauncher_nativeOnSurfaceCreated(
    JNIEnv* env, jclass, jobject surface, jint width, jint height) {
    if (!surface)
        return;
    ANativeWindow* win = ANativeWindow_fromSurface(env, surface);
    if (!win) {
        fprintf(stderr, "[hypr-bridge] ANativeWindow_fromSurface returned NULL\n");
        return;
    }
    hypr_bridge_push_surface(win, width, height, false);
    // push_surface acquired its own reference
    ANativeWindow_release(win);
}

JNIEXPORT void JNICALL
Java_dev_hyprandroid_bridge_HyprLauncher_nativeOnSurfaceChanged(
    JNIEnv* env, jclass, jobject surface, jint width, jint height) {
    if (!surface)
        return;
    ANativeWindow* win = ANativeWindow_fromSurface(env, surface);
    if (!win)
        return;
    hypr_bridge_push_surface(win, width, height, true);
    ANativeWindow_release(win);
}

JNIEXPORT void JNICALL
Java_dev_hyprandroid_bridge_HyprLauncher_nativeOnSurfaceDestroyed(JNIEnv*, jclass) {
    hypr_bridge_push_surface_destroyed();
}

JNIEXPORT void JNICALL
Java_dev_hyprandroid_bridge_HyprLauncher_nativeOnTouchEvent(
    JNIEnv*, jclass, jint action, jint pointerId, jfloat x, jfloat y, jlong timeMs) {
    hypr_bridge_event_t ev{};
    ev.type                 = HYPR_BRIDGE_EV_TOUCH;
    ev.time_ms              = static_cast<uint32_t>(timeMs);
    ev.data.touch.action    = action;
    ev.data.touch.pointer_id = pointerId;
    ev.data.touch.x         = x;
    ev.data.touch.y         = y;
    hypr_bridge_push_event(&ev);
}

JNIEXPORT void JNICALL
Java_dev_hyprandroid_bridge_HyprLauncher_nativeOnPointerMotion(
    JNIEnv*, jclass, jfloat x, jfloat y, jlong timeMs) {
    hypr_bridge_event_t ev{};
    ev.type          = HYPR_BRIDGE_EV_POINTER_MOTION;
    ev.time_ms       = static_cast<uint32_t>(timeMs);
    ev.data.motion.x = x;
    ev.data.motion.y = y;
    hypr_bridge_push_event(&ev);
}

JNIEXPORT void JNICALL
Java_dev_hyprandroid_bridge_HyprLauncher_nativeOnPointerButton(
    JNIEnv*, jclass, jint linuxButton, jboolean pressed, jlong timeMs) {
    hypr_bridge_event_t ev{};
    ev.type                     = HYPR_BRIDGE_EV_POINTER_BUTTON;
    ev.time_ms                  = static_cast<uint32_t>(timeMs);
    ev.data.button.linux_button = static_cast<uint32_t>(linuxButton);
    ev.data.button.pressed      = (pressed == JNI_TRUE);
    hypr_bridge_push_event(&ev);
}

JNIEXPORT void JNICALL
Java_dev_hyprandroid_bridge_HyprLauncher_nativeOnPointerScroll(
    JNIEnv*, jclass, jfloat hScroll, jfloat vScroll, jlong timeMs) {
    hypr_bridge_event_t ev{};
    ev.type                 = HYPR_BRIDGE_EV_POINTER_SCROLL;
    ev.time_ms              = static_cast<uint32_t>(timeMs);
    ev.data.scroll.h_scroll = hScroll;
    ev.data.scroll.v_scroll = vScroll;
    hypr_bridge_push_event(&ev);
}

JNIEXPORT void JNICALL
Java_dev_hyprandroid_bridge_HyprLauncher_nativeOnKeyEvent(
    JNIEnv*, jclass, jint androidKeyCode, jint scanCode, jboolean pressed, jlong timeMs) {
    uint32_t evdev = hypr_bridge_android_key_to_evdev(androidKeyCode, scanCode);
    if (evdev == 0)
        return;
    hypr_bridge_event_t ev{};
    ev.type                   = HYPR_BRIDGE_EV_KEY;
    ev.time_ms                = static_cast<uint32_t>(timeMs);
    ev.data.key.evdev_keycode = evdev;
    ev.data.key.pressed       = (pressed == JNI_TRUE);
    hypr_bridge_push_event(&ev);
}

JNIEXPORT void JNICALL
Java_dev_hyprandroid_bridge_HyprLauncher_nativeOnFocusChanged(
    JNIEnv*, jclass, jboolean focused) {
    hypr_bridge_event_t ev{};
    ev.type               = HYPR_BRIDGE_EV_FOCUS;
    ev.data.focus.focused = (focused == JNI_TRUE);
    hypr_bridge_push_event(&ev);
}

JNIEXPORT void JNICALL
Java_dev_hyprandroid_bridge_HyprLauncher_nativeOnClipboardChanged(
    JNIEnv* env, jclass, jstring jText) {
    if (!jText)
        return;
    const char* cStr = env->GetStringUTFChars(jText, nullptr);
    if (!cStr)
        return;
    hypr_bridge_push_clipboard(cStr);
    env->ReleaseStringUTFChars(jText, cStr);
}

JNIEXPORT void JNICALL
Java_dev_hyprandroid_bridge_HyprLauncher_nativeOnClipboardData(
    JNIEnv*, jclass, jstring, jint fd) {
    // Rich fd detached by Java; close until Wayland image clipboard sink is attached.
    if (fd >= 0)
        close(fd);
}

JNIEXPORT void JNICALL
Java_dev_hyprandroid_bridge_HyprLauncher_nativeOnPointerMotionRelative(
    JNIEnv*, jclass, jfloat dx, jfloat dy, jlong timeMs) {
    hypr_bridge_event_t ev{};
    ev.type              = HYPR_BRIDGE_EV_POINTER_MOTION_REL;
    ev.time_ms           = static_cast<uint32_t>(timeMs);
    ev.data.rel_motion.dx = dx;
    ev.data.rel_motion.dy = dy;
    hypr_bridge_push_event(&ev);
}

JNIEXPORT void JNICALL
Java_dev_hyprandroid_bridge_HyprLauncher_nativeOnStylusEvent(
    JNIEnv*, jclass, jint action, jint toolType, jfloat x, jfloat y, jfloat pressure, jfloat tiltX, jfloat tiltY, jint buttons, jlong timeMs) {
    hypr_bridge_event_t ev{};
    ev.type                   = HYPR_BRIDGE_EV_STYLUS;
    ev.time_ms                = static_cast<uint32_t>(timeMs);
    ev.data.stylus.action     = action;
    ev.data.stylus.tool_type  = toolType;
    ev.data.stylus.x          = x;
    ev.data.stylus.y          = y;
    ev.data.stylus.pressure   = pressure;
    ev.data.stylus.tilt_x     = tiltX;
    ev.data.stylus.tilt_y     = tiltY;
    ev.data.stylus.buttons    = static_cast<uint32_t>(buttons);
    hypr_bridge_push_event(&ev);
}

JNIEXPORT void JNICALL
Java_dev_hyprandroid_bridge_HyprLauncher_nativeOnCommitText(
    JNIEnv* env, jclass, jstring jText) {
    if (!jText)
        return;
    const char* cStr = env->GetStringUTFChars(jText, nullptr);
    if (!cStr)
        return;
    fprintf(stderr, "[hypr-bridge] IME commitText (%zu bytes)\n", strlen(cStr));
    env->ReleaseStringUTFChars(jText, cStr);
}

JNIEXPORT void JNICALL
Java_dev_hyprandroid_bridge_HyprLauncher_nativeOnDeleteSurrounding(
    JNIEnv*, jclass, jint beforeLength, jint afterLength) {
    hypr_bridge_event_t ev{};
    ev.type                         = HYPR_BRIDGE_EV_IME_DELETE;
    ev.data.ime_delete.before_length = beforeLength;
    ev.data.ime_delete.after_length  = afterLength;
    hypr_bridge_push_event(&ev);
}

JNIEXPORT jint JNICALL
Java_dev_hyprandroid_bridge_HyprLauncher_nativeRunCompositor(
    JNIEnv* env, jclass, jstring jTargetPath, jobjectArray jArgs) {
    hypr_bridge_start_clipboard_server();
    const char* targetPath = env->GetStringUTFChars(jTargetPath, nullptr);
    if (!targetPath)
        return 1;

    std::string target(targetPath);
    env->ReleaseStringUTFChars(jTargetPath, targetPath);

    std::vector<std::string> argStrings;
    jsize                    argc = jArgs ? env->GetArrayLength(jArgs) : 0;
    argStrings.reserve(argc);
    for (jsize i = 0; i < argc; ++i) {
        auto jStr = static_cast<jstring>(env->GetObjectArrayElement(jArgs, i));
        const char* cStr = jStr ? env->GetStringUTFChars(jStr, nullptr) : "";
        argStrings.emplace_back(cStr ? cStr : "");
        if (jStr && cStr)
            env->ReleaseStringUTFChars(jStr, cStr);
        if (jStr)
            env->DeleteLocalRef(jStr);
    }

    std::vector<char*> argv;
    argv.reserve(argStrings.size() + 1);
    for (auto& s : argStrings)
        argv.push_back(s.data());
    argv.push_back(nullptr);

    void* handle = dlopen(target.c_str(), RTLD_NOW | RTLD_GLOBAL);
    if (!handle) {
        fprintf(stderr, "[hypr-bridge] dlopen(%s) failed: %s\n", target.c_str(), dlerror());
        return 2;
    }

    using MainFn = int (*)(int, char**);
    auto entry   = reinterpret_cast<MainFn>(dlsym(handle, "hyprland_android_main"));
    if (!entry)
        entry = reinterpret_cast<MainFn>(dlsym(handle, "main"));

    if (!entry) {
        fprintf(stderr, "[hypr-bridge] Neither hyprland_android_main nor main found in %s\n", target.c_str());
        return 3;
    }

    return entry(static_cast<int>(argStrings.size()), argv.data());
}

} // extern "C"
