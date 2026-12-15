package com.godseaterburst.port;

import android.content.Context;
import android.content.SharedPreferences;

/**
 * Persistent user settings model shared between ConsoleOverlayMenu,
 * LiquidGlassPadView, GameActivity, CustomMusicPlayer, and native libgodseaterburst.so.
 */
public final class SettingsStore {
    private static final String PREFS = "godseaterburst_settings";

    public static final int PRESET_LOW_END = 0;   // 1x PSP (480x272), 30fps native, SMAA OFF
    public static final int PRESET_BALANCED = 1;  // 2x PSP (960x544), 30fps native smooth, SMAA OFF
    public static final int PRESET_HIGH_END = 2;  // 3x PSP (1440x816), 30fps native + SMAA ON
    public static final int PRESET_CUSTOM = 3;
    public static final int PRESET_RECORD = 4;    // 2x PSP, 30fps native locked, SMAA OFF

    private static final int CURRENT_PREFS_VERSION = 2;

    // Video & Performance
    public int perfPreset = PRESET_BALANCED;
    public int renderScale = 2;         // 1=1x (272p), 2=2x (544p), 3=3x (816p), 4=4x (1088p)
    public int aspectMode = 1;          // 0=16:9 PSP Native, 1=Widescreen Fill
    public int fpsLimit = 30;           // 30=Native Smooth (recommended), 60/90/120=CPU Frame Interp
    public boolean vsync = false;
    public boolean frameSkip = false;
    public int anisotropy = 4;
    public int postFilter = 0;          // Texture filter: 0=Auto, 1=Linear, 2=Nearest
    public boolean fxaa = false;        // SMAA 1x anti-aliasing

    public static final int STYLE_MINIMALIST = 0;
    public static final int STYLE_IWAK = 1;

    // Controls & Minimalist Overlay
    public int buttonStyle = STYLE_MINIMALIST;
    public int stickMode = 0;           // 0=Stick + D-Pad, 1=Stick Only, 2=D-Pad Only
    public boolean floatingStick = false;
    public int buttonOpacity = 78;      // 30..100%
    public boolean hapticTouch = true;
    public boolean gamepadRumble = false;
    public boolean showBlackWhite = false;     // PSP only has L / R (no L2/R2)
    public boolean showRightStick = true;      // Right Stick -> PSP D-Pad Camera!
    public boolean showButtonHints = true;     // Action labels (Devour, Jump, Slash, Dash)

    // Audio & Custom Music
    public int masterVolume = 100;      // 0..100
    public boolean muted = false;
    public int audioLatency = 1;
    public boolean customMusicEnabled = false;
    public int customMusicVolume = 80;
    public boolean customMusicShuffle = true;

    // System & Logs
    public int consoleLanguage = 1;     // 0=JA, 1=EN, 2=FR, 3=ES, 4=DE, 5=IT
    public boolean showFpsHud = true;
    public boolean verboseLog = false;

    public void applyPreset(int preset) {
        this.perfPreset = preset;
        if (preset == PRESET_LOW_END) {
            renderScale = 1;
            fpsLimit = 30;
            postFilter = 0;
            fxaa = false;
        } else if (preset == PRESET_RECORD) {
            renderScale = 2;
            fpsLimit = 30;
            postFilter = 0;
            fxaa = false;
        } else if (preset == PRESET_BALANCED) {
            renderScale = 2;
            fpsLimit = 30;
            postFilter = 0;
            fxaa = false;
        } else if (preset == PRESET_HIGH_END) {
            renderScale = 3;
            fpsLimit = 30;
            postFilter = 1;
            fxaa = true;
        }
    }

