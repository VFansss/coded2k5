package org.coded2k5.app;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.file.Files;
import java.util.Locale;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;
import java.util.zip.ZipOutputStream;

/**
 * Per-game PSP/SAVEDATA ZIP backup and restore helper (compatible with PPSSPP and coded2k5 Web).
 */
final class SaveBackup {
    private static final int MAX_ENTRY_BYTES = 4 << 20;  // 4 MB safety cap per file

    private SaveBackup() {}

    static boolean matchesGame(String folderName, boolean isContagion) {
        String up = folderName.toUpperCase(Locale.ROOT);
        return isContagion
                ? (up.startsWith("ULES00718") || up.startsWith("ULUS10249"))
                : (up.startsWith("ULES00124") || up.startsWith("ULUS10019"));
    }

    static int exportZip(File memoryStick, boolean isContagion, OutputStream out) throws IOException {
        File savedata = new File(memoryStick, "PSP/SAVEDATA");
        File[] folders = savedata.listFiles(File::isDirectory);
        int written = 0;
        try (ZipOutputStream zip = new ZipOutputStream(out)) {
            if (folders != null) {
                for (File dir : folders) {
                    if (!matchesGame(dir.getName(), isContagion)) continue;
                    File[] files = dir.listFiles(f -> f.isFile() && !f.getName().endsWith(".bak"));
                    if (files == null) continue;
                    for (File f : files) {
                        zip.putNextEntry(new ZipEntry("PSP/SAVEDATA/" + dir.getName() + "/" + f.getName()));
                        Files.copy(f.toPath(), zip);
                        zip.closeEntry();
                        written++;
                    }
                }
            }
            File asyncSidecar = new File(savedata, "CODED_ASYNC.JSON");
            if (asyncSidecar.isFile()) {
                zip.putNextEntry(new ZipEntry("PSP/SAVEDATA/CODED_ASYNC.JSON"));
                Files.copy(asyncSidecar.toPath(), zip);
                zip.closeEntry();
                written++;
            }
        }
        if (written == 0) {
            throw new IOException(isContagion ? "No Contagion saves found to export" : "No Coded Arms saves found to export");
        }
        return written;
    }

    static int importZip(File memoryStick, boolean isContagion, InputStream in) throws IOException {
        File savedata = new File(memoryStick, "PSP/SAVEDATA");
        //noinspection ResultOfMethodCallIgnored
        savedata.mkdirs();
        String baseCanon = savedata.getCanonicalPath() + File.separator;
        int imported = 0;
        try (ZipInputStream zip = new ZipInputStream(in)) {
            for (ZipEntry entry; (entry = zip.getNextEntry()) != null; ) {
                if (entry.isDirectory()) continue;
                String norm = entry.getName().replace('\\', '/');
                String[] parts = norm.split("/");
                if (parts.length < 2) continue;
                String folder = parts[parts.length - 2];
                String file = parts[parts.length - 1];
                if ("SAVEDATA".equalsIgnoreCase(folder) && "CODED_ASYNC.JSON".equalsIgnoreCase(file)) {
                    File targetFile = new File(savedata, "CODED_ASYNC.JSON");
                    if (targetFile.getCanonicalPath().startsWith(baseCanon)) {
                        Files.write(targetFile.toPath(), readLimited(zip));
                        imported++;
                    }
                    continue;
                }
                if (!matchesGame(folder, isContagion) || file.isEmpty() || file.contains("..")) continue;
                File targetDir = new File(savedata, folder);
                File targetFile = new File(targetDir, file);
                if (!targetFile.getCanonicalPath().startsWith(baseCanon)) continue;
                //noinspection ResultOfMethodCallIgnored
                targetDir.mkdirs();
                byte[] data = readLimited(zip);
                Files.write(targetFile.toPath(), data);
                imported++;
            }
        }
        if (imported == 0) {
            throw new IOException(isContagion
                    ? "ZIP contains no Contagion saves (ULES00718* / ULUS10249*)"
                    : "ZIP contains no Coded Arms saves (ULES00124* / ULUS10019*)");
        }
        return imported;
    }

    private static byte[] readLimited(InputStream in) throws IOException {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        byte[] buf = new byte[8192];
        int n;
        while ((n = in.read(buf)) > 0) {
            if (out.size() + n > MAX_ENTRY_BYTES) throw new IOException("Save file inside ZIP is too large");
            out.write(buf, 0, n);
        }
        return out.toByteArray();
    }
}
