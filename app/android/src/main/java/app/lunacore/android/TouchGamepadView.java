// SPDX-License-Identifier: GPL-3.0-only
package app.lunacore.android;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.os.Build;
import android.view.DisplayCutout;
import android.view.HapticFeedbackConstants;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowInsets;

// The on-screen controller over the game picture, laid out as an Xbox
// controller: two sticks, a D-pad, A B X Y, the shoulders and triggers, the
// stick buttons, View and Menu, and a small button at the top that shows or
// hides them. The layout and the fingers are
// handled natively (input/touch_gamepad.hpp), as on the iPhone.
final class TouchGamepadView extends View {
    interface Listener {
        // The show/hide button changed the visibility.
        void toggled(boolean visible);
    }

    static native void nativeSetTouchScreen(boolean present);
    private static native void nativeLayout(float width, float height, float left, float top, float right, float bottom,
                                            float maxUnit);
    private static native int nativeTouch(int action, int finger, float x, float y);
    static native void nativeReset();
    private static native boolean nativeVisible();
    private static native void nativeSetVisible(boolean visible);
    private static native float nativeUnit();
    private static native float[] nativeShapes();
    static native int[] nativePreferences();

    // The label numbers of touch_bridge.cpp.
    private static final String[] LABELS = {"", "LT", "LB", "RT", "RB", "LS", "RS", "K", "<", ">", "A", "B", "X", "Y"};
    private static final int CIRCLE = 0, PILL = 1, DPAD = 2, STICK = 3, TOGGLE = 4;
    private static final int UP = 1, DOWN = 2, LEFT = 4, RIGHT = 8;

