# YouTube upload — AegisRT hackathon demo

Published publicly 12 Dec 2026 (user-approved) and verified unauthenticated:
https://youtu.be/RJArFtIC6aE

Title, description and tags used for the public <3-minute demo.

## Title
AegisRT — Structured Search and Perception on QNX 8.0 | QNX Hackathon

## Description
AegisRT is a search-and-rescue perception prototype for QNX 8.0. This 2-minute
demo shows the documented evidence and its limits.

Chapters:
0:00 Structured search — probability-weighted grid vs linear sweep (host benchmark)
0:32 Host pipeline — isolated services and supervised recovery
0:59 QNX worker recovery check (QEMU)
1:48 Capability comparison (conceptual, not a measured camera-app benchmark)
2:00 Android field prototype — live green reticles, night scene, upright video

Honest scope: the QNX SDP 8.0 build and QEMU supervisor recovery check are real;
the host pipeline uses synthetic frames and Unix-domain sockets, not QNX runtime
footage. The Android field footage is a separate prototype, labelled ANDROID.
No thermal camera, flight test or end-to-end recovery latency has been measured.

Source: https://github.com/Protocol-X-01/aegisrt
Rules: https://qnx.devpost.com/rules

## Tags
QNX, QNX Everywhere Hackathon, robotics, search and rescue, perception,
real-time systems, microkernel, structured search, computer vision

## Visibility
Public (required for the hackathon entry).
