# AegisRT Hackathon — sensor-capable vision module

A **separate** perception prototype for the hackathon, kept apart from the
phone field tracker. A QNX Video Capture adapter accepts frames from a context
and buffers configured by board-specific code. Physical capture, thermal and
depth hardware have not been demonstrated. The pseudo-thermal view is based on
visible-light intensity, not temperature.

## Contents
- `vision.h/.c` — portable vision core:
  - **colour gate**: isolate a target colour by chroma hue (red/orange/yellow/
    green/cyan/blue/purple/magenta/pink/brown/white/gray/black). No training.
  - **night boost**: low-light gain + lowered detection threshold from scene luma.
  - **thermal view**: ironbow colormap and pseudo-thermal luma rendering.
  - **sensor caps**: stub capability enumeration and source-selection interface.
- `test-vision.c` — host unit tests (colour separation, night params, ironbow,
  sensor abstraction). `make test` → ALL PASS.
- `thermal-detection.h/.c` — accepts raw 16-bit thermal sensor frames and finds
  hot-blob candidates through `../core/detector.c`. Rejects pseudo-thermal frames
  and colour-only capabilities. The future sensor adapter must supply actual raw
  samples, their dimensions and stride, and trustworthy source metadata.
- `camera-qnx.c` and `capture-adapter.c` — acquire and release buffers via an
  already-configured QNX Video Capture context. A board integration must open,
  configure, enable, negotiate format and own the context and buffers.
- `flight-loop.c` — perception-only step: reads and releases a frame, rejects
  malformed or out-of-order samples, computes luma motion with optional
  gyro-triggered translation compensation, or detects raw thermal hot blobs.
  It does not command flight, aim a camera or produce persistent object tracks.
- `Makefile` — host tests and QNX cross-compilation; this is not a linked flight
  application or a safety-certified control system.

## Drone-oriented cores
- **Ego-motion compensation** (`core/ego-motion.c`): translation-only image
  alignment. In a synthetic host panning test, measured residual motion fell from
  44.5% to 0%; this is not a real-flight or rotation test. The Android pipeline
  has a gyro-based automatic trigger. The separate flight step also implements
  a gyro trigger, tested with fake sensor data; neither has been flight-tested.
- **Contrast-AF** (`core/focus-af.c`): sharpness hill-climb on a target window.
  The QNX module does not yet connect it to a lens.

## Verified
- Host: `make test` exercises vision, synthetic thermal, ego-motion and a fake
  capture source with the flight step. The focus core has a separate host test
  in `tests/test-focus-af.c`.
- QNX: `make qnx` cross-compiles the adapter and cores. This alone does not
  demonstrate a running QNX camera, drone, or complete perception application.

## Real-sensor binding (hardware-dependent, honest scope)
- `camera-qnx.c` wraps the QNX **Video Capture** API supplied with this SDK; it
  does not open or configure a device. It is independent of the separate QNX
  Camera add-on. The older `HAVE_QNX_CAMERA` enumeration hook still requires a
  platform implementation; the adapter is not wired into that hook.
- The integrator must verify pixel format, buffer size, stride and provenance;
  a colourized image must never be declared a raw thermal frame. The only
  supported thermal input is native-endian 16-bit samples increasing with heat.
- QEMU has no physical sensor. No thermal/depth acquisition or real lens control
  is demonstrated by this module.
- The thermal detector is tested using synthetic data, not a real camera. Its
  candidates are relative hot blobs, not verified people or calibrated
  temperatures; physical sensor capture and field validation remain future work.

## Relation to the rest of AegisRT
- The separate core files include multi-target Grover (`core/grid-search.c`) and
  contrast-AF (`core/focus-af.c`); the module's Makefile compiles contrast-AF,
  but does not link or run a combined QNX application.
- The phone app keeps birdgate (learned appearance gate) + lens-tap; this module
  is the hackathon's sensor-capable QNX core.
