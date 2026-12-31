package org.openbl.game;

import android.content.res.ColorStateList;
import android.graphics.Canvas;
import android.graphics.ColorFilter;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.PixelFormat;
import android.graphics.Rect;
import android.graphics.Shader;
import android.graphics.drawable.Drawable;

/** Settings-only artwork. No view sizing, input handling or settings values. */
final class SettingsSkin {
    static final int BASE = 0xff0c0909, SURFACE = 0xff171111, TEXT = 0xffe4dbca;
    static final int MUTED = 0xffb0a397, ACCENT = 0xffa51e2d, LINE = 0xff66534b;

    static ColorStateList textColors() {
        return new ColorStateList(new int[][]{{-android.R.attr.state_enabled},
                {android.R.attr.state_pressed}, {android.R.attr.state_selected}, {}},
                new int[]{0xff827b74, 0xffffeee0, 0xffffe3cf, TEXT});
    }

    static final class Plate extends Drawable {
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Path shape = new Path();
        private final float density;
        private final boolean primary, panel;
        private boolean enabled = true, active, pressed;
        private int alpha = 255;

        Plate(float density, boolean primary, boolean panel) {
            this.density = density;
            this.primary = primary;
            this.panel = panel;
        }

        @Override public boolean isStateful() { return !panel; }
        @Override protected boolean onStateChange(int[] state) {
            boolean e = false, a = false, p = false;
            for (int s : state) {
                e |= s == android.R.attr.state_enabled;
                a |= s == android.R.attr.state_selected || s == android.R.attr.state_focused;
                p |= s == android.R.attr.state_pressed;
            }
            if (e == enabled && a == active && p == pressed) return false;
            enabled = e; active = a; pressed = p;
            invalidateSelf();
            return true;
        }

        private void ink(int color, float width) {
            paint.setShader(null);
            paint.setColor(color);
            paint.setAlpha(Math.round((color >>> 24) * alpha / 255f));
            paint.setStrokeWidth(width * density);
        }

        @Override public void draw(Canvas canvas) {
            Rect b = getBounds();
            float d = density, l = b.left + d, t = b.top + d, r = b.right - d, bot = b.bottom - d;
            if (r <= l || bot <= t) return;
            float cut = Math.min(5*d, (bot-t)/5);
            shape.reset();
            shape.moveTo(l+cut,t); shape.lineTo(r-cut,t); shape.lineTo(r,t+cut);
            shape.lineTo(r,bot-cut); shape.lineTo(r-cut,bot); shape.lineTo(l+cut,bot);
            shape.lineTo(l,bot-cut); shape.lineTo(l,t+cut); shape.close();
            canvas.save();
            canvas.clipPath(shape);
            boolean red = !panel && enabled && (pressed || active || primary);
            paint.setStyle(Paint.Style.FILL);
            int top = panel ? 0xff1b1011 : !enabled ? 0xff22201e : pressed ? 0xff6c1821 : red ? 0xff481319 : 0xff27201b;
            int bottom = panel ? BASE : !enabled ? 0xff151312 : red ? 0xff170909 : 0xff0c0a09;
            paint.setShader(new LinearGradient(0,t,0,bot,new int[]{top,bottom},null,Shader.TileMode.CLAMP));
            paint.setAlpha(alpha);
            canvas.drawPath(shape,paint);
            // Fixed fine grain, no bitmap allocation, random source or animation.
            ink(panel ? 0x095c3932 : 0x1479614c, 1);
            for (float y=t+3*d; y<bot; y+=4*d) canvas.drawLine(l,y,r,y,paint);
            paint.setStyle(Paint.Style.STROKE);
            ink(!enabled ? 0xff49413b : red ? 0xffb92d35 : 0xff877369, 1);
            canvas.drawPath(shape,paint);
            ink(red ? 0xff6e1b22 : 0xff3c302a, 1);
            canvas.drawRect(l+3*d,t+3*d,r-3*d,bot-3*d,paint);
            ink(!enabled ? 0xff625950 : red ? 0xffe47167 : 0xffb4a08a, .7f);
            canvas.drawLine(l+cut,t+d,r-cut,t+d,paint);
            // Mirrored corner engraving sits inside the existing button padding.
            if (!panel) for (int x : new int[]{-1,1}) for (int y : new int[]{-1,1}) {
                float cx = x<0 ? l+5*d : r-5*d, cy = y<0 ? t+5*d : bot-5*d;
                canvas.drawLine(cx,cy,cx-x*7*d,cy,paint);
                canvas.drawLine(cx,cy,cx,cy-y*6*d,paint);
                canvas.drawLine(cx-x*2*d,cy,cx-x*6*d,cy-y*4*d,paint);
            }
            canvas.restore();
        }

        @Override public void setAlpha(int value) { alpha = value; invalidateSelf(); }
        @Override public void setColorFilter(ColorFilter filter) { paint.setColorFilter(filter); invalidateSelf(); }
        @Override public int getOpacity() { return PixelFormat.TRANSLUCENT; }
    }

    private SettingsSkin() {}
}
