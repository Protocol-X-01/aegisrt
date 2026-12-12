#!/usr/bin/env python3
"""Repair a field .jsonl whose final line was truncated by an abrupt stop.

A session killed mid-write can leave a half-written line. The recorder now
writes and flushes complete lines atomically, but older logs (and files from
other builds) can still be damaged. This tool drops ONLY trailing lines that
are not valid JSON; it never edits a valid record. Use --check first.

Usage:
  python3 repair_log.py --check  SESSION.jsonl     # report, write nothing
  python3 repair_log.py --repair SESSION.jsonl     # truncate trailing junk
"""
import argparse
import json
from pathlib import Path


def analyze(path):
    raw = path.read_bytes()
    lines = raw.split(b"\n")
    good = 0
    bad_from = None
    for i, line in enumerate(lines):
        if not line.strip():
            continue
        try:
            row = json.loads(line)
            if not isinstance(row, dict) or not isinstance(row.get("type"), str):
                raise ValueError("not an event object")
            good += 1
        except (ValueError, UnicodeDecodeError):
            bad_from = i
            break
    # Everything after the first bad line is untrustworthy.
    trailing_bad = len(lines) - 1 - bad_from if bad_from is not None else 0
    return raw, lines, good, bad_from, trailing_bad


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("path", type=Path)
    group = ap.add_mutually_exclusive_group(required=True)
    group.add_argument("--check", action="store_true", help="report only")
    group.add_argument("--repair", action="store_true", help="truncate trailing junk")
    args = ap.parse_args()

    raw, lines, good, bad_from, trailing_bad = analyze(args.path)
    if bad_from is None:
        print(f"OK: {args.path.name}: {good} valid lines, nothing to repair.")
        return

    print(f"DAMAGED: {args.path.name}: {good} valid lines; "
          f"first bad line {bad_from + 1} of {len(lines) - 1}; "
          f"{trailing_bad} trailing line(s) will be dropped.")
    print(f"  bad prefix: {lines[bad_from][:80]!r}")

    if args.check:
        return

    # Keep only complete, valid lines plus a final newline.
    kept = [line for line in lines[:bad_from] if line.strip()]
    args.path.write_bytes(b"\n".join(kept) + b"\n")
    print(f"REPAIRED: {args.path.name}: kept {len(kept)} lines, "
          f"removed {len(raw) - (sum(len(x) + 1 for x in kept))} bytes.")


if __name__ == "__main__":
    main()
