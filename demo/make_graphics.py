#!/usr/bin/env python3
"""Generate AegisRT demo graphics: a cohesive 'mission console' visual set.

Deterministic (fixed seed) so the images are reproducible. Requires Pillow.
Run: python3 demo/make_graphics.py
Outputs into demo/graphics/.
"""
import math
import random
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

OUT = Path(__file__).resolve().parent / "graphics"
OUT.mkdir(parents=True, exist_ok=True)

# ---- palette --------------------------------------------------------------
BG = (8, 14, 24)          # deep navy
BG2 = (13, 23, 38)        # raised panel
GRID = (28, 45, 66)       # faint grid
CYAN = (64, 224, 208)     # primary accent
MINT = (129, 245, 176)    # tracker green
AMBER = (255, 183, 77)    # target / warning
RED = (255, 107, 107)     # failure
TEXT = (231, 240, 250)    # primary text
DIM = (139, 160, 184)     # secondary text
WHITE = (255, 255, 255)

FB = "/usr/share/fonts/ubuntu/Ubuntu-B.ttf"
FR = "/usr/share/fonts/ubuntu/Ubuntu-R.ttf"
FM = "/usr/share/fonts/ubuntu/UbuntuMono-R.ttf"
FMB = "/usr/share/fonts/ubuntu/UbuntuMono-B.ttf"


def font(path, size):
    return ImageFont.truetype(path, size)


def text(d, xy, s, f, fill=TEXT, anchor=None, spacing=6):
    d.multiline_text(xy, s, font=f, fill=fill, anchor=anchor, spacing=spacing)


def panel(d, box, fill=BG2, outline=GRID, width=2, radius=14):
    d.rounded_rectangle(box, radius=radius, fill=fill, outline=outline, width=width)


def grid_bg(d, w, h, step=40):
    for x in range(0, w, step):
        d.line([(x, 0), (x, h)], fill=GRID, width=1)
    for y in range(0, h, step):
        d.line([(0, y), (w, y)], fill=GRID, width=1)


def header(d, w, title, sub):
    d.rectangle([0, 0, w, 6], fill=CYAN)
    text(d, (40, 28), "A E G I S R T", font(FB, 30), fill=CYAN)
    text(d, (40, 70), title, font(FB, 44), fill=TEXT)
    text(d, (42, 126), sub, font(FR, 22), fill=DIM)


def footer(d, w, h, label="QNX 8.0  /  SEARCH-AND-RESCUE PERCEPTION PROTOTYPE"):
    d.line([(40, h - 46), (w - 40, h - 46)], fill=GRID, width=2)
    text(d, (40, h - 36), label, font(FM, 16), fill=DIM)
    text(d, (w - 40, h - 36), "01", font(FMB, 16), fill=CYAN, anchor="ra")


# ---- 1. hero banner -------------------------------------------------------
def hero():
    w, h = 1920, 1080
    im = Image.new("RGB", (w, h), BG)
    d = ImageDraw.Draw(im)
    grid_bg(d, w, h)
    # vignette-ish top glow band
    for i in range(6):
        d.rectangle([0, i * 2, w, i * 2 + 2], fill=(8 + i * 2, 20 + i * 4, 34 + i * 6))
    d.rectangle([0, 0, w, 8], fill=CYAN)

    text(d, (80, 90), "A E G I S R T", font(FB, 46), fill=CYAN)
    text(d, (80, 168), "Search smarter.", font(FB, 104), fill=TEXT)
    text(d, (80, 292), "Track continuously.", font(FB, 104), fill=MINT)
    text(d, (80, 416), "Fail safely.", font(FB, 104), fill=AMBER)

    text(d, (84, 566),
         "A structured-search perception stack for QNX 8.0", font(FR, 34), fill=DIM)

    # feature chips
    chips = [
        ("STRUCTURED SEARCH", "~435x fewer cells"),
        ("FAULT RECOVERY", "no platform reboot"),
        ("ISOLATED SERVICES", "QNX microkernel"),
    ]
    x = 80
    for label, val in chips:
        cw = 470
        panel(d, (x, 670, x + cw, 790), radius=16)
        text(d, (x + 24, 694), label, font(FMB, 20), fill=CYAN)
        text(d, (x + 24, 732), val, font(FB, 32), fill=TEXT)
        x += cw + 28

    # right-side radar visual
    cx, cy, R = 1470, 560, 360
    for r in (R, int(R * 0.66), int(R * 0.33)):
        d.ellipse([cx - r, cy - r, cx + r, cy + r], outline=GRID, width=2)
    d.line([(cx - R, cy), (cx + R, cy)], fill=GRID, width=2)
    d.line([(cx, cy - R), (cx, cy + R)], fill=GRID, width=2)
    # sweep
    sweep = math.radians(-55)
    d.line([(cx, cy), (cx + R * math.cos(sweep), cy + R * math.sin(sweep))], fill=CYAN, width=3)
    # scanned cells (structured)
    rnd = random.Random(7)
    for _ in range(70):
        ang = rnd.uniform(0, 2 * math.pi)
        rr = rnd.uniform(30, R)
        px, py = cx + rr * math.cos(ang), cy + rr * math.sin(ang)
        d.ellipse([px - 3, py - 3, px + 3, py + 3], fill=(*CYAN, 90) if False else tuple(int(c * 0.5) for c in CYAN))
    # target + trackers
    tx, ty = cx + 150, cy - 120
    d.ellipse([tx - 22, ty - 22, tx + 22, ty + 22], outline=AMBER, width=4)
    d.ellipse([tx - 6, ty - 6, tx + 6, ty + 6], fill=AMBER)
    for dx, dy in ((-60, 30), (90, 80), (-30, -90)):
        gx, gy = tx + dx, ty + dy
        d.rectangle([gx - 12, gy - 12, gx + 12, gy + 12], outline=MINT, width=3)
        d.line([(gx - 20, gy), (gx - 14, gy)], fill=MINT, width=2)
        d.line([(gx + 14, gy), (gx + 20, gy)], fill=MINT, width=2)

    text(d, (80, h - 70), "Built for the QNX Everywhere Hackathon  /  2026", font(FM, 20), fill=DIM)
    im.save(OUT / "01-hero.png")
    print("01-hero.png")


