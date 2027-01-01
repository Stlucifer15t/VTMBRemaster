package org.openbl.game;

import android.app.Activity;
import android.app.AlertDialog;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Insets;
import android.graphics.Rect;
import android.os.Build;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.Switch;
import android.widget.TextView;
import android.widget.SeekBar;
import android.view.KeyEvent;
import android.os.Looper;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.Robolectric;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.annotation.Config;
import org.robolectric.annotation.GraphicsMode;
import org.robolectric.shadows.ShadowAlertDialog;
import java.util.concurrent.atomic.AtomicReference;
import java.io.File;
import java.io.FileOutputStream;
import static org.junit.Assert.*;
import static org.robolectric.Shadows.shadowOf;

/** Host-side Android widget tests; no SDL, native libraries or game files run. */
@RunWith(RobolectricTestRunner.class)
@Config(sdk = {26, 35}, qualifiers = "w800dp-h360dp-land")
public class GameSettingsDialogTest {
    private static final String SCHEMA = "{\"fields\":["
        + "{\"id\":300,\"tab\":3,\"kind\":0,\"label\":\"Show FPS\",\"value\":0},"
        + "{\"id\":301,\"tab\":3,\"kind\":2,\"label\":\"Renderer\",\"value\":0,\"choices\":[\"OpenGL ES\",\"Vulkan\"]},"
        + "{\"id\":302,\"tab\":3,\"kind\":2,\"label\":\"Preset\",\"value\":0,\"preset\":true,\"choices\":[\"Low\",\"High\"]},"
        + "{\"id\":400,\"tab\":4,\"kind\":0,\"label\":\"Bloom\",\"value\":0},"
        + "{\"id\":503,\"tab\":5,\"kind\":2,\"label\":\"Crosshair shape\",\"value\":0,\"choices\":[\"Automatic\",\"Dot\",\"Plus (+)\",\"Dash (-)\",\"Ring\",\"Cross (X)\",\"Off\"]},"
        + "{\"id\":504,\"tab\":5,\"kind\":2,\"label\":\"Crosshair color\",\"value\":0,\"choices\":[\"Automatic\",\"White\",\"Red\",\"Green\",\"Cyan\",\"Gold\",\"Magenta\"]},"
        + "{\"id\":200,\"tab\":2,\"kind\":1,\"label\":\"Volume\",\"value\":0.5,\"lo\":0,\"hi\":1},"
        + "{\"id\":600,\"tab\":6,\"kind\":1,\"label\":\"Swipe sensitivity\",\"value\":1,\"lo\":0.25,\"hi\":4}"
        + "],\"presets\":[[[400,0]],[[400,1]]]}";

    private GameSettingsDialog open(AtomicReference<float[]> result) throws Exception {
        Activity activity = Robolectric.buildActivity(Activity.class).setup().get();
        GameSettingsDialog dialog = new GameSettingsDialog(activity, SCHEMA, result::set);
        dialog.show();
        return dialog;
    }
    private TextView find(View root, String label) {
        if (root instanceof TextView && ((TextView)root).getText().toString().equals(label)) return (TextView)root;
        if (root instanceof ViewGroup) {
            ViewGroup group = (ViewGroup)root;
            for (int i = 0; i < group.getChildCount(); ++i) {
                TextView match = find(group.getChildAt(i), label);
                if (match != null) return match;
            }
        }
        return null;
    }
    private TextView get(GameSettingsDialog dialog, String label) {
        TextView view = find(dialog.getWindow().getDecorView(), label);
        assertNotNull(label, view);
        return view;
    }
    private float value(float[] result, int id) {
        for (int i = 1; i + 1 < result.length; i += 2) if (result[i] == id) return result[i+1];
        throw new AssertionError("Missing field " + id);
    }

    @Test public void cancelDropsWidgetEdits() throws Exception {
        AtomicReference<float[]> result = new AtomicReference<>();
        GameSettingsDialog dialog = open(result);
        ((Switch)get(dialog, "Show FPS")).setChecked(true);
        assertNull(result.get());
        get(dialog, "Cancel").performClick();
        assertArrayEquals(new float[]{2}, result.get(), 0);
        assertFalse(dialog.isShowing());
    }

