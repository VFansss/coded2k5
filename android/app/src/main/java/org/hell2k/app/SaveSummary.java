package org.hell2k.app;

import org.coded2k5.app.CodedSaveReader;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.File;
import java.io.IOException;
import java.math.BigInteger;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.time.Instant;
import java.time.format.DateTimeParseException;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * Rich savegame summary for Coded Arms (CODED.ARM + PARAM.SFO) and Coded Arms: Contagion
 * (PROFILE.SAV + PARAM.SFO), exchanged between devices over E2EE Memory Card Sync.
 */
public final class SaveSummary {
    public static final String GAME_CA1 = "Coded Arms";
    public static final String GAME_CA2 = "Coded Arms: Contagion";
    public static final int CA1_FILES_BAR_CAP = 75;
    public static final int CA2_MISSIONS_TOTAL = 14;

    private static final Pattern TIME_PATTERN = Pattern.compile("(\\d{1,3}):(\\d{2}):(\\d{2})");
    private static final Pattern COUNT_LINE_PATTERN = Pattern.compile("^[^:]+:\\s*(\\d+)\\s*$");
    private static final Pattern SECTOR_PATTERN = Pattern.compile("(?:SECTOR|SETTORE|SECTEUR|SEKTOR)\\s*(\\d+)", Pattern.CASE_INSENSITIVE);

    public static final class SaveDelta {
        public final List<String> regressions = new ArrayList<>();
        public boolean identical;
        public boolean gameMismatch;
        public boolean isPureUpgrade;
        public int playTimeDeltaSec;
        public boolean hasPlayTimeDelta;
        public int filesDelta;
        public boolean hasFilesDelta;
        public int sectorDelta;
        public boolean hasSectorDelta;
        public int missionsDelta;
        public boolean hasMissionsDelta;
        public boolean newerByTimestamp;
    }

    public String game = "";
    public String slot = "";
    public String fileName = "";
    public String playerName = "";
    public String location = "";
    public int sector = -1;
    public int filesDecoded = -1;
    public String playTime = "";
    public int playTimeSec = -1;
    public int missionsUnlocked = -1;
    public int videosUnlocked = -1;
    public String detail = "";
    public int echoesSeen = 0;
    public int echoesAvenged = 0;
    public int echoesShared = 0;
    public String updatedAt = "";
    public String sha256 = "";
    public int sizeBytes = 0;

    private SaveSummary() {}

    public static SaveSummary loadFile(File file) {
        if (file == null || !file.isFile() || file.length() <= 0) return null;
        try {
            byte[] saveBytes = Files.readAllBytes(file.toPath());
            File parent = file.getParentFile();
            boolean isBackup = file.getName().endsWith(".bak");
            File sfoFile = parent != null ? new File(parent, isBackup ? "PARAM.SFO.bak" : "PARAM.SFO") : null;
            if (sfoFile != null && !sfoFile.isFile() && isBackup) {
                sfoFile = new File(parent, "PARAM.SFO");
            }
            byte[] sfoBytes = (sfoFile != null && sfoFile.isFile() && sfoFile.length() >= 20 && sfoFile.length() <= 65536)
                    ? Files.readAllBytes(sfoFile.toPath()) : null;
            String slotName = parent != null ? parent.getName() : "";
            String baseName = isBackup
                    ? file.getName().substring(0, file.getName().length() - 4)
                    : file.getName();
            SaveSummary s = parse(saveBytes, file.lastModified(), sfoBytes, slotName, baseName);
            if (s != null && GAME_CA1.equals(s.game) && parent != null && parent.getParentFile() != null) {
                loadAsyncSidecar(s, new File(parent.getParentFile(), "CODED_ASYNC.JSON"));
            }
            return s;
        } catch (IOException e) {
            return null;
        }
    }

    public static SaveSummary parse(byte[] save, long savedAt) {
        return parse(save, savedAt, null, "", "");
    }

    public static SaveSummary parse(byte[] save, long savedAt, byte[] sfoBytes, String slotHint, String fileHint) {
        if (save == null || save.length == 0) return null;
        SaveSummary s = new SaveSummary();
        if (savedAt > 0L) {
            s.updatedAt = Instant.ofEpochMilli(savedAt).toString();
        }
        s.sha256 = sha256Hex(save);
        s.sizeBytes = save.length;
        s.slot = slotHint != null ? slotHint : "";
        s.fileName = fileHint != null ? fileHint : "";

        boolean looksContagion = isContagionHint(s.slot, s.fileName, save);
        s.game = looksContagion ? GAME_CA2 : GAME_CA1;
        if (s.fileName.isEmpty()) {
            s.fileName = looksContagion ? "PROFILE.SAV" : "CODED.ARM";
        }

        if (looksContagion) {
            parseContagionProfile(s, save);
        }
        if (sfoBytes != null) {
            applySfo(s, CodedSaveReader.parseSfoBytes(sfoBytes));
        }
        return s;
    }

