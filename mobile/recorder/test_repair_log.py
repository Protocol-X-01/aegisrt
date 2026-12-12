#!/usr/bin/env python3
"""Regression tests for repair_log.py: only trailing partial lines are dropped."""
import json
import subprocess
import sys
import tempfile
from pathlib import Path

import repair_log

TOOL = Path(__file__).with_name("repair_log.py")


def write(path, lines):
    path.write_bytes(b"\n".join(lines) + b"\n" if lines else b"")


def run(args):
    return subprocess.run([sys.executable, str(TOOL)] + args,
                          capture_output=True, text=True)


def main():
    with tempfile.TemporaryDirectory() as td:
        p = Path(td) / "session.jsonl"

        # 1. Clean log is untouched.
        good = [b'{"type":"session","id":"x","t":0}',
                b'{"type":"det","t":10,"x":0.5}',
                b'{"type":"end","id":"x","t":20}']
        write(p, good)
        assert run(["--check", str(p)]).returncode == 0
        assert repair_log.analyze(p)[2] == 3

        # 2. Truncated last line is dropped; valid records survive byte-exact.
        write(p, good + [b'{"type":"det","t":30,"x":0.6,"conf":0.5'])
        raw, lines, n, bad_from, trailing = repair_log.analyze(p)
        assert n == 3 and bad_from == 3, (n, bad_from)
        assert run(["--repair", str(p)]).returncode == 0
        assert p.read_bytes() == b"\n".join(good) + b"\n"
        assert [json.loads(l) for l in p.read_text().splitlines()] == [
            json.loads(g.decode()) for g in good]

        # 3. A bad line in the middle invalidates everything after it.
        write(p, [good[0], b'{"type":"det","t":', good[2]])
        _, lines, n, bad_from, trailing = repair_log.analyze(p)
        assert n == 1 and bad_from == 1 and trailing == 2, (n, bad_from, trailing)

        # 4. Empty file is clean, not an error.
        write(p, [])
        assert repair_log.analyze(p)[2] == 0

    print("repair_log: ALL PASS")


if __name__ == "__main__":
    main()
