// coded2k5 web portal controller: ISO 9660 streaming, OPFS cache, Region JIT runtime,
// unified FPS touch controls (auto-hiding on physical input), Smooth Aim, Memory Card E2EE Sync,
// and WaveData.bin BGM player. All storage keys are prefixed with "coded2k5".
"use strict";

const $ = (id) => document.getElementById(id);
const SETTINGS_KEY = "coded2k5-settings";
const GAMES = {
  ca1: {
    id: "ca1",
    name: "Coded Arms",
    opfsName: "coded2k5-disc.iso",
    discIds: ["ULES-00124", "ULUS-10019"],
    isoLabel: "Coded Arms ISO (ULES-00124 / ULUS-10019)",
  },
  ca2: {
    id: "ca2",
    name: "Coded Arms: Contagion",
    opfsName: "coded2k5-contagion.iso",
    discIds: ["ULES-00718", "ULUS-10249"],
    isoLabel: "Coded Arms: Contagion ISO (ULES-00718 / ULUS-10249)",
  },
};
const SUPPORTED_DISCS = [...GAMES.ca1.discIds, ...GAMES.ca2.discIds];

const defaults = {
  selectedGame: "ca1",
  rate: 60,
  smoothAim: true,
  invertY: false,
  aimSens: 1.0,
  skipIntro: false,
  counter: false,
  jit: true,
  scale: 0,
  startFs: false,
  muted: false,
  debugMode: new URLSearchParams(location.search).get("debug") === "1",
};

function loadSettings() {
  try {
    return { ...defaults, ...JSON.parse(localStorage.getItem(SETTINGS_KEY) || "{}") };
  } catch {
    return { ...defaults };
  }
}

const settings = loadSettings();
function saveSettings() {
  try { localStorage.setItem(SETTINGS_KEY, JSON.stringify(settings)); } catch {}
}

const logs = [];
function log(msg) {
  const line = `[${new Date().toISOString().slice(11, 19)}] ${msg}`;
  logs.push(line);
  if (logs.length > 400) logs.shift();
  const el = $("log");
  if (el) el.textContent = logs.join("\n");
}

function setStatus(text, isError = false) {
  const el = $("status");
  if (!el) return;
  el.textContent = text;
  el.classList.toggle("err", isError);
}

// ---- ISO 9660 reader (runs completely in browser, 0 bytes uploaded) ----
async function parseIso9660(file) {
  const pvdBuf = new Uint8Array(await file.slice(16 * 2048, 17 * 2048).arrayBuffer());
  if (String.fromCharCode(...pvdBuf.subarray(1, 6)) !== "CD001") {
    throw new Error("Not a valid ISO 9660 disc image.");
  }
  const view = new DataView(pvdBuf.buffer);
  const rootLba = view.getUint32(158, true);
  const rootSize = view.getUint32(166, true);
  const entries = [];

  async function walk(lba, size, prefix) {
    const buf = new Uint8Array(await file.slice(lba * 2048, lba * 2048 + size).arrayBuffer());
    const dv = new DataView(buf.buffer);
    let pos = 0;
    while (pos < buf.length) {
      const len = buf[pos];
      if (len === 0) {
        pos = (Math.floor(pos / 2048) + 1) * 2048;
        continue;
      }
      const flba = dv.getUint32(pos + 2, true);
      const fsize = dv.getUint32(pos + 10, true);
      const flags = buf[pos + 25];
      const nlen = buf[pos + 32];
      const rawName = String.fromCharCode(...buf.subarray(pos + 33, pos + 33 + nlen));
      pos += len;
      if (rawName === "\x00" || rawName === "\x01") continue;
      const name = rawName.split(";")[0];
      const full = prefix ? `${prefix}/${name}` : name;
      if (flags & 2) {
        await walk(flba, fsize, full);
      } else {
        entries.push({ path: full, lba: flba, size: fsize });
      }
    }
  }
  await walk(rootLba, rootSize, "");
  return entries;
}

const gameSlots = {
  ca1: { file: null, entries: [], discId: "" },
  ca2: { file: null, entries: [], discId: "" },
};
let activeGame = GAMES[settings.selectedGame] ? settings.selectedGame : "ca1";
let runtimeReady = false;
let running = false;
let inGameplay = false;
let audioCtx = null;
let audioNode = null;
const musicPlayer = window.KssMusicPlayer ? new window.KssMusicPlayer() : null;

function activeSlot() {
  return gameSlots[activeGame];
}

