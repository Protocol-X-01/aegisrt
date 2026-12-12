#!/usr/bin/env python3
"""Build the AegisRT <3-minute hackathon demo video from verified evidence.

Sources (all local, all honest):
  - demo/graphics/01-hero.png .. 04-comparison.png  (chapter cards)
  - demo/host-pipeline.txt  (captured host-run.sh output, labelled HOST)
  - demo/field-rec-start.png (Android HUD with live green reticles, labelled ANDROID)

No fabricated data, no voiceover. On-screen captions label the platform
(HOST / ANDROID / QNX BUILD) so nothing is passed off as QNX runtime proof.
Requires ffmpeg. Run: python3 demo/make_demo_video.py
"""
import subprocess
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
OUT = HERE / "aegisrt-demo.mp4"
TMP = HERE / "_video_tmp"
TMP.mkdir(exist_ok=True)

FPS = 30
W, H = 1280, 720


def still(src, seconds, caption, out, zoom=False):
    """Make a still with a bottom caption band (textfile avoids ffmpeg escaping)."""
    cap = TMP / "caption.txt"
    cap.write_text(caption)
    vf = (
        f"scale={W}:{H}:force_original_aspect_ratio=decrease,"
        f"pad={W}:{H}:(ow-iw)/2:(oh-ih)/2,"
        "drawbox=x=0:y=640:w=iw:h=80:color=black@0.78:t=fill,"
        f"drawtext=textfile={cap}:fontfile=/usr/share/fonts/ubuntu/UbuntuMono-R.ttf:"
        "fontsize=20:fontcolor=0xE7F0FA:x=40:y=666"
    )
    if zoom:
        vf += ",zoompan=z='min(zoom+0.0004,1.06)':d=1:s=1280x720"
    cmd = [
        "ffmpeg", "-y", "-v", "error", "-loop", "1", "-i", str(src),
        "-t", str(seconds), "-vf", vf, "-r", str(FPS),
        "-c:v", "libx264", "-pix_fmt", "yuv420p", "-preset", "veryfast",
        str(out),
    ]
    subprocess.run(cmd, check=True)
    return out


def terminal_clip(text_file, seconds, out):
    """Render captured terminal output as a scrolling text panel."""
    vf = (
        "drawbox=x=24:y=24:w=1232:h=672:color=0x0D1726:t=fill,"
        "drawbox=x=24:y=24:w=1232:h=672:color=0x1C2D42:t=3,"
        f"drawtext=textfile={text_file}:fontfile=/usr/share/fonts/ubuntu/UbuntuMono-R.ttf:"
        "fontsize=16:fontcolor=0x81F5B0:x=48:y=56:reload=0"
    )
    cmd = [
        "ffmpeg", "-y", "-v", "error", "-f", "lavfi", "-i",
        f"color=c=0x080E18:s={W}x{H}:r={FPS}", "-t", str(seconds),
        "-vf", vf, "-c:v", "libx264", "-pix_fmt", "yuv420p",
        "-preset", "veryfast", str(out),
    ]
    subprocess.run(cmd, check=True)
    return out


def field_clip(src, seconds, caption, out):
    """Trim a real field recording and add a truthful caption band."""
    cap = TMP / "caption.txt"
    cap.write_text(caption)
    # Newer clips carry a +90 rotation tag that players honour; ffmpeg does not
    # apply it automatically, so reproduce that transform here. Older clips have
    # no tag and are already upright.
    probe = subprocess.run([
        "ffprobe", "-v", "error", "-select_streams", "v:0",
        "-show_entries", "stream_side_data=rotation", "-of", "csv=p=0", str(src),
    ], capture_output=True, text=True).stdout.strip()
    rotate = "transpose=1," if "90" in probe else ""
    vf = (
        rotate +
        f"scale={W}:{H}:force_original_aspect_ratio=decrease,"
        f"pad={W}:{H}:(ow-iw)/2:(oh-ih)/2,"
        "drawbox=x=0:y=640:w=iw:h=80:color=black@0.78:t=fill,"
        f"drawtext=textfile={cap}:fontfile=/usr/share/fonts/ubuntu/UbuntuMono-R.ttf:"
        "fontsize=20:fontcolor=0xE7F0FA:x=40:y=666"
    )
    subprocess.run([
        "ffmpeg", "-y", "-v", "error", "-ss", "3", "-i", str(src),
        "-t", str(seconds), "-vf", vf, "-r", str(FPS),
        "-c:v", "libx264", "-pix_fmt", "yuv420p", "-preset", "veryfast", str(out),
    ], check=True)
    return out


