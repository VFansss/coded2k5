package org.coded2k5.app;

import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * Minimal non-blocking HTTP bridge for Monthly Asynchronous Multiplayer on Android.
 * Runs on a single background thread with a 4s timeout, silently tolerates offline devices,
 * and makes 0 network calls unless native code queues a request.
 */
final class AsyncBridge {
    interface ResponseSink {
        void onResponse(long id, int status, String body);
    }

    private final String baseUrl;
    private final ResponseSink sink;
    private final ExecutorService executor = Executors.newSingleThreadExecutor(r -> {
        Thread t = new Thread(r, "coded2k5-async-http");
        t.setDaemon(true);
        return t;
    });

    AsyncBridge(String baseUrl, ResponseSink sink) {
        String clean = baseUrl == null ? "" : baseUrl.trim();
        while (clean.endsWith("/")) clean = clean.substring(0, clean.length() - 1);
        this.baseUrl = clean;
        this.sink = sink;
    }

    void dispatch(long id, String method, String path, String body) {
        if (baseUrl.isEmpty() || executor.isShutdown()) {
            sink.onResponse(id, 0, "");
            return;
        }
        executor.execute(() -> {
            int status = 0;
            String resp = "";
            HttpURLConnection conn = null;
            try {
                URL url = new URL(baseUrl + path);
                conn = (HttpURLConnection) url.openConnection();
                conn.setRequestMethod(method);
                conn.setConnectTimeout(4000);
                conn.setReadTimeout(4000);
                conn.setRequestProperty("Accept", "application/json");
                if ("POST".equals(method)) {
                    byte[] payload = (body == null ? "" : body).getBytes(StandardCharsets.UTF_8);
                    conn.setDoOutput(true);
                    conn.setRequestProperty("Content-Type", "application/json");
                    conn.setFixedLengthStreamingMode(payload.length);
                    try (OutputStream out = conn.getOutputStream()) {
                        out.write(payload);
                    }
                }
                status = conn.getResponseCode();
                InputStream in = status >= 200 && status < 400 ? conn.getInputStream() : conn.getErrorStream();
                if (in != null) {
                    try (InputStream stream = in) {
                        ByteArrayOutputStream buf = new ByteArrayOutputStream();
                        byte[] chunk = new byte[2048];
                        int n;
                        while ((n = stream.read(chunk)) > 0 && buf.size() < 65536) {
                            buf.write(chunk, 0, n);
                        }
                        resp = buf.toString(StandardCharsets.UTF_8.name());
                    }
                }
            } catch (Exception ignored) {
                status = 0;
                resp = "";
            } finally {
                if (conn != null) conn.disconnect();
            }
            sink.onResponse(id, status, resp);
        });
    }

    void close() {
        executor.shutdownNow();
    }
}
