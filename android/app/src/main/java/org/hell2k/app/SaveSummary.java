package org.hell2k.app;

import org.json.JSONException;
import org.json.JSONObject;

import java.io.File;
import java.io.IOException;
import java.math.BigInteger;
import java.nio.file.Files;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.time.Instant;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/** Coded Arms save summary (CODED.ARM) for Android Memory Card Sync. */
public final class SaveSummary {
    public static final class SaveDelta {
        public final List<String> regressions = new ArrayList<>();
        public boolean identical;
        public boolean isPureUpgrade;
    }

    public String updatedAt = "";
    public String sha256 = "";
    public int sizeBytes = 0;

    private SaveSummary() {}

    public static SaveSummary loadFile(File file) {
        try {
            return file.isFile() && file.length() > 0 ? parse(Files.readAllBytes(file.toPath()), file.lastModified()) : null;
        } catch (IOException e) {
            return null;
        }
    }

    public static SaveSummary parse(byte[] save, long savedAt) {
        if (save == null || save.length == 0) return null;
        SaveSummary s = new SaveSummary();
        s.updatedAt = Instant.ofEpochMilli(savedAt).toString();
        s.sha256 = sha256Hex(save);
        s.sizeBytes = save.length;
        return s;
    }

    public static String sha256Hex(byte[] data) {
        try {
            byte[] d = MessageDigest.getInstance("SHA-256").digest(data);
            return String.format(Locale.ROOT, "%064x", new BigInteger(1, d));
        } catch (NoSuchAlgorithmException e) {
            throw new IllegalStateException(e);
        }
    }

    public static SaveDelta computeDelta(SaveSummary before, SaveSummary after) {
        SaveDelta delta = new SaveDelta();
        delta.identical = before != null && after != null && before.sha256.equals(after.sha256);
        delta.isPureUpgrade = before == null && after != null;
        return delta;
    }

    public String describe() {
        return sizeBytes > 0 ? String.format(Locale.US, "CODED.ARM (%d bytes)", sizeBytes) : "Empty slot";
    }

    JSONObject toJson() throws JSONException {
        return new JSONObject()
                .put("updatedAt", updatedAt)
                .put("sha256", sha256)
                .put("sizeBytes", sizeBytes);
    }

    static SaveSummary fromJson(JSONObject json) {
        SaveSummary s = new SaveSummary();
        s.updatedAt = json.optString("updatedAt");
        s.sha256 = json.optString("sha256");
        s.sizeBytes = Math.max(0, json.optInt("sizeBytes"));
        return s;
    }
}
