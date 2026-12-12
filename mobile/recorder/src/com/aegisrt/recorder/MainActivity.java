package com.aegisrt.recorder;

import android.Manifest;
import android.app.*;
import android.content.*;
import android.content.pm.PackageManager;
import android.graphics.*;
import android.hardware.camera2.*;
import android.hardware.camera2.params.StreamConfigurationMap;
import android.media.MediaRecorder;
import android.net.Uri;
import android.os.*;
import android.util.Size;
import android.view.*;
import android.widget.*;
import java.io.File;
import java.util.*;
import org.json.JSONObject;

public final class MainActivity extends Activity implements TextureView.SurfaceTextureListener {
    private static final int CAMERA_REQUEST = 3, EXPORT_REQUEST = 4, PHOTO_REQUEST = 5, VIDEO_REQUEST = 6;
    private final Handler main = new Handler(Looper.getMainLooper());
    private TextureView view;
    private TextView status;
    private Button action, library, observe, notes, live;
    private boolean observing;
    private File dir;
    private CameraDevice camera;
    private CameraCaptureSession session;
    private MediaRecorder recorder;
    private Recording clip;
    private Surface preview;
    private Size size;
    private int sensorAngle, cameraGeneration, sessionGeneration;
    private boolean foreground, opening, ready, exporting;
    private String exportId;
    private boolean exportZip;
    private String message = "";

    @Override public void onCreate(Bundle saved) {
        super.onCreate(saved);
        dir = getExternalFilesDir(null);
        if (dir == null) dir = getFilesDir();
        if (saved != null) {
            exportId = saved.getString("exportId");
            exportZip = saved.getBoolean("exportZip");
        }
        LinearLayout panel = new LinearLayout(this);
        panel.setOrientation(LinearLayout.VERTICAL);
        panel.setBackgroundColor(0xff131719);
        final int pad = Math.round(16 * getResources().getDisplayMetrics().density);
        panel.setPadding(pad, pad, pad, pad);
        panel.setOnApplyWindowInsetsListener((v, i) -> {
            v.setPadding(pad + i.getSystemWindowInsetLeft(), pad + i.getSystemWindowInsetTop(),
                    pad + i.getSystemWindowInsetRight(), pad + i.getSystemWindowInsetBottom());
            return i;
        });
        TextView title = new TextView(this);
        title.setText("AegisRT Recorder"); title.setTextSize(23); title.setTextColor(0xffe3efea);
        LinearLayout heading = new LinearLayout(this);
        heading.setGravity(Gravity.CENTER_VERTICAL);
        heading.addView(title, new LinearLayout.LayoutParams(0, -2, 1f));
        live = new Button(this, null, android.R.attr.borderlessButtonStyle);
        live.setAllCaps(false); live.setText("Live viewing");
        live.setOnClickListener(v -> showLiveViewing());
        heading.addView(live);
        panel.addView(heading);
        view = new TextureView(this);
        view.setSurfaceTextureListener(this);
        view.setContentDescription("Camera preview");
        panel.addView(view, new LinearLayout.LayoutParams(-1, 0, 1));
        status = new TextView(this); status.setTextSize(15); status.setTextColor(0xffc3d3d0);
        status.setPadding(0, pad / 2, 0, pad / 2);
        panel.addView(status);
        action = new Button(this);
        action.setAllCaps(false);
        action.setOnClickListener(v -> {
            if (clip != null) finishClip("user_stop", false, true);
            else if (!permission()) requestPermissions(new String[]{Manifest.permission.CAMERA}, CAMERA_REQUEST);
            else if (ready) startClip();
            else openCamera();
        });
        observe = new Button(this);
        observe.setText("Observe"); observe.setAllCaps(false);
        observe.setOnClickListener(v -> chooseSource());
        notes = new Button(this);
        notes.setAllCaps(false); notes.setText("Field notes");
        notes.setOnClickListener(v -> FieldNotes.open(this));
        LinearLayout captureRow = new LinearLayout(this);
        addControl(captureRow, observe); addControl(captureRow, action);
        panel.addView(captureRow);
        library = new Button(this);
        library.setAllCaps(false); library.setText("Recordings");
        library.setOnClickListener(v -> showRecordings());
        LinearLayout reviewRow = new LinearLayout(this);
        addControl(reviewRow, notes); addControl(reviewRow, library);
        panel.addView(reviewRow);
        setContentView(panel);
        restoreStatus();
        update();
    }