function updateGameSwitcherUi() {
  for (const key of ["ca1", "ca2"]) {
    const tab = $(`game-tab-${key}`);
    const badge = $(`game-badge-${key}`);
    const slot = gameSlots[key];
    if (tab) tab.setAttribute("aria-selected", String(key === activeGame));
    if (badge) {
      badge.textContent = slot.file ? (slot.discId || "Ready") : "No ISO";
      badge.classList.toggle("is-ready", Boolean(slot.file));
    }
  }
  const g = GAMES[activeGame];
  const slot = activeSlot();
  const label = $("iso-expected-label");
  if (label) label.textContent = g.isoLabel;
  if (!running && runtimeReady) {
    if (slot.file) {
      $("iso-status").textContent = `${slot.file.name} (${slot.discId || "PSP ISO"}) ready.`;
      $("dropzone").classList.add("has-file");
      $("step-drop").classList.add("is-done");
      $("ready-archive").textContent = `${g.name}: ${slot.file.name} (${slot.discId || "PSP"})`;
      $("btn-start").disabled = false;
      $("play-reason").textContent = `Ready to launch ${g.name}.`;
      setStageState("ready");
      setStatus(`Ready (${g.name})`);
    } else {
      $("iso-status").textContent = "Nothing selected yet.";
      $("dropzone").classList.remove("has-file");
      $("step-drop").classList.remove("is-done");
      $("btn-start").disabled = true;
      $("play-reason").textContent = `Choose your legal ${g.name} ISO first.`;
      setStageState("setup");
      setStatus(`Select ${g.name} ISO`);
    }
  }
}

function setActiveGame(gameKey) {
  if (!GAMES[gameKey] || running) return;
  activeGame = gameKey;
  settings.selectedGame = gameKey;
  saveSettings();
  updateGameSwitcherUi();
}

// ---- Touch & Physical Input State ----
let touchButtons = 0;
let touchLx = 128;
let touchLy = 128;
let pendingAimDx = 0;
let pendingAimDy = 0;
let touchVisible = true;
const keysDown = new Set();

function hideTouchOnPhysical() {
  if (!touchVisible) return;
  touchVisible = false;
  $("touch")?.classList.add("is-hidden");
}

function showTouch() {
  touchVisible = true;
  $("touch")?.classList.remove("is-hidden");
}

function setStageState(state) {
  const stage = $("stage");
  if (!stage) return;
  stage.dataset.state = state;
  $("loading-overlay").hidden = state !== "loading";
  $("onboarding-overlay").hidden = state !== "setup";
  $("ready-overlay").hidden = state !== "ready";
  $("ended-overlay").hidden = state !== "ended";
  $("touch").hidden = state !== "running";
  if (state === "setup" || state === "ready") {
    const slot = document.querySelector(`.play-row[data-slot="${state}"]`);
    const ctrl = $("play-control");
    if (slot && ctrl) slot.appendChild(ctrl);
  }
}

async function selectIso(file, saveToOpfs, forcedSlot = null) {
  try {
    setStatus("Inspecting ISO…");
    const entries = await parseIso9660(file);
    const umd = entries.find((e) => e.path === "UMD_DATA.BIN");
    let discId = "";
    if (umd) {
      const txt = new TextDecoder("ascii").decode(
        await file.slice(umd.lba * 2048, umd.lba * 2048 + Math.min(48, umd.size)).arrayBuffer()
      );
      discId = txt.split("|")[0].trim();
    }
    if (!entries.some((e) => e.path === "PSP_GAME/SYSDIR/BOOT.BIN")) {
      throw new Error("BOOT.BIN not found inside this ISO.");
    }

    // Auto-route ISO to the matching game slot by DISC_ID
    let targetSlot = forcedSlot || activeGame;
    if (GAMES.ca1.discIds.includes(discId)) targetSlot = "ca1";
    else if (GAMES.ca2.discIds.includes(discId)) targetSlot = "ca2";
    else if (discId && !SUPPORTED_DISCS.includes(discId)) {
      log(`Warning: disc ID ${discId} (expected ULES-00124/ULUS-10019 or ULES-00718/ULUS-10249)`);
    }

    gameSlots[targetSlot] = { file, entries, discId };
    if (!forcedSlot) {
      activeGame = targetSlot;
      settings.selectedGame = targetSlot;
      saveSettings();
    }

    if (saveToOpfs && navigator.storage?.getDirectory) {
      try {
        const root = await navigator.storage.getDirectory();
        const handle = await root.getFileHandle(GAMES[targetSlot].opfsName, { create: true });
        const writable = await handle.createWritable();
        await file.stream().pipeTo(writable);
        window.PageStorage?.protect();
      } catch (e) {
        log(`OPFS cache skipped: ${e.message}`);
      }
    }

    // Load WaveData.bin tracks into Soundtrack Player (Coded Arms 1)
    const wave = entries.find((e) => e.path === "PSP_GAME/USRDIR/SOUND/WaveData.bin");
    if (wave && musicPlayer) {
      const tracks = await musicPlayer.loadFromIso(async (off, len) => {
        const start = wave.lba * 2048 + off;
        return new Uint8Array(await file.slice(start, start + len).arrayBuffer());
      });
      const sel = $("bgm-track");
      if (sel && tracks.length) {
        sel.innerHTML = tracks.map((t, i) => `<option value="${i}">${t.title}</option>`).join("");
        $("bgm-play").disabled = false;
        $("bgm-stop").disabled = false;
      }
    }

    updateGameSwitcherUi();
  } catch (e) {
    setStatus(e.message, true);
    $("iso-status").textContent = e.message;
  }
}

