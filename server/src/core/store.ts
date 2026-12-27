// SQLite-backed storage and telemetry monitor for coded2k5 Monthly Async Multiplayer.
// Runs identically on bun:sqlite (Bun) and DurableObjectStorage.sql (Cloudflare Workers).

import {
  dayIdFromMs,
  formatSeedCode,
  formatSeedHex,
  monthExpiresAtMs,
  monthIdFromMs,
  monthSeed,
  remainingSeconds,
  type GameId,
} from './cycle';
import {
  MAX_DEATH_ECHOES_PER_FLOOR,
  MAX_ECHOES_PER_FLOOR,
  MAX_MILESTONE_ECHOES_PER_FLOOR,
  type AvengeSubmission,
  type CompactEcho,
  type CycleInfo,
  type EchoKind,
  type EchoSubmission,
  type FloorQuery,
} from './protocol';

export interface Sql {
  exec(text: string, ...params: (string | number | null)[]): Record<string, unknown>[];
}

export type MonitorRange = 'day' | '7d' | '30d' | 'all';

export type RequestMetric =
  | 'cycle_info'
  | 'floor_fetch'
  | 'echo_post'
  | 'avenge_post'
  | 'rate_limited'
  | 'monitor_read';

export interface MonitorEchoRow {
  readonly id: number;
  readonly month: string;
  readonly game: GameId;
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
  readonly avengedCount: number;
  readonly createdAt: number;
}

export interface MonitorEventRow {
  readonly id: number;
  readonly ts: number;
  readonly kind: string;
  readonly detail: string;
}

const MAX_STORED_PER_FLOOR = 40;
const MAX_EVENTS = 1000;
const DAY_MS = 86_400_000;

export class AsyncStore {
  private readonly sql: Sql;
  private readonly now: () => number;

  constructor(sql: Sql, now: () => number = Date.now) {
    this.sql = sql;
    this.now = now;
    this.initSchema();
  }

  private initSchema(): void {
    this.sql.exec(`
      CREATE TABLE IF NOT EXISTS echoes (
        id INTEGER PRIMARY KEY AUTOINCREMENT,
        month_id TEXT NOT NULL,
        game TEXT NOT NULL,
        kind TEXT NOT NULL,
        agent_id TEXT NOT NULL,
        agent_name TEXT NOT NULL,
        sector INTEGER NOT NULL,
        stage INTEGER NOT NULL,
        level INTEGER NOT NULL,
        slot INTEGER NOT NULL,
        x REAL NOT NULL,
        y REAL NOT NULL,
        z REAL NOT NULL,
        weapon_id INTEGER NOT NULL DEFAULT 0,
        weapon_level INTEGER NOT NULL DEFAULT 0,
        avenged_count INTEGER NOT NULL DEFAULT 0,
        created_at INTEGER NOT NULL
      )
    `);
    this.sql.exec(
      'CREATE INDEX IF NOT EXISTS echoes_floor_idx ON echoes (month_id, game, sector, stage, level, slot, created_at DESC)',
    );
    this.sql.exec('CREATE INDEX IF NOT EXISTS echoes_month_kind_idx ON echoes (month_id, kind, created_at DESC)');
    this.sql.exec(`
      CREATE TABLE IF NOT EXISTS agents_monthly (
        month_id TEXT NOT NULL,
        agent_id TEXT NOT NULL,
        game TEXT NOT NULL,
        first_seen INTEGER NOT NULL,
        last_seen INTEGER NOT NULL,
        requests INTEGER NOT NULL DEFAULT 1,
        PRIMARY KEY (month_id, agent_id)
      )
    `);
    this.sql.exec(`
      CREATE TABLE IF NOT EXISTS requests_daily (
        day TEXT NOT NULL,
        kind TEXT NOT NULL,
        count INTEGER NOT NULL DEFAULT 0,
        PRIMARY KEY (day, kind)
      )
    `);
    this.sql.exec(`
      CREATE TABLE IF NOT EXISTS avenges (
        echo_id INTEGER NOT NULL,
        agent_id TEXT NOT NULL,
        created_at INTEGER NOT NULL,
        PRIMARY KEY (echo_id, agent_id)
      )
    `);
    this.sql.exec(`
      CREATE TABLE IF NOT EXISTS events (
        id INTEGER PRIMARY KEY AUTOINCREMENT,
        ts INTEGER NOT NULL,
        kind TEXT NOT NULL,
        detail TEXT NOT NULL
      )
    `);
  }

