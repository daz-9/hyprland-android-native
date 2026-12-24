package dev.hyprandroid.bridge;

import android.os.ParcelFileDescriptor;

interface IHyprBridgeCallback {
    oneway void setClipboardText(String text);
    oneway void setClipboardData(String mimeType, in ParcelFileDescriptor pfd);
    oneway void finishActivity();
    oneway void openUrl(String url);
    oneway void setTargetRefreshRate(float hz);
    oneway void setKeepScreenOn(boolean keepOn);
    oneway void setPointerCapture(boolean captured);
    oneway void setSoftKeyboardVisible(boolean visible);
}
