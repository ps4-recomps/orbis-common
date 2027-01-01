// SPDX-License-Identifier: GPL-2.0-or-later
package org.ps4recomps.androidui;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;
import java.util.regex.Pattern;

/**
 * Reusable PS4 savedata backup and atomic restore helper for ps4-recomps games.
 * Works on standard `<user_dir>/savedata/<numeric_user>/<CUSAxxxxx>/` trees.
 */
public final class SaveArchiveHelper {
    private static final Pattern USER_DIR = Pattern.compile("[0-9]+");
    private static final Pattern TITLE_DIR = Pattern.compile("[A-Z]{4}[0-9]{5}(\\.memory)?");

    private SaveArchiveHelper() {}

    public static boolean looksLikeSavedata(File dir) {
        File[] users = dir == null ? null : dir.listFiles();
        if (users == null) return false;
        for (File user : users) {
            if (!user.isDirectory() || !USER_DIR.matcher(user.getName()).matches()) continue;
            File[] titles = user.listFiles();
            if (titles == null) continue;
            for (File title : titles) {
                if (TITLE_DIR.matcher(title.getName()).matches()) return true;
            }
        }
        return false;
    }

    public static File backupToDirectory(File savedataDir, File destParentDir, String gameSlug) throws IOException {
        if (!looksLikeSavedata(savedataDir)) {
            throw new IOException("No save data found in " + savedataDir.getAbsolutePath());
        }
        if (!destParentDir.isDirectory() && !destParentDir.mkdirs()) {
            throw new IOException("Cannot create backup destination: " + destParentDir);
        }
        String stamp = new SimpleDateFormat("yyyyMMdd-HHmmss", Locale.ROOT).format(new Date());
        String baseName = gameSlug + "-saves-" + stamp;
        File bundle = new File(destParentDir, baseName);
        for (int n = 2; bundle.exists(); n++) {
            bundle = new File(destParentDir, baseName + "-" + n);
        }
        File target = new File(bundle, "savedata");
        try {
            copyTree(savedataDir, target);
        } catch (IOException | RuntimeException e) {
            deleteTree(bundle);
            throw e;
        }
        return bundle;
    }

    public static void restoreAtomically(File savedataDir, File sourceSavedataDir) throws IOException {
        File actualSource = looksLikeSavedata(sourceSavedataDir)
            ? sourceSavedataDir
            : new File(sourceSavedataDir, "savedata");
        if (!looksLikeSavedata(actualSource)) {
            throw new IOException("Selected folder does not contain PS4 save data.");
        }
        File parent = savedataDir.getParentFile();
        if (parent != null && !parent.isDirectory()) parent.mkdirs();

        File fresh = new File(parent, "savedata.restoring");
        File old = new File(parent, "savedata.replaced");
        deleteTree(fresh);
        deleteTree(old);
        try {
            copyTree(actualSource, fresh);
        } catch (IOException | RuntimeException e) {
            deleteTree(fresh);
            throw e;
        }
        if (savedataDir.exists() && !savedataDir.renameTo(old)) {
            deleteTree(fresh);
            throw new IOException("Cannot move current saves aside.");
        }
        if (!fresh.renameTo(savedataDir)) {
            if (old.exists()) old.renameTo(savedataDir);
            deleteTree(fresh);
            throw new IOException("Cannot activate restored saves.");
        }
        deleteTree(old);
    }

    public static void copyTree(File from, File to) throws IOException {
        if (from.isDirectory()) {
            if (!to.isDirectory() && !to.mkdirs()) {
                throw new IOException("Cannot create directory: " + to);
            }
            File[] children = from.listFiles();
            if (children == null) return;
            for (File c : children) {
                copyTree(c, new File(to, c.getName()));
            }
        } else {
            byte[] buf = new byte[65536];
            try (FileInputStream in = new FileInputStream(from);
                 FileOutputStream out = new FileOutputStream(to)) {
                int n;
                while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
            }
            to.setLastModified(from.lastModified());
        }
    }

    public static void deleteTree(File f) {
        if (f == null || !f.exists()) return;
        if (f.isDirectory()) {
            File[] children = f.listFiles();
            if (children != null) {
                for (File c : children) deleteTree(c);
            }
        }
        f.delete();
    }
}
