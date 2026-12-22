#!/usr/bin/env python3
"""Turns the finished design (tools/design.png) into the layers the plug-in moves.

    panel.jpg   the whole face at twice the size, with ring lights off, no slider
                handle, and only the still lighting on the reels and knobs
    rings.jpg   the four ring areas fully lit (Warm, Color, Rust, Wobble side by side)
    caps.jpg    what turns on each knob, one above the other, at three times the size
    window.jpg  the tape machine at twice the size, with only light where the reels go
    shine.jpg   the still glints on the reels, same size as window.jpg
    reels.jpg   the turning reels, one above the other, at twice the size
    metal.png   how shiny each point of reels.jpg is
    rollers.jpg the marks that turn on the six rollers
    title.png   where the title's paint is, so the knobs can colour it
    slider.jpg  the Aggression handle, at four times the size

A turning part is drawn as (still lighting) x (turning texture), so the shine stays
where the lamp is while the rust and spokes move. Needs numpy, scipy, opencv, pillow.
"""
import os
import cv2
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy.ndimage import gaussian_filter, gaussian_filter1d, map_coordinates

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "Resources")

# Everything is worked out in the design's own pixels ("panel pixels") and drawn at twice
# that. design-2x.png is design.png made bigger and sharper by tools/enlarge.py.
design = cv2.imread(os.path.join(HERE, "design-2x.png")).astype(np.float32)
H, W = design.shape[:2]
YY, XX = np.mgrid[0:H, 0:W].astype(np.float32)
YY, XX = (YY + 0.5) / 2 - 0.5, (XX + 0.5) / 2 - 0.5
panel = design.copy()

# Keep these in step with Source/Layout.h.
RINGS = [(235.4, 297.7, 84.2), (234.6, 575.8, 85.7), (1442.6, 297.3, 84.2), (1443.4, 574.3, 85.2)]
CAPS = [(229.5, 295.0), (230.0, 575.5), (1450.0, 295.5), (1450.5, 575.5)]
CAP_R, SKIRT_R, CAP_CELL = 59, 68.5, 144
REELS = [(629.0, 409.4), (1046.0, 409.4)]
REEL_R, REEL_TOP = 196, 279
RING_CROP = 240


def smooth(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0, 1)
    return t * t * (3 - 2 * t)


def write(name, img):
    cv2.imwrite(os.path.join(OUT, name), np.clip(img + 0.5, 0, 255).astype(np.uint8),
                [cv2.IMWRITE_PNG_COMPRESSION, 9])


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


