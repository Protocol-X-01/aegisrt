# AegisRT — submission draft (not submitted)

## Title
AegisRT: Structured Search and Perception on QNX

## Category
Robotics & Medical

## One-line description
A perception and search prototype for search-and-rescue, with structured search
planning and supervised services for QNX 8.0.

## Problem and approach
An operator searching a large area must deal with uncertain detections, lost
targets and failing components. AegisRT explores a modular perception pipeline:
a synthetic thermal-frame source, a hot-blob detector, a persistent track manager,
and a supervisor. When evidence becomes stale, a probability-weighted grid
suggests where to search next. The Android field prototype adds a multi-object
green-reticle view and recording; it is separate from the QNX demo.

## What works and what was measured
- The QNX SDP 8.0 toolchain builds the service executables for x86_64 QEMU
  (`qnx/Makefile`). The repository's QNX run and tutorial describe the target,
  toolchain and startup steps.
- In a QNX 8.0 QEMU check, a supervisor replaced a deliberately terminated
  sleeping worker without rebooting the guest (`docs/qnx-supervisor-check.txt`).
  This is not an end-to-end recovery-latency measurement.
- The host pipeline uses synthetic thermal frames and Unix-domain sockets. A
  host fault-injection run showed the worker restart and tracking services remain
  running. The heat-like data is generated, not physical thermal-camera footage.
- In a 100×100 synthetic host benchmark with a nearby position hint, the
  weighted grid examined about 11 cells on average against about 5,000 for a
  linear sweep. Results depend on hint quality and sampling; this counts cells,
  not elapsed time. Sensor dwell in the report is an assumption.
- A separate QNX Video Capture adapter and perception step compile with QNX.
  Host tests use fake buffers and simulated frames; no camera, thermal sensor or
  aircraft has been validated with this adapter.

## QNX connection
The `qnx/Makefile` builds for QNX SDP 8.0 using `qcc -Vgcc_ntox86_64`.
Services communicate over Unix-domain sockets, and the QNX guest supervision
test demonstrates process recovery. `hackathon/camera-qnx.c` calls the QNX
Video Capture API for an already-configured capture context. The board-specific
initialization and a real sensor binding are not yet complete. QNX process
isolation is an architectural motivation, not a claim of safety certification.

## Limits and next steps
No real thermal-camera capture, QNX camera/aircraft flight, real-world bird
recall, safety certification, guaranteed deadline compliance, or comparative
camera-app superiority has been demonstrated. Finish the sensor-specific capture
setup, validate with real labelled frames, and measure timing on the target.

## Required links
- Public source repository: `https://github.com/Protocol-X-01/aegisrt` (public since 12 Dec 2026)
- Demonstration video: https://youtu.be/RJArFtIC6aE (2:12, public on YouTube since 12 Dec 2026; also `demo/aegisrt-demo.mp4` in repo)
- Optional codelab URL: `docs/qnx-qemu-boot.md` after repository publication

Source: [QNX Global Hackathon official rules](https://qnx.devpost.com/rules),
checked 12 December 2026. Entry materials must be in English. This is a draft;
no Devpost submission has been made.
