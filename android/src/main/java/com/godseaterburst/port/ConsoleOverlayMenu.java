package com.godseaterburst.port;

import android.content.Context;
import android.graphics.Color;
import android.graphics.Typeface;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.File;
import java.io.RandomAccessFile;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;

/**
 * Minimalist Black & Red Console Settings, Custom Music & Logs Panel.
 * Reused portable Android frontend identity for PSP static recompilation ports.
 */
public class ConsoleOverlayMenu extends FrameLayout {

    public interface Callbacks {
        void onSettingsChanged(SettingsStore updated);
        void onStartLayoutEditor();
        void onCloseOverlay();
        void onExitToLauncher();
    }

    public static final int TAB_PERFORMANCE = 0;
    public static final int TAB_CONTROLS = 1;
    public static final int TAB_AUDIO = 2;
    public static final int TAB_CHEATS = 3;
    public static final int TAB_SYSTEM = 4;
    public static final int TAB_LOGS = 5;
    public static final int TAB_ABOUT = 6;

    private static final String[] TABS = {"PERFORMANCE", "CONTROLS", "AUDIO", "CHEATS", "SYSTEM", "LOGS", "ABOUT"};

    private final SettingsStore settings;
    private final Callbacks callbacks;
    private final boolean inGame;
    private final boolean embedded;
    private CustomMusicPlayer musicPlayer;

    private final LinearLayout tabBar;
    private final LinearLayout listContainer;
    private final List<TextView> tabViews = new ArrayList<>();
    private final List<RowItem> rows = new ArrayList<>();

    private int currentTab = 0;
    private int focusedRow = 0;

    private interface RowAdjust {
        void adjust(int dir);
    }

    private static final class RowItem {
        final View root;
        final TextView valueText;
        final RowAdjust action;
        final Runnable refresh;

        RowItem(View root, TextView valueText, RowAdjust action, Runnable refresh) {
            this.root = root;
            this.valueText = valueText;
            this.action = action;
            this.refresh = refresh;
        }
    }