def cut(img, y0, y1, x0=0, x1=W // 2):
    """A piece of a double-size picture, asked for in panel pixels. Changes write through."""
    return img[2 * y0:2 * y1, 2 * x0:2 * x1]


def span(a, b):
    """Panel positions of the double-size pixels from a to b."""
    return (np.arange(2 * a, 2 * b, dtype=np.float32) + 0.5) / 2 - 0.5


# ---- Aggression slider ------------------------------------------------------
# Rebuild the slot under the handle from clean pieces of itself. One tick-to-tick
# stretch of slot, repeated to the left. Ten even marks, 38.9 apart.
pitch = 38.93
band = cut(design, 812, 884)
slot = band.copy()
rows = np.arange(144, dtype=np.float32)
for i, x in zip(range(2 * 655, 2 * 736), span(655, 736)):
    sx = 2 * (x + np.ceil((745.0 - x) / pitch) * pitch) + 0.5
    slot[:, i] = cv2.remap(band, np.full((144, 1), sx, np.float32), rows[:, None], cv2.INTER_LINEAR)[:, 0]
# Left of the first mark: bare metal, with the slot's rounded end (mirrored) faded into it.
bare = cut(design, 812, 884, 556, 616)
left = cut(slot, 0, 72, 600, 660)
xs, ys = span(600, 660)[None, :], span(812, 884)[:, None]
end = np.zeros_like(left)
end[:, 2 * 34:] = band[:, 2 * (1679 - 660):2 * (1679 - 634)][:, ::-1]
keep = smooth(634, 641, xs) * (1 - smooth(4.5, 8.5, np.abs(ys - 857.5)))
keep = np.maximum(keep, 0)[..., None]
join = smooth(650, 660, xs)[..., None]
left[:] = join * left + (1 - join) * (bare + keep * (end - bare))
blend = np.zeros((144, W), np.float32)
blend[:, 2 * 604:2 * 736] = 1
blend = gaussian_filter1d(blend, 6, axis=1)[..., None] * smooth(0, 12, rows)[:, None, None]
cut(panel, 812, 884)[:] += blend * (slot - cut(panel, 812, 884))
# The handle's shadow below the slot: bare metal again.
x0, x1 = 660, 746
w = smooth(x0, x0 + 12, span(x0, x1)) * (1 - smooth(x1 - 12, x1, span(x0, x1)))
v = smooth(876, 884, span(876, 912)) * (1 - smooth(904, 912, span(876, 912)))
part = cut(panel, 876, 912, x0, x1)
part += (v[:, None] * w[None])[..., None] * (cut(design, 876, 912, x0 - 110, x1 - 110) - part)

# The word, set in capitals: cover the old one with the bare metal beside it, then
# draw it in the design's own typeface (Roboto, Apache License 2.0), lit like the rest.
fade = (smooth(760, 768, span(760, 930)) * (1 - smooth(922, 930, span(760, 930))))[None, :, None]
part = cut(panel, 883, 920, 760, 930)
part += fade * smooth(883, 886, span(883, 920))[:, None, None] * (cut(design, 883, 920, 940, 1110) - part)
WORD, WORD_X, WORD_BASE, WORD_CAPS, WORD_GAP = "AGGRESSION", 839.5, 911.5, 18.5, 0.6      # middle, baseline, height of a capital, extra spacing
big = 4                                 # drawn this much larger, then reduced
font = ImageFont.truetype(os.path.join(HERE, "Roboto-Regular.ttf"), round(WORD_CAPS / 0.711 * 2 * big))
wide = [font.getlength(WORD[:k + 1]) - font.getlength(WORD[k]) + k * WORD_GAP * 2 * big for k in range(len(WORD))]
length = wide[-1] + font.getlength(WORD[-1])
word = Image.new("L", (400 * big, 100 * big))
for x, letter in zip(wide, WORD):
    ImageDraw.Draw(word).text((200 * big - length / 2 + x, 70 * big), letter, 255, font, anchor="ls")
word = cv2.resize(np.asarray(word, np.float32) / 255, (400, 100), interpolation=cv2.INTER_AREA)
ink = np.zeros((H, W), np.float32)
wx0, wy0 = round(2 * WORD_X) - 200, round(2 * WORD_BASE) - 70
word = word[:min(100, H - wy0)]
ink[wy0:wy0 + word.shape[0], wx0:wx0 + 400] = word
for blur, down, right, dark in ((5.0, 5, 2, 0.45), (1.4, 4, 2, 0.80)):
    panel *= 1 - dark * np.roll(cv2.GaussianBlur(ink, (0, 0), blur), (down, right), (0, 1))[..., None]
soft = cv2.GaussianBlur(ink, (0, 0), 0.9)
lip = np.clip(soft - np.roll(soft, (2, 1), (0, 1)), 0, 1)                    # light catching the top edges
worn = gaussian_filter1d(np.random.default_rng(8).normal(size=(H, W)).astype(np.float32), 9, axis=1)
paint = 134 - 1.1 * (YY - (WORD_BASE - WORD_CAPS)) + 34 * lip + 5 * worn / worn.std()
panel += ink[..., None] * (paint[..., None] * np.array([0.96, 1.0, 0.99], np.float32) - panel)


def handle():
    """The handle at 4x, drawn afresh: a dark body with a worn, brushed metal face."""
    global rng
    rng = np.random.default_rng(77)
    S, cw, ch = 4, 44, 72
    yy, xx = np.mgrid[0:ch * S * 2, 0:cw * S * 2].astype(np.float32)
    yy, xx = (yy + 0.5) / (2 * S) - ch / 2, (xx + 0.5) / (2 * S) - cw / 2

    def box(hw, hh, r):
        qx, qy = np.abs(xx) - (hw - r), np.abs(yy) - (hh - r)
        return np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - r

    body, face = box(19, 32, 9.5), box(14.6, 27.6, 6.5)
    n = ch * S * 2
    blot, spots, tiny = (clouds(n, f, o)[:, :xx.shape[1]] for f, o in ((4, 5), (9, 6), (50, 3)))
    up = -np.gradient(body, axis=0) * 2 * S                        # +1 faces the lamp above
    side = -np.gradient(body, axis=1) * 2 * S

    # Body: near-black, with a thin lit edge and a step down to the face.
    img = 17 + 7 * up + 5 * (tiny - 0.5)
    img = img + (46 * np.clip(up, 0, 1) + 12) * np.exp(-((body + 1.1) / 0.55) ** 2)
    img = img * (1 - 0.75 * np.exp(-np.maximum(face, 0) / 1.1))
    img = np.repeat(img[..., None], 3, 2) * np.array([0.98, 1.0, 1.03], np.float32)

    # Face: brushed along its length, brighter to the top, rounded over at the sides.
    brush = gaussian_filter1d(gaussian_filter1d(rng.normal(size=xx.shape).astype(np.float32), 46, axis=0), 0.9, axis=1)
    brush /= brush.std()
    metal = 122 - 0.75 * yy + 26 * np.exp(-((xx + 3.5) / 5) ** 2) - 0.10 * xx * xx + 34 * (blot - 0.5) + 6.5 * brush
    scratch = np.zeros(xx.shape, np.uint8)
    for _ in range(26):
        x, y, a, l = rng.uniform(0, xx.shape[1]), rng.uniform(0, n), rng.normal(1.57, 0.5), rng.uniform(10, 90)
        cv2.line(scratch, (int(x), int(y)), (int(x + l * np.cos(a)), int(y + l * np.sin(a))), int(rng.integers(70, 220)), 1, cv2.LINE_AA)
    metal += 0.24 * scratch
    metal -= 34 * np.exp(-((face + 2.9) / 0.5) ** 2)               # line where the bevel starts
    bevel = smooth(-2.7, -2.0, face)
    metal += bevel * (112 + 88 * up + 22 * side - metal)
    metal += 80 * np.clip(up, 0, 1) ** 2 * np.exp(-((face + 1.0) / 0.55) ** 2)
    colour = metal[..., None] * np.array([0.93, 0.99, 1.02], np.float32)
    rust = smooth(0.62, 0.78, spots + 0.20 * np.exp(face / 2.6) + 0.10 * (tiny - 0.5))[..., None]
    halo = cv2.GaussianBlur(rust, (0, 0), 7)[..., None]
    colour *= 1 - 0.28 * halo * (1 - rust)
    colour += 0.80 * rust * (np.array([26, 58, 112], np.float32) * (0.25 + 0.9 * tiny[..., None] + 0.5 * blot[..., None]) * (0.8 + 0.35 * up[..., None] * bevel[..., None]) - colour)
    pits = smooth(0.84, 0.92, clouds(n, 80, 2)[:, :xx.shape[1]])[..., None]
    colour *= 1 - 0.4 * pits
    colour *= 0.84
    img += np.clip(0.5 - face * 2 * S, 0, 1)[..., None] * (colour - img)
    return cv2.resize(img.astype(np.float32), (cw * S, ch * S), interpolation=cv2.INTER_AREA)


jpg("slider.jpg", handle())

# ---- Title, a little smaller and lower, to leave room for the presets above ---
tx0, ty0, tx1, ty1 = 452, 34, 1212, 240
TITLE_SCALE, TITLE_X, TITLE_Y = 0.80, 832.0, 167.0        # size, and where its middle goes
old = cut(design, ty0, ty1, tx0, tx1).copy()
soft = cv2.GaussianBlur(old, (0, 0), 1.0)
spread = soft.max(2) - soft.min(2)
paint = ((soft.mean(2) > 62) & (spread < 26)).astype(np.uint8)
count, labels, stats, _ = cv2.connectedComponentsWithStats(paint)
paint = np.isin(labels, [i for i in range(1, count) if stats[i, cv2.CC_STAT_AREA] > 3600]).astype(np.uint8)
cover_up = cv2.dilate(paint, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (27, 27)))
bare = cv2.inpaint(old.astype(np.uint8), cover_up, 9, cv2.INPAINT_TELEA).astype(np.float32)
# Brushed grain for the painted-out strokes.
brush = np.random.default_rng(5).normal(size=cover_up.shape).astype(np.float32)
brush = gaussian_filter1d(gaussian_filter1d(brush, 18, axis=1), 1.0, axis=0)
bare += (brush / brush.std() * 2.2 * cv2.GaussianBlur(cover_up.astype(np.float32), (0, 0), 4))[..., None]
cut(panel, ty0, ty1, tx0, tx1)[:] = bare
strokes = cv2.dilate(paint, np.ones((9, 9), np.uint8)).astype(np.float32)
ink = smooth(55, 105, old.mean(2)) * cv2.GaussianBlur(strokes, (0, 0), 1.5)
k = TITLE_SCALE
place = np.float32([[k, 0, 2 * TITLE_X - k * old.shape[1] / 2], [0, k, 2 * TITLE_Y - k * old.shape[0] / 2]])
small = lambda img: cv2.warpAffine(img, place, (W, H), flags=cv2.INTER_CUBIC)
ink, colour = np.clip(small(ink), 0, 1)[..., None], small(old)
panel += ink * (np.maximum(colour, 96) - panel)
write("title.png", 255 * cut(ink, 76, 252, 512, 1152)[..., 0])         # where the paint is, for colouring it

