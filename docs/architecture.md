# AegisRT Architecture (Milestones 1-3)

## Process model

Five QNX processes, each isolated by the microkernel:

| Process | Role | Lifecycle |
|---|---|---|
| `track-manager` | Service. `NameAttach("/dev/aegisrt/track")`, `MsgReceive`s observations, associates into tracks, runs the stale-track **grid search planner**, records timing. | Long-lived; never restarted by the demo. |
| `detector-service` | Perception. `NameAttach("/dev/aegisrt/detect")`, receives thermal frames, runs the thermal-blob detector, forwards detections (or a heartbeat when empty) to `track-manager`. The "replaceable service." | Long-lived. |
| `frame-source` | Producer. `ConnectByName("/dev/aegisrt/detect")`, `MsgSend`s synthetic thermal frames for a moving target; periodically loses it. | The worker that gets killed/restarted. |
| `sensor-replay` | Milestone 1 producer. `ConnectByName("/dev/aegisrt/track")`, streams point observations (EO/thermal). Kept for the minimal IPC demo. | Optional worker. |
| `supervisor` | Spawns a worker, `waitpid`s, restarts on any exit, logs detection + recovery timing. | Long-lived. |

Perception pipeline (see `demo/run-demo.sh` / `tests/host-run.sh`):
`frame-source -> detector-service -> track-manager`. Startup order:
`track-manager`, then `detector-service`, then `supervisor` (which owns
`frame-source`). Producers retry their connect for up to ~5 s so they tolerate the
services coming up.

## Data model

See `core/observation.h`. Two structs:

- **`observation_t`** — one sensor's view of one candidate at one instant
  (monotonic + source timestamps, position + uncertainty, class probability,
  observation confidence, sensor health/health, model version).
- **`track_t`** — persistent identity across time and sensors (estimated
  position/velocity, track confidence, supporting/conflicting sensor bitmasks,
  degradation state, freshness, update count).

Three values stay separate by design: **observation confidence** (one model, one
frame), **track confidence** (across time + sensors), and **review priority**
(operator urgency).

## Association (Milestone 1)

Nearest-track gating: an observation joins the closest track within
`ASSOC_RADIUS` (0.5 position units); otherwise a new track is created.

## Detection (Milestone 3)

`core/detector.{h,c}` is a real, deterministic thermal-blob person detector —
background statistics, adaptive threshold (`mean + 2σ`), 4-connected components,
and person-likeness filters (area, aspect ratio, solidity). It is a portable
library so it is host-testable (`tests/run-detector-test.sh`), and it is wrapped
by the `detector-service` process so it sits behind a stable IPC interface: the
detector can be swapped for a learned model (e.g. a small YOLO) without touching
the rest of the stack. That replaceability is the architecture point, not the
specific algorithm.

## Grid-search design (Milestone 2)

Implemented in `core/grid-search.{h,c}` as a portable, QNX-free module so it can be
developed and benchmarked on the host, then wired into `track-manager`.

- Model the search area as a grid of cells.
- **Baseline (`search_linear`):** single-point crosshair sweep, top-to-bottom. Returns
  the target's row-major cell index.
- **Grid search (`search_grid`):** weight cells with a Gaussian probability model
  centred on the last-known position (hint) with spread σ; return the target's rank in
  the probability order (cells more probable than the target, +1).
- **Planner (`search_top_cells`):** given a hint, return the top-N most probable
  cells to visit. This is the "where to look next" decision.
- Both `search_linear`/`search_grid` return "cells visited to find the target,"
  so they compare on one metric.

The planner is wired into `track-manager`: when a track has no fresh evidence for
`STALE_NS` (1.0 s), it emits a `[search-plan]` with the top-5 cells to look next,
ranked by the probability model centred on the last-known position. The
`detector-service` sends a heartbeat on empty frames so the planner still runs
while the target is lost.

Host benchmark (`tests/run-grid-benchmark.sh`, 100×100 grid, 5,000 trials, stale hint):

| strategy | avg cells | avg time (50 ms/cell) | worst-case cells |
|---|---|---|---|
| linear sweep | ~5,000 | ~250 s | 10,000 |
| grid (weighted) | ~11 | ~0.6 s | ~46 |

≈440× average speedup (varies ~436–448× per seed — reported honestly, not fixed).
The QNX end-to-end number (full pipeline, named target) comes in Milestone 4.

## Fault model

- **Worker failure:** `frame-source` (or `sensor-replay`) exits (clean or by
  signal). The supervisor detects it via `waitpid`, logs the downtime, and restarts
  it. `track-manager` and `detector-service` are unaffected; the restarted worker
  reconnects and detections resume.
- **Stale evidence:** `track-manager` computes `observation_age = recv - capture` and
  will reject evidence older than the profile's cutoff (Milestone 2/3).
- **Platform reboot:** never, by construction — recovery is at the process level.

## Timing instrumentation

`now_ns()` uses `clock_gettime(CLOCK_MONOTONIC)`. Milestone 1 records capture,
receive, and (in the supervisor) spawn/exit/restart times. Milestone 4 turns these
into the reproducible latency report that fills the abstract's `[XX]` placeholders.