    @Test @Config(sdk = {26, 28, 30, 34, 35})
    public void settingsUseTheEntireWindowAfterRegainingFocus() throws Exception {
        GameSettingsDialog dialog = open(new AtomicReference<>());
        Window window = dialog.getWindow();
        dialog.onWindowFocusChanged(false);
        dialog.onWindowFocusChanged(true);
        WindowManager.LayoutParams params = window.getAttributes();
        assertFalse(window.isFloating());
        assertEquals(ViewGroup.LayoutParams.MATCH_PARENT, params.width);
        assertEquals(ViewGroup.LayoutParams.MATCH_PARENT, params.height);
        assertNotEquals(0, params.flags & WindowManager.LayoutParams.FLAG_FULLSCREEN);
        if (Build.VERSION.SDK_INT >= 30) {
            assertEquals(0, params.getFitInsetsTypes());
            assertEquals(WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS, params.layoutInDisplayCutoutMode);
        } else {
            if (Build.VERSION.SDK_INT >= 28) {
                assertEquals(WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES, params.layoutInDisplayCutoutMode);
            }
            int flags = window.getDecorView().getSystemUiVisibility();
            assertNotEquals(0, flags & View.SYSTEM_UI_FLAG_HIDE_NAVIGATION);
            assertNotEquals(0, flags & View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
        }
        dialog.dismiss();
    }

    // A dialog measured on the host can have no attached window origin. Use the
    // actual child positions relative to the decor drawn into the test bitmap.
    private Rect boundsInDecor(View decor, View child) {
        Rect rect = new Rect(0, 0, child.getWidth(), child.getHeight());
        assertFalse("Unmeasured control", rect.isEmpty());
        ((ViewGroup)decor).offsetDescendantRectToMyCoords(child, rect);
        return rect;
    }

    @Test @Config(sdk = {34, 35}, qualifiers = "w800dp-h360dp-land-xxhdpi")
    @GraphicsMode(GraphicsMode.Mode.NATIVE)
    public void cutoutInsetsMoveControlsWithoutShrinkingThePlate() throws Exception {
        GameSettingsDialog dialog = open(new AtomicReference<>());
        Window window = dialog.getWindow();
        View decor = window.getDecorView();
        ViewGroup content = window.findViewById(android.R.id.content);
        View panel = content.getChildAt(0);
        int width = 2400, height = 1080, cut = 136;
        int padding = Math.round(12 * panel.getResources().getDisplayMetrics().density);
        for (int left : new int[]{cut, 0}) {
            int right = cut - left;
            WindowInsets insets = new WindowInsets.Builder()
                    .setInsets(WindowInsets.Type.displayCutout(), Insets.of(left, 0, right, 0))
                    .setInsets(WindowInsets.Type.mandatorySystemGestures(), Insets.of(0, 0, 0, 12))
                    .build();
            panel.dispatchApplyWindowInsets(insets);
            panel.dispatchApplyWindowInsets(insets); // Repeated dispatch must not accumulate padding.
            decor.measure(View.MeasureSpec.makeMeasureSpec(width, View.MeasureSpec.EXACTLY),
                    View.MeasureSpec.makeMeasureSpec(height, View.MeasureSpec.EXACTLY));
            decor.layout(0, 0, width, height);
            assertEquals(new Rect(0, 0, width, height), boundsInDecor(decor, panel));
            assertEquals(padding + left, panel.getPaddingLeft());
            assertEquals(padding + right, panel.getPaddingRight());
            Rect video = boundsInDecor(decor, get(dialog, "Video"));
            Rect apply = boundsInDecor(decor, get(dialog, "Apply"));
            assertTrue("Video inside left cutout: " + video, video.left >= left + padding);
            assertTrue("Apply inside right cutout: " + apply, apply.right <= width - right - padding);
            assertTrue("Apply inside gesture area: " + apply, apply.bottom <= height - 12);
            if (left == cut) {
                Bitmap image = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888);
                decor.draw(new Canvas(image));
                assertEquals(255, android.graphics.Color.alpha(image.getPixel(0, height / 2)));
                assertEquals(255, android.graphics.Color.alpha(image.getPixel(width - 1, height / 2)));
                File output = new File("build/reports/native-settings-cutout-" + Build.VERSION.SDK_INT + ".png");
                assertTrue(output.getParentFile().isDirectory() || output.getParentFile().mkdirs());
                try (FileOutputStream stream = new FileOutputStream(output)) {
                    assertTrue(image.compress(Bitmap.CompressFormat.PNG, 100, stream));
                }
            }
        }
        dialog.dismiss();
    }

