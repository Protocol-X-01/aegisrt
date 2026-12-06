import sys, json
import numpy as np
from scipy import ndimage

W, H = 640, 480
N = W * H
THRESH = 4.0          # weak evidence; persistence does the rejecting
MINPX, MAXPX = 1, 80
ALPHA = 0.05
GATE = 0.06           # tight gate on PREDICTED position
RETIRE = 30
CONFIRM_HITS = 6      # track-before-detect: must persist to be confirmed

bg = None
prev = None
tracks = []
next_id = 1
out = []
idx = 0
struct = np.ones((3, 3), int)


def align(cur, ref):
    F = np.fft.rfft2(ref); G = np.fft.rfft2(cur)
    R = F * np.conj(G); R /= (np.abs(R) + 1e-9)
    corr = np.fft.irfft2(R, s=ref.shape)
    py, px = np.unravel_index(np.argmax(corr), corr.shape)
    if py > H // 2: py -= H
    if px > W // 2: px -= W
    return np.roll(cur, (py, px), axis=(0, 1))


while True:
    buf = sys.stdin.buffer.read(N)
    if len(buf) < N: break
    cur = np.frombuffer(buf, np.uint8).astype(np.float32).reshape(H, W)
    idx += 1
    if prev is not None: cur = align(cur, prev)
    prev = cur
    if bg is None:
        bg = cur.copy(); continue
    diff = np.abs(cur - bg)
    mask = diff > THRESH
    bg = np.where(mask, bg, (1 - ALPHA) * bg + ALPHA * cur)
    lab, n = ndimage.label(mask, structure=struct)
    sizes = np.bincount(lab.ravel())
    ids = [i for i in range(1, n + 1) if MINPX <= sizes[i] <= MAXPX]
    blobs = []
    if ids:
        for i, (cy, cx) in zip(ids, ndimage.center_of_mass(mask, lab, ids)):
            blobs.append((cx / W, cy / H, int(sizes[i])))
    # predict + associate (alpha-beta velocity)
    for t in tracks:
        t['px'] = t['x'] + t['vx']; t['py'] = t['y'] + t['vy']; t['live'] = False
    orig = len(tracks); matched = [False] * orig
    for (x, y, a) in blobs:
        best, bd = -1, GATE
        for j in range(orig):
            if matched[j]: continue
            d = ((tracks[j]['px'] - x) ** 2 + (tracks[j]['py'] - y) ** 2) ** 0.5
            if d < bd: bd, best = d, j
        if best >= 0:
            t = tracks[best]
            nx, ny = t['px'], t['py']
            t['vx'] = 0.5 * t['vx'] + 0.5 * (x - nx)
            t['vy'] = 0.5 * t['vy'] + 0.5 * (y - ny)
            t['x'], t['y'] = x, y
            t['hits'] += 1; t['last'] = idx; t['live'] = True; t['area'] = a
            matched[best] = True
        elif len(tracks) < 40:
            tracks.append(dict(id=next_id, x=x, y=y, vx=0.0, vy=0.0, hits=1,
                               last=idx, live=True, area=a))
            next_id += 1
    tracks = [t for t in tracks if idx - t['last'] <= RETIRE]
    confirmed = [t for t in tracks if t['hits'] >= CONFIRM_HITS and t['live']]
    for t in confirmed:
        out.append(dict(frame=idx, id=t['id'], x=round(t['x'], 4), y=round(t['y'], 4),
                        hits=t['hits'], area=t['area']))
    if idx % 120 == 0:
        cs = [(t['id'], round(t['x'], 3), round(t['y'], 3), t['hits']) for t in confirmed]
        print(idx, 'confirmed', cs[:6])
json.dump(out, open('/tmp/opencode/spider-tbd.json', 'w'))
print('frames', idx, 'confirmed-samples', len(out))
