// Coded Arms savegame parser (PARAM.SFO + CODED.ARM) for the Memory Card UI.
"use strict";

function parseCodedArmsSfo(bytes) {
  if (!bytes || bytes.length < 20) return null;
  if (bytes[0] !== 0x00 || bytes[1] !== 0x50 || bytes[2] !== 0x53 || bytes[3] !== 0x46) return null;
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const keyTable = view.getUint32(8, true);
  const dataTable = view.getUint32(12, true);
  const count = view.getUint32(16, true);
  const dec = new TextDecoder("utf-8");
  const out = { title: "", detail: "", savedataDirectory: "", gameTitle: "" };
  for (let i = 0; i < count; i++) {
    const off = 20 + i * 16;
    if (off + 16 > bytes.length) break;
    const kOff = view.getUint16(off, true);
    const fmt = view.getUint16(off + 2, true);
    const len = view.getUint32(off + 4, true);
    const dOff = view.getUint32(off + 12, true);
    let kEnd = keyTable + kOff;
    while (kEnd < bytes.length && bytes[kEnd] !== 0) kEnd++;
    const key = dec.decode(bytes.subarray(keyTable + kOff, kEnd));
    if (fmt === 0x0204 && dataTable + dOff + len <= bytes.length) {
      let vEnd = dataTable + dOff;
      const limit = vEnd + len;
      while (vEnd < limit && bytes[vEnd] !== 0) vEnd++;
      const val = dec.decode(bytes.subarray(dataTable + dOff, vEnd)).trim();
      if (key === "SAVEDATA_TITLE") out.title = val;
      if (key === "SAVEDATA_DETAIL") out.detail = val;
      if (key === "SAVEDATA_DIRECTORY") out.savedataDirectory = val;
      if (key === "TITLE") out.gameTitle = val;
    }
  }
  return out;
}

function summarizeCodedArmsSave(sfoBytes, dataBytes) {
  const sfo = parseCodedArmsSfo(sfoBytes);
  const lines = (sfo?.detail || "").split(/\r?\n/).map((s) => s.trim()).filter(Boolean);
  let location = "";
  let filesDecoded = null;
  let jackInTime = "";
  for (const line of lines) {
    const timeMatch = line.match(/(\d{2}:\d{2}:\d{2})/);
    if (timeMatch) { jackInTime = timeMatch[1]; continue; }
    const fileMatch = line.match(/(?:decoded|files)[^:]*:\s*(\d+)/i);
    if (fileMatch) { filesDecoded = Number(fileMatch[1]); continue; }
    if (!location) location = line;
    else if (location.endsWith(":")) location += " " + line;
  }
  const dir = sfo?.savedataDirectory || "";
  const isContagion = dir.startsWith("ULES00718") || dir.startsWith("ULUS10249") ||
                      /contagion/i.test(sfo?.gameTitle || "");
  return {
    game: isContagion ? "Coded Arms: Contagion" : "Coded Arms",
    playerName: sfo?.title || (isContagion ? "Agent" : "NewData"),
    location: location || (isContagion ? "Contagion Profile" : "Coded Arms Save"),
    filesDecoded,
    jackInTime,
    sizeBytes: dataBytes?.length || 0,
  };
}

if (typeof window !== "undefined") {
  window.CodedArmsSaves = { parseCodedArmsSfo, summarizeCodedArmsSave };
}
if (typeof module !== "undefined") {
  module.exports = { parseCodedArmsSfo, summarizeCodedArmsSave };
}
