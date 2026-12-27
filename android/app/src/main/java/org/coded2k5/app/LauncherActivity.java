package org.coded2k5.app;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.res.AssetManager;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.InsetDrawable;
import android.graphics.drawable.StateListDrawable;
import android.net.Uri;
import android.os.Bundle;
import android.provider.DocumentsContract;
import android.view.Gravity;
import android.view.View;
import android.widget.Button;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.Switch;
import android.widget.TextView;
import android.widget.Toast;

import org.hell2k.app.IsoExtractor;
import org.hell2k.app.MemoryCardActivity;
import org.hell2k.app.MemoryCardConfig;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.channels.FileChannel;
import java.nio.file.StandardOpenOption;
import java.time.LocalDate;
import java.util.List;
import java.util.concurrent.Executors;

/**
 * Android dual-game launcher for coded2k5 (feature parity with bomb2k5):
 * - Header with GitHub link
 * - Separate cards for Coded Arms (2005) and Coded Arms: Contagion (2007)
 * - Disc artwork (PIC1.PNG / ICON0.PNG) loaded locally from the user's own ISO
 * - Prominent PLAY button + Change ISO & Remove ISO
 * - Per-game Memory Card recap, E2EE Sync, Export/Import ZIP backup, and Android Files app access
 * - Full Options (60 FPS, Resolution Scale, Show FPS, Skip Intro, Smooth Aim, Invert Y, Debug Mode)
 * - Controls overview + About / Donate / Releases / Compatibility links
 */
public final class LauncherActivity extends Activity {
    private static final int REQ_PICK_CA1 = 1001;
    private static final int REQ_PICK_CA2 = 1002;
    private static final int REQ_EXPORT_CA1 = 2001;
    private static final int REQ_EXPORT_CA2 = 2002;
    private static final int REQ_IMPORT_CA1 = 3001;
    private static final int REQ_IMPORT_CA2 = 3002;

    private static final String[] SCALE_LABELS = {
            "Auto (2×)", "1× (480×272)", "2× (960×544)", "3× (1440×816)", "4× (1920×1088)"
    };

    private static final class GameCard {
        ImageView artwork;
        TextView status;
        Button playBtn;
        View isoActionsRow;
        Button changeBtn;
        Button removeBtn;
        LinearLayout savesBox;
        Button syncBtn;
        Button exportBtn;
        Button importBtn;
    }

    private final GameCard ca1Card = new GameCard();
    private final GameCard ca2Card = new GameCard();
    private Button scaleBtn;
    private volatile boolean unpackingBundled = false;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        // Notify Android's DocumentsUI to refresh roots after an APK update.
        getContentResolver().notifyChange(
                DocumentsContract.buildRootsUri(getPackageName() + ".saves"), null);
        buildUi();
        refreshState();
        if (BuildConfig.HAS_BUNDLED_DISCS && (!hasGame("disc") || !hasGame("disc_contagion"))) {
            unpackBundledDiscs();
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
        refreshState();
    }

    private SharedPreferences prefs() {
        return getSharedPreferences(MemoryCardConfig.PREFS_NAME, MODE_PRIVATE);
    }

    private File discDir(String dirName) {
        return new File(getFilesDir(), dirName);
    }

    private boolean hasGame(String dirName) {
        return new File(discDir(dirName), "PSP_GAME/SYSDIR/BOOT.BIN").isFile();
    }

    private void launchGame(String dirName) {
        SharedPreferences p = prefs();
        Intent intent = new Intent(this, GameActivity.class);
        intent.putExtra(GameActivity.EXTRA_DISC_DIR, dirName);
        intent.putExtra(GameActivity.EXTRA_FPS60, p.getBoolean("fps60", true));
        intent.putExtra(GameActivity.EXTRA_SHOW_FPS, p.getBoolean("show_fps", true));
        intent.putExtra(GameActivity.EXTRA_SMOOTH_AIM, p.getBoolean("smooth_aim", true));
        intent.putExtra(GameActivity.EXTRA_INVERT_Y, p.getBoolean("invert_y", false));
        intent.putExtra(GameActivity.EXTRA_SKIP_INTRO, p.getBoolean("skip_intro", false));
        intent.putExtra(GameActivity.EXTRA_SCALE, p.getInt("scale", 0));
        intent.putExtra(GameActivity.EXTRA_DEBUG_MODE, p.getBoolean("debug_mode", false));
        startActivity(intent);
    }

