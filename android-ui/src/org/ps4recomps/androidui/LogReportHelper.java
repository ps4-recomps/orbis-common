// SPDX-License-Identifier: GPL-2.0-or-later
package org.ps4recomps.androidui;

import android.os.Build;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.text.SimpleDateFormat;
import java.util.Arrays;
import java.util.Date;
import java.util.Locale;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

/**
 * Zips recent runtime logs, settings INI, env.txt, and device diagnostics into Downloads
 * for bug reports (never includes saves, game dumps, or binaries).
 */
public final class LogReportHelper {
    private LogReportHelper() {}

    public static File exportReportZip(File logsDir, File iniFile, File envFile,
                                       File downloadsDir, String gameSlug,
                                       String appVersion, String activeDriver) throws IOException {
        if (!downloadsDir.isDirectory() && !downloadsDir.mkdirs()) {
            throw new IOException("Cannot access Downloads directory");
        }
        String stamp = new SimpleDateFormat("yyyyMMdd-HHmmss", Locale.ROOT).format(new Date());
        File outZip = new File(downloadsDir, gameSlug + "-report-" + stamp + ".zip");

        try (ZipOutputStream zos = new ZipOutputStream(new FileOutputStream(outZip))) {
            // Device & app info
            StringBuilder info = new StringBuilder();
            info.append("App: ").append(gameSlug).append(" ").append(appVersion).append('\n');
            info.append("Device: ").append(Build.MANUFACTURER).append(' ').append(Build.MODEL)
                .append(" (").append(Build.DEVICE).append(")\n");
            info.append("Android: ").append(Build.VERSION.RELEASE)
                .append(" (API ").append(Build.VERSION.SDK_INT).append(")\n");
            info.append("Hardware: ").append(Build.HARDWARE).append(" / ").append(Build.BOARD).append('\n');
            info.append("ABIs: ").append(Arrays.toString(Build.SUPPORTED_ABIS)).append('\n');
            info.append("GPU Driver: ").append(activeDriver != null ? activeDriver : "Stock system Vulkan").append('\n');
            zos.putNextEntry(new ZipEntry("device-info.txt"));
            zos.write(info.toString().getBytes(StandardCharsets.UTF_8));
            zos.closeEntry();

            if (iniFile != null && iniFile.isFile()) {
                addFile(zos, iniFile, iniFile.getName());
            }
            if (envFile != null && envFile.isFile()) {
                addFile(zos, envFile, envFile.getName());
            }
            if (logsDir != null && logsDir.isDirectory()) {
                File[] logs = logsDir.listFiles();
                if (logs != null) {
                    Arrays.sort(logs, (a, b) -> Long.compare(b.lastModified(), a.lastModified()));
                    int added = 0;
                    for (File f : logs) {
                        if (!f.isFile() || !f.getName().endsWith(".log")) continue;
                        addFile(zos, f, "logs/" + f.getName());
                        if (++added >= 5) break;
                    }
                }
            }
        } catch (IOException | RuntimeException e) {
            outZip.delete();
            throw e;
        }
        return outZip;
    }

    private static void addFile(ZipOutputStream zos, File src, String entryName) throws IOException {
        zos.putNextEntry(new ZipEntry(entryName));
        byte[] buf = new byte[32768];
        try (FileInputStream in = new FileInputStream(src)) {
            int n;
            while ((n = in.read(buf)) > 0) zos.write(buf, 0, n);
        }
        zos.closeEntry();
    }
}