    private static boolean isContagionHint(String slot, String fileName, byte[] save) {
        String upSlot = slot == null ? "" : slot.toUpperCase(Locale.ROOT);
        if (upSlot.startsWith("ULES00718") || upSlot.startsWith("ULUS10249")) return true;
        if (upSlot.startsWith("ULES00124") || upSlot.startsWith("ULUS10019")) return false;
        if ("PROFILE.SAV".equalsIgnoreCase(fileName)) return true;
        if ("CODED.ARM".equalsIgnoreCase(fileName)) return false;
        // Contagion PROFILE.SAV starts with uint32 LE 0x00020000 followed by 0x00 't' 0x00.
        return save.length >= 16 && save[0] == 0 && save[1] == 0 && save[2] == 2 && save[3] == 0
                && save[4] == 0 && save[5] == 't' && save[6] == 0;
    }

    private static void applySfo(SaveSummary s, String[] sfo) {
        if (sfo == null || sfo.length < 4) return;
        String title = sfo[0];
        String detailRaw = sfo[1];
        String dir = sfo[2];
        String gameTitle = sfo[3];

        if (!dir.isEmpty() && s.slot.isEmpty()) s.slot = dir;
        if (!title.isEmpty()) s.playerName = title;
        if (dir.toUpperCase(Locale.ROOT).startsWith("ULES00718")
                || dir.toUpperCase(Locale.ROOT).startsWith("ULUS10249")
                || gameTitle.toLowerCase(Locale.ROOT).contains("contagion")) {
            s.game = GAME_CA2;
            if (s.fileName.isEmpty()) s.fileName = "PROFILE.SAV";
        } else if (dir.toUpperCase(Locale.ROOT).startsWith("ULES00124")
                || dir.toUpperCase(Locale.ROOT).startsWith("ULUS10019")
                || gameTitle.toUpperCase(Locale.ROOT).contains("CODED ARMS")) {
            s.game = GAME_CA1;
            if (s.fileName.isEmpty()) s.fileName = "CODED.ARM";
        }

        if (detailRaw.isEmpty()) return;
        String[] rawLines = detailRaw.replace("\r\n", "\n").replace('\r', '\n').split("\n");
        List<String> cleanLines = new ArrayList<>();
        StringBuilder loc = new StringBuilder();
        for (String rawLine : rawLines) {
            String line = rawLine.replaceAll("[ \\t]+", " ").trim();
            if (line.isEmpty()) continue;
            cleanLines.add(line);

            Matcher tm = TIME_PATTERN.matcher(line);
            if (tm.find()) {
                int h = safeInt(tm.group(1), 0);
                int m = safeInt(tm.group(2), 0);
                int sec = safeInt(tm.group(3), 0);
                s.playTime = String.format(Locale.US, "%02d:%02d:%02d", h, m, sec);
                s.playTimeSec = h * 3600 + m * 60 + sec;
                continue;
            }

            Matcher sm = SECTOR_PATTERN.matcher(line);
            boolean isSectorLine = sm.find();
            if (isSectorLine && s.sector < 0) {
                s.sector = safeInt(sm.group(1), -1);
            }

            if (!isSectorLine && s.filesDecoded < 0) {
                Matcher cm = COUNT_LINE_PATTERN.matcher(line);
                if (cm.matches()) {
                    s.filesDecoded = safeInt(cm.group(1), -1);
                    continue;
                }
            }

            if (loc.length() == 0) {
                loc.append(line);
            } else if (loc.charAt(loc.length() - 1) == ':' || !line.contains(":")) {
                loc.append(' ').append(line);
            }
        }
        s.detail = String.join("\n", cleanLines);
        if (loc.length() > 0 && !"Profile".equalsIgnoreCase(loc.toString())) {
            s.location = loc.toString();
        }
    }

