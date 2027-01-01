// SPDX-License-Identifier: GPL-2.0-or-later
package org.ps4recomps.androidui;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.net.Uri;
import android.os.Handler;
import android.os.Looper;
import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import org.json.JSONArray;
import org.json.JSONObject;

/**
 * Reusable GitHub Releases update checker for ps4-recomps Android ports.
 */
public final class AppUpdateDialog {
    private AppUpdateDialog() {}

    public static void check(Activity activity, String githubRepo, String currentVersion, Runnable onClosed) {
        final Handler main = new Handler(Looper.getMainLooper());
        final AlertDialog checking = new AlertDialog.Builder(activity, android.R.style.Theme_DeviceDefault_Dialog_Alert)
            .setTitle("Checking for updates")
            .setMessage("Contacting GitHub Releases for " + githubRepo + "\u2026")
            .setCancelable(true)
            .create();
        checking.show();

        new Thread(() -> {
            String title = "Up to date";
            String message;
            String downloadUrl = null;
            try {
                HttpURLConnection conn = (HttpURLConnection)
                    new URL("https://api.github.com/repos/" + githubRepo + "/releases/latest").openConnection();
                conn.setConnectTimeout(12000);
                conn.setReadTimeout(15000);
                conn.setRequestProperty("Accept", "application/vnd.github+json");
                conn.setRequestProperty("User-Agent", "ps4-recomps-android");
                try {
                    int code = conn.getResponseCode();
                    if (code != 200) throw new Exception("GitHub API HTTP " + code);
                    ByteArrayOutputStream out = new ByteArrayOutputStream();
                    try (InputStream in = conn.getInputStream()) {
                        byte[] buf = new byte[16384];
                        int n;
                        while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
                    }
                    JSONObject rel = new JSONObject(new String(out.toByteArray(), StandardCharsets.UTF_8));
                    String tag = rel.optString("tag_name", "");
                    String htmlUrl = rel.optString("html_url", "https://github.com/" + githubRepo + "/releases");
                    String apkUrl = null;
                    JSONArray assets = rel.optJSONArray("assets");
                    for (int i = 0; assets != null && i < assets.length(); i++) {
                        JSONObject a = assets.optJSONObject(i);
                        if (a != null && a.optString("name", "").endsWith(".apk")) {
                            apkUrl = a.optString("browser_download_url", null);
                            break;
                        }
                    }
                    if (compareSemver(tag, currentVersion) > 0) {
                        title = "Update available: " + tag;
                        String body = rel.optString("body", "").trim();
                        if (body.length() > 500) body = body.substring(0, 500) + "\u2026";
                        message = "Installed: v" + stripV(currentVersion) + "\nLatest: " + tag
                            + (body.isEmpty() ? "" : "\n\n" + body);
                        downloadUrl = apkUrl != null ? apkUrl : htmlUrl;
                    } else {
                        message = "You are on the latest release (v" + stripV(currentVersion) + ").";
                    }
                } finally {
                    conn.disconnect();
                }
            } catch (Exception e) {
                title = "Update check failed";
                message = e.getMessage() != null ? e.getMessage() : e.toString();
            }

            final String finalTitle = title;
            final String finalMsg = message;
            final String finalUrl = downloadUrl;
            main.post(() -> {
                try { if (checking.isShowing()) checking.dismiss(); } catch (Exception ignored) {}
                if (activity.isFinishing() || activity.isDestroyed()) return;
                AlertDialog.Builder b = new AlertDialog.Builder(activity, android.R.style.Theme_DeviceDefault_Dialog_Alert)
                    .setTitle(finalTitle)
                    .setMessage(finalMsg)
                    .setNegativeButton("Close", null);
                if (finalUrl != null) {
                    b.setPositiveButton("Download", (d, w) -> {
                        try {
                            activity.startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(finalUrl)));
                        } catch (Exception ignored) {}
                    });
                }
                AlertDialog dlg = b.create();
                SettingsDialogBuilder.attachPadKeys(dlg);
                dlg.setOnDismissListener(d -> { if (onClosed != null) onClosed.run(); });
                dlg.show();
            });
        }, "App-updater").start();
    }

    private static String stripV(String v) {
        if (v == null) return "0.0.0";
        v = v.trim();
        return (v.startsWith("v") || v.startsWith("V")) ? v.substring(1) : v;
    }

    static int compareSemver(String a, String b) {
        String[] pa = stripV(a).split("[^0-9]+");
        String[] pb = stripV(b).split("[^0-9]+");
        int n = Math.max(pa.length, pb.length);
        for (int i = 0; i < n; i++) {
            int va = i < pa.length && !pa[i].isEmpty() ? Integer.parseInt(pa[i]) : 0;
            int vb = i < pb.length && !pb[i].isEmpty() ? Integer.parseInt(pb[i]) : 0;
            if (va != vb) return Integer.compare(va, vb);
        }
        return 0;
    }
}