    private void showLiveViewing() {
        new AlertDialog.Builder(this).setTitle("Live viewing with ChatGPT")
                .setMessage("Start this before recording. Live viewing uses mobile data or Wi-Fi.\n\n"
                        + "1. Open a chat in the ChatGPT app and start a Voice conversation that offers Share Screen. Enable background conversations if needed.\n\n"
                        + "2. Choose Share Screen. In Android’s sharing prompt, select one app and choose AegisRT Recorder if offered. Sharing your entire screen can include other apps.\n\n"
                        + "3. Return here and tap Start recording. Ask about the scene in the phone’s Voice chat. Use Android’s sharing indicator to stop the broadcast.\n\n"
                        + "If Share Screen is unavailable, use Field notes to share a saved frame.")
                .setNegativeButton("Close", null)
                .setPositiveButton("Open ChatGPT", (d, w) -> {
                    Intent app = getPackageManager().getLaunchIntentForPackage("com.openai.chatgpt");
                    if (app != null) {
                        try { startActivity(app); return; }
                        catch (ActivityNotFoundException | SecurityException ignored) { }
                    }
                    message = "ChatGPT is unavailable on this phone."; update();
                }).show();
    }

    private static void addControl(LinearLayout row, Button button) {
        row.addView(button, new LinearLayout.LayoutParams(0, -2, 1f));
    }
    private void chooseSource() {
        new AlertDialog.Builder(this).setTitle("Observe offline")
                .setItems(new String[]{"Use camera view", "Choose photo", "Choose video"}, (dialog, index) -> {
                    if (index == 0) {
                        if (!permission()) {
                            requestPermissions(new String[]{Manifest.permission.CAMERA}, CAMERA_REQUEST);
                            return;
                        }
                        if (!ready || !view.isAvailable()) {
                            message = "Waiting for the camera. You can also choose a photo or video."; update(); return;
                        }
                        int w = view.getWidth(), h = view.getHeight();
                        float scale = Math.min(1f, 1600f / Math.max(w, h));
                        Bitmap frame = view.getBitmap(Math.max(1, Math.round(w * scale)), Math.max(1, Math.round(h * scale)));
                        if (frame == null) { message = "Camera frame unavailable. Try again."; update(); return; }
                        beginObservation();
                        Observations.save(this, frame, "Camera view", this::endObservation);
                    } else {
                        boolean photo = index == 1;
                        Intent pick = new Intent(Intent.ACTION_OPEN_DOCUMENT);
                        pick.addCategory(Intent.CATEGORY_OPENABLE);
                        pick.setType(photo ? "image/*" : "video/*");
                        pick.putExtra(Intent.EXTRA_LOCAL_ONLY, true);
                        try { startActivityForResult(pick, photo ? PHOTO_REQUEST : VIDEO_REQUEST); }
                        catch (ActivityNotFoundException e) { message = "No media picker available."; update(); }
                    }
                }).setNegativeButton("Cancel", null).show();
    }
    private void beginObservation() {
        observing = true; message = "Reading on this phone…"; update();
    }
    private void endObservation() { observing = false; message = ""; update(); }

