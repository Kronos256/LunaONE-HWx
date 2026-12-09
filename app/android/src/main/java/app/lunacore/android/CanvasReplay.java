// SPDX-License-Identifier: GPL-3.0-only
package app.lunacore.android;

import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.graphics.Typeface;

// Replays what the shared painters recorded natively (cpp/recording_canvas.hpp):
// the on-screen keyboard, and the touch controller's editor. Nine ints per
// item, places in tenths of a pixel, colours ARGB: 0 rounded rectangle,
// 1 text, 2 circle, 3 polygon (its corners after the item), 4 line.
final class CanvasReplay {
    private static final Paint MEASURE = new Paint(Paint.ANTI_ALIAS_FLAG);
    static {
        MEASURE.setTypeface(Typeface.DEFAULT_BOLD);
    }

    // The width of bold text `size` pixels high; called from native code.
    static float measure(String text, float size) {
        synchronized (MEASURE) {
            MEASURE.setTextSize(size);
            return MEASURE.measureText(text);
        }
    }

    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint stroke = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint text = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF box = new RectF();
    private final Path path = new Path();

    CanvasReplay() {
        stroke.setStyle(Paint.Style.STROKE);
        stroke.setStrokeJoin(Paint.Join.ROUND);
        stroke.setStrokeCap(Paint.Cap.ROUND);
        text.setTypeface(Typeface.DEFAULT_BOLD);
        text.setTextAlign(Paint.Align.CENTER);
    }

    private static boolean visible(int color) { return (color >>> 24) != 0; }

    // The fill, or the outline, of the item at hand; false when it has none.
    private boolean filled(int color) {
        if (!visible(color)) return false;
        fill.setColor(color);
        return true;
    }

    private boolean outlined(int color, int line) {
        if (!visible(color) || line <= 0) return false;
        stroke.setColor(color);
        stroke.setStrokeWidth(line / 10f);
        return true;
    }

    void draw(Canvas canvas, int[] items, String[] texts) {
        int i = 0;
        while (i + 8 < items.length) {
            int kind = items[i];
            int next = i + 9;
            switch (kind) {
                case 0: {
                    box.set(items[i + 1] / 10f, items[i + 2] / 10f, (items[i + 1] + items[i + 3]) / 10f,
                            (items[i + 2] + items[i + 4]) / 10f);
                    float radius = items[i + 5] / 10f;
                    if (filled(items[i + 6])) canvas.drawRoundRect(box, radius, radius, fill);
                    if (outlined(items[i + 7], items[i + 8])) canvas.drawRoundRect(box, radius, radius, stroke);
                    break;
                }
                case 1: {
                    int index = items[i + 1];
                    if (index < 0 || index >= texts.length || texts[index] == null) break;
                    text.setTextSize(items[i + 4] / 10f);
                    text.setColor(items[i + 5]);
                    Paint.FontMetrics metrics = text.getFontMetrics();
                    canvas.drawText(texts[index], items[i + 2] / 10f,
                                    items[i + 3] / 10f - (metrics.ascent + metrics.descent) / 2, text);
                    break;
                }
                case 2: {
                    float x = items[i + 1] / 10f, y = items[i + 2] / 10f, radius = items[i + 3] / 10f;
                    if (filled(items[i + 4])) canvas.drawCircle(x, y, radius, fill);
                    if (outlined(items[i + 5], items[i + 6])) canvas.drawCircle(x, y, radius, stroke);
                    break;
                }
                case 3: {
                    int corners = items[i + 1];
                    if (corners < 2 || next + corners * 2 > items.length) return;
                    path.reset();
                    for (int c = 0; c < corners; c++) {
                        float x = items[next + c * 2] / 10f, y = items[next + c * 2 + 1] / 10f;
                        if (c == 0) path.moveTo(x, y);
                        else path.lineTo(x, y);
                    }
                    path.close();
                    if (filled(items[i + 2])) canvas.drawPath(path, fill);
                    if (outlined(items[i + 3], items[i + 4])) canvas.drawPath(path, stroke);
                    next += corners * 2;
                    break;
                }
                case 4: {
                    if (!outlined(items[i + 5], items[i + 6])) break;
                    canvas.drawLine(items[i + 1] / 10f, items[i + 2] / 10f, items[i + 3] / 10f, items[i + 4] / 10f,
                                    stroke);
                    break;
                }
                default:
                    break;
            }
            i = next;
        }
    }
}
