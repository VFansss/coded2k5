package org.coded2k5.app;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.view.MotionEvent;
import android.view.View;

import java.util.HashMap;
import java.util.Map;

/**
 * Unified FPS touch overlay for Coded Arms on Android.
 * - Left thumbstick: analog movement
 * - Right half touch-drag: direct 1:1 Smooth Aim
 * - FIRE button: supports aim-while-firing
 * - Auto-switches between FPS gameplay and menu pad
 * - Auto-hides when physical gamepad/controller buttons are used; tap screen to restore
 */
public final class TouchOverlayView extends View {
    public interface Listener {
        void onTouchPad(int buttons, int lx, int ly, float aimDx, float aimDy);
    }

    private static final class Btn {
        final String label;
        final int mask;
        final float rx, ry, radiusDp;
        final float prx, pry, pradiusDp;  // Portrait (h > w) coordinates & radius
        final boolean aimDrag;
        final boolean fpsOnly;
        final boolean menuOnly;
        final boolean contagionOnly;

        Btn(String label, int mask,
            float rx, float ry, float radiusDp,
            float prx, float pry, float pradiusDp,
            boolean aimDrag, boolean fpsOnly, boolean menuOnly, boolean contagionOnly) {
            this.label = label;
            this.mask = mask;
            this.rx = rx;
            this.ry = ry;
            this.radiusDp = radiusDp;
            this.prx = prx;
            this.pry = pry;
            this.pradiusDp = pradiusDp;
            this.aimDrag = aimDrag;
            this.fpsOnly = fpsOnly;
            this.menuOnly = menuOnly;
            this.contagionOnly = contagionOnly;
        }
    }

    private static final Btn[] BUTTONS = {
            // FPS Gameplay cluster:
            //   Landscape: radial arc around FIRE (RLD, ZOOM, W+, JUMP), W- near left stick
            //   Portrait:  cleanly arranged in the lower half below the 16:9 game viewport
            new Btn("FIRE",   0x0200, 0.87f, 0.72f, 36f,  0.84f, 0.82f, 32f, true,  true,  false, false),
            new Btn("RLD",    0x0040, 0.72f, 0.81f, 24f,  0.58f, 0.86f, 21f, false, true,  false, false),
            new Btn("ZOOM",   0x0010, 0.74f, 0.55f, 24f,  0.62f, 0.74f, 21f, false, true,  false, false),
            new Btn("W+",     0x0020, 0.82f, 0.44f, 23f,  0.76f, 0.68f, 20f, false, true,  false, false),
            new Btn("JUMP",   0x0100, 0.91f, 0.49f, 25f,  0.90f, 0.71f, 22f, false, true,  false, false),
            new Btn("W-",     0x0080, 0.29f, 0.85f, 23f,  0.38f, 0.70f, 20f, false, true,  false, false),
            // Contagion-only Cross in FPS mode (skip tutorial dialogue / interact / hack)
            new Btn("X",      0x4000, 0.62f, 0.81f, 22f,  0.48f, 0.80f, 19f, false, true,  false, true),
            // Shared controls (top center in landscape, bottom center in portrait)
            new Btn("SELECT", 0x0001, 0.44f, 0.08f, 22f,  0.36f, 0.94f, 18f, false, false, false, false),
            new Btn("START",  0x0008, 0.56f, 0.08f, 22f,  0.64f, 0.94f, 18f, false, false, false, false),
            // Menu pad (includes L/R shoulder buttons + analog stick for rotating 3D map)
            new Btn("L",  0x0100, 0.08f, 0.24f, 22f,  0.14f, 0.68f, 20f, false, false, true, false),
            new Btn("R",  0x0200, 0.92f, 0.24f, 22f,  0.86f, 0.68f, 20f, false, false, true, false),
            new Btn("^",  0x0010, 0.13f, 0.54f, 21f,  0.21f, 0.74f, 20f, false, false, true, false),
            new Btn("v",  0x0040, 0.13f, 0.80f, 21f,  0.21f, 0.86f, 20f, false, false, true, false),
            new Btn("<",  0x0080, 0.06f, 0.67f, 21f,  0.10f, 0.80f, 20f, false, false, true, false),
            new Btn(">",  0x0020, 0.20f, 0.67f, 21f,  0.32f, 0.80f, 20f, false, false, true, false),
            new Btn("TR", 0x1000, 0.86f, 0.56f, 22f,  0.79f, 0.74f, 20f, false, false, true, false),
            new Btn("X",  0x4000, 0.86f, 0.82f, 24f,  0.79f, 0.86f, 22f, false, false, true, false),
            new Btn("SQ", 0x8000, 0.79f, 0.69f, 22f,  0.68f, 0.80f, 20f, false, false, true, false),
            new Btn("O",  0x2000, 0.93f, 0.69f, 22f,  0.90f, 0.80f, 20f, false, false, true, false),
    };

