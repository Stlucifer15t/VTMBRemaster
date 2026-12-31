package org.openbl.game;

import android.app.AlertDialog;
import android.app.Dialog;
import android.content.Context;
import android.content.res.ColorStateList;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.os.Bundle;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.TextView;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;
import java.util.Locale;

/** A non-gameplay preview: drag controls without firing or moving the player. */
final class TouchLayoutEditor extends Dialog {
    private static final int BASE = GothicControls.BASE, SURFACE = GothicControls.SURFACE, TEXT = GothicControls.TEXT;
    private static final int MUTED = GothicControls.MUTED, ACCENT = GothicControls.ACCENT;
    private final JSONArray fields, buttons;
    private final float aspect;
    private final float[] original;
    private int selected;
    private boolean accepted, updating;
    private Preview preview;
    private Button selection;
    private TextView sizeLabel, opacityLabel;
    private SeekBar size, opacity;

    TouchLayoutEditor(Context context, JSONArray fields, JSONArray buttons, float aspect) {
        super(context, R.style.GameSettingsTheme);
        this.fields = fields; this.buttons = buttons; this.aspect = Math.max(1, aspect);
        original = new float[buttons.length() * 4];
        for (int b = 0; b < buttons.length(); ++b)
            for (int p = 0; p < 4; ++p) original[b*4+p] = get(b, p);
    }

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN);
        LinearLayout root = column();
        root.setBackgroundColor(BASE);
        root.setPadding(dp(20), dp(8), dp(20), dp(12));
        LinearLayout top = new LinearLayout(getContext());
        top.setGravity(Gravity.CENTER_VERTICAL);
        TextView title = label("Button layout", 22);
        title.setTypeface(Typeface.create("serif", Typeface.NORMAL));
        top.addView(title, new LinearLayout.LayoutParams(0, -2, 1));
        Button cancel = button("Cancel");
        cancel.setOnClickListener(v -> cancel());
        top.addView(cancel, new LinearLayout.LayoutParams(dp(100), dp(48)));
        Button use = button("Use layout");
        use.setBackground(GothicControls.background(getContext(), 0xff291a21, GothicControls.LINE));
        use.setOnClickListener(v -> { accepted = true; dismiss(); });
        top.addView(use, new LinearLayout.LayoutParams(dp(128), dp(48)));
        root.addView(top, new LinearLayout.LayoutParams(-1, dp(52)));
        LinearLayout body = new LinearLayout(getContext());
        preview = new Preview(getContext());
        body.addView(preview, new LinearLayout.LayoutParams(0, -1, 1));
        ScrollView scroll = new ScrollView(getContext());
        LinearLayout tools = column();
        tools.setPadding(dp(16), 0, 0, 0);
        scroll.addView(tools);
        body.addView(scroll, new LinearLayout.LayoutParams(dp(200), -1));
        selection = button("");
        selection.setContentDescription("Select button to edit");
        selection.setOnClickListener(v -> {
            String[] names = new String[buttons.length()];
            for (int b = 0; b < names.length; ++b) names[b] = buttons.optJSONObject(b).optString("label");
            new AlertDialog.Builder(getContext()).setTitle("Edit button").setSingleChoiceItems(names, selected, (dialog, index) -> {
                selected = index; updateTools(); preview.invalidate(); dialog.dismiss();
            }).setNegativeButton("Cancel", null).show();
        });
        tools.addView(selection, new LinearLayout.LayoutParams(-1, dp(48)));
        sizeLabel = label("", 14); tools.addView(sizeLabel);
        size = slider(120, () -> set(selected, 2, .6f + size.getProgress() * .01f));
        size.setContentDescription("Button size");
        tools.addView(size, new LinearLayout.LayoutParams(-1, dp(48)));
        opacityLabel = label("", 14); tools.addView(opacityLabel);
        opacity = slider(85, () -> set(selected, 3, .15f + opacity.getProgress() * .01f));
        opacity.setContentDescription("Button opacity");
        tools.addView(opacity, new LinearLayout.LayoutParams(-1, dp(48)));
        Button reset = button("Reset this button");
        reset.setOnClickListener(v -> { reset(selected); updateTools(); preview.invalidate(); });
        tools.addView(reset, new LinearLayout.LayoutParams(-1, dp(48)));
        Button all = button("Reset all buttons");
        all.setOnClickListener(v -> new AlertDialog.Builder(getContext()).setTitle("Reset button layout?")
                .setMessage("Restore all button positions, sizes and opacity in this draft.")
                .setNegativeButton("Cancel", null).setPositiveButton("Reset", (dialog, which) -> {
                    for (int b = 0; b < buttons.length(); ++b) reset(b);
                    updateTools(); preview.invalidate();
                }).show());
        tools.addView(all, new LinearLayout.LayoutParams(-1, dp(48)));
        root.addView(body, new LinearLayout.LayoutParams(-1, 0, 1));
        TextView hint = label("Drag a button in the preview. Use layout keeps the draft; Apply saves it. Movement stays floating.", 12);
        hint.setTextColor(MUTED);
        root.addView(hint, new LinearLayout.LayoutParams(-1, -2));
        setContentView(root);
        getWindow().setLayout(-1, -1);
        setOnDismissListener(dialog -> {
            if (!accepted) for (int b = 0; b < buttons.length(); ++b)
                for (int p = 0; p < 4; ++p) set(b, p, original[b*4+p]);
        });
        updateTools();
    }

    private JSONObject field(int b, int property) {
        int id = buttons.optJSONObject(b).optInt("id") + property;
        for (int i = 0; i < fields.length(); ++i) {
            JSONObject f = fields.optJSONObject(i);
            if (f != null && f.optInt("id") == id) return f;
        }
        throw new IllegalArgumentException("Missing layout field " + id);
    }
    private float get(int b, int property) { return (float)field(b, property).optDouble("value"); }
    private void set(int b, int property, float value) {
        try { field(b, property).put("value", value); } catch (JSONException e) { throw new IllegalArgumentException(e); }
    }
    private void reset(int b) { set(b, 0, -1); set(b, 1, -1); set(b, 2, 1); set(b, 3, 1); }
    private void updateTools() {
        updating = true;
        selection.setText(buttons.optJSONObject(selected).optString("label"));
        size.setProgress(Math.round((get(selected, 2) - .6f) * 100));
        opacity.setProgress(Math.round((get(selected, 3) - .15f) * 100));
        sizeLabel.setText(String.format(Locale.getDefault(), "Size %d%%", Math.round(get(selected, 2) * 100)));
        opacityLabel.setText(String.format(Locale.getDefault(), "Opacity %d%%", Math.round(get(selected, 3) * 100)));
        updating = false;
    }
    private SeekBar slider(int maximum, Runnable update) {
        SeekBar slider = new SeekBar(getContext());
        slider.setMax(maximum);
        slider.setProgressTintList(ColorStateList.valueOf(ACCENT));
        slider.setThumbTintList(ColorStateList.valueOf(TEXT));
        slider.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            public void onProgressChanged(SeekBar view, int progress, boolean fromUser) {
                if (!fromUser || updating) return;
                update.run(); updateTools(); preview.invalidate();
            }
            public void onStartTrackingTouch(SeekBar view) {}
            public void onStopTrackingTouch(SeekBar view) {}
        });
        return slider;
    }
    private int dp(int n) { return Math.round(n * getContext().getResources().getDisplayMetrics().density); }
    private LinearLayout column() {
        LinearLayout layout = new LinearLayout(getContext()); layout.setOrientation(LinearLayout.VERTICAL); return layout;
    }
    private TextView label(String text, int size) {
        TextView view = new TextView(getContext()); view.setText(text); view.setTextSize(size); view.setTextColor(TEXT); return view;
    }
    private Button button(String text) {
        Button button = new Button(getContext()); button.setText(text); button.setTextColor(GothicControls.textColors()); button.setAllCaps(false);
        int l = button.getPaddingLeft(), t = button.getPaddingTop(), r = button.getPaddingRight(), b = button.getPaddingBottom();
        button.setBackgroundTintList(null);
        button.setBackground(GothicControls.background(getContext(), SURFACE, GothicControls.LINE));
        button.setPadding(l, t, r, b);
        return button;
    }

    final class Preview extends View {
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Path outline = new Path();
        private final RectF screen = new RectF();
        private boolean dragging;
        private float offsetX, offsetY;
        Preview(Context context) { super(context); setContentDescription("Button layout preview. Select a button, then drag it to move."); }
        private void fit() {
            float w = Math.min(getWidth() - dp(12), (getHeight() - dp(12)) * aspect);
            float h = w / aspect;
            screen.set((getWidth()-w)*.5f, (getHeight()-h)*.5f, (getWidth()+w)*.5f, (getHeight()+h)*.5f);
        }
        private float radius(int b) { return Math.min(.25f, (float)buttons.optJSONObject(b).optDouble("radius") * get(b, 2)); }
        private float x(int b) {
            float value = get(b, 0); if (value < 0) value = (float)buttons.optJSONObject(b).optDouble("x");
            float r = radius(b) / aspect; return Math.max(r, Math.min(1-r, value));
        }
        private float y(int b) {
            float value = get(b, 1); if (value < 0) value = (float)buttons.optJSONObject(b).optDouble("y");
            float r = radius(b); return Math.max(r, Math.min(1-r, value));
        }
        @Override protected void onDraw(Canvas canvas) {
            fit();
            paint.setStyle(Paint.Style.FILL); paint.setColor(0xff101215); canvas.drawRect(screen, paint);
            paint.setColor(0xff55565b); paint.setTextSize(dp(12)); paint.setTextAlign(Paint.Align.CENTER);
            canvas.drawText("Game screen", screen.centerX(), screen.centerY(), paint);
            for (int b = 0; b < buttons.length(); ++b) {
                float cx = screen.left + x(b) * screen.width(), cy = screen.top + y(b) * screen.height();
                float r = radius(b) * screen.height();
                float w = .78f*r, h = .75f*r, cut = .22f*r;
                outline.reset(); outline.moveTo(cx-w+cut, cy-h); outline.lineTo(cx+w-cut, cy-h);
                outline.lineTo(cx+w, cy-h+cut); outline.lineTo(cx+w, cy+h-cut);
                outline.lineTo(cx+w-cut, cy+h); outline.lineTo(cx-w+cut, cy+h);
                outline.lineTo(cx-w, cy+h-cut); outline.lineTo(cx-w, cy-h+cut); outline.close();
                paint.setStyle(Paint.Style.FILL); paint.setColor(SURFACE);
                paint.setAlpha(Math.round(get(b, 3) * 255)); canvas.drawPath(outline, paint);
                paint.setStyle(Paint.Style.STROKE); paint.setStrokeWidth(dp(1));
                paint.setColor(GothicControls.LINE); paint.setAlpha(Math.round(get(b, 3)*255));
                canvas.drawPath(outline, paint);
                if (b == selected) {
                    paint.setColor(ACCENT); paint.setStrokeWidth(dp(2));
                    canvas.drawLine(cx-w*.45f, cy+h-dp(2), cx+w*.45f, cy+h-dp(2), paint);
                }
                paint.setAlpha(255); paint.setStyle(Paint.Style.FILL);
                String label = buttons.optJSONObject(b).optString("label");
                if (label.length() > 5) label = label.substring(0, 4);
                paint.setColor(TEXT); paint.setTextSize(Math.min(dp(11), r*.65f));
                canvas.drawText(label, cx, cy - (paint.ascent()+paint.descent())*.5f, paint);
            }
        }
        @Override public boolean onTouchEvent(MotionEvent event) {
            fit(); if (screen.width() <= 0 || screen.height() <= 0) return false;
            float nx = (event.getX()-screen.left)/screen.width(), ny = (event.getY()-screen.top)/screen.height();
            switch (event.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                dragging = false;
                float nearest = Float.MAX_VALUE;
                for (int b = 0; b < buttons.length(); ++b) {
                    float distance = (float)Math.hypot((nx-x(b))*screen.width(), (ny-y(b))*screen.height());
                    if (distance <= Math.max(dp(16), radius(b)*screen.height()) && distance < nearest) {
                        nearest = distance; selected = b; dragging = true;
                    }
                }
                if (dragging) { offsetX = x(selected)-nx; offsetY = y(selected)-ny; updateTools(); invalidate(); }
                return true;
            case MotionEvent.ACTION_MOVE:
                if (dragging && event.getPointerCount() == 1) {
                    float r = radius(selected);
                    set(selected, 0, Math.max(r/aspect, Math.min(1-r/aspect, nx+offsetX)));
                    set(selected, 1, Math.max(r, Math.min(1-r, ny+offsetY)));
                    invalidate();
                }
                return true;
            case MotionEvent.ACTION_UP:
                dragging = false; performClick(); return true;
            case MotionEvent.ACTION_CANCEL:
            case MotionEvent.ACTION_POINTER_DOWN:
                dragging = false; return true;
            default: return true;
            }
        }
        @Override public boolean performClick() { super.performClick(); return true; }
    }
}
