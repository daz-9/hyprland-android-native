package dev.hyprandroid.bridge;

import android.content.ComponentName;
import android.content.Intent;
import android.os.Build;
import android.os.Bundle;
import android.os.IBinder;
import android.os.Looper;
import android.os.ParcelFileDescriptor;
import android.os.RemoteException;
import android.view.Surface;

import java.lang.reflect.Method;

/**
 * Entry point invoked via Android's /system/bin/app_process from Termux.
 *
 * Usage:
 *   CLASSPATH=/path/to/hypr-bridge.apk /system/bin/app_process / \
 *       dev.hyprandroid.bridge.HyprLauncher /path/to/libhypr_android_bridge.so /path/to/Hyprland [args...]
 *
 * This process hosts the Binder stub (IHyprSurfaceBridge), launches HyprBridgeActivity
 * with the IBinder attached in the Intent Bundle, converts the received Surface into an
 * ANativeWindow* via JNI (ANativeWindow_fromSurface), and executes Hyprland in-process
 * (or passes the bridge handle to Aquamarine's CAndroidBackend).
 */
public final class HyprLauncher {

    private static volatile IHyprBridgeCallback sCallback;

    private static native void nativeOnSurfaceCreated(Surface surface, int width, int height);
    private static native void nativeOnSurfaceChanged(Surface surface, int width, int height);
    private static native void nativeOnSurfaceDestroyed();
    private static native void nativeOnTouchEvent(int action, int pointerId, float x, float y, long timeMs);
    private static native void nativeOnPointerMotion(float x, float y, long timeMs);
    private static native void nativeOnPointerButton(int linuxButton, boolean pressed, long timeMs);
    private static native void nativeOnPointerScroll(float hScroll, float vScroll, long timeMs);
    private static native void nativeOnKeyEvent(int androidKeyCode, int scanCode, boolean pressed, long timeMs);
    private static native void nativeOnFocusChanged(boolean focused);
    private static native void nativeOnClipboardChanged(String text);
    private static native void nativeOnClipboardData(String mimeType, int fd);
    private static native void nativeOnPointerMotionRelative(float dx, float dy, long timeMs);
    private static native void nativeOnStylusEvent(int action, int toolType, float x, float y, float pressure, float tiltX, float tiltY, int buttons, long timeMs);
    private static native void nativeOnCommitText(String text);
    private static native void nativeOnDeleteSurrounding(int beforeLength, int afterLength);
    private static native int nativeRunCompositor(String hyprlandLibOrBin, String[] args);

    /** Called from native code (via JNI) to push Wayland clipboard text to Android. */
    public static void setAndroidClipboard(String text) {
        IHyprBridgeCallback cb = sCallback;
        if (cb == null || text == null) {
            return;
        }
        try {
            cb.setClipboardText(text);
        } catch (RemoteException ignored) {
        }
    }

    /** Called from native code (via JNI) to cleanly close HyprBridgeActivity. */
    public static void finishActivity() {
        IHyprBridgeCallback cb = sCallback;
        if (cb == null) {
            return;
        }
        try {
            cb.finishActivity();
        } catch (RemoteException ignored) {
        }
    }

    /** Called from native code (via JNI) to open a URL in Android's default browser. */
    public static void openUrl(String url) {
        IHyprBridgeCallback cb = sCallback;
        if (cb == null || url == null || url.isEmpty()) {
            return;
        }
        try {
            cb.openUrl(url);
        } catch (RemoteException ignored) {
        }
    }

    /** Called from native code (via JNI) to dynamically update the Surface refresh rate. */
    public static void setTargetRefreshRate(float hz) {
        IHyprBridgeCallback cb = sCallback;
        if (cb == null) {
            return;
        }
        try {
            cb.setTargetRefreshRate(hz);
        } catch (RemoteException ignored) {
        }
    }

    /** Called from native code (via JNI) to toggle FLAG_KEEP_SCREEN_ON. */
    public static void setKeepScreenOn(boolean keepOn) {
        IHyprBridgeCallback cb = sCallback;
        if (cb == null) {
            return;
        }
        try {
            cb.setKeepScreenOn(keepOn);
        } catch (RemoteException ignored) {
        }
    }

    /** Called from native code (via JNI) to toggle relative pointer capture (API 26+). */
    public static void setPointerCapture(boolean captured) {
        IHyprBridgeCallback cb = sCallback;
        if (cb == null) {
            return;
        }
        try {
            cb.setPointerCapture(captured);
        } catch (RemoteException ignored) {
        }
    }

    /** Called from native code (via JNI) to show or hide Android's soft keyboard. */
    public static void setSoftKeyboardVisible(boolean visible) {
        IHyprBridgeCallback cb = sCallback;
        if (cb == null) {
            return;
        }
        try {
            cb.setSoftKeyboardVisible(visible);
        } catch (RemoteException ignored) {
        }
    }

    /** Called from native code (via JNI) to send rich clipboard bytes via ParcelFileDescriptor. */
    public static void setAndroidClipboardData(String mimeType, int fd) {
        IHyprBridgeCallback cb = sCallback;
        if (cb == null || mimeType == null || fd < 0) {
            return;
        }
        try (ParcelFileDescriptor pfd = ParcelFileDescriptor.adoptFd(fd)) {
            cb.setClipboardData(mimeType, pfd);
        } catch (Exception ignored) {
        }
    }

