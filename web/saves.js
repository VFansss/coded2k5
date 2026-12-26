// Coded Arms & Coded Arms: Contagion savegame parser (PARAM.SFO + CODED.ARM / PROFILE.SAV)
// and Hell2kMemoryCardConfig bridge for Web <-> Android E2EE Memory Card Sync.
"use strict";

function normalizeFullwidth(s) {
  if (!s) return "";
  let out = "";
  for (let i = 0; i < s.length; i++) {
    const code = s.charCodeAt(i);
    if (code >= 0xff01 && code <= 0xff5e) out += String.fromCharCode(code - 0xfee0);
    else if (code === 0x3000) out += " ";
    else out += s[i];
  }
  return out;
}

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
      const val = normalizeFullwidth(dec.decode(bytes.subarray(dataTable + dOff, vEnd))).trim();
      if (key === "SAVEDATA_TITLE") out.title = val;
      if (key === "SAVEDATA_DETAIL") out.detail = val;
      if (key === "SAVEDATA_DIRECTORY") out.savedataDirectory = val;
      if (key === "TITLE") out.gameTitle = val;
    }
  }
  return out;
}

function findLuaKey(bytes, limit, key) {
  const k = new TextEncoder().encode(key);
  const patLen = k.length + 3;
  for (let i = 0; i <= limit - patLen; i++) {
    if (bytes[i] !== 0x73 || bytes[i + 1] !== 0 || bytes[i + 2 + k.length] !== 0) continue;
    let ok = true;
    for (let j = 0; j < k.length; j++) {
      if (bytes[i + 2 + j] !== k[j]) { ok = false; break; }
    }
    if (ok) return i + patLen;
  }
  return -1;
}

function parseContagionProfile(bytes) {
  const out = { playerName: "", missionsUnlocked: -1, videosUnlocked: -1 };
  if (!bytes || bytes.length < 32) return out;
  const limit = Math.min(bytes.length, 16384);
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const nameAt = findLuaKey(bytes, limit, "player_name");
  if (nameAt >= 0 && nameAt + 2 < limit && bytes[nameAt] === 0x73 && bytes[nameAt + 1] === 0) {
    let end = nameAt + 2;
    while (end < limit && bytes[end] !== 0) end++;
    out.playerName = normalizeFullwidth(new TextDecoder("utf-8").decode(bytes.subarray(nameAt + 2, end))).trim();
  }
  const mAt = findLuaKey(bytes, limit, "missions_available");
  if (mAt >= 0 && mAt + 6 <= limit && bytes[mAt] === 0x74 && bytes[mAt + 1] === 0) {
    const n = view.getFloat32(mAt + 2, true);
    if (n >= 0 && n <= 100) out.missionsUnlocked = Math.round(n);
  }
  const vAt = findLuaKey(bytes, limit, "video_list");
  if (vAt >= 0 && vAt + 6 <= limit && bytes[vAt] === 0x74 && bytes[vAt + 1] === 0) {
    const n = view.getFloat32(vAt + 2, true);
    if (n >= 0 && n <= 100) out.videosUnlocked = Math.round(n);
  }
  return out;
}

function formatSignedDuration(deltaSec) {
  if (!deltaSec) return "00:00:00";
  const sign = deltaSec > 0 ? "+" : "-";
  const abs = Math.abs(Math.trunc(deltaSec));
  const h = Math.floor(abs / 3600);
  const m = Math.floor((abs % 3600) / 60);
  const s = abs % 60;
  return `${sign}${String(h).padStart(2, "0")}:${String(m).padStart(2, "0")}:${String(s).padStart(2, "0")}`;
}

