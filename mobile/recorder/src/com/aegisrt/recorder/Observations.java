package com.aegisrt.recorder;

import android.app.Activity;
import android.content.ContentResolver;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Matrix;
import android.media.ExifInterface;
import android.net.Uri;
import android.widget.Toast;
import java.io.IOException;
import java.io.InputStream;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

final class Observations {
    private static final ExecutorService JOBS = Executors.newSingleThreadExecutor();
    private interface Source { Bitmap load() throws IOException; }
    private Observations() {}

    // The caller transfers ownership of the frame. No view or live stream is retained.
    static void save(Activity host, Bitmap frame, String source, Runnable finished) {
        run(host, () -> frame, source, finished);
    }

    static void readPhoto(Activity host, Uri uri, Runnable finished) {
        ContentResolver resolver = host.getContentResolver();
        run(host, () -> decodePhoto(resolver, uri), "Selected photo", finished);
    }

    private static void run(Activity host, Source source, String label, Runnable finished) {
        Context app = host.getApplicationContext();
        JOBS.execute(() -> {
            Bitmap image = null;
            String note = null;
            try {
                image = source.load();
                if (image == null) throw new IOException("Image unavailable");
                String text = "";
                boolean readerError = false;
                try { text = OfflineText.read(app, image).trim(); }
                catch (IOException | RuntimeException | LinkageError e) { readerError = true; }
                String scene = SceneReader.describe(app, image, !text.isEmpty());
                if (readerError) scene += " The English text reader was unavailable.";
                note = FieldNotes.save(app, image, text, label + " · " + scene);
            } catch (IOException | RuntimeException | OutOfMemoryError e) {
                // Show a recoverable message and keep committed field notes intact.
            } finally {
                if (image != null && !image.isRecycled()) image.recycle();
            }
            final String id = note;
            host.runOnUiThread(() -> {
                if (host.isFinishing() || host.isDestroyed()) return;
                finished.run();
                if (id == null) Toast.makeText(host, "Could not read or save this image. Try a smaller local photo.", Toast.LENGTH_LONG).show();
                else if (host.hasWindowFocus()) FieldNotes.show(host, id);
                else Toast.makeText(host, "Saved in Field notes.", Toast.LENGTH_SHORT).show();
            });
        });
    }

    private static Bitmap decodePhoto(ContentResolver resolver, Uri uri) throws IOException {
        if (!ContentResolver.SCHEME_CONTENT.equals(uri.getScheme())) throw new IOException("Choose a local image");
        BitmapFactory.Options opts = new BitmapFactory.Options();
        opts.inJustDecodeBounds = true;
        try (InputStream in = resolver.openInputStream(uri)) { BitmapFactory.decodeStream(in, null, opts); }
        if (opts.outWidth <= 0 || opts.outHeight <= 0) throw new IOException("Unsupported photo");
        opts.inSampleSize = 1;
        while ((long)Math.max(opts.outWidth, opts.outHeight) > 2560L * opts.inSampleSize)
            opts.inSampleSize *= 2;
        opts.inJustDecodeBounds = false;
        opts.inPreferredConfig = Bitmap.Config.ARGB_8888;
        Bitmap raw;
        try (InputStream in = resolver.openInputStream(uri)) { raw = BitmapFactory.decodeStream(in, null, opts); }
        if (raw == null) throw new IOException("Unsupported photo");
        int orientation = 1;
        try (InputStream in = resolver.openInputStream(uri)) {
            if (in != null) orientation = new ExifInterface(in).getAttributeInt(ExifInterface.TAG_ORIENTATION, 1);
        } catch (IOException ignored) { /* Formats without orientation metadata use ordinary pixel order. */ }
        Matrix matrix = new Matrix();
        switch (orientation) {
            case 2: matrix.setScale(-1, 1); break;
            case 3: matrix.setRotate(180); break;
            case 4: matrix.setScale(1, -1); break;
            case 5: matrix.setRotate(90); matrix.postScale(-1, 1); break;
            case 6: matrix.setRotate(90); break;
            case 7: matrix.setRotate(-90); matrix.postScale(-1, 1); break;
            case 8: matrix.setRotate(-90); break;
            default: return raw;
        }
        Bitmap upright = Bitmap.createBitmap(raw, 0, 0, raw.getWidth(), raw.getHeight(), matrix, true);
        if (upright != raw) raw.recycle();
        return upright;
    }
}