    public static void main(String[] args) {
        if (args.length < 2) {
            System.err.println("Usage: HyprLauncher <libhypr_android_bridge.so> <libhyprland_entry.so|Hyprland> [args...]");
            System.exit(1);
        }

        final String bridgeLibPath = args[0];
        final String targetPath = args[1];
        final String[] hyprArgs = new String[args.length - 1];
        System.arraycopy(args, 1, hyprArgs, 0, hyprArgs.length);

        System.load(bridgeLibPath);

        if (Looper.getMainLooper() == null) {
            Looper.prepareMainLooper();
        }

        final IHyprSurfaceBridge.Stub stub = new IHyprSurfaceBridge.Stub() {
            @Override
            public void onSurfaceCreated(Surface surface, int width, int height) {
                nativeOnSurfaceCreated(surface, width, height);
            }

            @Override
            public void onSurfaceChanged(Surface surface, int width, int height) {
                nativeOnSurfaceChanged(surface, width, height);
            }

            @Override
            public void onSurfaceDestroyed() {
                nativeOnSurfaceDestroyed();
            }

            @Override
            public void onTouchEvent(int action, int pointerId, float x, float y, long timeMs) {
                nativeOnTouchEvent(action, pointerId, x, y, timeMs);
            }

            @Override
            public void onPointerMotion(float x, float y, long timeMs) {
                nativeOnPointerMotion(x, y, timeMs);
            }

            @Override
            public void onPointerButton(int linuxButton, boolean pressed, long timeMs) {
                nativeOnPointerButton(linuxButton, pressed, timeMs);
            }

            @Override
            public void onPointerScroll(float hScroll, float vScroll, long timeMs) {
                nativeOnPointerScroll(hScroll, vScroll, timeMs);
            }

            @Override
            public void onKeyEvent(int androidKeyCode, int scanCode, boolean pressed, long timeMs) {
                nativeOnKeyEvent(androidKeyCode, scanCode, pressed, timeMs);
            }

            @Override
            public void onFocusChanged(boolean focused) {
                nativeOnFocusChanged(focused);
            }

            @Override
            public void registerCallback(IHyprBridgeCallback callback) {
                sCallback = callback;
            }

            @Override
            public void onClipboardChanged(String text) {
                nativeOnClipboardChanged(text);
            }

            @Override
            public void onClipboardData(String mimeType, ParcelFileDescriptor pfd) {
                if (mimeType == null || pfd == null) {
                    return;
                }
                nativeOnClipboardData(mimeType, pfd.detachFd());
            }

            @Override
            public void onPointerMotionRelative(float dx, float dy, long timeMs) {
                nativeOnPointerMotionRelative(dx, dy, timeMs);
            }

            @Override
            public void onStylusEvent(int action, int toolType, float x, float y, float pressure, float tiltX, float tiltY, int buttons, long timeMs) {
                nativeOnStylusEvent(action, toolType, x, y, pressure, tiltX, tiltY, buttons, timeMs);
            }

            @Override
            public void onCommitText(String text) {
                nativeOnCommitText(text);
            }

            @Override
            public void onDeleteSurrounding(int beforeLength, int afterLength) {
                nativeOnDeleteSurrounding(beforeLength, afterLength);
            }
        };

        try {
            if (System.getenv("HYPR_ANDROID_HEADLESS") == null)
                launchBridgeActivity(stub);
        } catch (Throwable t) {
            System.err.println("[HyprLauncher] Failed to launch HyprBridgeActivity: " + t);
            t.printStackTrace();
            System.exit(2);
        }

        Thread compositorThread = new Thread(() -> {
            int rc = nativeRunCompositor(targetPath, hyprArgs);
            finishActivity();
            System.exit(rc);
        }, "Hyprland-Main");
        compositorThread.start();

        Looper.loop();
    }

    private static void launchBridgeActivity(IBinder binder) throws Exception {
        Intent intent = new Intent();
        intent.setComponent(new ComponentName(
                "dev.hyprandroid.bridge",
                "dev.hyprandroid.bridge.HyprBridgeActivity"
        ));
        intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_SINGLE_TOP);

        Bundle bundle = new Bundle();
        bundle.putBinder(HyprBridgeActivity.EXTRA_BRIDGE_BINDER, binder);
        intent.putExtra(HyprBridgeActivity.EXTRA_BRIDGE_BUNDLE, bundle);

        float targetHz = 90f;
        String hzEnv = System.getenv("HYPR_ANDROID_HZ");
        if (hzEnv != null && !hzEnv.isEmpty()) {
            try {
                float parsed = Float.parseFloat(hzEnv.trim());
                if (parsed >= 30f && parsed <= 240f) {
                    targetHz = parsed;
                }
            } catch (NumberFormatException ignored) {
            }
        }
        intent.putExtra(HyprBridgeActivity.EXTRA_TARGET_HZ, targetHz);

        Class<?> serviceManager = Class.forName("android.os.ServiceManager");
        Method getService = serviceManager.getMethod("getService", String.class);
        IBinder amBinder = (IBinder) getService.invoke(null, "activity");

        Class<?> iAmStub = Class.forName("android.app.IActivityManager$Stub");
        Object am = iAmStub.getMethod("asInterface", IBinder.class).invoke(null, amBinder);

        // Invoke startActivityAsUser(null, "com.termux", null, intent, null, null, null, 0, 0, null, null, 0)
        // Fall back across Android API signatures cleanly via reflection.
        for (Method m : am.getClass().getMethods()) {
            if (!m.getName().equals("startActivityAsUser")) continue;
            Class<?>[] p = m.getParameterTypes();
            if (p.length == 12 && p[1] == String.class && p[2] == String.class) {
                m.invoke(am, null, "com.termux", null, intent, null, null, null, 0, 0, null, null, 0);
                return;
            }
            if (p.length == 11 && p[1] == String.class && p[2] == Intent.class) {
                m.invoke(am, null, "com.termux", intent, null, null, null, 0, 0, null, null, 0);
                return;
            }
        }
        throw new IllegalStateException("No matching IActivityManager.startActivityAsUser overload on SDK " + Build.VERSION.SDK_INT);
    }
}
