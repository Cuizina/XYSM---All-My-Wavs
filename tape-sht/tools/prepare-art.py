#!/usr/bin/env python3
"""Turns the finished design (tools/design.png) into the layers the plug-in moves.

    panel.png   the whole face with ring lights off, no slider handle, and only the
                still lighting left on the reels and knob caps
    rings.png   the four ring areas fully lit (Warm, Color, Rust, Wobble side by side)
    caps.png    the rust and scratches of each knob cap, unrolled (angle x radius)
    reels.png   the spokes and tape of each reel, unrolled (angle x radius)
    slider.png  the Aggression handle, cut out

A turning part is drawn as (still lighting) x (turning texture), so the shine stays
where the lamp is while the rust and spokes move. Needs numpy, scipy, opencv.
"""
import os
import cv2
import numpy as np
from scipy.ndimage import gaussian_filter, gaussian_filter1d, map_coordinates

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "Resources")

design = cv2.imread(os.path.join(HERE, "design.png")).astype(np.float32)
H, W = design.shape[:2]
YY, XX = np.mgrid[0:H, 0:W].astype(np.float32)
panel = design.copy()

# Keep these in step with Source/Layout.h.
RINGS = [(235.4, 297.7, 84.2), (234.6, 575.8, 85.7), (1442.6, 297.3, 84.2), (1443.4, 574.3, 85.2)]
CAPS = [(229.5, 295.0), (230.0, 575.5), (1450.0, 295.5), (1450.5, 575.5)]
CAP_R, CAP_ANGLES = 59, 720
REELS = [(629.0, 409.4), (1046.0, 409.4)]
REEL_R, REEL_ANGLES, REEL_TOP = 196, 1440, 279
RING_CROP = 240


def smooth(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0, 1)
    return t * t * (3 - 2 * t)


def write(name, img):
    cv2.imwrite(os.path.join(OUT, name), np.clip(img + 0.5, 0, 255).astype(np.uint8),
                [cv2.IMWRITE_PNG_COMPRESSION, 9])


def unroll(img, cx, cy, radius, angles):
    th = np.arange(angles) * 2 * np.pi / angles
    r = np.arange(radius + 2)
    R, T = np.meshgrid(r, th, indexing="ij")
    y, x = cy + R * np.sin(T), cx + R * np.cos(T)
    return np.stack([map_coordinates(img[..., c], [y, x], order=1, mode="nearest") for c in range(3)], -1), y, x


def roll_up(polar, cx, cy, radius):
    """Polar image back to panel pixels. Returns values and the disc's soft edge."""
    r = np.hypot(XX - cx, YY - cy)
    a = (np.arctan2(YY - cy, XX - cx) % (2 * np.pi)) * polar.shape[1] / (2 * np.pi)
    padded = np.concatenate([polar, polar[:, :1]], 1)
    m = r < radius + 1
    out = np.zeros((H, W, 3), np.float32)
    for c in range(3):
        out[m, c] = map_coordinates(padded[..., c], [r[m], a[m]], order=1, mode="nearest")
    return out, np.clip(radius - r, 0, 1)


def angular_blur(p, valid, sigma):
    n = gaussian_filter1d(p * valid[..., None], sigma, axis=1, mode="wrap")
    d = gaussian_filter1d(valid, sigma, axis=1, mode="wrap")
    return n / np.maximum(d, 1e-4)[..., None]


# ---- Aggression slider ------------------------------------------------------
# Cut the handle out, then rebuild the slot under it from clean pieces of itself.
hx, hy = 703, 857.5
box = (676, 817, 731, 900)
crop = design[box[1]:box[3], box[0]:box[2]]
yy, xx = np.mgrid[box[1]:box[3], box[0]:box[2]].astype(np.float32)
qx, qy = np.abs(xx - hx) - (22 - 11), np.abs(yy - hy) - (37 - 11)
sd = np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - 11
write("slider.png", np.dstack([crop, 255 * np.clip(0.5 - sd, 0, 1)]))

# One tick-to-tick stretch of slot, repeated to the left. Ten even marks, 38.9 apart.
pitch = 38.93
slot = design[812:884].copy()
rows = np.arange(72, dtype=np.float32)
for x in range(655, 736):
    sx = x + np.ceil((745.0 - x) / pitch) * pitch
    slot[:, x] = cv2.remap(design[812:884], np.full((72, 1), sx, np.float32), rows[:, None], cv2.INTER_LINEAR)[:, 0]
plain = design[812:884, 540:612]                      # bare metal left of the slot
slot[:, 604:655] = plain[:, 20:71]
end = design[840:876, 1024:1045][:, ::-1]             # rounded slot end, mirrored
slot[28:64, 655 - end.shape[1]:655] = end
blend = np.ones((72, W), np.float32)
blend[:, :604] = 0
blend[:, 736:] = 0
blend = gaussian_filter1d(blend, 3, axis=1)[..., None] * smooth(0, 6, np.arange(72))[:, None, None]
panel[812:884] += blend * (slot - panel[812:884])
# The handle's shadow below the slot: bare metal again.
x0, x1 = 660, 746
w = smooth(x0, x0 + 12, np.arange(x0, x1)) * (1 - smooth(x1 - 12, x1, np.arange(x0, x1)))
v = smooth(876, 884, np.arange(876, 912)) * (1 - smooth(904, 912, np.arange(876, 912)))
clean = design[876:912, x0 - 110:x1 - 110]
panel[876:912, x0:x1] += (v[:, None] * w[None])[..., None] * (clean - panel[876:912, x0:x1])