    private final Listener listener;
    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG), stroke = new Paint(Paint.ANTI_ALIAS_FLAG),
        ink = new Paint(Paint.ANTI_ALIAS_FLAG), text = new Paint(Paint.ANTI_ALIAS_FLAG),
        lit = new Paint(Paint.ANTI_ALIAS_FLAG), glyph = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path path = new Path();
    private final RectF rect = new RectF();
    private float opacity = 0.6f;
    private int insetLeft, insetTop, insetRight, insetBottom;

    TouchGamepadView(Context context, Listener listener) {
        super(context);
        this.listener = listener;
        stroke.setStyle(Paint.Style.STROKE);
        stroke.setStrokeJoin(Paint.Join.ROUND);
        stroke.setStrokeCap(Paint.Cap.ROUND);
        glyph.setStyle(Paint.Style.STROKE);
        glyph.setStrokeCap(Paint.Cap.ROUND);
        text.setTextAlign(Paint.Align.CENTER);
        text.setTypeface(Typeface.create(Typeface.DEFAULT, Typeface.BOLD));
        setHapticFeedbackEnabled(true);
    }

    // 0.05 to 1. The show/hide button stays faintly visible, so it can always be found.
    void setOpacity(float value) {
        opacity = Math.max(0.05f, Math.min(1f, value));
        invalidate();
    }

    boolean controlsVisible() { return nativeVisible(); }

    void setControlsVisible(boolean visible) {
        nativeSetVisible(visible);
        invalidate();
    }

    @Override public WindowInsets onApplyWindowInsets(WindowInsets insets) {
        // Keep the controls clear of a camera cut-out and of the system bars' areas.
        int left = 0, top = 0, right = 0, bottom = 0;
        DisplayCutout cutout = Build.VERSION.SDK_INT >= 28 ? insets.getDisplayCutout() : null;
        if (cutout != null) {
            left = cutout.getSafeInsetLeft();
            top = cutout.getSafeInsetTop();
            right = cutout.getSafeInsetRight();
            bottom = cutout.getSafeInsetBottom();
        }
        if (left != insetLeft || top != insetTop || right != insetRight || bottom != insetBottom) {
            insetLeft = left;
            insetTop = top;
            insetRight = right;
            insetBottom = bottom;
            layoutControls();
        }
        return super.onApplyWindowInsets(insets);
    }

    @Override protected void onSizeChanged(int width, int height, int oldWidth, int oldHeight) {
        super.onSizeChanged(width, height, oldWidth, oldHeight);
        layoutControls();
    }

    private void layoutControls() {
        if (getWidth() <= 0 || getHeight() <= 0) return;
        float density = getResources().getDisplayMetrics().density;
        nativeLayout(getWidth(), getHeight(), insetLeft, insetTop, insetRight, insetBottom, 4.2f * density);
        invalidate();
    }

    @Override public boolean onTouchEvent(MotionEvent event) {
        int action = event.getActionMasked();
        int index = event.getActionIndex();
        int flags = 0;
        switch (action) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_POINTER_DOWN:
                flags = nativeTouch(0, event.getPointerId(index), event.getX(index), event.getY(index));
                // A first finger outside the controls goes to the views below.
                if (action == MotionEvent.ACTION_DOWN && (flags & 1) == 0) return false;
                break;
            case MotionEvent.ACTION_MOVE:
                for (int i = 0; i < event.getPointerCount(); i++)
                    flags |= nativeTouch(1, event.getPointerId(i), event.getX(i), event.getY(i));
                break;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_POINTER_UP:
                flags = nativeTouch(2, event.getPointerId(index), event.getX(index), event.getY(index));
                break;
            case MotionEvent.ACTION_CANCEL:
                for (int i = 0; i < event.getPointerCount(); i++)
                    nativeTouch(3, event.getPointerId(i), event.getX(i), event.getY(i));
                break;
            default:
                return true;
        }
        if ((flags & 4) != 0) performHapticFeedback(HapticFeedbackConstants.VIRTUAL_KEY);
        if ((flags & 2) != 0 && listener != null) listener.toggled(nativeVisible());
        invalidate();
        return true;
    }

    @Override protected void onDraw(Canvas canvas) {
        float[] shapes = nativeShapes();
        if (shapes == null) return;
        float unit = nativeUnit();
        float line = Math.max(1f, unit * 0.45f);
        boolean visible = nativeVisible();
        stroke.setStrokeWidth(line);
        glyph.setStrokeWidth(line);
        text.setTextSize(unit * 4.4f);
        for (int i = 0; i + 9 < shapes.length; i += 10) {
            int kind = (int) shapes[i];
            float x = shapes[i + 1], y = shapes[i + 2], w = shapes[i + 3], h = shapes[i + 4];
            boolean pressed = shapes[i + 5] != 0;
            float knobX = shapes[i + 6], knobY = shapes[i + 7];
            int dpad = (int) shapes[i + 8];
            String label = LABELS[Math.max(0, Math.min(LABELS.length - 1, (int) shapes[i + 9]))];
            // The show/hide button stays discreet, and never fades out of sight.
            float alpha = kind == TOGGLE ? (visible ? Math.max(opacity, 0.35f) : 0.4f) : opacity;
            boolean lit = pressed && kind != DPAD && kind != STICK;
            fill.setColor(lit ? color(255, 0.55f * alpha) : color(0, 0.55f * alpha));
            stroke.setColor(color(255, 0.85f * alpha));
            ink.setColor(color(255, alpha));
            text.setColor(color(255, alpha));
            switch (kind) {
                case PILL:
                    rect.set(x - w / 2, y - h / 2, x + w / 2, y + h / 2);
                    canvas.drawRoundRect(rect, h / 2, h / 2, fill);
                    canvas.drawRoundRect(rect, h / 2, h / 2, stroke);
                    drawLabel(canvas, label, x, y);
                    break;
                case DPAD:
                    drawDpad(canvas, x, y, w, h, dpad, line, alpha);
                    break;
                case STICK:
                    canvas.drawCircle(x, y, w, fill);
                    canvas.drawCircle(x, y, w, stroke);
                    ink.setColor(color(255, (pressed ? 0.95f : 0.8f) * alpha));
                    canvas.drawCircle(knobX, knobY, h, ink);
                    break;
                default:
                    canvas.drawCircle(x, y, w, fill);
                    canvas.drawCircle(x, y, w, stroke);
                    if (kind == TOGGLE) drawControllerGlyph(canvas, x, y, w, line, alpha);
                    else if (label.equals("<")) drawViewGlyph(canvas, x, y, w, line, alpha);
                    else if (label.equals(">")) drawMenuGlyph(canvas, x, y, w, line, alpha);
                    else drawLabel(canvas, label, x, y);
                    break;
            }
        }
    }

    // Xbox's View button: two overlapping squares.
    private void drawViewGlyph(Canvas canvas, float x, float y, float radius, float line, float alpha) {
        float side = radius * 0.5f, shift = radius * 0.2f, corner = side * 0.2f;
        glyph.setColor(color(255, alpha));
        rect.set(x - side / 2 - shift / 2, y - side / 2 - shift / 2, x + side / 2 - shift / 2, y + side / 2 - shift / 2);
        canvas.drawRoundRect(rect, corner, corner, glyph);
        rect.set(x - side / 2 + shift / 2, y - side / 2 + shift / 2, x + side / 2 + shift / 2, y + side / 2 + shift / 2);
        canvas.drawRoundRect(rect, corner, corner, glyph);
    }

    // Xbox's Menu button: three lines.
    private void drawMenuGlyph(Canvas canvas, float x, float y, float radius, float line, float alpha) {
        float width = radius * 0.62f, gap = radius * 0.22f;
        glyph.setColor(color(255, alpha));
        for (int i = -1; i <= 1; i++) canvas.drawLine(x - width / 2, y + i * gap, x + width / 2, y + i * gap, glyph);
    }

    private static int color(int white, float alpha) {
        int a = Math.round(Math.max(0f, Math.min(1f, alpha)) * 255);
        return (a << 24) | (white << 16) | (white << 8) | white;
    }

    private void drawLabel(Canvas canvas, String label, float x, float y) {
        if (label.isEmpty()) return;
        Paint.FontMetrics metrics = text.getFontMetrics();
        canvas.drawText(label, x, y - (metrics.ascent + metrics.descent) / 2, text);
    }

    private void drawTriangle(Canvas canvas, float x, float y, float size, float dx, float dy) {
        float px = -dy, py = dx;
        path.reset();
        path.moveTo(x + dx * size, y + dy * size);
        path.lineTo(x - dx * size * 0.7f + px * size * 0.85f, y - dy * size * 0.7f + py * size * 0.85f);
        path.lineTo(x - dx * size * 0.7f - px * size * 0.85f, y - dy * size * 0.7f - py * size * 0.85f);
        path.close();
        canvas.drawPath(path, ink);
    }

    private void drawDpad(Canvas canvas, float x, float y, float a, float width, int held, float line, float alpha) {
        float b = width / 2;
        path.reset();
        path.moveTo(x - b, y - a);
        path.lineTo(x + b, y - a);
        path.lineTo(x + b, y - b);
        path.lineTo(x + a, y - b);
        path.lineTo(x + a, y + b);
        path.lineTo(x + b, y + b);
        path.lineTo(x + b, y + a);
        path.lineTo(x - b, y + a);
        path.lineTo(x - b, y + b);
        path.lineTo(x - a, y + b);
        path.lineTo(x - a, y - b);
        path.lineTo(x - b, y - b);
        path.close();
        canvas.drawPath(path, fill);
        // Arms held light up.
        lit.setColor(color(255, 0.55f * alpha));
        if ((held & UP) != 0) canvas.drawRect(x - b + line, y - a + line, x + b - line, y - b, lit);
        if ((held & DOWN) != 0) canvas.drawRect(x - b + line, y + b, x + b - line, y + a - line, lit);
        if ((held & LEFT) != 0) canvas.drawRect(x - a + line, y - b + line, x - b, y + b - line, lit);
        if ((held & RIGHT) != 0) canvas.drawRect(x + b, y - b + line, x + a - line, y + b - line, lit);
        canvas.drawPath(path, stroke);
        float reach = (a + b) / 2, size = b * 0.42f;
        drawTriangle(canvas, x, y - reach, size, 0, -1);
        drawTriangle(canvas, x, y + reach, size, 0, 1);
        drawTriangle(canvas, x - reach, y, size, -1, 0);
        drawTriangle(canvas, x + reach, y, size, 1, 0);
    }

    // A small controller: body, cross on the left, two buttons on the right.
    private void drawControllerGlyph(Canvas canvas, float x, float y, float radius, float line, float alpha) {
        float w = radius * 1.15f, h = radius * 0.66f;
        glyph.setColor(color(255, alpha));
        rect.set(x - w / 2, y - h / 2, x + w / 2, y + h / 2);
        canvas.drawRoundRect(rect, h / 2, h / 2, glyph);
        canvas.drawLine(x - w * 0.32f, y, x - w * 0.1f, y, glyph);
        canvas.drawLine(x - w * 0.21f, y - h * 0.2f, x - w * 0.21f, y + h * 0.2f, glyph);
        canvas.drawCircle(x + w * 0.14f, y + h * 0.08f, line * 0.7f, ink);
        canvas.drawCircle(x + w * 0.27f, y - h * 0.08f, line * 0.7f, ink);
    }
}
