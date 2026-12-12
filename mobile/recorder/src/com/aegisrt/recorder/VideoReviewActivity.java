package com.aegisrt.recorder;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.ClipData;
import android.content.ContentResolver;
import android.content.Intent;
import android.content.res.AssetFileDescriptor;
import android.graphics.Bitmap;
import android.media.MediaMetadataRetriever;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.Gravity;
import android.view.View;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.SeekBar;
import android.widget.TextView;
import android.widget.Toast;
import android.widget.VideoView;

import java.io.File;
import java.io.IOException;
import java.util.Locale;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

public final class VideoReviewActivity extends Activity {
    private static final int MAX_FRAME_EDGE = 1600;
    private final ExecutorService decoder = Executors.newSingleThreadExecutor();
    private final Handler main = new Handler(Looper.getMainLooper());
    private Uri source;
    private VideoView video;
    private ImageView poster;
    private TextView positionText, status;
    private SeekBar scrub;
    private Button play, read, share;
    private int duration, position;
    private volatile int generation;
    private boolean playing, busy, prepared, dragging, closing;
    private Bitmap frame;

    static void open(Activity activity, Uri uri) {
        if (uri == null || !ContentResolver.SCHEME_CONTENT.equals(uri.getScheme())) {
            Toast.makeText(activity, "Choose a video from the Android file picker.", Toast.LENGTH_LONG).show();
            return;
        }
        activity.startActivity(new Intent(activity, VideoReviewActivity.class)
                .setData(uri).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION));
    }

    static void open(Activity activity, File video) {
        try { open(activity, FieldNoteProvider.videoUri(activity, video)); }
        catch (IOException e) {
            Toast.makeText(activity, "This recording is unavailable or incomplete.", Toast.LENGTH_LONG).show();
        }
    }

    @Override public void onCreate(Bundle saved) {
        super.onCreate(saved);
        source = getIntent().getData();
        if (source == null || !ContentResolver.SCHEME_CONTENT.equals(source.getScheme())) {
            finish();
            return;
        }
        if (saved != null) position = saved.getInt("position");
        LinearLayout page = new LinearLayout(this);
        page.setOrientation(LinearLayout.VERTICAL);
        page.setBackgroundColor(0xff131719);
        int padding = Math.round(16 * getResources().getDisplayMetrics().density);
        page.setPadding(padding, padding, padding, padding);
        page.setOnApplyWindowInsetsListener((v, insets) -> {
            v.setPadding(padding + insets.getSystemWindowInsetLeft(), padding + insets.getSystemWindowInsetTop(),
                    padding + insets.getSystemWindowInsetRight(), padding + insets.getSystemWindowInsetBottom());
            return insets;
        });
        TextView title = new TextView(this);
        title.setText("Review video");
        title.setTextSize(23);
        page.addView(title);
        FrameLayout screen = new FrameLayout(this);
        video = new VideoView(this);
        video.setContentDescription("Video playback");
        screen.addView(video, new FrameLayout.LayoutParams(-1, -1, Gravity.CENTER));
        poster = new ImageView(this);
        poster.setBackgroundColor(0xff101415);
        poster.setContentDescription("Selected video frame");
        poster.setScaleType(ImageView.ScaleType.FIT_CENTER);
        screen.addView(poster, new FrameLayout.LayoutParams(-1, -1));
        page.addView(screen, new LinearLayout.LayoutParams(-1, 0, 1));
        positionText = new TextView(this);
        page.addView(positionText);
        scrub = new SeekBar(this);
        scrub.setContentDescription("Clip position");
        page.addView(scrub);
        status = new TextView(this);
        status.setText("Opening video…");
        status.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
        page.addView(status);
        LinearLayout controls = new LinearLayout(this);
        play = new Button(this);
        play.setAllCaps(false);
        play.setOnClickListener(v -> { if (playing) pauseAtCurrent(); else startPlayback(); });
        controls.addView(play, new LinearLayout.LayoutParams(0, -2, 1));
        read = new Button(this);
        read.setAllCaps(false);
        read.setText("Read this frame");
        read.setOnClickListener(v -> readFrame());
        controls.addView(read, new LinearLayout.LayoutParams(0, -2, 1));
        page.addView(controls);
        share = new Button(this);
        share.setAllCaps(false);
        share.setText("Share video");
        share.setOnClickListener(v -> shareClip());
        page.addView(share);
        setContentView(page);
        update();

        scrub.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            public void onStartTrackingTouch(SeekBar bar) {
                dragging = true;
                stopPlayback();
                discardFrame();
                update();
            }
            public void onProgressChanged(SeekBar bar, int value, boolean fromUser) {
                if (!fromUser) return;
                position = Math.min(value, Math.max(0, duration - 1));
                displayPosition();
                if (!dragging && prepared && !busy) {
                    stopPlayback();
                    preview();
                }
            }
            public void onStopTrackingTouch(SeekBar bar) {
                dragging = false;
                if (prepared && !busy) preview();
            }
        });
        video.setOnPreparedListener(player -> {
            if (closing || isFinishing()) return;
            prepared = true;
            duration = Math.max(0, player.getDuration());
            position = Math.max(0, Math.min(position, Math.max(0, duration - 1)));
            scrub.setMax(duration);
            if (duration == 0) {
                status.setText("This video has no seekable duration.");
                update();
            } else if (!busy && !playing) preview();
        });
        video.setOnCompletionListener(player -> {
            if (closing || isFinishing()) return;
            playing = false;
            main.removeCallbacks(clock);
            position = Math.max(0, duration - 1);
            preview();
        });
        video.setOnErrorListener((player, what, extra) -> {
            if (closing || isFinishing()) return true;
            playing = false;
            prepared = false;
            main.removeCallbacks(clock);
            discardFrame();
            status.setText("This video could not be played on this phone.");
            update();
            return true;
        });
        video.setVideoURI(source);
    }

    private final Runnable clock = new Runnable() {
        public void run() {
            if (!playing || isDestroyed()) return;
            position = Math.max(0, video.getCurrentPosition());
            scrub.setProgress(position);
            displayPosition();
            main.postDelayed(this, 250);
        }
    };

    private static String time(int ms) {
        return String.format(Locale.ROOT, "%d:%02d.%03d", ms / 60000, (ms / 1000) % 60, ms % 1000);
    }

    private void displayPosition() {
        positionText.setText(time(position) + "  /  " + time(duration));
    }

    private void update() {
        play.setText(playing ? "Pause" : "Play");
        boolean ready = prepared && !busy && duration > 0;
        play.setEnabled(ready && !dragging);
        scrub.setEnabled(ready);
        read.setEnabled(ready && !playing && !dragging && frame != null);
        share.setEnabled(ready && !dragging);
        displayPosition();
    }

    private void startPlayback() {
        if (busy || !prepared || duration == 0) return;
        discardFrame();
        if (position >= duration - 1) position = 0;
        poster.setVisibility(View.INVISIBLE);
        video.seekTo(position);
        video.start();
        playing = true;
        status.setText("Pause to read a frame.");
        update();
        main.post(clock);
    }

    private void stopPlayback() {
        if (playing) video.pause();
        playing = false;
        main.removeCallbacks(clock);
    }

    private void pauseAtCurrent() {
        position = Math.max(0, video.getCurrentPosition());
        stopPlayback();
        preview();
    }

    private void discardFrame() {
        generation++;
        poster.setImageDrawable(null);
        frame = null;
    }

    private void preview() {
        if (closing || isFinishing()) return;
        discardFrame();
        final int request = generation;
        final int requestedPosition = position;
        scrub.setProgress(position);
        video.seekTo(position);
        poster.setVisibility(View.VISIBLE);
        status.setText("Reading preview…");
        update();
        decoder.execute(() -> {
            if (generation != request) return;
            Bitmap result = null;
            try { result = extract(requestedPosition); }
            catch (IOException | RuntimeException ignored) { /* Status is shown below. */ }
            final Bitmap ready = result;
            main.post(() -> {
                if (generation != request || isFinishing() || isDestroyed()) {
                    if (ready != null) ready.recycle();
                    return;
                }
                frame = ready;
                poster.setImageBitmap(ready);
                status.setText(ready != null ? "Read the displayed frame to save a field note."
                        : "A still image could not be read at this position.");
                update();
            });
        });
    }

    private Bitmap extract(int millis) throws IOException {
        MediaMetadataRetriever retriever = new MediaMetadataRetriever();
        try (AssetFileDescriptor asset = getContentResolver().openAssetFileDescriptor(source, "r")) {
            if (asset == null) throw new IOException("Video unavailable.");
            if (asset.getDeclaredLength() >= 0)
                retriever.setDataSource(asset.getFileDescriptor(), asset.getStartOffset(), asset.getDeclaredLength());
            else retriever.setDataSource(asset.getFileDescriptor());
            int width = number(retriever, MediaMetadataRetriever.METADATA_KEY_VIDEO_WIDTH);
            int height = number(retriever, MediaMetadataRetriever.METADATA_KEY_VIDEO_HEIGHT);
            if (width <= 0 || height <= 0) throw new IOException("Missing frame size.");
            long micros = (long) millis * 1000;
            int rotation = number(retriever, MediaMetadataRetriever.METADATA_KEY_VIDEO_ROTATION);
            if (rotation == 90 || rotation == 270) {
                int swap = width; width = height; height = swap;
            }
            if (Build.VERSION.SDK_INT >= 27) {
                double scale = Math.min(1.0, (double) MAX_FRAME_EDGE / Math.max(width, height));
                return retriever.getScaledFrameAtTime(micros, MediaMetadataRetriever.OPTION_CLOSEST,
                        Math.max(1, (int) Math.round(width * scale)), Math.max(1, (int) Math.round(height * scale)));
            }
            // API 26 can decode only the full frame. Bound its size before allocation.
            if ((long) width * height > 4_194_304L) throw new IOException("Frame exceeds this device's preview limit.");
            return retriever.getFrameAtTime(micros, MediaMetadataRetriever.OPTION_CLOSEST);
        } finally {
            retriever.release();
        }
    }

    private static int number(MediaMetadataRetriever retriever, int key) {
        String value = retriever.extractMetadata(key);
        return value == null ? 0 : Integer.parseInt(value);
    }

    private void readFrame() {
        if (frame == null || busy || playing) return;
        busy = true;
        Bitmap selected = frame;
        frame = null;
        poster.setImageDrawable(null);
        status.setText("Reading selected frame…");
        update();
        Observations.save(this, selected, "Video frame near " + time(position), () -> {
            busy = false;
            if (!isFinishing() && !isDestroyed() && prepared) preview();
        });
    }

    private void shareClip() {
        if (!prepared || busy || closing || isFinishing()) return;
        if (playing) pauseAtCurrent();
        try {
            String type = getContentResolver().getType(source);
            if (type == null || !type.startsWith("video/")) type = "video/*";
            Intent send = new Intent(Intent.ACTION_SEND).setType(type)
                    .putExtra(Intent.EXTRA_STREAM, source).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
            send.setClipData(ClipData.newRawUri("Selected video", source));
            startActivity(Intent.createChooser(send, "Share video"));
        } catch (ActivityNotFoundException | SecurityException e) {
            Toast.makeText(this, "This video could not be shared.", Toast.LENGTH_LONG).show();
        }
    }

    @Override protected void onSaveInstanceState(Bundle out) {
        super.onSaveInstanceState(out);
        out.putInt("position", playing ? video.getCurrentPosition() : position);
    }

    @Override protected void onPause() {
        super.onPause();
        if (video != null && playing) pauseAtCurrent();
    }

    @Override protected void onDestroy() {
        closing = true;
        generation++;
        main.removeCallbacksAndMessages(null);
        decoder.shutdownNow();
        if (video != null) {
            video.setOnPreparedListener(null);
            video.setOnCompletionListener(null);
            video.setOnErrorListener(null);
            video.stopPlayback();
        }
        super.onDestroy();
    }
}
