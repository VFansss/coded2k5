package org.coded2k5.app;

import org.json.JSONObject;

import java.io.File;
import java.io.FileInputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

/**
 * Clean-room PSP PARAM.SFO reader for Coded Arms (ULES00124* / ULUS10019*)
 * and Coded Arms: Contagion (ULES00718* / ULUS10249*) savegame recaps.
 */
public final class CodedSaveReader {
    static final class Entry {
        final String game;
        final String slot;
        final String player;
        final String detail;
        final long bytes;

        Entry(String game, String slot, String player, String detail, long bytes) {
            this.game = game;
            this.slot = slot;
            this.player = player;
            this.detail = detail;
            this.bytes = bytes;
        }
    }

    static final class AsyncStats {
        final boolean onlineEnabled;
        final String monthId;
        final int seen;
        final int avenged;
        final int shared;

        AsyncStats(boolean onlineEnabled, String monthId, int seen, int avenged, int shared) {
            this.onlineEnabled = onlineEnabled;
            this.monthId = monthId;
            this.seen = seen;
            this.avenged = avenged;
            this.shared = shared;
        }
    }

    static AsyncStats readAsyncStats(File memstick) {
        File sidecar = new File(memstick, "PSP/SAVEDATA/CODED_ASYNC.JSON");
        if (!sidecar.isFile() || sidecar.length() == 0 || sidecar.length() > 16384) return null;
        try (FileInputStream in = new FileInputStream(sidecar)) {
            String raw = new String(in.readAllBytes(), StandardCharsets.UTF_8);
            JSONObject obj = new JSONObject(raw);
            return new AsyncStats(
                    obj.optBoolean("onlineEnabled", true),
                    obj.optString("monthId", ""),
                    obj.optInt("echoesSeen", 0),
                    obj.optInt("echoesAvenged", 0),
                    obj.optInt("echoesShared", 0));
        } catch (Exception ignored) {
            return null;
        }
    }

    private CodedSaveReader() {}

    /** Converts fullwidth ASCII (U+FF01..U+FF5E) and ideographic space (U+3000) to normal ASCII. */
    public static String normalizeFullwidth(String s) {
        if (s == null || s.isEmpty()) return "";
        StringBuilder out = new StringBuilder(s.length());
        for (int i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            if (c >= '\uFF01' && c <= '\uFF5E') {
                out.append((char) (c - 0xFEE0));
            } else if (c == '\u3000') {
                out.append(' ');
            } else {
                out.append(c);
            }
        }
        return out.toString();
    }

    static List<Entry> listForGame(File memstick, boolean contagion) {
        List<Entry> out = new ArrayList<>();
        File root = new File(memstick, "PSP/SAVEDATA");
        File[] dirs = root.listFiles(File::isDirectory);
        if (dirs == null) return out;
        Arrays.sort(dirs, (a, b) -> a.getName().compareToIgnoreCase(b.getName()));
        for (File dir : dirs) {
            String name = dir.getName();
            boolean isCa1 = name.startsWith("ULES00124") || name.startsWith("ULUS10019");
            boolean isCa2 = name.startsWith("ULES00718") || name.startsWith("ULUS10249");
            if (contagion ? !isCa2 : !isCa1) continue;

            File sfo = new File(dir, "PARAM.SFO");
            File data = new File(dir, isCa2 ? "PROFILE.SAV" : "CODED.ARM");
            if (!sfo.isFile() && !data.isFile()) continue;

            String[] meta = readSfo(sfo);
            String player = !meta[0].isEmpty() ? meta[0] : (isCa2 ? "Agent" : "NewData");
            String detail = !meta[1].isEmpty()
                    ? meta[1].replace("\r\n", "\n").replace('\r', '\n').replaceAll("[ \\t]+", " ")
                            .replace("\n", "  |  ").trim()
                    : (isCa2 ? "Contagion Profile" : "Coded Arms Save");
            out.add(new Entry(
                    isCa2 ? "Coded Arms: Contagion" : "Coded Arms",
                    name,
                    player,
                    detail,
                    data.isFile() ? data.length() : 0L));
        }
        return out;
    }

    /** Returns normalized {SAVEDATA_TITLE, SAVEDATA_DETAIL, SAVEDATA_DIRECTORY, TITLE}. */
    public static String[] readSfo(File file) {
        if (file == null || !file.isFile() || file.length() < 20 || file.length() > 65536) {
            return new String[]{"", "", "", ""};
        }
        try (FileInputStream in = new FileInputStream(file)) {
            return parseSfoBytes(in.readAllBytes());
        } catch (Exception ignored) {
            return new String[]{"", "", "", ""};
        }
    }

    /** Parses raw PARAM.SFO bytes into normalized {SAVEDATA_TITLE, SAVEDATA_DETAIL, SAVEDATA_DIRECTORY, TITLE}. */
    public static String[] parseSfoBytes(byte[] b) {
        String[] res = new String[]{"", "", "", ""};
        if (b == null || b.length < 20 || b[0] != 0 || b[1] != 'P' || b[2] != 'S' || b[3] != 'F') return res;
        ByteBuffer bb = ByteBuffer.wrap(b).order(ByteOrder.LITTLE_ENDIAN);
        int keyTable = bb.getInt(8);
        int dataTable = bb.getInt(12);
        int count = bb.getInt(16);
        for (int i = 0; i < count; i++) {
            int off = 20 + i * 16;
            if (off + 16 > b.length) break;
            int kOff = bb.getShort(off) & 0xFFFF;
            int fmt = bb.getShort(off + 2) & 0xFFFF;
            int len = bb.getInt(off + 4);
            int dOff = bb.getInt(off + 12);
            int kStart = keyTable + kOff;
            if (kStart < 0 || kStart >= b.length) continue;
            int kEnd = kStart;
            while (kEnd < b.length && b[kEnd] != 0) kEnd++;
            String key = new String(b, kStart, kEnd - kStart, StandardCharsets.UTF_8);
            if (fmt == 0x0204 && len > 0 && dataTable + dOff >= 0 && dataTable + dOff + len <= b.length) {
                int vStart = dataTable + dOff;
                int vEnd = vStart;
                int limit = vStart + len;
                while (vEnd < limit && b[vEnd] != 0) vEnd++;
                String val = normalizeFullwidth(new String(b, vStart, vEnd - vStart, StandardCharsets.UTF_8)).trim();
                if ("SAVEDATA_TITLE".equals(key)) res[0] = val;
                else if ("SAVEDATA_DETAIL".equals(key)) res[1] = val;
                else if ("SAVEDATA_DIRECTORY".equals(key)) res[2] = val;
                else if ("TITLE".equals(key)) res[3] = val;
            }
        }
        return res;
    }
}