    private boolean permission() {
        return checkSelfPermission(Manifest.permission.CAMERA) == PackageManager.PERMISSION_GRANTED;
    }
    private void restoreStatus() {
        String last = getPreferences(MODE_PRIVATE).getString("last", "");
        if (!RecordingFiles.validId(last)) return;
        JSONObject footer = Recording.footer(new File(dir, last + ".jsonl"));
        if (footer == null) message = "Last recording interrupted before it could be finalized.";
        else if ("saved".equals(footer.optString("video_status"))) message = "Last recording saved · " + last;
        else message = "Last video incomplete · " + last;
    }
    private void update() {
        view.setKeepScreenOn(clip != null);
        action.setText(clip != null ? "Stop recording" : permission() ? "Start recording" : "Allow camera");
        action.setEnabled(!observing && !exporting && (clip != null || ready || !permission() || (!opening && camera == null)));
        boolean idle = !observing && !exporting && clip == null;
        library.setEnabled(idle); notes.setEnabled(idle); observe.setEnabled(idle); live.setEnabled(idle);
        status.setText(message.isEmpty() ? (ready ? "Ready · observations run on this phone" : "Choose a photo, video, or camera view") : message);
    }
    @Override protected void onResume() { super.onResume(); foreground = true; openCamera(); }
    @Override protected void onPause() {
        foreground = false;
        closeCamera("activity_pause", false);
        super.onPause();
    }
    @Override public void onSurfaceTextureAvailable(SurfaceTexture s, int w, int h) { openCamera(); }
    @Override public void onSurfaceTextureSizeChanged(SurfaceTexture s, int w, int h) { fitPreview(); }
    @Override public void onSurfaceTextureUpdated(SurfaceTexture s) {}
    @Override public boolean onSurfaceTextureDestroyed(SurfaceTexture s) {
        closeCamera("surface_lost", false);
        return true;
    }
    @Override public void onRequestPermissionsResult(int code, String[] perms, int[] result) {
        super.onRequestPermissionsResult(code, perms, result);
        if (code == CAMERA_REQUEST) {
            if (permission()) { message = ""; openCamera(); }
            else message = "Allow camera access to start recording.";
            update();
        }
    }
    private void openCamera() {
        if (!foreground || !permission() || !view.isAvailable() || camera != null || opening) { update(); return; }
        CameraManager mgr = getSystemService(CameraManager.class);
        final int epoch = ++cameraGeneration;
        try {
            String selected = null;
            for (String id : mgr.getCameraIdList()) {
                CameraCharacteristics info = mgr.getCameraCharacteristics(id);
                Integer facing = info.get(CameraCharacteristics.LENS_FACING);
                if (facing == null || facing != CameraCharacteristics.LENS_FACING_BACK) continue;
                StreamConfigurationMap map = info.get(CameraCharacteristics.SCALER_STREAM_CONFIGURATION_MAP);
                if (map == null) continue;
                Size match = chooseSize(map);
                if (match == null) continue;
                selected = id; size = match;
                Integer angle = info.get(CameraCharacteristics.SENSOR_ORIENTATION);
                sensorAngle = angle == null ? 0 : angle;
                break;
            }
            if (selected == null) { message = "No compatible rear camera."; update(); return; }
            fitPreview();
            opening = true; update();
            mgr.openCamera(selected, new CameraDevice.StateCallback() {
                @Override public void onOpened(CameraDevice device) {
                    if (epoch != cameraGeneration || !foreground || !view.isAvailable()) { device.close(); return; }
                    opening = false; camera = device;
                    SurfaceTexture texture = view.getSurfaceTexture();
                    if (texture == null) { closeCamera("surface_lost", false); return; }
                    texture.setDefaultBufferSize(size.getWidth(), size.getHeight());
                    preview = new Surface(texture);
                    configure(null);
                }
                private void lost(CameraDevice device) {
                    device.close();
                    if (epoch != cameraGeneration) return;
                    if (clip == null) message = "Camera unavailable. Tap Start recording to retry.";
                    closeCamera("camera_lost", false);
                }
                @Override public void onDisconnected(CameraDevice device) { lost(device); }
                @Override public void onError(CameraDevice device, int err) { lost(device); }
            }, main);
        } catch (Exception e) {
            message = "Camera unavailable. Tap Start recording to retry.";
            closeCamera("camera_error", true);
        }
    }

    private Size chooseSize(StreamConfigurationMap map) {
        Size[] outputs = map.getOutputSizes(MediaRecorder.class);
        Size[] previews = map.getOutputSizes(SurfaceTexture.class);
        if (outputs == null || previews == null) return null;
        List<Size> compatible = Arrays.asList(previews);
        Size best = null;
        for (Size s : outputs) {
            if (!compatible.contains(s) || s.getWidth()>1920 || s.getHeight()>1080) continue;
            if (best == null || distance(s)<distance(best)) best = s;
        }
        return best;
    }
    private long distance(Size s) {
        return Math.abs((long)s.getWidth()-1280) + Math.abs((long)s.getHeight()-720);
    }
    private int rotation() { return getWindowManager().getDefaultDisplay().getRotation() * 90; }
    private void fitPreview() {
        int w = view.getWidth(), h = view.getHeight();
        if (size == null || w == 0 || h == 0) return;
        int displayRotation = rotation();
        int relative = (sensorAngle - displayRotation + 360) % 360;
        boolean swap = relative == 90 || relative == 270;
        float target = swap ? (float)size.getHeight()/size.getWidth() : (float)size.getWidth()/size.getHeight();
        float actual = (float)w/h;
        Matrix m = new Matrix();
        if (displayRotation == 90 || displayRotation == 270) {
            m.setScale((float)h/w, (float)w/h, w/2f, h/2f);
            m.postRotate(-displayRotation, w/2f, h/2f);
        } else if (displayRotation == 180) m.postRotate(180, w/2f, h/2f);
        m.postScale(Math.min(target/actual, 1f), Math.min(actual/target, 1f), w/2f,h/2f);
        view.setTransform(m);
    }