    private final Listener listener;
    private final Paint fillPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint strokePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint textPaint = new Paint(Paint.ANTI_ALIAS_FLAG);

    private boolean gameplay = false;
    private boolean contagion = false;
    private boolean hiddenByPhysical = false;

    private int stickPointer = -1;
    private float stickCx, stickCy, stickKnobX, stickKnobY;
    private int stickLx = 128, stickLy = 128;

    private final Map<Integer, Btn> pointerButtons = new HashMap<>();
    private final Map<Integer, float[]> aimPointers = new HashMap<>();

    public TouchOverlayView(Context context, Listener listener) {
        super(context);
        this.listener = listener;
        fillPaint.setStyle(Paint.Style.FILL);
        strokePaint.setStyle(Paint.Style.STROKE);
        strokePaint.setStrokeWidth(Look.dp(context, 2));
        textPaint.setColor(Look.TEXT);
        textPaint.setTextAlign(Paint.Align.CENTER);
        textPaint.setTextSize(Look.dp(context, 12));
        textPaint.setFakeBoldText(true);
    }

    public void setGameplay(boolean inGameplay) {
        if (this.gameplay != inGameplay) {
            this.gameplay = inGameplay;
            invalidate();
        }
    }

    public void hideForPhysicalInput() {
        if (!hiddenByPhysical) {
            hiddenByPhysical = true;
            stickPointer = -1;
            pointerButtons.clear();
            aimPointers.clear();
            stickLx = 128;
            stickLy = 128;
            listener.onTouchPad(0, 128, 128, 0f, 0f);
            invalidate();
        }
    }

    public void setContagion(boolean isContagion) {
        if (this.contagion != isContagion) {
            this.contagion = isContagion;
            invalidate();
        }
    }

    private boolean isBtnVisible(Btn b) {
        if (b.contagionOnly && !contagion) return false;
        if (b.fpsOnly && !gameplay) return false;
        if (b.menuOnly && gameplay) return false;
        return true;
    }

    private boolean isPortrait(float w, float h) {
        return h > w;
    }

    private float layoutScale(float w, float h) {
        if (!isPortrait(w, h)) return 1.0f;
        return Math.min(1.0f, w / Look.dp(getContext(), 420f));
    }

    private float btnCx(Btn b, float w, float h) {
        return (isPortrait(w, h) ? b.prx : b.rx) * w;
    }

    private float btnCy(Btn b, float w, float h) {
        return (isPortrait(w, h) ? b.pry : b.ry) * h;
    }

    private float btnRadius(Btn b, float w, float h) {
        float dp = isPortrait(w, h) ? b.pradiusDp : b.radiusDp;
        return Look.dp(getContext(), dp) * layoutScale(w, h);
    }

    private float activeStickCx(float w, float h) {
        if (isPortrait(w, h)) return gameplay ? w * 0.22f : w * 0.50f;
        return gameplay ? w * 0.14f : w * 0.33f;
    }

    private float activeStickCy(float w, float h) {
        if (isPortrait(w, h)) return gameplay ? h * 0.80f : h * 0.79f;
        return gameplay ? h * 0.72f : h * 0.74f;
    }

    private float activeStickRadius(float w, float h) {
        float baseDp = isPortrait(w, h) ? (gameplay ? 46f : 30f) : (gameplay ? 54f : 38f);
        return Look.dp(getContext(), baseDp) * layoutScale(w, h);
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldw, int oldh) {
        stickCx = activeStickCx(w, h);
        stickCy = activeStickCy(w, h);
        stickKnobX = stickCx;
        stickKnobY = stickCy;
    }

    @Override
    protected void onDraw(Canvas canvas) {
        if (hiddenByPhysical) return;
        int w = getWidth(), h = getHeight();
        if (w <= 0 || h <= 0) return;

        float scale = layoutScale(w, h);
        textPaint.setTextSize(Math.max(Look.dp(getContext(), 10), Look.dp(getContext(), 12) * scale));

        // Analog stick: left thumbstick in FPS mode, compact map/menu stick in Menu mode
        float scx = activeStickCx(w, h);
        float scy = activeStickCy(w, h);
        if (stickPointer == -1) {
            stickCx = scx;
            stickCy = scy;
            stickKnobX = scx;
            stickKnobY = scy;
        }
        float stickR = activeStickRadius(w, h);
        float knobR = Look.dp(getContext(), gameplay ? 20f : 14f) * scale;
        fillPaint.setColor(0x5506140E);
        strokePaint.setColor(0xAA1EE38B);
        canvas.drawCircle(scx, scy, stickR, fillPaint);
        canvas.drawCircle(scx, scy, stickR, strokePaint);
        fillPaint.setColor(0xAA1EE38B);
        canvas.drawCircle(stickKnobX, stickKnobY, knobR, fillPaint);

        for (Btn b : BUTTONS) {
            if (!isBtnVisible(b)) continue;
            float cx = btnCx(b, w, h);
            float cy = btnCy(b, w, h);
            float r = btnRadius(b, w, h);
            boolean down = pointerButtons.containsValue(b);
            fillPaint.setColor(down ? 0xCC1EE38B : (b.aimDrag ? 0xBB0E7A4A : 0x8806140E));
            strokePaint.setColor(b.aimDrag ? 0xFF42FFAA : 0xAA1EE38B);
            canvas.drawCircle(cx, cy, r, fillPaint);
            canvas.drawCircle(cx, cy, r, strokePaint);
            textPaint.setColor(down ? Look.ACCENT_INK : Look.TEXT);
            canvas.drawText(b.label, cx, cy + textPaint.getTextSize() * 0.35f, textPaint);
        }
    }

