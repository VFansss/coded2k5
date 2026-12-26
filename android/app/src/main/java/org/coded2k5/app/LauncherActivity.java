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
    private static final int REQ_PICK_ISO = 1001;

    private Button playBtn;
    private TextView statusText;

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

    private File discDir() {
        return new File(getFilesDir(), "disc");
    }

    private boolean hasGame() {
        return new File(discDir(), "PSP_GAME/SYSDIR/BOOT.BIN").isFile();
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
        titles.addView(Look.text(this, "CODED ARMS  //  " + BuildConfig.VERSION_NAME, 12, Look.ACCENT, false));
        header.addView(titles, new LinearLayout.LayoutParams(0, -2, 1));
        root.addView(header);

        // Game Card
        LinearLayout card = Look.column(this);
        int cp = Look.dp(this, 16);
        card.setPadding(cp, cp, cp, cp);
        card.setBackground(Look.surface(this, Look.PANEL, Look.BORDER));
        statusText = Look.text(this, "", 14, Look.TEXT_2, false);
        card.addView(statusText);

        playBtn = makeButton("PLAY CODED ARMS", Look.ACCENT, Look.ACCENT_INK);
        playBtn.setOnClickListener(v -> {
            if (hasGame()) startActivity(new Intent(this, GameActivity.class));
            else pickIso();
        });
        Look.add(card, playBtn, 12);

        Button importBtn = makeButton("Choose Coded Arms ISO", Look.PANEL_ALT, Look.TEXT);
        importBtn.setOnClickListener(v -> pickIso());
        Look.add(card, importBtn, 8);
        Look.add(root, card, 16);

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
                "0 bytes of game data included. Supply your own legal Coded Arms (ULES-00124) ISO. AGPL-3.0-only.",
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
        boolean ready = hasGame();
        playBtn.setText(ready ? "PLAY CODED ARMS" : "SELECT ISO TO BEGIN");
        statusText.setText(ready
                ? "Coded Arms ISO installed locally. Ready for ARM64 Region JIT."
                : "No ISO imported yet. Choose your legal Coded Arms PSP ISO.");
    }

    private void pickIso() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*");
        startActivityForResult(intent, REQ_PICK_ISO);
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode != REQ_PICK_ISO || resultCode != RESULT_OK || data == null || data.getData() == null) return;
        Uri uri = data.getData();
        statusText.setText("Importing ISO…");
        playBtn.setEnabled(false);
        Executors.newSingleThreadExecutor().execute(() -> {
            File tmp = new File(getCacheDir(), "import.iso");
            File target = discDir();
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
                    playBtn.setEnabled(true);
                    refreshState();
                    Toast.makeText(this, "ISO imported!", Toast.LENGTH_SHORT).show();
                });
            } catch (Exception e) {
                runOnUiThread(() -> {
                    playBtn.setEnabled(true);
                    statusText.setText("Import failed: " + e.getMessage());
                });
            } finally {
                //noinspection ResultOfMethodCallIgnored
                tmp.delete();
            }
        });
    }
}
