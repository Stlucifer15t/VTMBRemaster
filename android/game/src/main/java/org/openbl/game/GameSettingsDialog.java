package org.openbl.game;

import android.app.AlertDialog;
import android.app.Dialog;
import android.app.Activity;
import android.content.res.ColorStateList;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.os.Bundle;
import android.view.Gravity;
import android.view.View;
import android.view.Window;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.Switch;
import android.widget.TextView;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.util.ArrayList;
import java.util.Locale;

/** Android widgets over an engine-supplied schema, never a second settings file. */
final class GameSettingsDialog extends Dialog {
    interface Result { void finish(float[] values); }
    private static final int TEXT = SettingsSkin.TEXT;
    private static final int MUTED = SettingsSkin.MUTED, ACCENT = SettingsSkin.ACCENT,
            LINE = SettingsSkin.LINE, GOLD = 0xffb6afa4;
    private static final String[] NAMES = {"", "Input", "Audio", "Video", "Visual effects", "Gameplay", "Touch controls"};
    private final Result result;
    private final JSONArray fields, presets, layoutButtons;
    private final float aspect;
    private TouchLayoutEditor layoutEditor;
    private final ArrayList<Button> categories = new ArrayList<>();
    private LinearLayout content;
    private ScrollView scroller;
    private TextView title;
    private int selected = 3; // Video: the most useful mobile starting point.
    private boolean finished;

