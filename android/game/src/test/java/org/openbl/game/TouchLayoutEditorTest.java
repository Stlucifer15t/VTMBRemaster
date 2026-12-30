package org.openbl.game;

import android.app.Activity;
import android.os.Looper;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.TextView;
import org.json.JSONArray;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.Robolectric;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.annotation.Config;
import static org.junit.Assert.*;
import static org.robolectric.Shadows.shadowOf;

@RunWith(RobolectricTestRunner.class)
@Config(sdk = {26, 35}, qualifiers = "w800dp-h360dp-land")
public class TouchLayoutEditorTest {
    private JSONArray fields() throws Exception {
        return new JSONArray("[{\"id\":1000,\"value\":-1},{\"id\":1001,\"value\":-1},"
                + "{\"id\":1002,\"value\":1},{\"id\":1003,\"value\":1}]");
    }
    private TouchLayoutEditor open(JSONArray fields) throws Exception {
        Activity activity = Robolectric.buildActivity(Activity.class).setup().get();
        JSONArray buttons = new JSONArray("[{\"id\":1000,\"label\":\"Attack\",\"x\":0.5,\"y\":0.5,\"radius\":0.1}]");
        TouchLayoutEditor dialog = new TouchLayoutEditor(activity, fields, buttons, 2.22f);
        dialog.show();
        View root = dialog.getWindow().getDecorView();
        int w = Math.round(800 * root.getResources().getDisplayMetrics().density);
        int h = Math.round(360 * root.getResources().getDisplayMetrics().density);
        root.measure(View.MeasureSpec.makeMeasureSpec(w, View.MeasureSpec.EXACTLY),
                View.MeasureSpec.makeMeasureSpec(h, View.MeasureSpec.EXACTLY));
        root.layout(0, 0, w, h);
        return dialog;
    }
    private View find(View root, String label) {
        if (root instanceof TextView && ((TextView)root).getText().toString().equals(label)) return root;
        if (root instanceof TouchLayoutEditor.Preview && label.equals("preview")) return root;
        if (root instanceof ViewGroup) for (int i = 0; i < ((ViewGroup)root).getChildCount(); ++i) {
            View found = find(((ViewGroup)root).getChildAt(i), label); if (found != null) return found;
        }
        return null;
    }
    private View get(TouchLayoutEditor dialog, String label) {
        View found = find(dialog.getWindow().getDecorView(), label); assertNotNull(label, found); return found;
    }
    private void drag(TouchLayoutEditor dialog) {
        View preview = get(dialog, "preview");
        float x = preview.getWidth()*.5f, y = preview.getHeight()*.5f;
        for (int action : new int[]{MotionEvent.ACTION_DOWN, MotionEvent.ACTION_MOVE, MotionEvent.ACTION_UP}) {
            MotionEvent event = MotionEvent.obtain(0, 10, action, action == MotionEvent.ACTION_DOWN ? x : x + preview.getWidth()*.15f, y, 0);
            preview.onTouchEvent(event); event.recycle();
        }
    }
    @Test public void dragChangesDraftAndCancelRestoresIt() throws Exception {
        JSONArray fields = fields();
        TouchLayoutEditor dialog = open(fields);
        drag(dialog);
        assertTrue(fields.getJSONObject(0).getDouble("value") > .5);
        get(dialog, "Cancel").performClick();
        // onDismiss restores the snapshot after Android delivers the queued callback.
        shadowOf(Looper.getMainLooper()).idle();
        assertEquals(-1, fields.getJSONObject(0).getDouble("value"), 0);
    }
    @Test public void useLayoutKeepsDraftAndResetRestoresDefaults() throws Exception {
        JSONArray fields = fields();
        TouchLayoutEditor dialog = open(fields);
        drag(dialog);
        get(dialog, "Use layout").performClick();
        assertTrue(fields.getJSONObject(0).getDouble("value") > .5);
        dialog = open(fields);
        get(dialog, "Reset this button").performClick();
        get(dialog, "Use layout").performClick();
        assertEquals(-1, fields.getJSONObject(0).getDouble("value"), 0);
        assertEquals(1, fields.getJSONObject(2).getDouble("value"), 0);
        assertEquals(1, fields.getJSONObject(3).getDouble("value"), 0);
    }
}
