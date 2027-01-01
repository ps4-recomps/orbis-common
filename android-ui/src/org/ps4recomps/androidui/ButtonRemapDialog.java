// SPDX-License-Identifier: GPL-2.0-or-later
package org.ps4recomps.androidui;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.SharedPreferences;
import android.graphics.drawable.ColorDrawable;
import android.graphics.drawable.StateListDrawable;
import android.view.Gravity;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import java.util.LinkedHashMap;
import java.util.Map;

/**
 * Physical gamepad button remapping dialog for ps4-recomps.
 * Stores changes in SharedPreferences ("cross=circle,circle=cross") and applies live via callback.
 * Does not affect the on-screen touch controller or analog sticks.
 */
public final class ButtonRemapDialog {
    public static final String PREF_KEY = "pad_remap";

    public static final String[] BUTTONS = {
        "cross", "circle", "square", "triangle",
        "l1", "r1", "l2", "r2", "l3", "r3",
        "options", "touchpad", "up", "down", "left", "right"
    };

    private static final String[] LABELS = {
        "Cross", "Circle", "Square", "Triangle",
        "L1", "R1", "L2", "R2", "L3", "R3",
        "Options", "Touchpad", "D-pad Up", "D-pad Down", "D-pad Left", "D-pad Right"
    };

    public interface OnRemapChanged {
        void onRemapChanged(String remapSpec);
    }

    private final Activity activity;
    private final SharedPreferences prefs;
    private final OnRemapChanged listener;
    private final Runnable onClosed;
    private final TextView[] rows = new TextView[BUTTONS.length];

    public ButtonRemapDialog(Activity activity, String prefsName,
                             OnRemapChanged listener, Runnable onClosed) {
        this.activity = activity;
        this.prefs = activity.getSharedPreferences(prefsName, Activity.MODE_PRIVATE);
        this.listener = listener;
        this.onClosed = onClosed;
    }

    public static String loadSpec(SharedPreferences prefs) {
        return format(parse(prefs.getString(PREF_KEY, "")));
    }

    public static String summary(SharedPreferences prefs) {
        int n = parse(prefs.getString(PREF_KEY, "")).size();
        return n == 0 ? "Default" : (n == 1 ? "1 button changed" : n + " buttons changed");
    }

    public static Map<String, String> parse(String spec) {
        Map<String, String> out = new LinkedHashMap<>();
        if (spec == null || spec.isEmpty()) return out;
        for (String part : spec.split(",")) {
            String[] kv = part.split("=");
            if (kv.length == 2 && isValid(kv[0], false) && isValid(kv[1], true) && !kv[0].equals(kv[1])) {
                out.put(kv[0], kv[1]);
            }
        }
        return out;
    }

    public static String format(Map<String, String> map) {
        StringBuilder sb = new StringBuilder();
        for (String b : BUTTONS) {
            String to = map.get(b);
            if (to != null && !to.equals(b)) {
                if (sb.length() > 0) sb.append(',');
                sb.append(b).append('=').append(to);
            }
        }
        return sb.toString();
    }

    private static boolean isValid(String name, boolean allowNone) {
        if (allowNone && "none".equals(name)) return true;
        for (String b : BUTTONS) if (b.equals(name)) return true;
        return false;
    }

    private static String labelOf(String name) {
        for (int i = 0; i < BUTTONS.length; i++) {
            if (BUTTONS[i].equals(name)) return LABELS[i];
        }
        return "None";
    }

    private int dp(float n) {
        return Math.round(n * activity.getResources().getDisplayMetrics().density);
    }

    private void save(Map<String, String> map) {
        String spec = format(map);
        prefs.edit().putString(PREF_KEY, spec).apply();
        if (listener != null) listener.onRemapChanged(spec);
    }

