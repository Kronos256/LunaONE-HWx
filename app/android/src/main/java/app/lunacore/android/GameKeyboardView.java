// SPDX-License-Identifier: GPL-3.0-only
package app.lunacore.android;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.view.MotionEvent;
import android.view.View;

import java.util.function.IntSupplier;

// The on-screen keyboard over the game picture, opened and closed with
// L1 + L2 + R1 + R2: drawn natively (ui/game_keyboard.hpp) as a list of
// rounded rectangles and texts that this view replays. A finger on a key
// types it; elsewhere, touches go on to the on-screen controller below.
final class GameKeyboardView extends View {
    private static native long nativeRevision();
    private static native boolean nativePaint(float width, float height, float maxUnit, int vendor);
    private static native int[] nativeItems();
    private static native String[] nativeTexts();
    private static native boolean nativeTap(float x, float y, float width, float height, float maxUnit);

    private final IntSupplier vendor;
    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint stroke = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint text = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF box = new RectF();
    private long revision = -1;
    private int[] items = new int[0];
    private String[] texts = new String[0];
    private boolean shown;
    // Checks once a frame whether the keyboard changed.
    private final Runnable poll = new Runnable() {
        @Override public void run() {
            refresh();
            postOnAnimation(this);
        }
    };

    // The USB vendor id of the controller in hand names its buttons in the hint.
    GameKeyboardView(Context context, IntSupplier vendor) {
        super(context);
        this.vendor = vendor;
        stroke.setStyle(Paint.Style.STROKE);
        text.setTypeface(Typeface.DEFAULT_BOLD);
        text.setTextAlign(Paint.Align.CENTER);
    }

    // Keys as large as on other devices: 76 dp at most.
    private float maxUnit() {
        return 76 * getResources().getDisplayMetrics().density;
    }

    @Override protected void onAttachedToWindow() {
        super.onAttachedToWindow();
        postOnAnimation(poll);
    }

    @Override protected void onDetachedFromWindow() {
        removeCallbacks(poll);
        super.onDetachedFromWindow();
    }

    @Override protected void onSizeChanged(int width, int height, int oldWidth, int oldHeight) {
        revision = -1;
    }

    private void refresh() {
        if (getWidth() == 0 || getHeight() == 0) return;
        long current;
        try {
            current = nativeRevision();
        } catch (RuntimeException unavailable) {
            return;
        }
        if (current == revision) return;
        revision = current;
        shown = nativePaint(getWidth(), getHeight(), maxUnit(), vendor.getAsInt());
        items = shown ? nativeItems() : new int[0];
        texts = shown ? nativeTexts() : new String[0];
        invalidate();
    }

    @Override protected void onDraw(Canvas canvas) {
        for (int i = 0; i + 8 < items.length; i += 9) {
            if (items[i] == 0) {
                box.set(items[i + 1] / 10f, items[i + 2] / 10f, (items[i + 1] + items[i + 3]) / 10f,
                        (items[i + 2] + items[i + 4]) / 10f);
                float radius = items[i + 5] / 10f;
                if ((items[i + 6] >>> 24) != 0) {
                    fill.setColor(items[i + 6]);
                    canvas.drawRoundRect(box, radius, radius, fill);
                }
                if ((items[i + 7] >>> 24) != 0 && items[i + 8] > 0) {
                    stroke.setColor(items[i + 7]);
                    stroke.setStrokeWidth(items[i + 8] / 10f);
                    canvas.drawRoundRect(box, radius, radius, stroke);
                }
            } else if (items[i + 1] >= 0 && items[i + 1] < texts.length) {
                text.setTextSize(items[i + 4] / 10f);
                text.setColor(items[i + 5]);
                Paint.FontMetrics metrics = text.getFontMetrics();
                canvas.drawText(texts[items[i + 1]], items[i + 2] / 10f,
                                items[i + 3] / 10f - (metrics.ascent + metrics.descent) / 2, text);
            }
        }
    }

    // Shown over the game: a click of the mouse then types, as a finger does.
    boolean keyboardShown() { return shown; }

    @Override public boolean onTouchEvent(MotionEvent event) {
        if (!shown || event.getActionMasked() != MotionEvent.ACTION_DOWN) return false;
        boolean typed = nativeTap(event.getX(), event.getY(), getWidth(), getHeight(), maxUnit());
        if (typed) performHapticFeedback(android.view.HapticFeedbackConstants.KEYBOARD_TAP);
        return typed;
    }
}