    /** Clean-room parser for Contagion PROFILE.SAV tagged Lua table fields. */
    private static void parseContagionProfile(SaveSummary s, byte[] data) {
        if (data.length < 32) return;
        int limit = Math.min(data.length, 16384);
        int nameAt = findKey(data, limit, "player_name");
        if (nameAt >= 0 && nameAt + 2 < limit && data[nameAt] == 's' && data[nameAt + 1] == 0) {
            int start = nameAt + 2;
            int end = start;
            while (end < limit && data[end] != 0) end++;
            String name = CodedSaveReader.normalizeFullwidth(
                    new String(data, start, end - start, StandardCharsets.UTF_8)).trim();
            if (!name.isEmpty()) s.playerName = name;
        }
        int missionsAt = findKey(data, limit, "missions_available");
        if (missionsAt >= 0 && missionsAt + 6 <= limit && data[missionsAt] == 't' && data[missionsAt + 1] == 0) {
            float count = ByteBuffer.wrap(data, missionsAt + 2, 4).order(ByteOrder.LITTLE_ENDIAN).getFloat();
            if (count >= 0f && count <= 100f) s.missionsUnlocked = Math.round(count);
        }
        int videosAt = findKey(data, limit, "video_list");
        if (videosAt >= 0 && videosAt + 6 <= limit && data[videosAt] == 't' && data[videosAt + 1] == 0) {
            float count = ByteBuffer.wrap(data, videosAt + 2, 4).order(ByteOrder.LITTLE_ENDIAN).getFloat();
            if (count >= 0f && count <= 100f) s.videosUnlocked = Math.round(count);
        }
    }

    /** Locates `s\0<key>\0` and returns the byte index immediately following the NUL terminator. */
    private static int findKey(byte[] data, int limit, String key) {
        byte[] k = key.getBytes(StandardCharsets.US_ASCII);
        int patLen = k.length + 3;
        for (int i = 0; i <= limit - patLen; i++) {
            if (data[i] != 's' || data[i + 1] != 0 || data[i + 2 + k.length] != 0) continue;
            boolean match = true;
            for (int j = 0; j < k.length; j++) {
                if (data[i + 2 + j] != k[j]) {
                    match = false;
                    break;
                }
            }
            if (match) return i + patLen;
        }
        return -1;
    }

    private static void loadAsyncSidecar(SaveSummary s, File sidecar) {
        if (!sidecar.isFile() || sidecar.length() == 0 || sidecar.length() > 16384) return;
        try {
            String raw = new String(Files.readAllBytes(sidecar.toPath()), StandardCharsets.UTF_8);
            JSONObject obj = new JSONObject(raw);
            s.echoesSeen = Math.max(0, obj.optInt("echoesSeen", 0));
            s.echoesAvenged = Math.max(0, obj.optInt("echoesAvenged", 0));
            s.echoesShared = Math.max(0, obj.optInt("echoesShared", 0));
        } catch (Exception ignored) {
        }
    }

    private static int safeInt(String text, int fallback) {
        try {
            return Integer.parseInt(text);
        } catch (Exception e) {
            return fallback;
        }
    }

    public static String formatSignedDuration(int deltaSec) {
        if (deltaSec == 0) return "00:00:00";
        String sign = deltaSec > 0 ? "+" : "-";
        int abs = Math.abs(deltaSec);
        int h = abs / 3600;
        int m = (abs % 3600) / 60;
        int s = abs % 60;
        return String.format(Locale.US, "%s%02d:%02d:%02d", sign, h, m, s);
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
        SaveDelta d = new SaveDelta();
        if (after == null) return d;
        if (before == null) {
            d.isPureUpgrade = true;
            return d;
        }
        d.identical = !before.sha256.isEmpty() && before.sha256.equals(after.sha256);
        d.gameMismatch = !before.game.isEmpty() && !after.game.isEmpty() && !before.game.equals(after.game);
        if (d.identical || d.gameMismatch) return d;

        boolean hasMetric = false;
        boolean hasGain = false;

        if (before.playTimeSec >= 0 && after.playTimeSec >= 0) {
            hasMetric = true;
            d.hasPlayTimeDelta = true;
            d.playTimeDeltaSec = after.playTimeSec - before.playTimeSec;
            if (d.playTimeDeltaSec > 0) hasGain = true;
            else if (d.playTimeDeltaSec < 0) d.regressions.add(formatSignedDuration(d.playTimeDeltaSec) + " playtime");
        }
        if (before.filesDecoded >= 0 && after.filesDecoded >= 0) {
            hasMetric = true;
            d.hasFilesDelta = true;
            d.filesDelta = after.filesDecoded - before.filesDecoded;
            if (d.filesDelta > 0) hasGain = true;
            else if (d.filesDelta < 0) d.regressions.add(d.filesDelta + " files decoded");
        }
        if (before.sector >= 0 && after.sector >= 0) {
            hasMetric = true;
            d.hasSectorDelta = true;
            d.sectorDelta = after.sector - before.sector;
            if (d.sectorDelta > 0) hasGain = true;
            else if (d.sectorDelta < 0) d.regressions.add(d.sectorDelta + " sector");
        }
        if (before.missionsUnlocked >= 0 && after.missionsUnlocked >= 0) {
            hasMetric = true;
            d.hasMissionsDelta = true;
            d.missionsDelta = after.missionsUnlocked - before.missionsUnlocked;
            if (d.missionsDelta > 0) hasGain = true;
            else if (d.missionsDelta < 0) d.regressions.add(d.missionsDelta + " missions");
        }

        try {
            if (!before.updatedAt.isEmpty() && !after.updatedAt.isEmpty()) {
                Instant tBefore = Instant.parse(before.updatedAt);
                Instant tAfter = Instant.parse(after.updatedAt);
                d.newerByTimestamp = tAfter.isAfter(tBefore);
                if (!hasMetric && d.newerByTimestamp) hasGain = true;
            }
        } catch (DateTimeParseException ignored) {
        }

        d.isPureUpgrade = d.regressions.isEmpty() && (hasGain || (!hasMetric && d.newerByTimestamp));
        return d;
    }