    @Test @GraphicsMode(GraphicsMode.Mode.NATIVE)
    public void gothicSkinHasDistinctStatesWithoutChangingBounds() {
        GothicControls.Plate skin = new GothicControls.Plate(1, GothicControls.SURFACE, GothicControls.LINE);
        skin.setBounds(0, 0, 100, 48);
        Bitmap image = Bitmap.createBitmap(100, 48, Bitmap.Config.ARGB_8888);
        Canvas canvas = new Canvas(image);
        skin.setState(new int[]{android.R.attr.state_enabled});
        skin.draw(canvas);
        int normal = image.getPixel(50, 24);
        int normalEdge = image.getPixel(2, 24);
        assertEquals(GothicControls.SURFACE, normal);
        skin.setState(new int[]{android.R.attr.state_enabled, android.R.attr.state_pressed});
        skin.draw(canvas);
        assertNotEquals(normal, image.getPixel(50, 24));
        skin.setState(new int[]{android.R.attr.state_enabled, android.R.attr.state_selected});
        skin.draw(canvas);
        assertEquals(normal, image.getPixel(50, 24));
        assertNotEquals(normalEdge, image.getPixel(2, 24));
        skin.setState(new int[]{});
        skin.draw(canvas);
        assertNotEquals(normal, image.getPixel(50, 24));
        assertEquals(new android.graphics.Rect(0, 0, 100, 48), skin.getBounds());
        assertTrue(skin.isStateful());
        assertEquals(0, android.graphics.Color.alpha(image.getPixel(0, 0)));
    }

    @Test public void applyReturnsDraftAndChoice() throws Exception {
        AtomicReference<float[]> result = new AtomicReference<>();
        GameSettingsDialog dialog = open(result);
        ((Switch)get(dialog, "Show FPS")).setChecked(true);
        get(dialog, "OpenGL ES").performClick();
        AlertDialog choices = ShadowAlertDialog.getLatestAlertDialog();
        choices.getListView().performItemClick(null, 1, 1);
        assertEquals("Vulkan", get(dialog, "Vulkan").getText().toString());
        get(dialog, "Apply").performClick();
        assertEquals(1, result.get()[0], 0);
        assertEquals(1, value(result.get(), 300), 0);
        assertEquals(1, value(result.get(), 301), 0);
    }

    @Test public void crosshairChoicesAreIndependentAndOnlyAppliedOnConfirmation() throws Exception {
        for (boolean apply : new boolean[]{false, true}) {
            AtomicReference<float[]> result = new AtomicReference<>();
            GameSettingsDialog dialog = open(result);
            get(dialog, "Gameplay").performClick();
            assertEquals("Crosshair shape: Automatic", get(dialog, "Automatic").getContentDescription());
            get(dialog, "Automatic").performClick();
            ShadowAlertDialog.getLatestAlertDialog().getListView().performItemClick(null, 2, 2);
            assertEquals("Crosshair color: Automatic", get(dialog, "Automatic").getContentDescription());
            get(dialog, "Automatic").performClick();
            ShadowAlertDialog.getLatestAlertDialog().getListView().performItemClick(null, 4, 4);
            get(dialog, "Video").performClick();
            get(dialog, "Gameplay").performClick();
            get(dialog, "Plus (+)");
            get(dialog, "Cyan");
            assertNull(result.get());
            get(dialog, apply ? "Apply" : "Cancel").performClick();
            if (apply) {
                assertEquals(2, value(result.get(), 503), 0);
                assertEquals(4, value(result.get(), 504), 0);
            } else assertArrayEquals(new float[]{2}, result.get(), 0);
        }
    }