# ---- 2. structured search -------------------------------------------------
def structured_search():
    w, h = 1920, 1080
    im = Image.new("RGB", (w, h), BG)
    d = ImageDraw.Draw(im)
    grid_bg(d, w, h)
    header(d, w, "Structured search, not a linear scan",
           "When a target is lost, where do you look next?")

    # left: linear sweep
    lx, ly, cw, ch = 80, 230, 700, 700
    panel(d, (lx, ly, lx + cw, ly + ch))
    text(d, (lx + 24, ly + 22), "LINEAR SWEEP", font(FMB, 24), fill=RED)
    text(d, (lx + 24, ly + 58), "top-to-bottom, every cell", font(FR, 20), fill=DIM)
    cols, rows = 20, 16
    cw2, ch2 = 620 / cols, 560 / rows
    for r in range(rows):
        for c in range(cols):
            x0 = lx + 40 + c * cw2
            y0 = ly + 110 + r * ch2
            col = (45, 60, 82) if r < 11 else (28, 42, 60)
            if r == 14 and c == 13:
                col = AMBER
            d.rectangle([x0, y0, x0 + cw2 - 3, y0 + ch2 - 3], fill=col)
    text(d, (lx + 40, ly + ch - 34), "~5,000 cells examined in the worst case", font(FR, 20), fill=RED)

    # right: weighted grid
    rx, ry = 840, 230
    panel(d, (rx, ry, rx + cw, ry + ch))
    text(d, (rx + 24, ry + 22), "WEIGHTED GRID", font(FMB, 24), fill=MINT)
    text(d, (rx + 24, ry + 58), "priority coverage recalculated with evidence", font(FR, 20), fill=DIM)
    rnd = random.Random(3)
    heat = [[rnd.random() for _ in range(cols)] for _ in range(rows)]
    # concentrate probability near target
    for r in range(rows):
        for c in range(cols):
            d2 = (r - 12) ** 2 + (c - 14) ** 2
            heat[r][c] += 2.2 * math.exp(-d2 / 18)
    mx = max(max(row) for row in heat)
    for r in range(rows):
        for c in range(cols):
            x0 = rx + 40 + c * cw2
            y0 = ry + 110 + r * ch2
            v = heat[r][c] / mx
            col = (int(20 + 30 * v), int(40 + 170 * v), int(60 + 120 * v))
            d.rectangle([x0, y0, x0 + cw2 - 3, y0 + ch2 - 3], fill=col)
    # top candidate cells highlighted
    ranked = sorted(((heat[r][c], r, c) for r in range(rows) for c in range(cols)), reverse=True)[:6]
    for i, (_, r, c) in enumerate(ranked):
        x0 = rx + 40 + c * cw2
        y0 = ry + 110 + r * ch2
        d.rectangle([x0, y0, x0 + cw2 - 3, y0 + ch2 - 3], outline=CYAN, width=3)
        if i < 3:
            text(d, (x0 + 4, y0 + 2), str(i + 1), font(FMB, 14), fill=WHITE)
    text(d, (rx + 40, ry + ch - 34), "~11 cells on average (synthetic host benchmark)", font(FR, 20), fill=MINT)

    text(d, (80, 970), "Ratio varies with hint quality. This counts cells examined, not elapsed time.",
         font(FM, 18), fill=DIM)
    im.save(OUT / "02-structured-search.png")
    print("02-structured-search.png")


