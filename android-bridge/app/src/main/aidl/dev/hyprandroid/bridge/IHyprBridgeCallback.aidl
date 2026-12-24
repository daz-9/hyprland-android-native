package dev.hyprandroid.bridge;

interface IHyprBridgeCallback {
    oneway void setClipboardText(String text);
    oneway void finishActivity();
    oneway void openUrl(String url);
    oneway void setTargetRefreshRate(float hz);
    oneway void setKeepScreenOn(boolean keepOn);
    oneway void setPointerCapture(boolean captured);
}
