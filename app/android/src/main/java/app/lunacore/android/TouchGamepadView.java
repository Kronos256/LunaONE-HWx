// SPDX-License-Identifier: GPL-3.0-only
package app.lunacore.android;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.os.Build;
import android.os.SystemClock;
import android.view.DisplayCutout;
import android.view.HapticFeedbackConstants;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowInsets;

// The on-screen controller over the game picture, laid out as an Xbox
// controller: two sticks, a D-pad, A B X Y, the shoulders and triggers, the
// stick buttons, View and Menu, and a small button at the top that shows or
// hides them. Held down, that button opens the editor, where each control can
// be moved and resized. The layout, the fingers and the editor are handled
// natively (input/touch_gamepad.hpp), as on the iPhone.
final class TouchGamepadView extends View {
    interface Listener {
        // The show/hide button changed the visibility.
        void toggled(boolean visible);
        // Done closed the editor; its size, opacity and layout are already saved.
        void edited();
    }

    static native void nativeSetTouchScreen(boolean present);
    private static native void nativeLayout(float width, float height, float left, float top, float right, float bottom,
                                            float maxUnit);
    private static native int nativeTouch(int action, int finger, float x, float y, double time);
    private static native boolean nativeHold(double time);
    private static native boolean nativeEditing();
    private static native boolean nativeAnimating();
    private static native int[] nativeEditorItems();
    private static native String[] nativeEditorTexts();
    static native void nativeConfigure();
    static native void nativeReset();
    private static native boolean nativeVisible();
    private static native void nativeSetVisible(boolean visible);
    private static native void nativeSetOpacity(int percent);
    private static native int nativeOpacity();
    private static native float nativeUnit();
    private static native float[] nativeShapes();
    private static native String[] nativeLabels();
    static native int[] nativePreferences();

    private static final int CIRCLE = 0, PILL = 1, DPAD = 2, STICK = 3, TOGGLE = 4, TEXT = 5;
    private static final int UP = 1, DOWN = 2, LEFT = 4, RIGHT = 8;
    private static final int VALUES = 13;
    // The editor: the part being moved, and its Done button.
    private static final int SELECTION = 0xff4cc2ff, PRIMARY = 0xf26b4df2, TOOL_FILL = 0xb8000000;