# ---- 3. supervisor recovery ----------------------------------------------
def recovery():
    w, h = 1920, 1080
    im = Image.new("RGB", (w, h), BG)
    d = ImageDraw.Draw(im)
    grid_bg(d, w, h)
    header(d, w, "Fail safely, recover without reboot",
           "Supervisor / worker pattern on QNX 8.0 (QEMU check)")

    panel(d, (80, 300, 1840, 860))
    text(d, (120, 330), "The long-lived track-manager and detector-service never stop.",
         font(FB, 28), fill=TEXT)
    text(d, (120, 375), "Process isolation contains the failure; the platform is not rebooted.",
         font(FR, 22), fill=DIM)

    # timeline
    ty = 640
    d.line([(140, ty), (1780, ty)], fill=GRID, width=4)

    events = [
        (250, "worker up", MINT, "frame-source\nstreaming", True),
        (620, "fault injected", RED, "worker killed\nby signal 15", False),
        (900, "supervisor", CYAN, "detects exit\nlogs downtime", True),
        (1200, "restart #0", MINT, "new worker\nconnected", False),
        (1550, "tracking", MINT, "detections\nresume", True),
    ]
    for x, label, col, detail, up in events:
        d.ellipse([x - 14, ty - 14, x + 14, ty + 14], fill=BG2, outline=col, width=5)
        ly = 470 if up else 700
        d.line([(x, ty - 16 if up else ty + 16), (x, ly + (60 if up else 0))], fill=col, width=2)
        text(d, (x, ly), label, font(FMB, 24), fill=col, anchor="mm")
        text(d, (x, ly + 36), detail, font(FR, 18), fill=DIM, anchor="mm")

    panel(d, (120, 890, 1840, 1000), fill=BG2)
    text(d, (150, 916),
         "Verified: a sleeping test worker was replaced on QNX 8.0 x86_64 in QEMU. "
         "End-to-end recovery latency is not yet measured.", font(FM, 20), fill=AMBER)
    im.save(OUT / "03-recovery.png")
    print("03-recovery.png")


# ---- 4. differentiator / comparison --------------------------------------
def comparison():
    w, h = 1920, 1080
    im = Image.new("RGB", (w, h), BG)
    d = ImageDraw.Draw(im)
    grid_bg(d, w, h)
    header(d, w, "More than a camera app",
           "A safety-critical perception architecture around the lens")

    rows = [
        ("Search strategy", "Linear / manual sweep", "Probability-weighted grid", MINT),
        ("Target handling", "Single crosshair", "Multi-target green reticles", MINT),
        ("Failure behaviour", "App restarts / crashes", "Supervised service recovery", MINT),
        ("Runtime", "General-purpose OS", "QNX microkernel, isolated services", MINT),
        ("Sensing", "Visible light only", "Colour / night / thermal paths", CYAN),
        ("Field autonomy", "Record and review", "Ego-motion compensation for flight", CYAN),
    ]
    x0, y0 = 80, 220
    col1, col2, col3 = 250, 800, 1520
    panel(d, (x0, y0, 1840, 980))
    # header row
    text(d, (x0 + 30, y0 + 24), "CAPABILITY", font(FMB, 22), fill=DIM)
    text(d, (x0 + col1, y0 + 24), "NORMAL CAMERA", font(FMB, 22), fill=DIM)
    text(d, (x0 + col2, y0 + 24), "AEGISRT", font(FMB, 22), fill=CYAN)
    d.line([(x0 + 30, y0 + 70), (1840 - 30, y0 + 70)], fill=GRID, width=2)
    ry = y0 + 96
    for name, normal, aeg, col in rows:
        text(d, (x0 + 30, ry), name, font(FB, 26), fill=TEXT)
        text(d, (x0 + col1, ry + 2), normal, font(FR, 23), fill=DIM)
        text(d, (x0 + col2, ry + 2), aeg, font(FB, 23), fill=col)
        # check mark
        d.line([(x0 + col3, ry + 16), (x0 + col3 + 12, ry + 28), (x0 + col3 + 34, ry)], fill=MINT, width=4)
        ry += 110
    text(d, (80, 1010), "Android field prototype is a separate, green-reticle build; QNX runtime proof is documented separately.",
         font(FM, 18), fill=DIM)
    im.save(OUT / "04-comparison.png")
    print("04-comparison.png")


if __name__ == "__main__":
    hero()
    structured_search()
    recovery()
    comparison()
    print("graphics written to", OUT)
