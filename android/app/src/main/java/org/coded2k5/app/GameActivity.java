package org.coded2k5.app;

import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.FrameLayout;

import org.libsdl.app.SDLActivity;

import java.io.File;

public final class GameActivity extends SDLActivity {
    public static final String EXTRA_DISC_DIR = "disc_dir";

    public static native void nativeSetPaths(String disc, String ms);
    public static native void nativeSetTouchPad(int buttons, int lx, int ly, float aimDx, float aimDy);
    public static native boolean nativeInGameplay();
    public static native boolean nativeConsumePhysicalInput();
    public static native float nativeGetFps();
    public static native void nativeSetTargetFps(int fps);

    private TouchOverlayView touchOverlay;
    private boolean fps60 = true;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final Runnable pollTask = new Runnable() {
        @Override
        public void run() {
            if (touchOverlay != null) {
                touchOverlay.setGameplay(nativeInGameplay());
                if (nativeConsumePhysicalInput()) touchOverlay.hideForPhysicalInput();
            }
            handler.postDelayed(this, 60);
        }
    };

    @Override
    protected String[] getLibraries() {
        return new String[]{"SDL3", "main"};
    }

    @Override
    protected String[] getArguments() {
        var prefs = getSharedPreferences(org.hell2k.app.MemoryCardConfig.PREFS_NAME, MODE_PRIVATE);
        boolean debugMode = prefs.getBoolean("debug_mode", false);
        boolean is60 = prefs.getBoolean("fps60", true);
        String discDirName = getIntent().getStringExtra(EXTRA_DISC_DIR);
        if (discDirName == null || discDirName.isEmpty()) discDirName = "disc";
        File disc = new File(getFilesDir(), discDirName);
        File ms = new File(getFilesDir(), debugMode ? "ms0_debug" : "ms0");
        //noinspection ResultOfMethodCallIgnored
        ms.mkdirs();
        return new String[]{
                "--disc", disc.getAbsolutePath(),
                "--data", ms.getAbsolutePath(),
                "--fps", is60 ? "60" : "30"
        };
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        var prefs = getSharedPreferences(org.hell2k.app.MemoryCardConfig.PREFS_NAME, MODE_PRIVATE);
        boolean debugMode = prefs.getBoolean("debug_mode", false);
        fps60 = prefs.getBoolean("fps60", true);
        String discDirName = getIntent().getStringExtra(EXTRA_DISC_DIR);
        if (discDirName == null || discDirName.isEmpty()) discDirName = "disc";
        File disc = new File(getFilesDir(), discDirName);
        File ms = new File(getFilesDir(), debugMode ? "ms0_debug" : "ms0");
        //noinspection ResultOfMethodCallIgnored
        ms.mkdirs();
        super.onCreate(savedInstanceState);
        nativeSetPaths(disc.getAbsolutePath(), ms.getAbsolutePath());
        nativeSetTargetFps(fps60 ? 60 : 30);

        touchOverlay = new TouchOverlayView(this, GameActivity::nativeSetTouchPad);
        addContentView(touchOverlay, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        // Discreet in-game 60 FPS / Original toggle pill in top-right corner
        Button fpsBtn = new Button(this);
        fpsBtn.setText(fps60 ? "60 FPS" : "ORIG");
        fpsBtn.setTextSize(11);
        fpsBtn.setTextColor(Look.ACCENT);
        fpsBtn.setBackground(Look.surface(this, 0x99081711, Look.BORDER));
        fpsBtn.setAllCaps(false);
        int padH = Look.dp(this, 10), padV = Look.dp(this, 4);
        fpsBtn.setPadding(padH, padV, padH, padV);
        fpsBtn.setMinHeight(0);
        fpsBtn.setMinimumHeight(0);
        fpsBtn.setMinWidth(0);
        fpsBtn.setMinimumWidth(0);
        fpsBtn.setOnClickListener(v -> {
            fps60 = !fps60;
            prefs.edit().putBoolean("fps60", fps60).apply();
            nativeSetTargetFps(fps60 ? 60 : 30);
            fpsBtn.setText(fps60 ? "60 FPS" : "ORIG");
        });
        FrameLayout.LayoutParams fp = new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT,
                Gravity.TOP | Gravity.END);
        int m = Look.dp(this, 8);
        fp.setMargins(m, m, m, m);
        addContentView(fpsBtn, fp);
        handler.postDelayed(pollTask, 120);
    }

    @Override
    protected void onDestroy() {
        handler.removeCallbacks(pollTask);
        super.onDestroy();
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        if (touchOverlay != null && event.getAction() == KeyEvent.ACTION_DOWN) {
            int code = event.getKeyCode();
            if (code != KeyEvent.KEYCODE_VOLUME_UP && code != KeyEvent.KEYCODE_VOLUME_DOWN && code != KeyEvent.KEYCODE_BACK) {
                touchOverlay.hideForPhysicalInput();
            }
        }
        return super.dispatchKeyEvent(event);
    }

    @Override
    public boolean dispatchGenericMotionEvent(MotionEvent event) {
        if (touchOverlay != null && (event.getSource() & android.view.InputDevice.SOURCE_JOYSTICK) != 0) {
            touchOverlay.hideForPhysicalInput();
        }
        return super.dispatchGenericMotionEvent(event);
    }
}