    @Override
    public boolean onTouchEvent(MotionEvent ev) {
        if (hiddenByPhysical) {
            if (ev.getActionMasked() == MotionEvent.ACTION_DOWN) {
                hiddenByPhysical = false;
                invalidate();
            }
            return true;
        }
        int action = ev.getActionMasked();
        int idx = ev.getActionIndex();
        int pid = ev.getPointerId(idx);
        float w = getWidth(), h = getHeight();
        boolean portrait = isPortrait(w, h);
        float aimDx = 0f, aimDy = 0f;

        if (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_DOWN) {
            float x = ev.getX(idx), y = ev.getY(idx);
            Btn hit = hitButton(x, y, w, h);
            boolean inStickZone = gameplay
                    ? (portrait ? (x < w * 0.46f && y >= h * 0.64f) : x < w * 0.42f)
                    : isNearMenuStick(x, y, w, h);
            if (hit != null) {
                pointerButtons.put(pid, hit);
                if (hit.aimDrag && gameplay) aimPointers.put(pid, new float[]{x, y});
            } else if (stickPointer == -1 && inStickZone) {
                stickPointer = pid;
                stickCx = activeStickCx(w, h);
                stickCy = activeStickCy(w, h);
                updateStick(x, y, w, h);
            } else if (gameplay && (portrait ? (y < h * 0.64f || x >= w * 0.46f) : x >= w * 0.42f)) {
                aimPointers.put(pid, new float[]{x, y});
            }
        } else if (action == MotionEvent.ACTION_MOVE) {
            for (int i = 0; i < ev.getPointerCount(); i++) {
                int id = ev.getPointerId(i);
                float x = ev.getX(i), y = ev.getY(i);
                if (id == stickPointer) {
                    updateStick(x, y, w, h);
                } else if (aimPointers.containsKey(id)) {
                    float[] prev = aimPointers.get(id);
                    if (prev != null) {
                        aimDx -= (x - prev[0]) * 0.0055f;
                        aimDy += (y - prev[1]) * 0.0055f;
                        prev[0] = x;
                        prev[1] = y;
                    }
                }
            }
        } else if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP || action == MotionEvent.ACTION_CANCEL) {
            pointerButtons.remove(pid);
            aimPointers.remove(pid);
            if (pid == stickPointer) {
                stickPointer = -1;
                stickKnobX = stickCx;
                stickKnobY = stickCy;
                stickLx = 128;
                stickLy = 128;
            }
        }

        int mask = 0;
        for (Btn b : pointerButtons.values()) mask |= b.mask;
        listener.onTouchPad(mask, stickLx, stickLy, aimDx, aimDy);
        invalidate();
        return true;
    }

    private Btn hitButton(float x, float y, float w, float h) {
        float pad = Look.dp(getContext(), isPortrait(w, h) ? 5f : 8f) * layoutScale(w, h);
        for (Btn b : BUTTONS) {
            if (!isBtnVisible(b)) continue;
            float dx = x - btnCx(b, w, h);
            float dy = y - btnCy(b, w, h);
            float r = btnRadius(b, w, h) + pad;
            if (dx * dx + dy * dy <= r * r) return b;
        }
        return null;
    }

    private boolean isNearMenuStick(float x, float y, float w, float h) {
        float dx = x - activeStickCx(w, h);
        float dy = y - activeStickCy(w, h);
        float r = activeStickRadius(w, h) + Look.dp(getContext(), 12f) * layoutScale(w, h);
        return dx * dx + dy * dy <= r * r;
    }

    private void updateStick(float x, float y, float w, float h) {
        float maxR = Math.max(1f, activeStickRadius(w, h) - Look.dp(getContext(), 4f));
        float dx = x - stickCx;
        float dy = y - stickCy;
        float d = (float) Math.hypot(dx, dy);
        if (d > maxR) {
            dx = (dx / d) * maxR;
            dy = (dy / d) * maxR;
        }
        stickKnobX = stickCx + dx;
        stickKnobY = stickCy + dy;
        stickLx = Math.max(0, Math.min(255, Math.round(128 + (dx / maxR) * 127)));
        stickLy = Math.max(0, Math.min(255, Math.round(128 + (dy / maxR) * 127)));
    }
}
