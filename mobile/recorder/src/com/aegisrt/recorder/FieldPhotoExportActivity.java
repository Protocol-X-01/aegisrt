package com.aegisrt.recorder;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.ContentResolver;
import android.content.Context;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;
import android.system.Os;
import android.system.OsConstants;
import android.widget.TextView;
import android.widget.Toast;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.OutputStream;

public final class FieldPhotoExportActivity extends Activity {
    private static final int SAVE = 1;
    private static final String NOTE = "note";
    private CopyJob job;

    static void open(Activity activity, String id) {
        if (FieldNotes.validId(id))
            activity.startActivity(new Intent(activity, FieldPhotoExportActivity.class).putExtra(NOTE, id));
    }

    @Override public void onCreate(Bundle saved) {
        super.onCreate(saved);
        String id = getIntent().getStringExtra(NOTE);
        if (!FieldNotes.validId(id)) { finish(); return; }
        TextView status = new TextView(this);
        int pad = (int) (24 * getResources().getDisplayMetrics().density);
        status.setPadding(pad, pad, pad, pad);
        status.setText("Saving your field photo…");
        setContentView(status);
        job = (CopyJob) getLastNonConfigurationInstance();
        if (job != null) { job.attach(this); return; }
        if (saved != null) {
            if (saved.getBoolean("copying")) done("Save was interrupted. Check the chosen file before retrying.");
            return;
        }
        Intent choose = new Intent(Intent.ACTION_CREATE_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE)
                .setType("image/jpeg").putExtra(Intent.EXTRA_TITLE, "AegisRT-field-" + id + ".jpg");
        try { startActivityForResult(choose, SAVE); }
        catch (ActivityNotFoundException e) { done("No file picker is available."); }
    }

    @Override protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request != SAVE) return;
        if (result != RESULT_OK || data == null || data.getData() == null) { finish(); return; }
        Uri destination = data.getData();
        if (!ContentResolver.SCHEME_CONTENT.equals(destination.getScheme())) {
            done("Choose a writable file on this phone.");
            return;
        }
        job = new CopyJob();
        job.attach(this);
        job.start(getApplicationContext(), getIntent().getStringExtra(NOTE), destination);
    }

    @Override public Object onRetainNonConfigurationInstance() { return job; }
    @Override protected void onSaveInstanceState(Bundle out) {
        super.onSaveInstanceState(out);
        out.putBoolean("copying", job != null);
    }
    @Override protected void onDestroy() {
        if (job != null && job.host == this) job.host = null;
        super.onDestroy();
    }

    private void done(String message) {
        Toast.makeText(getApplicationContext(), message, Toast.LENGTH_LONG).show();
        finish();
    }

    private static final class CopyJob {
        FieldPhotoExportActivity host;
        String result;
        void attach(FieldPhotoExportActivity activity) {
            host = activity;
            if (result != null) host.done(result);
        }
        void start(Context app, String id, Uri destination) {
            new Thread(() -> {
                String message;
                try {
                    copy(app.getContentResolver(), FieldNotes.photo(app, id), destination);
                    message = "Field photo saved.";
                } catch (IOException | RuntimeException e) {
                    message = "Could not save the photo. Choose a new, empty file in a writable folder.";
                }
                final String status = message;
                new Handler(Looper.getMainLooper()).post(() -> {
                    result = status;
                    if (host != null && !host.isFinishing() && !host.isDestroyed()) host.done(result);
                });
            }, "field-photo-save").start();
        }
    }

    private static void copy(ContentResolver resolver, File photo, Uri target) throws IOException {
        long advertised = -1;
        try (Cursor c = resolver.query(target, new String[]{OpenableColumns.SIZE}, null, null, null)) {
            if (c != null && c.moveToFirst() && !c.isNull(0)) advertised = c.getLong(0);
        }
        if (advertised > 0) throw new IOException("File already exists.");
        // rw leaves existing bytes intact while we check the chosen file.
        try (ParcelFileDescriptor file = resolver.openFileDescriptor(target, "rw")) {
            if (file == null) throw new IOException("Destination unavailable.");
            boolean regular;
            try { regular = OsConstants.S_ISREG(Os.fstat(file.getFileDescriptor()).st_mode); }
            catch (android.system.ErrnoException e) { throw new IOException(e); }
            long size = file.getStatSize();
            if (size > 0 || (!regular && advertised != 0) || (regular && size < 0))
                throw new IOException("An empty destination is required.");
            try {
                long bytes = 0;
                try (FileInputStream in = new FileInputStream(photo);
                     OutputStream out = new ParcelFileDescriptor.AutoCloseOutputStream(file.dup())) {
                    byte[] buffer = new byte[64 * 1024];
                    for (int n; (n = in.read(buffer)) != -1;) { out.write(buffer, 0, n); bytes += n; }
                    out.flush();
                }
                if (bytes == 0 || bytes != photo.length() || (regular && file.getStatSize() != bytes))
                    throw new IOException("Photo copy was incomplete.");
                if (regular) file.getFileDescriptor().sync();
            } catch (IOException | RuntimeException problem) {
                if (regular) {
                    try { Os.ftruncate(file.getFileDescriptor(), 0); }
                    catch (android.system.ErrnoException ignored) { /* Preserve the original failure. */ }
                }
                throw problem;
            }
        }
    }
}
