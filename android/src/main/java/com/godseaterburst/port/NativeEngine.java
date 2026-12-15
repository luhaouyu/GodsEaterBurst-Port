package com.godseaterburst.port;

/**
 * Unified JNI gateway between the Android Black & Red frontend and libgodseaterburst.so.
 */
public final class NativeEngine {
    public static final int NAV_UP = 1;
    public static final int NAV_DOWN = 2;
    public static final int NAV_LEFT = 3;
    public static final int NAV_RIGHT = 4;
    public static final int NAV_CONFIRM = 5;
    public static final int NAV_BACK = 6;
    public static final int NAV_TAB_PREV = 7;
    public static final int NAV_TAB_NEXT = 8;
    public static final int NAV_TOGGLE_MENU = 9;

    // PSP virtual gamepad bitmask matching games/geb/host/jni_bridge.cpp
    public static final int BTN_CROSS    = 1 << 0;
    public static final int BTN_CIRCLE   = 1 << 1;
    public static final int BTN_SQUARE   = 1 << 2;
    public static final int BTN_TRIANGLE = 1 << 3;
    public static final int BTN_SELECT   = 1 << 4;
    public static final int BTN_START    = 1 << 5;
    public static final int BTN_L        = 1 << 6;
    public static final int BTN_R        = 1 << 7;
    public static final int BTN_UP       = 1 << 8;
    public static final int BTN_DOWN     = 1 << 9;
    public static final int BTN_LEFT     = 1 << 10;
    public static final int BTN_RIGHT    = 1 << 11;

    private NativeEngine() {}

    public static native void nativeInitBridge(String projectDir, String internalDir, String customIsoPath);

    public static native void nativeSetTouchState(int buttonsMask, float lx, float ly, float rx, float ry);

    public static native void nativeSetOverlayOpen(boolean open);

    public static native void nativeApplyConfig(
            int renderScale, int aspectMode, int fpsLimit, boolean vsync, boolean frameSkip,
            int anisotropy, int textureFilter, boolean smaa,
            int masterVolume, boolean muted, int audioLatency,
            boolean hapticTouch, boolean gamepadRumble, int consoleLang,
            boolean showFpsHud, boolean verboseLog);

    /** Returns float[4]: { renderFps, frameMs, gpuLoad, speedPct } */
    public static native float[] nativeGetTelemetry();

    public static native String nativeReadLogTail(int maxLines);

    public static native void nativeClearLogs();
}
