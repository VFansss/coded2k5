import { describe, expect, test } from 'bun:test';
import {
  floorSeed,
  formatSeedCode,
  formatSeedHex,
  monthExpiresAtMs,
  monthIdFromMs,
  monthSeed,
  poolSizeForFloor,
  remainingSeconds,
} from '../src/core/cycle';
import { startAsyncServer } from '../src/bun/server';

const DEC_2026 = Date.UTC(2026, 11, 26, 15, 0, 0); // 2026-12-26T15:00:00Z

describe('monthly cycle & seed determinism', () => {
  test('computes UTC month id, expiry, countdown, and deterministic seeds', () => {
    expect(monthIdFromMs(DEC_2026)).toBe('2026-12');
    expect(monthExpiresAtMs('2026-12')).toBe(Date.UTC(2027, 0, 1, 0, 0, 0));
    expect(remainingSeconds('2026-12', DEC_2026)).toBe(5 * 86400 + 9 * 3600);

    const s1 = monthSeed('2026-12');
    const s2 = monthSeed('2026-12');
    const sNext = monthSeed('2027-01');
    expect(s1).toBe(s2);
    expect(s1).not.toBe(sNext);
    expect(formatSeedHex(s1)).toMatch(/^[0-9A-F]{8}$/);
    expect(formatSeedCode(s1)).toMatch(/^[0-9A-HJ-NP-TV-Z]{3}-[0-9A-HJ-NP-TV-Z]{3}$/);

    // Pool sizes: 10 for campaign, 5 for Infinity (sector >= 6), 1 for Contagion
    expect(poolSizeForFloor('ca1', 0)).toBe(10);
    expect(poolSizeForFloor('ca1', 5)).toBe(10);
    expect(poolSizeForFloor('ca1', 6)).toBe(5);
    expect(poolSizeForFloor('ca2', 0)).toBe(1);

    // Slot rotation wraps modulo pool size
    expect(floorSeed('2026-12', 'ca1', 0, 0, 0, 0)).toBe(floorSeed('2026-12', 'ca1', 0, 0, 0, 10));
    expect(floorSeed('2026-12', 'ca1', 0, 0, 0, 0)).not.toBe(floorSeed('2026-12', 'ca1', 0, 0, 0, 1));
    expect(floorSeed('2026-12', 'ca1', 6, 0, 0, 0)).toBe(floorSeed('2026-12', 'ca1', 6, 0, 0, 5));
  });
});

