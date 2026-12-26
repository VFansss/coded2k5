// Clean-room KSS Wave Link Data ("WaveData.bin") stereo VAG ADPCM music player.
// Reads tracks strictly from the player's own loaded ISO in memory (0 bytes of game audio shipped).
"use strict";

const VAG_F0 = [0, 60 / 64, 115 / 64, 98 / 64, 122 / 64];
const VAG_F1 = [0, 0, -52 / 64, -55 / 64, -60 / 64];
const TRACK_TITLES = {
  1: "Track 01 — Title & Terminal",
  2: "Track 02 — Sector 01 (Base)",
  3: "Track 03 — Sector 02 (City)",
  4: "Track 04 — Sector 03 (Ruins)",
  5: "Track 05 — Infinity / Boss",
};

function scanKssTracks(headerBytes) {
  const tracks = [];
  if (!headerBytes || headerBytes.length < 0x100) return tracks;
  const magic = String.fromCharCode(...headerBytes.subarray(0, 18));
  if (magic !== "KSS Wave Link Data") return tracks;
  const view = new DataView(headerBytes.buffer, headerBytes.byteOffset, headerBytes.byteLength);
  for (let i = 0; i < 64; i++) {
    const off = 0x40 + i * 16;
    if (off + 16 > headerBytes.length) break;
    const dataOff = view.getUint32(off, true);
    const dataSize = view.getUint32(off + 4, true);
    const flagsCnt = view.getUint32(off + 8, true);
    if (dataOff === 0 && dataSize === 0) break;
    if ((flagsCnt & 0xffff) === 2 && dataSize > 0x20000) {
      tracks.push({
        bank: i,
        title: TRACK_TITLES[i] || `BGM Track ${i}`,
        offset: dataOff,
        size: dataSize,
      });
    }
  }
  return tracks;
}

function decodeVagChannel(bytes) {
  const blocks = Math.floor(bytes.length / 16);
  const out = new Float32Array(blocks * 28);
  let h1 = 0, h2 = 0;
  for (let b = 0; b < blocks; b++) {
    const base = b * 16;
    const shift = bytes[base] & 0x0f;
    const pred = Math.min((bytes[base] >> 4) & 0x0f, 4);
    const f0 = VAG_F0[pred];
    const f1 = VAG_F1[pred];
    const scale = 1 / (1 << shift);
    for (let i = 0; i < 14; i++) {
      const byte = bytes[base + 2 + i];
      for (let n = 0; n < 2; n++) {
        let nib = n === 0 ? (byte & 0x0f) : (byte >> 4);
        if (nib >= 8) nib -= 16;
        const s = (nib << 12) * scale + h1 * f0 + h2 * f1;
        h2 = h1;
        h1 = s;
        out[b * 28 + i * 2 + n] = Math.max(-1, Math.min(1, s / 32768));
      }
    }
  }
  return out;
}

class KssMusicPlayer {
  constructor() {
    this.ctx = null;
    this.source = null;
    this.tracks = [];
    this.readWaveSlice = null;
    this.playing = false;
  }

  async loadFromIso(readSliceFn) {
    this.readWaveSlice = readSliceFn;
    const hdr = await readSliceFn(0, 0x500);
    this.tracks = scanKssTracks(hdr);
    return this.tracks;
  }

  stop() {
    if (this.source) {
      try { this.source.stop(); } catch {}
      this.source.disconnect();
      this.source = null;
    }
    this.playing = false;
  }

  async play(trackIndex) {
    this.stop();
    const track = this.tracks[trackIndex];
    if (!track || !this.readWaveSlice) return false;
    const raw = await this.readWaveSlice(track.offset, track.size);
    const half = Math.floor(raw.length / 32) * 16;
    const left = decodeVagChannel(raw.subarray(0, half));
    const right = decodeVagChannel(raw.subarray(half, half * 2));
    if (!this.ctx) this.ctx = new AudioContext({ sampleRate: 22050 });
    if (this.ctx.state === "suspended") await this.ctx.resume();
    const buf = this.ctx.createBuffer(2, Math.min(left.length, right.length), 22050);
    buf.getChannelData(0).set(left.subarray(0, buf.length));
    buf.getChannelData(1).set(right.subarray(0, buf.length));
    const src = this.ctx.createBufferSource();
    src.buffer = buf;
    src.loop = true;
    src.connect(this.ctx.destination);
    src.start();
    this.source = src;
    this.playing = true;
    return true;
  }
}

if (typeof window !== "undefined") window.KssMusicPlayer = KssMusicPlayer;
if (typeof module !== "undefined") module.exports = { scanKssTracks, decodeVagChannel };
