package com.godseaterburst.port;

import android.app.AlertDialog;
import android.content.res.AssetManager;
import android.graphics.Color;
import android.graphics.Typeface;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.Display;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;

import org.libsdl.app.SDLActivity;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.util.Locale;

/**
 * SDL3 GameActivity hosting:
 *  - libgodseaterburst.so (Native ARM64 statically recompiled Gods Eater Burst on OpenGL ES 3.0 / PSP HLE)
 *  - Minimalist Black & Red + Iwak virtual gamepad overlay + Layout Editor
 *  - Minimalist Console Settings Modal + Custom Music Player
 *  - Compact FPS & Speed % HUD pill
 */
public class GameActivity extends SDLActivity {
    private SettingsStore settings;
    private CustomMusicPlayer musicPlayer;
    private LiquidGlassPadView padView;
    private ConsoleOverlayMenu overlayMenu;
    private TextView fpsHudPill;
    private LinearLayout editToolbar;
    private TextView editLabelView;

    private final Handler uiHandler = new Handler(Looper.getMainLooper());
    private boolean hudRunning = false;

    @Override
    protected String[] getLibraries() {
        // SDL3 is linked statically inside libgodseaterburst.so (cmake/game_program.cmake)
        return new String[] {"godseaterburst"};
    }

    @Override
    protected String getMainSharedObject() {
        return getContext().getApplicationInfo().nativeLibraryDir + "/libgodseaterburst.so";
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        boolean hasStorageAccess = ProjectStorage.hasAllFilesAccess();
        boolean folderMissing = !new File(ProjectStorage.DEFAULT_PROJECT_DIR).exists();
        boolean hasIso = ProjectStorage.hasUsableIso(this);
        ProjectStorage.ensureSubfolders(this);
        unpackFontsToInternalDir();
        settings = SettingsStore.load(this);

        String customIsoPath = "";
        File autoIso = ProjectStorage.findIsoInProjectFolder(this);
        if (autoIso != null) customIsoPath = autoIso.getAbsolutePath();

        // super.onCreate loads libgodseaterburst.so (which carries SDL3)
        super.onCreate(savedInstanceState);

        String projectDir = ProjectStorage.projectDir(this).getAbsolutePath();
        String internalDir = getFilesDir().getAbsolutePath();
        try {
            NativeEngine.nativeInitBridge(projectDir, internalDir, customIsoPath);
            settings.pushToNative();
        } catch (UnsatisfiedLinkError ignored) {
        }

        buildOverlays();
        applyDisplayRefreshRate(settings.fpsLimit);
        musicPlayer = new CustomMusicPlayer(this);
        overlayMenu.setMusicPlayer(musicPlayer);
        musicPlayer.setListener(() -> uiHandler.post(() -> {
            if (overlayMenu != null) overlayMenu.refreshAudioTabIfVisible();
        }));
        musicPlayer.applySettings(settings);
        startHudUpdater();

        if (!hasStorageAccess || folderMissing || !hasIso) {
            final boolean missingAccess = !hasStorageAccess;
            final boolean missingFolder = folderMissing;
            uiHandler.post(() -> showSetupDialog(missingAccess, missingFolder));
        }
    }

    private void unpackFontsToInternalDir() {
        File fontsDir = new File(getFilesDir(), "fonts");
        if (!fontsDir.exists()) fontsDir.mkdirs();
        AssetManager am = getAssets();
        try {
            String[] names = am.list("fonts");
            if (names == null) return;
            byte[] buf = new byte[16384];
            for (String name : names) {
                File out = new File(fontsDir, name);
                if (out.exists() && out.length() > 0) continue;
                try (InputStream in = am.open("fonts/" + name);
                     FileOutputStream fos = new FileOutputStream(out)) {
                    int r;
                    while ((r = in.read(buf)) > 0) fos.write(buf, 0, r);
                } catch (Exception ignored) {
                }
            }
        } catch (Exception ignored) {
        }
    }

    private void showSetupDialog(boolean missingAccess, boolean missingFolder) {
        String path = ProjectStorage.DEFAULT_PROJECT_DIR + "/";
        String message;
        if (missingAccess) {
            message = "Izin akses penyimpanan (All files access) belum diberikan.\n\n"
                    + "1. Tekan BERIKAN IZIN lalu aktifkan akses penyimpanan.\n"
                    + "2. Letakkan file \"Gods Eater Burst.iso\" di:\n" + path + "\n"
                    + "3. Buka ulang aplikasi.";
        } else {
            message = (missingFolder ? "Folder game belum ada.\n\n" : "File ISO belum ditemukan.\n\n")
                    + "Letakkan file \"Gods Eater Burst.iso\" di:\n" + path + "\n\n"
                    + "Lalu buka ulang aplikasi.";
        }
        AlertDialog.Builder b = new AlertDialog.Builder(this)
                .setTitle("Gods Eater Burst \u2014 Instruksi ISO")
                .setMessage(message)
                .setCancelable(false)
                .setNeutralButton("KELUAR", (dialog, which) -> finish());
        if (missingAccess) {
            b.setPositiveButton("BERIKAN IZIN", (dialog, which) -> ProjectStorage.requestAllFilesAccess(this));
            b.setNegativeButton("MENGERTI", null);
        } else {
            b.setPositiveButton("MENGERTI", null);
        }
        b.show();
    }

