// Standalone Bun entry point for local testing or VPS hosting.

import { startAsyncServer } from './server';

const port = Number(process.env.PORT ?? 8788);
const host = process.env.HOST ?? '127.0.0.1';
const dbPath = process.env.DB_PATH ?? 'coded2k5-async.sqlite';
const monitorToken = process.env.MONITOR_TOKEN;
const trustProxy = process.env.TRUST_PROXY === '1';

const running = startAsyncServer({ port, host, dbPath, monitorToken, trustProxy });
console.log(`[coded2k5-async] listening on ${running.url} (db=${dbPath}, monitor=${monitorToken ? 'enabled' : 'disabled'})`);