function summarizeCodedArmsSave(sfoBytes, dataBytes, savedAt) {
  const sfo = parseCodedArmsSfo(sfoBytes);
  const lines = (sfo?.detail || "")
    .replace(/\r\n?/g, "\n")
    .split("\n")
    .map((s) => s.replace(/[ \t]+/g, " ").trim())
    .filter(Boolean);

  let location = "";
  let sector = -1;
  let filesDecoded = -1;
  let playTime = "";
  let playTimeSec = -1;

  for (const line of lines) {
    const timeMatch = line.match(/(\d{1,3}):(\d{2}):(\d{2})/);
    if (timeMatch) {
      const h = Number(timeMatch[1]), m = Number(timeMatch[2]), sec = Number(timeMatch[3]);
      playTime = `${String(h).padStart(2, "0")}:${String(m).padStart(2, "0")}:${String(sec).padStart(2, "0")}`;
      playTimeSec = h * 3600 + m * 60 + sec;
      continue;
    }
    const secMatch = line.match(/(?:SECTOR|SETTORE|SECTEUR|SEKTOR)\s*(\d+)/i);
    if (secMatch && sector < 0) sector = Number(secMatch[1]);
    if (!secMatch && filesDecoded < 0) {
      const countMatch = line.match(/^[^:]+:\s*(\d+)\s*$/);
      if (countMatch) {
        filesDecoded = Number(countMatch[1]);
        continue;
      }
    }
    if (!location) location = line;
    else if (location.endsWith(":") || !line.includes(":")) location += " " + line;
  }

  const dir = sfo?.savedataDirectory || "";
  const looksCa2 = dir.startsWith("ULES00718") || dir.startsWith("ULUS10249")
    || /contagion/i.test(sfo?.gameTitle || "")
    || (dataBytes && dataBytes.length >= 16 && dataBytes[0] === 0 && dataBytes[1] === 0 && dataBytes[2] === 2 && dataBytes[3] === 0 && dataBytes[5] === 0x74);
  const ca2 = looksCa2 ? parseContagionProfile(dataBytes) : { playerName: "", missionsUnlocked: -1, videosUnlocked: -1 };
  if (location.toLowerCase() === "profile") location = "";

  return {
    game: looksCa2 ? "Coded Arms: Contagion" : "Coded Arms",
    slot: dir || (looksCa2 ? "ULES00718PROFILE.P00" : "ULES00124000"),
    fileName: looksCa2 ? "PROFILE.SAV" : "CODED.ARM",
    playerName: sfo?.title || ca2.playerName || (looksCa2 ? "Agent" : "NewData"),
    location,
    sector,
    filesDecoded,
    playTime,
    playTimeSec,
    jackInTime: playTime,
    missionsUnlocked: ca2.missionsUnlocked,
    videosUnlocked: ca2.videosUnlocked,
    detail: lines.join("\n"),
    echoesSeen: 0,
    echoesAvenged: 0,
    echoesShared: 0,
    updatedAt: savedAt ? new Date(savedAt).toISOString() : "",
    sizeBytes: dataBytes?.length || 0,
  };
}

async function sha256Hex(bytes) {
  const hash = new Uint8Array(await crypto.subtle.digest("SHA-256", bytes));
  return [...hash].map((b) => b.toString(16).padStart(2, "0")).join("");
}

