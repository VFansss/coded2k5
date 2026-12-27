// Deterministic monthly cycle & rotating procedural seed derivation.
// Must remain bit-identical to src/core/async_protocol.cpp.

export type GameId = 'ca1' | 'ca2';

const CROCKFORD = '0123456789ABCDEFGHJKMNPQRSTVWXYZ';

/** FNV-1a 32-bit hash over UTF-8 bytes. */
export function fnv1a32(text: string): number {
  let h = 0x811c9dc5;
  for (let i = 0; i < text.length; i++) {
    h ^= text.charCodeAt(i) & 0xff;
    h = Math.imul(h, 0x01000193) >>> 0;
  }
  return h >>> 0;
}

/** Murmur3 32-bit avalanche finalizer (unsigned 32-bit). */
export function mix32(x: number): number {
  let h = x >>> 0;
  h ^= h >>> 16;
  h = Math.imul(h, 0x85ebca6b) >>> 0;
  h ^= h >>> 13;
  h = Math.imul(h, 0xc2b2ae35) >>> 0;
  h ^= h >>> 16;
  return h >>> 0;
}

/** UTC calendar month identifier "YYYY-MM". */
export function monthIdFromMs(nowMs: number): string {
  const d = new Date(nowMs);
  const y = d.getUTCFullYear();
  const m = String(d.getUTCMonth() + 1).padStart(2, '0');
  return `${y}-${m}`;
}

/** UTC calendar day identifier "YYYY-MM-DD". */
export function dayIdFromMs(nowMs: number): string {
  const d = new Date(nowMs);
  const y = d.getUTCFullYear();
  const m = String(d.getUTCMonth() + 1).padStart(2, '0');
  const day = String(d.getUTCDate()).padStart(2, '0');
  return `${y}-${m}-${day}`;
}

export function isValidMonthId(monthId: string): boolean {
  if (!/^\d{4}-\d{2}$/.test(monthId)) return false;
  const month = Number(monthId.slice(5, 7));
  return month >= 1 && month <= 12;
}

/** UTC epoch ms when `monthId` rolls over (1st of next month 00:00:00.000Z). */
export function monthExpiresAtMs(monthId: string): number {
  const year = Number(monthId.slice(0, 4));
  const month = Number(monthId.slice(5, 7)); // 1..12
  return Date.UTC(month === 12 ? year + 1 : year, month === 12 ? 0 : month, 1, 0, 0, 0, 0);
}

export function remainingSeconds(monthId: string, nowMs: number): number {
  return Math.max(0, Math.floor((monthExpiresAtMs(monthId) - nowMs) / 1000));
}

export function monthSeed(monthId: string): number {
  return mix32(fnv1a32(`coded2k5:month:v1:${monthId}`));
}

export function formatSeedHex(seed: number): string {
  return (seed >>> 0).toString(16).toUpperCase().padStart(8, '0');
}

/** 6-char Crockford Base32 code formatted "XXX-XXX" derived from a 32-bit seed. */
export function formatSeedCode(seed: number): string {
  let v = seed >>> 0;
  let out = '';
  for (let i = 0; i < 6; i++) {
    out = CROCKFORD[v & 31] + out;
    v >>>= 5;
  }
  return `${out.slice(0, 3)}-${out.slice(3, 6)}`;
}

/** Rotating pool size: 10 slots for campaign floors, 5 for Infinity (sector >= 6), 1 for Contagion. */
export function poolSizeForFloor(game: GameId, sector: number): number {
  if (game === 'ca2') return 1;
  return sector >= 6 ? 5 : 10;
}

/** Deterministic per-floor procedural seed for a given monthly cycle and rotation slot. */
export function floorSeed(
  monthId: string,
  game: GameId,
  sector: number,
  stage: number,
  level: number,
  slot: number,
): number {
  const size = poolSizeForFloor(game, sector);
  const normSlot = ((slot % size) + size) % size;
  return mix32(fnv1a32(`coded2k5:floor:v1:${monthId}:${game}:${sector}:${stage}:${level}:${normSlot}`));
}