    private final Listener listener;
    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG), stroke = new Paint(Paint.ANTI_ALIAS_FLAG),
        ink = new Paint(Paint.ANTI_ALIAS_FLAG), text = new Paint(Paint.ANTI_ALIAS_FLAG),
        lit = new Paint(Paint.ANTI_ALIAS_FLAG), glyph = new Paint(Paint.ANTI_ALIAS_FLAG),
        band = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path path = new Path();
    private final RectF rect = new RectF();
    private int insetLeft, insetTop, insetRight, insetBottom;
    private final Runnable hold = () -> {
        if (nativeHold(SystemClock.uptimeMillis() / 1000.0)) {
            performHapticFeedback(HapticFeedbackConstants.LONG_PRESS);
            invalidate();
        }
    };
    // The editor, drawn natively, and its clock: each frame while it is open.
    private final CanvasReplay replay = new CanvasReplay();
    private boolean ticking, animating;
    private final Runnable tick = new Runnable() {
        @Override public void run() {
            if (!nativeEditing()) {
                ticking = animating = false;
                invalidate();
                return;
            }
            boolean opened = nativeHold(SystemClock.uptimeMillis() / 1000.0);
            boolean now = nativeAnimating();
            // Once more after it stops: the bar gone, the caption back.
            if (opened || now || animating) invalidate();
            animating = now;
            postOnAnimation(this);
        }
    };

    private void tickWhileEditing() {
        if (ticking || !nativeEditing()) return;
        ticking = true;
        postOnAnimation(tick);
    }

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
        band.setColor(TOOL_FILL);
        setHapticFeedbackEnabled(true);
    }

    // 0.05 to 1, for the controls. Show/hide and « ABC » have their own opacity.
    void setOpacity(float value) {
        nativeSetOpacity(Math.round(Math.max(0.05f, Math.min(1f, value)) * 100));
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

    @Override protected void onDetachedFromWindow() {
        removeCallbacks(hold);
        removeCallbacks(tick);
        ticking = animating = false;
        super.onDetachedFromWindow();
    }

    private void layoutControls() {
        if (getWidth() <= 0 || getHeight() <= 0) return;
        float density = getResources().getDisplayMetrics().density;
        // A tablet gets a smaller limit, so that the controls stay thumb-sized
        // instead of covering the game.
        boolean tablet = getResources().getConfiguration().smallestScreenWidthDp >= 600;
        nativeLayout(getWidth(), getHeight(), insetLeft, insetTop, insetRight, insetBottom,
                     (tablet ? 3.3f : 4.2f) * density);
        invalidate();
    }

    @Override public boolean onTouchEvent(MotionEvent event) {
        int action = event.getActionMasked();
        int index = event.getActionIndex();
        double time = event.getEventTime() / 1000.0;
        int flags = 0;
        switch (action) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_POINTER_DOWN:
                flags = nativeTouch(0, event.getPointerId(index), event.getX(index), event.getY(index), time);
                // A first finger outside the controls goes to the views below.
                if (action == MotionEvent.ACTION_DOWN && (flags & 1) == 0) return false;
                // Show/hide held down opens the editor.
                removeCallbacks(hold);
                postDelayed(hold, 650);
                break;
            case MotionEvent.ACTION_MOVE:
                for (int i = 0; i < event.getPointerCount(); i++)
                    flags |= nativeTouch(1, event.getPointerId(i), event.getX(i), event.getY(i), time);
                break;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_POINTER_UP:
                flags = nativeTouch(2, event.getPointerId(index), event.getX(index), event.getY(index), time);
                break;
            case MotionEvent.ACTION_CANCEL:
                for (int i = 0; i < event.getPointerCount(); i++)
                    nativeTouch(3, event.getPointerId(i), event.getX(i), event.getY(i), time);
                break;
            default:
                return true;
        }
        if ((flags & 4) != 0) performHapticFeedback(HapticFeedbackConstants.VIRTUAL_KEY);
        if ((flags & 8) != 0) performHapticFeedback(HapticFeedbackConstants.LONG_PRESS);
        if ((flags & 2) != 0 && listener != null) listener.toggled(nativeVisible());
        if ((flags & 16) != 0 && listener != null) listener.edited();
        invalidate();
        return true;
    }

    @Override protected void onDraw(Canvas canvas) {
        boolean editing = nativeEditing();
        if (editing) {
            int[] items = nativeEditorItems();
            String[] texts = nativeEditorTexts();
            if (items != null && texts != null) replay.draw(canvas, items, texts);
            tickWhileEditing();
            return;
        }
        float[] shapes = nativeShapes();
        String[] labels = nativeLabels();
        if (shapes == null || labels == null) return;
        // The editor shows the opacity being chosen over the game as it is,
        // but never so faint that the controls cannot be found to move them.
        float opacity = nativeOpacity() / 100f;
        float controls = editing ? Math.max(opacity, 0.2f) : opacity;
        float unit = nativeUnit();
        float line = Math.max(1f, unit * 0.45f);
        glyph.setStrokeWidth(line);
        for (int i = 0; i + VALUES - 1 < shapes.length; i += VALUES) {
            int kind = (int) shapes[i];
            float x = shapes[i + 1], y = shapes[i + 2], w = shapes[i + 3], h = shapes[i + 4];
            boolean pressed = shapes[i + 5] != 0;
            float knobX = shapes[i + 6], knobY = shapes[i + 7];
            int dpad = (int) shapes[i + 8];
            boolean selected = shapes[i + 9] != 0;
            int role = (int) shapes[i + 10];
            // A part hidden in game shows faintly in the editor.
            float masked = shapes[i + 11] != 0 ? 0.3f : 1f;
            // Show/hide and « ABC » have their own opacity, down to 0 %.
            float own = shapes[i + 12];
            String label = i / VALUES < labels.length && labels[i / VALUES] != null ? labels[i / VALUES] : "";
            // The editor's own buttons are always fully visible.
            float alpha = role != 0 ? 1f : own >= 0 ? own / 100f * masked : controls * masked;
            boolean lit = pressed && kind != DPAD && kind != STICK;
            int base = role == 2 ? PRIMARY : role == 1 ? TOOL_FILL : color(0, 0.55f * alpha);
            fill.setColor(lit ? color(255, 0.55f * alpha) : base);
            stroke.setColor(selected ? SELECTION : color(255, 0.85f * alpha));
            stroke.setStrokeWidth(selected ? line * 2 : line);
            ink.setColor(color(255, alpha));
            text.setColor(color(255, alpha));
            switch (kind) {
                case TEXT:
                    drawText(canvas, label, x, y, w, h);
                    break;
                case PILL:
                    rect.set(x - w / 2, y - h / 2, x + w / 2, y + h / 2);
                    canvas.drawRoundRect(rect, h / 2, h / 2, fill);
                    canvas.drawRoundRect(rect, h / 2, h / 2, stroke);
                    drawLabel(canvas, label, x, y, h * 0.46f, w * 0.86f);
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
                    else if (role == 0 && label.equals("<")) drawViewGlyph(canvas, x, y, w, line, alpha);
                    else if (role == 0 && label.equals(">")) drawMenuGlyph(canvas, x, y, w, line, alpha);
                    else drawLabel(canvas, label, x, y, w * 0.64f, w * 1.8f);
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

    // A label in a font proportional to its button, smaller if it would not fit.
    private void fit(String label, float size, float width) {
        text.setTextSize(size);
        float needed = text.measureText(label);
        if (needed > width && needed > 0) text.setTextSize(Math.max(6f, size * width / needed));
    }

    private void drawLabel(Canvas canvas, String label, float x, float y, float size, float width) {
        if (label.isEmpty()) return;
        fit(label, size, width);
        Paint.FontMetrics metrics = text.getFontMetrics();
        canvas.drawText(label, x, y - (metrics.ascent + metrics.descent) / 2, text);
    }

    // The editor's help and size, on a dark band that keeps them legible.
    private void drawText(Canvas canvas, String label, float x, float y, float width, float size) {
        if (label.isEmpty()) return;
        fit(label, size, width);
        float measured = Math.min(width, text.measureText(label));
        float pad = text.getTextSize() * 0.7f, height = text.getTextSize() * 1.6f;
        rect.set(x - measured / 2 - pad, y - height / 2, x + measured / 2 + pad, y + height / 2);
        canvas.drawRoundRect(rect, height / 2, height / 2, band);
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
