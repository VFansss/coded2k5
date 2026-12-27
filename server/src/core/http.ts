// Pure HTTP router shared by both the Bun adapter and Cloudflare Worker adapter.

import { isValidMonthId } from './cycle';
import { MONITOR_PAGE } from './monitor-page';
import {
  isGameId,
  MAX_BODY_BYTES,
  parseAvengeSubmission,
  parseEchoSubmission,
  parseFloorQuery,
  sanitizeAgentId,
} from './protocol';
import type { AsyncStore, MonitorRange } from './store';

export interface ApiAnswer {
  readonly status: number;
  readonly type: string;
  readonly body: string;
}

export const CORS: Readonly<Record<string, string>> = {
  'Access-Control-Allow-Origin': '*',
  'Access-Control-Allow-Methods': 'GET, POST, OPTIONS',
  'Access-Control-Allow-Headers': 'Content-Type, Authorization',
};

const RANGES: readonly MonitorRange[] = ['day', '7d', '30d', 'all'];

const json = (status: number, value: unknown): ApiAnswer => ({
  status,
  type: 'application/json; charset=utf-8',
  body: JSON.stringify(value),
});

function sameSecret(a: string, b: string): boolean {
  let diff = a.length ^ b.length;
  for (let i = 0; i < Math.max(a.length, b.length); i++) {
    diff |= (a.charCodeAt(i) || 0) ^ (b.charCodeAt(i) || 0);
  }
  return diff === 0;
}

/** Edge gate checked before hitting storage for `/monitor*` paths. */
export function monitorGate(path: string, auth: string | null, token: string | undefined): ApiAnswer | null {
  if (path !== '/monitor' && !path.startsWith('/monitor/')) return null;
  if (!token) return json(404, { error: 'monitor_off' });
  if (path === '/monitor' || path === '/monitor/') {
    return { status: 200, type: 'text/html; charset=utf-8', body: MONITOR_PAGE };
  }
  if (!auth || !sameSecret(auth, `Bearer ${token}`)) {
    return json(401, { error: 'unauthorized' });
  }
  return null;
}

export function handleApiRequest(
  method: string,
  url: URL,
  auth: string | null,
  bodyText: string,
  store: AsyncStore,
  monitorToken: string | undefined,
): ApiAnswer {
  const path = url.pathname;
  if (method === 'OPTIONS') return { status: 204, type: 'text/plain', body: '' };

  if (method === 'GET' && path === '/health') {
    return json(200, { ok: true, version: '0.2.0', month: store.currentMonth() });
  }

  // ---- Monitor dashboard & admin API ----
  if (path === '/monitor' || path.startsWith('/monitor/')) {
    const gate = monitorGate(path, auth, monitorToken);
    if (gate) return gate;
    if (method !== 'GET') return json(405, { error: 'method_not_allowed' });
    store.recordRequest('monitor_read');

    if (path === '/monitor/api/live') {
      return json(200, store.monitorLive());
    }
    if (path === '/monitor/api/summary') {
      const range = (url.searchParams.get('range') ?? '30d') as MonitorRange;
      if (!RANGES.includes(range)) return json(400, { error: 'invalid_range' });
      return json(200, store.monitorSummary(range));
    }
    if (path === '/monitor/api/echoes') {
      const m = url.searchParams.get('m') ?? store.currentMonth();
      if (!isValidMonthId(m)) return json(400, { error: 'invalid_month' });
      const kind = url.searchParams.get('k') ?? 'all';
      const limit = Number(url.searchParams.get('n') ?? '100') || 100;
      return json(200, { month: m, echoes: store.monitorEchoes(m, kind, limit) });
    }
    if (path === '/monitor/api/events') {
      const limit = Number(url.searchParams.get('n') ?? '100') || 100;
      return json(200, { events: store.monitorEvents(limit) });
    }
    return json(404, { error: 'not_found' });
  }

  // ---- Public Minimal Async Client API ----
  if (method === 'GET' && path === '/api/cycle') {
    const gRaw = url.searchParams.get('g') ?? 'ca1';
    const game = isGameId(gRaw) ? gRaw : 'ca1';
    const aRaw = url.searchParams.get('a');
    const agent = aRaw ? (sanitizeAgentId(aRaw) ?? '') : '';
    return json(200, store.getCycleInfo(game, agent));
  }

  if (method === 'GET' && path === '/api/floor') {
    const query = parseFloorQuery(url.searchParams, store.currentMonth());
    if (typeof query === 'string') return json(400, { error: query });
    return json(200, {
      m: query.month,
      e: store.getFloorEchoes(query),
    });
  }

  if (method === 'POST' && (path === '/api/echo' || path === '/api/avenge')) {
    if (bodyText.length > MAX_BODY_BYTES) return json(413, { error: 'payload_too_large' });
    let parsed: unknown;
    try {
      parsed = JSON.parse(bodyText);
    } catch {
      return json(400, { error: 'invalid_json' });
    }

    if (path === '/api/echo') {
      const sub = parseEchoSubmission(parsed, store.currentMonth());
      if (typeof sub === 'string') return json(400, { error: sub });
      return json(201, store.submitEcho(sub));
    }

    const avenge = parseAvengeSubmission(parsed);
    if (typeof avenge === 'string') return json(400, { error: avenge });
    const res = store.submitAvenge(avenge);
    return json(res.ok ? 200 : 400, res);
  }

  return json(404, { error: 'not_found' });
}

export function toResponse(a: ApiAnswer): Response {
  return new Response(a.status === 204 ? null : a.body, {
    status: a.status,
    headers: { ...CORS, 'Content-Type': a.type, 'Cache-Control': 'no-store' },
  });
}
