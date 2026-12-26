package org.hell2k.app;

import android.content.Context;
import android.widget.LinearLayout;

import org.coded2k5.app.Look;

public final class SaveCard {
    private SaveCard() {}

    public static LinearLayout build(Context context, String title, SaveSummary save, String emptyNote, SaveSummary.SaveDelta delta) {
        LinearLayout card = Look.column(context);
        int inset = Look.dp(context, 14);
        card.setPadding(inset, inset, inset, inset);
        card.setBackground(Look.surface(context, Look.PANEL, Look.BORDER));
        card.addView(Look.text(context, title, 15, Look.TEXT_2, true));
        if (save == null) {
            Look.add(card, Look.text(context, emptyNote, 14, Look.MUTED, false), 8);
            return card;
        }
        Look.add(card, Look.text(context, save.describe(), 15, Look.OK, true), 8);
        if (!save.updatedAt.isEmpty()) {
            Look.add(card, Look.text(context, "Updated: " + save.updatedAt, 12, Look.MUTED, false), 4);
        }
        return card;
    }
}
