package dev.hyprandroid.bridge;

import android.os.ParcelFileDescriptor;
import android.view.Surface;
import dev.hyprandroid.bridge.IHyprBridgeCallback;

interface IHyprSurfaceBridge {
    void onSurfaceCreated(in Surface surface, int width, int height);
    void onSurfaceChanged(in Surface surface, int width, int height);
    void onSurfaceDestroyed();

    oneway void onTouchEvent(int action, int pointerId, float x, float y, long timeMs);
    oneway void onPointerMotion(float x, float y, long timeMs);
    oneway void onPointerButton(int linuxButton, boolean pressed, long timeMs);
    oneway void onPointerScroll(float hScroll, float vScroll, long timeMs);
    oneway void onKeyEvent(int androidKeyCode, int scanCode, boolean pressed, long timeMs);
    oneway void onFocusChanged(boolean focused);

    void registerCallback(IHyprBridgeCallback callback);
    oneway void onClipboardChanged(String text);
    oneway void onClipboardData(String mimeType, in ParcelFileDescriptor pfd);
    oneway void onPointerMotionRelative(float dx, float dy, long timeMs);
    oneway void onStylusEvent(int action, int toolType, float x, float y, float pressure, float tiltX, float tiltY, int buttons, long timeMs);
    oneway void onCommitText(String text);
    oneway void onDeleteSurrounding(int beforeLength, int afterLength);
}
