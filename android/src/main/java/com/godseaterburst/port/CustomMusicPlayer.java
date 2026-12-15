package com.godseaterburst.port;

import android.content.Context;
import android.media.AudioAttributes;
import android.media.MediaPlayer;
import android.os.Build;
import android.util.Log;

import java.io.File;
import java.io.FileInputStream;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.Locale;
import java.util.Random;

/**
 * Lightweight custom soundtrack player for /storage/emulated/0/GEB/music/.
 * Uses hardware-decoded Android MediaPlayer so custom MP3/M4A/OGG/WAV/FLAC tracks
 * mix smoothly alongside game audio with near-zero CPU impact on low-end devices.
 */
public final class CustomMusicPlayer {
    private static final String TAG = "GEBMusic";
    private static final String[] SUPPORTED_EXTS = {
            ".mp3", ".m4a", ".aac", ".ogg", ".wav", ".flac", ".opus"
    };

    public interface Listener {
        void onTrackChanged();
    }

    private final Context ctx;
    private final List<File> tracks = new ArrayList<>();
    private final Random rng = new Random();

    private MediaPlayer player;
    private int currentIndex = -1;
    private boolean enabled = false;
    private boolean shuffle = true;
    private int volumePercent = 80;
    private boolean activityPaused = false;
    private int consecutiveErrors = 0;
    private Listener listener;

    public CustomMusicPlayer(Context ctx) {
        this.ctx = ctx.getApplicationContext();
        rescan();
    }

    public void setListener(Listener listener) {
        this.listener = listener;
    }

    public int getTrackCount() {
        return tracks.size();
    }

    public synchronized int rescan() {
        File currentFile = (currentIndex >= 0 && currentIndex < tracks.size()) ? tracks.get(currentIndex) : null;
        tracks.clear();
        File dir = ProjectStorage.musicDir(ctx);
        collectTracks(dir, 0);
        Collections.sort(tracks, (a, b) -> a.getName().compareToIgnoreCase(b.getName()));

        if (tracks.isEmpty()) {
            currentIndex = -1;
            stopAndRelease();
        } else if (currentFile != null) {
            int idx = tracks.indexOf(currentFile);
            currentIndex = idx >= 0 ? idx : 0;
        } else if (currentIndex >= tracks.size()) {
            currentIndex = 0;
        }
        consecutiveErrors = 0;
        if (enabled && !activityPaused && !tracks.isEmpty() && player == null) {
            startPlayback();
        }
        notifyListener();
        return tracks.size();
    }

    private void collectTracks(File dir, int depth) {
        if (dir == null || !dir.exists() || !dir.isDirectory() || depth > 1) return;
        File[] files = dir.listFiles();
        if (files == null) return;
        for (File f : files) {
            if (f.isDirectory()) {
                if (!f.getName().startsWith(".")) collectTracks(f, depth + 1);
            } else if (f.isFile() && f.length() > 0 && isSupportedAudio(f.getName())) {
                tracks.add(f);
            }
        }
    }

    private static boolean isSupportedAudio(String name) {
        String low = name.toLowerCase(Locale.ROOT);
        for (String ext : SUPPORTED_EXTS) {
            if (low.endsWith(ext)) return true;
        }
        return false;
    }

    public synchronized void applySettings(SettingsStore s) {
        if (s == null) return;
        boolean wasEnabled = this.enabled;
        this.enabled = s.customMusicEnabled;
        this.shuffle = s.customMusicShuffle;
        this.volumePercent = Math.max(0, Math.min(100, s.customMusicVolume));

        if (!this.enabled) {
            stopAndRelease();
            notifyListener();
            return;
        }

        if (tracks.isEmpty()) {
            rescan();
        }
        if (tracks.isEmpty()) {
            notifyListener();
            return;
        }

        if (player == null) {
            if (!activityPaused) {
                startPlayback();
            }
        } else {
            applyVolume();
            if (!wasEnabled && !activityPaused) {
                try {
                    if (!player.isPlaying()) player.start();
                } catch (IllegalStateException ignored) {
                    startPlayback();
                }
            }
        }
        notifyListener();
    }

    public synchronized void nextTrack() {
        if (tracks.isEmpty()) {
            rescan();
            if (tracks.isEmpty()) return;
        }
        if (!enabled) return;
        consecutiveErrors = 0;
        pickNextIndex();
        if (!activityPaused) {
            playCurrentIndex();
        }
        notifyListener();
    }

    public synchronized void onActivityPause() {
        activityPaused = true;
        if (player != null) {
            try {
                if (player.isPlaying()) player.pause();
            } catch (IllegalStateException ignored) {
            }
        }
    }

