#!/usr/bin/env python3
"""Turns the finished design (tools/design.png) into the layers the plug-in moves.

    panel.png   the whole face with ring lights off, no slider handle, and only the
                still lighting left on the reels and knob caps
    rings.png   the four ring areas fully lit (Warm, Color, Rust, Wobble side by side)
    caps.png    the rust and scratches of each knob cap, unrolled (angle x radius)
    window.jpg  the tape machine at twice the size, with only light where the reels go
    shine.jpg   the still glints on the reels, same size as window.jpg
    reels.jpg   the turning reels, one above the other, at twice the size
    metal.png   how shiny each point of reels.jpg is
    rollers.jpg the marks that turn on the six rollers
    title.png   where the title's paint is, so the knobs can colour it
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
REEL_R, REEL_TOP = 196, 279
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
word, drop = design[883:917, 764:926].copy(), 4
fade = smooth(764, 772, np.arange(764, 926)) * (1 - smooth(918, 926, np.arange(764, 926)))
bare = design[883:883 + drop, 944:944 + 162]
panel[883:883 + drop, 764:926] += fade[None, :, None] * (bare - panel[883:883 + drop, 764:926])
panel[883 + drop:917 + drop, 764:926] += fade[None, :, None] * (word - panel[883 + drop:917 + drop, 764:926])

# ---- Title, a little smaller and lower, to leave room for the presets above ---
title = cv2.imread(os.path.join(HERE, "title-2x.png")).astype(np.float32)
tx0, ty0, tx1, ty1 = 452, 34, 1212, 240
TITLE_SCALE, TITLE_X, TITLE_Y = 0.80, 832.0, 167.0        # size, and where its middle goes
old = design[ty0:ty1, tx0:tx1]
spread = old.max(2) - old.min(2)
paint = ((old.mean(2) > 62) & (spread < 26)).astype(np.uint8)
count, labels, stats, _ = cv2.connectedComponentsWithStats(paint)
paint = np.isin(labels, [i for i in range(1, count) if stats[i, cv2.CC_STAT_AREA] > 900]).astype(np.uint8)
cover_up = cv2.dilate(paint, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (13, 13)))
bare = cv2.inpaint(old.astype(np.uint8), cover_up, 5, cv2.INPAINT_TELEA).astype(np.float32)
# Brushed grain for the painted-out strokes.
brush = np.random.default_rng(5).normal(size=(ty1 - ty0, tx1 - tx0)).astype(np.float32)
brush = gaussian_filter1d(gaussian_filter1d(brush, 9, axis=1), 0.6, axis=0)
bare += (brush / brush.std() * 2.2 * cv2.GaussianBlur(cover_up.astype(np.float32), (0, 0), 2))[..., None]
panel[ty0:ty1, tx0:tx1] = bare
strokes = cv2.resize(cv2.dilate(paint, np.ones((5, 5), np.uint8)), None, fx=2, fy=2, interpolation=cv2.INTER_NEAREST).astype(np.float32)
ink = smooth(55, 105, title.mean(2)) * cv2.GaussianBlur(strokes, (0, 0), 1.5)
k = TITLE_SCALE / 2
place = np.float32([[k, 0, TITLE_X - k * title.shape[1] / 2], [0, k, TITLE_Y - k * title.shape[0] / 2]])
small = lambda img: cv2.warpAffine(cv2.GaussianBlur(img, (0, 0), 0.7), place, (W, H), flags=cv2.INTER_LINEAR)
ink, colour = small(ink)[..., None], small(title)
panel += ink * (np.maximum(colour, 96) - panel)
write("title.png", 255 * ink[76:252, 512:1152, 0])         # where the paint is, for colouring it

# ---- Corner screws ----------------------------------------------------------
# The picture is cropped to the bare metal, so the screws move in from the edge.
for (sx, sy), (nx, ny) in {(88, 54): (99, 64), (1592, 55): (1583, 64), (87, 910): (99, 898), (1596, 911): (1583, 898)}.items():
    inward = 48 if sx < W / 2 else -48
    near = lambda x, y: (1 - smooth(17, 23, np.hypot(XX - x, YY - y)))[..., None]
    screw = np.roll(design, (ny - sy, nx - sx), (0, 1))
    metal = np.roll(design, -inward, axis=1)
    panel += near(sx, sy) * (metal - panel)
    panel += near(nx, ny) * (screw - panel)

# ---- ALL MY WAVS mark, 20% bigger, growing up and to the left ----------------
logo = cv2.imread(os.path.join(HERE, "logo-2x.png")).astype(np.float32)
lx0, ly0, lx1, ly1 = 1436, 846, 1604, 892
wipe = smooth(1440, 1450, XX) * (1 - smooth(1592, 1600, XX)) * smooth(850, 855, YY) * (1 - smooth(884, 889, YY))
# Cover the old one with the cleanest stretch of metal on the same height.
tidiest = min(range(170, 330, 3), key=lambda s: design[846:892, 1436 - s:1604 - s].max())
panel += wipe[..., None] * (np.roll(design, tidiest, axis=1) - panel)
bigger = 1.2 / 2                       # logo-2x pixels to panel pixels
ax, ay = 1590.0, 872.0                 # stays put while it grows: right edge, under the middle
LOGO_UP = 9                            # then up a little, clear of the corner screw
to_panel = np.float32([[bigger, 0, ax + 1.2 * (lx0 - ax)], [0, bigger, ay + 1.2 * (ly0 - ay) - LOGO_UP]])
ink = smooth(44, 78, logo.mean(2))
ink = cv2.warpAffine(ink, to_panel, (W, H), flags=cv2.INTER_AREA)
paint = cv2.warpAffine(logo, to_panel, (W, H), flags=cv2.INTER_LINEAR)
# Darkness underneath, soft and wide plus a tight drop shadow, and brighter letters.
halo = np.clip(1.5 * cv2.GaussianBlur(cv2.dilate(ink, np.ones((5, 5))), (0, 0), 5.5), 0, 1)
panel *= 1 - 0.62 * halo[..., None]
shadow = np.roll(cv2.GaussianBlur(ink, (0, 0), 1.3), (3, 2), (0, 1))
panel *= 1 - 0.85 * shadow[..., None]
panel += ink[..., None] * (np.clip(np.maximum(paint, 92) * 1.55, 0, 215) - panel)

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

# ---- Tape machine -----------------------------------------------------------
# The window comes sharpened from enlarge.py. The reels in the design are motion
# blurred, so they are drawn again here, crisp, in the same rusty metal.
WX, WY = 388, 240
window = cv2.imread(os.path.join(HERE, "window-2x.png")).astype(np.float32)
rng = np.random.default_rng(1978)


def jpg(name, img):
    cv2.imwrite(os.path.join(OUT, name), np.clip(img + 0.5, 0, 255).astype(np.uint8),
                [cv2.IMWRITE_JPEG_QUALITY, 93, cv2.IMWRITE_JPEG_SAMPLING_FACTOR, cv2.IMWRITE_JPEG_SAMPLING_FACTOR_444])


def clouds(n, first, octaves):
    """Soft random blotches, roughly 0..1."""
    out, amp, total = np.zeros((n, n), np.float32), 1.0, 0.0
    for o in range(octaves):
        g = rng.random((first * 2 ** o + 3,) * 2).astype(np.float32)
        out += amp * cv2.resize(g, (n, n), interpolation=cv2.INTER_CUBIC)
        total += amp
        amp *= 0.55
    out /= total
    return (out - out.min()) / (out.max() - out.min())


def draw_reel(pack_radius, start):
    """One reel at 4x: colour (128 = as lit) and shininess. Distances in panel pixels."""
    S = 4
    n = 2 * REEL_R * S
    yy, xx = (np.mgrid[0:n, 0:n].astype(np.float32) + 0.5) / S - REEL_R
    r, th = np.hypot(xx, yy), np.arctan2(yy, xx)

    # Three openings between three flared spokes, corners rounded.
    spoke = np.zeros((n, n), bool)
    for k in range(3):
        a = start + k * 2 * np.pi / 3
        along, across = xx * np.cos(a) + yy * np.sin(a), np.abs(-xx * np.sin(a) + yy * np.cos(a))
        half = 15 + 13 * smooth(100, 162, r) + 10 * (1 - smooth(60, 86, r))
        spoke |= (along > 0) & (across < half)
    hole = ((r > 65) & (r < 157) & ~spoke).astype(np.uint8)
    disc = cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (20 * S + 1,) * 2)
    hole = cv2.morphologyEx(hole, cv2.MORPH_OPEN, disc)
    into = cv2.distanceTransform(hole, cv2.DIST_L2, 5) / S          # depth inside an opening
    away = cv2.distanceTransform(1 - hole, cv2.DIST_L2, 5) / S      # distance across the metal

    # Metal: brushed in circles, blotchy, scratched.
    line = gaussian_filter1d(rng.normal(size=REEL_R * S + 8), 1.0).astype(np.float32)
    line /= line.std()
    fine = np.interp(r * S, np.arange(line.size), line).astype(np.float32)
    dirt, spots, tiny = clouds(n, 5, 6), clouds(n, 9, 7), clouds(n, 60, 3)
    metal = 160 + 7 * fine + 46 * (dirt - 0.5)
    scratch = np.zeros((n, n), np.uint8)
    for _ in range(46):
        x, y = rng.integers(0, n, 2)
        a, l = rng.uniform(0, 2 * np.pi), rng.uniform(20, 170)
        cv2.line(scratch, (int(x), int(y)), (int(x + l * np.cos(a)), int(y + l * np.sin(a))), int(rng.integers(60, 200)), 1, cv2.LINE_AA)
    metal += scratch * 0.28
    # Steps in the flange and hub.
    for radius, width, amount in ((161, 1.0, -52), (163, 0.8, 34), (189.5, 1.0, -46), (191.3, 0.9, 40), (62, 1.0, 40), (59.8, 1.3, -70),
                                  (43, 1.1, -64), (44.8, 0.8, 40), (24, 1.3, -80), (26, 0.9, 46)):
        metal += amount * np.exp(-((r - radius) / width) ** 2)
    metal *= 1 - 0.22 * ((r < 43) & (r > 24))
    metal += 52 * np.exp(-((away - 1.0) / 0.8) ** 2) * (away > 0)          # worn bright edges of the openings
    colour = metal[..., None] * np.array([0.97, 1.0, 1.01], np.float32)
    shiny = np.full((n, n), 0.85, np.float32) + 0.05 * fine

    # Rust, eating in from the edges.
    near_edge = np.exp(-away / 7) * (r > 63) + np.exp(-(REEL_R - r) / 6) + 0.6 * np.exp(-((r - 60) / 5) ** 2)
    rust = smooth(0.66, 0.78, spots + 0.13 * near_edge + 0.10 * (tiny - 0.5))[..., None]
    rusty = (np.array([34, 74, 142], np.float32) * (0.55 + 0.9 * tiny[..., None]))
    colour += 0.85 * rust * (rusty - colour)
    shiny *= 1 - 0.85 * rust[..., 0]

    # Screws.
    for k in range(3):
        for radius, size, turn in ((34, 4.6, 0.5), (79, 3.6, 0.0)):
            a = start + (k + turn) * 2 * np.pi / 3
            dx, dy = xx - radius * np.cos(a), yy - radius * np.sin(a)
            d, tilt = np.hypot(dx, dy), a * 2.3 + k
            head = np.clip((size - d) * S * 0.5 + 0.5, 0, 1)[..., None]
            slot = np.exp(-((dx * np.sin(tilt) - dy * np.cos(tilt)) / 0.75) ** 2)
            tone = 200 - 26 * (d / size) ** 4 - 165 * slot
            colour *= (1 - 0.6 * np.exp(-np.maximum(d - size, 0) / 1.6))[..., None]
            colour += head * (tone[..., None] - colour)

    # Spindle: a splined post in the middle.
    post = 13 + 2.6 * np.tanh(4 * np.cos(3 * (th - start)))
    d = r - post
    colour *= (1 - 0.75 * np.exp(-np.maximum(d, 0) / 2.2))[..., None]
    inside = np.clip(0.5 - d * S * 0.5, 0, 1)[..., None]
    tone = 190 + 9 * fine + 50 * np.exp(-((d + 1.3) / 0.8) ** 2) - 120 * np.exp(-((r - 6.5) / 0.9) ** 2) - 60 * (r < 3)
    colour += inside * (tone[..., None] - colour)

    # Through the openings: wound tape, and the back plate past its edge.
    wind = gaussian_filter1d(rng.normal(size=REEL_R * S * 2 + 8), 1.4)
    bands = gaussian_filter1d(rng.normal(size=REEL_R * S * 2 + 8), 16)
    wind = np.interp(r * S * 2, np.arange(wind.size), wind / wind.std() * 0.13 + bands / bands.std() * 0.16)
    tape = np.array([56, 70, 98], np.float32) * (1.0 + wind + 0.25 * (dirt - 0.5))[..., None]
    back = np.array([44, 46, 46], np.float32) * (0.8 + 0.5 * dirt[..., None])
    over = np.clip((r - pack_radius) * S * 0.4 + 0.5, 0, 1)
    under = back * (1 - 0.7 * np.exp(-np.maximum(r - pack_radius, 0) / 5))[..., None]
    behind = tape + over[..., None] * (under - tape)
    behind += 40 * np.exp(-((r - pack_radius + 0.9) / 0.6) ** 2)[..., None]      # the pack's lit edge
    behind *= (1 - 0.72 * np.exp(-into / 4.5))[..., None]                        # shadow of the metal
    h = cv2.GaussianBlur(hole.astype(np.float32), (0, 0), 1.0)
    colour += h[..., None] * (behind - colour)
    shiny += h * (0.34 * (1 - over) * (1 + 1.5 * wind) * (1 - np.exp(-into / 6)) - shiny)

    size = 2 * REEL_R * 2
    return (cv2.resize(colour.astype(np.float32), (size, size), interpolation=cv2.INTER_AREA),
            255 * cv2.resize(np.clip(shiny, 0, 1).astype(np.float32), (size, size), interpolation=cv2.INTER_AREA))


PACKS = (147, 122)      # how much tape is on each reel
drawn = [draw_reel(PACKS[0], 1.1), draw_reel(PACKS[1], 0.35)]
jpg("reels.jpg", np.concatenate([d[0] for d in drawn], 0))
write("metal.png", np.concatenate([d[1] for d in drawn], 0))

# The tape. The stretches in the design don't join up, so paint them out and
# thread the machine properly: off the left of the supply reel, under the tension
# roller, over the guide, under the first big roller, up over the two heads behind
# the cover, under the second big roller, over the guide, under the tension roller,
# and up onto the right of the take-up reel. +1 passes over a roller, -1 under it.
ROUTE = [(*REELS[0], PACKS[0], -1), (539.0, 662.0, 21.0, -1), (616.5, 655.0, 26.0, 1), (696.5, 715.0, 38.5, -1),
         (790.0, 668.0, 12.0, 1), (887.0, 668.0, 12.0, 1), (981.0, 715.0, 40.5, -1), (1059.5, 657.0, 26.0, 1), (1138.5, 662.0, 20.0, -1), (*REELS[1], PACKS[1], -1)]
HEAD_COVER = [(713, 600), (713, 667), (788, 687), (838, 689), (893, 687), (962, 668), (962, 600)]
OLD_TAPE = [((624, 634), (718, 674), 15), ((961, 674), (1052, 634), 15),
            ((528, 684), (664, 737), 24)]


def pt(x, y, scale=2):          # panel position to window picture position
    return (x - WX + 0.5) * scale - 0.5, (y - WY + 0.5) * scale - 0.5


sharp = window.copy()
# By the reels: cover with the plate right beside it, so seams and rust carry on.
for a, b, shift in (((493, 558), (526, 654), -24), ((1184, 558), (1154, 654), 24)):
    m = np.zeros(window.shape[:2], np.uint8)
    cv2.line(m, tuple(int(v) for v in pt(*a)), tuple(int(v) for v in pt(*b)), 255, 30, cv2.LINE_AA)
    for cx, cy, r in ((537.5, 664, 22), (1140.5, 663.5, 21), (*REELS[0], 198.5), (*REELS[1], 200.5)):
        cv2.circle(m, tuple(int(v) for v in pt(cx, cy)), int(r * 2), 0, -1)
    m = cv2.GaussianBlur(m, (0, 0), 1.5).astype(np.float32)[..., None] / 255
    window += m * (np.roll(window, -2 * shift, axis=1) - window)

old = np.zeros(window.shape[:2], np.uint8)
for a, b, width in OLD_TAPE:
    cv2.line(old, tuple(int(v) for v in pt(*a)), tuple(int(v) for v in pt(*b)), 255, width * 2 - 4, cv2.LINE_AA)
keep = np.zeros_like(old)       # rollers and reels stay
for cx, cy, r in ((537.5, 664, 18), (614, 656, 22.5), (1062, 660, 23), (1140.5, 663.5, 17), (696.5, 715, 38), (981, 715, 40), (*REELS[0], 197), (*REELS[1], 199)):
    cv2.circle(keep, tuple(int(v) for v in pt(cx, cy)), int(r * 2), 255, -1)
cv2.fillPoly(keep, [np.int32([pt(*p) for p in HEAD_COVER])], 255)
old[keep > 0] = 0
window = cv2.inpaint(window.astype(np.uint8), (old > 8).astype(np.uint8), 9, cv2.INPAINT_TELEA).astype(np.float32)


def thread(route):
    """Straight runs between rollers and arcs around them, as evenly spaced points."""
    runs = []
    for (x1, y1, r1, s1), (x2, y2, r2, s2) in zip(route, route[1:]):
        dx, dy = x2 - x1, y2 - y1
        d = np.hypot(dx, dy)
        lean = np.arcsin((s1 * r1 - s2 * r2) / d)       # how far the run tilts off the line of centres
        a = np.arctan2(dy, dx) + lean
        u = np.array([np.cos(a), np.sin(a)])
        n = np.array([u[1], -u[0]])
        runs.append((np.array([x1, y1]) + s1 * r1 * n, np.array([x2, y2]) + s2 * r2 * n))
    points = []
    for i, (p, q) in enumerate(runs):
        points += [p + (q - p) * t for t in np.linspace(0, 1, max(2, int(np.hypot(*(q - p)))))]
        if i + 1 < len(runs):
            cx, cy, r, s = route[i + 1]
            a0, a1 = (np.arctan2(v[1] - cy, v[0] - cx) for v in (q, runs[i + 1][0]))
            sweep = (a1 - a0) % (2 * np.pi)
            if s < 0:
                sweep -= 2 * np.pi if sweep > 0 else 0
            points += [np.array([cx + r * np.cos(a0 + sweep * t), cy + r * np.sin(a0 + sweep * t)])
                       for t in np.linspace(0, 1, max(2, int(abs(sweep) * r)))[1:-1]]
    points = np.array(points)
    along = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(points, axis=0).T))])
    grid = np.arange(0, along[-1], 2.0)
    return np.stack([np.interp(grid, along, points[:, i]) for i in (0, 1)], 1)


tape = thread(ROUTE)
cover = np.zeros(window.shape[:2], np.uint8)
cv2.fillPoly(cover, [np.int32([pt(*p) for p in HEAD_COVER])], 255)
wyy, wxx = np.mgrid[0:window.shape[0], 0:window.shape[1]]
for (cx, cy) in REELS:
    ox, oy = pt(cx, cy)
    cover[np.hypot(wxx - ox, wyy - oy) < REEL_R * 2] = 255
clear = 1 - cv2.GaussianBlur(cover, (0, 0), 0.7).astype(np.float32) / 255


def ribbon(offset, width):
    step = np.gradient(tape, axis=0)
    n = np.stack([step[:, 1], -step[:, 0]], 1) / np.hypot(*step.T)[:, None]
    p = np.stack(pt(*(tape + n * offset).T), 1)
    m = np.zeros(window.shape[:2], np.uint8)
    cv2.polylines(m, [np.int32(p * 16)], False, 255, width, cv2.LINE_AA, 4)
    return m.astype(np.float32) / 255 * clear


cast = np.roll(cv2.GaussianBlur(ribbon(0, 9), (0, 0), 3.0), (6, 3), (0, 1)) * clear
window *= 1 - 0.75 * cast[..., None]
under = np.roll(cv2.GaussianBlur(cover.astype(np.float32) / 255, (0, 0), 5), 5, 0)      # shade next to the cover and reels
for offset, width, bgr in ((0, 9, (4, 6, 10)), (0, 7, (24, 38, 64)), (0.8, 3, (42, 66, 104)), (-1.3, 2, (12, 20, 36))):
    m = ribbon(offset, width)[..., None]
    window += m * (np.array(bgr, np.float32) * (1 - 0.55 * under[..., None]) - window)

# The rollers. Their light stays as painted; scuffs, rust, a screw slot and three
# dimples turn, so you can see them spin.
ROLLERS = [(537.5, 664.0, 17.0, "cap"), (614.0, 656.0, 21.5, "cap"), (696.5, 715.0, 35.5, "wheel"),
           (980.5, 715.0, 37.0, "wheel"), (1062.0, 660.0, 22.0, "cap"), (1140.5, 663.5, 16.0, "cap")]
CELL = 80                       # each roller gets a square this many panel pixels wide


def turning_marks(radius, kind, seed):
    S, n = 8, CELL * 8
    yy, xx = (np.mgrid[0:n, 0:n].astype(np.float32) + 0.5) / S - CELL / 2
    r, th = np.hypot(xx, yy), np.arctan2(yy, xx)
    global rng
    rng = np.random.default_rng(seed)
    blot, tiny = clouds(n, 7, 5), clouds(n, 40, 3)
    tone = 128 * (1 + 0.30 * (blot - 0.5) + 0.16 * (tiny - 0.5))
    hub = radius if kind == "cap" else 26.0
    if kind == "wheel":         # nicks and dust on the rubber
        nick = sum(np.exp(-((np.angle(np.exp(1j * (th - a)))) / w) ** 2) * s
                   for a, w, s in zip(rng.uniform(-3.1, 3.1, 7), rng.uniform(0.03, 0.12, 7), rng.uniform(0.25, 0.8, 7)))
        tone *= 1 + nick * smooth(27, 30, r)
    dimple_r, dimple_at = (0.115 * hub + 0.4, 0.62 * hub) if kind == "cap" else (2.5, 20.5)
    for i in range(3):
        a = 2 * np.pi * i / 3 + 0.4
        d = np.hypot(xx - dimple_at * np.cos(a), yy - dimple_at * np.sin(a)) - dimple_r
        tone *= 1 - 0.78 * np.clip(0.5 - d * 2, 0, 1)
        tone *= 1 + 0.45 * np.exp(-((d - 0.7) / 0.45) ** 2)
    slot_l, slot_w = (0.27 * hub, 0.05 * hub + 0.35) if kind == "cap" else (5.5, 1.1)
    slot = np.clip(0.5 - (np.abs(yy) - slot_w) * 2.5, 0, 1) * np.clip(0.5 - (np.abs(xx) - slot_l) * 2.5, 0, 1)
    tone *= 1 - 0.8 * slot
    colour = np.repeat(tone[..., None], 3, 2)
    rust = (smooth(0.62, 0.74, blot + 0.10 * (r / hub) + 0.1 * (tiny - 0.5)) * (r < hub))[..., None]
    colour *= 1 + 0.75 * rust * (np.array([0.42, 0.72, 1.25], np.float32) * (0.6 + 0.7 * tiny[..., None]) - 1)
    return cv2.resize(colour.astype(np.float32), (CELL * 2, CELL * 2), interpolation=cv2.INTER_AREA)


marks = []
for i, (cx, cy, r, kind) in enumerate(ROLLERS):
    marks.append(turning_marks(r, kind, 40 + i))
    ox, oy = pt(cx, cy)
    # Even the paint out around the roller, keeping its broad shine.
    n_ang, n_rad = 720, int(r * 2) + 3
    R, T = np.meshgrid(np.arange(n_rad), np.arange(n_ang) * 2 * np.pi / n_ang, indexing="ij")
    ring = np.stack([map_coordinates(sharp[..., c], [oy + R * np.sin(T), ox + R * np.cos(T)], order=1) for c in range(3)], -1)
    ring = gaussian_filter1d(ring, 24, axis=1, mode="wrap")
    rr = np.hypot(wxx - ox, wyy - oy)
    m = rr < r * 2 + 1
    a = (np.arctan2(wyy - oy, wxx - ox) % (2 * np.pi)) * n_ang / (2 * np.pi)
    padded = np.concatenate([ring, ring[:, :1]], 1)
    even = np.stack([map_coordinates(padded[..., c], [rr[m], a[m]], order=1) for c in range(3)], -1)
    edge = np.clip(r * 2 - rr[m] + 0.5, 0, 1)[:, None]
    window[m] += edge * (even - window[m])
jpg("rollers.jpg", np.concatenate(marks, 0))
rng = np.random.default_rng(1979)

# The plug-in runs glints along the same path.
hidden = clear[tuple(np.clip(np.round(np.stack(pt(*tape.T), 0)[::-1]).astype(int), 0, np.array([window.shape[0] - 1, window.shape[1] - 1])[:, None]))] < 0.5
with open(os.path.join(HERE, "..", "Source", "TapePath.h"), "w") as f:
    f.write("#pragma once\n\n// Made by tools/prepare-art.py: the tape's path, one point every 2 panel pixels.\n"
            "struct TapePoint { float x, y; bool visible; };\ninline constexpr TapePoint tapePath[] = {\n")
    rows = [f"{{{x:.1f}f,{y:.1f}f,{'false' if h else 'true'}}}" for (x, y), h in zip(tape, hidden)]
    f.write("".join("    " + ", ".join(rows[i:i + 6]) + ",\n" for i in range(0, len(rows), 6)) + "};\n")

# Light on the reels: the design's own colours, spread out.
wh, ww = window.shape[:2]
wy, wx = np.mgrid[0:wh, 0:ww].astype(np.float32)
wy, wx = (wy + 0.5) / 2 - 0.5 + WY, (wx + 0.5) / 2 - 0.5 + WX
shine = np.zeros_like(window)
glow = window.copy()
visible = (wy > REEL_TOP).astype(np.float32)
glow = cv2.GaussianBlur(glow * visible[..., None], (0, 0), 44) / np.maximum(cv2.GaussianBlur(visible, (0, 0), 44), 1e-3)[..., None]
# A little fine grain so the plate doesn't look airbrushed next to the reels.
grain = cv2.GaussianBlur(rng.normal(size=(wh, ww)).astype(np.float32), (0, 0), 0.6) + 1.4 * cv2.GaussianBlur(rng.normal(size=(wh, ww)).astype(np.float32), (9, 1), 0)
lum = window.mean(2)
window *= (1 + 0.035 * grain * smooth(12, 60, lum))[..., None]

for cx, cy in REELS:
    dx, dy = wx - cx, wy - cy
    r, th = np.hypot(dx, dy), np.arctan2(dy, dx)
    edge = np.clip((REEL_R - r) * 2 + 0.5, 0, 1) * np.clip((wy - REEL_TOP) * 2, 0, 1)
    shade = 0.45 + 0.55 * smooth(REEL_TOP - 2, REEL_TOP + 16, wy)          # under the lip of the window
    light = (0.82 * glow + 0.18 * glow.mean((0, 1))) * 1.05 * shade[..., None]
    window += edge[..., None] * (light - window)

    def lobe(angle, sharp):
        return np.abs(np.cos((th - np.radians(angle)))) ** sharp

    fan = 0.75 * lobe(-62, 40) + 0.45 * lobe(-35, 90) + 0.6 * lobe(38, 60) + 0.3 * lobe(75, 140)
    rim = np.exp(-((r - 193.6) / 0.9) ** 2) + 0.8 * np.exp(-((r - 160) / 0.8) ** 2) + 0.6 * np.exp(-((r - 61) / 0.8) ** 2)
    rims = rim * (0.25 + 1.6 * np.clip(np.cos(th - np.radians(118)), 0, 1) ** 3 + 1.0 * np.clip(np.cos(th - np.radians(-50)), 0, 1) ** 6)
    tint = light / np.maximum(light.mean(2, keepdims=True), 1)
    shine += (edge * shade * (78 * fan * smooth(4, 40, r) + 105 * rims))[..., None] * (0.35 + 0.65 * tint)
jpg("window.jpg", window)
jpg("shine.jpg", shine)
write("panel.png", panel)