class HttpRangeFile {
  constructor(url, name, size) {
    this.url = url;
    this.name = name;
    this.size = size;
  }
  slice(start, end) {
    const s = Math.max(0, Math.floor(start || 0));
    const e = Math.min(this.size, Math.floor(end == null ? this.size : end));
    const url = this.url;
    return {
      async arrayBuffer() {
        if (e <= s) return new ArrayBuffer(0);
        const res = await fetch(url, { headers: { Range: `bytes=${s}-${e - 1}` } });
        if (!res.ok) throw new Error(`HTTP ${res.status} reading bundled ISO`);
        return res.arrayBuffer();
      },
    };
  }
}

async function tryLoadBundledIsos() {
  try {
    const res = await fetch("bundled-isos.json", { cache: "no-store" });
    if (!res.ok) return false;
    const manifest = await res.json();
    let any = false;
    for (const key of ["ca1", "ca2"]) {
      const item = manifest?.[key];
      if (!item?.url || !item.size || gameSlots[key].file) continue;
      const rf = new HttpRangeFile(item.url, item.name || `${key}.iso`, Number(item.size));
      await selectIso(rf, false, key);
      any = true;
    }
    if (any) log("Private bundled ISOs detected (Coded Arms & Contagion)");
    return any;
  } catch {
    return false;
  }
}

async function tryLoadCachedIso() {
  if (!navigator.storage?.getDirectory) return false;
  let anyFound = false;
  try {
    const root = await navigator.storage.getDirectory();
    for (const key of ["ca1", "ca2"]) {
      try {
        const handle = await root.getFileHandle(GAMES[key].opfsName);
        const file = await handle.getFile();
        if (file.size > 0) {
          await selectIso(file, false, key);
          anyFound = true;
        }
      } catch {}
    }
  } catch {}
  if (!gameSlots[activeGame].file) {
    if (gameSlots.ca1.file) activeGame = "ca1";
    else if (gameSlots.ca2.file) activeGame = "ca2";
  }
  updateGameSwitcherUi();
  return anyFound;
}

async function startGame() {
  const slot = activeSlot();
  if (!slot.file || !runtimeReady || running) return;
  const g = GAMES[activeGame];
  try {
    setStatus(`Starting ${g.name}…`);
    window.PageStorage?.protect();
    if (settings.startFs) {
      $("stage").requestFullscreen?.().catch(() => {});
    }

    // Mount persistent IDBFS at /coded2k5/ms0 (or /coded2k5/ms0_debug in Debug Mode)
    const msRoot = settings.debugMode ? "/coded2k5/ms0_debug" : "/coded2k5/ms0";
    Module.FS.mkdirTree(msRoot);
    Module.FS.mount(Module.FS.filesystems.IDBFS, {}, msRoot);
    await new Promise((res) => Module.FS.syncfs(true, () => res()));
    if (settings.debugMode) log("Debug mode active: using isolated save root " + msRoot);
    refreshInlineMemoryCard(msRoot);

    // Write BOOT.BIN and disc manifest
    Module.FS.mkdirTree("/disc/PSP_GAME/SYSDIR");
    const bootEntry = slot.entries.find((e) => e.path === "PSP_GAME/SYSDIR/BOOT.BIN");
    const bootBytes = new Uint8Array(await slot.file.slice(bootEntry.lba * 2048, bootEntry.lba * 2048 + bootEntry.size).arrayBuffer());
    Module.FS.writeFile("/disc/PSP_GAME/SYSDIR/BOOT.BIN", bootBytes);

    const manifestLines = slot.entries.map((e) => `${e.path}\t${e.lba}\t${e.size}`).join("\n");
    Module.FS.writeFile("/disc.manifest", manifestLines);

    // Register disc range reader for WebFS
    const activeEntries = slot.entries;
    const activeFile = slot.file;
    window.coded2k5ReadRange = async (relPath, offset, length) => {
      const e = activeEntries.find((x) => x.path.toLowerCase() === relPath.toLowerCase());
      if (!e) return new Uint8Array(0);
      const start = e.lba * 2048 + offset;
      const end = Math.min(e.lba * 2048 + e.size, start + length);
      return new Uint8Array(await activeFile.slice(start, end).arrayBuffer());
    };

    // Start Web Audio worklet
    try {
      audioCtx = new AudioContext({ sampleRate: 44100 });
      await audioCtx.audioWorklet.addModule("audio.js");
      audioNode = new AudioWorkletNode(audioCtx, "game-sound", { outputChannelCount: [2] });
      audioNode.connect(audioCtx.destination);
    } catch (e) {
      log(`AudioWorklet fallback: ${e.message}`);
    }

    // Forward browser language to PSP system param (ULES-00124 supports En/Fr/De/Es/It)
    if (typeof Module._coded_set_language === "function") {
      const tag = (navigator.language || "en").slice(0, 2).toLowerCase();
      const map = { ja: 0, en: 1, fr: 2, es: 3, de: 4, it: 5, nl: 6, pt: 7, ru: 8, ko: 9, zh: 10 };
      Module._coded_set_language(map[tag] ?? 1);
    }
    const ok = Module._coded_start(1, 0, settings.jit ? 1 : 0, settings.skipIntro ? 1 : 0, settings.rate, settings.debugMode ? 1 : 0);
    if (!ok) throw new Error("Runtime failed to start.");
    Module._coded_smooth_aim(settings.smoothAim ? 1 : 0);
    if (settings.scale > 0) Module._coded_scale(settings.scale);

    running = true;
    setStageState("running");
    setStatus("Running");
    requestAnimationFrame(pollInputLoop);
  } catch (e) {
    setStatus(e.message, true);
    log(`Start error: ${e.message}`);
  }
}

