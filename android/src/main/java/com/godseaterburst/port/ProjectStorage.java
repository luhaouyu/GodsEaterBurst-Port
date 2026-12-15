package com.godseaterburst.port;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.net.Uri;
import android.os.Build;
import android.os.Environment;
import android.provider.Settings;

import java.io.File;
import java.util.Locale;

/**
 * Manages internal storage under /storage/emulated/0/GEB/ so ISO, logs, saves, music, and configs live together.
 */
public final class ProjectStorage {
    public static final String DEFAULT_PROJECT_DIR = "/storage/emulated/0/GEB";

    private ProjectStorage() {}

    public static boolean hasAllFilesAccess() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            return Environment.isExternalStorageManager();
        }
        return true;
    }

    public static void requestAllFilesAccess(Activity act) {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R && !Environment.isExternalStorageManager()) {
            try {
                Intent i = new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                        Uri.parse("package:" + act.getPackageName()));
                act.startActivity(i);
            } catch (Exception e) {
                act.startActivity(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
            }
        }
    }

    public static File projectDir(Context ctx) {
        File primary = new File(DEFAULT_PROJECT_DIR);
        if (hasAllFilesAccess()) {
            if (!primary.exists()) primary.mkdirs();
            if (primary.exists() && primary.canWrite()) return primary;
        }
        File fallback = ctx.getExternalFilesDir("GEB");
        if (fallback == null) fallback = new File(ctx.getFilesDir(), "GEB");
        if (!fallback.exists()) fallback.mkdirs();
        return fallback;
    }

    public static void ensureSubfolders(Context ctx) {
        File base = projectDir(ctx);
        new File(base, "logs").mkdirs();
        new File(base, "config").mkdirs();
        new File(base, "memstick").mkdirs();
        new File(base, "music").mkdirs();
    }

    public static File musicDir(Context ctx) {
        File dir = new File(projectDir(ctx), "music");
        if (!dir.exists()) dir.mkdirs();
        return dir;
    }

    public static File logFile(Context ctx) {
        return new File(projectDir(ctx), "geb.log");
    }

    public static File layoutFile(Context ctx) {
        return new File(new File(projectDir(ctx), "config"), "layout.json");
    }

    public static File findIsoInProjectFolder(Context ctx) {
        File dir = projectDir(ctx);
        File[] files = dir.listFiles();
        if (files == null) return null;
        File fallback = null;
        for (File f : files) {
            if (!f.isFile()) continue;
            String low = f.getName().toLowerCase(Locale.ROOT);
            if (!low.endsWith(".iso")) continue;
            if (low.contains("god") || low.contains("eater") || low.contains("geb")) return f;
            if (fallback == null) fallback = f;
        }
        return fallback;
    }

    public static boolean hasUsableIso(Context ctx) {
        return findIsoInProjectFolder(ctx) != null;
    }

    public static String describeActiveIso(Context ctx) {
        File found = findIsoInProjectFolder(ctx);
        if (found != null) {
            long mb = found.length() / (1024 * 1024);
            return found.getName() + " (" + mb + " MB)";
        }
        return "ISO not found in " + DEFAULT_PROJECT_DIR + "/";
    }
}