    public static SettingsStore load(Context ctx) {
        SharedPreferences p = ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE);
        SettingsStore s = new SettingsStore();
        s.perfPreset = p.getInt("perfPreset", PRESET_BALANCED);
        s.renderScale = Math.max(1, Math.min(4, p.getInt("renderScale", 2)));
        s.aspectMode = p.getInt("aspectMode", 1);
        s.fpsLimit = p.getInt("fpsLimit", 30);
        int savedVersion = p.getInt("prefsVersion", 1);
        if (savedVersion < CURRENT_PREFS_VERSION) {
            // Migrate old v1 default (60 FPS CPU interpolation) to native 30 FPS smooth pacing.
            s.fpsLimit = 30;
            if (s.renderScale < 2 && s.perfPreset == PRESET_BALANCED) s.renderScale = 2;
            p.edit().putInt("prefsVersion", CURRENT_PREFS_VERSION)
                    .putInt("fpsLimit", s.fpsLimit)
                    .putInt("renderScale", s.renderScale)
                    .apply();
        }
        s.vsync = p.getBoolean("vsync", false);
        s.frameSkip = p.getBoolean("frameSkip", false);
        s.anisotropy = p.getInt("anisotropy", 4);
        s.postFilter = p.getInt("postFilter", 0);
        s.fxaa = p.getBoolean("fxaa", false);

        s.buttonStyle = Math.max(0, Math.min(1, p.getInt("buttonStyle", STYLE_MINIMALIST)));
        s.stickMode = p.getInt("stickMode", 0);
        s.floatingStick = p.getBoolean("floatingStick", false);
        s.buttonOpacity = p.getInt("buttonOpacity", 78);
        s.hapticTouch = p.getBoolean("hapticTouch", true);
        s.gamepadRumble = p.getBoolean("gamepadRumble", false);
        s.showBlackWhite = false;
        s.showRightStick = p.getBoolean("showRightStick", true);
        s.showButtonHints = p.getBoolean("showButtonHints", true);

        s.masterVolume = p.getInt("masterVolume", 100);
        s.muted = p.getBoolean("muted", false);
        s.audioLatency = p.getInt("audioLatency", 1);
        s.customMusicEnabled = p.getBoolean("customMusicEnabled", false);
        s.customMusicVolume = p.getInt("customMusicVolume", 80);
        s.customMusicShuffle = p.getBoolean("customMusicShuffle", true);

        s.consoleLanguage = p.getInt("consoleLanguage", 1);
        s.showFpsHud = p.getBoolean("showFpsHud", true);
        s.verboseLog = p.getBoolean("verboseLog", false);
        return s;
    }

    public void save(Context ctx) {
        ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit()
                .putInt("prefsVersion", CURRENT_PREFS_VERSION)
                .putInt("perfPreset", perfPreset)
                .putInt("renderScale", renderScale)
                .putInt("aspectMode", aspectMode)
                .putInt("fpsLimit", fpsLimit)
                .putBoolean("vsync", vsync)
                .putBoolean("frameSkip", frameSkip)
                .putInt("anisotropy", anisotropy)
                .putInt("postFilter", postFilter)
                .putBoolean("fxaa", fxaa)
                .putInt("buttonStyle", buttonStyle)
                .putInt("stickMode", stickMode)
                .putBoolean("floatingStick", floatingStick)
                .putInt("buttonOpacity", buttonOpacity)
                .putBoolean("hapticTouch", hapticTouch)
                .putBoolean("gamepadRumble", gamepadRumble)
                .putBoolean("showRightStick", showRightStick)
                .putBoolean("showButtonHints", showButtonHints)
                .putInt("masterVolume", masterVolume)
                .putBoolean("muted", muted)
                .putInt("audioLatency", audioLatency)
                .putBoolean("customMusicEnabled", customMusicEnabled)
                .putInt("customMusicVolume", customMusicVolume)
                .putBoolean("customMusicShuffle", customMusicShuffle)
                .putInt("consoleLanguage", consoleLanguage)
                .putBoolean("showFpsHud", showFpsHud)
                .putBoolean("verboseLog", verboseLog)
                .apply();
    }

    public void pushToNative() {
        try {
            NativeEngine.nativeApplyConfig(
                    renderScale, aspectMode, fpsLimit, vsync, frameSkip,
                    anisotropy, postFilter, fxaa,
                    masterVolume, muted, audioLatency,
                    hapticTouch, gamepadRumble, consoleLanguage,
                    showFpsHud, verboseLog);
        } catch (UnsatisfiedLinkError ignored) {
        }
    }
}
