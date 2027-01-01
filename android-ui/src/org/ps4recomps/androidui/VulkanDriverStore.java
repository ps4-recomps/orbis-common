// SPDX-License-Identifier: GPL-2.0-or-later
package org.ps4recomps.androidui;

import android.app.Activity;
import android.app.AlertDialog;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.StateListDrawable;
import android.os.Handler;
import android.os.Looper;
import android.view.View;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.Locale;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;
import org.json.JSONArray;
import org.json.JSONObject;

/**
 * Reusable Android Vulkan driver manager (Mesa Turnip / PanVK adrenotools .zip or raw .so)
 * plus a built-in GitHub Releases downloader dialog.
 *
 * Installs the active driver .so into `<extFilesDir>/driver/` (which the activity stages into
 * internal executable storage before Vulkan init, renaming `vulkan.adreno.so` to avoid SONAME collision).
 */
public final class VulkanDriverStore {
    /** Default community Android Turnip/PanVK releases catalog (GitHub API). */
    public static final String DEFAULT_RELEASES_API =
        "https://api.github.com/repos/K11MCH1/AdrenoToolsDrivers/releases?per_page=15";

    public static final class CatalogEntry {
        public final String title;
        public final String assetName;
        public final String url;
        public final String publishedAt;
        public final long sizeBytes;

        CatalogEntry(String title, String assetName, String url, String publishedAt, long sizeBytes) {
            this.title = title;
            this.assetName = assetName;
            this.url = url;
            this.publishedAt = publishedAt;
            this.sizeBytes = sizeBytes;
        }
    }

    private final File externalDriverDir;
    private final File internalDriverDir;

    public VulkanDriverStore(File externalFilesDir, File internalFilesDir) {
        this.externalDriverDir = new File(externalFilesDir, "driver");
        this.internalDriverDir = new File(internalFilesDir, "driver");
    }

    /** Returns the filename of the currently active custom driver .so, or null if using stock system Vulkan. */
    public String getActiveDriverName() {
        File[] files = externalDriverDir.listFiles();
        if (files == null) return null;
        for (File f : files) {
            if (f.isFile() && f.getName().endsWith(".so") && f.length() > 0) {
                return f.getName();
            }
        }
        return null;
    }

    /** Clears custom driver files so the next launch uses the phone's stock Vulkan driver. */
    public void clearCustomDriver() {
        clearSoFiles(externalDriverDir);
        clearSoFiles(internalDriverDir);
    }

    private static void clearSoFiles(File dir) {
        File[] files = dir.listFiles();
        if (files == null) return;
        for (File f : files) {
            if (f.isFile() && f.getName().endsWith(".so")) f.delete();
        }
    }

    /** Installs a Turnip/PanVK adrenotools .zip or raw .so stream into externalDriverDir. */
    public String installFromStream(InputStream in, String displayName) throws IOException {
        if (!externalDriverDir.isDirectory() && !externalDriverDir.mkdirs()) {
            throw new IOException("Cannot create driver folder");
        }
        clearSoFiles(externalDriverDir);
        clearSoFiles(internalDriverDir);

        String low = displayName == null ? "" : displayName.toLowerCase(Locale.ROOT);
        byte[] buf = new byte[65536];
        if (low.endsWith(".zip")) {
            String preferredName = null;
            List<String> extracted = new ArrayList<>();
            try (ZipInputStream zis = new ZipInputStream(in)) {
                ZipEntry ze;
                while ((ze = zis.getNextEntry()) != null) {
                    if (ze.isDirectory()) continue;
                    String base = new File(ze.getName().replace('\\', '/')).getName();
                    if ("meta.json".equals(base)) {
                        ByteArrayOutputStream metaOut = new ByteArrayOutputStream();
                        int n;
                        while ((n = zis.read(buf)) > 0) metaOut.write(buf, 0, n);
                        try {
                            JSONObject meta = new JSONObject(metaOut.toString("UTF-8"));
                            String lib = meta.optString("libraryName", "");
                            if (!lib.isEmpty()) preferredName = new File(lib).getName();
                        } catch (Exception ignored) {}
                    } else if (base.endsWith(".so")) {
                        File out = new File(externalDriverDir, base);
                        try (FileOutputStream fos = new FileOutputStream(out)) {
                            int n;
                            while ((n = zis.read(buf)) > 0) fos.write(buf, 0, n);
                        }
                        extracted.add(base);
                    }
                }
            }
            if (extracted.isEmpty()) {
                throw new IOException("No Vulkan .so library found inside " + displayName);
            }
            if (preferredName != null && extracted.contains(preferredName)) {
                // Keep only preferred library so stageCustomVulkanDriver picks it deterministically
                for (String s : extracted) {
                    if (!s.equals(preferredName)) new File(externalDriverDir, s).delete();
                }
                return preferredName;
            }
            return extracted.get(0);
        } else if (low.endsWith(".so")) {
            String base = new File(displayName.replace('\\', '/')).getName();
            File out = new File(externalDriverDir, base);
            try (FileOutputStream fos = new FileOutputStream(out)) {
                int n;
                while ((n = in.read(buf)) > 0) fos.write(buf, 0, n);
            }
            return base;
        } else {
            throw new IOException("Expected a Turnip .zip or .so file");
        }
    }

