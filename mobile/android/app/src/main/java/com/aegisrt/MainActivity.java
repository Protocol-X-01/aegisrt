package com.aegisrt;

import android.Manifest;
import android.app.Activity;
import android.content.pm.PackageManager;
import android.graphics.ImageFormat;
import android.graphics.Rect;
import android.graphics.SurfaceTexture;
import android.hardware.camera2.CameraAccessException;
import android.hardware.camera2.CameraCaptureSession;
import android.hardware.camera2.CameraCharacteristics;
import android.hardware.camera2.CameraDevice;
import android.hardware.camera2.CameraManager;
import android.hardware.camera2.CaptureRequest;
import android.hardware.camera2.CaptureResult;
import android.hardware.camera2.TotalCaptureResult;
import android.hardware.camera2.params.MeteringRectangle;
import android.hardware.camera2.params.StreamConfigurationMap;
import android.hardware.Sensor;
import android.hardware.SensorEvent;
import android.hardware.SensorEventListener;
import android.hardware.SensorManager;
import android.media.Image;
import android.media.ImageReader;
import android.os.Bundle;
import android.os.Handler;
import android.os.HandlerThread;
import android.util.Log;
import android.util.Size;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.TextureView;
import android.widget.Button;
import android.widget.TextView;
import android.widget.Toast;

import java.util.Arrays;
import java.io.BufferedWriter;
import java.io.File;
import java.io.FileWriter;
import java.io.IOException;

