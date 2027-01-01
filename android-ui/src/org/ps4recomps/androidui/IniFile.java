// SPDX-License-Identifier: GPL-2.0-or-later
package org.ps4recomps.androidui;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

/**
 * Format-preserving key = value INI reader/writer (e.g. ds2.ini, bbport.ini, ds3.ini).
 * Preserves existing comments and unknown keys, writing atomically via a temporary file.
 */
public final class IniFile {
    private final File file;
    private final String defaultHeader;

    public IniFile(File file, String defaultHeader) {
        this.file = file;
        this.defaultHeader = defaultHeader;
    }

    public File getFile() {
        return file;
    }

    public Map<String, String> readAll() {
        Map<String, String> out = new LinkedHashMap<>();
        if (!file.isFile()) return out;
        try (BufferedReader br = new BufferedReader(
                new InputStreamReader(new FileInputStream(file), StandardCharsets.UTF_8))) {
            String line;
            while ((line = br.readLine()) != null) {
                String trimmed = line.trim();
                if (trimmed.isEmpty() || trimmed.startsWith("#") || trimmed.startsWith(";")) continue;
                int eq = trimmed.indexOf('=');
                if (eq <= 0) continue;
                String k = trimmed.substring(0, eq).trim();
                String v = trimmed.substring(eq + 1).trim();
                if (!k.isEmpty()) out.put(k, v);
            }
        } catch (IOException ignored) {}
        return out;
    }

    public String get(String key, String fallback) {
        String v = readAll().get(key);
        return (v == null || v.isEmpty()) ? fallback : v;
    }

    public boolean getBool(String key, boolean fallback) {
        String v = readAll().get(key);
        if (v == null) return fallback;
        String low = v.trim().toLowerCase(java.util.Locale.ROOT);
        if ("1".equals(low) || "true".equals(low) || "yes".equals(low) || "on".equals(low)) return true;
        if ("0".equals(low) || "false".equals(low) || "no".equals(low) || "off".equals(low)) return false;
        return fallback;
    }

    public boolean writeUpdates(Map<String, String> updates) {
        if (updates == null || updates.isEmpty()) return true;
        List<String> lines = new ArrayList<>();
        if (file.isFile()) {
            try (BufferedReader br = new BufferedReader(
                    new InputStreamReader(new FileInputStream(file), StandardCharsets.UTF_8))) {
                String line;
                while ((line = br.readLine()) != null) {
                    if (!line.isEmpty() && line.charAt(line.length() - 1) == '\r') {
                        line = line.substring(0, line.length() - 1);
                    }
                    lines.add(line);
                }
            } catch (IOException ignored) {}
        } else if (defaultHeader != null && !defaultHeader.isEmpty()) {
            for (String h : defaultHeader.split("\n")) lines.add(h);
        }

        Map<String, String> remaining = new LinkedHashMap<>(updates);
        for (int i = 0; i < lines.size(); i++) {
            String trimmed = lines.get(i).trim();
            if (trimmed.isEmpty() || trimmed.startsWith("#") || trimmed.startsWith(";")) continue;
            int eq = trimmed.indexOf('=');
            if (eq <= 0) continue;
            String key = trimmed.substring(0, eq).trim();
            if (remaining.containsKey(key)) {
                lines.set(i, key + " = " + remaining.remove(key));
            }
        }
        for (Map.Entry<String, String> e : remaining.entrySet()) {
            lines.add(e.getKey() + " = " + e.getValue());
        }

        File parent = file.getParentFile();
        if (parent != null && !parent.isDirectory()) parent.mkdirs();

        StringBuilder sb = new StringBuilder();
        for (String line : lines) sb.append(line).append('\n');

        File tmp = new File(file.getAbsolutePath() + ".tmp");
        try (FileOutputStream fos = new FileOutputStream(tmp)) {
            fos.write(sb.toString().getBytes(StandardCharsets.UTF_8));
            fos.getFD().sync();
        } catch (IOException e) {
            tmp.delete();
            return false;
        }
        if (tmp.renameTo(file)) return true;
        // Fallback if target exists on strict filesystems
        try (FileOutputStream fos = new FileOutputStream(file)) {
            fos.write(sb.toString().getBytes(StandardCharsets.UTF_8));
            fos.getFD().sync();
            tmp.delete();
            return true;
        } catch (IOException e) {
            tmp.delete();
            return false;
        }
    }
}
