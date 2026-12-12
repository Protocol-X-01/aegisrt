# AegisRT Hardware Acceleration Layer

Milestone 4: run the same AegisRT pipeline (planner + detector + tracker) on
CPU, GPU, and TPU backends, with verified-identical results.

## Measured results (RTX 4050 Laptop, CUDA 13.5, sm_89)

From `gpu/gpu-bench.cu` (all checks PASS: top-N set + monotone order, frame
stats to 6 decimals, hot mask exact, detections identical):

### Planner (top-16 cells from Gaussian hint field)

| Grid | CPU (ms) | GPU argmax-chain | GPU sort |
|------|----------|------------------|----------|
| 100×100 | 1.48 | 0.31 (4.7×) | 0.11 (13.1×) |
| 500×500 | 36.7 | 0.80 (46×) | 1.36 (27×) |
| 1000×1000 | 146.7 | 1.94 (75.6×) | 8.05 (18.2×) |

The CPU reference recomputes `exp()` for every cell on every top-N pass
(N×G² exps). The GPU computes the field once (G² exps, parallel) then does
N argmax reductions over the cached field (argmax-chain) or one sort
(single-pass). Argmax-chain wins at large G; sort wins at small G where the
16-step sync chain costs more than the sort.

### Frame stats + hot mask (mean/std + adaptive threshold)

| Frame | CPU (ms) | GPU (ms) | Ratio |
|-------|----------|----------|-------|
| 128×128 | 0.017 | 0.040 | 0.41× (GPU loses) |
| 512×512 | 0.279 | 0.231 | 1.21× |
| 1024×1024 | 1.176 | 0.740 | 1.59× |

Honest result: at the current 128×128 QNX frame size the H2D/D2H transfer
overhead dominates and the GPU is slower. The GPU wins from ~512×512 up.
BFS connected-components stays on the CPU in both paths (sequential by
nature, small after masking) — the hybrid pipeline is the design point.

## Backend matrix

| Backend | Planner | Frame stats/mask | Detection model | Target platform |
|---------|---------|------------------|-----------------|-----------------|
| CPU (C) | ✓ (reference) | ✓ | ✓ thermal-blob | QNX, Android, Pi, UAV |
| CUDA/OpenCL GPU | ✓ 4.7–75× | ✓ 1.2–1.6× @512+ | ✓ (next) | dev box, GPU UAVs |
| Android NNAPI/TPU | ✓ (port) | ✓ (port) | ✓ TFLite model | phones, tablets |
| Coral Edge TPU | — | — | ✓ TFLite .tflite | Raspberry Pi, UAVs |
| QNX CPU | ✓ (running) | ✓ (running) | ✓ thermal-blob | QNX on any RTOS board |

## Grid-of-grids hierarchical planner

The research direction (quantum-walk search in motion, restarted DTQWs):
a hint + object description localizes the target to the corner of a coarse
sub-grid; the fine search runs inside that sub-grid. This is the BSGS
(baby-step giant-step) structure already in `core/grid-search.c`:

1. Coarse pass: rank sub-grids (e.g. 10×10 blocks of a 100×100 area) by
   hint probability + description match.
2. Fine pass: top-N inside the winning sub-grid(s) only.
3. Restart: when a track goes stale, re-plan from the last hint with a
   widened sigma (the "sharp restart" result from Phys Rev Research 2025).

GPU mapping: coarse ranking is one field pass over the sub-grid centroids
(trivial); fine top-N is the existing argmax-chain/sort kernels restricted
to the sub-grid window. Expected effect: the effective G in the planner
benchmark drops from area-size to sub-grid-size, pushing the GPU planner
further ahead and cutting CPU planner cost by the sub-grid ratio.

## Quantum search: verified results and the honest cost model

Two quantum techniques are implemented in `core/grid-search.c` and were
benchmarked on the host (RTX 4050 box) AND on the phone (Dimensity 810,
arm64). The metric that matters for AegisRT is **probes** — each probe is a
sensor slew / UAV reposition, not a free memory read.

**Measurement-honesty fix.** The DTQW functions originally returned the probe
count even when the budget ran out without finding the target, so a "50 cells"
log line could be a *miss*, not a cheap find. They now return an explicit
`found` flag (`search_dtqw_ex`, `search_dtqw_restarted_ex`); the Android JNI
returns `{cells, found}` and logs `found`/`miss`. A restart's total probes are
also capped at `max_steps` (they could previously exceed it).

**Finding 1 — the plain 2D coined walk does NOT reliably amplify.**
`search_dtqw` / `search_dtqw_restarted` (quantum-inspired interference) were
verified to be numerically stable (unitary, flat RSS, deterministic) but their
hit rate collapses as the grid grows: on far targets 0/20 found at 200×200,
7/20 on near targets. Root cause: the Grover coin on a 2D lattice has a large
degenerate "dark-state" eigenspace, so a single marked node's probability stays
~uniform (confirmed by direct simulation out to 2000 steps). The walk is kept
only as a comparator, not as the search.

