"""Unit tests for Coded Arms & Contagion SaveSummary / PARAM.SFO / PROFILE.SAV parsing (Android Java + Web JS)."""

import json
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

ANDROID_JAVA = ROOT / "android" / "app" / "src" / "main" / "java"
WEB_SAVES_JS = ROOT / "web" / "saves.js"
PATCH_0027 = ROOT / "patches" / "0027-memory-card-ui-and-sfo-sync.patch"


def build_sfo(entries: dict[str, str]) -> bytes:
    """Builds a minimal valid PSP PARAM.SFO with UTF-8 (0x0204) string keys."""
    keys_sorted = sorted(entries.keys())
    key_blob = bytearray()
    data_blob = bytearray()
    index = bytearray()
    for key in keys_sorted:
        k_off = len(key_blob)
        key_blob += key.encode("utf-8") + b"\x00"
        d_off = len(data_blob)
        val_bytes = entries[key].encode("utf-8") + b"\x00"
        padded_len = (len(val_bytes) + 3) & ~3
        data_blob += val_bytes + b"\x00" * (padded_len - len(val_bytes))
        index += struct.pack("<HHIII", k_off, 0x0204, len(val_bytes), padded_len, d_off)
    while len(key_blob) % 4 != 0:
        key_blob += b"\x00"
    key_table = 20 + len(index)
    data_table = key_table + len(key_blob)
    header = struct.pack("<4sIIII", b"\x00PSF", 0x00000101, key_table, data_table, len(keys_sorted))
    return bytes(header + index + key_blob + data_blob)


def build_contagion_profile(player_name: str, missions: int, videos: int) -> bytes:
    """Builds a minimal Contagion PROFILE.SAV tagged Lua table payload."""
    buf = bytearray()
    buf += struct.pack("<I", 0x00020000)
    buf += b"\x00t\x00" + struct.pack("<f", 3.0)
    buf += b"s\x00missions_available\x00t\x00" + struct.pack("<f", float(missions))
    buf += b"s\x00player_name\x00s\x00" + player_name.encode("utf-8") + b"\x00"
    buf += b"s\x00video_list\x00t\x00" + struct.pack("<f", float(videos))
    buf += b"\x00" * 64
    return bytes(buf)


JSON_STUB = """package org.json;
import java.util.*;
public class JSONException extends Exception {
    public JSONException(String msg) { super(msg); }
}
public class JSONObject {
    private final Map<String, Object> m = new LinkedHashMap<>();
    public JSONObject() {}
    public JSONObject(String raw) {
        // Minimal parser for CODED_ASYNC.JSON in tests
        if (raw == null) return;
        for (String key : new String[]{"echoesSeen", "echoesAvenged", "echoesShared"}) {
            int i = raw.indexOf("\\"" + key + "\\"");
            if (i >= 0) {
                int c = raw.indexOf(':', i);
                if (c >= 0) {
                    int j = c + 1;
                    while (j < raw.length() && (raw.charAt(j) == ' ' || raw.charAt(j) == '\\t')) j++;
                    int k = j;
                    while (k < raw.length() && Character.isDigit(raw.charAt(k))) k++;
                    if (k > j) m.put(key, Integer.parseInt(raw.substring(j, k)));
                }
            }
        }
    }
    public JSONObject put(String k, Object v) throws JSONException { m.put(k, v); return this; }
    public JSONObject put(String k, int v) throws JSONException { m.put(k, v); return this; }
    public JSONObject put(String k, boolean v) throws JSONException { m.put(k, v); return this; }
    public String optString(String k) { return optString(k, ""); }
    public String optString(String k, String def) { Object v = m.get(k); return v == null ? def : String.valueOf(v); }
    public int optInt(String k, int def) { Object v = m.get(k); return v instanceof Number ? ((Number) v).intValue() : def; }
    public boolean optBoolean(String k, boolean def) { Object v = m.get(k); return v instanceof Boolean ? (Boolean) v : def; }
}
"""

