package org.coded2k5.app;

import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.ViewGroup;
import android.widget.FrameLayout;

import org.libsdl.app.SDLActivity;

import java.io.File;

public final class GameActivity extends SDLActivity {
    public static native void nativeSetPaths(String disc, String ms);
    public static native void nativeSetTouchPad(int buttons, int lx, int ly, float aimDx, float aimDy);
    public static native boolean nativeInGameplay();
    public static native boolean nativeConsumePhysicalInput();
    public static native float nativeGetFps();

    private TouchOverlayView touchOverlay;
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
        return new String[]{"main"};
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        boolean debugMode = getSharedPreferences(org.hell2k.app.MemoryCardConfig.PREFS_NAME, MODE_PRIVATE)
                .getBoolean("debug_mode", false);
        File disc = new File(getFilesDir(), "disc");
        File ms = new File(getFilesDir(), debugMode ? "ms0_debug" : "ms0");
        //noinspection ResultOfMethodCallIgnored
        ms.mkdirs();
        super.onCreate(savedInstanceState);
        nativeSetPaths(disc.getAbsolutePath(), ms.getAbsolutePath());

        touchOverlay = new TouchOverlayView(this, GameActivity::nativeSetTouchPad);
        addContentView(touchOverlay, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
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