    private void buildOverlays() {
        padView = new LiquidGlassPadView(this, settings, new LiquidGlassPadView.HostCallbacks() {
            @Override
            public void onOpenMenu() {
                toggleOverlay(true);
            }

            @Override
            public void onEditModeChanged(boolean editing, String selectedLabel) {
                editToolbar.setVisibility(editing ? View.VISIBLE : View.GONE);
                editLabelView.setText(selectedLabel == null ? "Drag any control" : "Selected: " + selectedLabel);
            }
        });
        addContentView(padView, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        fpsHudPill = new TextView(this);
        fpsHudPill.setText("60 FPS \u00B7 100%");
        fpsHudPill.setTextSize(10);
        fpsHudPill.setTypeface(Typeface.MONOSPACE, Typeface.BOLD);
        fpsHudPill.setTextColor(0xE6F8FAFC);
        fpsHudPill.setPadding(dp(10), dp(4), dp(10), dp(4));
        fpsHudPill.setBackground(LiquidGlassTheme.makeGlassPanel(dp(12), false));
        fpsHudPill.setVisibility(settings.showFpsHud ? View.VISIBLE : View.GONE);
        FrameLayout.LayoutParams hudLp = new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT, Gravity.TOP | Gravity.START);
        hudLp.leftMargin = dp(14);
        hudLp.topMargin = dp(10);
        addContentView(fpsHudPill, hudLp);

        editToolbar = new LinearLayout(this);
        editToolbar.setOrientation(LinearLayout.HORIZONTAL);
        editToolbar.setGravity(Gravity.CENTER_VERTICAL);
        editToolbar.setPadding(dp(12), dp(7), dp(12), dp(7));
        editToolbar.setBackground(LiquidGlassTheme.makeGlassPanel(dp(16), false));
        editToolbar.setVisibility(View.GONE);

        editLabelView = new TextView(this);
        editLabelView.setText("Drag any control");
        editLabelView.setTextSize(11);
        editLabelView.setTypeface(Typeface.DEFAULT_BOLD);
        editLabelView.setTextColor(Color.WHITE);
        editLabelView.setPadding(dp(6), 0, dp(10), 0);
        editToolbar.addView(editLabelView);

        editToolbar.addView(makeToolChip("SIZE -", false, v -> padView.adjustSelectedScale(-0.008f)));
        editToolbar.addView(makeToolChip("SIZE +", false, v -> padView.adjustSelectedScale(0.008f)));
        editToolbar.addView(makeToolChip("RESET", false, v -> padView.resetDefaultLayout()));
        editToolbar.addView(makeToolChip("DONE", true, v -> {
            padView.setEditMode(false);
            try { NativeEngine.nativeSetOverlayOpen(false); } catch (UnsatisfiedLinkError ignored) {}
        }));

        FrameLayout.LayoutParams editLp = new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT, Gravity.TOP | Gravity.CENTER_HORIZONTAL);
        editLp.topMargin = dp(12);
        addContentView(editToolbar, editLp);

        overlayMenu = new ConsoleOverlayMenu(this, settings, true, false, new ConsoleOverlayMenu.Callbacks() {
            @Override
            public void onSettingsChanged(SettingsStore updated) {
                settings = updated;
                padView.applySettings(updated);
                fpsHudPill.setVisibility(updated.showFpsHud ? View.VISIBLE : View.GONE);
                applyDisplayRefreshRate(updated.fpsLimit);
                if (musicPlayer != null) musicPlayer.applySettings(updated);
            }

            @Override
            public void onStartLayoutEditor() {
                overlayMenu.setVisibility(View.GONE);
                padView.setEditMode(true);
            }

            @Override
            public void onCloseOverlay() {
                toggleOverlay(false);
            }

            @Override
            public void onExitToLauncher() {
                finish();
                android.os.Process.killProcess(android.os.Process.myPid());
            }
        });
        overlayMenu.setVisibility(View.GONE);
        addContentView(overlayMenu, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
    }