    public ConsoleOverlayMenu(Context ctx, SettingsStore settings, boolean inGame, boolean embedded, Callbacks callbacks) {
        super(ctx);
        this.settings = settings;
        this.inGame = inGame;
        this.embedded = embedded;
        this.callbacks = callbacks;

        if (!embedded) {
            setBackgroundColor(0xCC040406);
        }
        setClickable(true);
        setFocusable(true);

        LinearLayout modal = new LinearLayout(ctx);
        modal.setOrientation(LinearLayout.VERTICAL);
        modal.setPadding(dp(embedded ? 14 : 18), dp(embedded ? 12 : 14), dp(embedded ? 14 : 18), dp(embedded ? 10 : 14));
        modal.setBackground(LiquidGlassTheme.makeGlassPanel(dp(14), false));

        if (!embedded) {
            LinearLayout header = new LinearLayout(ctx);
            header.setOrientation(LinearLayout.HORIZONTAL);
            header.setGravity(Gravity.CENTER_VERTICAL);

            View accentBar = new View(ctx);
            accentBar.setBackgroundColor(0xFFDC2626);
            LinearLayout.LayoutParams barLp = new LinearLayout.LayoutParams(dp(3), dp(18));
            barLp.rightMargin = dp(10);
            header.addView(accentBar, barLp);

            TextView title = new TextView(ctx);
            title.setText("GODS EATER");
            title.setTextSize(14);
            title.setLetterSpacing(0.08f);
            title.setTypeface(Typeface.create("sans-serif-medium", Typeface.BOLD));
            title.setTextColor(0xFFF5F5F7);
            header.addView(title);

            TextView subtitle = new TextView(ctx);
            subtitle.setText("  BURST");
            subtitle.setTextSize(14);
            subtitle.setLetterSpacing(0.08f);
            subtitle.setTypeface(Typeface.create("sans-serif-light", Typeface.NORMAL));
            subtitle.setTextColor(0xFFEF4444);
            header.addView(subtitle, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

            TextView closeBtn = new TextView(ctx);
            closeBtn.setText(inGame ? "RESUME" : "CLOSE");
            closeBtn.setTextSize(11);
            closeBtn.setLetterSpacing(0.06f);
            closeBtn.setTypeface(Typeface.DEFAULT_BOLD);
            closeBtn.setTextColor(Color.WHITE);
            closeBtn.setPadding(dp(14), dp(6), dp(14), dp(6));
            closeBtn.setBackground(LiquidGlassTheme.makeGlassPanel(dp(8), true));
            closeBtn.setOnClickListener(v -> {
                if (callbacks != null) callbacks.onCloseOverlay();
            });
            header.addView(closeBtn);
            modal.addView(header);

            View divider = new View(ctx);
            divider.setBackgroundColor(0x38DC2626);
            LinearLayout.LayoutParams dlp = new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, Math.max(1, dp(1)));
            dlp.topMargin = dp(10);
            modal.addView(divider, dlp);
        }

        HorizontalScrollView tabScroll = new HorizontalScrollView(ctx);
        tabScroll.setHorizontalScrollBarEnabled(false);
        tabBar = new LinearLayout(ctx);
        tabBar.setOrientation(LinearLayout.HORIZONTAL);
        tabBar.setGravity(Gravity.START | Gravity.CENTER_VERTICAL);
        for (int i = 0; i < TABS.length; i++) {
            final int idx = i;
            TextView tv = new TextView(ctx);
            tv.setText(TABS[i]);
            tv.setTextSize(10);
            tv.setLetterSpacing(0.06f);
            tv.setTypeface(Typeface.DEFAULT_BOLD);
            tv.setGravity(Gravity.CENTER);
            tv.setPadding(dp(11), dp(6), dp(11), dp(6));
            tv.setOnClickListener(v -> selectTab(idx));
            LinearLayout.LayoutParams tlp = new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            tlp.rightMargin = dp(6);
            tabBar.addView(tv, tlp);
            tabViews.add(tv);
        }
        tabScroll.addView(tabBar, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        LinearLayout.LayoutParams tabScrollLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        tabScrollLp.topMargin = dp(embedded ? 0 : 10);
        tabScrollLp.bottomMargin = dp(10);
        modal.addView(tabScroll, tabScrollLp);

        ScrollView scroll = new ScrollView(ctx);
        scroll.setVerticalScrollBarEnabled(false);
        listContainer = new LinearLayout(ctx);
        listContainer.setOrientation(LinearLayout.VERTICAL);
        scroll.addView(listContainer, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        modal.addView(scroll, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));

        if (!embedded) {
            TextView footerHint = new TextView(ctx);
            footerHint.setText("Tap option to adjust   \u00B7   Back to Resume");
            footerHint.setTextSize(10);
            footerHint.setTextColor(0x889CA3AF);
            footerHint.setGravity(Gravity.CENTER);
            LinearLayout.LayoutParams flp = new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            flp.topMargin = dp(8);
            modal.addView(footerHint, flp);
        }

        if (embedded) {
            addView(modal, new LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        } else {
            int modalW = Math.min(dp(620), Math.round(ctx.getResources().getDisplayMetrics().widthPixels * 0.84f));
            int modalH = Math.min(dp(370), Math.round(ctx.getResources().getDisplayMetrics().heightPixels * 0.84f));
            addView(modal, new LayoutParams(modalW, modalH, Gravity.CENTER));
        }

        selectTab(0);
    }

    public void selectTab(int idx) {
        currentTab = (idx + TABS.length) % TABS.length;
        focusedRow = 0;
        for (int i = 0; i < tabViews.size(); i++) {
            boolean sel = (i == currentTab);
            tabViews.get(i).setBackground(LiquidGlassTheme.makeTabPill(dp(8), sel));
            tabViews.get(i).setTextColor(sel ? Color.WHITE : 0xFF9CA3AF);
        }
        rebuildTabContent();
    }

    public void setMusicPlayer(CustomMusicPlayer player) {
        this.musicPlayer = player;
        if (currentTab == TAB_AUDIO) rebuildTabContent();
    }

    public void refreshAudioTabIfVisible() {
        if (getVisibility() == VISIBLE && currentTab == TAB_AUDIO) {
            int savedFocus = focusedRow;
            rebuildTabContent();
            if (!rows.isEmpty()) {
                focusedRow = Math.max(0, Math.min(savedFocus, rows.size() - 1));
                updateRowFocusVisuals();
            }
        }
    }

    private void commitSettings() {
        settings.save(getContext());
        settings.pushToNative();
        if (callbacks != null) callbacks.onSettingsChanged(settings);
    }

    private void rebuildTabContent() {
        listContainer.removeAllViews();
        rows.clear();

        if (currentTab == TAB_PERFORMANCE) {
            final int[] presetOrder = {
                SettingsStore.PRESET_LOW_END,
                SettingsStore.PRESET_RECORD,
                SettingsStore.PRESET_BALANCED,
                SettingsStore.PRESET_HIGH_END
            };
            addOptionRow("Preset", () -> {
                switch (settings.perfPreset) {
                    case SettingsStore.PRESET_LOW_END: return "Low-End (1x · 30 FPS)";
                    case SettingsStore.PRESET_RECORD: return "Smooth / Record (2x · 30 FPS)";
                    case SettingsStore.PRESET_BALANCED: return "Balanced (2x · 30 FPS)";
                    case SettingsStore.PRESET_HIGH_END: return "High-End (3x · 30 FPS)";
                    default: return "Custom";
                }
            }, dir -> {
                int pos = indexOf(presetOrder, settings.perfPreset, -1);
                int nextIdx = (pos < 0) ? 0 : (pos + (dir < 0 ? -1 : 1) + presetOrder.length) % presetOrder.length;
                settings.applyPreset(presetOrder[nextIdx]);
                rebuildTabContent();
            });

            final int[] fpsVals = {30, 60, 90, 120};
            addOptionRow("FPS Target", () -> settings.fpsLimit == 30 ? "30 FPS (Native)" : settings.fpsLimit + " FPS (Interp)", dir -> {
                int pos = indexOf(fpsVals, settings.fpsLimit, 0);
                settings.fpsLimit = fpsVals[(pos + (dir == 0 ? 1 : dir) + fpsVals.length) % fpsVals.length];
                settings.perfPreset = SettingsStore.PRESET_CUSTOM;
            });

            final int[] scales = {1, 2, 3, 4};
            addOptionRow("Resolution Scale", () -> settings.renderScale + "x PSP", dir -> {
                int pos = indexOf(scales, settings.renderScale, 1);
                settings.renderScale = scales[(pos + (dir == 0 ? 1 : dir) + scales.length) % scales.length];
                settings.perfPreset = SettingsStore.PRESET_CUSTOM;
            });

            final String[] aspects = {"16:9 Native", "Widescreen Fill"};
            addOptionRow("Aspect Ratio", () -> aspects[settings.aspectMode % aspects.length], dir -> {
                settings.aspectMode = (settings.aspectMode + (dir == 0 ? 1 : dir) + aspects.length) % aspects.length;
            });

            final String[] filters = {"Auto", "Linear", "Nearest"};
            addOptionRow("Texture Filter", () -> filters[settings.postFilter % filters.length], dir -> {
                settings.postFilter = (settings.postFilter + (dir == 0 ? 1 : dir) + filters.length) % filters.length;
                settings.perfPreset = SettingsStore.PRESET_CUSTOM;
            });

            addToggleRow("SMAA Anti-Aliasing", () -> settings.fxaa, v -> {
                settings.fxaa = v;
                settings.perfPreset = SettingsStore.PRESET_CUSTOM;
            });

            addInfoRow("Backend", "OpenGL ES 3.0 (PSP GE)");

        } else if (currentTab == TAB_CONTROLS) {
            if (inGame) {
                addActionRow("Edit Touch Layout", "EDITOR", () -> {
                    if (callbacks != null) callbacks.onStartLayoutEditor();
                });
            }
            final String[] buttonStyles = {"Minimalist", "Iwak"};
            addOptionRow("Button Style", () -> buttonStyles[settings.buttonStyle % buttonStyles.length], dir -> {
                settings.buttonStyle = (settings.buttonStyle + (dir == 0 ? 1 : dir) + buttonStyles.length) % buttonStyles.length;
            });
            final String[] stickModes = {"Stick + D-Pad", "Stick Only", "D-Pad Only"};
            addOptionRow("Left Control Mode", () -> stickModes[settings.stickMode % stickModes.length], dir -> {
                settings.stickMode = (settings.stickMode + (dir == 0 ? 1 : dir) + stickModes.length) % stickModes.length;
            });
            addToggleRow("Floating Left Stick", () -> settings.floatingStick, v -> settings.floatingStick = v);
            addToggleRow("Right Stick (Camera D-Pad)", () -> settings.showRightStick, v -> settings.showRightStick = v);
            addToggleRow("Show Action Labels", () -> settings.showButtonHints, v -> settings.showButtonHints = v);

            addOptionRow("Overlay Opacity", () -> settings.buttonOpacity + "%", dir -> {
                int step = (dir < 0) ? -10 : 10;
                settings.buttonOpacity = Math.max(30, Math.min(100, settings.buttonOpacity + step));
            });
            addToggleRow("Touch Haptic", () -> settings.hapticTouch, v -> settings.hapticTouch = v);

        } else if (currentTab == TAB_AUDIO) {
            addOptionRow("Game Volume", () -> settings.masterVolume + "%", dir -> {
                int step = (dir < 0) ? -10 : 10;
                settings.masterVolume = Math.max(0, Math.min(100, settings.masterVolume + step));
            });
            addToggleRow("Mute Game Audio", () -> settings.muted, v -> settings.muted = v);

            addToggleRow("Custom Music", () -> settings.customMusicEnabled, v -> {
                settings.customMusicEnabled = v;
                post(this::refreshAudioTabIfVisible);
            });
            addOptionRow("Music Volume", () -> settings.customMusicVolume + "%", dir -> {
                int step = (dir < 0) ? -10 : 10;
                settings.customMusicVolume = Math.max(0, Math.min(100, settings.customMusicVolume + step));
            });
            addToggleRow("Shuffle Playlist", () -> settings.customMusicShuffle, v -> settings.customMusicShuffle = v);
            addActionRow("Next Track", "NEXT", () -> {
                if (musicPlayer != null) {
                    if (!settings.customMusicEnabled) {
                        settings.customMusicEnabled = true;
                        commitSettings();
                    }
                    musicPlayer.nextTrack();
                    refreshAudioTabIfVisible();
                }
            });
            addActionRow("Rescan Music Folder", "SCAN", () -> {
                if (musicPlayer != null) {
                    musicPlayer.rescan();
                    refreshAudioTabIfVisible();
                }
            });
            String nowPlaying = (musicPlayer != null)
                    ? musicPlayer.getNowPlayingLabel()
                    : "Drop MP3/OGG/WAV in /GEB/music/";
            addInfoRow("Now Playing", nowPlaying);
            addInfoRow("Music Folder", ProjectStorage.musicDir(getContext()).getAbsolutePath());

        } else if (currentTab == TAB_CHEATS) {
            TextView comingSoon = new TextView(getContext());
            comingSoon.setText("Coming Soon");
            comingSoon.setTextSize(15);
            comingSoon.setLetterSpacing(0.10f);
            comingSoon.setTypeface(Typeface.create("sans-serif-medium", Typeface.BOLD));
            comingSoon.setTextColor(0xFF9CA3AF);
            comingSoon.setGravity(Gravity.CENTER);
            comingSoon.setPadding(dp(16), dp(64), dp(16), dp(64));
            listContainer.addView(comingSoon, new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        } else if (currentTab == TAB_SYSTEM) {
            addToggleRow("FPS & Speed HUD", () -> settings.showFpsHud, v -> settings.showFpsHud = v);
            final String[] langs = {"Japanese", "English", "French", "Spanish", "German", "Italian"};
            addOptionRow("System Language", () -> langs[Math.max(0, Math.min(5, settings.consoleLanguage))], dir -> {
                settings.consoleLanguage = (settings.consoleLanguage + (dir == 0 ? 1 : dir) + 6) % 6;
            });
            addInfoRow("Project Folder", ProjectStorage.projectDir(getContext()).getAbsolutePath());
            addInfoRow("Active Game ISO", ProjectStorage.describeActiveIso(getContext()));
            if (inGame) {
                addActionRow("Exit Game", "EXIT", () -> {
                    if (callbacks != null) callbacks.onExitToLauncher();
                });
            }

        } else if (currentTab == TAB_LOGS) {
            addInfoRow("Log Path", ProjectStorage.logFile(getContext()).getAbsolutePath());
            addActionRow("Clear Log File", "CLEAR", () -> {
                try { NativeEngine.nativeClearLogs(); } catch (UnsatisfiedLinkError ignored) {}
                File lf = ProjectStorage.logFile(getContext());
                if (lf.exists()) lf.delete();
                rebuildTabContent();
            });
            TextView logBox = new TextView(getContext());
            logBox.setTypeface(Typeface.MONOSPACE);
            logBox.setTextSize(10);
            logBox.setTextColor(0xFFD1D5DB);
            logBox.setPadding(dp(10), dp(8), dp(10), dp(8));
            logBox.setBackground(LiquidGlassTheme.makeGlassChip(dp(8), false));
            logBox.setText(readLogPreview());
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            lp.topMargin = dp(6);
            listContainer.addView(logBox, lp);

        } else if (currentTab == TAB_ABOUT) {
            addInfoRow("Port & Credit", "carmenestar");
            addInfoRow("Game", "Gods Eater Burst (PSP ULUS10563)");
            addInfoRow("Recompiler Base", "MHForever / PSPRecomp (Allegrex MIPS)");
            addInfoRow("Graphics & Audio", "OpenGL ES 3.0 \u00B7 SDL3 \u00B7 FFmpeg");
            addInfoRow("Target", "Android ARM64-v8a (Native)");

            TextView note = new TextView(getContext());
            note.setText("Static PSP-to-ARM64 Android port by carmenestar.\nOriginal game \u00A9 BANDAI NAMCO / Shift.");
            note.setTextSize(10.5f);
            note.setTextColor(0xFF71717A);
            note.setGravity(Gravity.CENTER);
            note.setPadding(dp(8), dp(12), dp(8), dp(4));
            listContainer.addView(note, new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        }

        updateRowFocusVisuals();
    }

    private String readLogPreview() {
        try {
            return NativeEngine.nativeReadLogTail(20);
        } catch (UnsatisfiedLinkError ignored) {
        }
        File f = ProjectStorage.logFile(getContext());
        if (!f.exists()) return "No log written yet. Launch the game to create geb.log in /storage/emulated/0/GEB/.";
        try (RandomAccessFile raf = new RandomAccessFile(f, "r")) {
            long len = raf.length();
            long start = Math.max(0, len - 2400);
            raf.seek(start);
            byte[] buf = new byte[(int) (len - start)];
            raf.readFully(buf);
            return new String(buf, StandardCharsets.UTF_8);
        } catch (Exception e) {
            return "Unable to read log: " + e.getMessage();
        }
    }

    private interface StringSupplier { String get(); }
    private interface BoolSupplier { boolean get(); }
    private interface BoolConsumer { void accept(boolean v); }

    private void addToggleRow(String label, BoolSupplier getter, BoolConsumer setter) {
        addOptionRow(label, () -> getter.get() ? "ON" : "OFF", dir -> setter.accept(!getter.get()));
    }

    private void applyValueStyle(TextView val, String text) {
        val.setText(text);
        boolean isOn = "ON".equals(text);
        boolean isOff = "OFF".equals(text) || "Off".equals(text) || "None".equals(text);
        val.setBackground(LiquidGlassTheme.makeValueBadge(dp(6), isOn));
        if (isOn) {
            val.setTextColor(0xFFEF4444);
        } else if (isOff) {
            val.setTextColor(0xFF71717A);
        } else {
            val.setTextColor(0xFFF8FAFC);
        }
    }

    private void addOptionRow(String label, StringSupplier valueFn, RowAdjust adjuster) {
        LinearLayout row = makeRowContainer();
        TextView name = new TextView(getContext());
        name.setText(label);
        name.setTextSize(12.5f);
        name.setTextColor(0xFFE5E7EB);
        row.addView(name, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        TextView val = new TextView(getContext());
        val.setTextSize(11);
        val.setTypeface(Typeface.DEFAULT_BOLD);
        val.setPadding(dp(10), dp(4), dp(10), dp(4));
        applyValueStyle(val, valueFn.get());
        row.addView(val);

        final int idx = rows.size();
        Runnable refresh = () -> applyValueStyle(val, valueFn.get());
        RowItem item = new RowItem(row, val, adjuster, refresh);
        rows.add(item);

        row.setOnClickListener(v -> {
            focusedRow = idx;
            adjuster.adjust(1);
            commitSettings();
            if (idx < rows.size()) refresh.run();
            updateRowFocusVisuals();
        });
        listContainer.addView(row);
    }

    private void addActionRow(String label, String btnText, Runnable onRun) {
        LinearLayout row = makeRowContainer();
        TextView name = new TextView(getContext());
        name.setText(label);
        name.setTextSize(12.5f);
        name.setTextColor(0xFFF3F4F6);
        row.addView(name, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        TextView btn = new TextView(getContext());
        btn.setText(btnText);
        btn.setTextSize(10.5f);
        btn.setLetterSpacing(0.05f);
        btn.setTypeface(Typeface.DEFAULT_BOLD);
        btn.setTextColor(Color.WHITE);
        btn.setPadding(dp(12), dp(5), dp(12), dp(5));
        btn.setBackground(LiquidGlassTheme.makeGlassPanel(dp(7), true));
        row.addView(btn);

        final int idx = rows.size();
        RowItem item = new RowItem(row, btn, dir -> { if (dir == 0) onRun.run(); }, null);
        rows.add(item);

        row.setOnClickListener(v -> {
            focusedRow = idx;
            updateRowFocusVisuals();
            onRun.run();
        });
        listContainer.addView(row);
    }

    private void addInfoRow(String label, String value) {
        LinearLayout row = makeRowContainer();
        TextView name = new TextView(getContext());
        name.setText(label);
        name.setTextSize(11.5f);
        name.setTextColor(0xFF9CA3AF);
        row.addView(name, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 0.36f));

        TextView val = new TextView(getContext());
        val.setText(value);
        val.setTextSize(11);
        val.setTextColor(0xFFD1D5DB);
        val.setGravity(Gravity.END);
        row.addView(val, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 0.64f));
        listContainer.addView(row);
    }

    private LinearLayout makeRowContainer() {
        LinearLayout row = new LinearLayout(getContext());
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(dp(12), dp(8), dp(12), dp(8));
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.bottomMargin = dp(5);
        row.setLayoutParams(lp);
        return row;
    }

    private void updateRowFocusVisuals() {
        for (int i = 0; i < rows.size(); i++) {
            boolean focused = (i == focusedRow);
            rows.get(i).root.setBackground(LiquidGlassTheme.makeGlassChip(dp(8), focused));
        }
    }

    private static int indexOf(int[] arr, int val, int fallback) {
        for (int i = 0; i < arr.length; i++) if (arr[i] == val) return i;
        return fallback;
    }

    private int dp(int v) {
        return Math.round(v * getResources().getDisplayMetrics().density);
    }
}
