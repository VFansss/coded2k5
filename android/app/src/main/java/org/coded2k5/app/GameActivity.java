package org.coded2k5.app;

import android.animation.ValueAnimator;
import android.content.Context;
import android.content.Intent;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.graphics.drawable.GradientDrawable;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.view.animation.LinearInterpolator;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;

import org.libsdl.app.SDLActivity;

import java.io.File;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

public final class GameActivity extends SDLActivity {
    public static final String EXTRA_DISC_DIR = "disc_dir";
    public static final String EXTRA_FPS60 = "fps60";
    public static final String EXTRA_SHOW_FPS = "show_fps";
    public static final String EXTRA_SMOOTH_AIM = "smooth_aim";
    public static final String EXTRA_INVERT_Y = "invert_y";
    public static final String EXTRA_SKIP_INTRO = "skip_intro";
    public static final String EXTRA_SCALE = "scale";
    public static final String EXTRA_DEBUG_MODE = "debug_mode";

    public static native void nativeSetPaths(String disc, String ms);
    public static native void nativeSetTouchPad(int buttons, int lx, int ly, float aimDx, float aimDy);
    public static native boolean nativeInGameplay();
    public static native boolean nativeConsumePhysicalInput();
    public static native float nativeGetFps();
    public static native void nativeSetTargetFps(int fps);
    public static native boolean nativeIsAsyncOnline();
    public static native String[] nativePollAsyncRequest();
    public static native void nativeDeliverAsyncResponse(long id, int status, String body);

    private static final long HOLD_MENU_MS = 600L;

    /**
     * Top-left "XX FPS - Hold Menu" pill that fills smoothly left-to-right while held,
     * keeping the exact same text and width so the HUD never shrinks or jumps.
     */
    private static final class HoldMenuPill extends TextView {
        private final Paint bgPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint fillPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint strokePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final RectF rect = new RectF();
        private final Path clipPath = new Path();
        private final float radius;
        private float progress = 0f;

        HoldMenuPill(Context ctx) {
            super(ctx);
            radius = Look.dp(ctx, 10);
            bgPaint.setStyle(Paint.Style.FILL);
            bgPaint.setColor(0x7706140E);
            fillPaint.setStyle(Paint.Style.FILL);
            fillPaint.setColor(0xBB00E676);
            strokePaint.setStyle(Paint.Style.STROKE);
            strokePaint.setStrokeWidth(Math.max(1f, Look.dp(ctx, 1)));
            strokePaint.setColor(0x881E573E);
            setWillNotDraw(false);
        }

        void setHoldProgress(float p) {
            progress = Math.max(0f, Math.min(1f, p));
            strokePaint.setColor(progress > 0f ? 0xFF00FF88 : 0x881E573E);
            invalidate();
        }

        @Override
        protected void onDraw(Canvas canvas) {
            float half = strokePaint.getStrokeWidth() * 0.5f;
            rect.set(half, half, getWidth() - half, getHeight() - half);
            canvas.drawRoundRect(rect, radius, radius, bgPaint);
            if (progress > 0f) {
                canvas.save();
                clipPath.reset();
                clipPath.addRoundRect(rect, radius, radius, Path.Direction.CW);
                canvas.clipPath(clipPath);
                canvas.drawRect(rect.left, rect.top, rect.left + rect.width() * progress, rect.bottom, fillPaint);
                canvas.restore();
            }
            canvas.drawRoundRect(rect, radius, radius, strokePaint);
            super.onDraw(canvas);
        }
    }

    private TouchOverlayView touchOverlay;
    private HoldMenuPill menuPill;
    private ValueAnimator holdAnim;
    private View onlinePill;
    private AsyncBridge asyncBridge;
    private boolean fps60 = true;
    private boolean showFps = true;
    private boolean holdingMenu = false;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final Runnable returnToLauncher = () -> {
        if (holdingMenu) {
            holdingMenu = false;
            finish();
        }
    };
    private final Runnable pollTask = new Runnable() {
        @Override
        public void run() {
            if (touchOverlay != null) {
                touchOverlay.setGameplay(nativeInGameplay());
                if (nativeConsumePhysicalInput()) touchOverlay.hideForPhysicalInput();
            }
            if (menuPill != null && !holdingMenu) {
                if (showFps) {
                    int fps = Math.round(nativeGetFps());
                    menuPill.setText(fps > 0 ? (fps + " FPS - Hold Menu") : "Hold Menu");
                } else {
                    menuPill.setText("Hold Menu");
                }
            }
            if (onlinePill != null) {
                onlinePill.setVisibility(nativeIsAsyncOnline() ? View.VISIBLE : View.GONE);
            }
            if (asyncBridge != null) {
                for (int i = 0; i < 4; i++) {
                    String[] req = nativePollAsyncRequest();
                    if (req == null || req.length < 4) break;
                    try {
                        long id = Long.parseLong(req[0]);
                        asyncBridge.dispatch(id, req[1], req[2], req[3]);
                    } catch (NumberFormatException ignored) {
                    }
                }
            }
            handler.postDelayed(this, 120);
        }
    };