    private void buildUi() {
        ScrollView scroll = new ScrollView(this);
        scroll.setBackgroundColor(Look.PAGE);

        LinearLayout root = Look.column(this);
        int pad = Look.dp(this, 16);
        root.setPadding(pad, pad, pad, Look.dp(this, 28));

        // Header with Logo, Title, Version, and GitHub button
        LinearLayout header = new LinearLayout(this);
        header.setGravity(Gravity.CENTER_VERTICAL);
        ImageView logo = new ImageView(this);
        logo.setImageResource(R.drawable.logo);
        int logoSz = Look.dp(this, 48);
        header.addView(logo, new LinearLayout.LayoutParams(logoSz, logoSz));

        LinearLayout titles = Look.column(this);
        titles.setPadding(Look.dp(this, 12), 0, Look.dp(this, 8), 0);
        titles.addView(Look.text(this, "CODED2K5", 22, Look.TEXT, true));
        titles.addView(Look.text(this, "CODED ARMS & CONTAGION  //  " + BuildConfig.VERSION_NAME, 12, Look.ACCENT, false));
        header.addView(titles, new LinearLayout.LayoutParams(0, -2, 1));

        String repo = Portal.text(this, "repository");
        if (!repo.isEmpty()) {
            Button ghBtn = makeButton("GitHub", Look.PANEL_ALT, Look.TEXT, 12, 36);
            int hp = Look.dp(this, 12);
            ghBtn.setPadding(hp, 0, hp, 0);
            ghBtn.setOnClickListener(v -> openUrl(repo));
            header.addView(ghBtn, new LinearLayout.LayoutParams(-2, -2));
        }
        root.addView(header);

        int cp = Look.dp(this, 14);

        // Dual Game Cards (each with artwork, Play, Change/Remove ISO, Memory Card recap, Sync, Export/Import ZIP)
        Look.add(root, buildGameCard(ca1Card, "Coded Arms (2005)", "disc", false,
                REQ_PICK_CA1, REQ_EXPORT_CA1, REQ_IMPORT_CA1, cp), 14);
        Look.add(root, buildGameCard(ca2Card, "Coded Arms: Contagion (2007)", "disc_contagion", true,
                REQ_PICK_CA2, REQ_EXPORT_CA2, REQ_IMPORT_CA2, cp), 12);
        Look.add(root, Look.text(this,
                "Tip: Memory Cards for both games are also accessible directly in Android's Files app.",
                12, Look.MUTED, false), 8);

        // Options Card
        LinearLayout optCard = Look.column(this);
        optCard.setPadding(cp, cp, cp, cp);
        optCard.setBackground(Look.surface(this, Look.PANEL, Look.BORDER));
        optCard.addView(Look.text(this, "Options", 16, Look.TEXT, true));
        SharedPreferences p = prefs();

        addToggle(optCard, "60 FPS Mode (adaptive speed)", p.getBoolean("fps60", true),
                v -> p.edit().putBoolean("fps60", v).apply());
        addResolutionPicker(optCard, p);
        addToggle(optCard, "Show FPS (top-left Hold Menu)", p.getBoolean("show_fps", true),
                v -> p.edit().putBoolean("show_fps", v).apply());
        addToggle(optCard, "Skip Intro Movies", p.getBoolean("skip_intro", false),
                v -> p.edit().putBoolean("skip_intro", v).apply());
        addToggle(optCard, "Smooth Aim (Touch Drag & Right Stick)", p.getBoolean("smooth_aim", true),
                v -> p.edit().putBoolean("smooth_aim", v).apply());
        addToggle(optCard, "Invert Y-Axis", p.getBoolean("invert_y", false),
                v -> p.edit().putBoolean("invert_y", v).apply());
        addToggle(optCard, "Debug Mode (Isolated Saves)", p.getBoolean("debug_mode", false),
                v -> {
                    p.edit().putBoolean("debug_mode", v).apply();
                    refreshSaves();
                });
        Look.add(root, optCard, 14);

        // Controls Card (matching bomb2k5 layout)
        LinearLayout ctrlCard = Look.column(this);
        ctrlCard.setPadding(cp, cp, cp, cp);
        ctrlCard.setBackground(Look.surface(this, Look.PANEL, Look.BORDER));
        ctrlCard.addView(Look.text(this, "Controls", 16, Look.TEXT, true));
        addInfoRow(ctrlCard, "Touch (FPS)", "Left stick moves; drag right half (or while holding FIRE) for 1:1 Smooth Aim; radial buttons for Jump, Zoom, Reload and W+/W-.");
        addInfoRow(ctrlCard, "Portrait Mode", "Controls automatically relocate cleanly below the 16:9 viewport when rotated vertically.");
        addInfoRow(ctrlCard, "Hold Menu", "Hold the top-left pill (~0.6s, fills green) to return here. Tap 60 FPS / ORIG right next to it to switch frame rate.");
        addInfoRow(ctrlCard, "Gamepad", "Physical controllers & Android handhelds work out of the box (dual-stick Smooth Aim); touch overlay hides automatically.");
        Look.add(root, ctrlCard, 14);

        // About & Links Card (matching bomb2k5)
        LinearLayout aboutCard = Look.column(this);
        aboutCard.setPadding(cp, cp, cp, cp);
        aboutCard.setBackground(Look.surface(this, Look.PANEL, Look.BORDER));
        aboutCard.addView(Look.text(this, "About coded2k5", 16, Look.TEXT, true));
        Look.add(aboutCard, Look.text(this,
                "Native ARM64 Region JIT recompilation for Coded Arms (2005) and Coded Arms: Contagion (2007). "
                + "Game language follows your device locale automatically when supported by the disc.",
                13, Look.TEXT_2, false), 6);
        Look.add(aboutCard, Look.text(this,
                "Licensed under AGPL-3.0-only (Region JIT is MIT). 0 bytes of copyrighted game data included.",
                12, Look.MUTED, false), 6);

        String donation = Portal.text(this, "donationUrl");
        if (!donation.isEmpty()) {
            Button donateBtn = makeButton("Support the Project (Donate)", Look.ACCENT_BTN, Look.TEXT, 13, 40);
            donateBtn.setOnClickListener(v -> openUrl(donation));
            Look.add(aboutCard, donateBtn, 10);
        }
        if (!repo.isEmpty()) {
            Button relBtn = makeButton("Releases", Look.PANEL_ALT, Look.TEXT, 12, 38);
            relBtn.setOnClickListener(v -> openUrl(repo + "/releases"));
            Button compatBtn = makeButton("Compatibility", Look.PANEL_ALT, Look.TEXT, 12, 38);
            compatBtn.setOnClickListener(v -> openUrl(repo + "/blob/master/docs/COMPATIBILITY.md"));
            Look.add(aboutCard, pair(relBtn, compatBtn), 8);
        }
        Look.add(aboutCard, Look.text(this,
                "Version " + BuildConfig.VERSION_NAME + "  ·  Not affiliated with Konami Digital Entertainment.",
                11, Look.MUTED, false), 10);
        Look.add(root, aboutCard, 14);

        scroll.addView(root);
        setContentView(scroll);
    }

