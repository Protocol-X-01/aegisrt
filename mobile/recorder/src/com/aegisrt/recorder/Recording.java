package com.aegisrt.recorder;

import android.media.MediaMetadataRetriever;
import android.os.SystemClock;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;
import org.json.JSONException;
import org.json.JSONObject;

/** Single-owner, append-only evidence for a single clip; UI callbacks use the main looper. */
final class Recording {
    final File log, video;
    final String id;
    final long originNs;
    private final FileOutputStream out;
    long startedNs = -1, firstSensorNs = -1, lastSensorNs = -1;
    int frames;

    Recording(File dir) throws IOException, JSONException {
        String wall = new SimpleDateFormat("yyyyMMdd-HHmmss", Locale.US).format(new Date());
        log = File.createTempFile("aegisrt-" + wall + "-", ".jsonl", dir);
        id = log.getName().substring(0, log.getName().length() - 6);
        video = new File(dir, id + ".mp4");
        if (!video.createNewFile()) throw new IOException("Clip already exists.");
        out = new FileOutputStream(log);
        originNs = now();
        try {
            append(new JSONObject().put("type", "session").put("id", id).put("start", wall)
                    .put("clock", "elapsedRealtimeNanos").put("t", 0).put("mode", "recorder"));
        } catch (IOException | JSONException e) {
            out.close();
            throw e;
        }
    }

    static long now() { return SystemClock.elapsedRealtimeNanos(); }
    private double ms(long n) { return (n - originNs) / 1_000_000.0; }

    private void append(JSONObject value) throws IOException {
        out.write((value.toString() + "\n").getBytes(StandardCharsets.UTF_8));
        out.getFD().sync();
    }

    void started(long before, long after) throws JSONException, IOException {
        startedNs = after;
        append(new JSONObject().put("type", "video_start").put("t", ms(after))
                .put("start_call_ms", ms(before)));
    }

    void observeFrame(long sensorNs) {
        if (startedNs < 0 || sensorNs <= lastSensorNs) return;
        if (frames == 0) firstSensorNs = sensorNs;
        lastSensorNs = sensorNs;
        frames++;
    }

    void end(long stopIntentNs, String reason, long mediaDurationMs)
            throws IOException, JSONException {
        try {
            JSONObject end = new JSONObject().put("type", "end").put("id", id)
                    .put("end_reason", reason).put("t", ms(stopIntentNs))
                    .put("dur_s", ms(stopIntentNs) / 1000.0)
                    .put("video_start_ms", startedNs < 0 ? JSONObject.NULL : ms(startedNs))
                    .put("video_stop_ms", ms(stopIntentNs))
                    .put("video_status", mediaDurationMs > 0 ? "saved" : "incomplete")
                    .put("media_duration_ms", mediaDurationMs > 0 ? mediaDurationMs : JSONObject.NULL)
                    .put("capture_frames", frames)
                    .put("first_sensor_ns", frames == 0 ? JSONObject.NULL : firstSensorNs)
                    .put("last_sensor_ns", frames == 0 ? JSONObject.NULL : lastSensorNs);
            append(end);
        } finally {
            out.close();
        }
    }

    static long videoDuration(File f) {
        MediaMetadataRetriever reader = new MediaMetadataRetriever();
        try {
            reader.setDataSource(f.getAbsolutePath());
            if (!"yes".equals(reader.extractMetadata(MediaMetadataRetriever.METADATA_KEY_HAS_VIDEO))) return -1;
            return Long.parseLong(reader.extractMetadata(MediaMetadataRetriever.METADATA_KEY_DURATION));
        } catch (RuntimeException e) {
            return -1;
        } finally {
            try { reader.release(); } catch (Exception ignored) { }
        }
    }

    static JSONObject footer(File log) {
        if (!log.isFile() || log.length() <= 0 || log.length() > 32768) return null;
        try (BufferedReader reader = new BufferedReader(new InputStreamReader(
                new FileInputStream(log), StandardCharsets.UTF_8))) {
            String last = null;
            for (String s; (s = reader.readLine()) != null;) if (!s.isEmpty()) last = s;
            if (last == null) return null;
            JSONObject end = new JSONObject(last);
            if (!"end".equals(end.optString("type")) ||
                    !log.getName().equals(end.optString("id") + ".jsonl")) return null;
            return end;
        } catch (Exception e) { return null; }
    }
}
