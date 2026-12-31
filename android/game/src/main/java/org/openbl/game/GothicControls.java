package org.openbl.game;

import android.content.Context;
import android.content.res.ColorStateList;
import android.graphics.Canvas;
import android.graphics.ColorFilter;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.PixelFormat;
import android.graphics.Rect;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.RippleDrawable;

/** Shared visual skin only. No sizing, event handling or settings state. */
final class GothicControls {
    static final int BASE = 0xff0d0f12, SURFACE = 0xff171a1f, TEXT = 0xffddd9d1;
    static final int MUTED = 0xffa09c98, ACCENT = 0xff8b2736, LINE = 0xff55514d;

    static ColorStateList textColors() {
        return new ColorStateList(new int[][]{
                {-android.R.attr.state_enabled}, {android.R.attr.state_pressed}, {}},
                new int[]{0xff737376, 0xffeee6df, TEXT});
    }

    static RippleDrawable background(Context context, int fill, int edge) {
        float density = context.getResources().getDisplayMetrics().density;
        return new RippleDrawable(ColorStateList.valueOf(0x248b2736),
                new Plate(density, fill, edge), new Plate(density, 0xffffffff, 0xffffffff));
    }

    static final class Plate extends Drawable {
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Path outline = new Path();
        private final float density;
        private final int fill, edge;
        private boolean enabled = true, pressed, selected, focused;
        private int alpha = 255;

        Plate(float density, int fill, int edge) {
            this.density = density;
            this.fill = fill;
            this.edge = edge;
        }

        @Override protected void onBoundsChange(Rect bounds) {
            float inset = .5f * density;
            float l = bounds.left + inset, t = bounds.top + inset;
            float r = bounds.right - inset, b = bounds.bottom - inset;
            float cut = Math.min(4 * density, Math.min(r-l, b-t) / 4);
            outline.reset();
            outline.moveTo(l+cut, t); outline.lineTo(r-cut, t);
            outline.lineTo(r, t+cut); outline.lineTo(r, b-cut);
            outline.lineTo(r-cut, b); outline.lineTo(l+cut, b);
            outline.lineTo(l, b-cut); outline.lineTo(l, t+cut); outline.close();
        }

        @Override public boolean isStateful() { return true; }
        @Override protected boolean onStateChange(int[] states) {
            boolean nextEnabled = false, nextPressed = false, nextSelected = false, nextFocused = false;
            for (int state : states) {
                if (state == android.R.attr.state_enabled) nextEnabled = true;
                if (state == android.R.attr.state_pressed) nextPressed = true;
                if (state == android.R.attr.state_selected) nextSelected = true;
                if (state == android.R.attr.state_focused) nextFocused = true;
            }
            if (enabled == nextEnabled && pressed == nextPressed && selected == nextSelected && focused == nextFocused)
                return false;
            enabled = nextEnabled; pressed = nextPressed; selected = nextSelected; focused = nextFocused;
            invalidateSelf();
            return true;
        }

        private void ink(int color) {
            paint.setColor(color);
            paint.setAlpha(Math.round(((color >>> 24) & 255) * alpha / 255f));
        }

        @Override public void draw(Canvas canvas) {
            Rect r = getBounds();
            canvas.save();
            canvas.clipPath(outline);
            paint.setStyle(Paint.Style.FILL);
            ink(!enabled ? 0xff15171b : pressed ? 0xff321c24 : fill);
            canvas.drawPath(outline, paint);
            paint.setStyle(Paint.Style.STROKE); paint.setStrokeWidth(density);
            ink(!enabled ? 0xff36383c : pressed ? ACCENT : edge);
            canvas.drawPath(outline, paint);
            // Metal bevels remain deliberately quiet; no animated outer glow.
            ink(enabled ? 0x706f6961 : 0x403f4145);
            canvas.drawLine(r.left+5*density, r.top+1.5f*density, r.right-5*density, r.top+1.5f*density, paint);
            ink(0xb006080b);
            canvas.drawLine(r.left+5*density, r.bottom-1.5f*density, r.right-5*density, r.bottom-1.5f*density, paint);
            if (enabled && (selected || focused)) {
                ink(0xffac2f3e); paint.setStrokeWidth(2*density);
                canvas.drawLine(r.left+2*density, r.top+7*density, r.left+2*density, r.bottom-7*density, paint);
            }
            canvas.restore();
        }

        @Override public void setAlpha(int value) { alpha = value; invalidateSelf(); }
        @Override public void setColorFilter(ColorFilter filter) { paint.setColorFilter(filter); invalidateSelf(); }
        @Override public int getOpacity() { return PixelFormat.TRANSLUCENT; }
    }

    private GothicControls() {}
}
