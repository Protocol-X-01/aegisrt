#!/usr/bin/env python3
"""Replay archived field tracks to compare fixed vs adaptive association.

Uses the per-frame track positions saved in a field .jsonl as the observed
blobs. For each policy, runs the same nearest-with-prediction association and
reports how many frame-to-frame matches survive (identity continuity). Higher
matched fraction means fewer id churn / respawns.

Usage: python3 tests/track-association-replay.py ARCHIVE.jsonl
"""
import json
import math
import sys
from pathlib import Path


class Tr:
    __slots__ = ("x", "y", "vx", "vy", "id")

    def __init__(self, x, y, tid):
        self.x, self.y, self.vx, self.vy, self.id = x, y, 0.0, 0.0, tid


def association_frames(frames, adaptive, cap=32):
    tracks, nxt, matched_total, possible = [], 0, 0, 0
    for blobs in frames:
        n = len(tracks)
        used = [False] * n
        for x, y in blobs:
            best, bestscore = -1, float("inf")
            for i in range(n):
                if used[i]:
                    continue
                tr = tracks[i]
                d = math.hypot(tr.x + tr.vx - x, tr.y + tr.vy - y)
                radius = min(0.45, 0.15 + 2.0 * math.hypot(tr.vx, tr.vy)) if adaptive else 0.15
                score = d / radius
                if d < radius and score < bestscore:
                    bestscore, best = score, i
            if best >= 0:
                tr = tracks[best]
                tr.vx = 0.7 * tr.vx + 0.3 * (x - tr.x)
                tr.vy = 0.7 * tr.vy + 0.3 * (y - tr.y)
                tr.x, tr.y = x, y
                used[best] = True
                matched_total += 1
            elif len(tracks) < cap:
                tracks.append(Tr(x, y, nxt)); nxt += 1
            possible += 1
    return matched_total, possible, nxt


def main():
    path = Path(sys.argv[1])
    frames = []
    for line in path.read_text(errors="ignore").splitlines():
        try:
            row = json.loads(line)
        except ValueError:
            continue
        if row.get("type") == "det" and row.get("tracks"):
            frames.append([(t["x"], t["y"]) for t in row["tracks"]])
    if not frames:
        print("no det frames"); return
    print(f"{path.name}: {len(frames)} frames, "
          f"avg {sum(len(f) for f in frames)/len(frames):.1f} blobs/frame")
    for adaptive in (False, True):
        m, p, ids = association_frames(frames, adaptive)
        label = "adaptive" if adaptive else "fixed 0.15"
        print(f"  {label:11s}: matched {m}/{p} ({100*m/p:.1f}%), "
              f"ids spawned {ids}")


if __name__ == "__main__":
    main()