describe('async multiplayer HTTP API & monitor dashboard', () => {
  test('self-exclusion, max-6 floor cap, milestone + death mix, avenge, and monitor metrics', async () => {
    let clock = DEC_2026;
    const srv = startAsyncServer({
      port: 0,
      monitorToken: 'secret-token-42',
      rateLimitPerMin: 200,
      now: () => clock,
    });
    try {
      // 1. Health check
      const h = await fetch(`${srv.url}/health`).then(r => r.json());
      expect(h.ok).toBe(true);
      expect(h.month).toBe('2026-12');

      // 2. Monthly cycle info (tracks unique agent & cycle_info request counter)
      const c1 = await fetch(`${srv.url}/api/cycle?g=ca1&a=AGENTAAA1`).then(r => r.json());
      expect(c1.month).toBe('2026-12');
      expect(c1.totalEchoes).toBe(0);
      expect(c1.uniqueAgents).toBe(1);

      // 3. Submit 5 death echoes + 5 milestone echoes from different agents (plus self AGENTSELF1)
      const postEcho = (payload: Record<string, unknown>) =>
        fetch(`${srv.url}/api/echo`, {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify(payload),
        });

      // Self echoes (must NEVER be returned to AGENTSELF1!)
      const selfRes = await postEcho({
        g: 'ca1', k: 'd', a: 'AGENTSELF1', n: 'SELF',
        s: 0, st: 0, l: 0, sl: 0, x: 10, y: 0, z: 20, w: 3, lv: 2,
      });
      expect(selfRes.status).toBe(201);
      const selfEchoId = (await selfRes.json()).id as number;

      let otherDeathId = 0;
      for (let i = 0; i < 5; i++) {
        clock += 1000;
        const dr = await postEcho({
          g: 'ca1', k: 'd', a: `AGENTD00${i}`, n: `Death${i}`,
          s: 0, st: 0, l: 0, sl: 0, x: 100 + i, y: 0, z: 200, w: 4, lv: 1,
        });
        expect(dr.status).toBe(201);
        if (i === 0) otherDeathId = (await dr.json()).id as number;

        clock += 1000;
        const kind = i % 3 === 0 ? 'w' : i % 3 === 1 ? 'u' : 'l';
        const mr = await postEcho({
          g: 'ca1', k: kind, a: `AGENTM00${i}`, n: `Mile${i}`,
          s: 0, st: 0, l: 0, sl: 0, x: 300 + i, y: 5, z: 400, w: 7 + i, lv: 3,
        });
        expect(mr.status).toBe(201);
      }

      // Per-agent milestone deduplication on same floor (2nd milestone by AGENTM000 deduplicated)
      const dupMile = await postEcho({
        g: 'ca1', k: 'u', a: 'AGENTM000', n: 'Mile0',
        s: 0, st: 0, l: 0, sl: 0, x: 310, y: 5, z: 410, w: 9, lv: 3,
      }).then(r => r.json());
      expect(dupMile.deduplicated).toBe(true);

      // 4. Floor fetch for AGENTSELF1: capped at 6 (3 deaths + 3 milestones), ZERO self echoes!
      const floorRes = await fetch(
        `${srv.url}/api/floor?g=ca1&m=2026-12&s=0&st=0&l=0&sl=0&ex=AGENTSELF1&n=6`,
      ).then(r => r.json());
      expect(floorRes.e.length).toBe(6);
      expect(floorRes.e.some((e: { a: string }) => e.a === 'AGENTSELF1')).toBe(false);
      const deathCount = floorRes.e.filter((e: { k: string }) => e.k === 'd').length;
      const mileCount = floorRes.e.filter((e: { k: string }) => e.k !== 'd').length;
      expect(deathCount).toBe(3);
      expect(mileCount).toBe(3);

      // 5. Avenge: self-avenge refused, other-agent avenge succeeds once (idempotent)
      const selfAv = await fetch(`${srv.url}/api/avenge`, {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ id: selfEchoId, a: 'AGENTSELF1' }),
      });
      expect(selfAv.status).toBe(400);

      const goodAv1 = await fetch(`${srv.url}/api/avenge`, {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ id: otherDeathId, a: 'AGENTSELF1' }),
      });
      expect(goodAv1.status).toBe(200);
      await fetch(`${srv.url}/api/avenge`, {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ id: otherDeathId, a: 'AGENTSELF1' }),
      });

      // 6. Monitor auth & live/summary/echoes/events
      expect((await fetch(`${srv.url}/monitor`)).status).toBe(200);
      expect((await fetch(`${srv.url}/monitor/api/live`)).status).toBe(401);
      expect(
        (await fetch(`${srv.url}/monitor/api/live`, { headers: { Authorization: 'Bearer wrong' } })).status,
      ).toBe(401);

      const auth = { Authorization: 'Bearer secret-token-42' };
      const live = await fetch(`${srv.url}/monitor/api/live`, { headers: auth }).then(r => r.json());
      expect(live.cycle.month).toBe('2026-12');
      expect(live.cycle.totalEchoes).toBe(11); // 1 self + 5 deaths + 5 milestones
      expect(live.cycle.uniqueAgents).toBe(12); // AGENTAAA1 + AGENTSELF1 + 5 death + 5 milestone
      expect(live.monthAvenges).toBe(1); // idempotent avenge
      expect(live.monthRequests.cycle_info).toBe(1);
      expect(live.monthRequests.floor_fetch).toBe(1);
      expect(live.monthRequests.echo_post).toBe(12); // including deduplicated post

      const summary = await fetch(`${srv.url}/monitor/api/summary?range=30d`, { headers: auth }).then(r => r.json());
      expect(summary.totals.cycle_info).toBe(1);
      expect(summary.months[0].month).toBe('2026-12');

      const deathOnly = await fetch(`${srv.url}/monitor/api/echoes?m=2026-12&k=d`, { headers: auth }).then(r => r.json());
      expect(deathOnly.echoes.length).toBe(6);

      const events = await fetch(`${srv.url}/monitor/api/events?n=20`, { headers: auth }).then(r => r.json());
      expect(events.events.length).toBeGreaterThan(5);
    } finally {
      await srv.close();
    }
  });

  test('enforces validation, rate limiting, and disabled monitor when token unset', async () => {
    const srv = startAsyncServer({ port: 0, rateLimitPerMin: 3, now: () => DEC_2026 });
    try {
      // Monitor off when MONITOR_TOKEN is unset
      expect((await fetch(`${srv.url}/monitor`)).status).toBe(404);
      // Stale month rejected
      const stale = await fetch(`${srv.url}/api/echo`, {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({
          g: 'ca1', m: '2025-01', k: 'd', a: 'AGENTOLD1',
          s: 0, st: 0, l: 0, sl: 0, x: 0, y: 0, z: 0,
        }),
      });
      expect(stale.status).toBe(400);
      // 3rd request ok, 4th hits HTTP 429 rate limit
      expect((await fetch(`${srv.url}/health`)).status).toBe(200);
      expect((await fetch(`${srv.url}/health`)).status).toBe(429);
    } finally {
      await srv.close();
    }
  });
});