    /** Shows the Turnip downloader dialog (fetches latest releases from GitHub and installs on tap). */
    public void showDownloadDialog(Activity activity, String releasesApiUrl,
                                   Runnable onInstalled, Runnable onClosed) {
        final String apiUrl = (releasesApiUrl == null || releasesApiUrl.isEmpty())
            ? DEFAULT_RELEASES_API : releasesApiUrl;
        final Handler main = new Handler(Looper.getMainLooper());
        final float d = activity.getResources().getDisplayMetrics().density;

        LinearLayout box = new LinearLayout(activity);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(Math.round(20 * d), Math.round(10 * d), Math.round(20 * d), Math.round(10 * d));

        TextView status = new TextView(activity);
        status.setTextSize(13);
        status.setTextColor(NativeDrawerLayout.ACCENT);
        status.setText("Loading Turnip driver releases from GitHub\u2026");
        box.addView(status);

        LinearLayout list = new LinearLayout(activity);
        list.setOrientation(LinearLayout.VERTICAL);
        box.addView(list, new LinearLayout.LayoutParams(-1, -2));

        ScrollView scroll = new ScrollView(activity);
        scroll.addView(box);

        AlertDialog dialog = new AlertDialog.Builder(activity, android.R.style.Theme_DeviceDefault_Dialog_Alert)
            .setTitle("Download Turnip GPU driver")
            .setView(scroll)
            .setNegativeButton("Close", null)
            .create();
        SettingsDialogBuilder.attachPadKeys(dialog);
        dialog.setOnDismissListener(dlg -> { if (onClosed != null) onClosed.run(); });
        dialog.show();

        new Thread(() -> {
            try {
                List<CatalogEntry> entries = fetchCatalog(apiUrl);
                main.post(() -> {
                    if (!dialog.isShowing()) return;
                    if (entries.isEmpty()) {
                        status.setText("No driver .zip releases found.");
                        return;
                    }
                    status.setText("Tap a build to download and install (restart required to apply):");
                    for (CatalogEntry entry : entries) {
                        LinearLayout row = new LinearLayout(activity);
                        row.setOrientation(LinearLayout.VERTICAL);
                        row.setPadding(Math.round(10 * d), Math.round(10 * d), Math.round(10 * d), Math.round(10 * d));
                        row.setFocusable(true);
                        row.setClickable(true);

                        GradientDrawable lit = new GradientDrawable();
                        lit.setColor(0x33c6ad76);
                        lit.setCornerRadius(6f * d);
                        StateListDrawable bg = new StateListDrawable();
                        bg.addState(new int[]{android.R.attr.state_focused}, lit);
                        bg.addState(new int[]{android.R.attr.state_pressed}, lit);
                        row.setBackground(bg);

                        TextView t = new TextView(activity);
                        t.setText(entry.title);
                        t.setTextSize(15);
                        t.setTypeface(Typeface.DEFAULT_BOLD);
                        t.setTextColor(NativeDrawerLayout.TEXT);
                        row.addView(t);

                        TextView sub = new TextView(activity);
                        sub.setText(String.format(Locale.ROOT, "%s \u00b7 %.1f MB",
                            entry.assetName, entry.sizeBytes / 1048576.0));
                        sub.setTextSize(12);
                        sub.setTextColor(NativeDrawerLayout.MUTED);
                        row.addView(sub);

                        row.setOnClickListener(v -> downloadAndInstall(activity, dialog, entry, onInstalled));
                        list.addView(row);
                    }
                });
            } catch (Exception ex) {
                main.post(() -> {
                    if (dialog.isShowing()) {
                        status.setText("Failed to fetch driver list: " + ex.getMessage());
                    }
                });
            }
        }, "Driver-catalog").start();
    }

