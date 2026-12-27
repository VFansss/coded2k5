// Bun HTTP + SQLite server adapter for coded2k5 Monthly Async Multiplayer.

import { Database } from 'bun:sqlite';
import { handleApiRequest, toResponse } from '../core/http';
import { AsyncStore, type Sql } from '../core/store';

export interface BunAsyncServerOptions {
  readonly port?: number;
  readonly host?: string;
  readonly dbPath?: string;
  readonly monitorToken?: string;
  readonly trustProxy?: boolean;
  readonly rateLimitPerMin?: number;
  readonly now?: () => number;
}

export interface RunningAsyncServer {
  readonly url: string;
  readonly store: AsyncStore;
  close(): Promise<void>;
}

export function startAsyncServer(o: BunAsyncServerOptions = {}): RunningAsyncServer {
  const now = o.now ?? Date.now;
  const db = new Database(o.dbPath ?? ':memory:');
  const sql: Sql = {
    exec: (text, ...params) => db.query(text).all(...params) as Record<string, unknown>[],
  };
  const store = new AsyncStore(sql, now);
  const limitPerMin = o.rateLimitPerMin ?? 60;
  const buckets = new Map<string, { count: number; resetAt: number }>();

  const allowIp = (ip: string): boolean => {
    const t = now();
    const cur = buckets.get(ip);
    if (!cur || t >= cur.resetAt) {
      buckets.set(ip, { count: 1, resetAt: t + 60_000 });
      return true;
    }
    if (cur.count >= limitPerMin) return false;
    cur.count++;
    return true;
  };

  const server = Bun.serve({
    port: o.port ?? 8788,
    hostname: o.host ?? '127.0.0.1',
    async fetch(req, srv) {
      const url = new URL(req.url);
      const ip =
        (o.trustProxy
          ? req.headers.get('cf-connecting-ip') ?? req.headers.get('x-forwarded-for')?.split(',')[0]?.trim()
          : null) ??
        srv.requestIP(req)?.address ??
        'unknown';

      if (req.method !== 'OPTIONS' && !allowIp(ip)) {
        store.recordRequest('rate_limited');
        return toResponse({ status: 429, type: 'application/json; charset=utf-8', body: '{"error":"rate_limited"}' });
      }

      const body = req.method === 'POST' ? await req.text() : '';
      const answer = handleApiRequest(
        req.method,
        url,
        req.headers.get('authorization'),
        body,
        store,
        o.monitorToken,
      );
      return toResponse(answer);
    },
  });

  return {
    url: `http://${server.hostname}:${server.port}`,
    store,
    async close() {
      server.stop(true);
      db.close();
    },
  };
}