    private LinearLayout buildGameCard(GameCard ui, String title, String dirName, boolean isContagion,
                                       int pickReq, int exportReq, int importReq, int cp) {
        LinearLayout card = Look.column(this);
        card.setPadding(cp, cp, cp, cp);
        card.setBackground(Look.surface(this, Look.PANEL, Look.BORDER));

        ui.artwork = new ImageView(this);
        ui.artwork.setScaleType(ImageView.ScaleType.CENTER_CROP);
        ui.artwork.setVisibility(View.GONE);
        LinearLayout.LayoutParams artLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, Look.dp(this, 132));
        artLp.bottomMargin = Look.dp(this, 10);
        card.addView(ui.artwork, artLp);

        card.addView(Look.text(this, title, 17, Look.TEXT, true));
        ui.status = Look.text(this, "", 12, Look.MUTED, false);
        Look.add(card, ui.status, 3);

        // Prominent primary PLAY button
        ui.playBtn = makeButton("PLAY", Look.ACCENT, Look.ACCENT_INK, 16, 54);
        ui.playBtn.setTypeface(null, Typeface.BOLD);
        ui.playBtn.setOnClickListener(v -> {
            if (hasGame(dirName)) launchGame(dirName);
            else pickIso(pickReq);
        });
        Look.add(card, ui.playBtn, 10);

        // Secondary ISO actions: Change ISO + Remove ISO
        ui.changeBtn = makeButton("Change ISO…", Look.PANEL_ALT, Look.TEXT_2, 12, 34);
        ui.changeBtn.setOnClickListener(v -> pickIso(pickReq));
        ui.removeBtn = makeButton("Remove ISO", Look.PANEL_ALT, Look.ERROR, 12, 34);
        ui.removeBtn.setOnClickListener(v -> confirmRemoveIso(title, dirName));
        ui.isoActionsRow = pair(ui.changeBtn, ui.removeBtn);
        Look.add(card, ui.isoActionsRow, 6);