function pollInputLoop() {
  if (!running) return;
  let buttons = touchButtons;
  let lx = touchLx - 128;
  let ly = touchLy - 128;
  let aimDx = pendingAimDx;
  let aimDy = pendingAimDy;
  pendingAimDx = 0;
  pendingAimDy = 0;

  // Keyboard
  if (inGameplay) {
    if (keysDown.has("KeyW")) ly = -127;
    if (keysDown.has("KeyS")) ly = 127;
    if (keysDown.has("KeyA")) lx = -127;
    if (keysDown.has("KeyD")) lx = 127;
    if (keysDown.has("Space")) buttons |= 0x100;
    if (keysDown.has("ControlLeft")) buttons |= 0x200;
    if (keysDown.has("KeyZ")) buttons |= 0x10;
    if (keysDown.has("KeyR")) buttons |= 0x40;
    if (keysDown.has("KeyQ")) buttons |= 0x80;
    if (keysDown.has("KeyE")) buttons |= 0x20;
    if (keysDown.has("Tab") || keysDown.has("KeyM")) buttons |= 0x1;
    if (keysDown.has("Enter")) buttons |= 0x8;
    const kt = 0.045 * settings.aimSens;
    if (keysDown.has("ArrowLeft")) aimDx += kt;
    if (keysDown.has("ArrowRight")) aimDx -= kt;
    if (keysDown.has("ArrowUp")) aimDy -= kt * 0.75;
    if (keysDown.has("ArrowDown")) aimDy += kt * 0.75;
  } else {
    if (keysDown.has("ArrowUp") || keysDown.has("KeyW")) buttons |= 0x10;
    if (keysDown.has("ArrowDown") || keysDown.has("KeyS")) buttons |= 0x40;
    if (keysDown.has("ArrowLeft") || keysDown.has("KeyA")) buttons |= 0x80;
    if (keysDown.has("ArrowRight") || keysDown.has("KeyD")) buttons |= 0x20;
    if (keysDown.has("Enter") || keysDown.has("KeyZ") || keysDown.has("Space")) buttons |= 0x4000;
    if (keysDown.has("Backspace") || keysDown.has("KeyX")) buttons |= 0x2000;
    if (keysDown.has("Escape")) buttons |= 0x1000;
    if (keysDown.has("KeyP")) buttons |= 0x8;
  }

  // Gamepad (dual-stick Smooth Aim + auto-hide touch)
  const pads = navigator.getGamepads ? navigator.getGamepads() : [];
  let padName = "";
  for (const gp of pads) {
    if (!gp) continue;
    padName = gp.id.split("(")[0].trim();
    const b = (i) => gp.buttons[i]?.pressed;
    let used = false;
    if (b(12)) { buttons |= 0x10; used = true; }
    if (b(13)) { buttons |= 0x40; used = true; }
    if (b(14)) { buttons |= 0x80; used = true; }
    if (b(15)) { buttons |= 0x20; used = true; }
    if (b(0)) { buttons |= 0x4000; used = true; }
    if (b(1)) { buttons |= 0x2000; used = true; }
    if (b(2)) { buttons |= 0x8000; used = true; }
    if (b(3)) { buttons |= 0x1000; used = true; }
    if (b(4) || b(6)) { buttons |= 0x100; used = true; }
    if (b(5) || b(7)) { buttons |= 0x200; used = true; }
    if (b(9)) { buttons |= 0x8; used = true; }
    if (b(8)) { buttons |= 0x1; used = true; }
    if (Math.abs(gp.axes[0]) > 0.14) { lx = Math.round(gp.axes[0] * 127); used = true; }
    if (Math.abs(gp.axes[1]) > 0.14) { ly = Math.round(gp.axes[1] * 127); used = true; }
    const rx = gp.axes[2] || 0;
    const ry = gp.axes[3] || 0;
    const mag = Math.hypot(rx, ry);
    if (mag > 0.14) {
      const norm = (mag - 0.14) / 0.86;
      const curve = norm * norm * 0.065 * settings.aimSens;
      aimDx -= (rx / mag) * curve;
      aimDy += (ry / mag) * curve * 0.78;
      used = true;
    }
    if (used) hideTouchOnPhysical();
    break;
  }
  const pill = $("gamepad-pill");
  if (pill) pill.textContent = padName ? `Gamepad: ${padName}` : "";

  Module._coded_pad(
    buttons,
    Math.max(0, Math.min(255, lx + 128)),
    Math.max(0, Math.min(255, ly + 128)),
    aimDx,
    aimDy,
    settings.invertY ? 1 : 0
  );
  requestAnimationFrame(pollInputLoop);
}

