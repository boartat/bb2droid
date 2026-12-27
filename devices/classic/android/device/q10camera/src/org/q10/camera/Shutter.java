// SPDX-License-Identifier: Apache-2.0
// Copyright The bb2droid Authors
package org.q10.camera;

import android.animation.ValueAnimator;
import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.view.View;

/** The shutter: white for photos, red for video, a red square while recording. */
final class Shutter extends View {
    private final Paint ring = new Paint(Paint.ANTI_ALIAS_FLAG), fill = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF r = new RectF();
    private boolean video;
    private float square;

    Shutter(Context c) {
        super(c);
        ring.setStyle(Paint.Style.STROKE);
        ring.setColor(0xFFFFFFFF);
        setClickable(true);
        setFocusable(true);
    }

    void state(boolean video, boolean recording) {
        this.video = video;
        ValueAnimator a = ValueAnimator.ofFloat(square, recording ? 1 : 0);
        a.setDuration(180);
        a.addUpdateListener(x -> {
            square = (float) x.getAnimatedValue();
            invalidate();
        });
        a.start();
    }

    @Override
    protected void drawableStateChanged() {
        super.drawableStateChanged();
        invalidate();
    }

    @Override
    protected void onDraw(Canvas c) {
        float m = getWidth() / 2f, w = m * 0.09f;
        ring.setStrokeWidth(w);
        ring.setAlpha(isEnabled() ? 255 : 110);
        c.drawCircle(m, m, m - w / 2 - 1, ring);
        fill.setColor(video ? 0xFFFF3B3B : 0xFFFFFFFF);
        if (!isEnabled())
            fill.setAlpha(110);
        float s = m * (isPressed() ? 0.70f : 0.78f) * (1 - 0.46f * square);
        r.set(m - s, m - s, m + s, m + s);
        float round = s * (1 - 0.72f * square);
        c.drawRoundRect(r, round, round, fill);
    }
}
