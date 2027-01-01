package org.openbl.game;

import android.app.Dialog;
import android.content.Context;
import android.graphics.Insets;
import android.graphics.drawable.ColorDrawable;
import android.os.Build;
import android.view.DisplayCutout;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;

/** The settings panels own their own window. Keep the SDL surface at its current size. */
abstract class SettingsPanelDialog extends Dialog {
    SettingsPanelDialog(Context context) {
        super(context, R.style.GameSettingsTheme);
    }

    protected final void setPanel(View panel, int background) {
        Window window = getWindow();
        // The engraved plate has transparent corners. Give the entire window
        // an opaque backing, including the space around a landscape cutout.
        window.setBackgroundDrawable(new ColorDrawable(background));
        window.addFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN | WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN);
        WindowManager.LayoutParams params = window.getAttributes();
        if (Build.VERSION.SDK_INT >= 30) {
            window.setDecorFitsSystemWindows(false);
            params.setFitInsetsTypes(0);
            params.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS;
        } else if (Build.VERSION.SDK_INT >= 28) {
            params.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
        }
        window.setAttributes(params);

        // Inset controls only. Always start from the original padding when
        // the phone turns over or a transient system bar appears.
        int left = panel.getPaddingLeft(), top = panel.getPaddingTop();
        int right = panel.getPaddingRight(), bottom = panel.getPaddingBottom();
        panel.setOnApplyWindowInsetsListener((view, insets) -> {
            if (Build.VERSION.SDK_INT >= 30) {
                Insets safe = insets.getInsets(WindowInsets.Type.displayCutout() | WindowInsets.Type.systemBars()
                        | WindowInsets.Type.mandatorySystemGestures());
                view.setPadding(left + safe.left, top + safe.top, right + safe.right, bottom + safe.bottom);
            } else {
                int l = insets.getSystemWindowInsetLeft(), t = insets.getSystemWindowInsetTop();
                int r = insets.getSystemWindowInsetRight(), b = insets.getSystemWindowInsetBottom();
                if (Build.VERSION.SDK_INT >= 28) {
                    DisplayCutout cutout = insets.getDisplayCutout();
                    if (cutout != null) {
                        l = Math.max(l, cutout.getSafeInsetLeft());
                        t = Math.max(t, cutout.getSafeInsetTop());
                        r = Math.max(r, cutout.getSafeInsetRight());
                        b = Math.max(b, cutout.getSafeInsetBottom());
                    }
                }
                view.setPadding(left + l, top + t, right + r, bottom + b);
            }
            return insets;
        });
        int fill = ViewGroup.LayoutParams.MATCH_PARENT;
        setContentView(panel, new ViewGroup.LayoutParams(fill, fill));
        window.setLayout(fill, fill);
        if (Build.VERSION.SDK_INT < 30) hideBars();
    }

    @Override public void onAttachedToWindow() {
        super.onAttachedToWindow();
        hideBars();
        getWindow().getDecorView().requestApplyInsets();
    }

    @Override public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) hideBars(); // Returning from a choice list or the layout editor.
    }

    private void hideBars() {
        if (Build.VERSION.SDK_INT >= 30) {
            WindowInsetsController controller = getWindow().getInsetsController();
            if (controller != null) {
                controller.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                controller.hide(WindowInsets.Type.systemBars());
            }
        } else {
            getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                    | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                    | View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                    | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
        }
    }
}