    GameSettingsDialog(Activity activity, String schema, Result result) throws JSONException {
        super(activity, R.style.GameSettingsTheme);
        JSONObject root = new JSONObject(schema);
        fields = root.getJSONArray("fields");
        presets = root.getJSONArray("presets");
        layoutButtons = root.optJSONArray("buttons");
        aspect = (float)root.optDouble("aspect", 2);
        this.result = result;
    }

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        Window window = getWindow();
        window.setBackgroundDrawableResource(android.R.color.transparent);
        window.addFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN);
        LinearLayout root = column();
        root.setBackground(new SettingsSkin.Plate(getContext().getResources().getDisplayMetrics().density, false, true));
        root.setPadding(dp(12), dp(8), dp(12), dp(8));
        // Respect notches and gesture/navigation areas without resizing the game surface.
        root.setOnApplyWindowInsetsListener((view, insets) -> {
            view.setPadding(dp(12) + insets.getSystemWindowInsetLeft(), dp(8) + insets.getSystemWindowInsetTop(),
                    dp(12) + insets.getSystemWindowInsetRight(), dp(8) + insets.getSystemWindowInsetBottom());
            return insets;
        });
        LinearLayout header = new LinearLayout(getContext());
        header.setGravity(Gravity.CENTER_VERTICAL);
        title = text("", 22, TEXT);
        title.setTypeface(Typeface.create("serif", Typeface.NORMAL));
        title.setPadding(dp(10), 0, dp(14), dp(4));
        header.addView(title, new LinearLayout.LayoutParams(-2, -2));
        header.addView(ornament(), new LinearLayout.LayoutParams(0, dp(18), 1));
        root.addView(header, new LinearLayout.LayoutParams(-1, -2));
        LinearLayout body = new LinearLayout(getContext());
        root.addView(body, new LinearLayout.LayoutParams(-1, 0, 1));
        ScrollView navigation = new ScrollView(getContext());
        navigation.setFillViewport(true);
        LinearLayout rail = column();
        navigation.addView(rail);
        int railWidth = Math.min(dp(156), getContext().getResources().getDisplayMetrics().widthPixels / 4);
        body.addView(navigation, new LinearLayout.LayoutParams(railWidth, -1));
        for (int tab : new int[]{6, 3, 4, 2, 5, 1}) {
            Button item = button(NAMES[tab], false);
            item.setTextSize(14);
            item.setTag(tab);
            item.setGravity(Gravity.CENTER_VERTICAL | Gravity.START);
            item.setOnClickListener(v -> { selected = tab; render(); });
            rail.addView(item, new LinearLayout.LayoutParams(-1, -2));
            categories.add(item);
        }
        View rule = new View(getContext());
        rule.setBackgroundColor(LINE);
        LinearLayout.LayoutParams ruleSize = new LinearLayout.LayoutParams(1, -1);
        ruleSize.setMargins(dp(8), 0, dp(8), 0);
        body.addView(rule, ruleSize);
        scroller = new ScrollView(getContext());
        scroller.setFillViewport(true);
        content = column();
        scroller.addView(content);
        body.addView(scroller, new LinearLayout.LayoutParams(0, -1, 1));
        LinearLayout footer = new LinearLayout(getContext());
        footer.setGravity(Gravity.END | Gravity.CENTER_VERTICAL);
        footer.addView(ornament(), new LinearLayout.LayoutParams(0, dp(18), 1));
        Button cancel = button("Cancel", false);
        cancel.setOnClickListener(v -> complete(2));
        footer.addView(cancel, new LinearLayout.LayoutParams(-2, -2));
        Button apply = button("Apply", true);
        apply.setOnClickListener(v -> complete(1));
        LinearLayout.LayoutParams applySize = new LinearLayout.LayoutParams(-2, -2);
        applySize.setMargins(dp(12), 0, 0, 0);
        footer.addView(apply, applySize);
        LinearLayout.LayoutParams footerSize = new LinearLayout.LayoutParams(-1, -2);
        footerSize.topMargin = dp(8);
        root.addView(footer, footerSize);
        setContentView(root);
        window.setLayout(-1, -1);
        setOnCancelListener(dialog -> complete(2));
        setOnDismissListener(dialog -> {
            if (layoutEditor != null) layoutEditor.cancel();
            if (!finished) complete(2);
        });
        render();
    }

    private void render() {
        title.setText("Settings  /  " + NAMES[selected]);
        for (Button item : categories) {
            boolean active = (Integer)item.getTag() == selected;
            item.setSelected(active);
            item.setTextColor(SettingsSkin.textColors());
            item.setTypeface(Typeface.SERIF, active ? Typeface.BOLD : Typeface.NORMAL);
        }
        content.removeAllViews();
        scroller.scrollTo(0, 0);
        if (selected == 3) note("Changing resolution or renderer may require a restart. A larger texture cache can speed up return visits.");
        if (selected == 4) note("Choose individual effects here. Selecting a video preset replaces these choices.");
        if (selected == 1) note("These settings affect mouse input. Touch controls stay available.");
        if (selected == 6) note("Swipe sensitivity changes camera turning only. 1.00 is the original speed; a higher value turns faster.");
        for (int i = 0; i < fields.length(); ++i) {
            JSONObject field = fields.optJSONObject(i);
            if (field == null || field.optInt("tab") != selected || field.optBoolean("layout")) continue;
            int kind = field.optInt("kind");
            String label = field.optString("label");
            if (kind == 3) continue; // Native, concise guidance replaces desktop-only notices.
            if (label.equals("Clear cache on OK")) label = "Clear texture cache on Apply";
            LinearLayout row = column();
            row.setPadding(dp(12), dp(8), dp(12), dp(8));
            row.setMinimumHeight(dp(64));
            if (kind == 0) {
                Switch toggle = new Switch(getContext());
                toggle.setText(label);
                toggle.setTextSize(16);
                toggle.setTextColor(TEXT);
                toggle.setTypeface(Typeface.SERIF);
                toggle.setMinHeight(dp(48));
                toggle.setSwitchPadding(dp(20));
                toggle.setSingleLine(false);
                toggle.setThumbTintList(new ColorStateList(new int[][]{new int[]{android.R.attr.state_checked}, new int[]{}},
                        new int[]{0xffc0aba9, MUTED}));
                toggle.setTrackTintList(new ColorStateList(new int[][]{new int[]{android.R.attr.state_checked}, new int[]{}},
                        new int[]{ACCENT, LINE}));
                toggle.setChecked(field.optDouble("value") != 0);
                toggle.setOnCheckedChangeListener((v, checked) -> value(field, checked ? 1 : 0));
                row.addView(toggle, new LinearLayout.LayoutParams(-1, -2));
            } else if (kind == 1) {
                float low = (float)field.optDouble("lo"), high = (float)field.optDouble("hi");
                TextView caption = text(label + "  " + number(field.optDouble("value")), 16, TEXT);
                row.addView(caption);
                SeekBar slider = new SeekBar(getContext());
                slider.setContentDescription(label);
                slider.setMax(1000);
                slider.setProgress(Math.round(((float)field.optDouble("value") - low) / (high - low) * 1000));
                slider.setProgressTintList(ColorStateList.valueOf(ACCENT));
                slider.setThumbTintList(ColorStateList.valueOf(TEXT));
                final String name = label;
                slider.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
                    public void onProgressChanged(SeekBar bar, int progress, boolean fromUser) {
                        if (!fromUser) return;
                        float next = low + (high - low) * progress / 1000f;
                        value(field, next);
                        caption.setText(name + "  " + number(next));
                    }
                    public void onStartTrackingTouch(SeekBar bar) {}
                    public void onStopTrackingTouch(SeekBar bar) {}
                });
                row.addView(slider, new LinearLayout.LayoutParams(-1, dp(48)));
            } else if (kind == 2) {
                row.addView(text(label, 14, GOLD));
                JSONArray choices = field.optJSONArray("choices");
                if (choices == null) continue;
                int current = field.optInt("value");
                Button choice = button(choices.optString(current, "Choose"), false);
                choice.setCompoundDrawablesWithIntrinsicBounds(0, 0, android.R.drawable.arrow_down_float, 0);
                choice.setCompoundDrawableTintList(ColorStateList.valueOf(GOLD));
                choice.setCompoundDrawablePadding(dp(8));
                choice.setGravity(Gravity.CENTER_VERTICAL | Gravity.START);
                String[] labels = new String[choices.length()];
                for (int k = 0; k < labels.length; ++k) labels[k] = choices.optString(k);
                final String name = label;
                choice.setContentDescription(label + ": " + choice.getText());
                choice.setEnabled(labels.length > 0);
                choice.setOnClickListener(v -> styleChoices(new AlertDialog.Builder(getContext(), R.style.SettingsChoiceTheme)
                        .setTitle(name).setSingleChoiceItems(labels, field.optInt("value"), (dialog, index) -> {
                            value(field, index);
                            if (field.optBoolean("preset")) {
                                JSONArray updates = presets.optJSONArray(index);
                                if (updates != null) for (int k = 0; k < updates.length(); ++k) {
                                    JSONArray update = updates.optJSONArray(k);
                                    if (update == null) continue;
                                    for (int f = 0; f < fields.length(); ++f) {
                                        JSONObject target = fields.optJSONObject(f);
                                        if (target != null && target.optInt("id") == update.optInt(0)) value(target, (float)update.optDouble(1));
                                    }
                                }
                                int scrollY = scroller.getScrollY();
                                render();
                                scroller.post(() -> scroller.scrollTo(0, scrollY));
                            } else {
                                choice.setText(labels[index]);
                                choice.setContentDescription(name + ": " + labels[index]);
                            }
                            dialog.dismiss();
                         }).setNegativeButton("Cancel", null).show()));
                row.addView(choice, new LinearLayout.LayoutParams(-1, -2));
            }
            content.addView(row, new LinearLayout.LayoutParams(-1, -2));
            View divider = new View(getContext());
            divider.setBackgroundColor(LINE);
            content.addView(divider, new LinearLayout.LayoutParams(-1, 1));
        }
        if (selected == 6 && layoutButtons != null) {
            Button edit = button("Edit button layout", false);
            edit.setOnClickListener(v -> {
                layoutEditor = new TouchLayoutEditor(getContext(), fields, layoutButtons, aspect);
                layoutEditor.show();
            });
            // The native preview remains optional; the in-game Edit button
            // edits the real controls with drag/pinch and its own Save/Cancel.
            content.addView(edit, new LinearLayout.LayoutParams(-1, -2));
            note("In game, tap Edit to move the real controls, pinch to resize and set opacity. Or use this preview; preview changes require Apply.");
        }
        if (selected == 1) {
            Button keyboard = button("Physical keyboard bindings", false);
            keyboard.setOnClickListener(v -> complete(3));
            content.addView(keyboard, new LinearLayout.LayoutParams(-1, -2));
            note("Opens the original key-binding editor, keeping your unapplied changes.");
        }
    }

    private void complete(int action) {
        if (finished) return;
        finished = true;
        float[] values = new float[action == 2 ? 1 : 1 + fields.length() * 2];
        values[0] = action;
        if (action != 2) for (int i = 0; i < fields.length(); ++i) {
            JSONObject field = fields.optJSONObject(i);
            values[1 + 2*i] = field.optInt("id");
            values[2 + 2*i] = (float)field.optDouble("value");
        }
        result.finish(values);
        dismiss();
    }

    private static void value(JSONObject field, float value) {
        try { field.put("value", value); } catch (JSONException impossible) { throw new IllegalArgumentException(impossible); }
    }
    private String number(double value) { return String.format(Locale.getDefault(), "%.2f", value); }
    private int dp(int value) { return Math.round(value * getContext().getResources().getDisplayMetrics().density); }
    private LinearLayout column() {
        LinearLayout view = new LinearLayout(getContext());
        view.setOrientation(LinearLayout.VERTICAL);
        return view;
    }
    private TextView text(String label, int size, int color) {
        TextView view = new TextView(getContext());
        view.setText(label); view.setTextSize(size); view.setTextColor(color);
        view.setTypeface(Typeface.SERIF);
        view.setSingleLine(false);
        view.setBreakStrategy(android.text.Layout.BREAK_STRATEGY_SIMPLE);
        return view;
    }
    private void note(String label) {
        TextView view = text(label, 14, MUTED);
        view.setPadding(dp(12), dp(8), dp(12), dp(12));
        content.addView(view, new LinearLayout.LayoutParams(-1, -2));
    }
    // A ruled diamond drawn at the available width, without shipping artwork.
    private View ornament() {
        return new View(getContext()) {
            private final Paint ink = new Paint(Paint.ANTI_ALIAS_FLAG);
            @Override protected void onDraw(Canvas canvas) {
                float x = getWidth() * .5f, y = getHeight() * .5f, r = dp(4);
                if (x < 3 * r) return;
                ink.setColor(ACCENT);
                ink.setStrokeWidth(dp(1));
                canvas.drawLine(0, y, x - 2*r, y, ink);
                canvas.drawLine(x + 2*r, y, getWidth(), y, ink);
                ink.setStyle(Paint.Style.STROKE);
                canvas.drawOval(x-r*.65f,y-r*1.6f,x+r*.65f,y-r*.1f,ink);
                canvas.drawLine(x,y-r*.1f,x,y+r*1.7f,ink);
                canvas.drawLine(x-r,y+r*.35f,x+r,y+r*.35f,ink);
            }
        };
    }
    private android.graphics.drawable.Drawable plate(boolean primary) {
        return new SettingsSkin.Plate(getContext().getResources().getDisplayMetrics().density,
                primary, false);
    }
    private void styleChoices(AlertDialog dialog) {
        dialog.getWindow().setBackgroundDrawable(new SettingsSkin.Plate(
                getContext().getResources().getDisplayMetrics().density, false, true));
        dialog.getListView().setSelector(new SettingsSkin.Plate(
                getContext().getResources().getDisplayMetrics().density, true, false));
        Button cancel = dialog.getButton(AlertDialog.BUTTON_NEGATIVE);
        cancel.setTextColor(SettingsSkin.textColors());
        cancel.setTypeface(Typeface.SERIF);
        cancel.setBackground(plate(false));
    }
    private Button button(String label, boolean primary) {
        Button view = new Button(getContext());
        view.setText(label); view.setAllCaps(false); view.setTextSize(16); view.setTextColor(SettingsSkin.textColors());
        view.setTypeface(Typeface.SERIF);
        view.setSingleLine(false);
        view.setMaxLines(Integer.MAX_VALUE);
        view.setHorizontallyScrolling(false);
        view.setBreakStrategy(android.text.Layout.BREAK_STRATEGY_SIMPLE);
        view.setPadding(dp(12), dp(8), dp(12), dp(8));
        view.setMinHeight(dp(48)); view.setMinimumHeight(dp(48));
        view.setBackgroundTintList(null);
        view.setBackground(plate(primary));
        return view;
    }
}