    public String describe() {
        List<String> parts = new ArrayList<>();
        if (!playerName.isEmpty()) parts.add(playerName);
        if (!location.isEmpty()) parts.add(location);
        if (!playTime.isEmpty()) parts.add(playTime);
        if (filesDecoded >= 0) parts.add(filesDecoded + " files");
        if (missionsUnlocked >= 0) parts.add(missionsUnlocked + " missions");
        if (!parts.isEmpty()) return String.join(" · ", parts);
        if (sizeBytes > 0) {
            String f = !fileName.isEmpty() ? fileName : "CODED.ARM";
            return String.format(Locale.US, "%s (%d bytes)", f, sizeBytes);
        }
        return "Empty slot";
    }

    JSONObject toJson() throws JSONException {
        return new JSONObject()
                .put("game", game)
                .put("slot", slot)
                .put("fileName", fileName)
                .put("playerName", playerName)
                .put("location", location)
                .put("sector", sector)
                .put("filesDecoded", filesDecoded)
                .put("playTime", playTime)
                .put("playTimeSec", playTimeSec)
                .put("missionsUnlocked", missionsUnlocked)
                .put("videosUnlocked", videosUnlocked)
                .put("detail", detail)
                .put("echoesSeen", echoesSeen)
                .put("echoesAvenged", echoesAvenged)
                .put("echoesShared", echoesShared)
                .put("updatedAt", updatedAt)
                .put("sha256", sha256)
                .put("sizeBytes", sizeBytes);
    }

    static SaveSummary fromJson(JSONObject json) {
        SaveSummary s = new SaveSummary();
        s.game = clampStr(json.optString("game"), 48);
        s.slot = clampStr(json.optString("slot"), 32);
        s.fileName = clampStr(json.optString("fileName"), 32);
        s.playerName = clampStr(CodedSaveReader.normalizeFullwidth(json.optString("playerName")), 48);
        s.location = clampStr(CodedSaveReader.normalizeFullwidth(json.optString("location")), 96);
        s.sector = clampInt(json.optInt("sector", -1), -1, 999);
        s.filesDecoded = clampInt(json.optInt("filesDecoded", -1), -1, 9999);
        s.playTime = clampStr(json.optString("playTime"), 16);
        s.playTimeSec = clampInt(json.optInt("playTimeSec", -1), -1, 3600000);
        s.missionsUnlocked = clampInt(json.optInt("missionsUnlocked", -1), -1, 100);
        s.videosUnlocked = clampInt(json.optInt("videosUnlocked", -1), -1, 100);
        s.detail = clampStr(CodedSaveReader.normalizeFullwidth(json.optString("detail")), 256);
        s.echoesSeen = clampInt(json.optInt("echoesSeen", 0), 0, 1000000);
        s.echoesAvenged = clampInt(json.optInt("echoesAvenged", 0), 0, 1000000);
        s.echoesShared = clampInt(json.optInt("echoesShared", 0), 0, 1000000);
        s.updatedAt = clampStr(json.optString("updatedAt"), 40);
        s.sha256 = clampStr(json.optString("sha256"), 64);
        s.sizeBytes = clampInt(json.optInt("sizeBytes", 0), 0, 16 << 20);
        return s;
    }

    private static String clampStr(String s, int max) {
        if (s == null) return "";
        String t = s.trim();
        return t.length() > max ? t.substring(0, max) : t;
    }

    private static int clampInt(int v, int min, int max) {
        return Math.max(min, Math.min(max, v));
    }
}
