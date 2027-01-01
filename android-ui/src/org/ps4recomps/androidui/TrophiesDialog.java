// SPDX-License-Identifier: GPL-2.0-or-later
package org.ps4recomps.androidui;

import android.app.Activity;
import android.app.AlertDialog;
import android.graphics.Typeface;
import android.view.Gravity;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;
import org.json.JSONArray;
import org.json.JSONObject;

/**
 * Reusable native Android PS4 Trophy viewer dialog consuming a compact JSON payload
 * produced by the runtime's trophy loader.
 */
public final class TrophiesDialog {
    private TrophiesDialog() {}

    private static int dp(Activity a, float n) {
        return Math.round(n * a.getResources().getDisplayMetrics().density);
    }

    private static int gradeColor(String grade) {
        if ("platinum".equals(grade)) return 0xff8ed6ff;
        if ("gold".equals(grade))     return 0xffe5c158;
        if ("silver".equals(grade))   return 0xffcfd6de;
        return 0xffcd8b5a;
    }

    private static String gradeGlyph(String grade) {
        if ("platinum".equals(grade)) return "\u2605";
        if ("gold".equals(grade))     return "\u25c6";
        if ("silver".equals(grade))   return "\u25c7";
        return "\u25cf";
    }

    public static void show(Activity activity, String trophiesJson, Runnable onClosed) {
        LinearLayout root = new LinearLayout(activity);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(dp(activity, 20), dp(activity, 10), dp(activity, 20), dp(activity, 10));

        String dialogTitle = "Trophies";
        try {
            JSONObject obj = new JSONObject(trophiesJson != null ? trophiesJson : "{}");
            String state = obj.optString("state", "none");
            String title = obj.optString("title", "");
            if (!title.isEmpty()) dialogTitle = title;

            if (!"list".equals(state)) {
                TextView msg = new TextView(activity);
                msg.setTextSize(14);
                msg.setTextColor(NativeDrawerLayout.MUTED);
                int savedCount = obj.optInt("saved_unlocks", 0);
                String note = obj.optString("note", "Trophy pack not extracted yet.");
                if (savedCount > 0) {
                    note += "\n\nUnlocked trophies recorded locally: " + savedCount;
                }
                msg.setText(note);
                root.addView(msg);
            } else {
                int unlocked = obj.optInt("unlocked", 0);
                int total = Math.max(1, obj.optInt("total", 0));
                int pct = obj.optInt("percent", unlocked * 100 / total);

                TextView summary = new TextView(activity);
                summary.setText(String.format(Locale.ROOT, "%d / %d unlocked (%d%%)", unlocked, total, pct));
                summary.setTextSize(15);
                summary.setTypeface(Typeface.DEFAULT_BOLD);
                summary.setTextColor(NativeDrawerLayout.ACCENT);
                root.addView(summary);

                ProgressBar bar = new ProgressBar(activity, null, android.R.attr.progressBarStyleHorizontal);
                bar.setMax(100);
                bar.setProgress(pct);
                LinearLayout.LayoutParams bp = new LinearLayout.LayoutParams(-1, -2);
                bp.topMargin = dp(activity, 4);
                bp.bottomMargin = dp(activity, 12);
                root.addView(bar, bp);

                JSONArray items = obj.optJSONArray("items");
                SimpleDateFormat df = new SimpleDateFormat("d MMM yyyy", Locale.ENGLISH);
                for (int i = 0; items != null && i < items.length(); i++) {
                    JSONObject it = items.optJSONObject(i);
                    if (it == null) continue;
                    boolean isUnlocked = it.optBoolean("unlocked", false);
                    String grade = it.optString("grade", "bronze");
                    String name = it.optString("name", "Trophy");
                    String detail = it.optString("detail", "");
                    long ts = it.optLong("unlock_time", 0L);

                    LinearLayout row = new LinearLayout(activity);
                    row.setOrientation(LinearLayout.HORIZONTAL);
                    row.setGravity(Gravity.CENTER_VERTICAL);
                    row.setPadding(dp(activity, 4), dp(activity, 7), dp(activity, 4), dp(activity, 7));
                    row.setAlpha(isUnlocked ? 1.0f : 0.55f);

                    TextView badge = new TextView(activity);
                    badge.setText(gradeGlyph(grade));
                    badge.setTextSize(16);
                    badge.setTextColor(gradeColor(grade));
                    badge.setGravity(Gravity.CENTER);
                    LinearLayout.LayoutParams gp = new LinearLayout.LayoutParams(dp(activity, 24), dp(activity, 24));
                    gp.rightMargin = dp(activity, 10);
                    row.addView(badge, gp);

                    LinearLayout col = new LinearLayout(activity);
                    col.setOrientation(LinearLayout.VERTICAL);

                    TextView nameView = new TextView(activity);
                    nameView.setText(isUnlocked ? (name + "  \u2713") : name);
                    nameView.setTextSize(14);
                    nameView.setTypeface(Typeface.DEFAULT_BOLD);
                    nameView.setTextColor(isUnlocked ? NativeDrawerLayout.TEXT : NativeDrawerLayout.MUTED);
                    col.addView(nameView);

                    String sub = detail;
                    if (isUnlocked && ts > 0) {
                        String day = df.format(new Date(ts * 1000L));
                        sub = sub.isEmpty() ? ("Unlocked " + day) : (sub + " \u00b7 " + day);
                    }
                    if (!sub.isEmpty()) {
                        TextView subView = new TextView(activity);
                        subView.setText(sub);
                        subView.setTextSize(12);
                        subView.setTextColor(NativeDrawerLayout.MUTED);
                        col.addView(subView);
                    }

                    row.addView(col, new LinearLayout.LayoutParams(0, -2, 1f));
                    root.addView(row);
                }
            }
        } catch (Exception e) {
            TextView err = new TextView(activity);
            err.setText("Unable to load trophies: " + e.getMessage());
            err.setTextColor(NativeDrawerLayout.MUTED);
            root.addView(err);
        }

        ScrollView scroll = new ScrollView(activity);
        scroll.addView(root);

        AlertDialog dialog = new AlertDialog.Builder(activity, android.R.style.Theme_DeviceDefault_Dialog_Alert)
            .setTitle(dialogTitle)
            .setView(scroll)
            .setPositiveButton("Close", null)
            .create();
        SettingsDialogBuilder.attachPadKeys(dialog);
        dialog.setOnDismissListener(d -> { if (onClosed != null) onClosed.run(); });
        dialog.show();
    }
}
