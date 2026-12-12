#!/usr/bin/env python3
"""Compare an outdoor recorder's local MP4 presentation timeline with its capture log."""

import argparse
import json
import math
import subprocess
import tempfile
from fractions import Fraction
from pathlib import Path


class Incomplete(ValueError):
    """The recorder did not finalize this session."""


def numeric(row, field):
    value = row.get(field)
    if type(value) not in (int, float) or not math.isfinite(value) or value < 0:
        raise ValueError(f"Missing or invalid {field}.")
    return value


def read_log(path, stem):
    header = start = end = None
    previous_ms = 0
    with path.open(encoding="utf-8") as rows:
        for number, line in enumerate(rows, 1):
            if not line.strip():
                continue
            try:
                row = json.loads(line)
            except ValueError:
                raise ValueError(
                    f"Invalid JSON on log line {number}. The recorder may have "
                    "been stopped mid-write; run repair_log.py --check on this "
                    "file, then --repair if it confirms a truncated tail."
                ) from None
            if not isinstance(row, dict) or not isinstance(row.get("type"), str):
                raise ValueError(f"Invalid event on log line {number}.")
            kind = row["type"]
            if end is not None:
                raise ValueError("An event follows the end record.")
            if header is None:
                if kind != "session" or row.get("id") != stem:
                    raise ValueError("The first record must identify this session.")
                if row.get("clock") != "elapsedRealtimeNanos":
                    raise ValueError("The session does not declare the expected monotonic clock.")
                if "t" in row and numeric(row, "t") != 0:
                    raise ValueError("The session origin must be zero.")
                header = row
                continue
            if kind == "session":
                raise ValueError("Duplicate session header.")
            event_ms = numeric(row, "t")
            if event_ms < previous_ms:
                raise ValueError("Log timestamps run backwards.")
            previous_ms = event_ms
            if kind == "video_start":
                if start is not None or numeric(row, "start_call_ms") > event_ms:
                    raise ValueError("Invalid or repeated video start.")
                start = row
            elif kind == "end":
                end = row
    if end is None:
        raise Incomplete("No final end record. The video and log cannot be verified as a pair.")
    if end.get("id") != stem:
        raise ValueError("The end record belongs to another session.")
    if end.get("video_status") != "saved":
        raise Incomplete("The recorder did not mark this video saved.")
    if start is None:
        raise ValueError("The video start event is missing.")
    began = numeric(end, "video_start_ms")
    stopped = numeric(end, "video_stop_ms")
    if abs(began - start["t"]) > 1 or abs(stopped - end["t"]) > 1 or stopped <= began:
        raise ValueError("The capture interval is inconsistent with the logged boundaries.")
    if not isinstance(end.get("end_reason"), str) or not end["end_reason"]:
        raise ValueError("Missing recording end reason.")
    if abs(numeric(end, "dur_s") * 1000 - end["t"]) > 51:
        raise ValueError("The rounded session duration disagrees with its final timestamp.")
    summary = {
        "end_reason": end["end_reason"],
        "session_ms": end["t"],
        "start_call_ms": start["start_call_ms"],
        "capture_start_ms": began,
        "capture_stop_ms": stopped,
        "capture_window_ms": stopped - began,
    }
    if "capture_frames" in end:
        count = end["capture_frames"]
        if type(count) is not int or count < 0:
            raise ValueError("Invalid camera callback count.")
        summary["camera_callback_frames"] = count
        if count:
            first_ns = numeric(end, "first_sensor_ns")
            last_ns = numeric(end, "last_sensor_ns")
            if last_ns < first_ns or ((count == 1) != (last_ns == first_ns)):
                raise ValueError("The camera callback count and timestamps disagree.")
            summary["camera_callback_span_ms"] = (last_ns - first_ns) / 1_000_000
    return summary


