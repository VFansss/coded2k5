package org.coded2k5.app;

import android.app.Activity;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.view.Gravity;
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
import java.util.concurrent.Executors;

/**
 * Android launcher following the coded2k5 web portal structure & cyber theme:
 * Header, Play / ISO setup card, Settings (60 FPS preselected + Smooth Aim), Memory Card, About.
 */
public final class LauncherActivity extends Activity {
    private static final int REQ_PICK_CA1 = 1001;
    private static final int REQ_PICK_CA2 = 1002;

    private Button playCa1Btn;
    private TextView statusCa1Text;
    private Button playCa2Btn;
    private TextView statusCa2Text;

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
        int pad = Look.dp(this, 18);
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

        int cp = Look.dp(this, 16);

        // Card 1: Coded Arms (2005)
        LinearLayout card1 = Look.column(this);
        card1.setPadding(cp, cp, cp, cp);
        card1.setBackground(Look.surface(this, Look.PANEL, Look.BORDER));
        card1.addView(Look.text(this, "Coded Arms (2005)", 16, Look.TEXT, true));
        statusCa1Text = Look.text(this, "", 13, Look.TEXT_2, false);
        Look.add(card1, statusCa1Text, 4);

        playCa1Btn = makeButton("PLAY CODED ARMS", Look.ACCENT, Look.ACCENT_INK);
        playCa1Btn.setOnClickListener(v -> {
            if (hasGame("disc")) launchGame("disc");
            else pickIso(REQ_PICK_CA1);
        });
        Look.add(card1, playCa1Btn, 10);

        Button importCa1Btn = makeButton("Choose Coded Arms ISO (ULES-00124 / ULUS-10019)", Look.PANEL_ALT, Look.TEXT);
        importCa1Btn.setOnClickListener(v -> pickIso(REQ_PICK_CA1));
        Look.add(card1, importCa1Btn, 8);
        Look.add(root, card1, 14);

        // Card 2: Coded Arms: Contagion (2007)
        LinearLayout card2 = Look.column(this);
        card2.setPadding(cp, cp, cp, cp);
        card2.setBackground(Look.surface(this, Look.PANEL, Look.BORDER));
        card2.addView(Look.text(this, "Coded Arms: Contagion (2007)", 16, Look.TEXT, true));
        statusCa2Text = Look.text(this, "", 13, Look.TEXT_2, false);
        Look.add(card2, statusCa2Text, 4);

        playCa2Btn = makeButton("PLAY CONTAGION", Look.ACCENT, Look.ACCENT_INK);
        playCa2Btn.setOnClickListener(v -> {
            if (hasGame("disc_contagion")) launchGame("disc_contagion");
            else pickIso(REQ_PICK_CA2);
        });
        Look.add(card2, playCa2Btn, 10);

        Button importCa2Btn = makeButton("Choose Contagion ISO (ULES-00718 / ULUS-10249)", Look.PANEL_ALT, Look.TEXT);
        importCa2Btn.setOnClickListener(v -> pickIso(REQ_PICK_CA2));
        Look.add(card2, importCa2Btn, 8);
        Look.add(root, card2, 14);

        // Settings Card (60 FPS preselected + Smooth Aim)
        LinearLayout optCard = Look.column(this);
        optCard.setPadding(cp, cp, cp, cp);
        optCard.setBackground(Look.surface(this, Look.PANEL, Look.BORDER));
        optCard.addView(Look.text(this, "Options", 16, Look.TEXT, true));
        var prefs = getSharedPreferences(MemoryCardConfig.PREFS_NAME, MODE_PRIVATE);

        addToggle(optCard, "60 FPS Pacing (preselected)", prefs.getBoolean("fps60", true),
                v -> prefs.edit().putBoolean("fps60", v).apply());
        addToggle(optCard, "Smooth Aim (Touch Drag & Right Stick)", prefs.getBoolean("smooth_aim", true),
                v -> prefs.edit().putBoolean("smooth_aim", v).apply());
        addToggle(optCard, "Invert Y-Axis", prefs.getBoolean("invert_y", false),
                v -> prefs.edit().putBoolean("invert_y", v).apply());
        addToggle(optCard, "Debug Mode (Isolated Saves)", prefs.getBoolean("debug_mode", false),
                v -> prefs.edit().putBoolean("debug_mode", v).apply());
        Look.add(root, optCard, 14);

        // Memory Card
        LinearLayout mcCard = Look.column(this);
        mcCard.setPadding(cp, cp, cp, cp);
        mcCard.setBackground(Look.surface(this, Look.PANEL, Look.BORDER));
        mcCard.addView(Look.text(this, "Memory Card", 16, Look.TEXT, true));
        Look.add(mcCard, Look.text(this, "Sync CODED.ARM saves end-to-end across Web, Windows, and Android via relay-save-now.", 13, Look.MUTED, false), 6);
        Button mcBtn = makeButton("Open Memory Card Sync", Look.ACCENT_BTN, Look.TEXT);
        mcBtn.setOnClickListener(v -> startActivity(new Intent(this, MemoryCardActivity.class)));
        Look.add(mcCard, mcBtn, 10);
        Look.add(root, mcCard, 14);

        // About
        Look.add(root, Look.text(this,
                "0 bytes of game data included. Supply your own legal Coded Arms or Contagion PSP ISOs. AGPL-3.0-only.",
                12, Look.MUTED, false), 16);

        scroll.addView(root);
        setContentView(scroll);
    }

    private Button makeButton(String label, int bg, int fg) {
        Button b = new Button(this);
        b.setText(label);
        b.setTextColor(fg);
        b.setBackground(Look.surface(this, bg, Look.BORDER));
        b.setAllCaps(false);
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

    private void refreshState() {
        boolean ready1 = hasGame("disc");
        playCa1Btn.setText(ready1 ? "PLAY CODED ARMS" : "SELECT CODED ARMS ISO");
        statusCa1Text.setText(ready1
                ? "ISO installed locally. Ready for ARM64 Region JIT."
                : "No ISO imported yet (ULES-00124 / ULUS-10019).");

        boolean ready2 = hasGame("disc_contagion");
        playCa2Btn.setText(ready2 ? "PLAY CONTAGION" : "SELECT CONTAGION ISO");
        statusCa2Text.setText(ready2
                ? "ISO installed locally. Ready for ARM64 Region JIT."
                : "No ISO imported yet (ULES-00718 / ULUS-10249).");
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
        final Button btn = isContagion ? playCa2Btn : playCa1Btn;
        final TextView status = isContagion ? statusCa2Text : statusCa1Text;
        Uri uri = data.getData();
        status.setText("Importing ISO…");
        btn.setEnabled(false);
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
                    btn.setEnabled(true);
                    refreshState();
                    Toast.makeText(this, isContagion ? "Contagion ISO imported!" : "Coded Arms ISO imported!",
                            Toast.LENGTH_SHORT).show();
                });
            } catch (Exception e) {
                runOnUiThread(() -> {
                    btn.setEnabled(true);
                    status.setText("Import failed: " + e.getMessage());
                });
            } finally {
                //noinspection ResultOfMethodCallIgnored
                tmp.delete();
            }
        });
    }
}
