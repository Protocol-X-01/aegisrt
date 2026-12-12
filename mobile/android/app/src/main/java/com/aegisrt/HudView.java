package com.aegisrt;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.util.AttributeSet;
import android.view.View;

import java.util.Locale;

/**
 * Sniper-style HUD scope over the camera preview. Draws the grid-of-grids
 * sub-grid, a reticle per active tracker (centre/primary emphasised), and
 * telemetry (zoom / focus / mode left, hits + tracker count right).
 */
public class HudView extends View {
    private final Paint line = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint thin = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint text = new Paint(Paint.ANTI_ALIAS_FLAG);
    private boolean hasTarget = false;
    private float tx = 0.5f, ty = 0.5f, conf = 0f;
    private String topLeft = "";
    private String topRight = "";
    private String qLine = "";   // multi-target quantum search readout
    // multi-tracker scene
    private int nTracks = 0;
    private float[] trX = new float[0];
    private float[] trY = new float[0];
    private int[] trId = new int[0];
    private int subGrid = 0;
    // Focus aim: where the lens is actually metering (central/peripheral/lock).
    private boolean hasAim = false;
    private float aimX = 0.5f, aimY = 0.5f;
    private String aimSrc = "C";

    public HudView(Context c, AttributeSet a) {
        super(c, a);
        line.setColor(Color.rgb(0, 255, 140));
        line.setStrokeWidth(2.5f);
        line.setStyle(Paint.Style.STROKE);
        thin.setColor(Color.rgb(0, 255, 140));
        thin.setStrokeWidth(1f);
        thin.setStyle(Paint.Style.STROKE);
        thin.setAlpha(60);
        text.setColor(Color.rgb(0, 255, 140));
        text.setTypeface(Typeface.MONOSPACE);
        text.setShadowLayer(4f, 0f, 0f, Color.BLACK);
    }

    public void update(boolean has, float x, float y, float conf, String tl, String tr) {
        hasTarget = has;
        tx = x;
        ty = y;
        this.conf = conf;
        topLeft = tl;
        topRight = tr;
        invalidate();
    }

    public void setTracks(int n, float[] xs, float[] ys, int[] ids, int sub) {
        nTracks = n;
        trX = xs;
        trY = ys;
        trId = ids;
        subGrid = sub;
        invalidate();
    }

    // Multi-target Grover telemetry: objects localized / tracked, probes used.
    public void setQuantum(int found, int n, int probes) {
        qLine = n > 0 ? String.format(Locale.US, "Q %d/%d  P%d", found, n, probes) : "";
        invalidate();
    }

    // Focus aim marker: the point the lens is metering, and its source
    // (C=central centroid, P=captured peripheral, L=lock-on).
    public void setAim(float x, float y, String src) {
        hasAim = true;
        aimX = x;
        aimY = y;
        aimSrc = src;
        invalidate();
    }

    @Override
    protected void onDraw(Canvas c) {
        int W = getWidth(), H = getHeight();
        if (W == 0 || H == 0) return;

        // Grid-of-grids: sub-grid boundaries.
        if (subGrid > 1) {
            for (int i = 1; i < subGrid; i++) {
                float x = W * i / (float) subGrid;
                float y = H * i / (float) subGrid;
                c.drawLine(x, 0, x, H, thin);
                c.drawLine(0, y, W, y, thin);
            }
        }

        // Centre sight.
        float cx = W / 2f, cy = H / 2f;
        line.setAlpha(70);
        c.drawLine(cx - 46, cy, cx + 46, cy, line);
        c.drawLine(cx, cy - 46, cx, cy + 46, line);
        c.drawCircle(cx, cy, 64, line);
        line.setAlpha(255);

        // A reticle per tracker; index 0 (centre/primary) emphasised.
        for (int i = 0; i < nTracks && i < trX.length; i++) {
            float x = trX[i] * W, y = trY[i] * H;
            boolean primary = (i == 0);
            float r = primary ? 78 : 46;
            line.setAlpha(primary ? 255 : 160);
            line.setStrokeWidth(primary ? 2.5f : 1.6f);
            c.drawCircle(x, y, r, line);
            c.drawLine(x - r - 26, y, x - r + 10, y, line);
            c.drawLine(x + r - 10, y, x + r + 26, y, line);
            c.drawLine(x, y - r - 26, x, y - r + 10, line);
            c.drawLine(x, y + r - 10, x, y + r + 26, line);
            c.drawCircle(x, y, 3, line);
            text.setTextSize(primary ? 26f : 20f);
            String lbl = (i < trId.length ? "T" + trId[i] : "T") +
                    (primary ? String.format(Locale.US, " %.0f%%", conf * 100) : "");
            c.drawText(lbl, Math.min(x + r + 8, W - 90), y - 6, text);
        }
        line.setAlpha(255);
        line.setStrokeWidth(2.5f);

        // Focus aim: a bright diamond where the lens is metering (C/P/L source).
        if (hasAim) {
            float ax = aimX * W, ay = aimY * H;
            line.setColor(Color.rgb(255, 200, 0));
            line.setStrokeWidth(2.5f);
            float d = 20;
            c.drawLine(ax, ay - d, ax + d, ay, line);
            c.drawLine(ax + d, ay, ax, ay + d, line);
            c.drawLine(ax, ay + d, ax - d, ay, line);
            c.drawLine(ax - d, ay, ax, ay - d, line);
            text.setColor(Color.rgb(255, 200, 0));
            text.setTextSize(20f);
            c.drawText(aimSrc, Math.min(ax + d + 4, W - 30), ay - 4, text);
            text.setColor(Color.rgb(0, 255, 140));
            line.setColor(Color.rgb(0, 255, 140));
        }

        // Telemetry.
        text.setTextSize(28f);
        c.drawText(topLeft, 24, 48, text);
        float tw = text.measureText(topRight);
        c.drawText(topRight, W - tw - 24, 48, text);
        if (!qLine.isEmpty()) {
            float qw = text.measureText(qLine);
            c.drawText(qLine, W - qw - 24, 84, text);
        }
    }
}
