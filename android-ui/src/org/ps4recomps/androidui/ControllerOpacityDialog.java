// SPDX-License-Identifier: GPL-2.0-or-later
package org.ps4recomps.androidui;

import android.app.Activity;
import android.app.AlertDialog;
import android.view.KeyEvent;
import android.view.View;
import android.view.Window;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.SeekBar;
import android.widget.TextView;

/**
 * Undimmed opacity slider dialog that previews TouchControllerOverlay live over the game.
 */
public final class ControllerOpacityDialog {
    private static final int STEP = 5;

    private final Activity activity;
    private final TouchControllerOverlay overlay;
    private final Runnable onClosed;

    public ControllerOpacityDialog(Activity activity, TouchControllerOverlay overlay, Runnable onClosed) {
        this.activity = activity;
        this.overlay = overlay;
        this.onClosed = onClosed;
    }

    private int dp(float n) {
        return Math.round(n * activity.getResources().getDisplayMetrics().density);
    }

    private static String label(int percent) {
        return "Opacity: " + percent + " %";
    }

    public void show() {
        final int min = TouchControllerOverlay.OPACITY_MIN;
        final int max = TouchControllerOverlay.OPACITY_MAX;

        LinearLayout box = new LinearLayout(activity);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(dp(24), dp(10), dp(24), dp(6));

        final TextView value = new TextView(activity);
        value.setTextSize(15);
        value.setText(label(overlay.getOpacityPercent()));
        box.addView(value);

        final SeekBar bar = new SeekBar(activity);
        bar.setMax((max - min) / STEP);
        bar.setProgress((overlay.getOpacityPercent() - min) / STEP);
        bar.setKeyProgressIncrement(1);
        bar.setPadding(bar.getPaddingLeft(), dp(12), bar.getPaddingRight(), dp(12));
        bar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override
            public void onProgressChanged(SeekBar seekBar, int progress, boolean fromUser) {
                overlay.setOpacityPercent(min + progress * STEP);
                value.setText(label(overlay.getOpacityPercent()));
            }
            @Override public void onStartTrackingTouch(SeekBar seekBar) {}
            @Override public void onStopTrackingTouch(SeekBar seekBar) {}
        });
        box.addView(bar, new LinearLayout.LayoutParams(-1, -2));

        TextView note = new TextView(activity);
        note.setTextSize(13);
        note.setAlpha(0.75f);
        note.setText("Faint buttons still work. The layout editor always shows controls at 100%.");
        box.addView(note);

        final AlertDialog dialog = new AlertDialog.Builder(activity, android.R.style.Theme_DeviceDefault_Dialog_Alert)
            .setTitle("Controller opacity")
            .setView(box)
            .setNeutralButton("Reset", null)
            .setPositiveButton("Close", null)
            .create();

        dialog.setOnKeyListener((d, code, e) -> {
            if (code == KeyEvent.KEYCODE_BUTTON_B || e.getScanCode() == 305) {
                if (e.getAction() == KeyEvent.ACTION_UP) dialog.dismiss();
                return true;
            }
            if (code == KeyEvent.KEYCODE_BUTTON_A || e.getScanCode() == 304) {
                View f = dialog.getCurrentFocus();
                if (e.getAction() == KeyEvent.ACTION_UP && f != null) f.performClick();
                return true;
            }
            return false;
        });

        dialog.setOnDismissListener(d -> {
            if (onClosed != null) onClosed.run();
        });

        dialog.show();
        Window window = dialog.getWindow();
        if (window != null) {
            window.clearFlags(WindowManager.LayoutParams.FLAG_DIM_BEHIND);
            int screenW = activity.getResources().getDisplayMetrics().widthPixels;
            window.setLayout(Math.min(dp(380), Math.round(screenW * 0.9f)),
                             WindowManager.LayoutParams.WRAP_CONTENT);
        }

        Button reset = dialog.getButton(AlertDialog.BUTTON_NEUTRAL);
        if (reset != null) {
            reset.setAllCaps(false);
            reset.setOnClickListener(v -> bar.setProgress((max - min) / STEP));
        }
        bar.requestFocus();
    }
}
