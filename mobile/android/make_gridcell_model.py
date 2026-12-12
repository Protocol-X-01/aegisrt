#!/usr/bin/env python3
"""Create a small TFLite model that classifies which 10x10 grid cell a target
is in, from a 32x32 grayscale frame with a bright blob. Trained on synthetic
data. The app runs this on the NNAPI (mtk-neuron) delegate; the argmax cell
becomes the planner's hint.
"""
import numpy as np
import tensorflow as tf

GRID = 10
IN = 32
EPOCHS = 12
BATCH = 64

def make_sample(rng):
    # bright gaussian blob at a random grid cell center
    cell_r = rng.integers(0, GRID)
    cell_c = rng.integers(0, GRID)
    cx = (cell_c + 0.5) / GRID * IN
    cy = (cell_r + 0.5) / GRID * IN
    yy, xx = np.mgrid[0:IN, 0:IN]
    d2 = (xx - cx) ** 2 + (yy - cy) ** 2
    img = 30.0 + 20.0 * rng.random((IN, IN))          # background noise
    img += 200.0 * np.exp(-d2 / (2 * 2.5 ** 2))        # hot blob
    img = np.clip(img, 0, 255).astype(np.float32) / 255.0
    label = cell_r * GRID + cell_c
    return img, label

def build_dataset(n, seed):
    rng = np.random.default_rng(seed)
    xs, ys = [], []
    for _ in range(n):
        img, label = make_sample(rng)
        xs.append(img)
        ys.append(label)
    x = np.stack(xs).reshape(-1, IN, IN, 1)
    y = tf.one_hot(ys, GRID * GRID)
    return tf.data.Dataset.from_tensor_slices((x, y)).batch(BATCH).prefetch(4)

model = tf.keras.Sequential([
    tf.keras.layers.Input(shape=(IN, IN, 1)),
    tf.keras.layers.Conv2D(8, 3, padding='same', activation='relu'),
    tf.keras.layers.Conv2D(16, 3, padding='same', activation='relu'),
    tf.keras.layers.Conv2D(32, 3, padding='same', activation='relu'),
    tf.keras.layers.GlobalAveragePooling2D(),
    tf.keras.layers.Dense(64, activation='relu'),
    tf.keras.layers.Dense(GRID * GRID, activation='softmax'),
])
model.compile(optimizer='adam', loss='categorical_crossentropy',
              metrics=['accuracy'])
model.fit(build_dataset(4000, 1), epochs=EPOCHS,
          validation_data=build_dataset(500, 2), verbose=1)

# Export to TFLite (float32; the app applies the NNAPI delegate at runtime).
conv = tf.lite.TFLiteConverter.from_keras_model(model)
conv.optimizations = [tf.lite.Optimize.DEFAULT]
tflite = conv.convert()
out = '/home/protocolx/Projects/aegisrt/mobile/android/app/src/main/assets/gridcell.tflite'
import os
os.makedirs(os.path.dirname(out), exist_ok=True)
with open(out, 'wb') as f:
    f.write(tflite)
print(f"Wrote {out} ({len(tflite)} bytes)")
