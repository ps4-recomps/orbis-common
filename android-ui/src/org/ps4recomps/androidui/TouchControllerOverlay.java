// SPDX-License-Identifier: GPL-2.0-or-later
package org.ps4recomps.androidui;

import android.content.Context;
import android.content.SharedPreferences;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.PointF;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.util.SparseArray;
import android.view.MotionEvent;
import android.view.View;
import java.util.HashMap;
import java.util.LinkedHashMap;
import java.util.LinkedHashSet;
import java.util.Map;
import java.util.Set;

/**
 * Translucent PlayStation-style touch controller overlay with:
 * - Full DualShock 4 layout (L1/L2/R1/R2, D-pad, face symbols, left stick, L3/R3, Touchpad, Options)
 * - Touch-anywhere camera drag outside controls (anchored virtual right stick)
 * - Persistent per-aspect-ratio layout profiles with edge anchoring
 * - Interactive drag + pinch-to-resize + +/-/Reset/Done layout editor
 * - Configurable opacity (10%..100%; full opacity during layout editing)
 */
public final class TouchControllerOverlay extends View {
    public static final int OPACITY_MIN = 10;
    public static final int OPACITY_MAX = 100;

    private static final float DESIGN_W = 1280f;
    private static final float DESIGN_H = 720f;
    private static final float CAMERA_RANGE = 64f;
    private static final float MIN_SIZE = 0.6f;
    private static final float MAX_SIZE = 2.0f;
    private static final float SIZE_STEP = 1.1f;

    private static final int COLOR_ACCENT = 0xffc6ad76;
    private static final int COLOR_TEXT   = 0xffe8dfc9;

    private static final String[] NAMES = {
        "l2", "l1", "touchpad", "options", "r1", "r2",
        "up", "left", "right", "down",
        "triangle", "circle", "cross", "square",
        "leftstick", "l3", "r3"
    };

    private static final float[][] DEFAULT_POS = {
        {87, 105}, {213, 105}, {640, 105}, {773, 105}, {1067, 105}, {1193, 105},
        {160, 395}, {90, 465}, {230, 465}, {160, 535},
        {1120, 405}, {1190, 475}, {1120, 545}, {1050, 475},
        {320, 612}, {420, 614}, {860, 614}
    };

    private static final String PREF_OPACITY = "overlay_opacity";

