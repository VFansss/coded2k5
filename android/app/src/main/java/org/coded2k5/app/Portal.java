package org.coded2k5.app;

import android.content.Context;

import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;

public final class Portal {
    private static JSONObject cached;

    private Portal() {}

    private static JSONObject load(Context ctx) {
        if (cached != null) return cached;
        try (InputStream in = ctx.getAssets().open("web-portal.json")) {
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            byte[] buf = new byte[4096];
            int n;
            while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
            cached = new JSONObject(new String(out.toByteArray(), StandardCharsets.UTF_8));
        } catch (Exception e) {
            cached = new JSONObject();
        }
        return cached;
    }

    public static String text(Context ctx, String key) {
        return load(ctx).optString(key, "");
    }
}