  currentMonth(): string {
    return monthIdFromMs(this.now());
  }

  recordRequest(metric: RequestMetric): void {
    const day = dayIdFromMs(this.now());
    this.sql.exec(
      'INSERT INTO requests_daily (day, kind, count) VALUES (?, ?, 1) ' +
        'ON CONFLICT (day, kind) DO UPDATE SET count = count + 1',
      day,
      metric,
    );
  }

  touchAgent(monthId: string, agentId: string, game: GameId): void {
    if (!agentId) return;
    const ts = this.now();
    this.sql.exec(
      'INSERT INTO agents_monthly (month_id, agent_id, game, first_seen, last_seen, requests) VALUES (?, ?, ?, ?, ?, 1) ' +
        'ON CONFLICT (month_id, agent_id) DO UPDATE SET last_seen = excluded.last_seen, requests = requests + 1',
      monthId,
      agentId,
      game,
      ts,
      ts,
    );
  }

  logEvent(kind: string, detail: string): void {
    const ts = this.now();
    this.sql.exec('INSERT INTO events (ts, kind, detail) VALUES (?, ?, ?)', ts, kind, detail.slice(0, 200));
    const countRows = this.sql.exec('SELECT COUNT(*) AS c FROM events');
    const total = Number(countRows[0]?.c ?? 0);
    if (total > MAX_EVENTS) {
      this.sql.exec(
        'DELETE FROM events WHERE id IN (SELECT id FROM events ORDER BY id ASC LIMIT ?)',
        total - MAX_EVENTS,
      );
    }
  }

  getCycleInfo(game: GameId, agentId = ''): CycleInfo {
    const nowMs = this.now();
    const month = monthIdFromMs(nowMs);
    this.recordRequest('cycle_info');
    if (agentId) this.touchAgent(month, agentId, game);
    return this.buildCycleInfo(month, nowMs);
  }

  private buildCycleInfo(month: string, nowMs: number): CycleInfo {
    const seed = monthSeed(month);
    const kindRows = this.sql.exec(
      'SELECT kind, COUNT(*) AS c FROM echoes WHERE month_id = ? GROUP BY kind',
      month,
    );
    const byKind: Record<EchoKind, number> = { d: 0, w: 0, u: 0, l: 0 };
    let totalEchoes = 0;
    for (const row of kindRows) {
      const k = String(row.kind) as EchoKind;
      const c = Number(row.c ?? 0);
      if (k in byKind) {
        byKind[k] = c;
        totalEchoes += c;
      }
    }
    const agentRows = this.sql.exec(
      'SELECT COUNT(*) AS c FROM agents_monthly WHERE month_id = ?',
      month,
    );
    const uniqueAgents = Number(agentRows[0]?.c ?? 0);
    return {
      month,
      seed,
      seedHex: formatSeedHex(seed),
      seedCode: formatSeedCode(seed),
      expiresAt: monthExpiresAtMs(month),
      remainingSec: remainingSeconds(month, nowMs),
      totalEchoes,
      uniqueAgents,
      byKind,
    };
  }