    @Test @GraphicsMode(GraphicsMode.Mode.NATIVE)
    public void settingsOnlyPlateHasDistinctStatesAndUnchangedBounds() {
        SettingsSkin.Plate skin = new SettingsSkin.Plate(1, false, false);
        skin.setBounds(0, 0, 160, 48);
        Bitmap image = Bitmap.createBitmap(160, 48, Bitmap.Config.ARGB_8888);
        Canvas canvas = new Canvas(image);
        skin.setState(new int[]{android.R.attr.state_enabled});
        skin.draw(canvas);
        int normal = image.getPixel(80, 24);
        skin.setState(new int[]{android.R.attr.state_enabled, android.R.attr.state_selected});
        skin.draw(canvas);
        int selected = image.getPixel(80, 24);
        assertNotEquals(normal, selected);
        skin.setState(new int[]{android.R.attr.state_enabled, android.R.attr.state_pressed});
        skin.draw(canvas);
        assertNotEquals(normal, image.getPixel(80, 24));
        assertNotEquals(selected, image.getPixel(80, 24));
        skin.setState(new int[]{});
        skin.draw(canvas);
        assertNotEquals(selected, image.getPixel(80, 24));
        assertEquals(new android.graphics.Rect(0, 0, 160, 48), skin.getBounds());
        assertTrue(skin.isStateful());
        assertEquals(0, android.graphics.Color.alpha(image.getPixel(0, 0)));
    }

    @Test public void choiceCancelKeepsDraftAndResultPending() throws Exception {
        AtomicReference<float[]> result = new AtomicReference<>();
        GameSettingsDialog dialog = open(result);
        get(dialog, "OpenGL ES").performClick();
        AlertDialog choices = ShadowAlertDialog.getLatestAlertDialog();
        assertTrue(choices.getWindow().getDecorView().getBackground() instanceof SettingsSkin.Plate);
        choices.getButton(AlertDialog.BUTTON_NEGATIVE).performClick();
        assertNull(result.get());
        get(dialog, "OpenGL ES");
        get(dialog, "Apply").performClick();
        assertEquals(0, value(result.get(), 301), 0);
    }

    @Test public void presetUpdatesOtherCategoryAndManualChangesWin() throws Exception {
        AtomicReference<float[]> result = new AtomicReference<>();
        GameSettingsDialog dialog = open(result);
        assertTrue(get(dialog, "Video").isSelected());
        get(dialog, "Settings  /  Video");
        get(dialog, "Low").performClick();
        ShadowAlertDialog.getLatestAlertDialog().getListView().performItemClick(null, 1, 1);
        get(dialog, "Visual effects").performClick();
        assertFalse(get(dialog, "Video").isSelected());
        assertTrue(get(dialog, "Visual effects").isSelected());
        get(dialog, "Settings  /  Visual effects");
        Switch bloom = (Switch)get(dialog, "Bloom");
        assertTrue(bloom.isChecked());
        bloom.setChecked(false);
        get(dialog, "Apply").performClick();
        assertEquals(1, value(result.get(), 302), 0);
        assertEquals(0, value(result.get(), 400), 0);
    }

    @Test public void keyboardEditorKeepsDraftAndDismissCancels() throws Exception {
        AtomicReference<float[]> result = new AtomicReference<>();
        GameSettingsDialog dialog = open(result);
        ((Switch)get(dialog, "Show FPS")).setChecked(true);
        get(dialog, "Input").performClick();
        get(dialog, "Physical keyboard bindings").performClick();
        assertEquals(3, result.get()[0], 0);
        assertEquals(1, value(result.get(), 300), 0);
        dialog = open(result);
        dialog.cancel();
        // Android posts cancel/dismiss listeners to the UI message queue.
        shadowOf(Looper.getMainLooper()).idle();
        assertArrayEquals(new float[]{2}, result.get(), 0);
    }