# ---- Corner screws ----------------------------------------------------------
# The picture is cropped to the bare metal, so the screws move in from the edge.
for (sx, sy), (nx, ny) in {(88, 54): (99, 64), (1592, 55): (1583, 64), (87, 910): (99, 898), (1596, 911): (1583, 898)}.items():
    inward = 48 if sx < W / 4 else -48
    near = lambda x, y: (1 - smooth(17, 23, np.hypot(XX - x, YY - y)))[..., None]
    screw = np.roll(design, (2 * (ny - sy), 2 * (nx - sx)), (0, 1))
    metal = np.roll(design, -2 * inward, axis=1)
    panel += near(sx, sy) * (metal - panel)
    panel += near(nx, ny) * (screw - panel)

# ---- ALL MY WAVS mark, 20% bigger, growing up and to the left ----------------
lx0, ly0, lx1, ly1 = 1436, 846, 1604, 892
logo = cut(design, ly0, ly1, lx0, lx1)
wipe = smooth(1440, 1450, XX) * (1 - smooth(1592, 1600, XX)) * smooth(850, 855, YY) * (1 - smooth(884, 889, YY))
# Cover the old one with the cleanest stretch of metal on the same height.
tidiest = min(range(170, 330, 3), key=lambda s: cut(design, 846, 892, 1436 - s, 1604 - s).max())
panel += wipe[..., None] * (np.roll(design, 2 * tidiest, axis=1) - panel)
bigger = 1.2
ax, ay = 1590.0, 872.0                 # stays put while it grows: right edge, under the middle
LOGO_UP = 9                            # then up a little, clear of the corner screw
to_panel = np.float32([[bigger, 0, 2 * (ax + bigger * (lx0 - ax))], [0, bigger, 2 * (ay + bigger * (ly0 - ay) - LOGO_UP)]])
ink = smooth(44, 78, logo.mean(2))
ink = np.clip(cv2.warpAffine(ink, to_panel, (W, H), flags=cv2.INTER_CUBIC), 0, 1)
paint = cv2.warpAffine(logo, to_panel, (W, H), flags=cv2.INTER_CUBIC)
# Darkness underneath, soft and wide plus a tight drop shadow, and brighter letters.
halo = np.clip(1.5 * cv2.GaussianBlur(cv2.dilate(ink, np.ones((9, 9))), (0, 0), 11), 0, 1)
panel *= 1 - 0.62 * halo[..., None]
shadow = np.roll(cv2.GaussianBlur(ink, (0, 0), 2.6), (6, 4), (0, 1))
panel *= 1 - 0.85 * shadow[..., None]
panel += ink[..., None] * (np.clip(np.maximum(paint, 92) * 1.55, 0, 215) - panel)

