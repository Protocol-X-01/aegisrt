#!/usr/bin/env python3
"""Train the AegisRT 'birdgate' appearance classifier: a small CNN that scores a
motion-candidate patch as animal/bird (1) vs vegetation/clutter/empty (0).

Why: background subtraction proposes movers but cannot tell a bird from a
wind-blown twig (both move). This learned appearance gate separates them by
shape/texture/context. It runs on the phone's NNAPI/TPU delegate as a second
TFLite model and modulates each track's significance.

Training data:
  positives = synthetic bird/animal silhouettes on sky, rendered across scales
              (3..30 px) so the tiny distant regime is covered.
  negatives = REAL clutter patches from field footage (park/netting/garden) +
              synthetic empty-sky / branch / leaf textures.

HONEST SCOPE: positives are synthetic (no labelled real bird dataset on hand),
so real-world tiny-bird recall must be confirmed in the field. Real clutter
negatives anchor the vegetation rejection. Metrics are written to birdgate-metrics.json.

Run with the ML venv: /mnt/ProtocolData/aegisrt/mlenv/bin/python make_birdgate_model.py
"""
import json
import os
import numpy as np
from PIL import Image, ImageDraw

IN = 48
HERE = os.path.dirname(os.path.abspath(__file__))
FIELD = "/mnt/ProtocolData/aegisrt/field-20261207"
ASSET = os.path.join(HERE, "app/src/main/assets/birdgate.tflite")


# ---------------- positives: bird/animal silhouettes on sky ----------------
def sky(rng):
    top, bot = rng.uniform(150, 215), rng.uniform(205, 248)
    g = np.linspace(top, bot, IN)[:, None] * np.ones((1, IN))
    return g + rng.normal(0, 3.5, (IN, IN))