  /**
   * Returns at most `min(limit, 6)` echoes for one floor, balanced across death (`d`) and
   * milestone (`w`, `u`, `l`) echoes, strictly excluding `query.excludeAgent`.
   */
  getFloorEchoes(query: FloorQuery): CompactEcho[] {
    this.recordRequest('floor_fetch');
    if (query.excludeAgent) this.touchAgent(query.month, query.excludeAgent, query.game);

    const cap = Math.min(Math.max(1, query.limit), MAX_ECHOES_PER_FLOOR);
    const rows = this.sql.exec(
      `SELECT id, kind, agent_id, agent_name, x, y, z, weapon_id, weapon_level, avenged_count, created_at
       FROM echoes
       WHERE month_id = ? AND game = ? AND sector = ? AND stage = ? AND level = ? AND slot = ? AND agent_id != ?
       ORDER BY created_at DESC
       LIMIT ?`,
      query.month,
      query.game,
      query.sector,
      query.stage,
      query.level,
      query.slot,
      query.excludeAgent,
      MAX_STORED_PER_FLOOR,
    );

    const deaths: CompactEcho[] = [];
    const milestones: CompactEcho[] = [];
    const seenAgentsDeath = new Set<string>();
    const seenAgentsMilestone = new Set<string>();

    const toCompact = (r: Record<string, unknown>): CompactEcho => ({
      id: Number(r.id),
      k: String(r.kind) as EchoKind,
      a: String(r.agent_id),
      n: String(r.agent_name),
      x: Number(r.x),
      y: Number(r.y),
      z: Number(r.z),
      w: Number(r.weapon_id),
      lv: Number(r.weapon_level),
      av: Number(r.avenged_count),
      ts: Number(r.created_at),
    });

    // Prefer diverse agents first, then fill with additional recent echoes if needed.
    const extraDeaths: CompactEcho[] = [];
    const extraMilestones: CompactEcho[] = [];
    for (const r of rows) {
      const e = toCompact(r);
      if (e.k === 'd') {
        if (!seenAgentsDeath.has(e.a)) {
          seenAgentsDeath.add(e.a);
          deaths.push(e);
        } else {
          extraDeaths.push(e);
        }
      } else {
        if (!seenAgentsMilestone.has(e.a)) {
          seenAgentsMilestone.add(e.a);
          milestones.push(e);
        } else {
          extraMilestones.push(e);
        }
      }
    }
    deaths.push(...extraDeaths);
    milestones.push(...extraMilestones);

    const pickedDeaths = deaths.slice(0, Math.min(cap, MAX_DEATH_ECHOES_PER_FLOOR));
    const pickedMilestones = milestones.slice(0, Math.min(cap - pickedDeaths.length, MAX_MILESTONE_ECHOES_PER_FLOOR));
    const out = [...pickedDeaths, ...pickedMilestones];

    // If one bucket had fewer than 3 entries, top up from the other bucket up to `cap`.
    let di = pickedDeaths.length;
    let mi = pickedMilestones.length;
    while (out.length < cap && (di < deaths.length || mi < milestones.length)) {
      if (di < deaths.length) out.push(deaths[di++]);
      if (out.length < cap && mi < milestones.length) out.push(milestones[mi++]);
    }
    return out;
  }

  submitEcho(sub: EchoSubmission): { ok: true; id: number; deduplicated: boolean } {
    this.recordRequest('echo_post');
    this.touchAgent(sub.month, sub.agentId, sub.game);
    const ts = this.now();

    // Anti-spam per-floor quota per agent:
    // - Milestones (w/u/l): at most 1 per floor per agent (keeps map clean & organic)
    // - Deaths (d): at most 2 per floor per agent
    const isDeath = sub.kind === 'd';
    const existing = this.sql.exec(
      isDeath
        ? `SELECT id FROM echoes
           WHERE month_id = ? AND game = ? AND sector = ? AND stage = ? AND level = ? AND slot = ?
             AND agent_id = ? AND kind = 'd'
           ORDER BY created_at DESC`
        : `SELECT id FROM echoes
           WHERE month_id = ? AND game = ? AND sector = ? AND stage = ? AND level = ? AND slot = ?
             AND agent_id = ? AND kind != 'd'
           ORDER BY created_at DESC`,
      sub.month,
      sub.game,
      sub.sector,
      sub.stage,
      sub.level,
      sub.slot,
      sub.agentId,
    );
    const maxPerAgent = isDeath ? 2 : 1;
    if (existing.length >= maxPerAgent) {
      return { ok: true, id: Number(existing[0].id), deduplicated: true };
    }

    this.sql.exec(
      `INSERT INTO echoes (month_id, game, kind, agent_id, agent_name, sector, stage, level, slot, x, y, z, weapon_id, weapon_level, created_at)
       VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)`,
      sub.month,
      sub.game,
      sub.kind,
      sub.agentId,
      sub.agentName,
      sub.sector,
      sub.stage,
      sub.level,
      sub.slot,
      sub.x,
      sub.y,
      sub.z,
      sub.weaponId,
      sub.weaponLevel,
      ts,
    );
    const idRows = this.sql.exec('SELECT last_insert_rowid() AS id');
    const id = Number(idRows[0]?.id ?? 0);

    // Keep storage bounded per floor (keep newest MAX_STORED_PER_FLOOR).
    const floorCountRows = this.sql.exec(
      `SELECT COUNT(*) AS c FROM echoes
       WHERE month_id = ? AND game = ? AND sector = ? AND stage = ? AND level = ? AND slot = ?`,
      sub.month,
      sub.game,
      sub.sector,
      sub.stage,
      sub.level,
      sub.slot,
    );
    const floorCount = Number(floorCountRows[0]?.c ?? 0);
    if (floorCount > MAX_STORED_PER_FLOOR) {
      this.sql.exec(
        `DELETE FROM echoes WHERE id IN (
           SELECT id FROM echoes
           WHERE month_id = ? AND game = ? AND sector = ? AND stage = ? AND level = ? AND slot = ?
           ORDER BY created_at ASC LIMIT ?
         )`,
        sub.month,
        sub.game,
        sub.sector,
        sub.stage,
        sub.level,
        sub.slot,
        floorCount - MAX_STORED_PER_FLOOR,
      );
    }

    this.logEvent(
      `echo.${sub.kind}`,
      `${sub.game} ${sub.agentName} S${sub.sector + 1}-${sub.stage + 1}-L${sub.level + 1} slot=${sub.slot} w=${sub.weaponId} lv=${sub.weaponLevel}`,
    );
    return { ok: true, id, deduplicated: false };
  }