# ---- Rings ------------------------------------------------------------------
# A little fine brushing first, so the bare metal is as crisp as the lettering.
fine = np.random.default_rng(12).normal(size=(H, W)).astype(np.float32)
fine = gaussian_filter1d(fine, 7, axis=1)
panel *= (1 + 0.035 * fine / fine.std() * (1 - smooth(50, 90, cv2.GaussianBlur(panel.max(2), (0, 0), 3))))[..., None]

C = 2 * RING_CROP
strip = np.zeros((C, C * 4, 3), np.float32)
for i, (cx, cy, r0) in enumerate(RINGS):
    ox, oy = int(cx) - RING_CROP // 2, int(cy) - RING_CROP // 2
    strip[:, i * C:(i + 1) * C] = cut(design, oy, oy + RING_CROP, ox, ox + RING_CROP)
    r = np.hypot(XX - cx, YY - cy)
    lo, hi = panel.min(2), panel.max(2)
    # Colour cast -> neutral, and lit segments down to dull glass.
    zone = smooth(66, 72, r) * (1 - smooth(108, 122, r))
    off = lo * 0.9 + 0.1 * hi
    seg = smooth(r0 - 5.5, r0 - 4, r) * (1 - smooth(r0 + 4, r0 + 5.5, r))
    off = off * (1 - seg) + seg * (20 + 0.16 * hi)
    grey = off[..., None] * np.array([0.98, 1.0, 1.0], np.float32)
    panel += zone[..., None] * (grey - panel)
