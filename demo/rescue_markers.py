"""Render and check this fixed rescue-supply marker diagram. Requires Pillow.

Run python3 rescue_markers.py. No camera, network, or external input is used.
"""
from collections import Counter, deque
from dataclasses import dataclass
from itertools import permutations
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

SIZE = (500, 292)
BACKGROUND = "#233c48"
TEXT = "#e8f0f1"
MUTED = "#a5bdc5"
MINT = "#91e1c3"
CORAL = "#ff986d"
INK = "#142530"


@dataclass(frozen=True)
class Marker:
    kind: str
    bounds: tuple[int, int, int, int]  # inclusive pixel coordinates


# Manually annotated extents for the full still, independent of detection.
EXPECTED = (
    Marker("Life ring", (60, 63, 138, 141)),
    Marker("Life ring", (292, 54, 352, 114)),
    Marker("Supply crate", (243, 190, 348, 250)),
)


def draw_ring(draw, center, radius):
    x, y = center
    outer = (x-radius, y-radius, x+radius, y+radius)
    draw.ellipse(outer, fill="#f4e9d3")
    for start in (22, 112, 202, 292):
        draw.pieslice(outer, start=start, end=start+38, fill=CORAL)
    inner = radius // 2
    draw.ellipse((x-inner, y-inner, x+inner, y+inner), fill=BACKGROUND)


def draw_crate(draw, left, top, width, height, marked):
    x, y = left + width//2, top + height//2
    draw.rounded_rectangle((left, top, left+width, top+height), radius=5, fill="#9bbfc9")
    if marked:
        draw.rectangle((x-13, y-4, x+13, y+4), fill=BACKGROUND)
        draw.rectangle((x-4, y-13, x+4, y+13), fill=BACKGROUND)


def scene(variant):
    img = Image.new("RGB", SIZE, BACKGROUND)
    draw = ImageDraw.Draw(img)
    for x in range(16, SIZE[0], 24):
        for y in range(15, SIZE[1], 24):
            draw.point((x, y), fill="#3a5560")
    if variant in ("full", "distractor"):
        draw_crate(draw, 64, 202, 83, 44, marked=False)
    if variant == "full":
        draw_ring(draw, (99, 102), 39)
        draw_ring(draw, (322, 84), 30)
        draw_crate(draw, 243, 190, 105, 60, marked=True)
    return img


def components(points):
    """Partition a binary mask by four-neighbour connectivity."""
    remaining = set(points)
    while remaining:
        seed = remaining.pop()
        group = {seed}
        queue = deque([seed])
        while queue:
            x, y = queue.popleft()
            for p in ((x+1,y), (x-1,y), (x,y+1), (x,y-1)):
                if p in remaining:
                    remaining.remove(p)
                    group.add(p)
                    queue.append(p)
        yield group


def bounds(points):
    xx, yy = zip(*points)
    return min(xx), min(yy), max(xx), max(yy)


def area(box):
    return (box[2]-box[0]+1) * (box[3]-box[1]+1)