    private final TouchPadSink sink;
    private final SharedPreferences prefs;
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);

    private final Map<String, PointF> centers = new LinkedHashMap<>();
    private final Map<String, Float> sizes = new HashMap<>();
    private final Map<String, int[]> anchors = new HashMap<>();

    private final SparseArray<String> pointerControl = new SparseArray<>();
    private final SparseArray<PointF> pointerPos = new SparseArray<>();
    private final Set<String> pressed = new LinkedHashSet<>();

    private int cameraPointer = -1;
    private final PointF cameraAnchor = new PointF();
    private float rightStickX = 0f;
    private float rightStickY = 0f;

    private int leftStickPointer = -1;
    private float leftStickX = 0f;
    private float leftStickY = 0f;

    private boolean editing;
    private int editPointer = -1;
    private int pinchPointer = -1;
    private float pinchStartDist;
    private float pinchStartSize;
    private String dragged;
    private String selected;
    private Runnable onEditDone;

    private final RectF barMinus = new RectF();
    private final RectF barPlus  = new RectF();
    private final RectF barReset = new RectF();
    private final RectF barDone  = new RectF();
    private final RectF tmpRect  = new RectF();

    private String profile;

    public TouchControllerOverlay(Context context, TouchPadSink sink, String prefsName) {
        super(context);
        this.sink = sink;
        this.prefs = context.getSharedPreferences(prefsName, Context.MODE_PRIVATE);
        loadProfile(null);
        setContentDescription("On-screen PlayStation controller");
        applyOpacity();
    }

    public int getOpacityPercent() {
        return clampOpacity(prefs.getInt(PREF_OPACITY, OPACITY_MAX));
    }

    public void setOpacityPercent(int percent) {
        prefs.edit().putInt(PREF_OPACITY, clampOpacity(percent)).apply();
        applyOpacity();
    }

    public boolean isEditing() {
        return editing;
    }

    public void startEditing(Runnable doneCallback) {
        releaseAll();
        editing = true;
        selected = null;
        dragged = null;
        editPointer = -1;
        pinchPointer = -1;
        onEditDone = doneCallback;
        setVisibility(VISIBLE);
        applyOpacity();
        invalidate();
    }

    public void stopEditing() {
        if (!editing) return;
        editing = false;
        dragged = null;
        selected = null;
        editPointer = -1;
        pinchPointer = -1;
        saveProfile();
        applyOpacity();
        invalidate();
        Runnable cb = onEditDone;
        onEditDone = null;
        if (cb != null) cb.run();
    }

    public void releaseAll() {
        boolean hadState = !pressed.isEmpty() || leftStickPointer != -1 || cameraPointer != -1;
        pointerControl.clear();
        pointerPos.clear();
        pressed.clear();
        leftStickPointer = -1;
        leftStickX = 0f;
        leftStickY = 0f;
        cameraPointer = -1;
        rightStickX = 0f;
        rightStickY = 0f;
        if (hadState) {
            publish();
            invalidate();
        }
    }

    @Override
    public boolean hasOverlappingRendering() {
        return false;
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldw, int oldh) {
        super.onSizeChanged(w, h, oldw, oldh);
        if (w <= 0 || h <= 0) return;
        String p = shapeOf(w, h);
        if (!p.equals(profile)) {
            releaseAll();
            dragged = null;
            editPointer = -1;
            pinchPointer = -1;
            loadProfile(p);
            invalidate();
        }
    }

    private static int clampOpacity(int percent) {
        return Math.max(OPACITY_MIN, Math.min(OPACITY_MAX, percent));
    }

    private static float clampSize(float s) {
        return Math.max(MIN_SIZE, Math.min(MAX_SIZE, s));
    }

    private void applyOpacity() {
        setAlpha(editing ? 1f : getOpacityPercent() / 100f);
    }

    private static String shapeOf(int w, int h) {
        return "a" + Math.round(w * 20f / Math.max(1, h));
    }

    private static String prefKey(String base, String name, String prof) {
        return base + name + (prof == null ? "" : "@" + prof);
    }

    private static int defaultAnchorX(float x) {
        return x < DESIGN_W * 0.42f ? -1 : x > DESIGN_W * 0.58f ? 1 : 0;
    }

    private static int defaultAnchorY(float y) {
        return y < DESIGN_H * 0.42f ? -1 : y > DESIGN_H * 0.58f ? 1 : 0;
    }

    private void loadProfile(String prof) {
        String from = prof != null && prefs.getBoolean("overlay_profile_" + prof, false) ? prof : null;
        for (int i = 0; i < NAMES.length; i++) {
            String name = NAMES[i];
            float x = prefs.getFloat(prefKey("overlay_x_", name, from), DEFAULT_POS[i][0]);
            float y = prefs.getFloat(prefKey("overlay_y_", name, from), DEFAULT_POS[i][1]);
            float s = clampSize(prefs.getFloat(prefKey("overlay_s_", name, from), 1f));
            int ax = prefs.getInt(prefKey("overlay_ax_", name, from), defaultAnchorX(x));
            int ay = prefs.getInt(prefKey("overlay_ay_", name, from), defaultAnchorY(y));
            centers.put(name, new PointF(x, y));
            sizes.put(name, s);
            anchors.put(name, new int[]{ax, ay});
        }
        profile = prof;
    }

    private void saveProfile() {
        if (profile == null) return;
        SharedPreferences.Editor ed = prefs.edit().putBoolean("overlay_profile_" + profile, true);
        for (String name : NAMES) {
            PointF p = centers.get(name);
            int[] a = anchors.get(name);
            if (p == null || a == null) continue;
            ed.putFloat(prefKey("overlay_x_", name, profile), p.x)
              .putFloat(prefKey("overlay_y_", name, profile), p.y)
              .putFloat(prefKey("overlay_s_", name, profile), sizeOf(name))
              .putInt(prefKey("overlay_ax_", name, profile), a[0])
              .putInt(prefKey("overlay_ay_", name, profile), a[1]);
        }
        ed.apply();
    }

    private void resetLayout() {
        for (int i = 0; i < NAMES.length; i++) {
            String name = NAMES[i];
            float x = DEFAULT_POS[i][0];
            float y = DEFAULT_POS[i][1];
            centers.put(name, new PointF(x, y));
            sizes.put(name, 1f);
            anchors.put(name, new int[]{defaultAnchorX(x), defaultAnchorY(y)});
        }
        saveProfile();
        invalidate();
    }

    private float scale() {
        return Math.min(getWidth() / DESIGN_W, getHeight() / DESIGN_H);
    }

    private float offsetX() {
        return (getWidth() - DESIGN_W * scale()) * 0.5f;
    }

    private float offsetY() {
        return (getHeight() - DESIGN_H * scale()) * 0.5f;
    }

    private float shiftX(String name) {
        int[] a = anchors.get(name);
        if (a == null || a[0] == 0) return 0f;
        float sc = scale();
        if (sc <= 0f) return 0f;
        return a[0] * (offsetX() / sc);
    }

    private float shiftY(String name) {
        int[] a = anchors.get(name);
        if (a == null || a[1] == 0) return 0f;
        float sc = scale();
        if (sc <= 0f) return 0f;
        return a[1] * (offsetY() / sc);
    }

    private float sizeOf(String name) {
        Float v = sizes.get(name);
        return v == null ? 1f : v;
    }

    private float controlCx(String name) {
        PointF c = centers.get(name);
        return offsetX() + ((c == null ? 0f : c.x) + shiftX(name)) * scale();
    }

    private float controlCy(String name) {
        PointF c = centers.get(name);
        return offsetY() + ((c == null ? 0f : c.y) + shiftY(name)) * scale();
    }

    private boolean isWideButton(String name) {
        return "l1".equals(name) || "l2".equals(name) || "r1".equals(name) || "r2".equals(name)
            || "touchpad".equals(name) || "options".equals(name);
    }

    private float baseRadius(String name) {
        if ("leftstick".equals(name)) return 72f;
        if ("l3".equals(name) || "r3".equals(name)) return 30f;
        if ("up".equals(name) || "down".equals(name) || "left".equals(name) || "right".equals(name)) return 34f;
        return 36f;
    }

    private float halfW(String name) {
        float sc = scale() * sizeOf(name);
        if ("touchpad".equals(name)) return 56f * sc;
        if ("options".equals(name)) return 46f * sc;
        if (isWideButton(name)) return 52f * sc;
        return baseRadius(name) * sc;
    }

    private float halfH(String name) {
        float sc = scale() * sizeOf(name);
        if ("touchpad".equals(name) || "options".equals(name)) return 26f * sc;
        if (isWideButton(name)) return 30f * sc;
        return baseRadius(name) * sc;
    }

    private String hitControl(float px, float py) {
        String best = null;
        float bestDist = Float.MAX_VALUE;
        for (String name : NAMES) {
            float cx = controlCx(name);
            float cy = controlCy(name);
            float hw = halfW(name) * 1.15f;
            float hh = halfH(name) * 1.15f;
            if (isWideButton(name)) {
                if (Math.abs(px - cx) <= hw && Math.abs(py - cy) <= hh) {
                    float d = (px - cx) * (px - cx) + (py - cy) * (py - cy);
                    if (d < bestDist) {
                        bestDist = d;
                        best = name;
                    }
                }
            } else {
                float dx = px - cx;
                float dy = py - cy;
                float dist2 = dx * dx + dy * dy;
                if (dist2 <= hw * hw && dist2 < bestDist) {
                    bestDist = dist2;
                    best = name;
                }
            }
        }
        return best;
    }

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        if (getVisibility() != VISIBLE) return false;
        if (editing) return handleEditTouch(e);
        return handlePlayTouch(e);
    }

    private boolean handleEditTouch(MotionEvent e) {
        int action = e.getActionMasked();
        int idx = e.getActionIndex();
        int pid = e.getPointerId(idx);
        float px = e.getX(idx);
        float py = e.getY(idx);

        switch (action) {
            case MotionEvent.ACTION_DOWN:
                if (barDone.contains(px, py)) { stopEditing(); return true; }
                if (barReset.contains(px, py)) { resetLayout(); return true; }
                if (barMinus.contains(px, py) && selected != null) {
                    sizes.put(selected, clampSize(sizeOf(selected) / SIZE_STEP));
                    invalidate();
                    return true;
                }
                if (barPlus.contains(px, py) && selected != null) {
                    sizes.put(selected, clampSize(sizeOf(selected) * SIZE_STEP));
                    invalidate();
                    return true;
                }
                dragged = hitControl(px, py);
                if (dragged != null) {
                    selected = dragged;
                    editPointer = pid;
                    invalidate();
                }
                return true;

            case MotionEvent.ACTION_POINTER_DOWN:
                if (editPointer != -1 && pinchPointer == -1 && selected != null) {
                    int i0 = e.findPointerIndex(editPointer);
                    if (i0 >= 0) {
                        pinchPointer = pid;
                        pinchStartDist = Math.max(10f, (float) Math.hypot(px - e.getX(i0), py - e.getY(i0)));
                        pinchStartSize = sizeOf(selected);
                    }
                }
                return true;

            case MotionEvent.ACTION_MOVE:
                if (pinchPointer != -1 && editPointer != -1 && selected != null) {
                    int i0 = e.findPointerIndex(editPointer);
                    int i1 = e.findPointerIndex(pinchPointer);
                    if (i0 >= 0 && i1 >= 0) {
                        float dist = (float) Math.hypot(e.getX(i1) - e.getX(i0), e.getY(i1) - e.getY(i0));
                        sizes.put(selected, clampSize(pinchStartSize * (dist / pinchStartDist)));
                        invalidate();
                    }
                } else if (editPointer != -1 && dragged != null) {
                    int i0 = e.findPointerIndex(editPointer);
                    if (i0 >= 0) {
                        float x = Math.max(0f, Math.min(getWidth(), e.getX(i0)));
                        float y = Math.max(0f, Math.min(getHeight(), e.getY(i0)));
                        float sc = Math.max(0.01f, scale());
                        int ax = x < getWidth() * 0.42f ? -1 : x > getWidth() * 0.58f ? 1 : 0;
                        int ay = y < getHeight() * 0.42f ? -1 : y > getHeight() * 0.58f ? 1 : 0;
                        anchors.put(dragged, new int[]{ax, ay});
                        float lx = (x - offsetX()) / sc - shiftX(dragged);
                        float ly = (y - offsetY()) / sc - shiftY(dragged);
                        centers.put(dragged, new PointF(lx, ly));
                        invalidate();
                    }
                }
                return true;

            case MotionEvent.ACTION_POINTER_UP:
                if (pid == pinchPointer) pinchPointer = -1;
                if (pid == editPointer) { editPointer = -1; dragged = null; pinchPointer = -1; }
                return true;

            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_CANCEL:
                editPointer = -1;
                pinchPointer = -1;
                dragged = null;
                invalidate();
                return true;
        }
        return true;
    }

    private boolean handlePlayTouch(MotionEvent e) {
        int action = e.getActionMasked();
        int idx = e.getActionIndex();
        int pid = e.getPointerId(idx);

        switch (action) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_POINTER_DOWN: {
                float px = e.getX(idx);
                float py = e.getY(idx);
                String hit = hitControl(px, py);
                if ("leftstick".equals(hit) && leftStickPointer == -1) {
                    leftStickPointer = pid;
                    updateLeftStick(px, py);
                } else if (hit != null) {
                    pointerControl.put(pid, hit);
                    pointerPos.put(pid, new PointF(px, py));
                    rebuildPressed();
                } else if (cameraPointer == -1) {
                    cameraPointer = pid;
                    cameraAnchor.set(px, py);
                    rightStickX = 0f;
                    rightStickY = 0f;
                }
                publish();
                invalidate();
                return true;
            }

            case MotionEvent.ACTION_MOVE: {
                boolean changed = false;
                for (int i = 0; i < e.getPointerCount(); i++) {
                    int id = e.getPointerId(i);
                    float px = e.getX(i);
                    float py = e.getY(i);
                    if (id == leftStickPointer) {
                        updateLeftStick(px, py);
                        changed = true;
                    } else if (id == cameraPointer) {
                        float range = Math.max(24f, CAMERA_RANGE * scale());
                        float dx = (px - cameraAnchor.x) / range;
                        float dy = (py - cameraAnchor.y) / range;
                        float mag = (float) Math.hypot(dx, dy);
                        if (mag > 1f) {
                            dx /= mag;
                            dy /= mag;
                            // Pull anchor along gently when finger moves far past range
                            cameraAnchor.x = px - dx * range;
                            cameraAnchor.y = py - dy * range;
                        }
                        rightStickX = dx;
                        rightStickY = dy;
                        changed = true;
                    } else {
                        String cur = pointerControl.get(id);
                        if (cur != null) {
                            // Allow sliding across D-pad / face buttons smoothly
                            String over = hitControl(px, py);
                            if (over != null && !"leftstick".equals(over) && !over.equals(cur)
                                    && sameCluster(cur, over)) {
                                pointerControl.put(id, over);
                                rebuildPressed();
                                changed = true;
                            }
                        }
                    }
                }
                if (changed) {
                    publish();
                    invalidate();
                }
                return true;
            }

            case MotionEvent.ACTION_POINTER_UP:
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_CANCEL: {
                if (action == MotionEvent.ACTION_CANCEL) {
                    releaseAll();
                    return true;
                }
                if (pid == leftStickPointer) {
                    leftStickPointer = -1;
                    leftStickX = 0f;
                    leftStickY = 0f;
                } else if (pid == cameraPointer) {
                    cameraPointer = -1;
                    rightStickX = 0f;
                    rightStickY = 0f;
                } else {
                    pointerControl.remove(pid);
                    pointerPos.remove(pid);
                    rebuildPressed();
                }
                publish();
                invalidate();
                return true;
            }
        }
        return false;
    }

    private static boolean sameCluster(String a, String b) {
        return (isDpad(a) && isDpad(b)) || (isFace(a) && isFace(b));
    }

    private static boolean isDpad(String n) {
        return "up".equals(n) || "down".equals(n) || "left".equals(n) || "right".equals(n);
    }

    private static boolean isFace(String n) {
        return "triangle".equals(n) || "circle".equals(n) || "cross".equals(n) || "square".equals(n);
    }

    private void updateLeftStick(float px, float py) {
        float cx = controlCx("leftstick");
        float cy = controlCy("leftstick");
        float radius = Math.max(20f, halfW("leftstick") * 0.78f);
        float dx = (px - cx) / radius;
        float dy = (py - cy) / radius;
        float mag = (float) Math.hypot(dx, dy);
        if (mag > 1f) {
            dx /= mag;
            dy /= mag;
        }
        leftStickX = dx;
        leftStickY = dy;
    }

    private void rebuildPressed() {
        pressed.clear();
        for (int i = 0; i < pointerControl.size(); i++) {
            String n = pointerControl.valueAt(i);
            if (n != null) pressed.add(n);
        }
    }

    private static int axisByte(float v) {
        return Math.max(0, Math.min(255, Math.round((v + 1f) * 127.5f)));
    }

    private void publish() {
        if (sink == null) return;
        int mask = 0;
        int l2 = 0;
        int r2 = 0;
        for (String name : pressed) {
            switch (name) {
                case "cross":    mask |= TouchPadSink.BTN_CROSS; break;
                case "circle":   mask |= TouchPadSink.BTN_CIRCLE; break;
                case "square":   mask |= TouchPadSink.BTN_SQUARE; break;
                case "triangle": mask |= TouchPadSink.BTN_TRIANGLE; break;
                case "l1":       mask |= TouchPadSink.BTN_L1; break;
                case "r1":       mask |= TouchPadSink.BTN_R1; break;
                case "l2":       mask |= TouchPadSink.BTN_L2; l2 = 255; break;
                case "r2":       mask |= TouchPadSink.BTN_R2; r2 = 255; break;
                case "l3":       mask |= TouchPadSink.BTN_L3; break;
                case "r3":       mask |= TouchPadSink.BTN_R3; break;
                case "options":  mask |= TouchPadSink.BTN_OPTIONS; break;
                case "touchpad": mask |= TouchPadSink.BTN_TOUCHPAD; break;
                case "up":       mask |= TouchPadSink.BTN_UP; break;
                case "down":     mask |= TouchPadSink.BTN_DOWN; break;
                case "left":     mask |= TouchPadSink.BTN_LEFT; break;
                case "right":    mask |= TouchPadSink.BTN_RIGHT; break;
                default: break;
            }
        }
        sink.onTouchPadState(
            mask,
            axisByte(leftStickX), axisByte(leftStickY),
            axisByte(rightStickX), axisByte(rightStickY),
            leftStickPointer != -1, cameraPointer != -1,
            l2, r2
        );
    }

    @Override
    protected void onDraw(Canvas c) {
        super.onDraw(c);
        if (getWidth() <= 0 || getHeight() <= 0) return;

        for (String name : NAMES) {
            if ("leftstick".equals(name)) {
                drawLeftStick(c);
            } else {
                drawButton(c, name);
            }
        }

        if (editing) {
            drawEditorBar(c);
        }
    }

    private void drawLeftStick(Canvas c) {
        float cx = controlCx("leftstick");
        float cy = controlCy("leftstick");
        float r = halfW("leftstick");
        boolean active = leftStickPointer != -1;
        boolean chosen = editing && "leftstick".equals(selected);

        paint.setStyle(Paint.Style.FILL);
        paint.setColor(active ? 0x44c6ad76 : 0x3314161d);
        c.drawCircle(cx, cy, r, paint);

        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(Math.max(2f, 2.2f * scale()));
        paint.setColor(chosen ? COLOR_TEXT : active ? COLOR_ACCENT : 0x99c6ad76);
        c.drawCircle(cx, cy, r, paint);

        float knobR = r * 0.42f;
        float travel = r * 0.56f;
        float kx = cx + leftStickX * travel;
        float ky = cy + leftStickY * travel;

        paint.setStyle(Paint.Style.FILL);
        paint.setColor(active ? 0xbbdec896 : 0x77e8dfc9);
        c.drawCircle(kx, ky, knobR, paint);
    }

    private void drawButton(Canvas c, String name) {
        float cx = controlCx(name);
        float cy = controlCy(name);
        float hw = halfW(name);
        float hh = halfH(name);
        boolean down = pressed.contains(name);
        boolean chosen = editing && name.equals(selected);

        int fill = down ? 0x77c6ad76 : 0x4014161d;
        int stroke = chosen ? COLOR_TEXT : down ? COLOR_TEXT : 0x99c6ad76;

        if (isWideButton(name)) {
            tmpRect.set(cx - hw, cy - hh, cx + hw, cy + hh);
            float corner = hh * 0.48f;
            paint.setStyle(Paint.Style.FILL);
            paint.setColor(fill);
            c.drawRoundRect(tmpRect, corner, corner, paint);

            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(Math.max(2f, (chosen ? 3f : 2f) * scale()));
            paint.setColor(stroke);
            c.drawRoundRect(tmpRect, corner, corner, paint);
        } else {
            paint.setStyle(Paint.Style.FILL);
            paint.setColor(fill);
            c.drawCircle(cx, cy, hw, paint);

            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(Math.max(2f, (chosen ? 3f : 2f) * scale()));
            paint.setColor(stroke);
            c.drawCircle(cx, cy, hw, paint);
        }

        drawGlyph(c, name, cx, cy, Math.min(hw, hh), down);
    }

    private void drawGlyph(Canvas c, String name, float cx, float cy, float r, boolean down) {
        int fg = down ? 0xffffffff : COLOR_TEXT;
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeCap(Paint.Cap.ROUND);
        paint.setStrokeJoin(Paint.Join.ROUND);
        paint.setStrokeWidth(Math.max(2.2f, r * 0.12f));

        switch (name) {
            case "triangle": {
                paint.setColor(down ? 0xffffffff : 0xff5fd1a4);
                float s = r * 0.46f;
                c.drawLine(cx, cy - s, cx + s * 0.92f, cy + s * 0.72f, paint);
                c.drawLine(cx + s * 0.92f, cy + s * 0.72f, cx - s * 0.92f, cy + s * 0.72f, paint);
                c.drawLine(cx - s * 0.92f, cy + s * 0.72f, cx, cy - s, paint);
                return;
            }
            case "circle": {
                paint.setColor(down ? 0xffffffff : 0xffe86d6d);
                c.drawCircle(cx, cy, r * 0.44f, paint);
                return;
            }
            case "cross": {
                paint.setColor(down ? 0xffffffff : 0xff7da9f5);
                float s = r * 0.38f;
                c.drawLine(cx - s, cy - s, cx + s, cy + s, paint);
                c.drawLine(cx + s, cy - s, cx - s, cy + s, paint);
                return;
            }
            case "square": {
                paint.setColor(down ? 0xffffffff : 0xffe68ec8);
                float s = r * 0.38f;
                c.drawRect(cx - s, cy - s, cx + s, cy + s, paint);
                return;
            }
            default:
                break;
        }

        paint.setStyle(Paint.Style.FILL);
        paint.setColor(fg);
        paint.setTypeface(Typeface.DEFAULT_BOLD);
        paint.setTextAlign(Paint.Align.CENTER);
        paint.setTextSize(r * (isWideButton(name) ? 0.68f : 0.62f));
        String label = labelOf(name);
        float y = cy - (paint.ascent() + paint.descent()) * 0.5f;
        c.drawText(label, cx, y, paint);
    }

    private static String labelOf(String name) {
        switch (name) {
            case "l1": return "L1";
            case "l2": return "L2";
            case "r1": return "R1";
            case "r2": return "R2";
            case "l3": return "L3";
            case "r3": return "R3";
            case "options": return "OPT";
            case "touchpad": return "PAD";
            case "up": return "\u25B2";
            case "down": return "\u25BC";
            case "left": return "\u25C0";
            case "right": return "\u25B6";
            default: return name;
        }
    }

    private void drawEditorBar(Canvas c) {
        float d = getResources().getDisplayMetrics().density;
        float barH = 44f * d;
        float btnW = 68f * d;
        float gap = 8f * d;
        float totalW = btnW * 4f + gap * 3f + 24f * d;
        float left = (getWidth() - totalW) * 0.5f;
        float top = 16f * d;

        tmpRect.set(left, top, left + totalW, top + barH);
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(0xe615171e);
        c.drawRoundRect(tmpRect, 12f * d, 12f * d, paint);
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(1.5f * d);
        paint.setColor(COLOR_ACCENT);
        c.drawRoundRect(tmpRect, 12f * d, 12f * d, paint);

        float x = left + 12f * d;
        float by0 = top + 6f * d;
        float by1 = top + barH - 6f * d;

        barMinus.set(x, by0, x + btnW, by1); x += btnW + gap;
        barPlus.set(x, by0, x + btnW, by1);  x += btnW + gap;
        barReset.set(x, by0, x + btnW, by1); x += btnW + gap;
        barDone.set(x, by0, x + btnW, by1);

        drawEditorChip(c, barMinus, "\u2212", selected != null, d);
        drawEditorChip(c, barPlus,  "+",      selected != null, d);
        drawEditorChip(c, barReset, "Reset",  true, d);
        drawEditorChip(c, barDone,  "Done",   true, d);
    }

    private void drawEditorChip(Canvas c, RectF r, String text, boolean enabled, float d) {
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(enabled ? 0x44c6ad76 : 0x1a888888);
        c.drawRoundRect(r, 8f * d, 8f * d, paint);

        paint.setColor(enabled ? COLOR_TEXT : 0x66e8dfc9);
        paint.setTypeface(Typeface.DEFAULT_BOLD);
        paint.setTextAlign(Paint.Align.CENTER);
        paint.setTextSize(14f * d);
        float y = r.centerY() - (paint.ascent() + paint.descent()) * 0.5f;
        c.drawText(text, r.centerX(), y, paint);
    }
}
