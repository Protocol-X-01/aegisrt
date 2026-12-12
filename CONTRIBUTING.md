# Contributing

AegisRT is a QNX hackathon submission (QNX Everywhere Global Hackathon). Contributions
are welcome during the build period.

## Ground rules

- Keep the public build within the safety boundary in `SECURITY.md` (operator decision
  support only; no weaponization, fire control, or autonomous engagement).
- Keep the QNX connection real: native IPC, process isolation, priority scheduling,
  supervision. Don't let it become "QNX named in the README."
- No invented numbers: timing and resilience claims must come from the benchmark suite
  on a named QNX target.
- Don't import Rotor-Quantum code (GPL-3.0) into this Apache-2.0 tree.

## Build

```sh
make -C qnx
```

Requires QNX SDP 8.0 with `qcc` in `PATH`.

## Contact

Maintainer: Protocol-X (github.com/Protocol-X-01). Report security issues privately,
not in public issues.