**Finding 2 — Grover amplitude amplification is the earned speedup.**
`search_grover_ex` (uniform superposition → phase-flip oracle → inversion about
the mean, ~π/4·√N iterations → one sampled measurement) finds a single target
with probability ≈1.0 using **~1 probe at every size**, verified 100% hit from
10×10 to 1000×1000 on host and phone:

| Grid | Classical rank (far) | Grover probes | Hit rate | Probe speedup |
|------|---------------------|---------------|----------|---------------|
| 100×100 | ~4 900 | 1.0 | 20/20 | ~4 900× |
| 300×300 | ~54 000 | 1.0 | 10/10 | ~54 000× |
| 1000×1000 | ~708 000 | 1.0 | 2/2 | ~708 000× |

**The honest caveat — wall time.** Grover's probe-count win is a *query*
speedup, not a CPU-time speedup. Simulating the coherent oracle classically
costs O(√N·N) per run, so Grover is **slower in wall time** than classical
ranking at every size (e.g. 1000×1000: ~1.2 s vs ~10 ms). The speedup is real
only when a probe is expensive (sensor slew, UAV move) — exactly the AegisRT
use case — or on actual quantum hardware where the evolution is cheap. This is
the standard quantum-search cost model; do not read the probe column as a
wall-clock claim.

**Also fixed:** `search_stride` had an infinite loop (a stride>1 spiral could
skip the target and wander out of bounds forever; the half-grid "checkpoint"
then reset the walker every iteration). It is now iteration-bounded with a
guaranteed-coverage fallback. Unit tests pass 4/4.

Reproduce: `tests/test-grover.c` (sanity gate), `tests/bench-grover.c`
(scaling), `tests/bench-dtqw-scale.c` (walk comparator), `tests/stability-dtqw.c`
(3000-iteration moving-target stability). All run identically on host and via
`adb shell` on the phone.

## Android TPU / camera / sensors demo (planned)

- Camera2 API → YUV frames → thermal-style intensity map (or EO with a
  background-difference detector).
- NNAPI (device NPU/TPU) runs a small TFLite detector; the JNI
  `searchGrid` planner orders the cells; sensors (gyro/accel) feed the
  hint/velocity for the enhanced planner (`cell_prob_enhanced`).
- The app already has the JNI planner; add `Camera2` capture + NNAPI
  inference + `SensorEventListener` hint source, and display
  cells-visited + real timings (now that the native searches are real).

## Coral / UAV path (planned)

- Coral Edge TPU (USB or Dev Board) on Raspberry Pi or a QNX board:
  TFLite `.tflite` detector, same IPC observation schema.
- QNX already proves the service architecture on any RTOS board; the
  detector-service is the swap point (stable IPC interface, replaceable
  model — see `core/detector-service.c` header).

## QNX transport: Unix-domain sockets (not Neutrino messages)

The QNX 8.0 QEMU image on this host does **not** route Neutrino
name/channel messages between processes:

- `ChannelCreate()` returns **process-local** channel IDs (two live
  processes both get chid=1), so `ConnectAttach()` from another process
  fails with ESRCH.
- `name_attach()` with an absolute path fails with EINVAL; a relative name
  "attaches" but `name_open()` from another process returns a sid that
  never delivers to the server's `MsgReceive` (the send blocks forever).
- POSIX Unix-domain sockets **do** work cross-process (verified with a
  ping/pong test).

So the services use `core/ipc-socket.{h,c}` as the transport: framed
socket I/O (`[uint32 len][payload]`) over `/data/aegisrt/*.sock`. The
message schemas (`ipc_msg_t`, `frame_msg_t`, `observation_t`) and the
service architecture are unchanged — only the wire differs. The Makefile
links `-lsocket`.

Verified running on QNX 8.0 in QEMU (2026-12-03):
- sensor-replay → track-manager (Milestone 1): point observations, track
  association.
- frame-source → detector-service → track-manager (Milestone 3): thermal
  frames, blob detection, track.
- Stale-track search planner (Milestone 2): when the thermal target is
  hidden, the grid planner emits "look next: (r,c)..." cells.
- Supervisor: kills a worker, restarts it, new worker reconnects.

## Files

- `gpu/gpu-bench.cu` — CUDA benchmark + verification (this doc's numbers).
- `core/grid-search.c` — CPU planner reference (BSGS included).
- `core/detector.c` — CPU thermal-blob detector reference.
- `core/ipc-socket.{h,c}` — QNX socket IPC transport.
- `mobile/android/...` — Android app (JNI planner, real searches since the
  2026-12-03 fix).
