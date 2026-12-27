package org.hell2k.app;

import android.content.Context;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.LinearLayout;
import android.widget.TextView;

import org.coded2k5.app.Look;

import java.time.Instant;
import java.time.ZoneId;
import java.time.format.DateTimeFormatter;
import java.time.format.DateTimeParseException;
import java.util.Locale;

/**
 * Rich Memory Card save summary card for Android Sync (Coded Arms & Contagion),
 * displaying PARAM.SFO profile, sector/stage, playtime, decoded files / missions,
 * async echoes telemetry, and +/- comparison deltas.
 */
public final class SaveCard {
    private static final int BAR_CYAN = 0xFF3DF59C;
    private static final int BAR_AMBER = 0xFFEFB52C;

    private SaveCard() {}

    public static LinearLayout build(Context context, String title, SaveSummary save, String emptyNote, SaveSummary.SaveDelta delta) {
        LinearLayout card = Look.column(context);
        int inset = Look.dp(context, 14);
        card.setPadding(inset, inset, inset, inset);
        card.setBackground(Look.surface(context, Look.PANEL, Look.BORDER));

        // Title + optional comparison status pill
        LinearLayout headRow = new LinearLayout(context);
        headRow.setOrientation(LinearLayout.HORIZONTAL);
        headRow.setGravity(Gravity.CENTER_VERTICAL);
        TextView head = Look.text(context, title, 15, Look.ACCENT, true);
        headRow.addView(head, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        if (delta != null) {
            if (delta.gameMismatch) {
                headRow.addView(pill(context, "DIFFERENT GAME", 0xFFFF8A8A, 0xFF42161C, 0xFFFF5C5C));
            } else if (delta.identical) {
                headRow.addView(pill(context, "IN SYNC", 0xFF66FFB2, 0xFF143824, 0xFF3DF59C));
            } else if (delta.isPureUpgrade) {
                headRow.addView(pill(context, "NEWER", 0xFF66FFB2, 0xFF143824, 0xFF3DF59C));
            } else if (!delta.regressions.isEmpty()) {
                headRow.addView(pill(context, "OLDER", 0xFFFFD080, 0xFF3D2B10, 0xFFEFB52C));
            }
        }
        card.addView(headRow);

        if (save == null) {
            Look.add(card, Look.text(context, emptyNote, 13, Look.MUTED, false), 8);
            return card;
        }

        // Subtitle: local timestamp + slot ID
        String when = formatDate(save.updatedAt);
        StringBuilder subText = new StringBuilder();
        if (!when.isEmpty()) subText.append("Saved: ").append(when);
        if (!save.slot.isEmpty()) {
            if (subText.length() > 0) subText.append("  \u00B7  ");
            subText.append(save.slot);
        }
        if (subText.length() > 0) {
            Look.add(card, Look.text(context, subText.toString(), 12, Look.MUTED, false), 4);
        }

        // Player name + Game tag
        String player = !save.playerName.isEmpty()
                ? save.playerName
                : (SaveSummary.GAME_CA2.equals(save.game) ? "Agent" : "NewData");
        LinearLayout profileRow = new LinearLayout(context);
        profileRow.setOrientation(LinearLayout.HORIZONTAL);
        profileRow.setGravity(Gravity.CENTER_VERTICAL);
        TextView playerTv = Look.text(context, player, 17, Look.TEXT, true);
        profileRow.addView(playerTv, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        if (!save.game.isEmpty()) {
            String tag = SaveSummary.GAME_CA2.equals(save.game) ? "CONTAGION" : "CODED ARMS";
            profileRow.addView(pill(context, tag, Look.TEXT_2, Look.PANEL_ALT, Look.BORDER));
        }
        Look.add(card, profileRow, 10);

        boolean showedRichInfo = false;

        // Sector / Stage display box (like hell2k's LCD display)
        if (!save.location.isEmpty()) {
            showedRichInfo = true;
            LinearLayout locRow = new LinearLayout(context);
            locRow.setOrientation(LinearLayout.HORIZONTAL);
            locRow.setGravity(Gravity.CENTER_VERTICAL);
            TextView locBox = new TextView(context);
            locBox.setText(save.location);
            locBox.setTextColor(Look.OK);
            locBox.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
            locBox.setTypeface(Typeface.MONOSPACE, Typeface.BOLD);
            locBox.setPadding(Look.dp(context, 10), Look.dp(context, 6), Look.dp(context, 10), Look.dp(context, 6));
            locBox.setBackground(Look.surface(context, Look.LCD, Look.BORDER));
            locRow.addView(locBox, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
            if (delta != null && delta.hasSectorDelta && delta.sectorDelta != 0) {
                String txt = (delta.sectorDelta > 0 ? "+" : "") + delta.sectorDelta + " sector";
                locRow.addView(deltaBadge(context, txt, delta.sectorDelta > 0));
            }
            Look.add(card, locRow, 8);
        }

        // Playtime (Jack in time) row + +/-HH:MM:SS delta
        if (!save.playTime.isEmpty()) {
            showedRichInfo = true;
            LinearLayout timeRow = new LinearLayout(context);
            timeRow.setOrientation(LinearLayout.HORIZONTAL);
            timeRow.setGravity(Gravity.CENTER_VERTICAL);
            timeRow.addView(Look.text(context, "Jack in time", 13, Look.TEXT_2, false),
                    new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
            if (delta != null && delta.hasPlayTimeDelta && delta.playTimeDeltaSec != 0) {
                timeRow.addView(deltaBadge(context, SaveSummary.formatSignedDuration(delta.playTimeDeltaSec), delta.playTimeDeltaSec > 0));
            }
            TextView timeVal = new TextView(context);
            timeVal.setText(save.playTime);
            timeVal.setTextColor(Look.OK);
            timeVal.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
            timeVal.setTypeface(Typeface.MONOSPACE, Typeface.BOLD);
            LinearLayout.LayoutParams tvLp = new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            tvLp.leftMargin = Look.dp(context, 8);
            timeRow.addView(timeVal, tvLp);
            Look.add(card, timeRow, 8);
        }

        // Coded Arms: Files decoded bar + +/- delta
        if (save.filesDecoded >= 0) {
            showedRichInfo = true;
            Look.add(card, progressRow(
                    context,
                    "Files decoded",
                    String.valueOf(save.filesDecoded),
                    Math.min(100, Math.round((save.filesDecoded * 100f) / SaveSummary.CA1_FILES_BAR_CAP)),
                    BAR_CYAN,
                    delta != null && delta.hasFilesDelta ? delta.filesDelta : 0), 8);
        }

        // Contagion: Missions unlocked bar + Videos
        if (save.missionsUnlocked >= 0) {
            showedRichInfo = true;
            int pct = Math.min(100, Math.round((save.missionsUnlocked * 100f) / SaveSummary.CA2_MISSIONS_TOTAL));
            Look.add(card, progressRow(
                    context,
                    "Missions unlocked",
                    save.missionsUnlocked + " / " + SaveSummary.CA2_MISSIONS_TOTAL,
                    pct,
                    BAR_AMBER,
                    delta != null && delta.hasMissionsDelta ? delta.missionsDelta : 0), 8);
        }
        if (save.videosUnlocked > 0) {
            showedRichInfo = true;
            Look.add(card, Look.text(context, "Videos unlocked: " + save.videosUnlocked, 12, Look.TEXT_2, false), 4);
        }

        // Async Echoes telemetry (when present)
        if (save.echoesSeen > 0 || save.echoesAvenged > 0 || save.echoesShared > 0) {
            Look.add(card, Look.text(context,
                    String.format(Locale.US, "Online Echoes: %d seen  \u00B7  %d avenged  \u00B7  %d shared",
                            save.echoesSeen, save.echoesAvenged, save.echoesShared),
                    12, Look.ACCENT, false), 8);
        }

        // Fallback if PARAM.SFO was missing or had an unexpected format
        if (!showedRichInfo) {
            String fallback = !save.detail.isEmpty() ? save.detail : save.describe();
            Look.add(card, Look.text(context, fallback, 13, Look.TEXT_2, false), 8);
        }

        // Subtle file footer
        if (save.sizeBytes > 0) {
            String fname = !save.fileName.isEmpty() ? save.fileName : "CODED.ARM";
            Look.add(card, Look.text(context,
                    String.format(Locale.US, "%s  \u00B7  %.1f KB", fname, save.sizeBytes / 1024.0),
                    11, Look.MUTED, false), 8);
        }
        return card;
    }

    private static TextView pill(Context context, String text, int fg, int bg, int border) {
        TextView tv = new TextView(context);
        tv.setText(text);
        tv.setTextColor(fg);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10);
        tv.setTypeface(Typeface.DEFAULT_BOLD);
        tv.setPadding(Look.dp(context, 7), Look.dp(context, 3), Look.dp(context, 7), Look.dp(context, 3));
        tv.setBackground(Look.surface(context, bg, border));
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.leftMargin = Look.dp(context, 8);
        tv.setLayoutParams(lp);
        return tv;
    }

    private static TextView deltaBadge(Context context, String text, boolean positive) {
        return pill(context, text,
                positive ? 0xFF66FFB2 : 0xFFFF8A8A,
                positive ? 0xFF143824 : 0xFF42161C,
                positive ? 0xFF3DF59C : 0xFFFF5C5C);
    }

    private static LinearLayout progressRow(Context context, String label, String valueText, int pct, int barColor, int deltaVal) {
        int clampedPct = Math.max(0, Math.min(100, pct));
        LinearLayout wrap = Look.column(context);
        LinearLayout row = new LinearLayout(context);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);

        row.addView(Look.text(context, label, 13, Look.TEXT_2, false),
                new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        if (deltaVal != 0) {
            row.addView(deltaBadge(context, (deltaVal > 0 ? "+" : "") + deltaVal, deltaVal > 0));
        }
        TextView valTv = Look.text(context, valueText, 13, Look.TEXT, true);
        LinearLayout.LayoutParams vlp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        vlp.leftMargin = Look.dp(context, 8);
        row.addView(valTv, vlp);
        wrap.addView(row);

        LinearLayout track = new LinearLayout(context);
        track.setOrientation(LinearLayout.HORIZONTAL);
        GradientDrawable bg = new GradientDrawable();
        bg.setColor(Look.PANEL_ALT);
        bg.setCornerRadius(Look.dp(context, 3));
        track.setBackground(bg);
        LinearLayout.LayoutParams tlp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, Look.dp(context, 6));
        tlp.topMargin = Look.dp(context, 4);
        if (clampedPct > 0) {
            View fill = new View(context);
            GradientDrawable fg = new GradientDrawable();
            fg.setColor(barColor);
            fg.setCornerRadius(Look.dp(context, 3));
            fill.setBackground(fg);
            track.addView(fill, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, clampedPct));
        }
        if (clampedPct < 100) {
            track.addView(new View(context), new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 100 - clampedPct));
        }
        wrap.addView(track, tlp);
        return wrap;
    }

    private static String formatDate(String iso) {
        if (iso == null || iso.isEmpty()) return "";
        try {
            return DateTimeFormatter.ofPattern("MMM d, yyyy, HH:mm", Locale.US)
                    .withZone(ZoneId.systemDefault())
                    .format(Instant.parse(iso));
        } catch (DateTimeParseException e) {
            return iso.length() >= 16 ? iso.substring(0, 16).replace('T', ' ') : iso;
        }
    }
}
