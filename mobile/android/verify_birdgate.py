#!/usr/bin/env python3
"""Verify the SHIPPED birdgate.tflite (not just the Keras model) infers correctly:
bird silhouettes -> high animal probability, real field clutter -> low.
Run: /mnt/ProtocolData/aegisrt/mlenv/bin/python verify_birdgate.py
"""
import numpy as np
import tensorflow as tf
import make_birdgate_model as m

interp = tf.lite.Interpreter(model_path=m.ASSET)
interp.allocate_tensors()
inp = interp.get_input_details()[0]
out = interp.get_output_details()[0]


def score(img):
    x = (np.clip(img, 0, 255) / 255.0).astype(np.float32).reshape(1, m.IN, m.IN, 1)
    interp.set_tensor(inp["index"], x)
    interp.invoke()
    return float(interp.get_tensor(out["index"])[0][0])


rng = np.random.default_rng(99)
buckets = {(3, 6): [], (7, 12): [], (13, 30): []}
for _ in range(400):
    img, sz = m.make_positive(rng)
    p = score(img)
    for (lo, hi), arr in buckets.items():
        if lo <= sz <= hi:
            arr.append(p)
print("TFLite bird recall@0.5 by scale:")
for (lo, hi), arr in buckets.items():
    if arr:
        rec = np.mean(np.array(arr) > 0.5)
        print(f"  {lo}-{hi}px: recall={rec:.2f} meanP={np.mean(arr):.2f} n={len(arr)}")

neg = m.real_negatives(rng, 300)
ps = np.array([score(p) for p in neg])
print(f"TFLite real-clutter: meanP={ps.mean():.3f} FPR@0.5={np.mean(ps>0.5):.3f} n={len(ps)}")
