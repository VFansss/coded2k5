package org.hell2k.app;

import android.content.Context;

import org.coded2k5.app.Portal;

import java.io.File;
import java.util.Locale;

/** Adapter bridging hell2k's shared Memory Card UI & E2EE Sync to coded2k5 (Coded Arms & Contagion). */
public final class MemoryCardConfig {
    static final String NAME = "coded2k5";
    public static final String PREFS_NAME = "coded2k5_settings";
    public static final String SAVE_FOLDER = "ULES00124000";
    public static final String SAVE_FILE = "CODED.ARM";

    private static volatile boolean contagionMode = false;

    private MemoryCardConfig() {}

    public static void setContagionMode(boolean contagion) {
        contagionMode = contagion;
    }

    public static boolean isContagionMode() {
        return contagionMode;
    }

    static String syncTitle() {
        return contagionMode ? "Sync · Contagion" : "Sync · Coded Arms";
    }

    static String saveFile(File ms0Dir) {
        return contagionMode ? "PROFILE.SAV" : "CODED.ARM";
    }

    static boolean isValidSlotFolder(String folder) {
        if (folder == null || folder.isEmpty() || folder.contains("/") || folder.contains("\\") || folder.contains("..")) {
            return false;
        }
        String up = folder.toUpperCase(Locale.ROOT);
        return contagionMode
                ? (up.startsWith("ULES00718") || up.startsWith("ULUS10249"))
                : (up.startsWith("ULES00124") || up.startsWith("ULUS10019"));
    }

    static String saveFolder(File ms0Dir) {
        String targetFile = saveFile(ms0Dir);
        String fallback = contagionMode ? "ULES00718PROFILE.P00" : SAVE_FOLDER;
        if (ms0Dir == null) return fallback;
        File savedata = new File(ms0Dir, "PSP/SAVEDATA");
        File[] dirs = savedata.listFiles(File::isDirectory);
        if (dirs == null) return fallback;

        String bestFolder = null;
        long bestMtime = Long.MIN_VALUE;
        for (File dir : dirs) {
            if (!isValidSlotFolder(dir.getName())) continue;
            File candidate = new File(dir, targetFile);
            if (candidate.isFile() && candidate.length() > 0) {
                long m = candidate.lastModified();
                if (bestFolder == null || m > bestMtime) {
                    bestFolder = dir.getName();
                    bestMtime = m;
                }
            }
        }
        if (bestFolder != null) return bestFolder;

        // If no payload yet, still prefer an existing slot directory with PARAM.SFO.
        for (File dir : dirs) {
            if (!isValidSlotFolder(dir.getName())) continue;
            if (new File(dir, "PARAM.SFO").isFile()) return dir.getName();
        }
        return fallback;
    }

    static String relayUrl(Context context) {
        return Portal.text(context, "relayUrl");
    }

    static File memoryStick(Context context) {
        return memoryStick(context, false);
    }

    public static File memoryStick(Context context, boolean debug) {
        return memoryStickForGame(context, contagionMode, debug);
    }

    public static File memoryStickForGame(Context context, boolean contagion, boolean debug) {
        String name = contagion
                ? (debug ? "ms0_contagion_debug" : "ms0_contagion")
                : (debug ? "ms0_debug" : "ms0");
        File folder = new File(context.getFilesDir(), name);
        //noinspection ResultOfMethodCallIgnored
        folder.mkdirs();
        return folder;
    }

    static boolean syncAvailable(Context context) {
        return !relayUrl(context).isEmpty();
    }
}
