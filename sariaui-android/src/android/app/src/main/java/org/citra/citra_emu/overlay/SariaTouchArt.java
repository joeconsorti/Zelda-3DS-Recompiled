// SPDX-License-Identifier: GPL-2.0-or-later
package org.citra.citra_emu.overlay;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Path;

/** Shared by the SariaUI+ overlay and the standalone activity. Bounds remain input-owned. */
public final class SariaTouchArt {
    private SariaTouchArt() {}

    public static void button(Canvas canvas, Paint paint, float x, float y, float size,
                              boolean shoulder, boolean pressed, int opacity) {
        if (size <= 0) return;
        paint.setStyle(Paint.Style.STROKE);
        paint.setColor(pressed ? 0xffa3ffe7 : Color.WHITE);
        paint.setAlpha(Math.max(0, Math.min(opacity, 255)));
        paint.setStrokeWidth(Math.max(1, size * (pressed ? .065f : .042f)));
        float halfStroke = paint.getStrokeWidth() / 2;
        float w = Math.max(0, size * .47f - halfStroke);
        if (shoulder) {
            float h = Math.max(0, size * .235f - halfStroke);
            canvas.drawRoundRect(x - w, y - h, x + w, y + h, h, h, paint);
        } else {
            canvas.drawCircle(x, y, w, paint);
        }
    }

    public static void dpad(Canvas canvas, Paint paint, Path path, float x, float y, float size,
                            boolean up, boolean right, boolean down, boolean left, int opacity) {
        if (size <= 0) return;
        float arm = size * .155f, outer = size * .44f;
        int alpha = Math.max(0, Math.min(opacity, 255));
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeJoin(Paint.Join.ROUND);
        paint.setStrokeCap(Paint.Cap.ROUND);
        paint.setStrokeWidth(Math.max(1, size * .034f));
        paint.setColor(Color.WHITE);
        paint.setAlpha(alpha);
        path.rewind();
        path.moveTo(x - arm, y - outer);
        path.lineTo(x + arm, y - outer);
        path.lineTo(x + arm, y - arm);
        path.lineTo(x + outer, y - arm);
        path.lineTo(x + outer, y + arm);
        path.lineTo(x + arm, y + arm);
        path.lineTo(x + arm, y + outer);
        path.lineTo(x - arm, y + outer);
        path.lineTo(x - arm, y + arm);
        path.lineTo(x - outer, y + arm);
        path.lineTo(x - outer, y - arm);
        path.lineTo(x - arm, y - arm);
        path.close();
        canvas.drawPath(path, paint);
        paint.setColor(0xffa3ffe7);
        paint.setAlpha(alpha);
        paint.setStrokeWidth(paint.getStrokeWidth() * 1.55f);
        if (up) canvas.drawLine(x - arm, y - outer, x + arm, y - outer, paint);
        if (right) canvas.drawLine(x + outer, y - arm, x + outer, y + arm, paint);
        if (down) canvas.drawLine(x - arm, y + outer, x + arm, y + outer, paint);
        if (left) canvas.drawLine(x - outer, y - arm, x - outer, y + arm, paint);
    }

    public static final class Icon {
        final Bitmap bitmap;
        final Rect content;
        public Icon(Bitmap bitmap, Rect content) {
            this.bitmap = bitmap;
            this.content = content;
        }
    }

    public interface Icons { Icon get(int id); }

    /** The item ABI is defined in oot3d/android_touch_items.h. */
    public interface Counter {
        void draw(Canvas canvas, int count, float x, float y, float size, int alpha);
    }

    public static final class Items {
        private static final int[] COUNT_ITEMS = {0, 1, 2, 3, 6, 9, 16, 56, 57, 58};
        private static final String[] COUNTS = new String[128];
        static {
            for (int i = 0; i < COUNTS.length; i++) COUNTS[i] = Integer.toString(i);
        }
        private final Icons icons;
        private final RectF target = new RectF();
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
        private final Paint countPaint = new Paint(Paint.ANTI_ALIAS_FLAG);

        private final Counter counter;
        private final int[] counted;
        public Items(Icons icons) {
            this(icons, null);
        }
        public Items(Icons icons, int[] atlasIndices) {
            this(icons, atlasIndices, null);
        }
        public Items(Icons icons, int[] atlasIndices, Counter counter) {
            this.counter = counter;
            counted = atlasIndices == null ? COUNT_ITEMS : atlasIndices.clone();
            this.icons = icons;
            countPaint.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD));
            countPaint.setTextAlign(Paint.Align.RIGHT);
            countPaint.setStrokeJoin(Paint.Join.ROUND);
        }

        public void drawButton(Canvas canvas, long slots, int slot, float x, float y, float size) {
            if (slot <= 0 || slot > 5) return;
            int code = (int)(slots >>> (11 * (slot - 1))) & 2047;
            drawSlot(canvas, code, (int)(slots >>> 55) & 15, x, y, slot >= 4 ? size * .86f : size);
        }

        public void drawDpad(Canvas canvas, long slots, float x, float y, float size) {
            float offset = size * .32f;
            for (int i = 0; i < 4; i++) {
                long field = slots >>> (15 * i);
                drawSlot(canvas, (int)field & 2047, (int)(field >>> 11) & 15,
                    x + (i == 1 ? offset : i == 2 ? -offset : 0),
                    y + (i == 0 ? -offset : i == 3 ? offset : 0), size * .30f);
            }
        }

        private void drawSlot(Canvas canvas, int code, int alpha, float x, float y, float size) {
            if (code == 0 || alpha == 0 || size <= 0) return;
            int ammo = code == 2047 ? -1 : code - 145;
            if (ammo >= counted.length * 128) return;
            int id = code == 2047 ? 144 : ammo < 0 ? code - 1 : counted[ammo / 128];
            Icon icon = icons.get(id);
            if (icon == null || icon.content.isEmpty()) return;
            float scale = .76f * size / Math.max(icon.content.width(), icon.content.height());
            float w = icon.content.width() * scale / 2, h = icon.content.height() * scale / 2;
            target.set(x - w, y - h, x + w, y + h);
            paint.setAlpha(255 * alpha / 15);
            canvas.drawBitmap(icon.bitmap, icon.content, target, paint);
            if (ammo < 0) return;
            int count = ammo % 128;
            if (counter != null) {
                counter.draw(canvas, count, x, y, size, paint.getAlpha());
                return;
            }
            float right = x + size * .37f, baseline = y + size * .33f;
            countPaint.setTextSize(size * .26f);
            countPaint.setStrokeWidth(Math.max(1, countPaint.getTextSize() * .17f));
            countPaint.setStyle(Paint.Style.STROKE);
            countPaint.setColor(Color.BLACK);
            countPaint.setAlpha(paint.getAlpha());
            canvas.drawText(COUNTS[count], right, baseline, countPaint);
            countPaint.setStyle(Paint.Style.FILL);
            countPaint.setColor(count == 0 ? 0xffff7272 : Color.WHITE);
            countPaint.setAlpha(paint.getAlpha());
            canvas.drawText(COUNTS[count], right, baseline, countPaint);
        }
    }
}