// ---- Unified FPS Touch Wiring ----
function initTouchControls() {
  const touchRoot = $("touch");
  if (!touchRoot) return;

  touchRoot.addEventListener("pointerdown", () => {
    if (!touchVisible) showTouch();
  }, true);

  $("show-buttons")?.addEventListener("click", showTouch);

  // Buttons (including aim-while-firing on FIRE!)
  const activeAimPointers = new Map();
  for (const btn of touchRoot.querySelectorAll(".touch-btn")) {
    const mask = parseInt(btn.dataset.button, 16);
    const aimDrag = btn.dataset.aimDrag === "1";
    btn.addEventListener("pointerdown", (e) => {
      e.preventDefault();
      btn.setPointerCapture(e.pointerId);
      touchButtons |= mask;
      btn.classList.add("is-down");
      if (aimDrag) activeAimPointers.set(e.pointerId, { x: e.clientX, y: e.clientY });
    });
    btn.addEventListener("pointermove", (e) => {
      if (!aimDrag || !activeAimPointers.has(e.pointerId)) return;
      const prev = activeAimPointers.get(e.pointerId);
      const dx = e.clientX - prev.x;
      const dy = e.clientY - prev.y;
      activeAimPointers.set(e.pointerId, { x: e.clientX, y: e.clientY });
      pendingAimDx -= dx * 0.006 * settings.aimSens;
      pendingAimDy += dy * 0.006 * settings.aimSens;
    });
    const up = (e) => {
      touchButtons &= ~mask;
      btn.classList.remove("is-down");
      activeAimPointers.delete(e.pointerId);
    };
    btn.addEventListener("pointerup", up);
    btn.addEventListener("pointercancel", up);
  }

  // Full-screen smooth aim touch-drag zone (anywhere outside the left stick and buttons)
  const aimZone = $("touch-aim");
  aimZone?.addEventListener("pointerdown", (e) => {
    e.preventDefault();
    aimZone.setPointerCapture(e.pointerId);
    activeAimPointers.set(e.pointerId, { x: e.clientX, y: e.clientY });
  });
  aimZone?.addEventListener("pointermove", (e) => {
    if (!activeAimPointers.has(e.pointerId)) return;
    const prev = activeAimPointers.get(e.pointerId);
    const dx = e.clientX - prev.x;
    const dy = e.clientY - prev.y;
    activeAimPointers.set(e.pointerId, { x: e.clientX, y: e.clientY });
    pendingAimDx -= dx * 0.006 * settings.aimSens;
    pendingAimDy += dy * 0.006 * settings.aimSens;
  });
  const endAim = (e) => activeAimPointers.delete(e.pointerId);
  aimZone?.addEventListener("pointerup", endAim);
  aimZone?.addEventListener("pointercancel", endAim);

  // Left virtual analog stick
  const stick = $("stick");
  const knob = stick?.querySelector("i");
  let stickId = null;
  stick?.addEventListener("pointerdown", (e) => {
    e.preventDefault();
    stick.setPointerCapture(e.pointerId);
    stickId = e.pointerId;
    moveStick(e);
  });
  stick?.addEventListener("pointermove", (e) => {
    if (e.pointerId === stickId) moveStick(e);
  });
  const endStick = (e) => {
    if (e.pointerId !== stickId) return;
    stickId = null;
    touchLx = 128;
    touchLy = 128;
    if (knob) knob.style.transform = "";
  };
  stick?.addEventListener("pointerup", endStick);
  stick?.addEventListener("pointercancel", endStick);

  function moveStick(e) {
    const r = stick.getBoundingClientRect();
    const cx = r.left + r.width / 2;
    const cy = r.top + r.height / 2;
    const maxR = r.width * 0.42;
    let dx = e.clientX - cx;
    let dy = e.clientY - cy;
    const d = Math.hypot(dx, dy);
    if (d > maxR) { dx = (dx / d) * maxR; dy = (dy / d) * maxR; }
    if (knob) knob.style.transform = `translate(${dx}px, ${dy}px)`;
    touchLx = Math.round(128 + (dx / maxR) * 127);
    touchLy = Math.round(128 + (dy / maxR) * 127);
  }
}

