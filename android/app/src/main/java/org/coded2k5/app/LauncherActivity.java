package org.coded2k5.app;

import android.app.Activity;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Typeface;
import android.net.Uri;
import android.os.Bundle;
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
import java.nio.channels.FileChannel;
import java.nio.file.StandardOpenOption;
import java.util.List;
import java.util.concurrent.Executors;

/**
 * Android dual-game launcher for coded2k5:
 * - Separate cards for Coded Arms (2005) and Coded Arms: Contagion (2007)
 * - Displays disc artwork (PIC1.PNG / ICON0.PNG) loaded locally from the player's own extracted ISO
 * - Prominent PLAY button + compact secondary "Change ISO" button
 * - Options (60 FPS preselected, Show FPS, Smooth Aim, Invert Y, Debug Mode)
 * - Live Memory Card savegame recap (both games) + E2EE Sync
 */
public final class LauncherActivity extends Activity {
    private static final int REQ_PICK_CA1 = 1001;
    private static final int REQ_PICK_CA2 = 1002;

    private static final class GameCard {
        ImageView artwork;
        TextView status;
        Button playBtn;
        Button changeBtn;
        LinearLayout savesBox;
        Button syncBtn;
    }

    private final GameCard ca1Card = new GameCard();
    private final GameCard ca2Card = new GameCard();

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        buildUi();
        refreshState();
    }

    @Override
    protected void onResume() {
        super.onResume();
        refreshState();
    }

    private File discDir(String dirName) {
        return new File(getFilesDir(), dirName);
    }

    private boolean hasGame(String dirName) {
        return new File(discDir(dirName), "PSP_GAME/SYSDIR/BOOT.BIN").isFile();
    }

    private void launchGame(String dirName) {
        Intent intent = new Intent(this, GameActivity.class);
        intent.putExtra(GameActivity.EXTRA_DISC_DIR, dirName);
        startActivity(intent);
    }

    private void buildUi() {
        ScrollView scroll = new ScrollView(this);
        scroll.setBackgroundColor(Look.PAGE);

        LinearLayout root = Look.column(this);
        int pad = Look.dp(this, 16);
        root.setPadding(pad, pad, pad, pad);

        // Header
        LinearLayout header = new LinearLayout(this);
        header.setGravity(Gravity.CENTER_VERTICAL);
        ImageView logo = new ImageView(this);
        logo.setImageResource(R.drawable.logo);
        int logoSz = Look.dp(this, 48);
        header.addView(logo, new LinearLayout.LayoutParams(logoSz, logoSz));

        LinearLayout titles = Look.column(this);
        titles.setPadding(Look.dp(this, 12), 0, 0, 0);
        titles.addView(Look.text(this, "CODED2K5", 22, Look.TEXT, true));
        titles.addView(Look.text(this, "CODED ARMS & CONTAGION  //  " + BuildConfig.VERSION_NAME, 12, Look.ACCENT, false));
        header.addView(titles, new LinearLayout.LayoutParams(0, -2, 1));
        root.addView(header);

        int cp = Look.dp(this, 14);

        // Dual Game Cards (each with its own Memory Card recap & Sync button)
        Look.add(root, buildGameCard(ca1Card, "Coded Arms (2005)", "disc", false, REQ_PICK_CA1, cp), 14);
        Look.add(root, buildGameCard(ca2Card, "Coded Arms: Contagion (2007)", "disc_contagion", true, REQ_PICK_CA2, cp), 12);

        // Settings Card (60 FPS + Show FPS + Smooth Aim preselected)
        LinearLayout optCard = Look.column(this);
        optCard.setPadding(cp, cp, cp, cp);
        optCard.setBackground(Look.surface(this, Look.PANEL, Look.BORDER));
        optCard.addView(Look.text(this, "Options", 16, Look.TEXT, true));
        var prefs = getSharedPreferences(MemoryCardConfig.PREFS_NAME, MODE_PRIVATE);

        addToggle(optCard, "60 FPS Mode (adaptive speed)", prefs.getBoolean("fps60", true),
                v -> prefs.edit().putBoolean("fps60", v).apply());
        addToggle(optCard, "Show FPS (top-left Hold Menu)", prefs.getBoolean("show_fps", true),
                v -> prefs.edit().putBoolean("show_fps", v).apply());
        addToggle(optCard, "Smooth Aim (Touch Drag & Right Stick)", prefs.getBoolean("smooth_aim", true),
                v -> prefs.edit().putBoolean("smooth_aim", v).apply());
        addToggle(optCard, "Invert Y-Axis", prefs.getBoolean("invert_y", false),
                v -> prefs.edit().putBoolean("invert_y", v).apply());
        addToggle(optCard, "Debug Mode (Isolated Saves)", prefs.getBoolean("debug_mode", false),
                v -> {
                    prefs.edit().putBoolean("debug_mode", v).apply();
                    refreshSaves();
                });
        Look.add(root, optCard, 14);

        // About
        Look.add(root, Look.text(this,
                "0 bytes of game data included. Artwork and saves are read locally from your own legal PSP ISOs. AGPL-3.0-only.",
                12, Look.MUTED, false), 14);

        scroll.addView(root);
        setContentView(scroll);
    }

    private LinearLayout buildGameCard(GameCard ui, String title, String dirName, boolean isContagion, int reqCode, int cp) {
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
            else pickIso(reqCode);
        });
        Look.add(card, ui.playBtn, 10);

        // Compact secondary Change ISO button
        ui.changeBtn = makeButton("Change ISO…", Look.PANEL_ALT, Look.TEXT_2, 12, 34);
        ui.changeBtn.setOnClickListener(v -> pickIso(reqCode));
        Look.add(card, ui.changeBtn, 6);

        // Per-game Memory Card recap + dedicated Sync button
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

        return card;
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
        row.addView(Look.text(this, label, 14, Look.TEXT_2, false), new LinearLayout.LayoutParams(0, -2, 1));
        Switch sw = new Switch(this);
        sw.setChecked(initial);
        sw.setOnCheckedChangeListener((v, checked) -> onChange.accept(checked));
        row.addView(sw);
        Look.add(parent, row, 10);
    }

    private void updateGameCard(GameCard ui, String dirName, String playLabel, String expectedIds) {
        boolean ready = hasGame(dirName);
        if (ready) {
            ui.playBtn.setText(playLabel);
            ui.playBtn.setBackground(Look.surface(this, Look.ACCENT, 0xFF42FFAA));
            ui.playBtn.setTextColor(Look.ACCENT_INK);
            ui.status.setText("ISO installed locally · ARM64 Region JIT ready");
            ui.changeBtn.setVisibility(View.VISIBLE);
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
            ui.changeBtn.setVisibility(View.GONE);
            ui.artwork.setVisibility(View.GONE);
        }
    }

    private Bitmap loadDiscArtwork(File disc) {
        // Load official disc banner (PIC1.PNG) or icon (ICON0.PNG) directly from the user's extracted ISO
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
        // Also check legacy shared ms0 if Contagion saves were created before the split
        if (isContagion && entries.isEmpty()) {
            File legacy = MemoryCardConfig.memoryStickForGame(this, false, debug);
            entries = CodedSaveReader.listForGame(legacy, true);
        }
        if (entries.isEmpty()) {
            ui.savesBox.addView(Look.text(this,
                    debug ? "Memory Card (Debug): no saves yet." : "Memory Card: no saves yet.",
                    12, Look.MUTED, false));
            return;
        }
        int sp = Look.dp(this, 8);
        for (CodedSaveReader.Entry e : entries) {
            LinearLayout row = Look.column(this);
            row.setPadding(sp, sp, sp, sp);
            row.setBackground(Look.surface(this, Look.PANEL_ALT, Look.BORDER));
            row.addView(Look.text(this, e.player + "  ·  " + e.slot, 13, Look.TEXT, true));
            Look.add(row, Look.text(this, e.detail, 12, Look.ACCENT, false), 2);
            Look.add(ui.savesBox, row, 4);
        }
    }

    private void refreshSaves() {
        var prefs = getSharedPreferences(MemoryCardConfig.PREFS_NAME, MODE_PRIVATE);
        boolean debug = prefs.getBoolean("debug_mode", false);
        refreshSavesFor(ca1Card, false, debug);
        refreshSavesFor(ca2Card, true, debug);
    }

    private void refreshState() {
        updateGameCard(ca1Card, "disc", "PLAY CODED ARMS", "ULES-00124 / ULUS-10019");
        updateGameCard(ca2Card, "disc_contagion", "PLAY CONTAGION", "ULES-00718 / ULUS-10249");
        refreshSaves();
    }

    private void pickIso(int reqCode) {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*");
        startActivityForResult(intent, reqCode);
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if ((requestCode != REQ_PICK_CA1 && requestCode != REQ_PICK_CA2)
                || resultCode != RESULT_OK || data == null || data.getData() == null) return;
        final boolean isContagion = requestCode == REQ_PICK_CA2;
        final String dirName = isContagion ? "disc_contagion" : "disc";
        final GameCard ui = isContagion ? ca2Card : ca1Card;
        Uri uri = data.getData();
        ui.status.setText("Importing ISO…");
        ui.playBtn.setEnabled(false);
        ui.changeBtn.setEnabled(false);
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
                    refreshState();
                    Toast.makeText(this, isContagion ? "Contagion ISO imported!" : "Coded Arms ISO imported!",
                            Toast.LENGTH_SHORT).show();
                });
            } catch (Exception e) {
                runOnUiThread(() -> {
                    ui.playBtn.setEnabled(true);
                    ui.changeBtn.setEnabled(true);
                    ui.status.setText("Import failed: " + e.getMessage());
                });
            } finally {
                //noinspection ResultOfMethodCallIgnored
                tmp.delete();
            }
        });
    }
}
