package org.hell2k.app;

import android.content.Context;

import org.coded2k5.app.Portal;

import java.io.File;

/** Adapter bridging hell2k's shared Memory Card UI & E2EE Sync to coded2k5. */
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
