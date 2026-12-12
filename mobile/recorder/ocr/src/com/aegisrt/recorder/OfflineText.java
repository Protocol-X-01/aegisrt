package com.aegisrt.recorder;

import android.content.Context;
import android.graphics.Bitmap;
import com.googlecode.tesseract.android.TessBaseAPI;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;

/** Reads English print from one caller-selected, upright photograph on a worker thread. */
public final class OfflineText {
    private static final long MODEL_BYTES = 4113088L;
    private static final int MAX_IMAGE_SIDE = 2400;

    private OfflineText() {}

    public static String read(Context context, Bitmap image) throws IOException {
        File modelRoot = installModel(context);
        Bitmap working = image;
        TessBaseAPI reader = new TessBaseAPI();
        try {
            int longest = Math.max(image.getWidth(), image.getHeight());
            if (longest > MAX_IMAGE_SIDE) {
                float scale = (float) MAX_IMAGE_SIDE / longest;
                working = Bitmap.createScaledBitmap(image, Math.max(1, Math.round(image.getWidth() * scale)),
                        Math.max(1, Math.round(image.getHeight() * scale)), true);
            }
            if (working.getConfig() != Bitmap.Config.ARGB_8888) {
                Bitmap copy = working.copy(Bitmap.Config.ARGB_8888, false);
                if (working != image) working.recycle();
                if (copy == null) throw new IOException("Could not prepare the photo for reading.");
                working = copy;
            }
            if (!reader.init(modelRoot.getAbsolutePath(), "eng", TessBaseAPI.OEM_LSTM_ONLY))
                throw new IOException("Could not open the bundled English reader.");
            reader.setPageSegMode(TessBaseAPI.PageSegMode.PSM_SPARSE_TEXT);
            reader.setImage(working);
            String text = reader.getUTF8Text();
            if (text == null || text.isEmpty() || reader.meanConfidence() < 45) return "";
            return text;
        } finally {
            reader.recycle();
            if (working != image) working.recycle();
        }
    }

    private static synchronized File installModel(Context context) throws IOException {
        // The hash prefix gives each shipped model its own complete install on upgrades.
        File root = new File(context.getNoBackupFilesDir(), "reader-7d4322bd");
        File directory = new File(root, "tessdata");
        File model = new File(directory, "eng.traineddata");
        if (model.length() == MODEL_BYTES) return root;
        if (!directory.mkdirs() && !directory.isDirectory())
            throw new IOException("Could not create the private reader directory.");
        File temporary = new File(directory, "eng.installing");
        try {
            try (InputStream input = context.getAssets().open("tessdata/eng.traineddata");
                 FileOutputStream output = new FileOutputStream(temporary)) {
                byte[] buffer = new byte[32768];
                int count;
                while ((count = input.read(buffer)) != -1) output.write(buffer, 0, count);
                output.getFD().sync();
            }
            if (temporary.length() != MODEL_BYTES || !temporary.renameTo(model))
                throw new IOException("Could not install the bundled English reader.");
            return root;
        } finally {
            if (temporary.exists()) temporary.delete();
        }
    }
}
