package com.aegisrt.recorder;

import android.content.ContentResolver;
import android.database.Cursor;
import android.net.Uri;
import android.provider.OpenableColumns;
import java.io.*;
import java.util.*;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;
import org.json.JSONObject;

final class RecordingFiles {
    static boolean validId(String id) {
        return id != null && id.matches("aegisrt-[0-9]{8}-[0-9]{6}-[0-9-]{1,26}");
    }

    static List<String> completed(File dir) {
        List<String> ids = new ArrayList<>();
        File[] logs = dir.listFiles((d, name) -> name.endsWith(".jsonl"));
        if (logs == null) return ids;
        Arrays.sort(logs, (a, b) -> Long.compare(b.lastModified(), a.lastModified()));
        for (File log : logs) {
            String id = log.getName().substring(0, log.getName().length() - 6);
            if (complete(dir, id)) ids.add(id);
        }
        return ids;
    }

    static boolean complete(File dir, String id) {
        if (!validId(id)) return false;
        JSONObject footer = Recording.footer(new File(dir, id + ".jsonl"));
        File video = new File(dir, id + ".mp4");
        return footer != null && "saved".equals(footer.optString("video_status"))
                && video.isFile() && video.length() > 0;
    }

    static void export(ContentResolver resolver, Uri destination, File dir, String id, boolean zip)
            throws IOException {
        if (!"content".equals(destination.getScheme()) || !complete(dir, id))
            throw new IOException("Recording or destination unavailable.");
        // The picker creates a new document. Avoid replacing an existing non-empty file.
        try (Cursor c = resolver.query(destination, new String[]{OpenableColumns.SIZE}, null, null, null)) {
            if (c != null && c.moveToFirst() && !c.isNull(0) && c.getLong(0)>0)
                throw new IOException("Select a new destination.");
        }
        OutputStream stream = resolver.openOutputStream(destination, "w");
        if (stream == null) throw new IOException("Destination could not be opened.");
        try (OutputStream output = new BufferedOutputStream(stream)) {
            if (zip) {
                try (ZipOutputStream archive = new ZipOutputStream(output)) {
                    archive.setLevel(0); // MP4 already contains compressed data.
                    for (String ext : new String[]{".mp4", ".jsonl"}) {
                        archive.putNextEntry(new ZipEntry(id + ext));
                        copy(new File(dir, id + ext), archive);
                        archive.closeEntry();
                    }
                }
            } else copy(new File(dir, id + ".mp4"), output);
        }
    }

    private static void copy(File file, OutputStream out) throws IOException {
        try (InputStream in = new BufferedInputStream(new FileInputStream(file))) {
            byte[] buffer = new byte[65536];
            int n;
            while ((n = in.read(buffer)) != -1) out.write(buffer, 0, n);
        }
    }
    private RecordingFiles() {}
}
