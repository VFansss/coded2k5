// Self-contained cyber-green admin monitor dashboard for coded2k5 Monthly Async Multiplayer.
// Inspired by relay-save-now and open-oca: zero data baked into HTML, prompts once for MONITOR_TOKEN.

export const MONITOR_PAGE = `<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="robots" content="noindex"><title>coded2k5 · async monitor</title>
<style>
:root { color-scheme: dark; --bg: #050c09; --card: #0a1711; --card2: #0f241b; --line: #1e573e; --ink: #ebfff5; --muted: #7eb59a; --accent: #1ee38b; --ok: #42ffaa; --warn: #ffd166; --bad: #ff7b72; }
* { box-sizing: border-box; }
[hidden] { display: none !important; }
body { margin: 0; font: 14px/1.45 ui-monospace, SFMono-Regular, Menlo, Consolas, monospace; color: var(--ink); background: var(--bg); }
main { max-width: 1120px; margin: 0 auto; padding: 18px 16px 40px; }
header { display: flex; align-items: center; justify-content: space-between; gap: 12px; flex-wrap: wrap; margin-bottom: 18px; border-bottom: 1px solid var(--line); padding-bottom: 12px; }
h1 { font-size: 18px; margin: 0; color: var(--accent); letter-spacing: 0.04em; }
h2 { font-size: 14px; margin: 20px 0 8px; color: var(--ok); text-transform: uppercase; letter-spacing: 0.06em; }
.tools { display: flex; align-items: center; gap: 8px; }
nav { display: flex; gap: 6px; flex-wrap: wrap; margin-bottom: 14px; }
button, select { font: inherit; padding: 6px 12px; border-radius: 8px; border: 1px solid var(--line); background: var(--card); color: var(--ink); cursor: pointer; }
button[aria-pressed="true"] { background: var(--accent); border-color: var(--ok); color: #03150d; font-weight: 700; }
.cards { display: grid; grid-template-columns: repeat(auto-fill, minmax(175px, 1fr)); gap: 8px; margin-bottom: 14px; }
.card { background: var(--card); border: 1px solid var(--line); border-radius: 10px; padding: 10px 12px; }
.card b { display: block; font-size: 22px; color: var(--ok); font-variant-numeric: tabular-nums; }
.card span { color: var(--muted); font-size: 12px; }
.filters { display: flex; gap: 8px; flex-wrap: wrap; align-items: center; margin-bottom: 8px; }
table { width: 100%; border-collapse: collapse; background: var(--card); border: 1px solid var(--line); border-radius: 10px; overflow: hidden; margin-bottom: 14px; }
td, th { text-align: left; padding: 7px 10px; border-bottom: 1px solid #143627; font-size: 13px; }
th { color: var(--muted); background: var(--card2); font-weight: 600; }
td.n { text-align: right; font-variant-numeric: tabular-nums; }
.pill { display: inline-block; padding: 1px 7px; border-radius: 999px; font-size: 11px; font-weight: 700; }
.k-d { background: #3b1313; color: #ff8e80; border: 1px solid #7d2828; }
.k-w { background: #103324; color: #42ffaa; border: 1px solid #1e6e4b; }
.k-u { background: #122c38; color: #6ee7ff; border: 1px solid #245c75; }
.k-l { background: #332a10; color: #ffd166; border: 1px solid #705b20; }
.muted { color: var(--muted); }
.bad { color: var(--bad); }
form { display: flex; gap: 8px; margin: 36px 0; max-width: 460px; }
form input { flex: 1; font: inherit; padding: 8px 10px; border-radius: 8px; border: 1px solid var(--line); background: var(--card); color: var(--ink); }
</style></head><body><main>
<header>
  <h1>A.I.D.A. // CODED2K5 ASYNC MONITOR</h1>
  <div class="tools" id="tools" hidden>
    <button id="refresh" type="button">Refresh</button>
    <button id="logout" type="button">Logout</button>
  </div>
</header>
<form id="login" hidden>
  <input id="token" type="password" placeholder="MONITOR_TOKEN" autocomplete="current-password" required>
  <button>Unlock</button>
</form>
<p id="err" class="bad" hidden></p>
<div id="app" hidden>
  <nav>
    <button data-tab="live" aria-pressed="true">Live Cycle</button>
    <button data-tab="day">Today</button>
    <button data-tab="7d">7 Days</button>
    <button data-tab="30d">30 Days</button>
    <button data-tab="all">All Time</button>
  </nav>
  <section id="view"></section>
  <h2>Monthly Ghosts / Echoes</h2>
  <div class="filters">
    <label class="muted">Filter kind:
      <select id="kind-filter">
        <option value="all">All kinds</option>
        <option value="d">Death echoes</option>
        <option value="w">Weapon found</option>
        <option value="u">Upgrade found</option>
        <option value="l">Weapon level-up</option>
      </select>
    </label>
  </div>
  <table id="echoes"></table>
  <h2>Recent Events</h2>
  <table id="events"></table>
  <p class="muted" id="stamp"></p>
</div>
<script>
const KEY = 'coded2k5-async-monitor-token';
const KIND_LABEL = { d: 'DEATH', w: 'WEAPON', u: 'UPGRADE', l: 'LEVEL UP' };
let tab = 'live', currentMonth = '';
const $ = id => document.getElementById(id);
const esc = s => String(s).replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));
const num = n => (n || 0).toLocaleString('en');
const card = (label, value) => '<div class="card"><b>' + value + '</b><span>' + label + '</span></div>';
function fmtCountdown(sec) {
  const d = Math.floor(sec / 86400);
  const h = Math.floor((sec % 86400) / 3600);
  const m = Math.floor((sec % 3600) / 60);
  return d + 'd ' + h + 'h ' + m + 'm';
}
async function api(path, token) {
  const r = await fetch('/monitor/api/' + path, { headers: { Authorization: 'Bearer ' + token } });
  if (!r.ok) throw Object.assign(new Error('HTTP ' + r.status), { status: r.status });
  return r.json();
}
function renderLive(data) {
  const c = data.cycle;
  currentMonth = c.month;
  const mr = data.monthRequests || {};
  const tr = data.todayRequests || {};
  $('view').innerHTML =
    '<div class="cards">' +
      card('Monthly Cycle', esc(c.month)) +
      card('Monthly Seed', esc(c.seedCode)) +
      card('Cycle Remaining', esc(fmtCountdown(c.remainingSec))) +
      card('Unique Players (Month)', num(c.uniqueAgents)) +
      card('Active Agents (24h)', num(data.activeAgents24h)) +
      card('Monthly Echoes', num(c.totalEchoes)) +
      card('Echoes Avenged', num(data.monthAvenges)) +
      card('All-Time Echoes', num(data.totalAllTimeEchoes)) +
    '</div>' +
    '<h2>Request Counters (Today vs Month)</h2>' +
    '<table><thead><tr><th>Endpoint / Metric</th><th class="n">Today</th><th class="n">This Month</th></tr></thead><tbody>' +
      '<tr><td>Monthly info requests (GET /api/cycle)</td><td class="n">' + num(tr.cycle_info) + '</td><td class="n">' + num(mr.cycle_info) + '</td></tr>' +
      '<tr><td>Floor echo fetches (GET /api/floor)</td><td class="n">' + num(tr.floor_fetch) + '</td><td class="n">' + num(mr.floor_fetch) + '</td></tr>' +
      '<tr><td>Echo submissions (POST /api/echo)</td><td class="n">' + num(tr.echo_post) + '</td><td class="n">' + num(mr.echo_post) + '</td></tr>' +
      '<tr><td>Echo avenges (POST /api/avenge)</td><td class="n">' + num(tr.avenge_post) + '</td><td class="n">' + num(mr.avenge_post) + '</td></tr>' +
      '<tr><td>Rate-limited (HTTP 429)</td><td class="n">' + num(tr.rate_limited) + '</td><td class="n">' + num(mr.rate_limited) + '</td></tr>' +
    '</tbody></table>' +
    '<h2>Monthly Echo Breakdown</h2>' +
    '<div class="cards">' +
      card('Death Echoes', num(c.byKind.d)) +
      card('Weapons Found', num(c.byKind.w)) +
      card('Upgrades Found', num(c.byKind.u)) +
      card('Weapon Level-Ups', num(c.byKind.l)) +
    '</div>';
}
function renderSummary(data) {
  const t = data.totals || {};
  $('view').innerHTML =
    '<div class="cards">' +
      card('Monthly Info Reqs', num(t.cycle_info)) +
      card('Floor Fetches', num(t.floor_fetch)) +
      card('Echo Submissions', num(t.echo_post)) +
      card('Avenges', num(t.avenge_post)) +
      card('Rate-Limited', num(t.rate_limited)) +
    '</div>' +
    '<h2>Daily Traffic (' + esc(data.range) + ')</h2>' +
    '<table><thead><tr><th>Day</th><th class="n">Cycle Info</th><th class="n">Floor Fetch</th><th class="n">Echoes</th><th class="n">Avenges</th><th class="n">429</th></tr></thead><tbody>' +
      (data.days.length ? data.days.map(d =>
        '<tr><td>' + esc(d.day) + '</td><td class="n">' + num(d.cycle_info) + '</td><td class="n">' + num(d.floor_fetch) +
        '</td><td class="n">' + num(d.echo_post) + '</td><td class="n">' + num(d.avenge_post) + '</td><td class="n">' + num(d.rate_limited) + '</td></tr>'
      ).join('') : '<tr><td colspan="6" class="muted">No requests in range.</td></tr>') +
    '</tbody></table>' +
    '<h2>Monthly Archive</h2>' +
    '<table><thead><tr><th>Month</th><th class="n">Players</th><th class="n">Echoes</th><th class="n">Deaths</th><th class="n">Milestones</th></tr></thead><tbody>' +
      (data.months.length ? data.months.map(m =>
        '<tr><td>' + esc(m.month) + '</td><td class="n">' + num(m.agents) + '</td><td class="n">' + num(m.echoes) +
        '</td><td class="n">' + num(m.deaths) + '</td><td class="n">' + num(m.milestones) + '</td></tr>'
      ).join('') : '<tr><td colspan="5" class="muted">No monthly cycles recorded yet.</td></tr>') +
    '</tbody></table>';
}
function renderEchoes(list) {
  $('echoes').innerHTML =
    '<thead><tr><th>Kind</th><th>Agent</th><th>Game</th><th>Floor (Slot)</th><th>Weapon / Lv</th><th>Coords</th><th class="n">Avenged</th><th>Time</th></tr></thead><tbody>' +
    (list.length ? list.map(e =>
      '<tr><td><span class="pill k-' + esc(e.kind) + '">' + esc(KIND_LABEL[e.kind] || e.kind) + '</span></td>' +
      '<td>' + esc(e.agentName) + ' <span class="muted">#' + esc(e.agentId.slice(0, 6)) + '</span></td>' +
      '<td>' + esc(e.game) + '</td>' +
      '<td>S' + (e.sector + 1) + '-' + (e.stage + 1) + '-L' + (e.level + 1) + ' (' + e.slot + ')</td>' +
      '<td>#' + e.weaponId + (e.weaponLevel ? ' Lv.' + e.weaponLevel : '') + '</td>' +
      '<td class="muted">' + e.x + ', ' + e.y + ', ' + e.z + '</td>' +
      '<td class="n">' + num(e.avengedCount) + '</td>' +
      '<td class="muted">' + new Date(e.createdAt).toISOString().slice(0, 16).replace('T', ' ') + '</td></tr>'
    ).join('') : '<tr><td colspan="8" class="muted">No echoes recorded for this filter.</td></tr>') +
    '</tbody>';
}
function renderEvents(list) {
  $('events').innerHTML =
    '<thead><tr><th>Time</th><th>Kind</th><th>Detail</th></tr></thead><tbody>' +
    (list.length ? list.map(ev =>
      '<tr><td class="muted">' + new Date(ev.ts).toISOString().slice(0, 19).replace('T', ' ') + '</td><td>' + esc(ev.kind) + '</td><td>' + esc(ev.detail) + '</td></tr>'
    ).join('') : '<tr><td colspan="3" class="muted">No events yet.</td></tr>') +
    '</tbody>';
}
async function load() {
  const token = localStorage.getItem(KEY) || '';
  if (!token) { $('login').hidden = false; $('app').hidden = true; $('tools').hidden = true; return; }
  $('err').hidden = true;
  try {
    const viewData = tab === 'live' ? await api('live', token) : await api('summary?range=' + tab, token);
    if (tab === 'live') renderLive(viewData); else renderSummary(viewData);
    const kind = $('kind-filter').value;
    const monthParam = currentMonth ? '&m=' + encodeURIComponent(currentMonth) : '';
    const [echoesRes, eventsRes] = await Promise.all([
      api('echoes?k=' + encodeURIComponent(kind) + monthParam + '&n=80', token),
      api('events?n=40', token),
    ]);
    renderEchoes(echoesRes.echoes || []);
    renderEvents(eventsRes.events || []);
    $('login').hidden = true; $('app').hidden = false; $('tools').hidden = false;
    $('stamp').textContent = 'Updated ' + new Date().toISOString();
  } catch (e) {
    if (e.status === 401) { localStorage.removeItem(KEY); $('login').hidden = false; $('app').hidden = true; $('tools').hidden = true; }
    $('err').textContent = 'Error: ' + e.message; $('err').hidden = false;
  }
}
$('login').onsubmit = e => { e.preventDefault(); localStorage.setItem(KEY, $('token').value.trim()); $('token').value = ''; load(); };
$('logout').onclick = () => { localStorage.removeItem(KEY); load(); };
$('refresh').onclick = load;
$('kind-filter').onchange = load;
document.querySelectorAll('nav button').forEach(b => b.onclick = () => {
  tab = b.dataset.tab;
  document.querySelectorAll('nav button').forEach(x => x.setAttribute('aria-pressed', String(x === b)));
  load();
});
load();
</script></body></html>`;
