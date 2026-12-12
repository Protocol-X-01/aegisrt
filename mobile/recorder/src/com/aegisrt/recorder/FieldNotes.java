package com.aegisrt.recorder;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.ActivityNotFoundException;
import android.content.ClipData;
import android.content.Context;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Typeface;
import android.net.Uri;
import android.view.View;
import android.widget.ArrayAdapter;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ListView;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

import org.json.JSONException;
import org.json.JSONObject;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.text.DateFormat;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Date;
import java.util.List;
import java.util.UUID;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.regex.Pattern;

final class FieldNotes {
    private static final Pattern NOTE_ID = Pattern.compile(
            "[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}");
    private static final int PHOTO_EDGE = 2048;
    private static final int METADATA_LIMIT = 192 * 1024;
    private static final ExecutorService READS = Executors.newSingleThreadExecutor();

    static boolean validId(String id) { return id != null && NOTE_ID.matcher(id).matches(); }

    private static File root(Context context) {
        return new File(context.getFilesDir(), "field-notes");
    }

    static File photo(Context context, String id) throws IOException {
        if (!validId(id)) throw new IOException("Invalid note.");
        File directory = new File(root(context), id);
        File image = new File(directory, "photo.jpg");
        if (!image.isFile() || !new File(directory, "note.json").isFile())
            throw new IOException("Photo unavailable.");
        return image;
    }

    // Call on a worker. A note becomes visible only after both files are complete.
    static String save(Context context, Bitmap image, String text, String observation) throws IOException {
        if (image == null || image.isRecycled()) throw new IOException("Photo unavailable.");
        String id = UUID.randomUUID().toString();
        byte[] metadata;
        try {
            metadata = new JSONObject().put("created", System.currentTimeMillis())
                    .put("text", text == null ? "" : text)
                    .put("observation", observation == null ? "" : observation)
                    .toString().getBytes(StandardCharsets.UTF_8);
        } catch (JSONException e) {
            throw new IOException("Could not prepare note.", e);
        }
        if (metadata.length > METADATA_LIMIT) throw new IOException("Note text is too large.");

        File directory = root(context);
        Files.createDirectories(directory.toPath());
        File pending = Files.createTempDirectory(directory.toPath(), ".pending-").toFile();
        File jpeg = new File(pending, "photo.jpg");
        File details = new File(pending, "note.json");
        Bitmap scaled = image;
        boolean committed = false;
        try {
            int largest = Math.max(image.getWidth(), image.getHeight());
            if (largest > PHOTO_EDGE) {
                double scale = (double) PHOTO_EDGE / largest;
                scaled = Bitmap.createScaledBitmap(image, Math.max(1, (int) Math.round(image.getWidth() * scale)),
                        Math.max(1, (int) Math.round(image.getHeight() * scale)), true);
            }
            try (FileOutputStream out = new FileOutputStream(jpeg)) {
                if (!scaled.compress(Bitmap.CompressFormat.JPEG, 90, out))
                    throw new IOException("Could not save the photo.");
                out.getFD().sync();
            }
            try (FileOutputStream out = new FileOutputStream(details)) {
                out.write(metadata);
                out.getFD().sync();
            }
            Files.move(pending.toPath(), new File(directory, id).toPath(), StandardCopyOption.ATOMIC_MOVE);
            committed = true;
            return id;
        } finally {
            if (scaled != image) scaled.recycle();
            if (!committed) {
                jpeg.delete();
                details.delete();
                pending.delete();
            }
        }
    }

    private static JSONObject read(File directory) throws IOException, JSONException {
        File details = new File(directory, "note.json");
        if (!details.isFile() || details.length() > METADATA_LIMIT) throw new IOException("Note unavailable.");
        return new JSONObject(new String(Files.readAllBytes(details.toPath()), StandardCharsets.UTF_8));
    }

    private static int dp(Context context, int value) {
        return Math.round(value * context.getResources().getDisplayMetrics().density);
    }

    private static TextView text(Activity activity, String value, int size, boolean bold) {
        TextView view = new TextView(activity);
        view.setText(value);
        view.setTextSize(size);
        if (bold) view.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        return view;
    }

    private static boolean active(Activity activity, AlertDialog dialog) {
        return !activity.isFinishing() && !activity.isDestroyed() && dialog.isShowing();
    }

    private static final class Entry {
        final String id;
        final String label;
        Entry(File directory, JSONObject details) {
            id = directory.getName();
            String excerpt = details.optString("text").trim();
            if (excerpt.isEmpty()) excerpt = details.optString("observation").trim();
            excerpt = excerpt.replaceAll("\\s+", " ");
            if (excerpt.length() > 72) excerpt = excerpt.substring(0, 71) + "…";
            label = timestamp(details) + (excerpt.isEmpty() ? "" : "\n" + excerpt);
        }
        @Override public String toString() { return label; }
    }

    private static String timestamp(JSONObject details) {
        return DateFormat.getDateTimeInstance(DateFormat.MEDIUM, DateFormat.SHORT)
                .format(new Date(details.optLong("created")));
    }