    public synchronized void onActivityResume() {
        activityPaused = false;
        if (!enabled) return;
        if (tracks.isEmpty()) rescan();
        if (tracks.isEmpty()) return;
        if (player != null) {
            try {
                applyVolume();
                if (!player.isPlaying()) player.start();
            } catch (IllegalStateException e) {
                startPlayback();
            }
        } else {
            startPlayback();
        }
        notifyListener();
    }

    public synchronized void release() {
        stopAndRelease();
    }

    public synchronized String getNowPlayingLabel() {
        if (tracks.isEmpty()) {
            return "Empty (drop MP3/OGG/WAV in /GEB/music/)";
        }
        if (!enabled) {
            return tracks.size() + (tracks.size() == 1 ? " track ready (OFF)" : " tracks ready (OFF)");
        }
        if (currentIndex < 0 || currentIndex >= tracks.size()) {
            return tracks.size() + " tracks ready";
        }
        String name = stripExtension(tracks.get(currentIndex).getName());
        if (name.length() > 30) {
            name = name.substring(0, 29) + "\u2026";
        }
        return "[" + (currentIndex + 1) + "/" + tracks.size() + "] " + name;
    }

    private void startPlayback() {
        if (tracks.isEmpty()) return;
        if (currentIndex < 0 || currentIndex >= tracks.size()) {
            currentIndex = shuffle ? rng.nextInt(tracks.size()) : 0;
        }
        consecutiveErrors = 0;
        playCurrentIndex();
    }

    private void pickNextIndex() {
        if (tracks.isEmpty()) {
            currentIndex = -1;
            return;
        }
        if (tracks.size() == 1) {
            currentIndex = 0;
            return;
        }
        if (shuffle) {
            int next = rng.nextInt(tracks.size() - 1);
            if (next >= currentIndex && currentIndex >= 0) next++;
            currentIndex = next;
        } else {
            currentIndex = (currentIndex + 1) % tracks.size();
        }
    }

    private void playCurrentIndex() {
        stopAndRelease();
        if (!enabled || activityPaused || currentIndex < 0 || currentIndex >= tracks.size()) return;
        File track = tracks.get(currentIndex);
        MediaPlayer mp = new MediaPlayer();
        try {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.LOLLIPOP) {
                mp.setAudioAttributes(new AudioAttributes.Builder()
                        .setUsage(AudioAttributes.USAGE_GAME)
                        .setContentType(AudioAttributes.CONTENT_TYPE_MUSIC)
                        .build());
            }
            try (FileInputStream fis = new FileInputStream(track)) {
                mp.setDataSource(fis.getFD());
            }
            mp.setLooping(tracks.size() == 1);
            mp.setOnCompletionListener(m -> onTrackCompleted());
            mp.setOnErrorListener((m, what, extra) -> {
                Log.w(TAG, "Playback error (" + what + "," + extra + ") on " + track.getName());
                onTrackFailed();
                return true;
            });
            mp.prepare();
            player = mp;
            applyVolume();
            mp.start();
            consecutiveErrors = 0;
            notifyListener();
        } catch (Exception e) {
            Log.w(TAG, "Failed to play " + track.getName() + ": " + e.getMessage());
            try {
                mp.release();
            } catch (Exception ignored) {
            }
            onTrackFailed();
        }
    }

    private synchronized void onTrackCompleted() {
        if (!enabled || activityPaused || tracks.isEmpty()) return;
        pickNextIndex();
        playCurrentIndex();
    }

    private synchronized void onTrackFailed() {
        stopAndRelease();
        consecutiveErrors++;
        if (!enabled || activityPaused || tracks.isEmpty() || consecutiveErrors >= tracks.size()) {
            notifyListener();
            return;
        }
        pickNextIndex();
        playCurrentIndex();
    }

    private void applyVolume() {
        if (player == null) return;
        float linear = Math.max(0f, Math.min(1f, volumePercent / 100f));
        float gain = (float) Math.pow(linear, 1.4);
        try {
            player.setVolume(gain, gain);
        } catch (IllegalStateException ignored) {
        }
    }

    private void stopAndRelease() {
        if (player != null) {
            try {
                if (player.isPlaying()) player.stop();
            } catch (Exception ignored) {
            }
            try {
                player.release();
            } catch (Exception ignored) {
            }
            player = null;
        }
    }

    private void notifyListener() {
        Listener l = this.listener;
        if (l != null) l.onTrackChanged();
    }

    private static String stripExtension(String name) {
        int dot = name.lastIndexOf('.');
        return (dot > 0) ? name.substring(0, dot) : name;
    }
}