    private void configure(final Recording expected) {
        ready = false;
        final int generation = ++sessionGeneration;
        if (session != null) { session.close(); session = null; }
        update();
        try {
            List<Surface> targets = new ArrayList<>();
            targets.add(preview);
            if (expected != null) targets.add(recorder.getSurface());
            final CameraDevice device = camera;
            device.createCaptureSession(targets, new CameraCaptureSession.StateCallback() {
                private boolean current() {
                    return foreground && generation == sessionGeneration && camera == device && clip == expected;
                }
                @Override public void onConfigured(CameraCaptureSession s) {
                    if (!current()) { s.close(); return; }
                    session = s;
                    try {
                        CaptureRequest.Builder req = device.createCaptureRequest(expected == null ?
                                CameraDevice.TEMPLATE_PREVIEW : CameraDevice.TEMPLATE_RECORD);
                        for (Surface target : targets) req.addTarget(target);
                        CameraCaptureSession.CaptureCallback clock = expected == null ? null :
                                new CameraCaptureSession.CaptureCallback() {
                                    @Override public void onCaptureStarted(CameraCaptureSession from,
                                            CaptureRequest request, long ns, long frame) {
                                        if (current()) expected.observeFrame(ns);
                                    }
                                };
                        s.setRepeatingRequest(req.build(), clock, main);
                        if (expected != null) {
                            long before = Recording.now();
                            recorder.start();
                            expected.started(before, Recording.now());
                            message = "Recording · " + expected.id;
                            // While recording, let Android deliver interruption callbacks promptly.
                        } else ready = true;
                        update();
                    } catch (Exception e) { captureFailed(expected); }
                }
                @Override public void onConfigureFailed(CameraCaptureSession s) {
                    s.close();
                    if (current()) captureFailed(expected);
                }
            }, main);
        } catch (Exception e) {
            captureFailed(expected);
        }
    }
    private void captureFailed(Recording expected) {
        if (expected != null && expected == clip) finishClip("capture_error", true, true);
        else if (expected == null) {
            message = "Could not start preview. Tap Start recording to retry.";
            closeCamera("camera_error", true);
        }
    }