function computeDelta(before, after) {
  if (!after) return null;
  if (!before) return { isPureUpgrade: true, regressions: [], identical: false, gameMismatch: false };
  const identical = Boolean(before.sha256 && before.sha256 === after.sha256);
  const gameMismatch = Boolean(before.game && after.game && before.game !== after.game);
  const delta = {
    identical,
    gameMismatch,
    regressions: [],
    isPureUpgrade: false,
    hasPlayTimeDelta: false,
    playTimeDeltaSec: 0,
    hasFilesDelta: false,
    filesDelta: 0,
    hasSectorDelta: false,
    sectorDelta: 0,
    hasMissionsDelta: false,
    missionsDelta: 0,
    newerByTimestamp: false,
  };
  if (identical || gameMismatch) return delta;

  let hasMetric = false;
  let hasGain = false;
  if (before.playTimeSec >= 0 && after.playTimeSec >= 0) {
    hasMetric = true;
    delta.hasPlayTimeDelta = true;
    delta.playTimeDeltaSec = after.playTimeSec - before.playTimeSec;
    if (delta.playTimeDeltaSec > 0) hasGain = true;
    else if (delta.playTimeDeltaSec < 0) delta.regressions.push(`${formatSignedDuration(delta.playTimeDeltaSec)} playtime`);
  }
  if (before.filesDecoded >= 0 && after.filesDecoded >= 0) {
    hasMetric = true;
    delta.hasFilesDelta = true;
    delta.filesDelta = after.filesDecoded - before.filesDecoded;
    if (delta.filesDelta > 0) hasGain = true;
    else if (delta.filesDelta < 0) delta.regressions.push(`${delta.filesDelta} files decoded`);
  }
  if (before.sector >= 0 && after.sector >= 0) {
    hasMetric = true;
    delta.hasSectorDelta = true;
    delta.sectorDelta = after.sector - before.sector;
    if (delta.sectorDelta > 0) hasGain = true;
    else if (delta.sectorDelta < 0) delta.regressions.push(`${delta.sectorDelta} sector`);
  }
  if (before.missionsUnlocked >= 0 && after.missionsUnlocked >= 0) {
    hasMetric = true;
    delta.hasMissionsDelta = true;
    delta.missionsDelta = after.missionsUnlocked - before.missionsUnlocked;
    if (delta.missionsDelta > 0) hasGain = true;
    else if (delta.missionsDelta < 0) delta.regressions.push(`${delta.missionsDelta} missions`);
  }
  if (before.updatedAt && after.updatedAt) {
    const t0 = Date.parse(before.updatedAt), t1 = Date.parse(after.updatedAt);
    if (!Number.isNaN(t0) && !Number.isNaN(t1) && t1 > t0) {
      delta.newerByTimestamp = true;
      if (!hasMetric) hasGain = true;
    }
  }
  delta.isPureUpgrade = delta.regressions.length === 0 && hasGain;
  return delta;
}

function escHtml(s) {
  return String(s == null ? "" : s).replace(/[&<>"]/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" }[c]));
}