# ---- Knobs ------------------------------------------------------------------
# Drawn afresh, crisp: a turned metal cap with a bevelled lip, on a knurled skirt. The
# light on them stays still and goes in the panel; what turns goes in caps.jpg (3x).


def cap_light(i):
    """The design's own shine on this cap, by angle, with the rust averaged out."""
    cx, cy = CAPS[i]
    th = np.arange(720) * np.pi / 360
    R, T = np.meshgrid(np.arange(14, 50, 0.5), th, indexing="ij")
    at = [2 * (cy + R * np.sin(T)) + 0.5, 2 * (cx + R * np.cos(T)) + 0.5]
    p = np.stack([map_coordinates(design[..., c], at, order=1) for c in range(3)], -1)
    level = gaussian_filter1d(np.median(p, 0).mean(1), 7, mode="wrap")
    tint = np.median(p.reshape(-1, 3), 0)
    tint = (tint / tint.mean()) ** (1.15 if i == 1 else 0.55)
    level = level.mean() + 1.35 * (level - level.mean())
    return np.maximum(level, 18), tint


def draw_cap(i):
    global panel, rng
    rng = np.random.default_rng(300 + i)
    cx, cy = CAPS[i]
    level, tint = cap_light(i)
    dx, dy = XX - cx, YY - cy
    r, th = np.hypot(dx, dy), np.arctan2(dy, dx)
    turn = (th % (2 * np.pi)) / (2 * np.pi)
    lamp = np.cos(th - np.radians(-62))                # the lamp is up and to the right

    # Circular lathe lines, and hairline rays in the shine, as on real turned metal.
    lines = rng.normal(size=400) * 0.6 + gaussian_filter1d(rng.normal(size=400), 1.2) * 1.6
    lines = np.interp(r * 2.5, np.arange(400), lines)
    rays = gaussian_filter1d(rng.normal(size=2880), 2.0, mode="wrap")
    rays = np.interp(turn * 2880, np.arange(2881), np.append(rays, rays[0]) / rays.std())
    shine = np.interp(turn * 720, np.arange(721), np.append(level, level[0]))
    top = shine * (1 + 0.055 * lines + 0.045 * rays * smooth(3, 14, r)) * 0.98
    # Three machined steps, then the bevelled lip.
    for at, wide, much in ((21.0, 0.45, -0.30), (21.9, 0.4, 0.22), (52.6, 0.55, -0.42), (53.6, 0.45, 0.35)):
        top = top * (1 + much * np.exp(-((r - at) / wide) ** 2))
    bevel = smooth(54.0, 54.8, r)
    lip = 46 + 88 * np.clip(lamp, 0, 1) ** 2 + 14 * np.clip(-lamp, 0, 1) ** 5 + 0.25 * shine
    lip = lip * (1 + 0.03 * lines) + 70 * np.clip(lamp, 0, 1) ** 3 * np.exp(-((r - 57.6) / 0.6) ** 2)
    top += bevel * (lip - top)
    # The little centre mark left by the lathe.
    top *= 1 - 0.55 * np.exp(-((r - 1.9) / 0.6) ** 2)
    top *= 1 + 0.35 * np.exp(-((r - 2.9) / 0.5) ** 2)
    top = top[..., None] * tint

    skirt = (30 + 26 * np.clip(lamp, 0, 1) + 9 * np.clip(-lamp, 0, 1) ** 3)
    skirt = skirt * (1 - 0.92 * np.exp(-np.maximum(r - CAP_R, 0) / 1.1)) * (1 - 0.6 * smooth(66.4, 68.5, r))
    skirt = skirt[..., None] * (1 + 0.5 * (tint - 1))

    around = 1 - 0.45 * np.exp(-np.maximum(np.hypot(dx - 1.0, dy - 3.0) - SKIRT_R, 0) / 3.5)
    # A plain dark recess between the skirt and the ring, in place of the old grips.
    rx, ry, r0 = RINGS[i]
    recess = 1 - smooth(r0 - 7.5, r0 - 6.2, np.hypot(XX - rx, YY - ry))
    floor = 19 + 5 * np.clip(-lamp, 0, 1) + 0.6 * lines
    panel += recess[..., None] * (floor[..., None] - panel)
    ox, oy = int(rx) - RING_CROP // 2, int(ry) - RING_CROP // 2
    lit = strip[:, i * C:(i + 1) * C]
    lit += cut(recess, oy, oy + RING_CROP, ox, ox + RING_CROP)[..., None] * (cut(floor, oy, oy + RING_CROP, ox, ox + RING_CROP)[..., None] - lit)
    zone = (1 - smooth(74, 80, r)) * (r >= SKIRT_R)
    panel *= (1 + zone * (around - 1))[..., None]
    panel += np.clip((SKIRT_R - r) * 2 + 0.5, 0, 1)[..., None] * (skirt - panel)
    panel += np.clip((CAP_R - r) * 2 + 0.5, 0, 1)[..., None] * (top - panel)

    # What turns: rust, stains, pits, scratches and the grips of the skirt.
    S, n = 6, CAP_CELL * 6
    yy, xx = (np.mgrid[0:n, 0:n].astype(np.float32) + 0.5) / S - CAP_CELL / 2
    r, th = np.hypot(xx, yy), np.arctan2(yy, xx)
    stain, spots, tiny = clouds(n, 5, 5), clouds(n, 8, 7), clouds(n, 90, 3)
    tone = 1 + 0.26 * (stain - 0.5) + 0.07 * (tiny - 0.5)
    marks = np.zeros((n, n), np.uint8)
    for _ in range(38):             # arcs from years of wiping, and a few straight nicks
        rad, a, l = rng.uniform(6, 52) * S, rng.uniform(0, 360), rng.uniform(8, 60)
        cv2.ellipse(marks, (n // 2, n // 2), (int(rad), int(rad)), a, 0, l, int(rng.integers(50, 190)), 1, cv2.LINE_AA)
    for _ in range(16):
        x, y = rng.uniform(0.15, 0.85, 2) * n
        a, l = rng.uniform(0, 6.3), rng.uniform(15, 110)
        cv2.line(marks, (int(x), int(y)), (int(x + l * np.cos(a)), int(y + l * np.sin(a))), int(rng.integers(80, 230)), 1, cv2.LINE_AA)
    tone += 0.42 * marks / 255.0
    tone *= 1 - 0.38 * smooth(0.84, 0.92, clouds(n, 110, 2))
    colour = np.repeat(tone[..., None], 3, 2)
    amount = 0.045 if i == 1 else 0.0
    rust = smooth(0.66, 0.84, spots + amount + 0.17 * np.exp(-(CAP_R - np.minimum(r, CAP_R)) / 6) + 0.10 * (tiny - 0.5))
    halo = cv2.GaussianBlur(rust, (0, 0), 9)
    colour *= (1 - 0.30 * halo * (1 - rust))[..., None]
    rusty = np.array([0.30, 0.55, 0.98], np.float32) / (0.4 + 0.6 * tint) * (0.30 + 0.75 * tiny[..., None] + 0.55 * stain[..., None])
    colour += 0.80 * rust[..., None] * (rusty - colour)
    # Grips, each a small block with a lit face.
    count = 64
    u = (th / (2 * np.pi) * count) % 1.0
    grip = 0.20 + 0.85 * smooth(0.10, 0.24, u) * (1 - smooth(0.72, 0.90, u)) + 0.55 * np.exp(-((u - 0.27) / 0.05) ** 2)
    grip = 1 + (grip - 1) * smooth(CAP_R + 0.6, CAP_R + 1.4, r)
    grip *= (0.72 + 0.5 * tiny) * (1 - 0.7 * smooth(67.0, 68.3, r))
    side = np.repeat(grip[..., None], 3, 2) * (1 + smooth(0.62, 0.72, spots)[..., None] * (np.array([0.62, 0.86, 1.2], np.float32) - 1))
    colour += np.clip((r - CAP_R) * S + 0.5, 0, 1)[..., None] * (side - colour)
    return cv2.resize((colour * 128).astype(np.float32), (CAP_CELL * 3, CAP_CELL * 3), interpolation=cv2.INTER_AREA)


jpg("caps.jpg", np.concatenate([draw_cap(i) for i in range(4)], 0))
jpg("rings.jpg", strip)

# ---- Tape machine -----------------------------------------------------------
# The window comes sharpened from enlarge.py. The reels in the design are motion
# blurred, so they are drawn again here, crisp, in the same rusty metal.
WX, WY = 388, 240
window = cut(design, 240, 814, 388, 1292).copy()
rng = np.random.default_rng(1978)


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
jpg("panel.jpg", panel)
