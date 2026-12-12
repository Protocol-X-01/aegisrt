# AegisRT — Submission Video Script (< 3 min)

Working draft for a video showing the project **running on QNX** (QEMU is fine).
Confirm the event's current video requirements before submission. Four acts,
~45 s each; narration is a voiceover. Label host and phone footage separately
from QNX footage and show only claims supported by the footage or test records.

> **Status:** the QNX SDK is installed and a worker-recovery check was recorded
> in `docs/qnx-supervisor-check.txt`. Submission footage is not yet confirmed.
> Host footage (`tests/host-run.sh`) can support a labelled dry run.

---

## Act 1 — Normal operation (0:00–0:45)

**On screen:** QNX console. `track-manager` and `detector-service` come up; the
`frame-source` streams synthetic thermal frames; detections roll into a persistent
track.

**VO:**
> "AegisRT is a perception prototype for QNX 8.0. Synthetic thermal frames pass
> through Unix-domain sockets to a detector service and track manager."

**Beat:** show the `[track] id=1 … conf=1.00` lines scrolling.

## Act 2 — Target lost: search smarter (0:45–1:30)

**On screen:** the target disappears (occlusion). The track goes stale. The
`track-manager` prints a `[search-plan]` — the top-5 cells to look next.

**VO:**
> "When the target is lost, a naive crosshair sweeps the whole area — top to bottom —
> and in the worst case takes the entire area to find it. AegisRT structures the
> search space into a probability-weighted grid and looks where the target is most
> likely to be. In one synthetic host benchmark with a useful location hint, the
> grid examined roughly four hundred times fewer cells. This is not a measured
> real-world speedup."

**Beat:** flash the benchmark table (linear ~5,000 cells vs. grid ~11).

## Act 3 — Fault: fail safely, recover without reboot (1:30–2:15)

**On screen:** the `frame-source` (the sensor worker) is killed. The supervisor
detects it, logs the downtime, restarts it. Detections resume. The services never
stopped.

**VO:**
> "Here we inject a worker failure. The supervisor restarts the worker without a
> platform reboot. The recorded QNX check used a sleeping test worker; it did not
> measure end-to-end recovery latency."

**Beat:** show the supervisor log: `killed by signal 15 … restart #0`, then
detections resuming.

## Act 4 — Why QNX, and what it means (2:15–3:00)

**On screen:** a one-slide summary: the five isolated processes, the QNX technologies
exercised (process isolation, native IPC, priority scheduling, supervision, security
policies), and the measured results.

**VO:**
> "QNX provides a foundation for isolated services and supervision. This prototype
> demonstrates worker recovery in QNX and explores structured search. Physical
> sensors, timing guarantees and real-flight performance need further validation."

**End card:** AegisRT — QNX 8.0 · repo link · "Built for the QNX Everywhere
Hackathon."

---

## Production notes

- **Length:** keep it under 3:00. Cut Act 4 VO if running long.
- **Footage:** record the QNX console with a screen capture; add the dashboard overlay
  in the edit. The host run (`tests/host-run.sh`) produces the same log lines for a
  dry run.
- **Honesty:** only show numbers from `docs/benchmark-report.md`. The QNX end-to-end
  numbers must be measured on the target before they appear on screen.
- **Music:** light, neutral; duck under the VO.
