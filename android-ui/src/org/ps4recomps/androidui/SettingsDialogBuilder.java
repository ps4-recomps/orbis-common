// SPDX-License-Identifier: GPL-2.0-or-later
package org.ps4recomps.androidui;

import android.app.Activity;
import android.app.AlertDialog;
import android.graphics.Typeface;
import android.graphics.drawable.ColorDrawable;
import android.graphics.drawable.StateListDrawable;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.Switch;
import android.widget.TextView;
import java.util.LinkedHashMap;
import java.util.Map;

/**
 * Reusable dark-themed native Android settings dialog builder for ps4-recomps games.
 * Supports toggles, single-choice option rows, section headers, and gamepad A/B navigation.
 */
public final class SettingsDialogBuilder {
    public interface OnSave {
        void onSaved(Map<String, String> changes, boolean needsRestart);
    }

    private final Activity activity;
    private final String title;
    private final LinearLayout container;
    private final Map<String, String> pending = new LinkedHashMap<>();
    private final Map<String, Boolean> restartKeys = new LinkedHashMap<>();
    private final Map<String, String> initialValues = new LinkedHashMap<>();

    public SettingsDialogBuilder(Activity activity, String title) {
        this.activity = activity;
        this.title = title;
        this.container = new LinearLayout(activity);
        this.container.setOrientation(LinearLayout.VERTICAL);
        this.container.setPadding(dp(20), dp(8), dp(20), dp(12));
    }

    public SettingsDialogBuilder addNote(String text) {
        TextView tv = new TextView(activity);
        tv.setText(text);
        tv.setTextSize(13);
        tv.setTextColor(NativeDrawerLayout.MUTED);
        tv.setPadding(dp(4), dp(4), dp(4), dp(10));
        container.addView(tv, matchWrap());
        return this;
    }

    public SettingsDialogBuilder addSection(String heading) {
        TextView tv = new TextView(activity);
        tv.setText(heading.toUpperCase(java.util.Locale.ROOT));
        tv.setTextSize(11);
        tv.setTextColor(NativeDrawerLayout.ACCENT);
        tv.setTypeface(Typeface.DEFAULT_BOLD);
        tv.setLetterSpacing(0.14f);
        tv.setPadding(dp(4), dp(14), dp(4), dp(4));
        container.addView(tv, matchWrap());
        return this;
    }

    public SettingsDialogBuilder addToggle(String key, String label, String subtitle,
                                           boolean currentValue, boolean needsRestart) {
        initialValues.put(key, currentValue ? "1" : "0");
        if (needsRestart) restartKeys.put(key, Boolean.TRUE);

        LinearLayout row = makeRow();
        LinearLayout texts = makeTextColumn(label, subtitle);
        Switch sw = new Switch(activity);
        sw.setChecked(currentValue);
        sw.setFocusable(false);
        sw.setOnCheckedChangeListener((btn, checked) -> pending.put(key, checked ? "1" : "0"));

        row.addView(texts, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        row.addView(sw, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT,
                                                      ViewGroup.LayoutParams.WRAP_CONTENT));
        row.setOnClickListener(v -> sw.setChecked(!sw.isChecked()));
        container.addView(row, matchWrap());
        return this;
    }

    public SettingsDialogBuilder addChoice(String key, String label, String subtitle,
                                           String[] values, String[] labels,
                                           String currentValue, boolean needsRestart) {
        initialValues.put(key, currentValue);
        if (needsRestart) restartKeys.put(key, Boolean.TRUE);

        int idx = 0;
        for (int i = 0; i < values.length; i++) {
            if (values[i].equals(currentValue)) {
                idx = i;
                break;
            }
        }
        final int[] selectedIndex = {idx};

        LinearLayout row = makeRow();
        LinearLayout texts = makeTextColumn(label, subtitle);
        TextView valueView = new TextView(activity);
        valueView.setText(labels[idx]);
        valueView.setTextSize(14);
        valueView.setTextColor(NativeDrawerLayout.ACCENT);
        valueView.setPadding(dp(12), 0, dp(4), 0);

        row.addView(texts, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        row.addView(valueView, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT,
                                                             ViewGroup.LayoutParams.WRAP_CONTENT));
        row.setOnClickListener(v -> {
            AlertDialog picker = new AlertDialog.Builder(activity, android.R.style.Theme_DeviceDefault_Dialog_Alert)
                .setTitle(label)
                .setSingleChoiceItems(labels, selectedIndex[0], (d, which) -> {
                    selectedIndex[0] = which;
                    valueView.setText(labels[which]);
                    pending.put(key, values[which]);
                    d.dismiss();
                })
                .setNegativeButton("Cancel", null)
                .create();
            attachPadKeys(picker);
            picker.show();
        });
        container.addView(row, matchWrap());
        return this;
    }

    public void show(OnSave onSave, Runnable onDismiss) {
        ScrollView scroll = new ScrollView(activity);
        scroll.addView(container);

        AlertDialog dialog = new AlertDialog.Builder(activity, android.R.style.Theme_DeviceDefault_Dialog_Alert)
            .setTitle(title)
            .setView(scroll)
            .setNegativeButton("Cancel", null)
            .setPositiveButton("Apply", (d, which) -> {
                Map<String, String> changed = new LinkedHashMap<>();
                boolean restart = false;
                for (Map.Entry<String, String> e : pending.entrySet()) {
                    String orig = initialValues.get(e.getKey());
                    if (!e.getValue().equals(orig)) {
                        changed.put(e.getKey(), e.getValue());
                        if (Boolean.TRUE.equals(restartKeys.get(e.getKey()))) restart = true;
                    }
                }
                if (onSave != null && !changed.isEmpty()) {
                    onSave.onSaved(changed, restart);
                }
            })
            .create();

        attachPadKeys(dialog);
        if (onDismiss != null) {
            dialog.setOnDismissListener(d -> onDismiss.run());
        }
        dialog.show();
    }

    public static void attachPadKeys(AlertDialog dialog) {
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
    }

    private LinearLayout makeRow() {
        LinearLayout row = new LinearLayout(activity);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(dp(8), dp(10), dp(8), dp(10));
        row.setMinimumHeight(dp(48));
        row.setFocusable(true);
        row.setClickable(true);
        StateListDrawable bg = new StateListDrawable();
        bg.addState(new int[]{android.R.attr.state_focused}, new ColorDrawable(0x33c6ad76));
        bg.addState(new int[]{android.R.attr.state_pressed}, new ColorDrawable(0x44c6ad76));
        bg.addState(new int[]{}, new ColorDrawable(0));
        row.setBackground(bg);
        return row;
    }

    private LinearLayout makeTextColumn(String label, String subtitle) {
        LinearLayout col = new LinearLayout(activity);
        col.setOrientation(LinearLayout.VERTICAL);
        TextView t = new TextView(activity);
        t.setText(label);
        t.setTextSize(15);
        t.setTextColor(NativeDrawerLayout.TEXT);
        col.addView(t);
        if (subtitle != null && !subtitle.isEmpty()) {
            TextView sub = new TextView(activity);
            sub.setText(subtitle);
            sub.setTextSize(12);
            sub.setTextColor(NativeDrawerLayout.MUTED);
            col.addView(sub);
        }
        return col;
    }

    private LinearLayout.LayoutParams matchWrap() {
        return new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
    }

    private int dp(float n) {
        return Math.round(n * activity.getResources().getDisplayMetrics().density);
    }
}