JAVA_HARNESS = """package org.hell2k.app;
import org.json.JSONObject;
import java.io.File;
import java.nio.file.Files;
public class Harness {
    private static void check(boolean cond, String msg) {
        if (!cond) throw new AssertionError(msg);
    }
    public static void main(String[] args) throws Exception {
        File dir = new File(args[0]);
        File ca1Slot1 = new File(dir, "ca1_a/PSP/SAVEDATA/ULES00124000/CODED.ARM");
        File ca1Slot2 = new File(dir, "ca1_b/PSP/SAVEDATA/ULES00124000/CODED.ARM");
        File ca2Slot = new File(dir, "ca2/PSP/SAVEDATA/ULES00718PROFILE.P00/PROFILE.SAV");

        SaveSummary s1 = SaveSummary.loadFile(ca1Slot1);
        check(s1 != null, "s1 null");
        check("Coded Arms".equals(s1.game), "s1 game=" + s1.game);
        check("VFANSSS".equals(s1.playerName), "s1 player=" + s1.playerName);
        check("SECTOR 00: TERMINAL".equals(s1.location), "s1 loc=" + s1.location);
        check(s1.sector == 0, "s1 sector=" + s1.sector);
        check(s1.filesDecoded == 12, "s1 files=" + s1.filesDecoded);
        check("00:40:10".equals(s1.playTime), "s1 time=" + s1.playTime);
        check(s1.playTimeSec == 2410, "s1 sec=" + s1.playTimeSec);
        check(s1.echoesSeen == 5 && s1.echoesAvenged == 2 && s1.echoesShared == 3, "s1 echoes");

        // Round-trip through JSON (simulates E2EE peer exchange)
        SaveSummary s1Rt = SaveSummary.fromJson(s1.toJson());
        check(s1.playerName.equals(s1Rt.playerName) && s1.playTime.equals(s1Rt.playTime)
                && s1.filesDecoded == s1Rt.filesDecoded && s1.location.equals(s1Rt.location)
                && s1.echoesSeen == s1Rt.echoesSeen, "s1 roundtrip mismatch");

        // Italian multi-line battlefield save (newer progress)
        SaveSummary s2 = SaveSummary.loadFile(ca1Slot2);
        check(s2 != null, "s2 null");
        check("SETTORE 01: BASE Liv. 3".equals(s2.location), "s2 loc=" + s2.location);
        check(s2.sector == 1, "s2 sector=" + s2.sector);
        check(s2.filesDecoded == 28, "s2 files=" + s2.filesDecoded);
        check("01:24:15".equals(s2.playTime), "s2 time=" + s2.playTime);

        SaveSummary.SaveDelta up = SaveSummary.computeDelta(s1, s2);
        check(!up.identical && !up.gameMismatch && up.isPureUpgrade, "expected pure upgrade");
        check(up.playTimeDeltaSec == 2645 && up.filesDelta == 16 && up.sectorDelta == 1, "upgrade deltas");

        SaveSummary.SaveDelta down = SaveSummary.computeDelta(s2, s1);
        check(!down.isPureUpgrade && down.regressions.size() == 3, "expected 3 regressions: " + down.regressions);

        SaveSummary.SaveDelta same = SaveSummary.computeDelta(s1, s1Rt);
        check(same.identical && !same.isPureUpgrade, "expected identical");

        // Contagion PROFILE.SAV + game mismatch guard
        SaveSummary ca2 = SaveSummary.loadFile(ca2Slot);
        check(ca2 != null, "ca2 null");
        check("Coded Arms: Contagion".equals(ca2.game), "ca2 game=" + ca2.game);
        check("JACOB".equals(ca2.playerName), "ca2 player=" + ca2.playerName);
        check(ca2.missionsUnlocked == 4 && ca2.videosUnlocked == 2, "ca2 missions/videos");

        SaveSummary.SaveDelta mismatch = SaveSummary.computeDelta(s1, ca2);
        check(mismatch.gameMismatch && !mismatch.isPureUpgrade, "expected game mismatch");
        System.out.println("JAVA_OK");
    }
}
"""