def video_times(path):
    if not path.is_file():
        raise ValueError("The MP4 is missing.")
    # Compact output lets us decode the full recording without retaining a list of frames.
    options = [
        "ffprobe", "-v", "error", "-protocol_whitelist", "file", "-f", "mov",
        "-select_streams", "v:0", "-show_frames", "-show_streams", "-show_entries",
        "frame=pts,duration,pkt_duration:stream=time_base,duration_ts,nb_frames",
        "-of", "compact=p=1:nk=0", str(path.resolve()),
    ]
    count = 0
    first = last = last_duration = longest = stream = None
    with tempfile.TemporaryFile() as errors:
        with subprocess.Popen(options, stdout=subprocess.PIPE, stderr=errors, text=True) as probe:
            for line in probe.stdout:
                kind, *fields = line.rstrip().split("|")
                values = dict(field.split("=", 1) for field in fields if "=" in field)
                if kind == "stream":
                    stream = values
                if kind != "frame":
                    continue
                if not values.get("pts", "").lstrip("-").isdigit():
                    raise ValueError("A decoded frame has no presentation timestamp.")
                pts = int(values["pts"])
                if last is None:
                    first = pts
                else:
                    step = pts - last
                    if step <= 0:
                        raise ValueError("Decoded presentation timestamps repeat or run backwards.")
                    longest = max(longest or 0, step)
                last = pts
                duration = values.get("duration", values.get("pkt_duration", ""))
                last_duration = int(duration) if duration.isdigit() and int(duration) > 0 else None
                count += 1
            if probe.wait() != 0 or errors.tell():
                raise ValueError("ffprobe reported an error while decoding the MP4.")
    if stream is None or count < 2:
        raise ValueError("Fewer than two decodable video frames with timestamps.")
    expected_count = stream.get("nb_frames", "N/A")
    if expected_count != "N/A" and int(expected_count) != count:
        raise ValueError("The declared and decoded video frame counts differ.")
    tick_ms = Fraction(stream["time_base"]) * 1000
    if tick_ms <= 0:
        raise ValueError("Invalid video time base.")
    if last_duration is not None:
        ticks = last - first + last_duration
        duration_source = "decoded first/last PTS and final frame duration"
    elif stream.get("duration_ts", "").isdigit() and int(stream["duration_ts"]) > 0:
        ticks = int(stream["duration_ts"])
        duration_source = "video stream duration; final frame duration unavailable"
    else:
        raise ValueError("The video does not specify its final frame or stream duration.")
    return {
        "decoded_frames": count,
        "first_frame_pts_ms": float(first * tick_ms),
        "last_frame_pts_ms": float(last * tick_ms),
        "longest_frame_interval_ms": float(longest * tick_ms),
        "encoded_duration_ms": float(ticks * tick_ms),
        "duration_source": duration_source,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("video", type=Path)
    parser.add_argument("--log", type=Path, help="Defaults to the neighboring .jsonl.")
    parser.add_argument("--max-gap-ms", type=float, default=250,
                        help="Maximum absolute difference in durations, in ms (default: 250).")
    args = parser.parse_args()
    if not math.isfinite(args.max_gap_ms) or args.max_gap_ms < 0:
        parser.error("--max-gap-ms must be a finite, nonnegative number.")
    log = args.log or args.video.with_suffix(".jsonl")
    report = {"status": "unverifiable", "max_gap_ms": args.max_gap_ms}
    try:
        if log.stem != args.video.stem or log.suffix != ".jsonl" or args.video.suffix != ".mp4":
            raise ValueError("The MP4 and JSONL must have the same session basename.")
        report.update(read_log(log, args.video.stem))
        report.update(video_times(args.video))
        delta = report["encoded_duration_ms"] - report["capture_window_ms"]
        report["encoded_minus_capture_ms"] = delta
        report["absolute_gap_ms"] = abs(delta)
        report["status"] = "pass" if abs(delta) <= args.max_gap_ms else "fail"
    except Incomplete as exc:
        report.update(status="incomplete", reason=str(exc))
    except (ValueError, KeyError, OSError, ZeroDivisionError) as exc:
        report["reason"] = str(exc)
    report["scope"] = ("Video playback duration versus the monotonic recorder start/stop window. "
                       "Absolute alignment with scene events is unmeasured.")
    print(json.dumps(report, indent=2, allow_nan=False))
    return 0 if report["status"] == "pass" else 1


if __name__ == "__main__":
    raise SystemExit(main())
