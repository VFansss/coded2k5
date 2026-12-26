package org.coded2k5.app;

import android.content.Context;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.util.TypedValue;
import android.view.View;
import android.widget.LinearLayout;
import android.widget.TextView;

/** Cyber-terminal palette and UI helpers matching web/themes/cyber.css. */
public final class Look {
    public static final int PAGE = 0xFF050C09;
    public static final int PANEL = 0xFF0A1711;
    public static final int PANEL_ALT = 0xFF0F241B;
    public static final int WELL = 0xFF06100C;
    public static final int TAB = 0xFF0C1D15;
    public static final int BORDER = 0xFF1E573E;
    public static final int TEXT = 0xFFEBFFF5;
    public static final int TEXT_2 = 0xFFB9E5CF;
    public static final int MUTED = 0xFF7EB59A;
    public static final int ACCENT = 0xFF1EE38B;
    public static final int ACCENT_BTN = 0xFF0E7A4A;
    public static final int ACCENT_INK = 0xFF03150D;
    public static final int LCD = 0xFF0C261B;
    public static final int OK = 0xFF42FFAA;
    public static final int ERROR = 0xFFFF8E80;

    private Look() {}

    public static int dp(Context ctx, float value) {
        return Math.round(TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, value, ctx.getResources().getDisplayMetrics()));
    }

    public static GradientDrawable surface(Context ctx, int fill, int stroke) {
        GradientDrawable d = new GradientDrawable();
        d.setColor(fill);
        d.setStroke(dp(ctx, 1), stroke);
        d.setCornerRadius(dp(ctx, 10));
        return d;
    }

    public static LinearLayout column(Context ctx) {
        LinearLayout l = new LinearLayout(ctx);
        l.setOrientation(LinearLayout.VERTICAL);
        return l;
    }

    public static TextView text(Context ctx, String s, float sp, int color, boolean bold) {
        TextView tv = new TextView(ctx);
        tv.setText(s);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, sp);
        tv.setTextColor(color);
        if (bold) tv.setTypeface(Typeface.DEFAULT_BOLD);
        return tv;
    }

    public static void add(LinearLayout parent, View child, int topDp) {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, -2);
        lp.topMargin = dp(parent.getContext(), topDp);
        parent.addView(child, lp);
    }
}