function refreshInlineMemoryCard(msRoot) {
  const card = $("mc-inline-status");
  if (!card || !window.Module?.FS) return;
  const saveDir = `${msRoot}/PSP/SAVEDATA`;
  const rows = [];
  try {
    for (const name of Module.FS.readdir(saveDir)) {
      if (name === "." || name === "..") continue;
      if (!/^(ULES00124|ULUS10019|ULES00718|ULUS10249)/.test(name)) continue;
      const dir = `${saveDir}/${name}`;
      let sfoBytes = null;
      let dataBytes = null;
      try { sfoBytes = Module.FS.readFile(`${dir}/PARAM.SFO`); } catch {}
      try { dataBytes = Module.FS.readFile(`${dir}/CODED.ARM`); } catch {}
      if (!dataBytes) { try { dataBytes = Module.FS.readFile(`${dir}/PROFILE.SAV`); } catch {} }
      if (!sfoBytes && !dataBytes) continue;
      const sum = window.CodedArmsSaves?.summarizeCodedArmsSave(sfoBytes, dataBytes);
      if (sum) {
        rows.push(`<div class="mc-slot"><b>${sum.playerName}</b> · <span>${name}</span><div>${sum.location}${sum.jackInTime ? ` · ${sum.jackInTime}` : ""}</div></div>`);
      }
    }
  } catch {}
  let asyncHtml = "";
  try {
    const raw = Module.FS.readFile(`${saveDir}/CODED_ASYNC.JSON`, { encoding: "utf8" });
    const a = JSON.parse(raw);
    const mode = a.onlineEnabled ? "● ONLINE" : "OFFLINE";
    asyncHtml = `<div class="mc-slot"><b>Async Network: ${mode}${a.monthId ? ` · ${a.monthId}` : ""}</b><div>Echoes seen: ${a.echoesSeen || 0} · Avenged: ${a.echoesAvenged || 0} · Shared: ${a.echoesShared || 0}</div></div>`;
  } catch {}
  card.innerHTML = `<div class="mc-card-head"><b>Browser Memory Card</b></div>` +
    (rows.length ? rows.join("") : `<div class="mc-none">No Coded Arms save slots found yet.</div>`) +
    asyncHtml;
}

// ---- Emscripten Module callbacks ----
let fpsFrames = 0;
let fpsLast = performance.now();

window.Module = {
  onProgramReady(ver) {
    runtimeReady = true;
    $("version-badge").textContent = ver;
    log(`coded2k5 ${ver} WebAssembly ready`);
    tryLoadCachedIso()
      .then(() => tryLoadBundledIsos())
      .then(() => {
        updateGameSwitcherUi();
      });
  },
  onVblank(_cpuMs, _gpuMs, _flips, _rate, gameplayFlag, asyncOnlineFlag) {
    const nowGameplay = gameplayFlag !== 0;
    if (nowGameplay !== inGameplay) {
      inGameplay = nowGameplay;
      const t = $("touch");
      if (t) t.dataset.mode = inGameplay ? "gameplay" : "menu";
    }
    const pill = $("online-pill");
    if (pill) pill.hidden = !asyncOnlineFlag;
    fpsFrames++;
    const now = performance.now();
    if (now - fpsLast >= 1000) {
      const hz = Math.round((fpsFrames * 1000) / (now - fpsLast));
      $("fps").textContent = settings.counter ? `${hz} Hz` : "";
      fpsFrames = 0;
      fpsLast = now;
    }
  },
  async onAsyncHttp(reqId, method, path, body) {
    const base = (document.documentElement.dataset.asyncUrl || "").replace(/\/+$/, "");
    const deliver = (status, text) => {
      if (!Module._coded_async_response || !Module._malloc || !Module.stringToUTF8) return;
      const str = String(text || "");
      const len = Module.lengthBytesUTF8(str) + 1;
      const ptr = Module._malloc(len);
      if (!ptr) return;
      try {
        Module.stringToUTF8(str, ptr, len);
        Module._coded_async_response(reqId, status, ptr);
      } finally {
        Module._free(ptr);
      }
    };
    if (!base) {
      deliver(0, "");
      return;
    }
    const ctrl = new AbortController();
    const timer = setTimeout(() => ctrl.abort(), 4000);
    try {
      const init = {
        method: method || "GET",
        headers: { Accept: "application/json" },
        signal: ctrl.signal,
      };
      if (init.method === "POST") {
        init.headers["Content-Type"] = "application/json";
        init.body = body || "";
      }
      const res = await fetch(base + path, init);
      const txt = await res.text();
      deliver(res.status, txt);
    } catch {
      deliver(0, "");
    } finally {
      clearTimeout(timer);
    }
  },
  onSound(pcm16) {
    if (!audioNode || settings.muted) return;
    const f32 = new Float32Array(pcm16.length);
    for (let i = 0; i < pcm16.length; i++) f32[i] = pcm16[i] / 32768;
    audioNode.port.postMessage(f32);
  },
  onGameStopped(reason) {
    running = false;
    $("ended-reason").textContent = reason || "Session ended.";
    setStageState("ended");
    setStatus("Stopped");
    log(`Stopped: ${reason}`);
  },
};