        // Per-game Memory Card recap + Sync + Export/Import ZIP
        ui.savesBox = Look.column(this);
        Look.add(card, ui.savesBox, 10);

        ui.syncBtn = makeButton(
                isContagion ? "Sync Contagion Memory Card" : "Sync Coded Arms Memory Card",
                Look.ACCENT_BTN, Look.TEXT, 12, 38);
        ui.syncBtn.setOnClickListener(v -> {
            MemoryCardConfig.setContagionMode(isContagion);
            startActivity(new Intent(this, MemoryCardActivity.class));
        });
        Look.add(card, ui.syncBtn, 8);

        ui.exportBtn = makeButton("Export ZIP", Look.PANEL_ALT, Look.TEXT_2, 12, 34);
        ui.exportBtn.setOnClickListener(v -> exportSavesZip(isContagion, exportReq));
        ui.importBtn = makeButton("Import ZIP", Look.PANEL_ALT, Look.TEXT_2, 12, 34);
        ui.importBtn.setOnClickListener(v -> pickFile(importReq));
        Button filesBtn = makeButton("Files", Look.PANEL_ALT, Look.ACCENT, 12, 34);
        filesBtn.setOnClickListener(v -> openInFiles(isContagion));
        Look.add(card, triple(ui.exportBtn, ui.importBtn, filesBtn), 6);

