# AegisRT

**A search-and-rescue perception prototype for QNX OS 8.0.** The public
demonstration is about a rescue coordinator reviewing a possible sighting.
Early warning inspired the project. Civil protection and incident review by
UK and US public agencies are potential secondary uses.

## Visual overview

These graphics are generated deterministically by
[`demo/make_graphics.py`](demo/make_graphics.py) (Pillow only). They summarise
the architecture and the evidence linked below; the comparison is conceptual,
not a measured camera-app benchmark.

| | |
|---|---|
| ![AegisRT hero — search smarter, track continuously, fail safely](demo/graphics/01-hero.png) | ![Structured search: linear sweep vs weighted grid](demo/graphics/02-structured-search.png) |
| ![Supervisor recovery timeline](demo/graphics/03-recovery.png) | ![Capability comparison: more than a camera app](demo/graphics/04-comparison.png) |

## Field-log driven fixes

Reviewing the archived field recordings exposed two real defects, now fixed:

- **Crash-safe session logs.** A buffered writer could leave a half-written
  JSON line when the app was killed, breaking MP4/log pairing. Complete lines
  are now written and flushed immediately; `mobile/recorder/repair_log.py`
  drops only a damaged trailing tail (`--check` first) and older damaged logs
  can be recovered.
- **Adaptive track association.** The fixed 0.15 association radius respawned
  fast small targets with a new id every frame. The gate now scales with each
  track's measured velocity (capped at 0.45). Replaying archived bird-hunt
  logs raised frame-to-frame identity continuity from 89.8% to 95.6% (tree/sky)
  and 94.7% to 97.2% (field run).

Reproduce with `python3 mobile/recorder/test_repair_log.py` and
`python3 tests/track-association-replay.py SESSION.jsonl`.

A further field run (4 recordings, 19:12–19:54 on 12 Dec) confirmed both fixes
on-device: every clip saved with the upright +90 rotation tag, 100% hit rates
(249/249, 1061/1061, 238/238, 547/547), and the adaptive gate improved identity
continuity by 5–13 points per clip (e.g. 84.4% to 94.0% and 80.6% to 91.1%).
The activity is now locked to portrait so the camera picture no longer flips
when the phone moves; the HUD still renders its landscape-style view.

## Current hackathon evidence

| Check | What was observed | Where to reproduce it |
| --- | --- | --- |
| Multiple rescue supplies in one scene | The host demo recognizes two separate life-ring markers and one marked supply crate in a generated still. It ignores the unmarked crate. Blank and distractor-only scenes produce zero detections. | Run `python3 demo/rescue_markers.py` with Pillow. [Example image](demo/rescue-markers.png) |
| QNX worker recovery | The existing supervisor survived the loss of a sleeping test worker and started a distinct replacement on QNX 8.0.0 x86_64 in QEMU. | On the disposable guest, run `sh tests/supervisor-smoke.sh /path/to/supervisor` with the compiled supervisor. [Guest result](docs/qnx-supervisor-check.txt) |
| Android recording integrity | The recorder pairs each MP4 and JSONL file, records the end reason, and reports an incomplete video if finalization fails. | Run `python3 mobile/check-recording.py session.mp4` on a recording and its log with FFmpeg's ffprobe installed. |