def matches_cross(hole):
    """Check the outline for two continuous arms crossing near the center."""
    l, t, r, b = bounds(hole)
    w, h = r-l+1, b-t+1
    if min(w,h) < 9 or not 0.85 <= w/h <= 1.15:
        return False
    xmid, ymid = (l+r)//2, (t+b)//2
    row = {x for x,y in hole if y == ymid}
    col = {y for x,y in hole if x == xmid}
    top = sum(y == t for _,y in hole)
    side = sum(x == l for x,_ in hole)
    if len(row) != w or len(col) != h or not (0.2 < top/w < 0.45 and 0.2 < side/h < 0.45):
        return False
    # A shape with the same area but a diagonal or irregular outline fails here.
    expected = {(x,y) for x in range(l,r+1) for y in range(t,b+1)
                if abs(x-xmid) <= top//2 or abs(y-ymid) <= side//2}
    return len(hole & expected)/len(hole | expected) >= 0.95


def read_fixture(img):
    foreground = {(x,y) for y in range(img.height) for x in range(img.width)
                  if max(img.getpixel((x,y))) >= 148}
    found = []
    for shape in components(foreground):
        if len(shape) < 80:
            continue
        box = bounds(shape)
        l,t,r,b = box
        background = {(x,y) for x in range(l,r+1) for y in range(t,b+1)} - shape
        holes = [h for h in components(background)
                 if all(l < x < r and t < y < b for x,y in h)]
        if len(holes) != 1:
            continue
        hole = holes[0]
        aspect = (r-l+1)/(b-t+1)
        outer_fill = (len(shape)+len(hole))/area(box)
        hole_fraction = len(hole)/area(box)
        if (0.9 <= aspect <= 1.1 and 0.70 < outer_fill < 0.85
                and 0.14 < hole_fraction < 0.26 and 0.70 < len(hole)/area(bounds(hole)) < 0.85):
            found.append(Marker("Life ring", box))
        elif 1.3 < aspect < 2.4 and outer_fill > 0.94 and matches_cross(hole):
            found.append(Marker("Supply crate", box))
    return sorted(found, key=lambda m: (m.kind, m.bounds[0]))


def iou(a, b):
    overlap = max(0, min(a[2],b[2])-max(a[0],b[0])+1) * max(0,min(a[3],b[3])-max(a[1],b[1])+1)
    return overlap/(area(a)+area(b)-overlap)


def verify(found):
    if Counter(m.kind for m in found) != Counter(m.kind for m in EXPECTED):
        raise ValueError("Per-class count differs from the manual annotations")
    # Exhaustive one-to-one matching is compact and unambiguous for three markers.
    best = max(min(iou(f.bounds, e.bounds) if f.kind == e.kind else 0
                   for f,e in zip(candidate,EXPECTED)) for candidate in permutations(found))
    if best < 0.90:
        raise ValueError("A marker has no distinct same-class match at 0.90 IoU")
    return best


def font(size, bold=False):
    try:
        return ImageFont.truetype("DejaVuSans-Bold.ttf" if bold else "DejaVuSans.ttf", size)
    except OSError:
        return ImageFont.load_default(size=size)


def annotations(img, markers):
    out = img.copy()
    d = ImageDraw.Draw(out)
    ring_number = 0
    for m in markers:
        l,t,r,b = m.bounds
        if m.kind == "Life ring":
            ring_number += 1
            label = f"Life ring {ring_number}"
        else:
            label = m.kind
        # Labels sit outside the measured objects and appear only in the result panel.
        x, y = l, t-26
        ft = font(13, True)
        length = int(d.textlength(label, font=ft))+16
        d.rounded_rectangle((x, y, x+length, y+20), radius=4, fill=MINT)
        d.text((x+8, y+2), label, fill=INK, font=ft)
    return out


def save_figure(still, markers):
    figure = Image.new("RGB", (1112, 532), INK)
    d = ImageDraw.Draw(figure)
    d.text((36,22), "Rescue supply markers", font=font(34,True), fill=TEXT)
    d.text((38,70), "An offline check on a generated still", font=font(17), fill=MUTED)
    result = annotations(still,markers)
    for x, title, panel in [(36,"Generated input",still),(576,"Measured result",result)]:
        d.text((x,117), title, font=font(19,True), fill=TEXT)
        figure.paste(panel,(x,152))
        d.rectangle((x,152,x+499,443), outline="#49616a")
    d.line((36,470,1076,470), fill="#44606b")
    d.text((36,488), "2 life rings   +   1 marked supply crate",font=font(18,True),fill=MINT)
    d.text((576,490), "Blank and unmarked-crate checks each returned zero.",font=font(15),fill=MUTED)
    path = Path(__file__).resolve().with_name("rescue-markers.png")
    figure.save(path, optimize=True)
    return path


if __name__ == "__main__":
    still = scene("full")
    found = read_fixture(still)
    lowest = verify(found)
    for name in ("blank","distractor"):
        if read_fixture(scene(name)):
            raise ValueError(f"Unexpected detection in {name} fixture")
    image = save_figure(still, found)
    print(f"PASS 2 life rings and 1 marked crate; 3 distinct matches; minimum IoU {lowest:.3f}.")
    print(f"PASS blank and unmarked crate each produced 0 detections. Wrote {image.name}.")