// ---- UI Initialization ----
document.addEventListener("DOMContentLoaded", () => {
  window.PageStorage?.refresh();
  initTouchControls();

  // Feature notices
  const notice = $("portal-notice");
  const noticeText = $("portal-notice-text");
  if (/Firefox/i.test(navigator.userAgent)) {
    noticeText.textContent = "Firefox can run WebGL2 slower than Chromium browsers. For best speed, try a Chromium browser or the native build.";
    notice.hidden = false;
  } else if (/Android|iPhone|iPad/i.test(navigator.userAgent)) {
    noticeText.textContent = "For 60 Hz ARM64 JIT speed and lower battery drain on Android, try the native APK from Download Native below.";
    notice.hidden = false;
  }
  $("portal-notice-close")?.addEventListener("click", () => { notice.hidden = true; });

  // Dual-game selector tabs
  $("game-tab-ca1")?.addEventListener("click", () => setActiveGame("ca1"));
  $("game-tab-ca2")?.addEventListener("click", () => setActiveGame("ca2"));

  // Dropzone & ISO picker
  const dropzone = $("dropzone");
  const fileInput = $("file");
  dropzone?.addEventListener("click", () => fileInput.click());
  dropzone?.addEventListener("dragover", (e) => { e.preventDefault(); dropzone.classList.add("drag-over"); });
  dropzone?.addEventListener("dragleave", () => dropzone.classList.remove("drag-over"));
  dropzone?.addEventListener("drop", (e) => {
    e.preventDefault();
    dropzone.classList.remove("drag-over");
    const f = e.dataTransfer?.files?.[0];
    if (f) selectIso(f, $("remember").checked);
  });
  fileInput?.addEventListener("change", () => {
    if (fileInput.files?.[0]) selectIso(fileInput.files[0], $("remember").checked);
    fileInput.value = "";
  });
  $("btn-clear-iso")?.addEventListener("click", async () => {
    try {
      const root = await navigator.storage.getDirectory();
      await root.removeEntry(GAMES[activeGame].opfsName);
    } catch {}
    gameSlots[activeGame] = { file: null, entries: [], discId: "" };
    updateGameSwitcherUi();
  });

  $("btn-start")?.addEventListener("click", startGame);
  $("play-again")?.addEventListener("click", () => location.reload());

  // Stage bar actions
  $("scale").value = String(settings.scale);
  $("scale").addEventListener("change", (e) => {
    settings.scale = Number(e.target.value);
    saveSettings();
    if (running) Module._coded_scale(settings.scale);
  });
  $("sound").addEventListener("click", () => {
    settings.muted = !settings.muted;
    $("sound").textContent = settings.muted ? "Unmute" : "Mute";
    saveSettings();
  });
  $("touch-toggle").addEventListener("click", () => {
    if (touchVisible) hideTouchOnPhysical();
    else showTouch();
  });
  $("fullscreen").addEventListener("click", () => {
    if (document.fullscreenElement) document.exitFullscreen();
    else $("stage").requestFullscreen?.();
  });

  const syncRateUi = () => {
    $("rate").value = String(settings.rate);
    const btn = $("fps-toggle");
    if (btn) btn.textContent = settings.rate > 30 ? "60 FPS" : "Orig FPS";
  };
  const setRate = (nextRate) => {
    settings.rate = nextRate > 30 ? 60 : 30;
    saveSettings();
    syncRateUi();
    if (running) Module._coded_rate(settings.rate);
  };
  syncRateUi();
  $("fps-toggle")?.addEventListener("click", () => setRate(settings.rate > 30 ? 30 : 60));

  // Extra Options modal (60 FPS preselected!)
  $("smooth-aim").checked = settings.smoothAim;
  $("invert-y").checked = settings.invertY;
  $("aim-sens").value = String(settings.aimSens);
  $("skip-intro").checked = settings.skipIntro;
  $("counter").checked = settings.counter;
  $("debug-mode").checked = settings.debugMode;
  $("jit").checked = settings.jit;
  $("start-fullscreen").checked = settings.startFs;

  $("options-btn").addEventListener("click", () => { $("options-modal").hidden = false; });
  $("opt-close").addEventListener("click", () => { $("options-modal").hidden = true; });
  $("rate").addEventListener("change", (e) => setRate(Number(e.target.value)));
  $("smooth-aim").addEventListener("change", (e) => {
    settings.smoothAim = e.target.checked;
    saveSettings();
    if (running) Module._coded_smooth_aim(settings.smoothAim ? 1 : 0);
  });
  $("invert-y").addEventListener("change", (e) => { settings.invertY = e.target.checked; saveSettings(); });
  $("aim-sens").addEventListener("input", (e) => { settings.aimSens = Number(e.target.value); saveSettings(); });
  $("skip-intro").addEventListener("change", (e) => { settings.skipIntro = e.target.checked; saveSettings(); });
  $("counter").addEventListener("change", (e) => { settings.counter = e.target.checked; saveSettings(); });
  $("debug-mode").addEventListener("change", (e) => { settings.debugMode = e.target.checked; saveSettings(); });
  $("jit").addEventListener("change", (e) => {
    settings.jit = e.target.checked;
    saveSettings();
    if (running) Module._coded_jit(settings.jit ? 1 : 0);
  });
  $("start-fullscreen").addEventListener("change", (e) => { settings.startFs = e.target.checked; saveSettings(); });

  // BGM Player buttons
  $("bgm-play")?.addEventListener("click", () => {
    const idx = Number($("bgm-track").value);
    if (!Number.isNaN(idx)) musicPlayer?.play(idx);
  });
  $("bgm-stop")?.addEventListener("click", () => musicPlayer?.stop());

  // Memory Card tabs
  for (const tab of document.querySelectorAll(".tab[role='tab']")) {
    tab.addEventListener("click", () => {
      for (const t of document.querySelectorAll(".tab[role='tab']")) {
        const active = t === tab;
        t.setAttribute("aria-selected", String(active));
        t.tabIndex = active ? 0 : -1;
        $(t.getAttribute("aria-controls")).hidden = !active;
      }
    });
  }

  // Memory Card E2EE Sync is configured via window.Hell2kMemoryCardConfig in saves.js
  $("memory-card-btn")?.addEventListener("click", () => { $("mc-modal").hidden = false; });
  $("mc-close")?.addEventListener("click", () => { $("mc-modal").hidden = true; });

  // Keyboard & pointer lock for FPS Smooth Aim
  const canvas = $("canvas");
  canvas?.addEventListener("click", () => {
    if (running && inGameplay && document.pointerLockElement !== canvas) {
      canvas.requestPointerLock?.();
    }
  });
  document.addEventListener("mousemove", (e) => {
    if (document.pointerLockElement === canvas && running && inGameplay) {
      pendingAimDx -= e.movementX * 0.0032 * settings.aimSens;
      pendingAimDy += e.movementY * 0.0032 * settings.aimSens;
    }
  });
  window.addEventListener("keydown", (e) => {
    if (!running) return;
    if (e.code === "F4") {
      e.preventDefault();
      Module._coded_toggle_async_screen?.();
      return;
    }
    if (e.code === "F5") {
      e.preventDefault();
      setRate(settings.rate > 30 ? 30 : 60);
      return;
    }
    keysDown.add(e.code);
    hideTouchOnPhysical();
    if (["Space", "ArrowUp", "ArrowDown", "ArrowLeft", "ArrowRight", "Tab"].includes(e.code)) {
      e.preventDefault();
    }
  });
  window.addEventListener("keyup", (e) => keysDown.delete(e.code));

  // Copy diagnostics
  $("copy-diag")?.addEventListener("click", () => {
    const diag = `coded2k5 ${$("version-badge").textContent}\nUA: ${navigator.userAgent}\nSettings: ${JSON.stringify(settings)}\n\n${logs.join("\n")}`;
    navigator.clipboard?.writeText(diag);
  });
});

// Load Emscripten runtime script
const s = document.createElement("script");
s.src = "coded2k5.js";
document.body.appendChild(s);