The December 3 engineering log records a QNX guest run of the perception
pipeline using Unix-domain sockets. The December 4 recovery check used a
sleeping worker. The multi-object example uses a fixed synthetic image on the
host. Accuracy on aerial or CCTV footage and end-to-end review latency are open
measurements. [QNX engineering log](docs/hardware_backends.md#qnx-transport-unix-domain-sockets-not-neutrino-messages)

For the rescue workflow, the proposed operator view pairs a timestamped wide
frame with a magnified still chosen by the reviewer. A useful rehearsal would
measure time from receipt to first review and record missed supplies and false
alerts. Count separate instances of the same kind of supply.

## The differentiator: structured search, not linear scan

A single-point crosshair that starts at the top of a search area and sweeps down, one
row at a time, must in the worst case traverse the whole area before it finds a moving
target — time-to-find scales with the full area. AegisRT instead **structures the
search space**: it partitions the area and candidate set into a probability-weighted
grid and applies non-linear search (priority coverage, candidate pruning,
meet-in-the-middle association), recalculating as evidence changes. The benchmark below counts the cells examined.

A host benchmark of the portable core (`tests/run-grid-benchmark.sh`; 100×100 grid,
5,000 trials with a nearby last-known-position hint) found the target in **about
11 cells on average vs. about 5,000 for a linear sweep** in one run. The ratio
varies with the random sample and quality of the hint. The measured quantity is
cells examined; the 50 ms per-cell dwell printed by the benchmark is an assumption,
not measured elapsed time. End-to-end elapsed time remains to be measured.

This grid-based, quantum-inspired search technique is the same principle that motivated
our high-performance search engine [Rotor-Quantum](https://github.com/Protocol-X-01/Rotor-Quantum)
(Shor's, Grover's, Simon's, Deutsch-Jozsa, BSGS, Pollard's kangaroo, SFAB stride).
AegisRT **applies the idea; it does not import that engine** — Rotor-Quantum is
GPL-3.0 and far more powerful/sensitive than a perception stack needs, so it stays out
of this Apache-2.0 build.

## Why QNX is fundamental

The AI model is not the primary innovation. The value is the real-time, isolated,
supervised systems architecture surrounding perception. QNX is visibly necessary:

- **Microkernel process isolation** — each service (sensor, inference, tracking,
  supervision) is its own process; a crash is contained.
- **Interprocess communication** — the verified QNX guest build passes framed
  observations over Unix-domain sockets.
- **Scheduling** — QNX supports priority-based scheduling. The effect on
  operator review latency remains to be measured.
- **Process supervision** — a QNX QEMU test restarted a sleeping worker without
  rebooting the platform; production recovery timing remains unmeasured.
- **Security controls and graceful degradation** — intended future work, not
  validated least-privilege policies or a demonstrated multi-sensor failover.

## Repository layout

```
aegisrt/
├── LICENSE, README.md, SECURITY.md, CONTRIBUTING.md
├── core/
│   ├── observation.h      # shared observation + track + frame schemas
│   ├── track-manager.c    # long-lived service: association + grid search planner
│   ├── detector-service.c # perception service: frames -> detections -> track
│   ├── frame-source.c     # producer: synthetic thermal frames (the worker)
│   ├── sensor-replay.c    # Milestone 1 producer (point observations)
│   ├── supervisor.c       # spawns + restarts the worker, logs timing
│   ├── grid-search.h/.c   # portable search core: linear vs. weighted grid + planner
│   └── detector.h/.c      # portable thermal-blob person detector
├── qnx/
│   └── Makefile           # qcc build, -Vgcc_ntox86_64 target
├── demo/
│   └── run-demo.sh        # full-pipeline fault-injection demo (on QNX)
├── tests/
│   ├── host-stub/         # host Neutrino IPC stub (Unix-socket message passing)
│   ├── host-run.sh        # build + run the full pipeline on the host
│   ├── grid-benchmark.c   # host benchmark of the search core
│   ├── run-grid-benchmark.sh
│   ├── detector-test.c    # host test of the thermal-blob detector
│   └── run-detector-test.sh
└── docs/
    ├── architecture.md    # services, data model, detection, grid-search, fault model
    ├── qnx-qemu-boot.md   # codelab: build & run a QNX 8.0 target in QEMU
    ├── benchmark-report.md# reproducible host results + methodology
    └── video-script.md    # the <3-min submission video, shot by shot
```

## Build and run (QNX)

- **QNX version:** QNX SDP 8.0 (QNX Everywhere, non-commercial).
- **Target:** QEMU (x86_64, `x86pc` machine) or Raspberry Pi 5 with a suitable BSP.
- **Toolchain:** QNX `qcc`, target `gcc_ntox86_64` (the x86_64 default; verify with `qcc -V`).

Full build-&-run codelab (QNX SDP install, `mkqnximage` image, QEMU boot with KVM,
SSH in, cross-compile and run AegisRT): **[docs/qnx-qemu-boot.md](docs/qnx-qemu-boot.md)**.

```sh
make -C qnx            # builds bin/{track-manager,detector-service,frame-source,sensor-replay,supervisor}
# on the target:
./demo/run-demo.sh     # runs the pipeline, injects a worker fault, shows recovery
```

## Host verification (no QNX needed)

The whole pipeline runs on a Linux host against a Neutrino IPC stub
(`tests/host-stub/`, real message passing over Unix sockets), for host-side logic checks:

```sh
./tests/host-run.sh            # frame-source -> detector-service -> track-manager
./tests/run-grid-benchmark.sh  # search-core benchmark (the differentiator)
./tests/run-detector-test.sh   # thermal-blob detector on synthetic frames
```

`host-run.sh` demonstrates: a real thermal detection crosses IPC into a persistent
track; when the target is lost the track-manager's grid planner prints where to look
next; the worker is killed and the supervisor restarts it; the services never stop;
**zero platform reboots**.

## Milestone proof

`run-demo.sh` (QNX) / `host-run.sh` (host) demonstrate the full loop: detection →
tracking → grid search planning → worker fault → supervised recovery, with no
platform reboot.

## License

Apache-2.0. See [LICENSE](LICENSE).