function renderCard(element, title, s, delta) {
  let statusPill = "";
  if (delta) {
    if (delta.gameMismatch) statusPill = '<span class="mc-pill mc-delta-neg">DIFFERENT GAME</span>';
    else if (delta.identical) statusPill = '<span class="mc-pill mc-delta-pos">IN SYNC</span>';
    else if (delta.isPureUpgrade) statusPill = '<span class="mc-pill mc-delta-pos">NEWER</span>';
    else if (delta.regressions?.length) statusPill = '<span class="mc-pill mc-delta-neg">OLDER</span>';
  }
  if (!s) {
    element.innerHTML = `<div class="mc-card-head"><b>${escHtml(title)}</b>${statusPill}</div><div class="mc-none">No save found yet.</div>`;
    return;
  }
  const when = s.updatedAt ? new Date(s.updatedAt).toLocaleString() : "";
  const subParts = [when ? `Saved: ${when}` : "", s.slot || ""].filter(Boolean).join(" · ");
  const player = s.playerName || (s.game === "Coded Arms: Contagion" ? "Agent" : "NewData");
  const tag = s.game === "Coded Arms: Contagion" ? "CONTAGION" : "CODED ARMS";
  const rows = [];
  if (s.location) {
    const secBadge = delta?.hasSectorDelta && delta.sectorDelta !== 0
      ? `<span class="mc-pill ${delta.sectorDelta > 0 ? "mc-delta-pos" : "mc-delta-neg"}">${delta.sectorDelta > 0 ? "+" : ""}${delta.sectorDelta} sector</span>`
      : "";
    rows.push(`<div class="mc-loc-row"><span class="mc-loc-box">${escHtml(s.location)}</span>${secBadge}</div>`);
  }
  if (s.playTime) {
    const tBadge = delta?.hasPlayTimeDelta && delta.playTimeDeltaSec !== 0
      ? `<span class="mc-pill ${delta.playTimeDeltaSec > 0 ? "mc-delta-pos" : "mc-delta-neg"}">${escHtml(formatSignedDuration(delta.playTimeDeltaSec))}</span>`
      : "";
    rows.push(`<div class="mc-stat-row"><span>Jack in time</span><span class="mc-stat-right">${tBadge}<b>${escHtml(s.playTime)}</b></span></div>`);
  }
  if (s.filesDecoded >= 0) {
    const pct = Math.min(100, Math.round((s.filesDecoded * 100) / 75));
    const fBadge = delta?.hasFilesDelta && delta.filesDelta !== 0
      ? `<span class="mc-pill ${delta.filesDelta > 0 ? "mc-delta-pos" : "mc-delta-neg"}">${delta.filesDelta > 0 ? "+" : ""}${delta.filesDelta}</span>`
      : "";
    rows.push(`<div class="mc-stat-row"><span>Files decoded</span><span class="mc-stat-right">${fBadge}<b>${s.filesDecoded}</b></span></div>`
      + `<div class="mc-bar"><div style="width:${pct}%"></div></div>`);
  }
  if (s.missionsUnlocked >= 0) {
    const pct = Math.min(100, Math.round((s.missionsUnlocked * 100) / 14));
    const mBadge = delta?.hasMissionsDelta && delta.missionsDelta !== 0
      ? `<span class="mc-pill ${delta.missionsDelta > 0 ? "mc-delta-pos" : "mc-delta-neg"}">${delta.missionsDelta > 0 ? "+" : ""}${delta.missionsDelta}</span>`
      : "";
    rows.push(`<div class="mc-stat-row"><span>Missions unlocked</span><span class="mc-stat-right">${mBadge}<b>${s.missionsUnlocked} / 14</b></span></div>`
      + `<div class="mc-bar"><div style="width:${pct}%"></div></div>`);
  }
  if ((s.echoesSeen || 0) + (s.echoesAvenged || 0) + (s.echoesShared || 0) > 0) {
    rows.push(`<div class="mc-echoes">Online Echoes: ${s.echoesSeen || 0} seen · ${s.echoesAvenged || 0} avenged · ${s.echoesShared || 0} shared</div>`);
  }
  if (!rows.length) {
    rows.push(`<div class="mc-none">${escHtml(s.detail || `${s.fileName || "CODED.ARM"} (${s.sizeBytes || 0} bytes)`)}</div>`);
  }
  const foot = s.sizeBytes > 0 ? `<div class="mc-foot">${escHtml(s.fileName || "CODED.ARM")} · ${(s.sizeBytes / 1024).toFixed(1)} KB</div>` : "";
  element.innerHTML =
    `<div class="mc-card-head"><b>${escHtml(title)}</b>${statusPill}</div>`
    + (subParts ? `<div class="mc-sub">${escHtml(subParts)}</div>` : "")
    + `<div class="mc-profile-row"><strong>${escHtml(player)}</strong><span class="mc-pill">${tag}</span></div>`
    + rows.join("")
    + foot;
}

function describeBackup(s) {
  if (!s) return "backup";
  return [s.playerName, s.location, s.playTime].filter(Boolean).join(" · ") || `${s.fileName || "CODED.ARM"} (${s.sizeBytes || 0} bytes)`;
}

if (typeof window !== "undefined") {
  window.CodedArmsSaves = {
    normalizeFullwidth,
    parseCodedArmsSfo,
    parseContagionProfile,
    summarizeCodedArmsSave,
    formatSignedDuration,
    computeDelta,
    renderCard,
  };
  window.Hell2kMemoryCardConfig = {
    name: "coded2k5",
    saveDir: "/coded2k5/ms0/PSP/SAVEDATA/ULES00124000",
    saveFile: "CODED.ARM",
    relayUrl: document.documentElement.dataset.relayUrl,
    parser: {
      summarizeSave: (bytes, savedAt, sfoBytes) => summarizeCodedArmsSave(sfoBytes, bytes, savedAt),
      sha256Hex,
    },
    computeDelta,
    renderCard,
    describeBackup,
    onSaveReceived: () => location.reload(),
  };
}
if (typeof module !== "undefined") {
  module.exports = {
    normalizeFullwidth,
    parseCodedArmsSfo,
    parseContagionProfile,
    summarizeCodedArmsSave,
    formatSignedDuration,
    computeDelta,
  };
}
