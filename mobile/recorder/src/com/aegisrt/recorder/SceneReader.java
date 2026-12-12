package com.aegisrt.recorder;

import android.content.Context;
import android.graphics.Bitmap;
import ai.onnxruntime.OnnxTensor;
import ai.onnxruntime.OrtEnvironment;
import ai.onnxruntime.OrtSession;
import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.nio.FloatBuffer;
import java.util.Collections;

final class SceneReader {
    private static final String[] PLACES = {"buildings", "forest", "glacier", "mountain", "sea", "street"};
    private static final float[] MEAN = {.485f, .456f, .406f}, STD = {.229f, .224f, .225f};
    private static final int SIDE = 224;
    private SceneReader() {}

    static String describe(Context context, Bitmap source, boolean readableText) {
        Bitmap image = Bitmap.createScaledBitmap(source, SIDE, SIDE, true);
        int[] pixels = new int[SIDE * SIDE];
        image.getPixels(pixels, 0, SIDE, 0, 0, SIDE, SIDE);
        if (image != source) image.recycle();
        long light = 0, lightSquared = 0;
        for (int pixel : pixels) {
            int luma = (54 * (pixel >> 16 & 255) + 183 * (pixel >> 8 & 255) + 19 * (pixel & 255)) >> 8;
            light += luma;
            lightSquared += luma * luma;
        }
        double mean = (double) light / pixels.length;
        if (mean < 26) return "The frame is very dark.";
        if (mean > 234) return "The frame is very bright.";
        if (lightSquared / (double) pixels.length - mean * mean < 70) return "There is little contrast in this frame.";
        if (readableText) return "The on-device reader found printed text.";
        float[] rgb = new float[pixels.length * 3];
        for (int channel = 0; channel < 3; channel++) {
            int shift = 16 - channel * 8;
            for (int i = 0; i < pixels.length; i++)
                rgb[channel * pixels.length + i] = (((pixels[i] >> shift & 255) / 255f) - MEAN[channel]) / STD[channel];
        }
        // Release native model and working memory after each user-requested still.
        try (InputStream in = context.getAssets().open("scene/scene.onnx");
             ByteArrayOutputStream model = new ByteArrayOutputStream()) {
            byte[] chunk = new byte[32768];
            int count;
            while ((count = in.read(chunk)) != -1) model.write(chunk, 0, count);
            OrtEnvironment env = OrtEnvironment.getEnvironment();
            try (OrtSession.SessionOptions opts = new OrtSession.SessionOptions()) {
                opts.setIntraOpNumThreads(2);
                opts.setInterOpNumThreads(1);
                try (OrtSession session = env.createSession(model.toByteArray(), opts);
                     OnnxTensor input = OnnxTensor.createTensor(env, FloatBuffer.wrap(rgb), new long[]{1,3,SIDE,SIDE});
                     OrtSession.Result prediction = session.run(Collections.singletonMap("input", input))) {
                    float[] scores = ((float[][])prediction.get(0).getValue())[0];
                    int best = 0;
                    for (int i = 1; i < scores.length; i++) if (scores[i] > scores[best]) best = i;
                    double total = 0;
                    for (float s : scores) total += Math.exp(s - scores[best]);
                    if (1.0 / total >= .80) return "Possible outdoor scene: " + PLACES[best] + ".";
                    return "No clear match among the six outdoor scene types.";
                }
            }
        } catch (Exception | LinkageError e) {
            return "Outdoor scene estimate unavailable on this device.";
        }
    }
}