    static void open(Activity activity) {
        LinearLayout panel = new LinearLayout(activity);
        panel.setOrientation(LinearLayout.VERTICAL);
        TextView message = text(activity, "Loading notes…", 16, false);
        int pad = dp(activity, 20);
        message.setPadding(pad, pad, pad, pad);
        panel.addView(message);
        AlertDialog dialog = new AlertDialog.Builder(activity).setTitle("Field notes").setView(panel)
                .setNegativeButton("Close", null).show();
        READS.execute(() -> {
            List<Entry> entries = new ArrayList<>();
            File[] folders = root(activity).listFiles(file -> validId(file.getName()) && file.isDirectory());
            int skipped = 0;
            if (folders != null) {
                Arrays.sort(folders, (a, b) -> Long.compare(b.lastModified(), a.lastModified()));
                for (File folder : folders) {
                    try { entries.add(new Entry(folder, read(folder))); }
                    catch (IOException | JSONException e) { skipped++; }
                }
            }
            final boolean readProblem = skipped > 0 || (folders == null && root(activity).exists());
            activity.runOnUiThread(() -> {
                if (!active(activity, dialog)) return;
                if (entries.isEmpty()) {
                    message.setText(readProblem ? "Saved notes could not be read." : "Your saved photos and observations will appear here.");
                    return;
                }
                if (readProblem) message.setText("Some saved notes could not be read.");
                else message.setVisibility(View.GONE);
                ListView list = new ListView(activity);
                list.setAdapter(new ArrayAdapter<>(activity, android.R.layout.simple_list_item_1, entries));
                list.setOnItemClickListener((parent, view, index, row) -> show(activity, entries.get(index).id));
                panel.addView(list);
            });
        });
    }

    static void show(Activity activity, String id) {
        if (!validId(id)) return;
        ScrollView scroll = new ScrollView(activity);
        LinearLayout panel = new LinearLayout(activity);
        panel.setOrientation(LinearLayout.VERTICAL);
        int pad = dp(activity, 20);
        panel.setPadding(pad, pad / 2, pad, pad / 2);
        scroll.addView(panel);
        TextView loading = text(activity, "Opening photo…", 16, false);
        panel.addView(loading);
        AlertDialog dialog = new AlertDialog.Builder(activity).setTitle("Field note").setView(scroll)
                .setNegativeButton("Close", null).setNeutralButton("Save photo", null)
                .setPositiveButton("Share photo & text", null).show();
        dialog.getButton(AlertDialog.BUTTON_NEUTRAL).setEnabled(false);
        dialog.getButton(AlertDialog.BUTTON_POSITIVE).setEnabled(false);
        READS.execute(() -> {
            try {
                File jpeg = photo(activity, id);
                JSONObject note = read(jpeg.getParentFile());
                BitmapFactory.Options options = new BitmapFactory.Options();
                options.inJustDecodeBounds = true;
                BitmapFactory.decodeFile(jpeg.getPath(), options);
                if (options.outWidth <= 0 || options.outHeight <= 0 ||
                        Math.max(options.outWidth, options.outHeight) > PHOTO_EDGE) throw new IOException("Invalid photo.");
                options.inSampleSize = Math.max(options.outWidth, options.outHeight) > 1200 ? 2 : 1;
                options.inJustDecodeBounds = false;
                Bitmap preview = BitmapFactory.decodeFile(jpeg.getPath(), options);
                if (preview == null) throw new IOException("Invalid photo.");
                activity.runOnUiThread(() -> {
                    if (!active(activity, dialog)) { preview.recycle(); return; }
                    dialog.setTitle(timestamp(note));
                    panel.removeView(loading);
                    ImageView photo = new ImageView(activity);
                    photo.setAdjustViewBounds(true);
                    photo.setMaxHeight(dp(activity, 310));
                    photo.setScaleType(ImageView.ScaleType.FIT_CENTER);
                    photo.setImageBitmap(preview);
                    photo.setContentDescription("Saved field photo");
                    panel.addView(photo, new LinearLayout.LayoutParams(-1, -2));
                    String observation = note.optString("observation");
                    String recognized = note.optString("text");
                    if (!observation.isEmpty()) addSection(activity, panel, "Observation", observation);
                    addSection(activity, panel, "Printed text", recognized.isEmpty() ? "No printed text found." : recognized);
                    dialog.getButton(AlertDialog.BUTTON_NEUTRAL).setEnabled(true);
                    dialog.getButton(AlertDialog.BUTTON_NEUTRAL).setOnClickListener(v ->
                            FieldPhotoExportActivity.open(activity, id));
                    dialog.getButton(AlertDialog.BUTTON_POSITIVE).setEnabled(true);
                    dialog.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(v -> {
                        String caption = observation;
                        if (!recognized.isEmpty()) caption += (caption.isEmpty() ? "" : "\n\n") + recognized;
                        choose(activity, FieldNoteProvider.photoUri(activity, id), "image/jpeg", caption, "Share field photo");
                    });
                });
            } catch (IOException | JSONException e) {
                activity.runOnUiThread(() -> { if (active(activity, dialog)) loading.setText("This photo could not be opened."); });
            }
        });
    }

    private static void addSection(Activity activity, LinearLayout panel, String name, String value) {
        TextView header = text(activity, name, 15, true);
        header.setPadding(0, dp(activity, 14), 0, dp(activity, 4));
        panel.addView(header);
        TextView content = text(activity, value, 16, false);
        content.setTextIsSelectable(true);
        panel.addView(content);
    }

    static void shareRecording(Activity activity, File video) {
        try {
            Uri uri = FieldNoteProvider.videoUri(activity, video);
            choose(activity, uri, "video/mp4", "", "Share recording");
        } catch (IOException e) {
            Toast.makeText(activity, "This recording is unavailable or incomplete.", Toast.LENGTH_LONG).show();
        }
    }

    private static void choose(Activity activity, Uri uri, String type, String caption, String title) {
        Intent send = new Intent(Intent.ACTION_SEND).setType(type)
                .putExtra(Intent.EXTRA_STREAM, uri).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
        if (!caption.isEmpty()) send.putExtra(Intent.EXTRA_TEXT, caption);
        send.setClipData(ClipData.newRawUri(title, uri));
        try { activity.startActivity(Intent.createChooser(send, title)); }
        catch (ActivityNotFoundException e) {
            Toast.makeText(activity, "No sharing app is available.", Toast.LENGTH_LONG).show();
        }
    }

    private FieldNotes() {}
}