    private TextView makeToolChip(String label, boolean primary, View.OnClickListener listener) {
        TextView tv = new TextView(this);
        tv.setText(label);
        tv.setTextSize(11);
        tv.setTypeface(Typeface.DEFAULT_BOLD);
        tv.setTextColor(Color.WHITE);
        tv.setPadding(dp(10), dp(5), dp(10), dp(5));
        tv.setBackground(primary ? LiquidGlassTheme.makeGlassPanel(dp(10), true)
                                 : LiquidGlassTheme.makeGlassChip(dp(10), false));
        tv.setOnClickListener(listener);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.leftMargin = dp(6);
        tv.setLayoutParams(lp);
        return tv;
    }

    private void toggleOverlay(boolean open) {
        overlayMenu.setVisibility(open ? View.VISIBLE : View.GONE);
        if (open) padView.releaseAllInputs();
        try {
            NativeEngine.nativeSetOverlayOpen(open);
        } catch (UnsatisfiedLinkError ignored) {
        }
    }

    private void startHudUpdater() {
        hudRunning = true;
        uiHandler.postDelayed(new Runnable() {
            @Override
            public void run() {
                if (!hudRunning) return;
                if (settings.showFpsHud && fpsHudPill.getVisibility() == View.VISIBLE) {
                    try {
                        float[] t = NativeEngine.nativeGetTelemetry();
                        if (t != null && t.length >= 4) {
                            fpsHudPill.setText(String.format(Locale.US, "%.0f FPS \u00B7 %.0f%%", t[0], t[3]));
                        }
                    } catch (UnsatisfiedLinkError ignored) {
                    }
                }
                uiHandler.postDelayed(this, 400);
            }
        }, 400);
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        int code = event.getKeyCode();
        int action = event.getAction();
        if (action == KeyEvent.ACTION_DOWN && code == KeyEvent.KEYCODE_BACK) {
            if (padView.isEditMode()) {
                padView.setEditMode(false);
                try { NativeEngine.nativeSetOverlayOpen(false); } catch (UnsatisfiedLinkError ignored) {}
            } else {
                toggleOverlay(overlayMenu.getVisibility() != View.VISIBLE);
            }
            return true;
        }
        return super.dispatchKeyEvent(event);
    }

    @Override
    protected void onPause() {
        if (musicPlayer != null) musicPlayer.onActivityPause();
        super.onPause();
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (settings != null) applyDisplayRefreshRate(settings.fpsLimit);
        if (musicPlayer != null) musicPlayer.onActivityResume();
    }

    private void applyDisplayRefreshRate(int targetFps) {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.M || getWindow() == null) return;
        try {
            Display display = (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R)
                    ? getDisplay()
                    : getWindowManager().getDefaultDisplay();
            if (display == null) return;
            Display.Mode current = display.getMode();
            Display.Mode[] modes = display.getSupportedModes();
            if (current == null || modes == null || modes.length == 0) return;

            Display.Mode best = current;
            if (targetFps == 0 || targetFps > 60) {
                float wantHz = (targetFps == 0) ? 240f : (float) targetFps;
                Display.Mode highest = current;
                Display.Mode closestAbove = null;
                for (Display.Mode m : modes) {
                    if (m.getPhysicalWidth() != current.getPhysicalWidth()
                            || m.getPhysicalHeight() != current.getPhysicalHeight()) continue;
                    float hz = m.getRefreshRate();
                    if (hz > highest.getRefreshRate()) highest = m;
                    if (hz >= wantHz - 1.5f) {
                        if (closestAbove == null || hz < closestAbove.getRefreshRate()) closestAbove = m;
                    }
                }
                best = (closestAbove != null) ? closestAbove : highest;
            } else {
                float bestDiff = Math.abs(current.getRefreshRate() - 60f);
                for (Display.Mode m : modes) {
                    if (m.getPhysicalWidth() != current.getPhysicalWidth()
                            || m.getPhysicalHeight() != current.getPhysicalHeight()) continue;
                    float diff = Math.abs(m.getRefreshRate() - 60f);
                    if (diff < bestDiff) {
                        bestDiff = diff;
                        best = m;
                    }
                }
            }
            WindowManager.LayoutParams lp = getWindow().getAttributes();
            if (lp.preferredDisplayModeId != best.getModeId()) {
                lp.preferredDisplayModeId = best.getModeId();
                getWindow().setAttributes(lp);
            }
        } catch (Throwable ignored) {
        }
    }

    @Override
    protected void onDestroy() {
        hudRunning = false;
        if (musicPlayer != null) {
            musicPlayer.setListener(null);
            musicPlayer.release();
            musicPlayer = null;
        }
        super.onDestroy();
        if (isFinishing()) System.exit(0);
    }

    private int dp(int v) {
        return Math.round(v * getResources().getDisplayMetrics().density);
    }
}