public class MainActivity extends Activity
        implements TextureView.SurfaceTextureListener, SensorEventListener {

    static {
        System.loadLibrary("aegisrt_mobile");
    }

    // UI
    private TextView resultTextView;
    private Button runTestButton;
    private Button placeTargetButton;
    private Button cameraButton;
    private TextureView previewView;

    // Synthetic test parameters
    private static final int GRID_ROWS = 10;
    private static final int GRID_COLS = 10;
    private double target_x = 0.5, target_y = 0.5;
    private double hint_x = 0.3, hint_y = 0.3;
    private double sigma = 0.15;

    // Camera
    private CameraDevice cameraDevice;
    private CameraCaptureSession captureSession;
    private ImageReader imageReader;
    private volatile HandlerThread cameraThread;
    private Handler cameraHandler;
    private String cameraId;
    private boolean cameraRunning = false;
    private boolean cameraRequested = false;

    // 60s moving-target tracking test: sight-focus + hit counting
    private Button trackButton;
    private boolean trackActive = false;
    private int trackHits = 0;          // frames where target detected AND Grover localized it
    private int trackDetections = 0;    // frames with motion detected
    private long trackStartMs = 0;
    private long trackLastSightMs = 0;
    private long trackLastLogMs = 0;
    private static final long TRACK_DURATION_MS = 60_000;
    private static final int TRACK_HIT_GOAL = 100;

    // Field recording: persistent, pullable session log (JSON lines) for outdoor use
    private Button recButton;
    private volatile boolean recActive;
    private final Handler mainHandler = new Handler(android.os.Looper.getMainLooper());
    private final Object logLock = new Object();
    private volatile long recordingGeneration;
    private volatile long failedRecording = -1;
    private volatile long previewGeneration;
    private Runnable recordingTimeout;
    private BufferedWriter recWriter;
    private boolean logError;
    private String recPath;
    private long recStartMs = 0;
    private int recHits = 0, recDets = 0;
    private long recLastSightMs = 0, recLastStatsMs = 0;
    private static final long REC_MAX_MS = 2 * 60 * 60_000; // safety auto-stop at 2 h

    // Video recording (MediaRecorder) - actual footage alongside the data log
    private android.media.MediaRecorder mediaRecorder;
    private Surface recorderSurface;
    private String videoPath;
    private boolean videoActive = false;
    private boolean videoPending = false;
    private boolean recorderStarted;
    private boolean recLogOnly = false;   // synthetic test: data log only, no video
    private Size mPrevSize;
    // Minimum motion SIGNIFICANCE (peak contrast / 64) to count as a real target.
    // Rejects weak sensor noise; runtime-tunable, lowered in Range/Macro for tiny
    // distant targets (birds/squirrel). A blob must exceed the mask threshold AND
    // this significance floor.
    private float detConfMin = 0.40f;

    // Range mode: tele lens + infinity/hyperfocal focus + crop-zoom + sensitivity
    private Button rangeButton;
    private Button macroButton;
    private boolean rangeMode = false;
    private boolean macroMode = false;   // small-target: tight AF + sensitive detect
    private float zoomFactor = 2.0f;      // digital crop-zoom (1x-5x), Range/SAR
    private String focusLabel = "AF";     // shown on the HUD
    private HudView hud;
    private android.widget.SeekBar zoomSeek;   // 1x-5x zoom slider
    // Search-grid resolution: finer in Range mode (SAR) so a tiny distant target
    // gets a precise cell and the quantum speedup grows with grid size. The TPU
    // hint stays 10x10; positions are normalized so any search resolution works.
    private int searchN = 10;

    // Multi-object tracking: one tracker per moving object, grows as needed.
    private static final int MAX_TRACKS = 32;
    private int retireFrames = 45;   // longer hold for small/fast targets (birds)
    private int lockedTrackId = -1;  // lock-on: keep aiming the same track
    private final java.util.ArrayList<Track> tracks = new java.util.ArrayList<>();
    private int nextTrackId = 1;
    // Focus arbitration: central centroid leads, salient peripheral motion can
    // capture attention (like an object at the corner of the eye).
    private int periphCaptureCount = 0;
    private int capturedTrackId = -1;
    private double lastAimX = 0.5, lastAimY = 0.5;
    private long lastAimMs = 0;
    private String focusSrc = "C";   // C=central, P=peripheral, L=lock
    // Lens-tap contrast-AF: drive the lens manually and hill-climb sharpness in
    // the target's own window (bypasses the camera's region-averaging AF).
    private boolean focusTapActive = false;
    private boolean autoFocusTap = false;
    private java.util.ArrayList<Float> tapQueue;
    private int tapIdx = 0;
    private boolean tapFineDone = false;
    private float tapBestFd = 0f, tapBestSharp = -1f;
    private float tapTargetX = 0.5f, tapTargetY = 0.5f;

    // Synthetic multi-object test (intent extra "synthetic_objects"): feeds N
    // moving discs through the same pipeline as the camera, no lens needed.
    private boolean syntheticActive = false;
    private int syntheticObjects = 0;
    private HandlerThread synthThread;
    private Handler synthHandler;
    private long synthFrameNo = 0;
    private final float[][] synthPos = new float[MAX_TRACKS][2];
    private final float[][] synthVel = new float[MAX_TRACKS][2];
    private int subGrid = 2;   // grid-of-grids blocks per side, set from centre tracker
    private int synthRadius = 14;  // synthetic disc radius; small => tiny-target test
    private final int[] synthRad = new int[MAX_TRACKS];  // per-object radius (mixed test)
    private boolean syntheticMixed = false;  // alternate big + tiny movers
    private boolean syntheticEgo = false;    // panning textured scene (drone-motion test)
    private byte[] egoTex;
    private int egoPanX = 0;
    private float vFovDeg = 0; // vertical field of view, for monocular ranging
    private float hFovDeg = 0; // horizontal field of view, for bearing

    private static class Track {
        int id; float x, y, conf; long lastFrame; int hits;
        float area;                // blob pixels / total (for monocular ranging)
        float vx, vy;              // EMA velocity (normalized units / frame)
        float coh;                 // motion coherence: |EMA v| / EMA|v| (smooth=1)
        float speedEma;            // EMA of instantaneous speed
        float eff;                 // effective significance = conf * coherence boost
        float gate = 1.0f;         // learned animal-probability (birdgate), EMA
        float depth, elev, bear;   // monocular 3D fix: range m, elevation deg, bearing deg
        boolean live;              // matched/spawned this frame (vs stale duplicate)
    }

    // Detection state
    private byte[] yFrame;
    private float[] background;
    private int frameW = 0, frameH = 0;
    private int frameCount = 0;
    private boolean backgroundSeeded = false;
    // Ego-motion compensation (drone): align the background to the moving
    // viewpoint before subtraction so platform motion isn't false targets.
    private boolean egoComp = false;
    private boolean egoAuto = true;    // auto-enable compensation when gyro shows flight
    private byte[] prevFrame;
    private float egoShiftX = 0f, egoShiftY = 0f;

    // Sensor (gyro)
    private SensorManager sensorManager;
    private Sensor gyroSensor;
    private float gyroX = 0f, gyroY = 0f;

    // Latest planner results
    private int lastLinearCells = 0, lastGridCells = 0;
    private long lastLinearNs = 0, lastGridNs = 0;

    // TFLite / NNAPI (TPU) grid-cell classifier
    private org.tensorflow.lite.Interpreter tflite;
    private boolean tfliteReady = false;
    private String tfliteStatus = "not loaded";
    private float[][][][] tfliteInput;
    private float[][] tfliteOutput;
    private long lastTfliteNs = 0;
    private static final int TFL_IN = 32;

    // Learned appearance gate (birdgate): scores a motion-candidate patch as
    // animal/bird vs vegetation/clutter, so focus prefers a bird over a moving twig.
    private org.tensorflow.lite.Interpreter birdGate;
    private boolean birdGateReady = false;
    private String gateStatus = "not loaded";
    private float[][][][] birdGateInput;
    private float[][] birdGateOutput;
    private final Object birdGateLock = new Object();
    private static final int GATE_IN = 48;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setContentView(R.layout.activity_main);
        if (getActionBar() != null) getActionBar().hide();

        resultTextView = findViewById(R.id.result_text);
        runTestButton = findViewById(R.id.run_test_button);
        placeTargetButton = findViewById(R.id.place_target_button);
        cameraButton = findViewById(R.id.camera_button);
        previewView = findViewById(R.id.preview);

        previewView.setSurfaceTextureListener(this);

        // Tap-to-focus: tap the preview to force a focus sweep on that spot.
        previewView.setOnTouchListener((v, ev) -> {
            if (ev.getAction() == MotionEvent.ACTION_DOWN && cameraRunning) {
                focusNow(ev.getX(), ev.getY());
                return true;
            }
            return false;
        });

        runTestButton.setOnClickListener(v -> runSearchComparison());
        placeTargetButton.setOnClickListener(v -> {
            target_x = Math.random();
            target_y = Math.random();
            hint_x = Math.random();
            hint_y = Math.random();
            resultTextView.setText(String.format(
                    "Target placed at (%.2f, %.2f)\nHint at (%.2f, %.2f)",
                    target_x, target_y, hint_x, hint_y));
        });
        cameraButton.setOnClickListener(v -> toggleCamera());

        trackButton = findViewById(R.id.track_button);
        trackButton.setOnClickListener(v -> startTrackTest());

        recButton = findViewById(R.id.rec_button);
        recButton.setOnClickListener(v -> { if (recActive) stopRecording(); else startRecording(); });

        rangeButton = findViewById(R.id.range_button);
        rangeButton.setOnClickListener(v -> toggleRange());
        macroButton = findViewById(R.id.macro_button);
        macroButton.setOnClickListener(v -> toggleMacro());
        hud = findViewById(R.id.hud);

        // Zoom slider 1.0x-5.0x (progress 0-40). Applies live; seamless during rec.
        zoomSeek = findViewById(R.id.zoom_seek);
        zoomSeek.setProgress(Math.round((zoomFactor - 1f) * 10f));
        zoomSeek.setOnSeekBarChangeListener(new android.widget.SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(android.widget.SeekBar sb, int progress, boolean fromUser) {
                zoomFactor = 1f + progress / 10f;
                if (fromUser && cameraRunning) applyZoomLive();
            }
            @Override public void onStartTrackingTouch(android.widget.SeekBar sb) { }
            @Override public void onStopTrackingTouch(android.widget.SeekBar sb) { }
        });

        sensorManager = (SensorManager) getSystemService(SENSOR_SERVICE);
        gyroSensor = sensorManager.getDefaultSensor(Sensor.TYPE_GYROSCOPE);

        initTflite();
        initBirdGate();

        // Synthetic multi-object test: adb shell am start -n com.aegisrt/.MainActivity
        //   --ei synthetic_objects 5
        int synthN = getIntent().getIntExtra("synthetic_objects", 0);
        synthRadius = Math.max(1, Math.min(14, getIntent().getIntExtra("synthetic_size", 14)));
        syntheticMixed = getIntent().getBooleanExtra("synthetic_mixed", false);
        syntheticEgo = getIntent().getBooleanExtra("synthetic_ego", false);
        if (synthN > 0) {
            final int n = synthN;
            previewView.post(() -> startSynthetic(n));
        }

        // Field automation: adb shell am start -n com.aegisrt/.MainActivity
        //   --ei auto_rec_seconds 30 [--ez range_mode true]
        // Starts the camera + Field Rec and stops after N seconds: repeatable
        // outdoor sessions / on-device verification without manual taps.
        if (getIntent().getBooleanExtra("range_mode", false)) {
            rangeMode = true;
            detConfMin = 0.16f;
            rangeButton.setText("Range:ON");
        }
        if (getIntent().getBooleanExtra("macro_mode", false)) {
            macroMode = true;
            rangeMode = false;
            zoomFactor = Math.max(zoomFactor, 3f);
            detConfMin = 0.13f;
            retireFrames = 90;
            macroButton.setText("Macro:ON");
        }
        int autoRec = getIntent().getIntExtra("auto_rec_seconds", 0);
        autoFocusTap = getIntent().getBooleanExtra("focus_tap", false);
        if (getIntent().hasExtra("ego_comp")) {
            egoComp = getIntent().getBooleanExtra("ego_comp", false);
            egoAuto = false;   // explicit override disables flight auto-detection
        }
        if (autoFocusTap) {
            previewView.post(() -> {
                cameraRequested = true;
                if (previewView.isAvailable() && !cameraRunning) startCamera();
            });
        }
        if (autoRec > 0) {
            final long ms = Math.min(autoRec, 7200) * 1000L;
            previewView.post(() -> {
                mainHandler.postDelayed(() -> { if (!recActive) startRecording(); }, 1200);
                mainHandler.postDelayed(() -> { if (recActive) stopRecording(); }, 1200 + ms);
            });
        }

        resultTextView.setText("AegisRT Mobile Demo\nReady to run tests\n\n" +
                "Run Test: synthetic planner comparison\n" +
                "Camera: live motion detect + gyro-hinted planner");
    }

    // ---------------- Synthetic planner comparison ----------------
    private void runSearchComparison() {
        try {
            long t0 = System.nanoTime();
            int linearResult = searchLinear(GRID_ROWS, GRID_COLS, target_x, target_y);
            long linearTime = System.nanoTime() - t0;

            t0 = System.nanoTime();
            int gridResult = searchGrid(GRID_ROWS, GRID_COLS, target_x, target_y,
                    hint_x, hint_y, sigma);
            long gridTime = System.nanoTime() - t0;

            double speedup = (double) linearResult / Math.max(1, gridResult);
            resultTextView.setText(String.format(
                    "SEARCH RESULTS\n" +
                    "==============\n" +
                    "Linear Search: %d cells (%.2f ms)\n" +
                    "Grid Search:   %d cells (%.2f ms)\n" +
                    "Speedup:       %.1fx fewer cells\n" +
                    "==============\n" +
                    "Target: (%.2f, %.2f)\n" +
                    "Hint:   (%.2f, %.2f)",
                    linearResult, linearTime / 1e6,
                    gridResult, gridTime / 1e6,
                    speedup, target_x, target_y, hint_x, hint_y));
        } catch (Exception e) {
            resultTextView.setText("Error: " + e.getMessage());
        }
    }

    // ---------------- Camera + sensor demo ----------------
    private void toggleCamera() {
        if (cameraRunning) {
            stopCamera();
        } else {
            if (checkSelfPermission(Manifest.permission.CAMERA)
                    != PackageManager.PERMISSION_GRANTED) {
                requestPermissions(new String[]{Manifest.permission.CAMERA}, 1);
                return;
            }
            cameraRequested = true;
            if (previewView.isAvailable())
                startCamera();
        }
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions,
                                           int[] grantResults) {
        if (requestCode == 1 && grantResults.length > 0
                && grantResults[0] == PackageManager.PERMISSION_GRANTED) {
            cameraRequested = true;
            if (previewView.isAvailable())
                startCamera();
        } else {
            Toast.makeText(this, "Camera permission denied", Toast.LENGTH_LONG).show();
        }
    }

    private void startCamera() {
        if (cameraThread != null || isFinishing() || isDestroyed()) return;
        if (syntheticActive) stopSynthetic();   // modes are mutually exclusive
        CameraManager manager = (CameraManager) getSystemService(CAMERA_SERVICE);
        try {
            cameraId = null;
            float bestFocal = 0f;
            for (String id : manager.getCameraIdList()) {
                CameraCharacteristics cc = manager.getCameraCharacteristics(id);
                Integer facing = cc.get(CameraCharacteristics.LENS_FACING);
                if (facing == CameraCharacteristics.LENS_FACING_BACK) {
                    if (rangeMode) {
                        // Range mode: pick the longest focal length (tele) for reach.
                        float[] fl = cc.get(CameraCharacteristics.LENS_INFO_AVAILABLE_FOCAL_LENGTHS);
                        float f = (fl != null && fl.length > 0) ? fl[0] : 0f;
                        Log.d("AegisRT", "camera " + id + " focal=" + f + "mm");
                        if (f > bestFocal) { bestFocal = f; cameraId = id; }
                    } else if (cameraId == null) {
                        cameraId = id;
                    }
                }
            }
            if (cameraId == null)
                cameraId = manager.getCameraIdList()[0];
            // Field of view for monocular ranging / spatial awareness.
            try {
                CameraCharacteristics cc = manager.getCameraCharacteristics(cameraId);
                float[] fl = cc.get(CameraCharacteristics.LENS_INFO_AVAILABLE_FOCAL_LENGTHS);
                android.util.SizeF phys = cc.get(CameraCharacteristics.SENSOR_INFO_PHYSICAL_SIZE);
                if (fl != null && fl.length > 0 && phys != null && fl[0] > 0) {
                    vFovDeg = (float) Math.toDegrees(2 * Math.atan(phys.getHeight() / (2 * fl[0])));
                    hFovDeg = (float) Math.toDegrees(2 * Math.atan(phys.getWidth() / (2 * fl[0])));
                }
            } catch (Exception e) { /* keep defaults */ }
            if (rangeMode)
                Log.d("AegisRT", "Range mode: selected camera " + cameraId
                        + " focal=" + bestFocal + "mm");
        } catch (CameraAccessException | RuntimeException e) {
            if (recActive) finishRecording(false, "camera_error", "Camera unavailable");
            resultTextView.setText("Camera error: " + e.getMessage());
            return;
        }

        cameraThread = new HandlerThread("CameraThread");
        cameraThread.start();
        cameraHandler = new Handler(cameraThread.getLooper());
        final HandlerThread openingThread = cameraThread;

        try {
            StreamConfigurationMap map = manager.getCameraCharacteristics(cameraId)
                    .get(CameraCharacteristics.SCALER_STREAM_CONFIGURATION_MAP);
            Size prevSize = chooseSize(map.getOutputSizes(SurfaceTexture.class), 640, 480);
            Size capSize = chooseSize(map.getOutputSizes(ImageFormat.YUV_420_888), 640, 480);
            frameW = capSize.getWidth();
            frameH = capSize.getHeight();
            yFrame = new byte[frameW * frameH];
            background = new float[frameW * frameH];
            prevFrame = new byte[frameW * frameH];
            backgroundSeeded = false;

            imageReader = ImageReader.newInstance(frameW, frameH,
                    ImageFormat.YUV_420_888, 2);
            imageReader.setOnImageAvailableListener(this::onImage, cameraHandler);

            manager.openCamera(cameraId, new CameraDevice.StateCallback() {
                @Override public void onOpened(CameraDevice cam) {
                    if (cameraThread != openingThread) { cam.close(); return; }
                    cameraDevice = cam;
                    startPreview(prevSize);
                }
                @Override public void onDisconnected(CameraDevice cam) {
                    cam.close();
                    runOnUiThread(() -> { if (cameraThread == openingThread) stopCamera(); });
                }
                @Override public void onError(CameraDevice cam, int error) {
                    cam.close();
                    runOnUiThread(() -> {
                        if (cameraThread == openingThread) {
                            stopCamera();
                            Toast.makeText(MainActivity.this, "Camera open error " + error, Toast.LENGTH_LONG).show();
                        }
                    });
                }
            }, cameraHandler);
        } catch (Exception e) {
            stopCamera();
            resultTextView.setText("Camera setup: " + e.getMessage());
        }
    }

    private synchronized void startPreview(Size prevSize) {
        long generation = ++previewGeneration;
        final long logGeneration = recordingGeneration;
        try {
            mPrevSize = prevSize;
            SurfaceTexture st = previewView.getSurfaceTexture();
            st.setDefaultBufferSize(prevSize.getWidth(), prevSize.getHeight());
            Surface preview = new Surface(st);
            Surface reader = imageReader.getSurface();

            // Prepare the video recorder if a recording was requested.
            if (videoPending && frameW > 0) {
                if (prepareVideoRecorder()) {
                    videoActive = true;
                } else {
                    recordingFailed(logGeneration, "Video recorder could not start");
                }
                videoPending = false;
            }

            java.util.List<Surface> surfaces = new java.util.ArrayList<>();
            surfaces.add(preview);
            surfaces.add(reader);
            if (videoActive && recorderSurface != null) surfaces.add(recorderSurface);

            final android.media.MediaRecorder configuredRecorder = mediaRecorder;
            cameraDevice.createCaptureSession(surfaces,
                    new CameraCaptureSession.StateCallback() {
                        @Override
                        public void onConfigured(CameraCaptureSession session) {
                            if (generation != previewGeneration) { session.close(); return; }
                            captureSession = session;
                            try {
                                CaptureRequest.Builder req = cameraDevice
                                        .createCaptureRequest(CameraDevice.TEMPLATE_RECORD);
                                req.addTarget(preview);
                                req.addTarget(reader);
                                if (videoActive && recorderSurface != null)
                                    req.addTarget(recorderSurface);
                                req.set(CaptureRequest.CONTROL_AE_MODE,
                                        CaptureRequest.CONTROL_AE_MODE_ON);
                                req.set(CaptureRequest.CONTROL_AWB_MODE,
                                        CaptureRequest.CONTROL_AWB_MODE_AUTO);
                                if (rangeMode) {
                                    applyRangeOptics(req);
                                    session.setRepeatingRequest(req.build(), null, cameraHandler);
                                    session.capture(req.build(),
                                            new CameraCaptureSession.CaptureCallback() {
                                                @Override public void onCaptureCompleted(
                                                        CameraCaptureSession s, CaptureRequest r,
                                                        TotalCaptureResult result) {
                                                    Float fd = result.get(CaptureResult.LENS_FOCUS_DISTANCE);
                                                    Log.d("AegisRT", "Range readback: focus_distance="
                                                            + fd + " diopters (0=infinity)");
                                                    if (fd == null) focusLabel = "AF";
                                                }
                                            }, cameraHandler);
                                } else {
                                    req.set(CaptureRequest.CONTROL_AF_MODE, pickAfMode());
                                    if (macroMode) applyCropZoom(req);
                                    focusLabel = "AF";
                                    session.setRepeatingRequest(req.build(), null, cameraHandler);
                                    cameraHandler.postDelayed(() -> focusNow(
                                            previewView.getWidth() / 2f,
                                            previewView.getHeight() / 2f), 700);
                                }
                                // Start capturing video once the session is live.
                                // !recorderStarted: a seamless rebuild (e.g. Range
                                // toggle mid-rec) must NOT start the recorder twice.
                                synchronized (MainActivity.this) {
                                    if (configuredRecorder != null && mediaRecorder == configuredRecorder
                                            && recActive && logGeneration == recordingGeneration
                                            && !recorderStarted) {
                                        try {
                                            configuredRecorder.start();
                                            recorderStarted = true;
                                        } catch (RuntimeException e) {
                                            recordingFailed(logGeneration, "Video recorder could not start");
                                        }
                                    }
                                }
                            } catch (CameraAccessException | IllegalStateException e) {
                                recordingFailed(logGeneration, "Camera session interrupted");
                            }
                        }
                        @Override
                        public void onConfigureFailed(CameraCaptureSession session) {
                            if (generation == previewGeneration) recordingFailed(logGeneration, "Camera configuration failed");
                        }
                    }, cameraHandler);
            cameraRunning = true;
            if (autoFocusTap) {
                cameraHandler.postDelayed(() -> {
                    float tx = 0.5f, ty = 0.5f;
                    if (!tracks.isEmpty()) { tx = tracks.get(0).x; ty = tracks.get(0).y; }
                    startFocusTap(tx, ty);
                }, 1500);
            }
            if (gyroSensor != null)
                sensorManager.registerListener(this, gyroSensor,
                        SensorManager.SENSOR_DELAY_GAME);
        } catch (Exception e) {
            recordingFailed(logGeneration, "Camera preview failed");
            runOnUiThread(() -> resultTextView.setText("Preview error: " + e.getMessage()));
        }
    }

    // Clockwise rotation to apply to the encoded frames so the saved video is
    // upright in the operator's current orientation. Standard Camera2 recipe:
    // (sensorOrientation - deviceRotation + 360) % 360, where deviceRotation is
    // the surface rotation in 90-degree steps (ROTATION_0 = 0, _90 = 1, ...).
    private int videoOrientationDegrees() {
        int sensor = 0;
        try {
            CameraManager m = (CameraManager) getSystemService(CAMERA_SERVICE);
            if (m != null && cameraId != null) {
                CameraCharacteristics cc = m.getCameraCharacteristics(cameraId);
                Integer so = cc.get(CameraCharacteristics.SENSOR_ORIENTATION);
                if (so != null) sensor = so;
            }
        } catch (Exception ignored) { }
        int deviceRotation = 0;
        try {
            android.view.Display d = getWindowManager().getDefaultDisplay();
            switch (d.getRotation()) {
                case Surface.ROTATION_90:  deviceRotation = 90;  break;
                case Surface.ROTATION_180: deviceRotation = 180; break;
                case Surface.ROTATION_270: deviceRotation = 270; break;
                default:                   deviceRotation = 0;   break;
            }
        } catch (Exception ignored) { }
        Log.d("AegisRT", "video rotation inputs: sensor=" + sensor
                + " display=" + deviceRotation + " cameraId=" + cameraId);
        // The recorder surface here already carries the sensor's orientation;
        // the hint must undo it so players show the clip upright. Verified
        // on-device: sensor=90, display=0 needs a 270 hint (stored as +90).
        return (deviceRotation - sensor + 360) % 360;
    }

    // Set up MediaRecorder writing an MP4 next to the session log.
    private boolean prepareVideoRecorder() {
        try {
            mediaRecorder = new android.media.MediaRecorder();
            final long generation = recordingGeneration;
            mediaRecorder.setOnErrorListener((failed, what, extra) ->
                    recordingFailed(generation, "Video recorder reported an error"));
            mediaRecorder.setVideoSource(android.media.MediaRecorder.VideoSource.SURFACE);
            mediaRecorder.setOutputFormat(android.media.MediaRecorder.OutputFormat.MPEG_4);
            mediaRecorder.setVideoEncoder(android.media.MediaRecorder.VideoEncoder.H264);
            mediaRecorder.setVideoSize(frameW, frameH);
            mediaRecorder.setVideoFrameRate(30);
            mediaRecorder.setVideoEncodingBitRate(4_000_000);
            mediaRecorder.setOutputFile(videoPath);
            // The app renders a landscape camera view inside a portrait window.
            // MediaRecorder writes the raw sensor frames, so without an
            // orientation hint the saved MP4 is rotated 90 deg relative to what
            // the operator saw. Compensate for the sensor's native orientation
            // and the current display rotation so the clip is upright.
            int hint = videoOrientationDegrees();
            Log.d("AegisRT", "video orientation hint=" + hint
                    + " (sensor/display compensation)");
            mediaRecorder.setOrientationHint(hint);
            mediaRecorder.prepare();
            recorderSurface = mediaRecorder.getSurface();
            return true;
        } catch (Exception e) {
            Log.e("AegisRT", "prepareVideo: " + e.getMessage());
            releaseVideo();
            return false;
        }
    }

    private void releaseVideo() {
        if (mediaRecorder != null) {
            try { mediaRecorder.reset(); } catch (Exception e) { /* ignore */ }
            try { mediaRecorder.release(); } catch (Exception e) { /* ignore */ }
            mediaRecorder = null;
        }
        if (recorderSurface != null) { recorderSurface.release(); recorderSurface = null; }
        videoActive = false;
        recorderStarted = false;
    }

    // Rebuild the capture session (to add/remove the recorder surface).
    private void rebuildSession() {
        if (cameraDevice == null || mPrevSize == null) return;
        if (captureSession != null) { captureSession.close(); captureSession = null; }
        startPreview(mPrevSize);
    }

    // Pick the best continuous autofocus mode the lens actually supports.
    private int pickAfMode() {
        try {
            CameraManager m = (CameraManager) getSystemService(CAMERA_SERVICE);
            int[] modes = m.getCameraCharacteristics(cameraId)
                    .get(CameraCharacteristics.CONTROL_AF_AVAILABLE_MODES);
            if (modes != null) {
                // Video first: this is a live video feed (drone), so use the
                // video-continuous mode - smooth tracking, no picture-mode hunting.
                int[] want = {
                        CameraCharacteristics.CONTROL_AF_MODE_CONTINUOUS_VIDEO,
                        CameraCharacteristics.CONTROL_AF_MODE_CONTINUOUS_PICTURE,
                        CameraCharacteristics.CONTROL_AF_MODE_AUTO };
                for (int w : want)
                    for (int have : modes)
                        if (have == w) return w;
            }
        } catch (Exception e) { /* fall through to default */ }
        return CaptureRequest.CONTROL_AF_MODE_CONTINUOUS_PICTURE;
    }

    // Force an ACTIVE autofocus sweep: the lens physically scans its focus range
    // and locks on the highest-contrast region. Continuous mode alone can sit
    // "locked" at the wrong distance; a trigger guarantees a real re-focus.
    // (x,y) are view coordinates; pass the centre for an auto sweep.
    private void focusNow(float x, float y) {
        if (captureSession == null || cameraDevice == null) return;
        try {
            SurfaceTexture st = previewView.getSurfaceTexture();
            if (st == null) return;
            final Surface preview = new Surface(st);
            final Surface reader = imageReader.getSurface();

            CameraManager m = (CameraManager) getSystemService(CAMERA_SERVICE);
            Rect sensor = m.getCameraCharacteristics(cameraId)
                    .get(CameraCharacteristics.SENSOR_INFO_ACTIVE_ARRAY_SIZE);
            CaptureRequest.Builder req = cameraDevice
                    .createCaptureRequest(CameraDevice.TEMPLATE_RECORD);
            req.addTarget(preview);
            req.addTarget(reader);
            if (videoActive && recorderSurface != null) req.addTarget(recorderSurface);
            if (sensor != null && previewView.getWidth() > 0) {
                int cx = (int) (x / previewView.getWidth() * sensor.width());
                int cy = (int) (y / previewView.getHeight() * sensor.height());
                int half = Math.max(sensor.width(), sensor.height()) / 16;
                Rect r = new Rect(Math.max(0, cx - half), Math.max(0, cy - half),
                        Math.min(sensor.width(), cx + half),
                        Math.min(sensor.height(), cy + half));
                MeteringRectangle mr = new MeteringRectangle(r,
                        MeteringRectangle.METERING_WEIGHT_MAX);
                req.set(CaptureRequest.CONTROL_AF_REGIONS, new MeteringRectangle[]{mr});
                req.set(CaptureRequest.CONTROL_AE_REGIONS, new MeteringRectangle[]{mr});
            }
            req.set(CaptureRequest.CONTROL_AF_MODE, CaptureRequest.CONTROL_AF_MODE_AUTO);
            req.set(CaptureRequest.CONTROL_AF_TRIGGER, CaptureRequest.CONTROL_AF_TRIGGER_START);
            req.set(CaptureRequest.CONTROL_AE_MODE, CaptureRequest.CONTROL_AE_MODE_ON);
            req.set(CaptureRequest.CONTROL_AWB_MODE, CaptureRequest.CONTROL_AWB_MODE_AUTO);
            captureSession.capture(req.build(), new CameraCaptureSession.CaptureCallback() {
                @Override public void onCaptureCompleted(CameraCaptureSession s,
                        CaptureRequest r, TotalCaptureResult result) {
                    Integer af = result.get(CaptureResult.CONTROL_AF_STATE);
                    Log.d("AegisRT", "focus sweep done, AF state=" + af);
                    // Resume continuous AF so a moving platform stays sharp.
                    cameraHandler.postDelayed(() -> {
                        try {
                            CaptureRequest.Builder cont = cameraDevice
                                    .createCaptureRequest(CameraDevice.TEMPLATE_RECORD);
                            cont.addTarget(preview);
                            cont.addTarget(reader);
                            if (videoActive && recorderSurface != null) cont.addTarget(recorderSurface);
                            cont.set(CaptureRequest.CONTROL_AF_MODE, pickAfMode());
                            cont.set(CaptureRequest.CONTROL_AE_MODE, CaptureRequest.CONTROL_AE_MODE_ON);
                            cont.set(CaptureRequest.CONTROL_AWB_MODE, CaptureRequest.CONTROL_AWB_MODE_AUTO);
                            if (captureSession != null)
                                captureSession.setRepeatingRequest(cont.build(), null, cameraHandler);
                        } catch (Exception e) { Log.w("AegisRT", "resume AF: " + e.getMessage()); }
                    }, 900);
                }
            }, cameraHandler);
        } catch (Exception e) {
            Log.w("AegisRT", "focusNow: " + e.getMessage());
        }
    }

    // Associate motion blobs to trackers (nearest within radius on the PREDICTED
    // position, so a fast bird stays associated), spawn a new tracker per unmatched
    // object, retire stale ones. Count grows with objects. Blobs are 4-float:
    // {cx, cy, significance, area}.
    private void updateTracks(float[] blobs, long frame) {
        int K = blobs.length / 4;
        // Match only against tracks present at frame start: the list grows as
        // unmatched blobs spawn new tracks, and a fixed-size matched[] indexed
        // by the growing list would overflow (and double-assign one object).
        int origN = tracks.size();
        boolean[] matched = new boolean[origN];
        for (int t = 0; t < origN; t++) tracks.get(t).live = false;
        for (int b = 0; b < K; b++) {
            float x = blobs[4*b], y = blobs[4*b+1], c = blobs[4*b+2], area = blobs[4*b+3];
            int best = -1;
            float bd = Float.POSITIVE_INFINITY;
            for (int t = 0; t < origN; t++) {
                if (matched[t]) continue;
                Track tr = tracks.get(t);
                float px = tr.x + tr.vx, py = tr.y + tr.vy;   // predicted position
                float d = (float) Math.hypot(px - x, py - y);
                // Adaptive gate: a fast mover (bird, fast drone) can travel far
                // in one frame. Widen the association radius with the track's
                // own measured speed so it keeps its identity instead of being
                // retired and respawned with a new id every frame. Cap it well
                // below the inter-object spacing to avoid swapping neighbours.
                float speed = (float) Math.hypot(tr.vx, tr.vy);
                float radius = Math.min(0.45f, 0.15f + 2.0f * speed);
                // Compare by d/radius so a fast track's wider gate is usable,
                // but still prefer the genuinely nearest candidate.
                float score = d / radius;
                if (d < radius && score < bd) { bd = score; best = t; }
            }
            if (best >= 0) {
                Track tr = tracks.get(best);
                float dx = x - tr.x, dy = y - tr.y;
                tr.vx = 0.7f * tr.vx + 0.3f * dx;
                tr.vy = 0.7f * tr.vy + 0.3f * dy;
                float inst = (float) Math.hypot(dx, dy);
                tr.speedEma = 0.7f * tr.speedEma + 0.3f * inst;
                float sm = (float) Math.hypot(tr.vx, tr.vy);
                tr.coh = 0.7f * tr.coh + 0.3f * (sm / Math.max(inst, 1e-6f));
                tr.x = x; tr.y = y; tr.conf = c; tr.area = area;
                tr.lastFrame = frame; tr.hits++;
                tr.live = true;
                float[] sp = spatial(x, y, area);
                tr.depth = sp[0]; tr.elev = sp[1]; tr.bear = sp[2];
                matched[best] = true;
            } else if (tracks.size() < MAX_TRACKS) {
                Track tr = new Track();
                tr.id = nextTrackId++;
                tr.x = x; tr.y = y; tr.conf = c; tr.area = area;
                tr.lastFrame = frame; tr.hits = 1;
                tr.live = true; tr.coh = 0.5f;
                float[] sp = spatial(x, y, area);
                tr.depth = sp[0]; tr.elev = sp[1]; tr.bear = sp[2];
                tracks.add(tr);
            }
        }
        for (int t = tracks.size() - 1; t >= 0; t--)
            if (frame - tracks.get(t).lastFrame > retireFrames) tracks.remove(t);
        // Consolidate duplicates into one tracker on the confidence-weighted
        // centroid. Two LIVE tracks are separate objects (distinct blobs this
        // frame): merge them only when nearly coincident (one object split in
        // two). A stale duplicate near a live track is absorbed at wider radius.
        for (int a = 0; a < tracks.size(); a++) {
            for (int b = tracks.size() - 1; b > a; b--) {
                Track ta = tracks.get(a), tb = tracks.get(b);
                double d = Math.hypot(ta.x - tb.x, ta.y - tb.y);
                double rad = (ta.live && tb.live) ? 0.04 : 0.10;
                if (d < rad) {
                    float w = ta.conf + tb.conf;
                    if (w > 0) {
                        ta.x = (ta.x * ta.conf + tb.x * tb.conf) / w;
                        ta.y = (ta.y * ta.conf + tb.y * tb.conf) / w;
                    }
                    ta.conf = Math.max(ta.conf, tb.conf);
                    ta.area = Math.max(ta.area, tb.area);
                    ta.hits += tb.hits;
                    tracks.remove(b);
                }
            }
        }
        // Effective significance = peak contrast * coherence boost: a smooth mover
        // (bird in flight) outranks jittering clutter (wind-blown leaves) of equal
        // contrast. Any size: conf is peak contrast, not area.
        for (Track tr : tracks) {
            float boost = 0.6f + 0.8f * Math.min(1f, tr.coh);
            float gf = 0.3f + 0.7f * tr.gate;   // learned gate: animal kept, clutter suppressed
            tr.eff = tr.conf * boost * gf;
        }
        // Primary/centre tracker = most significant coherent mover, kept at index 0.
        tracks.sort((a, b) -> Float.compare(b.eff, a.eff));
    }

    // Monocular spatial fix (estimate): range from apparent size + vertical FOV,
    // elevation / bearing from screen position relative to the horizon/centre.
    // Real-world height assumed by size class (bird / person / vehicle).
    // area = blob pixels / total pixels (apparent size), NOT significance.
    private float[] spatial(float x, float y, float area) {
        float vfov = vFovDeg > 0 ? vFovDeg : 50f;
        float hfov = hFovDeg > 0 ? hFovDeg : 65f;
        float fracH = (float) Math.sqrt(Math.max(area, 1e-6f));
        float realH;
        if (area < 0.002f) realH = 0.3f;
        else if (area < 0.05f) realH = 1.7f;
        else realH = 1.5f;
        double tanHalf = Math.tan(Math.toRadians(vfov / 2));
        float dist = (float) (realH / (2 * tanHalf * fracH));
        float elev = (0.5f - y) * vfov;
        float bear = (x - 0.5f) * hfov;
        return new float[]{dist, elev, bear};
    }

    // ---- 60s moving-target tracking test ----
    private void startTrackTest() {
        if (trackActive) return;
        if (!cameraRunning) {
            cameraRequested = true;
            if (previewView.isAvailable()) startCamera();
        }
        trackHits = 0;
        trackDetections = 0;
        trackStartMs = System.currentTimeMillis();
        trackLastSightMs = 0;
        trackLastLogMs = trackStartMs;
        trackActive = true;
        previewView.setKeepScreenOn(true);
        Log.d("AegisRT", "TRACK TEST start: 60s, goal >= " + TRACK_HIT_GOAL
                + " hits, sight-focus on the moving target");
        runOnUiThread(() -> resultTextView.setText(
                "TRACK TEST running 60s...\nKeep the target moving in view.\nGoal: >= "
                        + TRACK_HIT_GOAL + " hits"));
        new Handler(android.os.Looper.getMainLooper())
                .postDelayed(this::finishTrackTest, TRACK_DURATION_MS);
    }

    private void finishTrackTest() {
        if (!trackActive) return;
        trackActive = false;
        previewView.setKeepScreenOn(false);
        long elapsed = System.currentTimeMillis() - trackStartMs;
        boolean pass = trackHits >= TRACK_HIT_GOAL;
        final String msg = String.format(
                "TRACK TEST done in %.1fs: %d hits / %d detections - %s (goal %d)",
                elapsed / 1000.0, trackHits, trackDetections,
                pass ? "PASS" : "FAIL", TRACK_HIT_GOAL);
        Log.d("AegisRT", msg);
        runOnUiThread(() -> resultTextView.setText(msg + "\n" + lastResultText()));
    }

    // ---- Synthetic multi-object test: N moving discs through the real pipeline ----
    private void startSynthetic(int n) {
        if (syntheticActive) return;
        if (cameraRunning) stopCamera();        // modes are mutually exclusive
        syntheticObjects = Math.max(1, Math.min(n, MAX_TRACKS));
        frameW = 640; frameH = 480;
        yFrame = new byte[frameW * frameH];
        background = new float[frameW * frameH];
        prevFrame = new byte[frameW * frameH];
        egoPanX = 0;
        if (syntheticEgo) {
            // Structured (blurred) texture; panning it frame-to-frame simulates drone
            // flight. Smooth blobs survive downsampling so motion estimation is reliable.
            float[] tex = new float[frameW * frameH];
            java.util.Random tr = new java.util.Random(123);
            for (int i = 0; i < tex.length; i++) tex[i] = 60 + tr.nextInt(120);
            for (int pass = 0; pass < 1; pass++) {
                float[] tmp = new float[tex.length];
                for (int y = 0; y < frameH; y++)
                    for (int x = 0; x < frameW; x++) {
                        int p = y * frameW + x;
                        int xm = (x - 1 + frameW) % frameW, xp = (x + 1) % frameW;
                        int ym = (y - 1 + frameH) % frameH, yp = (y + 1) % frameH;
                        tmp[p] = (tex[p] + tex[y*frameW+xm] + tex[y*frameW+xp]
                                + tex[ym*frameW+x] + tex[yp*frameW+x]) / 5f;
                    }
                System.arraycopy(tmp, 0, tex, 0, tex.length);
            }
            egoTex = new byte[frameW * frameH];
            for (int i = 0; i < tex.length; i++) egoTex[i] = (byte) tex[i];
        }
        // Seed with a CLEAN frame (no discs): seeding with the objects present
        // would leave permanent ghost blobs at their start positions.
        Arrays.fill(yFrame, (byte) 100);
        for (int i = 0; i < background.length; i++) background[i] = 100f;
        backgroundSeeded = true;
        if (syntheticEgo && egoTex != null) {
            // Seed background + prevFrame from a CLEAN pan-0 texture (no discs) so the
            // panning test starts aligned, mirroring the host verification.
            System.arraycopy(egoTex, 0, yFrame, 0, egoTex.length);
            for (int i = 0; i < background.length; i++) background[i] = yFrame[i] & 0xFF;
            System.arraycopy(yFrame, 0, prevFrame, 0, yFrame.length);
        }
        tracks.clear();
        java.util.Random rnd = new java.util.Random(42);
        for (int i = 0; i < syntheticObjects; i++) {
            // One horizontal lane per object: constant vertical separation keeps
            // distinct objects apart so the single-object merge never collapses them.
            float laneY = syntheticObjects == 1 ? frameH / 2f
                    : 60 + i * (frameH - 120f) / (syntheticObjects - 1);
            synthPos[i][0] = 60 + rnd.nextInt(frameW - 120);
            synthPos[i][1] = laneY;
            // Mixed test: alternate big (14px) and tiny (2px) movers; tiny ones are
            // faster (like a bird) to exercise any-size + coherence ranking.
            synthRad[i] = syntheticMixed ? ((i % 2 == 0) ? 14 : 2) : synthRadius;
            float speed = (syntheticMixed && synthRad[i] <= 2)
                    ? (5 + rnd.nextFloat() * 4) : (2 + rnd.nextFloat() * 4);
            synthVel[i][0] = speed * (rnd.nextBoolean() ? 1 : -1);
            synthVel[i][1] = 0;
        }
        startSyntheticLog();
        syntheticActive = true;
        synthFrameNo = 0;
        synthThread = new HandlerThread("synth");
        synthThread.start();
        synthHandler = new Handler(synthThread.getLooper());
        synthHandler.post(this::syntheticTick);
        Log.d("AegisRT", "SYNTH start: " + syntheticObjects + " moving objects");
        runOnUiThread(() -> resultTextView.setText(
                "SYNTHETIC " + syntheticObjects + " objects\nMulti-tracker test running..."));
    }

    // Log-only field session (no video) so the full tracks array is captured.
    private void startSyntheticLog() {
        try {
            File dir = getExternalFilesDir(null);
            if (dir == null) dir = getFilesDir();
            String ts = new java.text.SimpleDateFormat("yyyyMMdd-HHmmss", java.util.Locale.US)
                    .format(new java.util.Date());
            File log = File.createTempFile("aegisrt-synth-" + ts + "-", ".jsonl", dir);
            BufferedWriter writer = new BufferedWriter(new FileWriter(log));
            writer.write("{\"type\":\"session\",\"start\":\"" + ts + "\",\"grid\":\""
                    + GRID_ROWS + "x" + GRID_COLS + "\",\"mode\":\"synthetic\",\"objects\":"
                    + syntheticObjects + ",\"hit_rule\":\"all_tracks_localized\"}\n");
            writer.flush();
            recPath = log.getAbsolutePath();
            videoPath = new File(dir, "synth-unused.mp4").getAbsolutePath();
            synchronized (logLock) {
                recWriter = writer;
                logError = false;
                recStartMs = System.nanoTime() / 1_000_000L;
                recHits = recDets = 0;
                recLastSightMs = 0;
                recLastStatsMs = recStartMs;
                ++recordingGeneration;
                recActive = true;
                recLogOnly = true;
            }
        } catch (IOException e) {
            Log.w("AegisRT", "synth log: " + e.getMessage());
        }
    }

    private void syntheticTick() {
        if (!syntheticActive) return;
        if (syntheticEgo && egoTex != null) {
            egoPanX = (egoPanX + 6) % frameW;   // simulate drone pan (6 px/frame)
            for (int y = 0; y < frameH; y++)
                for (int x = 0; x < frameW; x++) {
                    int sx = (x - egoPanX) % frameW;
                    if (sx < 0) sx += frameW;
                    yFrame[y * frameW + x] = egoTex[y * frameW + sx];
                }
        } else {
            Arrays.fill(yFrame, (byte) 100);
        }
        for (int i = 0; i < syntheticObjects; i++) {
            float x = synthPos[i][0] + synthVel[i][0];
            float y = synthPos[i][1] + synthVel[i][1];
            if (x < 20 || x > frameW - 20) synthVel[i][0] = -synthVel[i][0];
            if (y < 20 || y > frameH - 20) synthVel[i][1] = -synthVel[i][1];
            synthPos[i][0] = Math.max(20, Math.min(frameW - 20, x));
            synthPos[i][1] = Math.max(20, Math.min(frameH - 20, y));
            int cx = (int) synthPos[i][0], cy = (int) synthPos[i][1];
            int rad = synthRad[i];
            // Tiny movers are dimmer (like a distant bird): low contrast + small,
            // so size-ranking would drop them but significance-ranking keeps them.
            byte val = (byte) ((syntheticMixed && rad <= 2) ? 130 : 230);
            for (int dy = -rad; dy <= rad; dy++)
                for (int dx = -rad; dx <= rad; dx++)
                    if (dx * dx + dy * dy <= rad * rad) {
                        int px = cx + dx, py = cy + dy;
                        if (px >= 0 && px < frameW && py >= 0 && py < frameH)
                            yFrame[py * frameW + px] = val;
                    }
        }
        processFrame(recordingGeneration, true);
        synthFrameNo++;
        if (synthFrameNo >= 300) {   // ~10 s at 30 fps, then stop and report
            stopSynthetic();
            return;
        }
        synthHandler.postDelayed(this::syntheticTick, 33);
    }

    private void stopSynthetic() {
        if (!syntheticActive) return;
        syntheticActive = false;
        // finishRecording touches UI, so run it on the main thread.
        if (recActive) mainHandler.post(() -> finishRecording(false, "synthetic_done", null));
        if (synthThread != null) { synthThread.quitSafely(); synthThread = null; }
        final int n = tracks.size();
        Log.d("AegisRT", "SYNTH done: frames=" + synthFrameNo + " objects=" + syntheticObjects
                + " tracks=" + n);
        runOnUiThread(() -> resultTextView.setText(String.format(java.util.Locale.US,
                "SYNTHETIC done: %d objects -> %d tracks\n%d frames\n%s",
                syntheticObjects, n, synthFrameNo, recPath)));
    }

    // Sight-focus: put the PRIMARY AF/AE metering window on the main aim (central
    // centroid / lock / captured peripheral) and add lower-weight windows on
    // significant peripheral movers, so the lens also considers objects at the
    // corner of the eye. Keeps continuous-video AF. Returns the number of AF
    // regions actually used (capped by the lens's CONTROL_MAX_REGIONS_AF).
    private int sightFocus(double nx, double ny, java.util.List<Track> periph, String src) {
        if (captureSession == null || cameraDevice == null) return 0;
        try {
            CameraManager m = (CameraManager) getSystemService(CAMERA_SERVICE);
            CameraCharacteristics cc = m.getCameraCharacteristics(cameraId);
            Rect sensor = cc.get(CameraCharacteristics.SENSOR_INFO_ACTIVE_ARRAY_SIZE);
            SurfaceTexture st = previewView.getSurfaceTexture();
            if (sensor == null || st == null) return 0;
            Surface preview = new Surface(st);
            Integer afMax = cc.get(CameraCharacteristics.CONTROL_MAX_REGIONS_AF);
            Integer aeMax = cc.get(CameraCharacteristics.CONTROL_MAX_REGIONS_AE);
            int afCap = afMax != null ? Math.max(1, afMax) : 1;
            int aeCap = aeMax != null ? Math.max(1, aeMax) : 1;
            int half = Math.max(sensor.width(), sensor.height()) / ((macroMode || rangeMode) ? 28 : 12);
            java.util.ArrayList<MeteringRectangle> af = new java.util.ArrayList<>();
            java.util.ArrayList<MeteringRectangle> ae = new java.util.ArrayList<>();
            af.add(region(sensor, nx, ny, half, MeteringRectangle.METERING_WEIGHT_MAX));
            ae.add(region(sensor, nx, ny, half, MeteringRectangle.METERING_WEIGHT_MAX));
            // Peripheral windows (wider, lower weight) so corner objects are considered.
            int phalf = Math.max(sensor.width(), sensor.height()) / 16;
            for (Track tk : periph) {
                if (af.size() >= afCap && ae.size() >= aeCap) break;
                MeteringRectangle pr = region(sensor, tk.x, tk.y, phalf, 600);
                if (af.size() < afCap) af.add(pr);
                if (ae.size() < aeCap) ae.add(pr);
            }
            CaptureRequest.Builder req = cameraDevice
                    .createCaptureRequest(CameraDevice.TEMPLATE_RECORD);
            req.addTarget(preview);
            req.addTarget(imageReader.getSurface());
            if (videoActive && recorderSurface != null) req.addTarget(recorderSurface);
            req.set(CaptureRequest.CONTROL_AF_MODE, pickAfMode());
            req.set(CaptureRequest.CONTROL_AF_REGIONS, af.toArray(new MeteringRectangle[0]));
            req.set(CaptureRequest.CONTROL_AE_REGIONS, ae.toArray(new MeteringRectangle[0]));
            req.set(CaptureRequest.CONTROL_AE_MODE, CaptureRequest.CONTROL_AE_MODE_ON);
            req.set(CaptureRequest.CONTROL_AWB_MODE, CaptureRequest.CONTROL_AWB_MODE_AUTO);
            captureSession.setRepeatingRequest(req.build(), null, cameraHandler);
            Log.d("AegisRT", "sightFocus src=" + src + " regions=" + af.size()
                    + " at (" + nx + "," + ny + ") macro=" + macroMode);
            return af.size();
        } catch (Exception e) {
            Log.w("AegisRT", "sightFocus: " + e.getMessage());
            return 0;
        }
    }

    // A metering rectangle centred at normalized (nx,ny), half-size and weight.
    private MeteringRectangle region(Rect sensor, double nx, double ny, int half, int weight) {
        int cx = (int) (nx * sensor.width());
        int cy = (int) (ny * sensor.height());
        Rect r = new Rect(Math.max(0, cx - half), Math.max(0, cy - half),
                Math.min(sensor.width(), cx + half),
                Math.min(sensor.height(), cy + half));
        return new MeteringRectangle(r, weight);
    }

    // ---- Lens-tap contrast-AF: drive the lens and hill-climb sharpness ----
    // Set manual focus (AF off) at a diopter value via the repeating request.
    private void setManualFocus(float diopters) {
        if (captureSession == null || cameraDevice == null) return;
        try {
            SurfaceTexture st = previewView.getSurfaceTexture();
            if (st == null) return;
            Surface preview = new Surface(st);
            CaptureRequest.Builder req = cameraDevice
                    .createCaptureRequest(CameraDevice.TEMPLATE_RECORD);
            req.addTarget(preview);
            req.addTarget(imageReader.getSurface());
            if (videoActive && recorderSurface != null) req.addTarget(recorderSurface);
            req.set(CaptureRequest.CONTROL_AF_MODE, CaptureRequest.CONTROL_AF_MODE_OFF);
            req.set(CaptureRequest.LENS_FOCUS_DISTANCE, diopters);
            req.set(CaptureRequest.CONTROL_AE_MODE, CaptureRequest.CONTROL_AE_MODE_ON);
            req.set(CaptureRequest.CONTROL_AWB_MODE, CaptureRequest.CONTROL_AWB_MODE_AUTO);
            captureSession.setRepeatingRequest(req.build(), null, cameraHandler);
        } catch (Exception e) {
            Log.w("AegisRT", "manualFocus: " + e.getMessage());
        }
    }

    // Sharpness (Tenengrad) of a window centred on normalized (nx,ny) in the live
    // Y frame, via the portable native metric. half = window half-size in pixels.
    private float measureWindowSharpness(float nx, float ny, int half) {
        int cx = Math.round(nx * frameW), cy = Math.round(ny * frameH);
        int x0 = Math.max(0, cx - half), y0 = Math.max(0, cy - half);
        int x1 = Math.min(frameW, cx + half), y1 = Math.min(frameH, cy + half);
        return afSharpness(yFrame, frameW, frameH, x0, y0, x1, y1);
    }

    // Start a contrast-AF sweep on the target window: coarse 0..10 diopters, then
    // fine ±1 around the best, holding the sharpest. Async on the camera thread;
    // each step waits for the lens to settle before measuring.
    private void startFocusTap(float nx, float ny) {
        if (focusTapActive || captureSession == null || cameraDevice == null) return;
        focusTapActive = true;
        tapTargetX = nx;
        tapTargetY = ny;
        tapQueue = new java.util.ArrayList<>();
        for (float f = 0f; f <= 10.0f; f += 1.0f) tapQueue.add(f);
        tapIdx = 0;
        tapFineDone = false;
        tapBestSharp = -1f;
        tapBestFd = 0f;
        focusLabel = "TAP";
        Log.d("AegisRT", "FOCUSTAP start target=(" + nx + "," + ny + ")");
        cameraHandler.post(this::focusTapTick);
    }

    private void focusTapTick() {
        if (!focusTapActive || captureSession == null) { focusTapActive = false; return; }
        if (tapIdx >= tapQueue.size()) {
            if (!tapFineDone) {
                tapFineDone = true;
                float b = tapBestFd;
                tapQueue = new java.util.ArrayList<>();
                for (float f = Math.max(0f, b - 1f); f <= Math.min(10f, b + 1f) + 1e-6; f += 0.25f)
                    tapQueue.add(f);
                tapIdx = 0;
                cameraHandler.post(this::focusTapTick);
            } else {
                setManualFocus(tapBestFd);
                focusLabel = String.format(java.util.Locale.US, "TAP%.1f", tapBestFd);
                Log.d("AegisRT", String.format(java.util.Locale.US,
                        "FOCUSTAP done bestFd=%.2f sharp=%.0f target=(%.2f,%.2f)",
                        tapBestFd, tapBestSharp, tapTargetX, tapTargetY));
                focusTapActive = false;
            }
            return;
        }
        final float fd = tapQueue.get(tapIdx);
        setManualFocus(fd);
        cameraHandler.postDelayed(() -> {
            float s = measureWindowSharpness(tapTargetX, tapTargetY, 48);
            Log.d("AegisRT", String.format(java.util.Locale.US, "FOCUSTAP fd=%.2f sharp=%.0f", fd, s));
            if (s > tapBestSharp) { tapBestSharp = s; tapBestFd = fd; }
            tapIdx++;
            cameraHandler.postDelayed(this::focusTapTick, 20);
        }, 200);   // lens settle time
    }

    // ---- Range mode: tele lens + infinity focus + crop-zoom ----
    // Search-grid side: 10 live; finer in Range mode, scaling with zoom for SAR.
    private int currentSearchN() {
        return (rangeMode || macroMode) ? Math.min(64, Math.max(16, Math.round(16 * zoomFactor))) : 10;
    }

    // Centre crop-zoom of the active sensor array (real detail: the sensor is
    // much larger than the 640x480 output). Shared by Range optics and live zoom.
    private void applyCropZoom(CaptureRequest.Builder req) {
        try {
            CameraManager m = (CameraManager) getSystemService(CAMERA_SERVICE);
            Rect active = m.getCameraCharacteristics(cameraId)
                    .get(CameraCharacteristics.SENSOR_INFO_ACTIVE_ARRAY_SIZE);
            if (active != null && zoomFactor > 1f) {
                int aw = active.width(), ah = active.height();
                int cw = (int) (aw / zoomFactor), ch = (int) (ah / zoomFactor);
                int cx = active.left + (aw - cw) / 2, cy = active.top + (ah - ch) / 2;
                req.set(CaptureRequest.SCALER_CROP_REGION, new Rect(cx, cy, cx + cw, cy + ch));
            }
        } catch (Exception e) {
            Log.w("AegisRT", "cropZoom: " + e.getMessage());
        }
    }

    // Live zoom from the slider: update the repeating request in place (keeps the
    // recorder surface targeted, so footage runs seamlessly through zoom changes).
    private void applyZoomLive() {
        if (captureSession == null || cameraDevice == null) return;
        try {
            SurfaceTexture st = previewView.getSurfaceTexture();
            if (st == null) return;
            Surface preview = new Surface(st);
            CaptureRequest.Builder req = cameraDevice
                    .createCaptureRequest(CameraDevice.TEMPLATE_RECORD);
            req.addTarget(preview);
            req.addTarget(imageReader.getSurface());
            if (videoActive && recorderSurface != null) req.addTarget(recorderSurface);
            req.set(CaptureRequest.CONTROL_AE_MODE, CaptureRequest.CONTROL_AE_MODE_ON);
            req.set(CaptureRequest.CONTROL_AWB_MODE, CaptureRequest.CONTROL_AWB_MODE_AUTO);
            if (rangeMode) {
                applyRangeOptics(req);          // hyperfocal + crop(zoomFactor)
            } else {
                req.set(CaptureRequest.CONTROL_AF_MODE, pickAfMode());
                applyCropZoom(req);
            }
            captureSession.setRepeatingRequest(req.build(), null, cameraHandler);
        } catch (Exception e) {
            Log.w("AegisRT", "applyZoomLive: " + e.getMessage());
        }
    }

    private void applyRangeOptics(CaptureRequest.Builder req) {
        try {
            CameraManager m = (CameraManager) getSystemService(CAMERA_SERVICE);
            CameraCharacteristics cc = m.getCameraCharacteristics(cameraId);
            // Hyperfocal lock: focus at H so everything from H/2 to infinity is
            // sharp (the "furthest usable focus"). H = f^2/(N*c) + f, with the
            // circle of confusion c ~ sensor diagonal/1500. Attempt manual focus
            // even on an uncalibrated lens; a readback capture confirms it took.
            Integer calib = cc.get(CameraCharacteristics.LENS_INFO_FOCUS_DISTANCE_CALIBRATION);
            float[] fl = cc.get(CameraCharacteristics.LENS_INFO_AVAILABLE_FOCAL_LENGTHS);
            float[] ap = cc.get(CameraCharacteristics.LENS_INFO_AVAILABLE_APERTURES);
            android.util.SizeF phys = cc.get(CameraCharacteristics.SENSOR_INFO_PHYSICAL_SIZE);
            float diopters = 0.0f; // fallback: infinity
            focusLabel = "INF";
            if (fl != null && fl.length > 0 && ap != null && ap.length > 0 && phys != null) {
                float f = fl[0];                       // mm
                float N = ap[0];                       // f-number
                float diag = (float) Math.hypot(phys.getWidth(), phys.getHeight());
                float c = diag / 1500f;                // mm, circle of confusion
                float H_mm = (f * f) / (N * c) + f;    // hyperfocal, mm
                float H_m = H_mm / 1000f;
                if (H_m > 0.01f) {
                    diopters = 1.0f / H_m;
                    focusLabel = String.format(java.util.Locale.US, "HF%.1fm", H_m);
                }
            }
            req.set(CaptureRequest.CONTROL_AF_MODE, CaptureRequest.CONTROL_AF_MODE_OFF);
            req.set(CaptureRequest.LENS_FOCUS_DISTANCE, diopters);
            Log.d("AegisRT", "Range: hyperfocal lock " + focusLabel + " diopters=" + diopters
                    + " (calib=" + calib + ")");
            // Crop-zoom for reach (shared helper; real detail from the large sensor).
            applyCropZoom(req);
            Log.d("AegisRT", "Range optics: focus=" + focusLabel + " zoom=" + zoomFactor
                    + "x calib=" + calib);
        } catch (Exception e) {
            Log.w("AegisRT", "rangeOptics: " + e.getMessage());
            req.set(CaptureRequest.CONTROL_AF_MODE, pickAfMode());
            focusLabel = "AF";
        }
    }

    private void toggleRange() {
        rangeMode = !rangeMode;
        if (rangeMode) macroMode = false;
        detConfMin = macroMode ? 0.13f : (rangeMode ? 0.16f : 0.40f);
        retireFrames = (macroMode || rangeMode) ? 90 : 45;
        Log.d("AegisRT", "Range mode " + (rangeMode ? "ON (tele+infinity+zoom)" : "OFF"));
        runOnUiThread(() -> {
            rangeButton.setText(rangeMode ? "Range:ON" : "Range");
            macroButton.setText(macroMode ? "Macro:ON" : "Macro");
        });
        if (cameraRunning) {
            if (recActive) {
                rebuildSession();
            } else {
                stopCamera();
                previewView.postDelayed(() -> {
                    cameraRequested = true;
                    if (previewView.isAvailable()) startCamera();
                }, 450);
            }
        }
    }

    // Macro / small-target mode: CLOSE focus (not infinity), a tight AF window on
    // the detected small object, sensitive tiny-blob detection and crop-zoom.
    // Range mode keeps infinity (correct for distant birds) but shares the same
    // sensitive detection, tight window and lock-on.
    private void toggleMacro() {
        macroMode = !macroMode;
        if (macroMode) { rangeMode = false; zoomFactor = Math.max(zoomFactor, 3f); }
        detConfMin = macroMode ? 0.13f : (rangeMode ? 0.16f : 0.40f);
        retireFrames = (macroMode || rangeMode) ? 90 : 45;
        Log.d("AegisRT", "Macro mode " + (macroMode ? "ON (small-target tight AF)" : "OFF"));
        runOnUiThread(() -> {
            macroButton.setText(macroMode ? "Macro:ON" : "Macro");
            rangeButton.setText(rangeMode ? "Range:ON" : "Range");
        });
        if (cameraRunning) {
            if (recActive) {
                rebuildSession();
            } else {
                stopCamera();
                previewView.postDelayed(() -> {
                    cameraRequested = true;
                    if (previewView.isAvailable()) startCamera();
                }, 450);
            }
        }
    }

    // ---- Field recording: persistent session log for outdoor use ----
    private synchronized void startRecording() {
        if (recActive) return;
        if (checkSelfPermission(Manifest.permission.CAMERA) != PackageManager.PERMISSION_GRANTED
                || !previewView.isAvailable()) {
            Toast.makeText(this, "Open the camera before recording.", Toast.LENGTH_LONG).show();
            return;
        }
        File log = null, video = null;
        BufferedWriter writer = null;
        try {
            File dir = getExternalFilesDir(null);
            if (dir == null) dir = getFilesDir();
            String ts = new java.text.SimpleDateFormat("yyyyMMdd-HHmmss", java.util.Locale.US)
                    .format(new java.util.Date());
            log = File.createTempFile("aegisrt-" + ts + "-", ".jsonl", dir);
            String stem = log.getName().substring(0, log.getName().length() - ".jsonl".length());
            File candidate = new File(dir, stem + ".mp4");
            if (!candidate.createNewFile()) throw new IOException("Video name in use");
            video = candidate;
            writer = new BufferedWriter(new FileWriter(log));
            writer.write("{\"type\":\"session\",\"start\":\"" + ts + "\",\"grid\":\""
                    + currentSearchN() + "x" + currentSearchN() + "\",\"mode\":\"field\",\"goal\":\"birds/landscape\","
                    + "\"hit_rule\":\"all_tracks_localized\",\"conf\":\"peak_significance\","
                    + "\"focus\":\"central_centroid+peripheral\",\"max_tracks\":" + MAX_TRACKS + "}\n");
            writer.flush();
        } catch (IOException | SecurityException e) {
            if (writer != null) try { writer.close(); } catch (IOException ignored) { }
            if (video != null) video.delete();
            if (log != null) log.delete();
            Toast.makeText(this, "Could not create the recording files.", Toast.LENGTH_LONG).show();
            return;
        }

        recPath = log.getAbsolutePath();
        videoPath = video.getAbsolutePath();
        final long generation;
        synchronized (logLock) {
            recWriter = writer;
            logError = false;
            recStartMs = System.nanoTime() / 1_000_000L;
            recHits = recDets = 0;
            recLastSightMs = 0;
            recLastStatsMs = recStartMs;
            generation = ++recordingGeneration;
            recActive = true;
            recLogOnly = false;
        }
        previewView.setKeepScreenOn(true);
        recButton.setText("Stop Rec");
        resultTextView.setText("Recording to:\n" + recPath + "\n\nTap Stop Rec when done.");
        recordingTimeout = () -> {
            if (recActive && recordingGeneration == generation) finishRecording(true, "timeout", null);
        };
        mainHandler.postDelayed(recordingTimeout, REC_MAX_MS);
        videoPending = true;
        if (cameraRunning) rebuildSession();
        else {
            cameraRequested = true;
            startCamera();
        }
    }

    private void stopRecording() {
        finishRecording(true, "user_stop", null);
    }

    // Recorder ownership is shared with the camera callback. Frame rows use logLock.
    private synchronized void finishRecording(boolean resumePreview, String reason, String problem) {
        if (!recActive) return;
        synchronized (logLock) {
            recActive = false;
        }
        mainHandler.removeCallbacks(recordingTimeout);
        recordingTimeout = null;
        videoPending = false;
        boolean videoSaved = false;
        File video = new File(videoPath);
        if (recorderStarted) {
            try { if (captureSession != null) captureSession.stopRepeating(); }
            catch (Exception ignored) { }
            try {
                mediaRecorder.stop();
                videoSaved = problem == null && failedRecording != recordingGeneration && video.length() > 0;
            } catch (RuntimeException e) {
                Log.e("AegisRT", "Video could not be finalized", e);
            }
        }
        releaseVideo();
        // Keep any recoverable bytes when Android cannot finalize the container.
        if (!videoSaved && video.length() == 0) video.delete();
        long dur = System.nanoTime() / 1_000_000L - recStartMs;
        synchronized (logLock) {
            recWrite(String.format(java.util.Locale.US,
                    "{\"type\":\"end\",\"t\":%d,\"hits\":%d,\"detections\":%d,\"dur_s\":%.1f,\"video_status\":\"%s\",\"end_reason\":\"%s\"}",
                    dur, recHits, recDets, dur / 1000.0,
                    recLogOnly ? "log_only" : (videoSaved ? "saved" : "incomplete"), reason));
            try { recWriter.close(); } catch (IOException e) { logError = true; }
            recWriter = null;
        }
        previewView.setKeepScreenOn(false);
        recButton.setText("Field Rec");
        String status = recLogOnly ? "Synthetic log saved (no video)"
                : (videoSaved ? "Video saved" : "Video incomplete");
        if (logError) status += " · Log incomplete";
        if (problem != null) status += " · " + problem;
        resultTextView.setText(status + "\n" + recPath);
        Toast.makeText(this, status, Toast.LENGTH_LONG).show();
        if (resumePreview && cameraRunning) rebuildSession();
    }

    private void recWrite(String line) {
        // A field session can be killed without warning (app backgrounded,
        // battery optimisation, force stop). A BufferedWriter holding a
        // partially-written line becomes an unparseable .jsonl and breaks the
        // MP4/log pairing check. Write the complete line in one call and flush
        // it immediately so every line on disk is whole.
        try {
            recWriter.write(line);
            recWriter.newLine();
            recWriter.flush();
        } catch (IOException e) { logError = true; }
    }

    private synchronized void recordingFailed(long generation, String message) {
        if (!recActive || generation != recordingGeneration) return;
        failedRecording = generation;
        mainHandler.post(() -> {
            if (recActive && recordingGeneration == generation) {
                finishRecording(false, "video_error", message);
                if (cameraThread != null) stopCamera();
            }
        });
    }

    private synchronized void stopCamera() {
        ++previewGeneration;
        cameraRunning = false;
        cameraRequested = false;
        boolean wasRecording = recActive;
        if (wasRecording) finishRecording(false, "camera_stop", null);
        sensorManager.unregisterListener(this);
        if (captureSession != null) { captureSession.close(); captureSession = null; }
        if (cameraDevice != null) { cameraDevice.close(); cameraDevice = null; }
        if (imageReader != null) { imageReader.close(); imageReader = null; }
        if (cameraThread != null) { cameraThread.quitSafely(); cameraThread = null; }
        if (!wasRecording) runOnUiThread(() -> resultTextView.setText(
                "Camera stopped.\n" + lastResultText()));
    }

    private void onImage(ImageReader reader) {
        final long frameRecording = recordingGeneration;
        Image img = reader.acquireLatestImage();
        if (img == null) return;
        try {
            Image.Plane p = img.getPlanes()[0];
            int pitch = p.getRowStride();
            int pixelStride = p.getPixelStride();
            java.nio.ByteBuffer bb = p.getBuffer();
            byte[] buf = new byte[bb.remaining()];
            bb.rewind();
            bb.get(buf);
            if (pixelStride == 1) {
                for (int y = 0; y < frameH; y++)
                    System.arraycopy(buf, y * pitch, yFrame, y * frameW, frameW);
            } else {
                int i = 0;
                for (int y = 0; y < frameH; y++)
                    for (int x = 0; x < frameW; x++)
                        yFrame[i++] = buf[y * pitch + x * pixelStride];
            }

            processFrame(frameRecording, reader == imageReader);
        } finally {
            img.close();
        }
    }

    // Shared frame pipeline: camera frames and synthetic test frames both run
    // detection -> tracks -> grid-of-grids -> HUD -> field log -> planner here.
    // currentSource guards the field log against stale frames from an old source.
    private void processFrame(long frameRecording, boolean currentSource) {
            if (!backgroundSeeded) {
                // Seed the background model from the first real frame so the
                // difference isn't dominated by the initial flat guess.
                for (int i = 0; i < yFrame.length; i++)
                    background[i] = yFrame[i] & 0xFF;
                if (prevFrame != null) System.arraycopy(yFrame, 0, prevFrame, 0, yFrame.length);
                backgroundSeeded = true;
                frameCount++;
                return;
            }
            // Ego-motion compensation: align the background to the current viewpoint
            // so a moving drone's own flight doesn't register as false motion.
            // Auto-enable for flight: gyro magnitude with hysteresis (on >0.3, off <0.1).
            if (egoAuto) {
                float g = (float) Math.hypot(gyroX, gyroY);
                if (g > 0.3f) egoComp = true;
                else if (g < 0.1f) egoComp = false;
            }
            if (egoComp && prevFrame != null) {
                float[] sh = compensateBackground(prevFrame, yFrame, frameW, frameH, background);
                egoShiftX = sh[0];
                egoShiftY = sh[1];
            }
            float[] blobs = detectMultiMotion(yFrame, frameW, frameH, background, 0.05f,
                    (macroMode || rangeMode) ? 8 : 24,
                    (macroMode || rangeMode) ? 1 : 8);   // minPx=1: single-px distant birds
            if (prevFrame != null) System.arraycopy(yFrame, 0, prevFrame, 0, yFrame.length);
            float[] det = blobs.length >= 3
                    ? new float[]{blobs[0], blobs[1], blobs[2]} : new float[]{-1, -1, 0};
            frameCount++;
            updateTracks(blobs, frameCount);
            // Learned appearance gate: re-score the top tracks periodically so focus
            // prefers an animal over a moving twig. New tracks start neutral (1.0)
            // so a fresh bird isn't suppressed before the gate has seen it.
            if (birdGateReady && frameCount % 4 == 0) {
                int ng = Math.min(8, tracks.size());
                for (int i = 0; i < ng; i++) {
                    Track tk = tracks.get(i);
                    float g = runBirdGate(yFrame, tk.x, tk.y);
                    if (g >= 0) tk.gate = 0.6f * tk.gate + 0.4f * g;
                }
            }
            // Centre/primary tracker drives the sizing maths: the grid granularity
            // scales with the object count (more objects -> finer sub-grids).
            subGrid = Math.min(4, Math.max(2,
                    (int) Math.ceil(Math.sqrt(Math.max(1, tracks.size())))));
            // Adaptive search grid: 10x10 live; finer in Range mode, scaling with
            // zoom (16 x zoom -> up to 64x64) for wide-area SAR sweeps.
            searchN = currentSearchN();
            // ---- Focus arbitration: the central centroid leads the main focus; a
            // salient peripheral mover can capture attention (object at the corner
            // of the eye); macro/range lock-on keeps aiming the SAME small target. ----
            double aimX = det[0], aimY = det[1];
            double aimVX = 0, aimVY = 0;
            String src = "C";
            if ((macroMode || rangeMode) && !tracks.isEmpty()) {
                Track lock = null;
                for (Track tk : tracks) if (tk.id == lockedTrackId) { lock = tk; break; }
                if (lock == null) { lock = tracks.get(0); lockedTrackId = lock.id; }
                aimX = lock.x; aimY = lock.y; aimVX = lock.vx; aimVY = lock.vy;
                src = "L";
            } else if (!tracks.isEmpty()) {
                lockedTrackId = -1;
                // Central centroid: significance-weighted centroid of live tracks,
                // centrality-weighted so the centre leads but peripheral motion pulls.
                float sw = 0, sx = 0, sy = 0, svx = 0, svy = 0;
                float centralSig = 0, periphSig = 0; Track periphBest = null;
                for (Track tk : tracks) {
                    if (!tk.live) continue;
                    float dc = (float) Math.hypot(tk.x - 0.5, tk.y - 0.5);
                    float cw = 0.35f + 0.65f * (float) Math.exp(-(dc * dc) / (0.35f * 0.35f));
                    float w = tk.eff * cw;
                    sw += w; sx += tk.x * w; sy += tk.y * w;
                    svx += tk.vx * w; svy += tk.vy * w;
                    if (dc <= 0.30f) { if (tk.eff > centralSig) centralSig = tk.eff; }
                    else if (tk.eff > periphSig) { periphSig = tk.eff; periphBest = tk; }
                }
                if (sw > 0) { aimX = sx / sw; aimY = sy / sw; aimVX = svx / sw; aimVY = svy / sw; }
                // Attention capture: a peripheral mover notably stronger than the
                // centre, sustained a few frames, pulls the main focus onto it.
                if (periphBest != null && periphSig > centralSig * 1.4f) {
                    if (capturedTrackId == periphBest.id) periphCaptureCount++;
                    else { capturedTrackId = periphBest.id; periphCaptureCount = 1; }
                    if (periphCaptureCount >= 6) {
                        aimX = periphBest.x; aimY = periphBest.y;
                        aimVX = periphBest.vx; aimVY = periphBest.vy;
                        src = "P";
                    }
                } else { periphCaptureCount = 0; capturedTrackId = -1; }
            } else {
                lockedTrackId = -1; periphCaptureCount = 0; capturedTrackId = -1;
            }
            // Motion lead: aim a few frames ahead of the target's velocity so focus
            // meets a fast mover (bird) instead of chasing its last position.
            final double lead = 4.0;   // ~4 frames (~130 ms at 30 fps)
            aimX = Math.max(0, Math.min(1, aimX + aimVX * lead));
            aimY = Math.max(0, Math.min(1, aimY + aimVY * lead));
            // Peripheral movers for multi-region AF: the lens also considers objects
            // away from the main aim (corner of the eye), strongest first.
            java.util.ArrayList<Track> periph = new java.util.ArrayList<>();
            for (Track tk : tracks) {
                if (!tk.live || tk.eff < detConfMin) continue;
                if (Math.hypot(tk.x - aimX, tk.y - aimY) < 0.08) continue;
                periph.add(tk);
            }
            periph.sort((a, b) -> Float.compare(b.eff, a.eff));
            focusSrc = src;
            final double fX = aimX, fY = aimY;
            final String fSrc = src;
            final java.util.ArrayList<Track> fPeriph = periph;
            // Multi-target Grover: ONE coordinated quantum search hunts every
            // tracked object at once. Probes ~ number of objects; a hit means
            // ALL tracks were localized (stricter than the old primary-only rule).
            int qProbes = 0, qFound = 0;
            boolean qAll = false;
            int[] qFlags = null;
            if (!tracks.isEmpty()) {
                int nq = tracks.size();
                double[] tgt = new double[2 * nq];
                for (int i = 0; i < nq; i++) {
                    tgt[2 * i] = tracks.get(i).x;
                    tgt[2 * i + 1] = tracks.get(i).y;
                }
                int[] qm = searchGroverMulti(searchN, searchN, tgt, 2 * nq + 4);
                qFlags = qm;
                qProbes = qm[0];
                qAll = qm[1] == 1;
                for (int i = 0; i < nq; i++)
                    if (qm[2 + i] == 1) qFound++;
            }
            final int qF = qFound, qP = qProbes;
            // Per-grid centroids + peak significance (overlapping windows); the
            // strongest-contrast window seeds the fine search, so a tiny sharp mover
            // wins over a big diffuse blob (harness the grids for any size).
            float[] gc = gridCentroids(yFrame, frameW, frameH, background, 0.05f,
                    (macroMode || rangeMode) ? 8 : 24, subGrid);
            float ghx = det[0], ghy = det[1], gpeak = 0;
            int activeGrids = 0;
            for (int c = 0; c < gc.length / 4; c++) {
                if (gc[4*c+2] > 0) activeGrids++;
                if (gc[4*c+3] > gpeak) { gpeak = gc[4*c+3]; ghx = gc[4*c]; ghy = gc[4*c+1]; }
            }
            Log.d("AegisRT", String.format("frame %d: det=(%.2f,%.2f) conf=%.3f gyro=(%.2f,%.2f) tracks=%d",
                    frameCount, det[0], det[1], det[2], gyroX, gyroY, tracks.size()));

            // HUD scope: reticle per tracker + sub-grid + zoom/focus/hits telemetry.
            final boolean has = det[2] > 0;
            final float hx2 = det[0], hy2 = det[1], hc = det[2];
            final String tl = String.format(java.util.Locale.US, "%s  ZOOM %.1fx  FOCUS %s·%s",
                    rangeMode ? "RANGE" : (macroMode ? "MACRO" : "LIVE"),
                    (rangeMode || macroMode) ? zoomFactor : 1.0f, focusLabel, fSrc);
            final int hitsNow = trackActive ? trackHits : (recActive ? recHits : 0);
            final int nT = tracks.size();
            final float[] xs = new float[nT], ys = new float[nT];
            final int[] ids = new int[nT];
            for (int i = 0; i < nT; i++) {
                xs[i] = tracks.get(i).x; ys[i] = tracks.get(i).y; ids[i] = tracks.get(i).id;
            }
            final int sg = subGrid;
            final String sp0 = nT > 0 ? String.format(java.util.Locale.US,
                    " D~%.0fm EL%+.0f°", tracks.get(0).depth, tracks.get(0).elev) : "";
            final String tr = "HITS " + hitsNow + "  TRK " + nT + sp0;
            runOnUiThread(() -> {
                hud.update(has, hx2, hy2, hc, tl, tr);
                hud.setTracks(nT, xs, ys, ids, sg);
                hud.setQuantum(qF, nT, qP);
                hud.setAim((float) fX, (float) fY, fSrc);
            });

            // ---- field recording: log motion AND idle so a static landscape still records ----
            synchronized (logLock) {
                if (recActive && frameRecording == recordingGeneration && currentSource) {
                    long now = System.nanoTime() / 1_000_000L;
                    long t = now - recStartMs;
                    if (det[2] >= detConfMin) {
                        recDets++;
                        // Hit = the multi-target Grover search localized EVERY
                        // tracked object this frame (all-found, not primary-only).
                        int hit = qAll ? 1 : 0;
                        recHits += hit;
                        // Save EVERY tracked object, not just the primary, so a
                        // multi-object field session logs the full array of tracks.
                        StringBuilder trk = new StringBuilder();
                        for (int i = 0; i < tracks.size(); i++) {
                            Track tk = tracks.get(i);
                            if (i > 0) trk.append(',');
                            trk.append(String.format(java.util.Locale.US,
                                    "{\"id\":%d,\"x\":%.3f,\"y\":%.3f,\"conf\":%.3f,"
                                            + "\"d\":%.1f,\"el\":%.1f,\"br\":%.1f,\"qf\":%d,\"gate\":%.2f}",
                                    tk.id, tk.x, tk.y, tk.conf, tk.depth, tk.elev, tk.bear,
                                    qFlags != null && 2 + i < qFlags.length ? qFlags[2 + i] : 0,
                                    tk.gate));
                        }
                        recWrite(String.format(java.util.Locale.US,
                                "{\"type\":\"det\",\"t\":%d,\"frame\":%d,\"x\":%.3f,\"y\":%.3f,"
                                        + "\"conf\":%.3f,\"gx\":%.3f,\"gy\":%.3f,\"hit\":%d,"
                                        + "\"ego\":[%.0f,%.0f],"
                                        + "\"n\":%d,\"q\":{\"found\":%d,\"probes\":%d,\"all\":%d},"
                                        + "\"tracks\":[%s]}",
                                t, frameCount, det[0], det[1], det[2], gyroX, gyroY, hit,
                                egoShiftX, egoShiftY,
                                tracks.size(), qF, qP, qAll ? 1 : 0, trk.toString()));
                        boolean moved = Math.hypot(fX - lastAimX, fY - lastAimY) > 0.025;
                        if (now - recLastSightMs > 250 || (moved && now - recLastSightMs > 120)) {
                            recLastSightMs = now;
                            lastAimX = fX; lastAimY = fY;
                            int nreg = sightFocus(fX, fY, fPeriph, fSrc);
                            recWrite(String.format(java.util.Locale.US,
                                    "{\"type\":\"focus\",\"t\":%d,\"x\":%.3f,\"y\":%.3f,\"src\":\"%s\",\"regions\":%d}",
                                    t, fX, fY, fSrc, nreg));
                        }
                    }
                    if (now - recLastStatsMs > 5000) {
                        recLastStatsMs = now;
                        recWrite(String.format(java.util.Locale.US,
                                "{\"type\":\"stats\",\"t\":%d,\"hits\":%d,\"detections\":%d,\"tracks\":%d,\"grid\":%d,\"motion\":%s}",
                                t, recHits, recDets, tracks.size(), searchN, det[2] > 0 ? "true" : "false"));
                        try { recWriter.flush(); } catch (IOException e) { logError = true; }
                        final int h = recHits, d = recDets;
                        final double secs = t / 1000.0;
                        runOnUiThread(() -> {
                            if (recActive && frameRecording == recordingGeneration) resultTextView.setText(String.format(java.util.Locale.US,
                                "FIELD REC %.0fs\nHits: %d  Detections: %d\n%s", secs, h, d, recPath));
                        });
                    }
                }
            }

            if (det[2] <= 0.0f) return; // no motion, skip planner

            // ---- tracking test: count hits + sight-focus on the moving target ----
            if (trackActive) {
                trackDetections++;
                // A hit = moving target(s) detected AND the multi-target quantum
                // search localized every tracked object.
                if (qAll) trackHits++;
                long now = System.currentTimeMillis();
                boolean moved = Math.hypot(fX - lastAimX, fY - lastAimY) > 0.025;
                if (now - trackLastSightMs > 250 || (moved && now - trackLastSightMs > 120)) {
                    trackLastSightMs = now;
                    lastAimX = fX; lastAimY = fY;
                    sightFocus(fX, fY, fPeriph, fSrc);
                }
                if (now - trackLastLogMs > 10_000) {
                    trackLastLogMs = now;
                    Log.d("AegisRT", String.format("TRACK progress %.0fs: hits=%d detections=%d",
                            (now - trackStartMs) / 1000.0, trackHits, trackDetections));
                }
                if (frameCount % 10 == 1) {
                    final int hits = trackHits, dets = trackDetections;
                    final double secs = (now - trackStartMs) / 1000.0;
                    runOnUiThread(() -> resultTextView.setText(String.format(
                            "TRACK TEST %.0fs / 60s\nHits: %d (goal %d)\nDetections: %d\nTarget (%.2f, %.2f)",
                            secs, hits, TRACK_HIT_GOAL, dets, det[0], det[1])));
                }
            }

            double vx = gyroX * 0.02;
            double vy = gyroY * 0.02;

            // TPU/NNAPI: classify the target's grid cell; use it as the hint.
            float[] tfl = runTflite(yFrame);
            double hx = (tfl != null) ? tfl[0] : hint_x;
            double hy = (tfl != null) ? tfl[1] : hint_y;
            if (tfl != null && frameCount % 25 == 1) {
                Log.d("AegisRT", String.format("TPU: cell=(%.2f,%.2f) p=%.2f %.2fms",
                        tfl[0], tfl[1], tfl[2], lastTfliteNs / 1e6));
            }

            long t0 = System.nanoTime();
            int linear = searchLinear(searchN, searchN, det[0], det[1]);
            lastLinearNs = System.nanoTime() - t0;
            t0 = System.nanoTime();
            int grid = searchGridEnhanced(searchN, searchN, det[0], det[1],
                    hx, hy, vx, vy, sigma);
            lastGridNs = System.nanoTime() - t0;
            lastLinearCells = linear;
            lastGridCells = grid;
            // Grid-of-grids: coarse sub-grid ranking then fine search (grid centroid hint).
            int gog = searchGridOfGrids(searchN, searchN, det[0], det[1], ghx, ghy, sigma, subGrid);
            if (frameCount % 25 == 1)
                Log.d("AegisRT", String.format("grid-of-grids(sub=%d): %d cells vs grid %d, trackers=%d activeGrids=%d",
                        subGrid, gog, grid, tracks.size(), activeGrids));

            if (frameCount % 50 == 1) {
                // Periodic quantum comparison (expensive, runs ~once per second).
                // Native returns {cells, found}: a budget exhaustion is a MISS and
                // is logged as such - never as a cheap find.
                int[] dq = searchDtqw(searchN, searchN, det[0], det[1],
                        hx, hy, sigma, 50);
                int[] dr = searchDtqwRestarted(searchN, searchN, det[0], det[1],
                        hx, hy, sigma, 50);
                // Grover: the robust quantum search (~1 probe, ~100% hit).
                int[] gv = searchGrover(searchN, searchN, det[0], det[1],
                        hx, hy, sigma, 8);
                Log.d("AegisRT", String.format(
                        "DTQW walk: basic=%d(%s) restarted=%d(%s) | Grover=%d(%s) vs grid=%d",
                        dq[0], dq[1] == 1 ? "found" : "miss",
                        dr[0], dr[1] == 1 ? "found" : "miss",
                        gv[0], gv[1] == 1 ? "found" : "miss", grid));
                // Multi-target Grover vs the classical sweep that must reach the
                // LAST object: one linear scan covers all, so its cost is the max
                // row-major position among the tracks.
                int maxLin = 0;
                for (int i = 0; i < tracks.size(); i++) {
                    int lp = searchLinear(searchN, searchN,
                            tracks.get(i).x, tracks.get(i).y);
                    if (lp > maxLin) maxLin = lp;
                }
                Log.d("AegisRT", String.format(
                        "grover-multi: grid=%dx%d targets=%d found=%d probes=%d(%s) vs linear-sweep=%d (%.1fx)",
                        searchN, searchN, tracks.size(), qF, qP, qAll ? "all" : "partial", maxLin,
                        (double) maxLin / Math.max(1, qP)));
            }

            if (frameCount % 25 == 1) {
                Log.d("AegisRT", String.format(
                        "planner: linear=%d(%.2fms) grid+gyro=%d(%.2fms) speedup=%.1fx",
                        linear, lastLinearNs / 1e6, grid, lastGridNs / 1e6,
                        (double) linear / Math.max(1, grid)));
            }

            if (frameCount % 10 == 1) {
                final String tflLine = (tfl != null)
                        ? String.format("TPU cell: (%.2f, %.2f) p=%.2f (%.2f ms)\n",
                                tfl[0], tfl[1], tfl[2], lastTfliteNs / 1e6)
                        : "TPU: " + tfliteStatus + "\n";
                final String txt = lastResultText() +
                        String.format("\n--- live (frame %d) ---\n" +
                                "Target: (%.2f, %.2f) conf=%.2f\n" +
                                "Gyro: (%.3f, %.3f) rad/s\n" +
                                "%s" +
                                "Linear: %d cells (%.2f ms)\n" +
                                "Grid+TPU+gyro: %d cells (%.2f ms)\n" +
                                "Speedup: %.1fx fewer cells",
                                frameCount, det[0], det[1], det[2],
                                gyroX, gyroY, tflLine,
                                linear, lastLinearNs / 1e6,
                                grid, lastGridNs / 1e6,
                                (double) linear / Math.max(1, grid));
                runOnUiThread(() -> resultTextView.setText(txt));
            }
    }

    private String lastResultText() {
        return "AegisRT Camera Demo\n" +
                "NNAPI/TPU: " + tfliteStatus + "\n" +
                "Gate: " + gateStatus + "\n" +
                "Camera: " + (cameraRunning ? "running" : "off") +
                " (" + frameW + "x" + frameH + ")";
    }

    // Load the grid-cell classifier with the NNAPI delegate (offloads to the
    // device NPU/TPU when a suitable backend like mtk-neuron is available).
    private void initTflite() {
        try {
            org.tensorflow.lite.Interpreter.Options opts =
                    new org.tensorflow.lite.Interpreter.Options();
            opts.addDelegate(new org.tensorflow.lite.nnapi.NnApiDelegate());
            tflite = new org.tensorflow.lite.Interpreter(
                    modelFromAssets("gridcell.tflite"), opts);
            tfliteInput = new float[1][TFL_IN][TFL_IN][1];
            tfliteOutput = new float[1][100];
            tfliteReady = true;
            tfliteStatus = "NNAPI delegate active";
            Log.d("AegisRT", "TFLite ready: " + tfliteStatus);
        } catch (Exception e) {
            tfliteStatus = "CPU fallback (" + e.getMessage() + ")";
            Log.w("AegisRT", "TFLite init failed, using CPU: " + e.getMessage());
        }
    }

    private java.io.File modelFromAssets(String name) throws java.io.IOException {
        java.io.File out = new java.io.File(getFilesDir(), name);
        try (java.io.InputStream is = getAssets().open(name);
             java.io.FileOutputStream fos = new java.io.FileOutputStream(out)) {
            byte[] buf = new byte[8192];
            int n;
            while ((n = is.read(buf)) > 0)
                fos.write(buf, 0, n);
        }
        return out;
    }

    // Downsample the Y frame to 32x32, run the model, return the argmax grid
    // cell as normalized (x, y) center. Returns null if not ready.
    // The NNAPI interpreter and its input/output tensors are shared, so the whole
    // fill->run->read sequence is serialized: concurrent invokes from the camera
    // and synthetic threads otherwise crash NNAPI (ANEURALNETWORKS_BAD_STATE).
    private final Object tfliteLock = new Object();
    private float[] runTflite(byte[] y) {
        if (!tfliteReady) return null;
        synchronized (tfliteLock) {
            for (int r = 0; r < TFL_IN; r++) {
                int sy = r * frameH / TFL_IN;
                for (int c = 0; c < TFL_IN; c++) {
                    int sx = c * frameW / TFL_IN;
                    tfliteInput[0][r][c][0] = (y[sy * frameW + sx] & 0xFF) / 255.0f;
                }
            }
            long t0 = System.nanoTime();
            try {
                tflite.run(tfliteInput, tfliteOutput);
            } catch (RuntimeException e) {
                Log.w("AegisRT", "TFLite invoke failed: " + e.getMessage());
                return null;
            }
            lastTfliteNs = System.nanoTime() - t0;
            int best = 0;
            for (int i = 1; i < 100; i++)
                if (tfliteOutput[0][i] > tfliteOutput[0][best]) best = i;
            int cr = best / 10, cc = best % 10;
            return new float[]{ (cc + 0.5f) / 10f, (cr + 0.5f) / 10f,
                    tfliteOutput[0][best] };
        }
    }

    // Load the learned appearance gate (birdgate.tflite) on the NNAPI delegate.
    private void initBirdGate() {
        try {
            org.tensorflow.lite.Interpreter.Options opts =
                    new org.tensorflow.lite.Interpreter.Options();
            opts.addDelegate(new org.tensorflow.lite.nnapi.NnApiDelegate());
            birdGate = new org.tensorflow.lite.Interpreter(
                    modelFromAssets("birdgate.tflite"), opts);
            birdGateInput = new float[1][GATE_IN][GATE_IN][1];
            birdGateOutput = new float[1][1];
            birdGateReady = true;
            gateStatus = "birdgate NNAPI active";
            Log.d("AegisRT", "BirdGate ready: " + gateStatus);
        } catch (Exception e) {
            gateStatus = "birdgate off (" + e.getMessage() + ")";
            Log.w("AegisRT", "BirdGate init failed: " + e.getMessage());
        }
    }

    // Score a 48x48 patch centred on normalized (nx,ny) as animal/bird (0..1).
    // Returns -1 if not ready. Serialized: the NNAPI interpreter is shared.
    private float runBirdGate(byte[] y, float nx, float ny) {
        if (!birdGateReady || frameW < GATE_IN || frameH < GATE_IN) return -1f;
        synchronized (birdGateLock) {
            int cx = Math.round(nx * frameW), cy = Math.round(ny * frameH);
            int x0 = Math.max(0, Math.min(frameW - GATE_IN, cx - GATE_IN / 2));
            int y0 = Math.max(0, Math.min(frameH - GATE_IN, cy - GATE_IN / 2));
            for (int r = 0; r < GATE_IN; r++)
                for (int c = 0; c < GATE_IN; c++)
                    birdGateInput[0][r][c][0] =
                            (y[(y0 + r) * frameW + (x0 + c)] & 0xFF) / 255.0f;
            try {
                birdGate.run(birdGateInput, birdGateOutput);
            } catch (RuntimeException e) {
                return -1f;
            }
            return birdGateOutput[0][0];
        }
    }

    private Size chooseSize(Size[] choices, int w, int h) {
        for (Size s : choices)
            if (s.getWidth() == w && s.getHeight() == h) return s;
        Size best = choices[0];
        for (Size s : choices)
            if (s.getWidth() <= 1280 && s.getHeight() <= 1280 &&
                    Math.abs(s.getWidth() - w) + Math.abs(s.getHeight() - h) <
                    Math.abs(best.getWidth() - w) + Math.abs(best.getHeight() - h))
                best = s;
        return best;
    }

    // TextureView.SurfaceTextureListener callbacks
    @Override public void onSurfaceTextureAvailable(SurfaceTexture s, int w, int h) {
        if (cameraRequested && !cameraRunning)
            startCamera();
    }
    @Override public void onSurfaceTextureSizeChanged(SurfaceTexture s, int w, int h) {}
    @Override public boolean onSurfaceTextureDestroyed(SurfaceTexture s) {
        if (cameraThread != null || recActive) stopCamera();
        return true;
    }
    @Override public void onSurfaceTextureUpdated(SurfaceTexture s) {}

    // SensorEventListener callbacks
    @Override public void onSensorChanged(SensorEvent e) {
        if (e.sensor.getType() == Sensor.TYPE_GYROSCOPE) {
            gyroX = e.values[0];
            gyroY = e.values[1];
        }
    }
    @Override public void onAccuracyChanged(Sensor s, int accuracy) {}

    @Override protected void onDestroy() {
        syntheticActive = false;
        if (synthThread != null) { synthThread.quitSafely(); synthThread = null; }
        if (cameraThread != null || recActive) stopCamera();
        super.onDestroy();
    }

    // Native methods
    public static native int searchLinear(int rows, int cols, double target_x, double target_y);
    public static native int searchGrid(int rows, int cols, double target_x, double target_y,
                                        double hint_x, double hint_y, double sigma);
    public static native int searchGridEnhanced(int rows, int cols, double target_x, double target_y,
                                                double hint_x, double hint_y,
                                                double vel_x, double vel_y, double sigma);
    
    // Discrete-Time Quantum Walk (DTQW) - classical simulation of quantum interference.
    // Returns {cells visited, found 1/0}; found=0 means the probe budget ran out.
    public static native int[] searchDtqw(int rows, int cols, double target_x, double target_y,
                                          double hint_x, double hint_y, double sigma, int max_steps);
    
    // DTQW with Sharp Restart (Phys Rev Research 2025) - restarts with widened sigma on stall.
    // Returns {cells visited, found 1/0}; total probes capped at max_steps.
    public static native int[] searchDtqwRestarted(int rows, int cols, double target_x, double target_y,
                                                   double hint_x, double hint_y, double sigma, int max_steps);

    // Grover amplitude-amplification search - the robust quantum search.
    // Returns {probes, found 1/0}; ~1 probe with ~100% hit probability (single target).
    public static native int[] searchGrover(int rows, int cols, double target_x, double target_y,
                                            double hint_x, double hint_y, double sigma, int max_probes);

    // Multi-target Grover: hunt ALL tracked objects in one coordinated search.
    // targetsXY = flat [x0,y0,x1,y1,...]. Returns {probes, allFound 1/0,
    // per-target found...}; probes ~ number of objects vs classical sweep ~N.
    public static native int[] searchGroverMulti(int rows, int cols, double[] targetsXY,
                                                 int maxProbes);
    
    public static native float[] detectMotion(byte[] frame, int width, int height,
                                              float[] background, float alpha, int thresh);

    // Multi-object: float[4*K] = {cx,cy,significance,area} per motion blob, ranked
    // by motion significance (peak contrast / 64), up to 32. Any-size detection.
    public static native float[] detectMultiMotion(byte[] frame, int width, int height,
                                                   float[] background, float alpha,
                                                   int thresh, int minPixels);

    // Overlapping grid-of-grids centroids: float[4*W*W], W=2*sub-1,
    // {cx,cy,mass,peak} per window (peak = strongest contrast / 64).
    public static native float[] gridCentroids(byte[] frame, int width, int height,
                                               float[] background, float alpha,
                                               int thresh, int sub);

    // Grid-of-grids hierarchical search; returns fine cells visited.
    public static native int searchGridOfGrids(int rows, int cols, double target_x, double target_y,
                                               double hint_x, double hint_y, double sigma, int sub);

    // Contrast-AF sharpness (Tenengrad) of a pixel window in a Y frame; higher =
    // sharper. Drives the lens-tap focus hill-climb on the tracked target's window.
    public static native float afSharpness(byte[] frame, int width, int height,
                                           int x0, int y0, int x1, int y1);

    // Ego-motion compensation: estimate global translation prev->cur and shift the
    // background model to the current viewpoint (drone-ready). Returns {shiftX,shiftY}.
    public static native float[] compensateBackground(byte[] prev, byte[] cur,
                                                      int width, int height, float[] background);
}