    private void refreshRows() {
        Map<String, String> map = parse(prefs.getString(PREF_KEY, ""));
        for (int i = 0; i < rows.length; i++) {
            String to = map.get(BUTTONS[i]);
            boolean changed = to != null;
            rows[i].setText(LABELS[i] + "  \u2192  " + (changed ? labelOf(to) : LABELS[i]));
            rows[i].setTextColor(changed ? NativeDrawerLayout.ACCENT : NativeDrawerLayout.TEXT);
        }
    }

    private void pickTarget(final int index) {
        final String from = BUTTONS[index];
        Map<String, String> map = parse(prefs.getString(PREF_KEY, ""));
        String cur = map.containsKey(from) ? map.get(from) : from;

        final String[] names = new String[BUTTONS.length + 1];
        final String[] labels = new String[names.length];
        int checked = 0;
        for (int i = 0; i < names.length; i++) {
            names[i] = i < BUTTONS.length ? BUTTONS[i] : "none";
            labels[i] = labelOf(names[i]);
            if (names[i].equals(cur)) checked = i;
        }

        AlertDialog picker = new AlertDialog.Builder(activity, android.R.style.Theme_DeviceDefault_Dialog_Alert)
            .setTitle(LABELS[index] + " sends")
            .setSingleChoiceItems(labels, checked, (d, which) -> {
                Map<String, String> updated = parse(prefs.getString(PREF_KEY, ""));
                if (names[which].equals(from)) updated.remove(from);
                else updated.put(from, names[which]);
                save(updated);
                refreshRows();
                d.dismiss();
            })
            .setNegativeButton("Cancel", null)
            .create();
        SettingsDialogBuilder.attachPadKeys(picker);
        picker.show();
    }

    private TextView buildRow(final int index) {
        TextView t = new TextView(activity);
        t.setTextSize(15);
        t.setPadding(dp(12), dp(10), dp(12), dp(10));
        t.setMinHeight(dp(48));
        t.setGravity(Gravity.CENTER_VERTICAL);
        t.setFocusable(true);
        t.setClickable(true);
        t.setOnClickListener(v -> pickTarget(index));
        StateListDrawable bg = new StateListDrawable();
        bg.addState(new int[]{android.R.attr.state_focused}, new ColorDrawable(0x33c6ad76));
        bg.addState(new int[]{android.R.attr.state_pressed}, new ColorDrawable(0x44c6ad76));
        bg.addState(new int[]{}, new ColorDrawable(0));
        t.setBackground(bg);
        return t;
    }

    public void show() {
        LinearLayout box = new LinearLayout(activity);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(dp(16), dp(6), dp(16), dp(8));

        TextView note = new TextView(activity);
        note.setTextSize(13);
        note.setTextColor(NativeDrawerLayout.MUTED);
        note.setPadding(dp(12), 0, dp(12), dp(8));
        note.setText("What each physical gamepad button sends to the game. Applies immediately; touch controls and sticks are unchanged.");
        box.addView(note);

        for (int i = 0; i < rows.length; i++) {
            rows[i] = buildRow(i);
            box.addView(rows[i], new LinearLayout.LayoutParams(-1, -2));
        }
        refreshRows();

        ScrollView scroll = new ScrollView(activity);
        scroll.addView(box);

        AlertDialog dialog = new AlertDialog.Builder(activity, android.R.style.Theme_DeviceDefault_Dialog_Alert)
            .setTitle("Remap gamepad buttons")
            .setView(scroll)
            .setNeutralButton("Reset to default", null)
            .setPositiveButton("Close", null)
            .create();
        SettingsDialogBuilder.attachPadKeys(dialog);
        dialog.setOnDismissListener(d -> { if (onClosed != null) onClosed.run(); });
        dialog.show();

        Button reset = dialog.getButton(AlertDialog.BUTTON_NEUTRAL);
        if (reset != null) {
            reset.setAllCaps(false);
            reset.setOnClickListener(v -> {
                save(new LinkedHashMap<>());
                refreshRows();
            });
        }
        rows[0].requestFocus();
    }
}
