// Wire protocol types and strict input validation for coded2k5 Async Multiplayer.

import type { GameId } from './cycle';
import { isValidMonthId } from './cycle';

/** Echo kind wire codes: d=death, w=weapon_found, u=upgrade_found, l=weapon_level. */
export type EchoKind = 'd' | 'w' | 'u' | 'l';

export const ECHO_KINDS: readonly EchoKind[] = ['d', 'w', 'u', 'l'];
export const MAX_ECHOES_PER_FLOOR = 6;
export const MAX_DEATH_ECHOES_PER_FLOOR = 3;
export const MAX_MILESTONE_ECHOES_PER_FLOOR = 3;
export const MAX_BODY_BYTES = 1024;

export interface CycleInfo {
  readonly month: string;
  readonly seed: number;
  readonly seedHex: string;
  readonly seedCode: string;
  readonly expiresAt: number;
  readonly remainingSec: number;
  readonly totalEchoes: number;
  readonly uniqueAgents: number;
  readonly byKind: Readonly<Record<EchoKind, number>>;
}

/** Compact per-floor echo payload (~90 bytes JSON per entry). */
export interface CompactEcho {
  readonly id: number;
  readonly k: EchoKind;
  readonly a: string;
  readonly n: string;
  readonly x: number;
  readonly y: number;
  readonly z: number;
  readonly w: number;
  readonly lv: number;
  readonly av: number;
  readonly ts: number;
}

export interface EchoSubmission {
  readonly game: GameId;
  readonly month: string;
  readonly kind: EchoKind;
  readonly agentId: string;
  readonly agentName: string;
  readonly sector: number;
  readonly stage: number;
  readonly level: number;
  readonly slot: number;
  readonly x: number;
  readonly y: number;
  readonly z: number;
  readonly weaponId: number;
  readonly weaponLevel: number;
}

export interface AvengeSubmission {
  readonly echoId: number;
  readonly agentId: string;
}

export interface FloorQuery {
  readonly game: GameId;
  readonly month: string;
  readonly sector: number;
  readonly stage: number;
  readonly level: number;
  readonly slot: number;
  readonly excludeAgent: string;
  readonly limit: number;
}

export function isGameId(v: unknown): v is GameId {
  return v === 'ca1' || v === 'ca2';
}

export function isEchoKind(v: unknown): v is EchoKind {
  return v === 'd' || v === 'w' || v === 'u' || v === 'l';
}

export function sanitizeAgentId(v: unknown): string | null {
  if (typeof v !== 'string') return null;
  const trimmed = v.trim().toUpperCase();
  if (!/^[A-Z0-9_-]{8,32}$/.test(trimmed)) return null;
  return trimmed;
}

export function sanitizeAgentName(v: unknown): string {
  if (typeof v !== 'string') return 'AGENT';
  const clean = v.replace(/[^A-Za-z0-9 _.-]/g, '').trim().slice(0, 16);
  return clean.length > 0 ? clean : 'AGENT';
}

function intInRange(v: unknown, min: number, max: number): number | null {
  if (typeof v !== 'number' || !Number.isInteger(v) || v < min || v > max) return null;
  return v;
}

function coordInRange(v: unknown): number | null {
  if (typeof v !== 'number' || !Number.isFinite(v) || Math.abs(v) > 100_000) return null;
  return Math.round(v * 10) / 10;
}

export function parseEchoSubmission(raw: unknown, currentMonth: string): EchoSubmission | string {
  if (typeof raw !== 'object' || raw === null || Array.isArray(raw)) return 'invalid_body';
  const r = raw as Record<string, unknown>;
  const game = isGameId(r.g ?? r.game) ? ((r.g ?? r.game) as GameId) : 'ca1';
  const monthRaw = r.m ?? r.month;
  const month = typeof monthRaw === 'string' && isValidMonthId(monthRaw) ? monthRaw : currentMonth;
  if (month !== currentMonth) return 'stale_month';

  const kind = r.k ?? r.kind;
  if (!isEchoKind(kind)) return 'invalid_kind';

  const agentId = sanitizeAgentId(r.a ?? r.agentId);
  if (!agentId) return 'invalid_agent';

  const sector = intInRange(r.s ?? r.sector, 0, 15);
  const stage = intInRange(r.st ?? r.stage, 0, 15);
  const level = intInRange(r.l ?? r.level, 0, 99);
  const slot = intInRange(r.sl ?? r.slot, 0, 9);
  if (sector === null || stage === null || level === null || slot === null) return 'invalid_floor';

  const x = coordInRange(r.x);
  const y = coordInRange(r.y);
  const z = coordInRange(r.z);
  if (x === null || y === null || z === null) return 'invalid_coords';

  const weaponId = intInRange(r.w ?? r.weaponId ?? 0, 0, 255);
  const weaponLevel = intInRange(r.lv ?? r.weaponLevel ?? 0, 0, 20);
  if (weaponId === null || weaponLevel === null) return 'invalid_weapon';

  return {
    game,
    month,
    kind,
    agentId,
    agentName: sanitizeAgentName(r.n ?? r.agentName),
    sector,
    stage,
    level,
    slot,
    x,
    y,
    z,
    weaponId,
    weaponLevel,
  };
}

export function parseAvengeSubmission(raw: unknown): AvengeSubmission | string {
  if (typeof raw !== 'object' || raw === null || Array.isArray(raw)) return 'invalid_body';
  const r = raw as Record<string, unknown>;
  const echoId = intInRange(r.id ?? r.echoId, 1, 2_147_483_647);
  if (echoId === null) return 'invalid_echo_id';
  const agentId = sanitizeAgentId(r.a ?? r.agentId);
  if (!agentId) return 'invalid_agent';
  return { echoId, agentId };
}

export function parseFloorQuery(params: URLSearchParams, currentMonth: string): FloorQuery | string {
  const g = params.get('g') ?? 'ca1';
  if (!isGameId(g)) return 'invalid_game';
  const m = params.get('m') ?? currentMonth;
  if (!isValidMonthId(m)) return 'invalid_month';
  const parseIntParam = (key: string, min: number, max: number, fallback?: number): number | null => {
    const raw = params.get(key);
    if (raw === null || raw === '') return fallback ?? null;
    if (!/^-?\d+$/.test(raw)) return null;
    const n = Number(raw);
    return n >= min && n <= max ? n : null;
  };
  const sector = parseIntParam('s', 0, 15, 0);
  const stage = parseIntParam('st', 0, 15, 0);
  const level = parseIntParam('l', 0, 99, 0);
  const slot = parseIntParam('sl', 0, 9, 0);
  const limit = parseIntParam('n', 1, MAX_ECHOES_PER_FLOOR, MAX_ECHOES_PER_FLOOR);
  if (sector === null || stage === null || level === null || slot === null || limit === null) {
    return 'invalid_floor';
  }
  const exRaw = params.get('ex');
  const excludeAgent = exRaw ? (sanitizeAgentId(exRaw) ?? '') : '';
  return { game: g, month: m, sector, stage, level, slot, excludeAgent, limit };
}