class SaveSummaryTests(unittest.TestCase):
    def test_patch_0027_wraps_buttons_and_syncs_sfo(self) -> None:
        text = PATCH_0027.read_text(encoding="utf-8")
        self.assertIn("ViewGroup.LayoutParams.WRAP_CONTENT, 1f", text)
        self.assertIn("sfoB64", text)
        self.assertIn("MemoryCardConfig.saveFolder", text)
        self.assertIn("delta.gameMismatch", text)

    def test_android_java_save_summary(self) -> None:
        javac = shutil.which("javac")
        java = shutil.which("java")
        if not javac or not java:
            self.skipTest("JDK not on PATH")
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            # Build fixture saves
            ca1_a = t / "ca1_a" / "PSP" / "SAVEDATA" / "ULES00124000"
            ca1_a.mkdir(parents=True)
            (ca1_a / "CODED.ARM").write_bytes(b"CA1A" * 64)
            (ca1_a / "PARAM.SFO").write_bytes(build_sfo({
                "TITLE": "CODED ARMS",
                "SAVEDATA_DIRECTORY": "ULES00124000",
                "SAVEDATA_TITLE": "\uff36\uff26\uff21\uff2e\uff33\uff33\uff33",  # fullwidth VFANSSS
                "SAVEDATA_DETAIL": "\uff33\uff25\uff23\uff34\uff2f\uff32 00: \uff34\uff25\uff32\uff2d\uff29\uff2e\uff21\uff2c\n"
                                   "\uff26\uff49\uff4c\uff45\uff53\u3000\uff44\uff45\uff43\uff4f\uff44\uff45\uff44: 12\n"
                                   "\uff2a\uff41\uff43\uff4b\u3000\uff49\uff4e\u3000\uff54\uff49\uff4d\uff45: 00:40:10",
            }))
            (ca1_a.parent / "CODED_ASYNC.JSON").write_text(
                json.dumps({"echoesSeen": 5, "echoesAvenged": 2, "echoesShared": 3}), encoding="utf-8"
            )

            ca1_b = t / "ca1_b" / "PSP" / "SAVEDATA" / "ULES00124000"
            ca1_b.mkdir(parents=True)
            (ca1_b / "CODED.ARM").write_bytes(b"CA1B" * 64)
            (ca1_b / "PARAM.SFO").write_bytes(build_sfo({
                "TITLE": "CODED ARMS",
                "SAVEDATA_DIRECTORY": "ULES00124000",
                "SAVEDATA_TITLE": "VFANSSS",
                "SAVEDATA_DETAIL": "SETTORE 01:\n    BASE  Liv. 3\nFile decodificati: 28\nTempo di connessione: 01:24:15",
            }))

            ca2 = t / "ca2" / "PSP" / "SAVEDATA" / "ULES00718PROFILE.P00"
            ca2.mkdir(parents=True)
            (ca2 / "PROFILE.SAV").write_bytes(build_contagion_profile("JACOB", 4, 2))
            (ca2 / "PARAM.SFO").write_bytes(build_sfo({
                "TITLE": "Coded Arms Contagion",
                "SAVEDATA_DIRECTORY": "ULES00718PROFILE.P00",
                "SAVEDATA_TITLE": "JACOB",
                "SAVEDATA_DETAIL": "Profile",
            }))

            # Split org.json stub into two public files
            json_dir = t / "src" / "org" / "json"
            json_dir.mkdir(parents=True)
            (json_dir / "JSONException.java").write_text(
                "package org.json;\npublic class JSONException extends Exception { public JSONException(String m) { super(m); } }\n",
                encoding="utf-8",
            )
            (json_dir / "JSONObject.java").write_text(
                JSON_STUB.split("public class JSONObject")[1].replace(" {", "package org.json;\nimport java.util.*;\npublic class JSONObject {", 1),
                encoding="utf-8",
            )
            harness_file = t / "src" / "org" / "hell2k" / "app" / "Harness.java"
            harness_file.parent.mkdir(parents=True)
            harness_file.write_text(JAVA_HARNESS, encoding="utf-8")

            out_dir = t / "classes"
            out_dir.mkdir()
            subprocess.run([
                javac, "-d", str(out_dir),
                str(json_dir / "JSONException.java"),
                str(json_dir / "JSONObject.java"),
                str(ANDROID_JAVA / "org" / "coded2k5" / "app" / "CodedSaveReader.java"),
                str(ANDROID_JAVA / "org" / "hell2k" / "app" / "SaveSummary.java"),
                str(harness_file),
            ], check=True)
            res = subprocess.run(
                [java, "-cp", str(out_dir), "org.hell2k.app.Harness", str(t)],
                capture_output=True, text=True, check=True,
            )
            self.assertIn("JAVA_OK", res.stdout)

    def test_web_saves_js_parser_and_delta(self) -> None:
        runtime = shutil.which("node") or shutil.which("bun")
        if not runtime:
            self.skipTest("Neither node nor bun on PATH")
        sfo_fw = list(build_sfo({
            "TITLE": "CODED ARMS",
            "SAVEDATA_DIRECTORY": "ULES00124000",
            "SAVEDATA_TITLE": "\uff36\uff26\uff21\uff2e\uff33\uff33\uff33",
            "SAVEDATA_DETAIL": "\uff33\uff25\uff23\uff34\uff2f\uff32 01:\n    \uff22\uff21\uff33\uff25  \uff2c\uff56. 3\n"
                               "\uff26\uff49\uff4c\uff45\uff53\u3000\uff44\uff45\uff43\uff4f\uff44\uff45\uff44: 28\n"
                               "\uff2a\uff41\uff43\uff4b\u3000\uff49\uff4e\u3000\uff54\uff49\uff4d\uff45: 01:24:15",
        }))
        ca2_prof = list(build_contagion_profile("JACOB", 6, 3))
        script = f"""
const assert = require("assert");
const saves = require({json.dumps(str(WEB_SAVES_JS))});
const sfo = new Uint8Array({json.dumps(sfo_fw)});
const data = new Uint8Array([1, 2, 3, 4]);
const s = saves.summarizeCodedArmsSave(sfo, data, Date.UTC(2026, 11, 26, 20, 0, 0));
assert.strictEqual(s.game, "Coded Arms");
assert.strictEqual(s.playerName, "VFANSSS");
assert.strictEqual(s.location, "SECTOR 01: BASE Lv. 3");
assert.strictEqual(s.sector, 1);
assert.strictEqual(s.filesDecoded, 28);
assert.strictEqual(s.playTime, "01:24:15");
assert.strictEqual(s.playTimeSec, 5055);

const older = Object.assign({{}}, s, {{ sha256: "aaa", playTimeSec: 1200, filesDecoded: 10, sector: 0 }});
const newer = Object.assign({{}}, s, {{ sha256: "bbb" }});
const up = saves.computeDelta(older, newer);
assert.strictEqual(up.isPureUpgrade, true);
assert.strictEqual(up.playTimeDeltaSec, 3855);
assert.strictEqual(up.filesDelta, 18);

const ca2 = saves.summarizeCodedArmsSave(null, new Uint8Array({json.dumps(ca2_prof)}), Date.UTC(2026, 11, 26, 20, 0, 0));
assert.strictEqual(ca2.game, "Coded Arms: Contagion");
assert.strictEqual(ca2.playerName, "JACOB");
assert.strictEqual(ca2.missionsUnlocked, 6);
assert.strictEqual(ca2.videosUnlocked, 3);
assert.strictEqual(saves.computeDelta(newer, ca2).gameMismatch, true);
console.log("JS_OK");
"""
        res = subprocess.run([runtime, "-e", script], capture_output=True, text=True, check=True)
        self.assertIn("JS_OK", res.stdout)


if __name__ == "__main__":
    unittest.main()