  submitAvenge(sub: AvengeSubmission): { ok: boolean; reason?: string } {
    this.recordRequest('avenge_post');
    const rows = this.sql.exec('SELECT id, month_id, game, agent_id, kind FROM echoes WHERE id = ?', sub.echoId);
    if (rows.length === 0) return { ok: false, reason: 'not_found' };
    const row = rows[0];
    if (String(row.kind) !== 'd') return { ok: false, reason: 'not_death_echo' };
    if (String(row.agent_id) === sub.agentId) return { ok: false, reason: 'self_avenge' };

    this.touchAgent(String(row.month_id), sub.agentId, String(row.game) as GameId);
    const already = this.sql.exec(
      'SELECT 1 FROM avenges WHERE echo_id = ? AND agent_id = ?',
      sub.echoId,
      sub.agentId,
    );
    if (already.length > 0) return { ok: true };

    this.sql.exec(
      'INSERT INTO avenges (echo_id, agent_id, created_at) VALUES (?, ?, ?)',
      sub.echoId,
      sub.agentId,
      this.now(),
    );
    this.sql.exec('UPDATE echoes SET avenged_count = avenged_count + 1 WHERE id = ?', sub.echoId);
    this.logEvent('avenge', `echo #${sub.echoId} avenged by ${sub.agentId.slice(0, 6)}`);
    return { ok: true };
  }

  // ---- Monitor / Admin Dashboard Queries ----

  monitorLive(): Record<string, unknown> {
    const nowMs = this.now();
    const month = monthIdFromMs(nowMs);
    const today = dayIdFromMs(nowMs);
    const cycle = this.buildCycleInfo(month, nowMs);

    const todayReqRows = this.sql.exec('SELECT kind, count FROM requests_daily WHERE day = ?', today);
    const todayRequests: Record<string, number> = {
      cycle_info: 0,
      floor_fetch: 0,
      echo_post: 0,
      avenge_post: 0,
      rate_limited: 0,
    };
    for (const r of todayReqRows) {
      const k = String(r.kind);
      if (k in todayRequests) todayRequests[k] = Number(r.count ?? 0);
    }

    const monthStartDay = `${month}-01`;
    const monthReqRows = this.sql.exec(
      'SELECT kind, SUM(count) AS c FROM requests_daily WHERE day >= ? GROUP BY kind',
      monthStartDay,
    );
    const monthRequests: Record<string, number> = {
      cycle_info: 0,
      floor_fetch: 0,
      echo_post: 0,
      avenge_post: 0,
      rate_limited: 0,
    };
    for (const r of monthReqRows) {
      const k = String(r.kind);
      if (k in monthRequests) monthRequests[k] = Number(r.c ?? 0);
    }

    const activeTodayRows = this.sql.exec(
      'SELECT COUNT(*) AS c FROM agents_monthly WHERE month_id = ? AND last_seen >= ?',
      month,
      nowMs - DAY_MS,
    );
    const totalAvengesRows = this.sql.exec(
      'SELECT COALESCE(SUM(avenged_count), 0) AS c FROM echoes WHERE month_id = ?',
      month,
    );
    const totalAllEchoesRows = this.sql.exec('SELECT COUNT(*) AS c FROM echoes');

    return {
      now: nowMs,
      cycle,
      activeAgents24h: Number(activeTodayRows[0]?.c ?? 0),
      monthAvenges: Number(totalAvengesRows[0]?.c ?? 0),
      totalAllTimeEchoes: Number(totalAllEchoesRows[0]?.c ?? 0),
      todayRequests,
      monthRequests,
    };
  }