def bird_template(rng, phase):
    """High-res flying-bird silhouette (wings spread), white on black."""
    S = 96
    im = Image.new("L", (S, S), 0)
    d = ImageDraw.Draw(im)
    cx, cy = S // 2, S // 2
    # body
    d.ellipse([cx - 7, cy - 12, cx + 7, cy + 12], fill=255)
    # wings: sweep up/level/down by phase
    dy = {"up": -22, "level": -4, "down": 16}[phase]
    for sgn in (-1, 1):
        pts = [(cx, cy - 2), (cx + sgn * 20, cy + dy // 2),
               (cx + sgn * 44, cy + dy), (cx + sgn * 20, cy + 6), (cx, cy + 6)]
        d.polygon(pts, fill=255)
    return im


def animal_template(rng):
    """Perched bird / squirrel: compact body + tail, white on black."""
    S = 96
    im = Image.new("L", (S, S), 0)
    d = ImageDraw.Draw(im)
    cx, cy = S // 2, S // 2 + 6
    d.ellipse([cx - 16, cy - 18, cx + 16, cy + 16], fill=255)   # body
    d.ellipse([cx - 8, cy - 30, cx + 10, cy - 12], fill=255)    # head
    tail = rng.choice([-1, 1])
    d.arc([cx + tail * 8 - 20, cy - 30, cx + tail * 8 + 20, cy + 10],
          200, 340, fill=255, width=8)                          # tail curve
    return im


def make_positive(rng):
    img = sky(rng)
    size = int(rng.integers(3, 31))                 # wingspan/body in px
    tmpl = animal_template(rng) if rng.random() < 0.3 else \
        bird_template(rng, rng.choice(["up", "level", "down"]))
    mask = np.asarray(tmpl.resize((size, size), Image.BILINEAR), np.float32) / 255.0
    cx = int(rng.integers(size // 2 + 1, IN - size // 2 - 1))
    cy = int(rng.integers(size // 2 + 1, IN - size // 2 - 1))
    x0, y0 = cx - size // 2, cy - size // 2
    dark = rng.uniform(25, 80)                      # silhouette darker than sky
    region = img[y0:y0 + size, x0:x0 + size]
    img[y0:y0 + size, x0:x0 + size] = region * (1 - mask) + dark * mask
    return np.clip(img, 0, 255), size


# ---------------- negatives: real clutter + synthetic textures ----------------
def real_negatives(rng, n):
    files = ["neg-park.raw", "neg-net.raw", "today.raw"]
    patches = []
    W, H = 640, 480
    for _ in range(n):
        f = os.path.join(FIELD, rng.choice(files))
        fsz = os.path.getsize(f)
        nframes = fsz // (W * H)
        if nframes < 1:
            continue
        fr = int(rng.integers(0, nframes))
        with open(f, "rb") as fh:
            fh.seek(fr * W * H)
            buf = fh.read(W * H)
        if len(buf) < W * H:
            continue
        frame = np.frombuffer(buf, np.uint8).reshape(H, W).astype(np.float32)
        x = int(rng.integers(0, W - IN)); y = int(rng.integers(0, H - IN))
        patches.append(frame[y:y + IN, x:x + IN])
    return patches


def synth_negative(rng):
    kind = rng.random()
    if kind < 0.4:                                  # empty sky
        return sky(rng)
    img = sky(rng) if kind < 0.7 else np.full((IN, IN), rng.uniform(90, 180))
    img += rng.normal(0, 4, (IN, IN))
    if kind >= 0.4:                                 # branch lines / leaf specks
        for _ in range(int(rng.integers(1, 5))):
            x0, y0 = rng.integers(0, IN, 2)
            ang = rng.uniform(0, np.pi)
            ln = rng.integers(10, 40)
            for t in range(ln):
                x = int(x0 + t * np.cos(ang)); y = int(y0 + t * np.sin(ang))
                if 0 <= x < IN and 0 <= y < IN:
                    img[y, x] = rng.uniform(20, 70)
        for _ in range(int(rng.integers(0, 8))):    # leaf specks amid texture
            x, y = rng.integers(1, IN - 1, 2)
            img[y, x] = rng.uniform(20, 80)
    return np.clip(img, 0, 255)


def build_data():
    rng = np.random.default_rng(7)
    xs, ys, scales = [], [], []
    for _ in range(8000):
        img, sz = make_positive(rng)
        xs.append(img); ys.append(1); scales.append(sz)
    real = real_negatives(rng, 5000)
    for p in real:
        xs.append(p); ys.append(0); scales.append(-1)
    for _ in range(8000 - len(real)):
        xs.append(synth_negative(rng)); ys.append(0); scales.append(-1)
    x = np.stack(xs).astype(np.float32) / 255.0
    x = x.reshape(-1, IN, IN, 1)
    y = np.array(ys, np.float32)
    sc = np.array(scales, np.int32)
    return x, y, sc


def main():
    import tensorflow as tf
    x, y, sc = build_data()
    n = len(x)
    idx = np.random.default_rng(1).permutation(n)
    cut = int(n * 0.8)
    tr, va = idx[:cut], idx[cut:]
    print(f"data: {n} patches  train={len(tr)} val={len(va)}  "
          f"pos={int(y.sum())} neg={int((1-y).sum())}")

    model = tf.keras.Sequential([
        tf.keras.layers.Input(shape=(IN, IN, 1)),
        tf.keras.layers.Conv2D(16, 3, padding="same", activation="relu"),
        tf.keras.layers.MaxPooling2D(2),
        tf.keras.layers.Conv2D(32, 3, padding="same", activation="relu"),
        tf.keras.layers.MaxPooling2D(2),
        tf.keras.layers.Conv2D(64, 3, padding="same", activation="relu"),
        tf.keras.layers.MaxPooling2D(2),
        tf.keras.layers.GlobalAveragePooling2D(),
        tf.keras.layers.Dense(32, activation="relu"),
        tf.keras.layers.Dense(1, activation="sigmoid"),
    ])
    model.compile(optimizer=tf.keras.optimizers.Adam(1e-3),
                  loss="binary_crossentropy", metrics=["accuracy"])
    model.fit(x[tr], y[tr], validation_data=(x[va], y[va]),
              epochs=14, batch_size=64, verbose=2)

    # Honest metrics: overall + per-scale positive recall + real-negative FPR.
    p = model.predict(x[va], batch_size=128, verbose=0).ravel()
    pred = (p > 0.5).astype(np.float32)
    yv, scv = y[va], sc[va]
    acc = float((pred == yv).mean())
    pos = yv == 1
    recall = float(pred[pos].mean())
    realneg = (yv == 0) & (scv == -1)
    fpr = float(pred[realneg].mean())
    buckets = {}
    for lo, hi in [(3, 6), (7, 12), (13, 30)]:
        m = pos & (scv >= lo) & (scv <= hi)
        buckets[f"{lo}-{hi}px"] = float(pred[m].mean()) if m.any() else None
    metrics = {"val_accuracy": acc, "positive_recall": recall,
               "real_clutter_fpr": fpr, "recall_by_scale": buckets,
               "n_val": int(len(va))}
    print("METRICS:", json.dumps(metrics, indent=2))

    conv = tf.lite.TFLiteConverter.from_keras_model(model)
    conv.optimizations = [tf.lite.Optimize.DEFAULT]
    tfl = conv.convert()
    os.makedirs(os.path.dirname(ASSET), exist_ok=True)
    with open(ASSET, "wb") as f:
        f.write(tfl)
    with open(os.path.join(HERE, "birdgate-metrics.json"), "w") as f:
        json.dump(metrics, f, indent=2)
    print(f"Wrote {ASSET} ({len(tfl)} bytes)")


if __name__ == "__main__":
    main()