    private boolean readBool(String key, boolean fallback) {
        Intent in = getIntent();
        if (in != null && in.hasExtra(key)) return in.getBooleanExtra(key, fallback);
        return getSharedPreferences(org.hell2k.app.MemoryCardConfig.PREFS_NAME, MODE_PRIVATE).getBoolean(key, fallback);
    }

    private int readInt(String key, int fallback) {
        Intent in = getIntent();
        if (in != null && in.hasExtra(key)) return in.getIntExtra(key, fallback);
        return getSharedPreferences(org.hell2k.app.MemoryCardConfig.PREFS_NAME, MODE_PRIVATE).getInt(key, fallback);
    }

    @Override
    protected String[] getLibraries() {
        return new String[]{"SDL3", "main"};
    }

    @Override
    protected String[] getArguments() {
        boolean debugMode = readBool(EXTRA_DEBUG_MODE, false);
        boolean is60 = readBool(EXTRA_FPS60, true);
        boolean smoothAim = readBool(EXTRA_SMOOTH_AIM, true);
        boolean invertY = readBool(EXTRA_INVERT_Y, false);
        boolean skipIntro = readBool(EXTRA_SKIP_INTRO, false);
        int scale = readInt(EXTRA_SCALE, 0);
        String discDirName = getIntent().getStringExtra(EXTRA_DISC_DIR);
        if (discDirName == null || discDirName.isEmpty()) discDirName = "disc";
        boolean isContagion = "disc_contagion".equals(discDirName);
        File disc = new File(getFilesDir(), discDirName);
        String msName = isContagion
                ? (debugMode ? "ms0_contagion_debug" : "ms0_contagion")
                : (debugMode ? "ms0_debug" : "ms0");
        File ms = new File(getFilesDir(), msName);
        //noinspection ResultOfMethodCallIgnored
        ms.mkdirs();

        String lang = Locale.getDefault().getLanguage();
        if (lang == null || lang.isEmpty()) lang = "en";
        String nick = getSharedPreferences(org.hell2k.app.MemoryCardConfig.PREFS_NAME, MODE_PRIVATE)
                .getString("agent_nick", "").trim();

        List<String> args = new ArrayList<>();
        args.add("--disc");            args.add(disc.getAbsolutePath());
        args.add("--data");            args.add(ms.getAbsolutePath());
        args.add("--fps");             args.add(is60 ? "60" : "30");
        args.add("--scale");           args.add(String.valueOf(scale));
        args.add("--skip-intro-mode"); args.add(skipIntro ? "1" : "0");
        args.add("--smooth-aim");      args.add(smoothAim ? "1" : "0");
        args.add("--invert-y");        args.add(invertY ? "1" : "0");
        args.add("--debug-mode");      args.add(debugMode ? "1" : "0");
        args.add("--lang");            args.add(lang);
        if (!nick.isEmpty()) {
            args.add("--nick");        args.add(nick);
        }
        return args.toArray(new String[0]);
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        var prefs = getSharedPreferences(org.hell2k.app.MemoryCardConfig.PREFS_NAME, MODE_PRIVATE);
        boolean debugMode = readBool(EXTRA_DEBUG_MODE, false);
        fps60 = readBool(EXTRA_FPS60, true);
        showFps = readBool(EXTRA_SHOW_FPS, true);
        String discDirName = getIntent().getStringExtra(EXTRA_DISC_DIR);
        if (discDirName == null || discDirName.isEmpty()) discDirName = "disc";
        boolean isContagion = "disc_contagion".equals(discDirName);
        File disc = new File(getFilesDir(), discDirName);
        String msName = isContagion
                ? (debugMode ? "ms0_contagion_debug" : "ms0_contagion")
                : (debugMode ? "ms0_debug" : "ms0");
        File ms = new File(getFilesDir(), msName);
        //noinspection ResultOfMethodCallIgnored
        ms.mkdirs();
        super.onCreate(savedInstanceState);
        enterImmersiveFullscreen();
        nativeSetPaths(disc.getAbsolutePath(), ms.getAbsolutePath());
        nativeSetTargetFps(fps60 ? 60 : 30);

        touchOverlay = new TouchOverlayView(this, GameActivity::nativeSetTouchPad);
        touchOverlay.setContagion(isContagion);
        addContentView(touchOverlay, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        // Unified top-left HUD strip: [ XX FPS - Hold Menu ]  [ 60 FPS / ORIG ]  [ ● ONLINE ]
        // Keeps the top-right corner completely clear for Coded Arms' minimap and level counter.
        int padH = Look.dp(this, 10), padV = Look.dp(this, 4), gap = Look.dp(this, 6);
        int m = Look.dp(this, 8);

        LinearLayout topLeft = new LinearLayout(this);
        topLeft.setOrientation(LinearLayout.HORIZONTAL);
        topLeft.setGravity(Gravity.CENTER_VERTICAL);

        menuPill = new HoldMenuPill(this);
        menuPill.setText("Hold Menu");
        menuPill.setTextSize(11);
        menuPill.setTextColor(0xEEebfff5);
        menuPill.setGravity(Gravity.CENTER);
        menuPill.setPadding(padH, padV, padH, padV);
        menuPill.setClickable(true);
        menuPill.setOnTouchListener((v, ev) -> {
            int a = ev.getActionMasked();
            if (a == MotionEvent.ACTION_DOWN) {
                holdingMenu = true;
                if (holdAnim != null) holdAnim.cancel();
                holdAnim = ValueAnimator.ofFloat(0f, 1f);
                holdAnim.setDuration(HOLD_MENU_MS);
                holdAnim.setInterpolator(new LinearInterpolator());
                holdAnim.addUpdateListener(anim -> menuPill.setHoldProgress((float) anim.getAnimatedValue()));
                holdAnim.start();
                handler.postDelayed(returnToLauncher, HOLD_MENU_MS);
                return true;
            } else if (a == MotionEvent.ACTION_UP || a == MotionEvent.ACTION_CANCEL) {
                holdingMenu = false;
                handler.removeCallbacks(returnToLauncher);
                if (holdAnim != null) {
                    holdAnim.cancel();
                    holdAnim = null;
                }
                menuPill.setHoldProgress(0f);
                return true;
            }
            return false;
        });
        topLeft.addView(menuPill);

        if (!isContagion) {
            asyncBridge = new AsyncBridge(Portal.text(this, "asyncUrl"), GameActivity::nativeDeliverAsyncResponse);

            Button fpsBtn = new Button(this);
            fpsBtn.setText(fps60 ? "60 FPS" : "ORIG");
            fpsBtn.setTextSize(11);
            fpsBtn.setTextColor(Look.ACCENT);
            fpsBtn.setBackground(Look.surface(this, 0x88081711, Look.BORDER));
            fpsBtn.setAllCaps(false);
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
            LinearLayout.LayoutParams flp = new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            flp.setMarginStart(gap);
            topLeft.addView(fpsBtn, flp);

            LinearLayout onlineRow = new LinearLayout(this);
            onlineRow.setOrientation(LinearLayout.HORIZONTAL);
            onlineRow.setGravity(Gravity.CENTER_VERTICAL);
            onlineRow.setBackground(Look.surface(this, 0xAA042216, 0xFF00E676));
            onlineRow.setPadding(Look.dp(this, 8), padV, Look.dp(this, 9), padV);
            onlineRow.setVisibility(View.GONE);

            View dot = new View(this);
            GradientDrawable dotBg = new GradientDrawable();
            dotBg.setShape(GradientDrawable.OVAL);
            dotBg.setColor(0xFF00FF88);
            dot.setBackground(dotBg);
            int dotSz = Look.dp(this, 7);
            LinearLayout.LayoutParams dotLp = new LinearLayout.LayoutParams(dotSz, dotSz);
            dotLp.setMarginEnd(Look.dp(this, 5));
            onlineRow.addView(dot, dotLp);

            TextView onlineTxt = Look.text(this, "ONLINE", 11, 0xFFB8FFD8, true);
            onlineRow.addView(onlineTxt);

            LinearLayout.LayoutParams olp = new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            olp.setMarginStart(gap);
            topLeft.addView(onlineRow, olp);
            onlinePill = onlineRow;
        }

        FrameLayout.LayoutParams barLp = new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT,
                Gravity.TOP | Gravity.START);
        barLp.setMargins(m, m, m, m);
        addContentView(topLeft, barLp);
        handler.postDelayed(pollTask, 120);
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) enterImmersiveFullscreen();
    }

    @SuppressWarnings("deprecation")
    private void enterImmersiveFullscreen() {
        if (getWindow() == null) return;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            WindowManager.LayoutParams lp = getWindow().getAttributes();
            lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            getWindow().setAttributes(lp);
        }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            getWindow().setDecorFitsSystemWindows(false);
            WindowInsetsController ctrl = getWindow().getInsetsController();
            if (ctrl != null) {
                ctrl.hide(WindowInsets.Type.statusBars() | WindowInsets.Type.navigationBars());
                ctrl.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            }
        } else {
            View decor = getWindow().getDecorView();
            decor.setSystemUiVisibility(
                    View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                    | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                    | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                    | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                    | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                    | View.SYSTEM_UI_FLAG_FULLSCREEN);
        }
    }

    @Override
    protected void onDestroy() {
        handler.removeCallbacks(returnToLauncher);
        handler.removeCallbacks(pollTask);
        if (holdAnim != null) {
            holdAnim.cancel();
            holdAnim = null;
        }
        if (asyncBridge != null) {
            asyncBridge.close();
            asyncBridge = null;
        }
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
