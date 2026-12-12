# AegisRT — Benchmark Report (host results)

Reproducible measurements for the AegisRT perception & search stack. **Scope and
honesty:** the measurements below were produced on the **host** (Linux, portable C
cores and Unix-domain-socket transport). QNX SDP 8.0 is installed, and a separate
QNX QEMU sleeping-worker recovery check is documented in `qnx-supervisor-check.txt`.
End-to-end QNX timing and production recovery latency have not been measured.

Reproduce with:

```sh
./tests/run-grid-benchmark.sh    # search-core benchmark
./tests/run-detector-test.sh     # detector correctness
./tests/host-run.sh              # full pipeline, fault injection
```

---

## 1. Search core: linear sweep vs. probability-weighted grid

**What it measures.** The differentiator. A single-point crosshair that sweeps the
search area top-to-bottom must, in the worst case, traverse the whole area before it
finds a moving target — time-to-find scales with the full area. AegisRT instead
structures the search space into a probability-weighted grid and visits cells in
ranked order. Both strategies are scored on one metric: **cells visited to find the
target.**

**Method.** `tests/grid-benchmark.c`. 100×100 grid (10,000 cells), 5,000 trials, a
stale last-known-position hint (the target has moved a little since the hint — the
realistic SAR case), 50 ms per-cell dwell (sensor dwell + processing). The hint is
a Gaussian centred on the last-known position with σ = 0.08.

**Example result:** varies with the random sample and hint quality.

| strategy | avg cells | avg time (50 ms/cell) | worst-case cells |
|---|---|---|---|
| linear sweep | ~5,000 | ~250 s | 10,000 |
| grid (weighted) | ~11 | ~0.6 s | ~46 |

The ratio compares cell counts in this synthetic distribution, not real-world or
measured wall-clock speed. The 50 ms dwell is an assumption. The planner
(`search_top_cells`) is what `track-manager` uses for stale-track search hints.

---

## 2. Detector: thermal-blob person detection

**What it measures.** That a *real* detector is in the loop (not a stubbed
"portable detector"). `core/detector.c` is a deterministic thermal algorithm:
background statistics → adaptive threshold (`mean + 2σ`) → 4-connected components →
person-likeness filters (area, aspect ratio, solidity) → confidence from contrast +
area.

**Method.** `tests/detector-test.c`, fixed seed, 64×64 synthetic thermal frames.

| case | expected | observed |
|---|---|---|
| single hot blob at (40,20) | 1 detection near (40,20), conf > 0.5 | 1 detection, centroid (40.0, 20.0), conf 1.00 |
| empty scene (bg + noise) | 0 detections | 0 |
| two blobs | 2 detections | 2 |

The detector is wrapped by the `detector-service` process, so it sits behind a
stable IPC interface and can be swapped for a learned model without touching the
rest of the stack.

---

## 3. Full pipeline + fault tolerance (host)

**What it measures.** That the system works end-to-end and fails safely.

**Method.** `tests/host-run.sh` runs `frame-source -> detector-service ->
track-manager` over the Neutrino IPC stub, then injects a fault.

Observed behaviour:
- Detections cross IPC into a persistent track (confidence 1.00, thermal sensor).
- When the frame-source loses the target, the track goes stale and the
  `track-manager` emits a `[search-plan]` with the top-5 cells to look next.
- The worker (`frame-source`) is killed (SIGTERM); the supervisor detects it via
  `waitpid`, logs the downtime, and restarts it; detections resume.
- `track-manager` and `detector-service` never stop. **Platform reboots: 0.**

---

## 4. Pending: QNX 8.0 end-to-end

The following remain to be measured on a named QNX target (QEMU or hardware;
see `docs/qnx-qemu-boot.md`):

- IPC latency (capture → receive → track update), p50/p95.
- Detection latency (frame → detection) on the target.
- Time-to-find end-to-end (grid vs. linear) on the target.
- Fault-recovery time (worker kill → detections resume) on the target.

These fill the abstract's `[XX]` / `[N]` placeholders with evidence.
