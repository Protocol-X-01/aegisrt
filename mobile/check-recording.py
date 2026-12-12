#!/usr/bin/env python3
"""Compare a local AegisRT video with its session log, without exporting either."""

import argparse
import json
import math
from pathlib import Path
import subprocess
import sys


def log_summary(path):
    records = headers = ends = 0
    header_at = last_kind = seconds = video_status = None
    with path.open(encoding="utf-8") as rows:
        for line_number, line in enumerate(rows, 1):
            if not line.strip():
                continue
            try:
                row = json.loads(line)
                if not isinstance(row, dict) or not isinstance(row.get("type"), str):
                    raise ValueError()
            except ValueError:
                raise ValueError(f"Invalid session record on line {line_number}.") from None
            records += 1
            last_kind = row["type"]
            if last_kind == "session":
                headers += 1
                header_at = records
            elif last_kind == "end":
                ends += 1
                seconds = row.get("dur_s")
                video_status = row.get("video_status")
    if headers != 1 or ends != 1 or last_kind != "end":
        raise ValueError("A complete session needs one header and one final end record.")
    if type(seconds) not in (int, float) or not math.isfinite(seconds) or seconds < 0:
        raise ValueError("Invalid log duration.")
    if video_status is not None and video_status != "saved":
        raise ValueError("The recorder marked the video incomplete or unrecognized.")
    return seconds, header_at


def video_summary(path):
    probe = subprocess.run(
        ["ffprobe", "-v", "error", "-select_streams", "v:0", "-count_frames",
         "-show_entries", "stream=duration,nb_read_frames", "-of", "json", str(path.resolve())],
        capture_output=True, timeout=180, check=False,
    )
    if probe.returncode or probe.stderr.strip():
        raise ValueError("The video stream could not be read completely.")
    try:
        stream, = json.loads(probe.stdout)["streams"]
        seconds = float(stream["duration"])
        frames = int(stream["nb_read_frames"])
        if not math.isfinite(seconds) or seconds <= 0 or frames <= 0:
            raise ValueError()
    except (KeyError, TypeError, ValueError):
        raise ValueError("Missing video duration or readable frames.") from None
    return seconds, frames


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("video", type=Path)
    parser.add_argument("--log", type=Path, help="Defaults to the same basename with a .jsonl extension.")
    parser.add_argument("--max-gap", type=float, metavar="SECONDS",
                        help="Fail if the absolute duration difference exceeds this value.")
    args = parser.parse_args()
    if args.max_gap is not None and (not math.isfinite(args.max_gap) or args.max_gap < 0):
        parser.error("--max-gap must be a finite, nonnegative number.")
    try:
        log, header_at = log_summary(args.log or args.video.with_suffix(".jsonl"))
        video, frames = video_summary(args.video)
    except (OSError, UnicodeError, ValueError, subprocess.TimeoutExpired) as exc:
        print(f"Recording check failed: {exc}", file=sys.stderr)
        return 2
    gap = abs(log - video)
    print(f"Log {log:.3f} s | Video {video:.3f} s | Difference {gap:.3f} s | Frames {frames}")
    if header_at != 1:
        print(f"Log ordering warning: {header_at - 1} records precede the session header.")
    return int(args.max_gap is not None and gap > args.max_gap)


if __name__ == "__main__":
    sys.exit(main())