def concat(clips, out):
    lst = TMP / "list.txt"
    lst.write_text("".join(f"file '{c}'\n" for c in clips))
    # Re-encode to a uniform stream so concat demuxer can join them.
    subprocess.run([
        "ffmpeg", "-y", "-v", "error", "-f", "concat", "-safe", "0",
        "-i", str(lst), "-c:v", "libx264", "-pix_fmt", "yuv420p",
        "-r", str(FPS), "-preset", "veryfast", "-movflags", "+faststart", str(out),
    ], check=True)


def main():
    # Label the sources truthfully.
    (TMP / "host.txt").write_text(
        "HOST BUILD / LOGICAL PIPELINE (not QNX runtime)\n"
        "=============================================\n\n"
        + (ROOT / "tests/host-run.sh").read_text()[:1600]
    )

    clips = []
    clips.append(still(HERE / "graphics/01-hero.png", 12,
                       "AegisRT - QNX 8.0 search-and-rescue perception prototype",
                       TMP / "01.mp4"))
    clips.append(still(HERE / "graphics/02-structured-search.png", 16,
                       "HOST BENCHMARK: ~11 cells vs ~5000 for a linear sweep (cells, not seconds)",
                       TMP / "02.mp4"))
    clips.append(terminal_clip(TMP / "host.txt", 14, TMP / "03.mp4"))
    clips.append(still(HERE / "graphics/03-recovery.png", 15,
                       "QNX 8.0 QEMU CHECK: supervisor replaced a sleeping worker; no reboot",
                       TMP / "04.mp4"))
    clips.append(still(HERE / "graphics/04-comparison.png", 15,
                       "Conceptual comparison - see README for measured evidence and limits",
                       TMP / "05.mp4"))

    # Real Android field footage from the connected phone (now archived on the
    # large data partition). Captions label ANDROID, never QNX runtime proof.
    archive = Path("/mnt/ProtocolData/AegisRT-recordings/files")
    field_shots = [
        ("aegisrt-20261207-150512-3405988779668076981.mp4", 12,
         "ANDROID FIELD: tree / sky sweep - small-target search in clutter"),
        ("aegisrt-20261207-150415-7013063098437677324.mp4", 10,
         "ANDROID FIELD: park scene - multi-object tracking"),
        ("aegisrt-20261207-204822-1709961667998531260.mp4", 10,
         "ANDROID FIELD: night scene - low-light tracking"),
        ("aegisrt-20261212-162046-7086379620118231511.mp4", 8,
         "ANDROID FIELD: 564/564 hits, 23 tracks, birdgate + ego-motion"),
        # Post-fix upright footage from the big data partition (not committed).
        ("/mnt/ProtocolData/AegisRT-recordings/new/"
         "aegisrt-20261212-195252-6477949039333031549.mp4", 12,
         "ANDROID FIELD (post-fix): upright night car park, 24 tracks"),
    ]
    for i, (name, secs, cap) in enumerate(field_shots, start=6):
        # HUD still uses 10.mp4; skip that index when the new clip is present.
        idx = 11 if len(field_shots) > 4 and i == 10 else i
        src = Path(name) if Path(name).is_absolute() else archive / name
        if src.exists():
            clips.append(field_clip(src, secs, cap, TMP / f"{idx:02d}.mp4"))

    field = HERE / "field-hud-clean.png"
    if field.exists():
        clips.append(still(field, 8,
                           "ANDROID HUD: green reticles + NNAPI delegate + 5/5 quantum search (separate build)",
                           TMP / "10.mp4"))

    concat(clips, OUT)
    print(f"wrote {OUT} ({OUT.stat().st_size / 1e6:.1f} MB)")


if __name__ == "__main__":
    main()