    private void downloadAndInstall(Activity activity, AlertDialog parentDialog,
                                    CatalogEntry entry, Runnable onInstalled) {
        final Handler main = new Handler(Looper.getMainLooper());
        final float d = activity.getResources().getDisplayMetrics().density;

        LinearLayout box = new LinearLayout(activity);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(Math.round(22 * d), Math.round(12 * d), Math.round(22 * d), Math.round(10 * d));
        TextView msg = new TextView(activity);
        msg.setText("Downloading " + entry.assetName + "\u2026");
        msg.setTextSize(14);
        ProgressBar bar = new ProgressBar(activity, null, android.R.attr.progressBarStyleHorizontal);
        bar.setMax(1000);
        box.addView(msg);
        box.addView(bar, new LinearLayout.LayoutParams(-1, -2));

        AlertDialog prog = new AlertDialog.Builder(activity, android.R.style.Theme_DeviceDefault_Dialog_Alert)
            .setTitle(entry.title)
            .setView(box)
            .setCancelable(false)
            .create();
        prog.show();

        new Thread(() -> {
            File tmp = new File(activity.getCacheDir(), "driver_download.zip");
            try {
                HttpURLConnection conn = (HttpURLConnection) new URL(entry.url).openConnection();
                conn.setInstanceFollowRedirects(true);
                conn.setConnectTimeout(15000);
                conn.setReadTimeout(30000);
                conn.setRequestProperty("User-Agent", "ps4-recomps-android");
                long total = Math.max(1L, conn.getContentLengthLong() > 0 ? conn.getContentLengthLong() : entry.sizeBytes);
                try (InputStream in = conn.getInputStream();
                     FileOutputStream out = new FileOutputStream(tmp)) {
                    byte[] buf = new byte[32768];
                    long done = 0;
                    int n;
                    while ((n = in.read(buf)) > 0) {
                        out.write(buf, 0, n);
                        done += n;
                        final long cur = done;
                        main.post(() -> {
                            int pct = (int) Math.min(100, cur * 100 / total);
                            msg.setText(String.format(Locale.ROOT, "%d%% \u00b7 %.1f / %.1f MB",
                                pct, cur / 1048576.0, total / 1048576.0));
                            bar.setProgress((int) Math.min(1000, cur * 1000 / total));
                        });
                    }
                } finally {
                    conn.disconnect();
                }

                String installedName;
                try (FileInputStream fis = new FileInputStream(tmp)) {
                    installedName = installFromStream(fis, entry.assetName);
                }
                main.post(() -> {
                    prog.dismiss();
                    parentDialog.dismiss();
                    if (onInstalled != null) onInstalled.run();
                    new AlertDialog.Builder(activity, android.R.style.Theme_DeviceDefault_Dialog_Alert)
                        .setTitle("Driver installed")
                        .setMessage("Installed " + installedName + ". Restart the game to activate it.")
                        .setPositiveButton("OK", null)
                        .show();
                });
            } catch (Exception ex) {
                main.post(() -> {
                    prog.dismiss();
                    new AlertDialog.Builder(activity, android.R.style.Theme_DeviceDefault_Dialog_Alert)
                        .setTitle("Download failed")
                        .setMessage(ex.getMessage() != null ? ex.getMessage() : ex.toString())
                        .setPositiveButton("OK", null)
                        .show();
                });
            } finally {
                tmp.delete();
            }
        }, "Driver-download").start();
    }

    private static List<CatalogEntry> fetchCatalog(String apiUrl) throws Exception {
        HttpURLConnection conn = (HttpURLConnection) new URL(apiUrl).openConnection();
        conn.setConnectTimeout(15000);
        conn.setReadTimeout(20000);
        conn.setRequestProperty("Accept", "application/vnd.github+json");
        conn.setRequestProperty("User-Agent", "ps4-recomps-android");
        try {
            int code = conn.getResponseCode();
            if (code != 200) throw new IOException("GitHub API HTTP " + code);
            ByteArrayOutputStream baos = new ByteArrayOutputStream();
            try (InputStream in = conn.getInputStream()) {
                byte[] buf = new byte[16384];
                int n;
                while ((n = in.read(buf)) > 0) baos.write(buf, 0, n);
            }
            JSONArray releases = new JSONArray(new String(baos.toByteArray(), StandardCharsets.UTF_8));
            List<CatalogEntry> out = new ArrayList<>();
            for (int i = 0; i < releases.length(); i++) {
                JSONObject rel = releases.optJSONObject(i);
                if (rel == null || rel.optBoolean("draft")) continue;
                String relName = rel.optString("name", rel.optString("tag_name", "Turnip"));
                String pub = rel.optString("published_at", "");
                JSONArray assets = rel.optJSONArray("assets");
                if (assets == null) continue;
                for (int j = 0; j < assets.length(); j++) {
                    JSONObject a = assets.optJSONObject(j);
                    if (a == null) continue;
                    String name = a.optString("name", "");
                    String url = a.optString("browser_download_url", "");
                    long size = a.optLong("size", 0);
                    if (name.toLowerCase(Locale.ROOT).endsWith(".zip") && size > 0
                            && url.startsWith("https://github.com/")) {
                        out.add(new CatalogEntry(relName, name, url, pub, size));
                        if (out.size() >= 12) break;
                    }
                }
                if (out.size() >= 12) break;
            }
            Collections.sort(out, (a, b) -> b.publishedAt.compareTo(a.publishedAt));
            return out;
        } finally {
            conn.disconnect();
        }
    }
}