    @Test @GraphicsMode(GraphicsMode.Mode.NATIVE)
    public void landscapePreview() throws Exception {
        GameSettingsDialog dialog = open(new AtomicReference<>());
        View root = dialog.getWindow().getDecorView();
        int width = Math.round(800 * root.getResources().getDisplayMetrics().density);
        int height = Math.round(360 * root.getResources().getDisplayMetrics().density);
        root.measure(View.MeasureSpec.makeMeasureSpec(width, View.MeasureSpec.EXACTLY),
                View.MeasureSpec.makeMeasureSpec(height, View.MeasureSpec.EXACTLY));
        root.layout(0, 0, width, height);
        Bitmap image = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888);
        root.draw(new Canvas(image));
        File output = new File("build/reports/native-settings-" + android.os.Build.VERSION.SDK_INT + ".png");
        assertTrue(output.getParentFile().isDirectory() || output.getParentFile().mkdirs());
        try (FileOutputStream stream = new FileOutputStream(output)) {
            assertTrue(image.compress(Bitmap.CompressFormat.PNG, 100, stream));
        }
        assertTrue(get(dialog, "Apply") instanceof Button);
        assertTrue(get(dialog, "Show FPS") instanceof Switch);
        dialog.dismiss();
    }

    private SeekBar seekBar(View root) {
        if (root instanceof SeekBar) return (SeekBar)root;
        if (root instanceof ViewGroup) for (int i = 0; i < ((ViewGroup)root).getChildCount(); ++i) {
            SeekBar child = seekBar(((ViewGroup)root).getChildAt(i));
            if (child != null) return child;
        }
        return null;
    }
    @Test public void swipeSensitivityCanBeIncreased() throws Exception {
        AtomicReference<float[]> result = new AtomicReference<>();
        GameSettingsDialog dialog = open(result);
        get(dialog, "Touch controls").performClick();
        SeekBar slider = seekBar(dialog.getWindow().getDecorView());
        assertNotNull(slider);
        slider.onKeyDown(KeyEvent.KEYCODE_DPAD_RIGHT, new KeyEvent(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_DPAD_RIGHT));
        get(dialog, "Apply").performClick();
        assertTrue(value(result.get(), 600) > 1);
    }

    @Test @Config(qualifiers = "w640dp-h320dp-land")
    public void longLabelsGrowInsteadOfClipping() throws Exception {
        Activity activity = Robolectric.buildActivity(Activity.class).setup().get();
        android.content.res.Configuration config = new android.content.res.Configuration(activity.getResources().getConfiguration());
        config.fontScale = 1.5f;
        activity.getResources().updateConfiguration(config, activity.getResources().getDisplayMetrics());
        String longLabel = "Very long renderer description with compatibility and restart information";
        String schema = SCHEMA.replace("OpenGL ES", longLabel);
        GameSettingsDialog dialog = new GameSettingsDialog(activity, schema, values -> {});
        dialog.show();
        View root = dialog.getWindow().getDecorView();
        float density = activity.getResources().getDisplayMetrics().density;
        int width = Math.round(640*density), height = Math.round(320*density);
        root.measure(View.MeasureSpec.makeMeasureSpec(width,View.MeasureSpec.EXACTLY),
                View.MeasureSpec.makeMeasureSpec(height,View.MeasureSpec.EXACTLY));
        root.layout(0,0,width,height);
        for (String name : new String[]{longLabel,"Touch controls","Visual effects","Cancel","Apply"}) {
            TextView view = get(dialog,name);
            assertNotNull(name,view.getLayout());
            assertTrue(name + " text clipped vertically", view.getHeight() - view.getCompoundPaddingTop() -
                    view.getCompoundPaddingBottom() >= view.getLayout().getHeight());
            assertEquals(name + " ellipsized",0,view.getLayout().getEllipsisCount(view.getLineCount()-1));
            int[] location = new int[2]; view.getLocationInWindow(location);
            assertTrue(name + " outside width",location[0] + view.getWidth() <= width);
        }
        dialog.dismiss();
    }
}
