# coded2k5 Async Multiplayer Server

Lightweight monthly asynchronous multiplayer backend and `/monitor` dashboard for **coded2k5**, running on **Bun** (`bun:sqlite`) and **Cloudflare Workers** (SQLite Durable Object).

See [`docs/ASYNC_MULTIPLAYER.md`](../docs/ASYNC_MULTIPLAYER.md) for the full protocol specification.

## Quick start (Bun)

```bash
cd server
MONITOR_TOKEN=dev-secret bun start
# Health:    http://127.0.0.1:8788/health
# Cycle:     http://127.0.0.1:8788/api/cycle?g=ca1
# Dashboard: http://127.0.0.1:8788/monitor
```

## Tests

```bash
cd server
bun test
```

## Cloudflare Workers deploy

```bash
cd server
wrangler secret put MONITOR_TOKEN
wrangler deploy
```