# The word sits a touch lower so the handle never covers it.
word, drop = design[883:917, 764:926].copy(), 7
fade = smooth(764, 772, np.arange(764, 926)) * (1 - smooth(918, 926, np.arange(764, 926)))
bare = design[883:883 + drop, 944:944 + 162]
panel[883:883 + drop, 764:926] += fade[None, :, None] * (bare - panel[883:883 + drop, 764:926])
panel[883 + drop:917 + drop, 764:926] += fade[None, :, None] * (word - panel[883 + drop:917 + drop, 764:926])

# ---- Rings ------------------------------------------------------------------
strip = np.zeros((RING_CROP, RING_CROP * 4, 3), np.float32)
for i, (cx, cy, r0) in enumerate(RINGS):
    ox, oy = int(cx) - RING_CROP // 2, int(cy) - RING_CROP // 2
    strip[:, i * RING_CROP:(i + 1) * RING_CROP] = design[oy:oy + RING_CROP, ox:ox + RING_CROP]
    r = np.hypot(XX - cx, YY - cy)
    lo, hi = panel.min(2), panel.max(2)
    sat = hi - lo
    # Colour cast -> neutral, and lit segments down to dull glass.
    zone = smooth(66, 72, r) * (1 - smooth(108, 122, r))
    # leave the knob cap (it is not quite concentric) alone
    cap = np.hypot(XX - CAPS[i][0], YY - CAPS[i][1])
    zone *= smooth(63, 67, cap)
    off = lo * 0.9 + 0.1 * hi
    seg = smooth(r0 - 5.5, r0 - 4, r) * (1 - smooth(r0 + 4, r0 + 5.5, r))
    off = off * (1 - seg) + seg * (20 + 0.16 * hi)
    grey = off[..., None] * np.array([0.98, 1.0, 1.0], np.float32)
    panel += zone[..., None] * (grey - panel)
write("rings.png", strip)

# ---- Knob caps --------------------------------------------------------------
caps = []
for cx, cy in CAPS:
    # paint out the orange pointer; the plug-in draws its own
    mask = np.zeros((H, W), np.uint8)
    cv2.rectangle(mask, (int(cx) - 5, int(cy) - 60), (int(cx) + 6, int(cy) - 22), 255, -1)
    x0, y0 = int(cx) - 80, int(cy) - 80
    local = cv2.inpaint(panel[y0:y0 + 160, x0:x0 + 160].astype(np.uint8), mask[y0:y0 + 160, x0:x0 + 160], 5, cv2.INPAINT_TELEA)
    clean = panel.copy()
    clean[y0:y0 + 160, x0:x0 + 160] = local
    p, _, _ = unroll(clean, cx, cy, CAP_R, CAP_ANGLES)
    light = angular_blur(p, np.ones(p.shape[:2], np.float32), 22)
    tex = np.clip(p / np.maximum(light, 4), 0, 1.99)
    # the very middle is a point: no texture there
    tex = 1 + (tex - 1) * smooth(2, 8, np.arange(p.shape[0]))[:, None, None]
    caps.append(tex * 128)
    still, edge = roll_up(light, cx, cy, CAP_R)
    panel = clean + edge[..., None] * (still - clean)
write("caps.png", np.concatenate(caps, 0))

# ---- Reels ------------------------------------------------------------------
reels = []
third = REEL_ANGLES // 3
for i, (cx, cy) in enumerate(REELS):
    p, y, x = unroll(design, cx, cy, REEL_R, REEL_ANGLES)
    valid = (y > REEL_TOP + 3).astype(np.float32)
    light = angular_blur(p, valid, REEL_ANGLES * 28 / 360)
    detail = p / np.maximum(light, 5)
    # The top of each reel is hidden by the window. The reel repeats every third
    # of a turn, so fill the hidden part from the visible copies.
    fill = np.zeros_like(p)
    weight = np.zeros(p.shape[:2], np.float32)
    for k in (1, 2):
        v = np.roll(valid, k * third, 1)
        fill += np.roll(detail, k * third, 1) * v[..., None]
        weight += v
    fill /= np.maximum(weight, 1)[..., None]
    soft = gaussian_filter1d(valid, 12, axis=1, mode="wrap")
    soft = np.clip(soft * 2 - 1, 0, 1)[..., None]
    detail = fill * (1 - soft) + detail * soft
    grey = detail.mean(2, keepdims=True)
    tex = np.clip(grey[..., 0], 0, 1.99)      # brightness only: the lamp gives the colour
    reels.append(tex * 128)
    still, edge = roll_up(light, cx, cy, REEL_R)
    edge *= np.clip((YY - REEL_TOP) / 3, 0, 1)
    panel += edge[..., None] * (still - panel)
write("reels.png", np.concatenate(reels, 0))
write("panel.png", panel)
