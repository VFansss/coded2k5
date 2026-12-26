// Cloudflare Worker + SQLite Durable Object adapter for coded2k5 Monthly Async Multiplayer.

import { DurableObject } from 'cloudflare:workers';
import { handleApiRequest, monitorGate, toResponse } from '../core/http';
import { AsyncStore, type Sql } from '../core/store';

interface Env {
  ASYNC_HUB: DurableObjectNamespace<AsyncHubObject>;
  MONITOR_TOKEN?: string;
  LIMITER?: { limit(opts: { key: string }): Promise<{ success: boolean }> };
}

const HUB_NAME = 'coded2k5-async-hub';

export default {
  async fetch(request: Request, env: Env): Promise<Response> {
    const url = new URL(request.url);
    if (request.method === 'OPTIONS') {
      return toResponse({ status: 204, type: 'text/plain', body: '' });
    }

    // Edge gate for /monitor before waking the Durable Object.
    if (url.pathname === '/monitor' || url.pathname.startsWith('/monitor/')) {
      const door = monitorGate(url.pathname, request.headers.get('Authorization'), env.MONITOR_TOKEN);
      if (door) return toResponse(door);
    }

    const ip = request.headers.get('CF-Connecting-IP') ?? 'unknown';
    if (env.LIMITER && !(await env.LIMITER.limit({ key: ip })).success) {
      return toResponse({ status: 429, type: 'application/json; charset=utf-8', body: '{"error":"rate_limited"}' });
    }

    return env.ASYNC_HUB.get(env.ASYNC_HUB.idFromName(HUB_NAME)).fetch(request);
  },
};

export class AsyncHubObject extends DurableObject<Env> {
  private readonly store: AsyncStore;

  constructor(ctx: DurableObjectState, env: Env) {
    super(ctx, env);
    const sql: Sql = {
      exec: (text, ...params) =>
        ctx.storage.sql.exec(text, ...params).toArray() as Record<string, unknown>[],
    };
    this.store = new AsyncStore(sql, Date.now);
  }

  async fetch(request: Request): Promise<Response> {
    const url = new URL(request.url);
    const body = request.method === 'POST' ? await request.text() : '';
    const answer = handleApiRequest(
      request.method,
      url,
      request.headers.get('Authorization'),
      body,
      this.store,
      this.env.MONITOR_TOKEN,
    );
    return toResponse(answer);
  }
}