        return card;
    }

    private LinearLayout triple(View left, View mid, View right) {
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        int gap = Look.dp(this, 6);
        LinearLayout.LayoutParams lp1 = new LinearLayout.LayoutParams(0, -2, 1);
        LinearLayout.LayoutParams lp2 = new LinearLayout.LayoutParams(0, -2, 1);
        LinearLayout.LayoutParams lp3 = new LinearLayout.LayoutParams(0, -2, 0.85f);
        lp2.setMarginStart(gap);
        lp3.setMarginStart(gap);
        row.addView(left, lp1);
        row.addView(mid, lp2);
        row.addView(right, lp3);
        return row;
    }

    private void openInFiles(boolean isContagion) {
        Uri rootUri = DocumentsContract.buildRootUri(getPackageName() + ".saves", CodedDocumentsProvider.ROOT_ID);
        try {
            Intent intent = new Intent(Intent.ACTION_VIEW);
            intent.setDataAndType(rootUri, DocumentsContract.Root.MIME_TYPE_ITEM);
            startActivity(intent);
        } catch (ActivityNotFoundException e) {
            try {
                Intent tree = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
                tree.putExtra(DocumentsContract.EXTRA_INITIAL_URI, rootUri);
                startActivity(tree);
            } catch (ActivityNotFoundException e2) {
                Toast.makeText(this, "Open Android's Files app (AOSP Files / Material Files / ZArchiver) to browse coded2k5 saves.",
                        Toast.LENGTH_LONG).show();
            }
        }
    }

    private LinearLayout pair(View left, View right) {
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        LinearLayout.LayoutParams lp1 = new LinearLayout.LayoutParams(0, -2, 1);
        LinearLayout.LayoutParams lp2 = new LinearLayout.LayoutParams(0, -2, 1);
        lp2.setMarginStart(Look.dp(this, 8));
        row.addView(left, lp1);
        row.addView(right, lp2);
        return row;
    }

    private Button makeButton(String label, int bg, int fg, int textSp, int heightDp) {
        Button b = new Button(this);
        b.setText(label);
        b.setTextSize(textSp);
        b.setTextColor(fg);
        b.setBackground(Look.surface(this, bg, Look.BORDER));
        b.setAllCaps(false);
        b.setMinimumHeight(Look.dp(this, heightDp));
        b.setMinHeight(Look.dp(this, heightDp));
        return b;
    }

    private void addToggle(LinearLayout parent, String label, boolean initial, java.util.function.Consumer<Boolean> onChange) {
        LinearLayout row = new LinearLayout(this);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(0, Look.dp(this, 4), 0, Look.dp(this, 4));
        row.addView(Look.text(this, label, 14, Look.TEXT, false), new LinearLayout.LayoutParams(0, -2, 1));
        Switch sw = new Switch(this);
        sw.setShowText(false);
        sw.setThumbTintList(null);
        sw.setTrackTintList(null);
        sw.setTrackDrawable(makeSwitchTrack());
        sw.setThumbDrawable(makeSwitchThumb());
        sw.setSwitchMinWidth(Look.dp(this, 56));
        sw.setMinimumHeight(Look.dp(this, 40));
        sw.setChecked(initial);
        sw.setOnCheckedChangeListener((v, checked) -> onChange.accept(checked));
        row.addView(sw);
        row.setOnClickListener(v -> sw.toggle());
        Look.add(parent, row, 6);
    }

    private StateListDrawable makeSwitchTrack() {
        int w = Look.dp(this, 56);
        int h = Look.dp(this, 28);
        float r = h / 2f;
        int stroke = Look.dp(this, 1.5f);

        GradientDrawable on = new GradientDrawable();
        on.setShape(GradientDrawable.RECTANGLE);
        on.setSize(w, h);
        on.setCornerRadius(r);
        on.setColor(0xFF00E676);
        on.setStroke(stroke, 0xFF7BFFB5);

        GradientDrawable off = new GradientDrawable();
        off.setShape(GradientDrawable.RECTANGLE);
        off.setSize(w, h);
        off.setCornerRadius(r);
        off.setColor(0xFF1F2E28);
        off.setStroke(stroke, 0xFF4F6B5E);

        StateListDrawable states = new StateListDrawable();
        states.addState(new int[]{android.R.attr.state_checked}, on);
        states.addState(new int[]{}, off);
        return states;
    }

    private StateListDrawable makeSwitchThumb() {
        int sz = Look.dp(this, 22);
        int inset = Look.dp(this, 3);

        GradientDrawable on = new GradientDrawable();
        on.setShape(GradientDrawable.OVAL);
        on.setSize(sz, sz);
        on.setColor(0xFFFFFFFF);
        on.setStroke(Look.dp(this, 1), 0xFF00B85C);

        GradientDrawable off = new GradientDrawable();
        off.setShape(GradientDrawable.OVAL);
        off.setSize(sz, sz);
        off.setColor(0xFF9BB2A7);
        off.setStroke(Look.dp(this, 1), 0xFF33473E);

        StateListDrawable states = new StateListDrawable();
        states.addState(new int[]{android.R.attr.state_checked}, new InsetDrawable(on, inset));
        states.addState(new int[]{}, new InsetDrawable(off, inset));
        return states;
    }

    private void addResolutionPicker(LinearLayout parent, SharedPreferences p) {
        int cur = Math.max(0, Math.min(SCALE_LABELS.length - 1, p.getInt("scale", 0)));
        LinearLayout row = new LinearLayout(this);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.addView(Look.text(this, "Resolution Scale", 14, Look.TEXT_2, false), new LinearLayout.LayoutParams(0, -2, 1));
        scaleBtn = makeButton(SCALE_LABELS[cur] + "  ▾", Look.PANEL_ALT, Look.TEXT, 12, 34);
        int hp = Look.dp(this, 10);
        scaleBtn.setPadding(hp, 0, hp, 0);
        scaleBtn.setOnClickListener(v -> {
            int sel = Math.max(0, Math.min(SCALE_LABELS.length - 1, p.getInt("scale", 0)));
            new AlertDialog.Builder(this)
                    .setTitle("Resolution Scale")
                    .setSingleChoiceItems(SCALE_LABELS, sel, (dlg, which) -> {
                        p.edit().putInt("scale", which).apply();
                        scaleBtn.setText(SCALE_LABELS[which] + "  ▾");
                        dlg.dismiss();
                    })
                    .show();
        });
        row.addView(scaleBtn, new LinearLayout.LayoutParams(-2, -2));
        Look.add(parent, row, 10);
    }

    private void addInfoRow(LinearLayout parent, String title, String desc) {
        LinearLayout row = new LinearLayout(this);
        row.setPadding(0, Look.dp(this, 8), 0, Look.dp(this, 4));
        row.addView(Look.text(this, title, 13, Look.ACCENT, true), new LinearLayout.LayoutParams(0, -2, 1.1f));
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, -2, 2.2f);
        lp.setMarginStart(Look.dp(this, 10));
        row.addView(Look.text(this, desc, 12, Look.TEXT_2, false), lp);
        parent.addView(row);
    }

    private void updateGameCard(GameCard ui, String dirName, String playLabel, String expectedIds) {
        boolean ready = hasGame(dirName);
        if (ready) {
            ui.playBtn.setText(playLabel);
            ui.playBtn.setBackground(Look.surface(this, Look.ACCENT, 0xFF42FFAA));
            ui.playBtn.setTextColor(Look.ACCENT_INK);
            ui.status.setText("ISO installed locally · ARM64 Region JIT ready");
            ui.isoActionsRow.setVisibility(View.VISIBLE);
            Bitmap bmp = loadDiscArtwork(discDir(dirName));
            if (bmp != null) {
                ui.artwork.setImageBitmap(bmp);
                ui.artwork.setVisibility(View.VISIBLE);
            } else {
                ui.artwork.setVisibility(View.GONE);
            }
        } else {
            ui.playBtn.setText("SELECT ISO (" + expectedIds + ")");
            ui.playBtn.setBackground(Look.surface(this, Look.PANEL_ALT, Look.BORDER));
            ui.playBtn.setTextColor(Look.TEXT);
            ui.status.setText("No ISO imported yet");
            ui.isoActionsRow.setVisibility(View.GONE);
            ui.artwork.setVisibility(View.GONE);
        }
    }

    private Bitmap loadDiscArtwork(File disc) {
        for (String rel : new String[]{"PSP_GAME/PIC1.PNG", "PSP_GAME/ICON0.PNG"}) {
            File f = new File(disc, rel);
            if (f.isFile()) {
                Bitmap bmp = BitmapFactory.decodeFile(f.getAbsolutePath());
                if (bmp != null) return bmp;
            }
        }
        return null;
    }

    private void refreshSavesFor(GameCard ui, boolean isContagion, boolean debug) {
        if (ui.savesBox == null) return;
        ui.savesBox.removeAllViews();
        File ms = MemoryCardConfig.memoryStickForGame(this, isContagion, debug);
        List<CodedSaveReader.Entry> entries = CodedSaveReader.listForGame(ms, isContagion);
        if (isContagion && entries.isEmpty()) {
            File legacy = MemoryCardConfig.memoryStickForGame(this, false, debug);
            entries = CodedSaveReader.listForGame(legacy, true);
        }
        ui.exportBtn.setEnabled(!entries.isEmpty());
        ui.syncBtn.setEnabled(!debug);
        int sp = Look.dp(this, 8);
        if (entries.isEmpty()) {
            ui.savesBox.addView(Look.text(this,
                    debug ? "Memory Card (Debug): no saves yet." : "Memory Card: no saves yet.",
                    12, Look.MUTED, false));
        } else {
            for (CodedSaveReader.Entry e : entries) {
                LinearLayout row = Look.column(this);
                row.setPadding(sp, sp, sp, sp);
                row.setBackground(Look.surface(this, Look.PANEL_ALT, Look.BORDER));
                row.addView(Look.text(this, e.player + "  ·  " + e.slot, 13, Look.TEXT, true));
                Look.add(row, Look.text(this, e.detail, 12, Look.ACCENT, false), 2);
                Look.add(ui.savesBox, row, 4);
            }
        }
        if (!isContagion) {
            CodedSaveReader.AsyncStats async = CodedSaveReader.readAsyncStats(ms);
            if (async != null) {
                LinearLayout aRow = Look.column(this);
                aRow.setPadding(sp, sp, sp, sp);
                aRow.setBackground(Look.surface(this, 0xFF061B13, async.onlineEnabled ? 0xFF00E676 : Look.BORDER));
                String head = "Async Network: " + (async.onlineEnabled ? "● ONLINE" : "OFFLINE")
                        + (async.monthId.isEmpty() ? "" : ("  ·  " + async.monthId));
                aRow.addView(Look.text(this, head, 12, async.onlineEnabled ? 0xFF7AFFC2 : Look.MUTED, true));
                String stats = "Echoes seen: " + async.seen + "  ·  Avenged: " + async.avenged + "  ·  Shared: " + async.shared;
                Look.add(aRow, Look.text(this, stats, 11, Look.TEXT_2, false), 2);
                Look.add(ui.savesBox, aRow, 6);
            }
        }
    }

    private void refreshSaves() {
        boolean debug = prefs().getBoolean("debug_mode", false);
        refreshSavesFor(ca1Card, false, debug);
        refreshSavesFor(ca2Card, true, debug);
    }

    private void refreshState() {
        updateGameCard(ca1Card, "disc", "PLAY CODED ARMS", "ULES-00124 / ULUS-10019");
        updateGameCard(ca2Card, "disc_contagion", "PLAY CONTAGION", "ULES-00718 / ULUS-10249");
        refreshSaves();
    }

    private void unpackBundledDiscs() {
        if (unpackingBundled) return;
        unpackingBundled = true;
        Executors.newSingleThreadExecutor().execute(() -> {
            try {
                if (!hasGame("disc") && hasBundledAsset("bundled_disc")) {
                    unpackOneBundledDisc("bundled_disc", "disc", ca1Card, "Coded Arms");
                }
                if (!hasGame("disc_contagion") && hasBundledAsset("bundled_disc_contagion")) {
                    unpackOneBundledDisc("bundled_disc_contagion", "disc_contagion", ca2Card, "Contagion");
                }
            } catch (Exception e) {
                runOnUiThread(() -> Toast.makeText(this, "Bundled disc unpack failed: " + e.getMessage(), Toast.LENGTH_LONG).show());
            } finally {
                unpackingBundled = false;
                runOnUiThread(this::refreshState);
            }
        });
    }

    private boolean hasBundledAsset(String assetRoot) {
        try (InputStream ignored = getAssets().open(assetRoot + "/PSP_GAME/SYSDIR/BOOT.BIN")) {
            return true;
        } catch (Exception e) {
            return false;
        }
    }

    private void unpackOneBundledDisc(String assetRoot, String dirName, GameCard ui, String label) throws Exception {
        AssetManager am = getAssets();
        java.util.ArrayList<String> files = new java.util.ArrayList<>();
        collectBundledAssets(am, assetRoot, "", files);
        if (files.isEmpty()) return;

        File staging = new File(getFilesDir(), dirName + "_staging");
        deleteRecursive(staging);
        if (!staging.mkdirs()) throw new java.io.IOException("Cannot create staging directory");

        byte[] buf = new byte[65536];
        int total = files.size();
        int done = 0;
        try {
            for (String rel : files) {
                File out = new File(staging, rel);
                File parent = out.getParentFile();
                if (parent != null && !parent.isDirectory()) {
                    //noinspection ResultOfMethodCallIgnored
                    parent.mkdirs();
                }
                try (InputStream is = am.open(assetRoot + "/" + rel);
                     FileOutputStream fos = new FileOutputStream(out)) {
                    int n;
                    while ((n = is.read(buf)) > 0) fos.write(buf, 0, n);
                }
                done++;
                final int d = done;
                if (d == 1 || d == total || (d % 8) == 0) {
                    runOnUiThread(() -> {
                        if (ui.status != null) {
                            ui.status.setText("Unpacking bundled " + label + "… " + d + "/" + total);
                        }
                    });
                }
            }
            File target = discDir(dirName);
            deleteRecursive(target);
            if (!staging.renameTo(target)) throw new java.io.IOException("Failed to finalize " + dirName);
        } catch (Exception e) {
            deleteRecursive(staging);
            throw e;
        }
        runOnUiThread(this::refreshState);
    }

    private static void collectBundledAssets(AssetManager am, String assetPath, String relPrefix,
                                             java.util.List<String> out) throws java.io.IOException {
        String[] children = am.list(assetPath);
        if (children == null || children.length == 0) {
            if (!relPrefix.isEmpty()) out.add(relPrefix);
            return;
        }
        for (String name : children) {
            String childAsset = assetPath + "/" + name;
            String childRel = relPrefix.isEmpty() ? name : (relPrefix + "/" + name);
            String[] sub = am.list(childAsset);
            if (sub != null && sub.length > 0) collectBundledAssets(am, childAsset, childRel, out);
            else out.add(childRel);
        }
    }

    private void confirmRemoveIso(String title, String dirName) {
        new AlertDialog.Builder(this)
                .setTitle("Remove " + title + " ISO?")
                .setMessage("This removes the local extracted disc files. Your Memory Card saves are kept untouched.")
                .setNegativeButton(android.R.string.cancel, null)
                .setPositiveButton("Remove", (dlg, which) -> {
                    deleteRecursive(discDir(dirName));
                    refreshState();
                    Toast.makeText(this, title + " ISO removed.", Toast.LENGTH_SHORT).show();
                })
                .show();
    }

    private static void deleteRecursive(File f) {
        if (f == null || !f.exists()) return;
        if (f.isDirectory()) {
            File[] children = f.listFiles();
            if (children != null) {
                for (File c : children) deleteRecursive(c);
            }
        }
        //noinspection ResultOfMethodCallIgnored
        f.delete();
    }

    private void openUrl(String url) {
        try {
            startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(url)));
        } catch (ActivityNotFoundException e) {
            Toast.makeText(this, "No browser found: " + url, Toast.LENGTH_LONG).show();
        }
    }

    private void pickIso(int reqCode) {
        pickFile(reqCode);
    }

    private void pickFile(int reqCode) {
        try {
            Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            intent.addCategory(Intent.CATEGORY_OPENABLE);
            intent.setType("*/*");
            startActivityForResult(intent, reqCode);
        } catch (ActivityNotFoundException e) {
            Toast.makeText(this, "No file picker available.", Toast.LENGTH_SHORT).show();
        }
    }

    private void exportSavesZip(boolean isContagion, int reqCode) {
        boolean debug = prefs().getBoolean("debug_mode", false);
        String prefix = isContagion ? "coded2k5-contagion" : "coded2k5-coded-arms";
        String name = prefix + (debug ? "-debug" : "") + "-saves-" + LocalDate.now() + ".zip";
        try {
            Intent intent = new Intent(Intent.ACTION_CREATE_DOCUMENT);
            intent.addCategory(Intent.CATEGORY_OPENABLE);
            intent.setType("application/zip");
            intent.putExtra(Intent.EXTRA_TITLE, name);
            startActivityForResult(intent, reqCode);
        } catch (ActivityNotFoundException e) {
            Toast.makeText(this, "No file picker available.", Toast.LENGTH_SHORT).show();
        }
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (resultCode != RESULT_OK || data == null || data.getData() == null) return;
        Uri uri = data.getData();

        if (requestCode == REQ_EXPORT_CA1 || requestCode == REQ_EXPORT_CA2) {
            boolean isContagion = requestCode == REQ_EXPORT_CA2;
            boolean debug = prefs().getBoolean("debug_mode", false);
            File ms = MemoryCardConfig.memoryStickForGame(this, isContagion, debug);
            try (OutputStream out = getContentResolver().openOutputStream(uri)) {
                if (out == null) throw new IllegalStateException("Cannot write ZIP file");
                int count = SaveBackup.exportZip(ms, isContagion, out);
                Toast.makeText(this, "Exported " + count + " save files.", Toast.LENGTH_SHORT).show();
            } catch (Exception e) {
                Toast.makeText(this, "Export failed: " + e.getMessage(), Toast.LENGTH_LONG).show();
            }
            return;
        }

        if (requestCode == REQ_IMPORT_CA1 || requestCode == REQ_IMPORT_CA2) {
            boolean isContagion = requestCode == REQ_IMPORT_CA2;
            boolean debug = prefs().getBoolean("debug_mode", false);
            File ms = MemoryCardConfig.memoryStickForGame(this, isContagion, debug);
            try (InputStream in = getContentResolver().openInputStream(uri)) {
                if (in == null) throw new IllegalStateException("Cannot read ZIP file");
                int count = SaveBackup.importZip(ms, isContagion, in);
                refreshSaves();
                Toast.makeText(this, "Imported " + count + " save files.", Toast.LENGTH_SHORT).show();
            } catch (Exception e) {
                Toast.makeText(this, "Import failed: " + e.getMessage(), Toast.LENGTH_LONG).show();
            }
            return;
        }

        if (requestCode != REQ_PICK_CA1 && requestCode != REQ_PICK_CA2) return;
        final boolean isContagion = requestCode == REQ_PICK_CA2;
        final String dirName = isContagion ? "disc_contagion" : "disc";
        final GameCard ui = isContagion ? ca2Card : ca1Card;
        ui.status.setText("Importing ISO…");
        ui.playBtn.setEnabled(false);
        ui.changeBtn.setEnabled(false);
        ui.removeBtn.setEnabled(false);
        Executors.newSingleThreadExecutor().execute(() -> {
            File tmp = new File(getCacheDir(), isContagion ? "import_ca2.iso" : "import_ca1.iso");
            File target = discDir(dirName);
            try (InputStream in = getContentResolver().openInputStream(uri);
                 FileOutputStream out = new FileOutputStream(tmp)) {
                if (in == null) throw new IllegalStateException("Cannot open selected file");
                byte[] buf = new byte[1 << 16];
                int n;
                while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
                try (FileChannel ch = FileChannel.open(tmp.toPath(), StandardOpenOption.READ)) {
                    IsoExtractor.extract(ch, target, null);
                }
                runOnUiThread(() -> {
                    ui.playBtn.setEnabled(true);
                    ui.changeBtn.setEnabled(true);
                    ui.removeBtn.setEnabled(true);
                    refreshState();
                    Toast.makeText(this, isContagion ? "Contagion ISO imported!" : "Coded Arms ISO imported!",
                            Toast.LENGTH_SHORT).show();
                });
            } catch (Exception e) {
                runOnUiThread(() -> {
                    ui.playBtn.setEnabled(true);
                    ui.changeBtn.setEnabled(true);
                    ui.removeBtn.setEnabled(true);
                    ui.status.setText("Import failed: " + e.getMessage());
                });
            } finally {
                //noinspection ResultOfMethodCallIgnored
                tmp.delete();
            }
        });
    }
}
