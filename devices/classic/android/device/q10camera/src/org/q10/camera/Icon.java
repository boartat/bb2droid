// SPDX-License-Identifier: Apache-2.0
// Copyright The bb2droid Authors
package org.q10.camera;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapShader;
import android.graphics.Canvas;
import android.graphics.Matrix;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.graphics.Shader;
import android.view.View;

/** A round button drawn in code: switch camera, gallery (with the last photo), yes, no. */
final class Icon extends View {
    static final int SWITCH = 0, GALLERY = 1, YES = 2, NO = 3;
    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG), line = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint photo = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
    private final RectF r = new RectF();
    private final Path p = new Path();
    private int kind;
    private Bitmap thumb;

    Icon(Context c, int kind) {
        super(c);
        this.kind = kind;
        line.setStyle(Paint.Style.STROKE);
        line.setStrokeCap(Paint.Cap.ROUND);
        line.setStrokeJoin(Paint.Join.ROUND);
        line.setColor(0xFFFFFFFF);
        setClickable(true);
        setFocusable(true);
    }

    void kind(int k) {
        kind = k;
        invalidate();
    }

    void thumb(Bitmap b) {
        thumb = b;
        if (b != null)
            photo.setShader(new BitmapShader(b, Shader.TileMode.CLAMP, Shader.TileMode.CLAMP));
        invalidate();
    }

    @Override
    protected void drawableStateChanged() {
        super.drawableStateChanged();
        float s = isPressed() ? 0.88f : 1f;
        animate().scaleX(s).scaleY(s).setDuration(90).start();
        invalidate();
    }

    @Override
    protected void onDraw(Canvas c) {
        float w = getWidth(), m = w / 2, u = w / 84f;
        line.setStrokeWidth(4.5f * u);
        if (kind == GALLERY && thumb != null) {
            Matrix t = new Matrix();
            float s = (w - 6 * u) / Math.min(thumb.getWidth(), thumb.getHeight());
            t.setScale(s, s);
            t.postTranslate(m - thumb.getWidth() * s / 2, m - thumb.getHeight() * s / 2);
            photo.getShader().setLocalMatrix(t);
            c.drawCircle(m, m, m - 3 * u, photo);
            line.setStrokeWidth(3.5f * u);
            c.drawCircle(m, m, m - 3 * u, line);
        } else {
            fill.setColor(kind == YES ? 0xFF2E9BFF : isFocused() ? 0x66FFFFFF : 0x38FFFFFF);
            c.drawCircle(m, m, m - 1, fill);
            p.rewind();
            if (kind == SWITCH) {
                r.set(m - 19 * u, m - 19 * u, m + 19 * u, m + 19 * u);
                c.drawArc(r, 200, 130, false, line);
                c.drawArc(r, 20, 130, false, line);
                head(330, 19 * u, m, u);
                head(150, 19 * u, m, u);
            } else if (kind == GALLERY) {
                r.set(m - 20 * u, m - 16 * u, m + 20 * u, m + 16 * u);
                c.drawRoundRect(r, 5 * u, 5 * u, line);
                p.moveTo(m - 13 * u, m + 9 * u);
                p.lineTo(m - 4 * u, m - 2 * u);
                p.lineTo(m + 3 * u, m + 5 * u);
                p.lineTo(m + 8 * u, m);
                p.lineTo(m + 14 * u, m + 8 * u);
            } else if (kind == YES) {
                p.moveTo(m - 16 * u, m + u);
                p.lineTo(m - 5 * u, m + 12 * u);
                p.lineTo(m + 17 * u, m - 12 * u);
            } else {
                p.moveTo(m - 13 * u, m - 13 * u);
                p.lineTo(m + 13 * u, m + 13 * u);
                p.moveTo(m + 13 * u, m - 13 * u);
                p.lineTo(m - 13 * u, m + 13 * u);
            }
            c.drawPath(p, line);
        }
    }

    /** An arrow head at the clockwise end of an arc. */
    private void head(double deg, float rad, float m, float u) {
        double a = Math.toRadians(deg), d = a + Math.PI / 2;
        float x = m + (float) Math.cos(a) * rad, y = m + (float) Math.sin(a) * rad;
        for (int k = -1; k <= 1; k += 2) {
            double b = d + Math.PI + k * 0.75;
            p.moveTo(x, y);
            p.lineTo(x + (float) Math.cos(b) * 11 * u, y + (float) Math.sin(b) * 11 * u);
        }
    }
}