    private void startClip() {
        try {
            Recording r = new Recording(dir);
            clip = r;
            getPreferences(MODE_PRIVATE).edit().putString("last", r.id).commit();
            message = "Starting recording…";
            recorder = new MediaRecorder();
            recorder.setOnErrorListener((source, what, extra) -> {
                if (clip == r && recorder == source) finishClip("recorder_error", true, true);
            });
            recorder.setVideoSource(MediaRecorder.VideoSource.SURFACE);
            recorder.setOutputFormat(MediaRecorder.OutputFormat.MPEG_4);
            recorder.setOutputFile(r.video.getAbsolutePath());
            recorder.setVideoEncoder(MediaRecorder.VideoEncoder.H264);
            recorder.setVideoSize(size.getWidth(), size.getHeight());
            recorder.setVideoFrameRate(30);
            recorder.setVideoEncodingBitRate(4_000_000);
            recorder.setOrientationHint((sensorAngle - rotation() + 360) % 360);
            recorder.prepare();
            configure(r);
        } catch (Exception e) {
            if (clip != null) finishClip("start_error", true, true);
            else { message = "Could not create recording files."; update(); }
        }
    }
    private void finishClip(String reason, boolean damaged, boolean resumePreview) {
        Recording r = clip;
        if (r == null) return;
        clip = null;
        long stopIntent = Recording.now();
        ++sessionGeneration;
        if (session != null) {
            try { session.stopRepeating(); } catch (Exception ignored) {}
        }
        long duration = -1;
        if (recorder != null) {
            if (r.startedNs >= 0) {
                try { recorder.stop(); if (!damaged) duration = Recording.videoDuration(r.video); }
                catch (RuntimeException ignored) { duration = -1; }
            }
            try { recorder.release(); } catch (RuntimeException ignored) {}
            recorder = null;
        }
        if (r.video.length() == 0) r.video.delete();
        try {
            r.end(stopIntent, reason, duration);
            message = (duration > 0 ? "Saved · " : "Video incomplete · ") + r.id;
        } catch (Exception e) {
            message = "Log incomplete · " + r.id;
        }
        if (resumePreview && foreground && camera != null && view.isAvailable()) configure(null);
        else update();
    }
    private void closeCamera(String reason, boolean damaged) {
        ++cameraGeneration; ++sessionGeneration; ready = false; opening = false;
        finishClip(reason, damaged, false);
        if (session != null) { session.close(); session = null; }
        if (camera != null) { camera.close(); camera = null; }
        if (preview != null) { preview.release(); preview = null; }
        update();
    }
    private void showRecordings() {
        List<String> ids = RecordingFiles.completed(dir);
        if (ids.isEmpty()) { message = "No completed recordings yet."; update(); return; }
        String[] labels = new String[ids.size()];
        for (int i = 0; i < labels.length; i++) {
            String id = ids.get(i);
            JSONObject end = Recording.footer(new File(dir, id + ".jsonl"));
            labels[i] = id + "\n" + String.format(Locale.getDefault(), "%.1f seconds",
                    end.optLong("media_duration_ms") / 1000.0);
        }
        new AlertDialog.Builder(this).setTitle("Choose a recording")
                .setItems(labels, (d, i) -> chooseExport(ids.get(i)))
                .setNegativeButton("Cancel", null).show();
    }

    private void chooseExport(String id) {
        String[] choices = {"Review video", "Share video", "Save video & log (.zip)", "Save video (.mp4)"};
        new AlertDialog.Builder(this).setTitle("Selected recording")
                .setItems(choices, (d, i) -> {
                    File video = new File(dir, id + ".mp4");
                    if (i == 0) { VideoReviewActivity.open(this, video); return; }
                    if (i == 1) { FieldNotes.shareRecording(this, video); return; }
                    exportId = id; exportZip = (i == 2);
                    Intent save = new Intent(Intent.ACTION_CREATE_DOCUMENT);
                    save.addCategory(Intent.CATEGORY_OPENABLE);
                    save.setType(exportZip ? "application/zip" : "video/mp4");
                    save.putExtra(Intent.EXTRA_TITLE, id + (exportZip ? ".zip" : ".mp4"));
                    try { startActivityForResult(save, EXPORT_REQUEST); }
                    catch (ActivityNotFoundException e) {
                        exportId = null; message = "No document picker available."; update();
                    }
                }).setNegativeButton("Cancel", null).show();
    }

    @Override protected void onSaveInstanceState(Bundle out) {
        super.onSaveInstanceState(out);
        out.putString("exportId", exportId); out.putBoolean("exportZip", exportZip);
    }
    @Override protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request == PHOTO_REQUEST || request == VIDEO_REQUEST) {
            Uri selected = data == null ? null : data.getData();
            if (result == RESULT_OK && selected != null && ContentResolver.SCHEME_CONTENT.equals(selected.getScheme())) {
                if (request == VIDEO_REQUEST) VideoReviewActivity.open(this, selected);
                else {
                    beginObservation();
                    Observations.readPhoto(this, selected, this::endObservation);
                }
            }
            return;
        }
        if (request != EXPORT_REQUEST) return;
        final String id = exportId;
        final boolean zip = exportZip;
        exportId = null;
        final Uri uri = data == null ? null : data.getData();
        if (result != RESULT_OK || uri == null || !RecordingFiles.validId(id)) return;
        exporting = true; message = "Saving selected recording…"; update();
        new Thread(() -> {
            String text;
            try {
                RecordingFiles.export(getContentResolver(), uri, dir, id, zip);
                text = zip ? "Video and log saved to your chosen location." : "Video saved to your chosen location.";
            } catch (Exception e) {
                text = "Export could not finish. Choose a new filename and retry.";
            }
            final String outcome = text;
            runOnUiThread(() -> {
                if (isDestroyed()) return;
                exporting = false; message = outcome; update();
            });
        }, "AegisRT-Export").start();
    }
}
