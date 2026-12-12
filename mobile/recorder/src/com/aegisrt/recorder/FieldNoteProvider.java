package com.aegisrt.recorder;

import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.Context;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;

import java.io.File;
import java.io.FileNotFoundException;
import java.io.IOException;
import java.util.List;

/** Only a single selected photo or completed MP4 can receive a temporary read grant. */
public final class FieldNoteProvider extends ContentProvider {
    private static Uri.Builder base(Context context) {
        return new Uri.Builder().scheme("content").authority(context.getPackageName() + ".fieldnotes");
    }

    static Uri photoUri(Context context, String id) {
        if (!FieldNotes.validId(id)) throw new IllegalArgumentException("Invalid field note.");
        return base(context).appendPath("photos").appendPath(id + ".jpg").build();
    }

    private static Uri videoUri(Context context, String storage, String id) {
        return base(context).appendPath("recordings").appendPath(storage).appendPath(id + ".mp4").build();
    }

    static Uri videoUri(Context context, File selection) throws IOException {
        if (selection == null || !selection.getName().endsWith(".mp4")) throw unavailable();
        String name = selection.getName();
        String id = name.substring(0, name.length() - 4);
        if (!RecordingFiles.validId(id)) throw unavailable();
        for (String storage : new String[]{"internal", "external"}) {
            File dir = recordingDir(context, storage);
            if (dir != null && new File(dir.getCanonicalFile(), name).equals(selection.getCanonicalFile())) {
                checkedRecording(dir, id);
                return videoUri(context, storage, id);
            }
        }
        throw unavailable();
    }

    private static File recordingDir(Context context, String storage) {
        if ("internal".equals(storage)) return context.getFilesDir();
        if ("external".equals(storage)) return context.getExternalFilesDir(null);
        return null;
    }

    private static File checkedRecording(File directory, String id) throws IOException {
        if (directory == null || !RecordingFiles.validId(id)) throw unavailable();
        File root = directory.getCanonicalFile();
        File file = new File(root, id + ".mp4");
        File log = new File(root, id + ".jsonl");
        if (!file.equals(file.getCanonicalFile()) || !log.equals(log.getCanonicalFile())
                || !RecordingFiles.complete(root, id)) throw unavailable();
        return file;
    }

    private File resolve(Uri uri) throws IOException {
        Context context = getContext();
        if (context == null || uri == null) throw unavailable();
        List<String> parts = uri.getPathSegments();
        if (parts.size() == 2 && "photos".equals(parts.get(0)) && parts.get(1).endsWith(".jpg")) {
            String name = parts.get(1);
            String id = name.substring(0, name.length() - 4);
            if (FieldNotes.validId(id) && photoUri(context, id).equals(uri))
                return FieldNotes.photo(context, id);
        }
        if (parts.size() == 3 && "recordings".equals(parts.get(0)) && parts.get(2).endsWith(".mp4")) {
            String name = parts.get(2);
            String id = name.substring(0, name.length() - 4);
            if (RecordingFiles.validId(id) && videoUri(context, parts.get(1), id).equals(uri))
                return checkedRecording(recordingDir(context, parts.get(1)), id);
        }
        throw unavailable();
    }

    private static FileNotFoundException unavailable() { return new FileNotFoundException("Attachment unavailable."); }

    @Override public boolean onCreate() { return true; }

    @Override public ParcelFileDescriptor openFile(Uri uri, String mode) throws FileNotFoundException {
        if (!"r".equals(mode)) throw new SecurityException("Read permission only.");
        try {
            return ParcelFileDescriptor.open(resolve(uri), ParcelFileDescriptor.MODE_READ_ONLY);
        } catch (IOException e) { throw unavailable(); }
    }

    @Override public String getType(Uri uri) {
        try {
            return resolve(uri).getName().endsWith(".mp4") ? "video/mp4" : "image/jpeg";
        } catch (IOException e) { return null; }
    }

    @Override public Cursor query(Uri uri, String[] projection, String selection, String[] selectionArgs,
                                  String sortOrder) {
        String[] columns = projection == null
                ? new String[]{OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE} : projection;
        MatrixCursor result = new MatrixCursor(columns, 1);
        try {
            File file = resolve(uri);
            Object[] values = new Object[columns.length];
            for (int i = 0; i < columns.length; i++) {
                if (OpenableColumns.DISPLAY_NAME.equals(columns[i])) values[i] = uri.getLastPathSegment();
                else if (OpenableColumns.SIZE.equals(columns[i])) values[i] = file.length();
            }
            result.addRow(values);
        } catch (IOException ignored) { /* Return no rows for absent or malformed handles. */ }
        return result;
    }

    @Override public Uri insert(Uri uri, ContentValues values) { throw new UnsupportedOperationException(); }
    @Override public int update(Uri uri, ContentValues values, String selection, String[] args) {
        throw new UnsupportedOperationException();
    }
    @Override public int delete(Uri uri, String selection, String[] args) { throw new UnsupportedOperationException(); }
}