  monitorSummary(range: MonitorRange): Record<string, unknown> {
    const nowMs = this.now();
    const cutoffDay =
      range === 'day'
        ? dayIdFromMs(nowMs)
        : range === '7d'
          ? dayIdFromMs(nowMs - 6 * DAY_MS)
          : range === '30d'
            ? dayIdFromMs(nowMs - 29 * DAY_MS)
            : '';

    const rows = cutoffDay
      ? this.sql.exec(
          'SELECT day, kind, count FROM requests_daily WHERE day >= ? ORDER BY day ASC',
          cutoffDay,
        )
      : this.sql.exec('SELECT day, kind, count FROM requests_daily ORDER BY day ASC');

    const totals: Record<string, number> = {
      cycle_info: 0,
      floor_fetch: 0,
      echo_post: 0,
      avenge_post: 0,
      rate_limited: 0,
    };
    const byDayMap = new Map<string, Record<string, number>>();
    for (const r of rows) {
      const day = String(r.day);
      const kind = String(r.kind);
      const count = Number(r.count ?? 0);
      if (kind in totals) totals[kind] += count;
      let bucket = byDayMap.get(day);
      if (!bucket) {
        bucket = { cycle_info: 0, floor_fetch: 0, echo_post: 0, avenge_post: 0, rate_limited: 0 };
        byDayMap.set(day, bucket);
      }
      if (kind in bucket) bucket[kind] += count;
    }

    const days = Array.from(byDayMap.entries()).map(([day, counts]) => ({ day, ...counts }));
    const monthsRows = this.sql.exec(
      `SELECT e.month_id,
              COUNT(*) AS echoes,
              SUM(CASE WHEN e.kind = 'd' THEN 1 ELSE 0 END) AS deaths,
              SUM(CASE WHEN e.kind != 'd' THEN 1 ELSE 0 END) AS milestones,
              COALESCE((SELECT COUNT(*) FROM agents_monthly a WHERE a.month_id = e.month_id), 0) AS agents
       FROM echoes e
       GROUP BY e.month_id
       ORDER BY e.month_id DESC
       LIMIT 12`,
    );
    return {
      range,
      totals,
      days,
      months: monthsRows.map(r => ({
        month: String(r.month_id),
        echoes: Number(r.echoes ?? 0),
        deaths: Number(r.deaths ?? 0),
        milestones: Number(r.milestones ?? 0),
        agents: Number(r.agents ?? 0),
      })),
    };
  }

  monitorEchoes(monthId: string, kind: string, limit: number): MonitorEchoRow[] {
    const cap = Math.min(250, Math.max(1, limit));
    const hasKind = kind === 'd' || kind === 'w' || kind === 'u' || kind === 'l';
    const rows = hasKind
      ? this.sql.exec(
          `SELECT * FROM echoes WHERE month_id = ? AND kind = ? ORDER BY created_at DESC LIMIT ?`,
          monthId,
          kind,
          cap,
        )
      : this.sql.exec(
          `SELECT * FROM echoes WHERE month_id = ? ORDER BY created_at DESC LIMIT ?`,
          monthId,
          cap,
        );
    return rows.map(r => ({
      id: Number(r.id),
      month: String(r.month_id),
      game: String(r.game) as GameId,
      kind: String(r.kind) as EchoKind,
      agentId: String(r.agent_id),
      agentName: String(r.agent_name),
      sector: Number(r.sector),
      stage: Number(r.stage),
      level: Number(r.level),
      slot: Number(r.slot),
      x: Number(r.x),
      y: Number(r.y),
      z: Number(r.z),
      weaponId: Number(r.weapon_id),
      weaponLevel: Number(r.weapon_level),
      avengedCount: Number(r.avenged_count),
      createdAt: Number(r.created_at),
    }));
  }

  monitorEvents(limit: number): MonitorEventRow[] {
    const cap = Math.min(200, Math.max(1, limit));
    const rows = this.sql.exec('SELECT id, ts, kind, detail FROM events ORDER BY id DESC LIMIT ?', cap);
    return rows.map(r => ({
      id: Number(r.id),
      ts: Number(r.ts),
      kind: String(r.kind),
      detail: String(r.detail),
    }));
  }
}
