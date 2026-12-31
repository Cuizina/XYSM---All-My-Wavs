#!/usr/bin/env python3
"""Second step after prepare-art.py: moves the finished layers into version 1.4's layout.

The knob names are smaller, AGGRESSION reads PUNCH, the knobs and the slider sit 14 panel
pixels higher and the tape machine is drawn at 0.9025 of its size. Changes panel.jpg and
rings.jpg, so run prepare-art.py first and this once after it. It also makes

    radio.png      the bottom left corner with the two small Radio knobs on it, lights off
    radio-lit.jpg  the same corner with both small rings fully lit
"""
import os
import cv2
import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "Resources")
load = lambda n: cv2.imread(os.path.join(OUT, n)).astype(np.float32)
blur = lambda a, s: cv2.GaussianBlur(a, (0, 0), s)
panel_full, rings, window = load("panel.jpg"), load("rings.jpg"), load("window.jpg")
JPG = [cv2.IMWRITE_JPEG_QUALITY, 95, cv2.IMWRITE_JPEG_SAMPLING_FACTOR, cv2.IMWRITE_JPEG_SAMPLING_FACTOR_444]
save = lambda n, a, *o: cv2.imwrite(os.path.join(OUT, n), a.clip(0, 255).round().astype(np.uint8), *o)

# Worked out on the visible metal only, at twice the panel's size.
VX, VY, W, H = 69 * 2, 34 * 2, 3088, 1784
im = panel_full[VY:VY + H, VX:VX + W].copy()
x0, y0, x1, y1 = (392 - 69) * 2, (244 - 34) * 2, (1288 - 69) * 2, (810 - 34) * 2       # the machine's own component
im[y0:y1, x0:x1] = window[8:8 + y1 - y0, 8:8 + x1 - x0]
yg, xg = np.mgrid[0:H, 0:W].astype(np.float32)


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


# ---- Words ------------------------------------------------------------------
def text(img, word, x, base_y, cap, gap, level, tint=(.98, 1, 1.0), wide=None):
    b = 4
    f = ImageFont.truetype(os.path.join(HERE, "Roboto-Regular.ttf"), round(cap / .711 * b))
    pos = [f.getlength(word[:i + 1]) - f.getlength(word[i]) + i * gap * b for i in range(len(word))]
    length = pos[-1] + f.getlength(word[-1])
    ink = Image.new("L", (500 * b, 120 * b))
    for p, ch in zip(pos, word):
        ImageDraw.Draw(ink).text((250 * b - length / 2 + p, 80 * b), ch, 255, f, anchor="ls")
    k = cv2.resize(np.asarray(ink, np.float32) / 255, (500, 120), interpolation=cv2.INTER_AREA)
    if wide:
        c = np.where((k > .3).any(0))[0]
        q = wide / (c[-1] - c[0] + 1)
        k = cv2.warpAffine(k, np.float32([[q, 0, 250 - q * 250], [0, 1, 0]]), (500, 120), flags=cv2.INTER_AREA)
    ink = np.zeros((H, W), np.float32)
    top, left = base_y - 80, x - 250
    cx = max(0, -left)
    k = k[:min(120, H - top), cx:min(500, W - left)]
    ink[top:top + k.shape[0], left + cx:min(W, left + 500)] = k
    q = (slice(top, min(H, top + 130)), slice(max(0, left), left + 500))
    for bl, dn, rt, dk in ((5, 5, 2, .45), (1.4, 4, 2, .8)):
        img[q] *= 1 - dk * np.roll(blur(ink, bl), (dn, rt), (0, 1))[q][..., None]
    so = blur(ink, .9)
    lip = np.clip(so - np.roll(so, (2, 1), (0, 1)), 0, 1)
    paint = level - .35 * (np.arange(H)[:, None] - (base_y - cap)) + 30 * lip
    img[q] += ink[q][..., None] * (paint[q][..., None] * np.array(tint, np.float32) - img[q])


def clean_metal(hh, ww):
    g = im.max(2)
    lo = blur(g, 12)
    v, best = cv2.absdiff(g, lo), None
    for y in range(60, H - hh - 20, 20):
        for x in range(60, W - ww - 60, 20):
            q = v[y:y + hh, x:x + ww]
            score = np.percentile(q, 99.8) + lo[y:y + hh, x:x + ww].std() * 2
            if q.std() > 1.0 and (best is None or score < best[0]):
                best = (score, y, x)
    return im[best[1]:best[1] + hh, best[2]:best[2] + ww].copy()


def erase(x0, x1, y0, y1, ring=None):
    """Paints words out: broad tone from around them, fine brushed grain from clean metal."""
    p = 60
    X0, X1, Y0, Y1 = x0 - p, x1 + p, y0 - p, min(H, y1 + p)
    r = im[Y0:Y1, X0:X1].copy()
    m = np.zeros(r.shape[:2], np.uint8)
    m[y0 - Y0:y1 - Y0, x0 - X0:x1 - X0] = 1
    Yg, Xg = np.mgrid[Y0:Y1, X0:X1]
    keep = np.ones_like(m)
    if ring:
        keep = (np.hypot(Xg - ring[0], Yg - ring[1]) > ring[2]).astype(np.uint8)
    m *= keep
    small = cv2.resize(r, None, fx=.25, fy=.25, interpolation=cv2.INTER_AREA)
    size = small.shape[1::-1]
    good = 1 - (cv2.resize(m.astype(np.float32), size, interpolation=cv2.INTER_AREA) > 0).astype(np.uint8)
    if ring:
        good *= cv2.erode(cv2.resize(keep, size, interpolation=cv2.INTER_NEAREST), np.ones((3, 3), np.uint8))
    t = small.copy()
    t[good == 0] = np.median(small[good > 0], 0)
    for s in (24, 12, 6, 3):
        for _ in range(12):
            n = blur(t, s)
            t[good == 0] = n[good == 0]
    tone = cv2.resize(blur(t, 2), r.shape[1::-1], interpolation=cv2.INTER_CUBIC)
    h, w = r.shape[:2]
    c = METAL[:h, :w]
    hp = np.clip(c - blur(c, 12), -9, 9)
    hp = np.pad(hp, ((0, h - hp.shape[0]), (0, w - hp.shape[1]), (0, 0)), mode="reflect")
    a = (np.clip(blur(m.astype(np.float32), 3) * 2, 0, 1) * keep)[..., None]
    im[Y0:Y1, X0:X1] = r + a * (tone + hp - r)


METAL = clean_metal(110, 300)
erase(200, 474, 738, 836); erase(196, 482, 1326, 1424); erase(2652, 2878, 738, 836); erase(2582, 2926, 1326, 1424)
erase(2526, 2976, 1238, 1312, ring=(2749.8, 1081.6, 186.5))
# The old Stereo touched the ring's rim: rebuild that bit of rim from further round, same side.
cx, cy = 2749.8 - .5, 1081.6 - .5
Yg, Xg = np.mgrid[1220:1290, 2560:2940].astype(np.float32)
R = np.hypot(Xg - cx, Yg - cy)
th = np.degrees(np.arctan2(Xg - cx, Yg - cy))
ta = np.radians(th + np.where(th < 0, -1, 1) * 32)
got = cv2.remap(im, (cx + R * np.sin(ta)).astype(np.float32), (cy + R * np.cos(ta)).astype(np.float32), cv2.INTER_CUBIC)
w = (smooth(180.5, 182, R) * (1 - smooth(188, 191, R)) * (1 - smooth(24, 29, np.abs(th))))[..., None]
im[1220:1290, 2560:2940] += w * (got - im[1220:1290, 2560:2940])

CAP = 50.5
text(im, "WARM", 334, 811, CAP, .3, 109, wide=198)
text(im, "COLOR", 334, 1371, CAP, .3, 109, wide=211)
text(im, "RUST", 2763, 811, CAP, .3, 109, wide=162)
text(im, "WOBBLE", 2751, 1423, CAP, .3, 109, wide=260)
for word, x in (("Mono", 2600), ("Stereo", 2758), ("Wide", 2908)):
    text(im, word, x, 1337, 33.5, .3, 146, (.96, 1, 1))
erase(1362, 1718, 1713, 1774)
text(im, "PUNCH", 1540, 1755, 37, 1.2, 132)

# ---- Lift each part off a bare metal plate and set it down again ---------------
UP, CX, CY, S = 28, 1543, 984.5, .95 * .95
disc = lambda cx, cy, a, b: np.clip((b - np.hypot(xg - cx, yg - cy)) / (b - a), 0, 1)


def rect(x0, x1, y0, y1, f):       # solid inside, fading over f outside
    d = np.hypot(np.maximum(np.maximum(x0 - xg, xg - x1), 0), np.maximum(np.maximum(y0 - yg, yg - y1), 0))
    return np.clip(1 - d / f, 0, 1)


up = np.zeros((H, W), np.float32)
for c in ((333.8, 528.4), (332.2, 1084.6), (2748.2, 527.6), (2749.8, 1081.6)):
    up = np.maximum(up, disc(*c, 215, 258))
for r in ((222, 442, 752, 824), (220, 452, 1312, 1384), (2674, 2858, 752, 824), (2612, 2892, 1364, 1436), (2530, 2972, 1291, 1353)):
    up = np.maximum(up, rect(*r, 16))
agg, aggold = rect(1128, 1960, 1602, 1764, 24), rect(1128, 1960, 1584, 1764, 26)
mach = np.maximum(rect(652, 2434, 421, 1580, 5), np.maximum(rect(610, 700, 440, 1500, 34), rect(2400, 2476, 440, 1500, 34)))
mach = np.maximum(np.maximum(mach, rect(580, 835, 402, 470, 14)), rect(2400, 2562, 1372, 1512, 14))
hole = np.maximum(np.maximum((up > 0), (aggold > 0)),
                  (mach > .02) | (rect(652, 2434, 415, 1590, 1) > 0) | (rect(630, 2458, 1530, 1594, 1) > 0)).astype(np.float32)
hole = cv2.dilate(hole, np.ones((5, 5)))
ink = (im.max(2) > 72) & (yg < 420) & (xg > 930) & (xg < 2115)      # the title stays in front
# The slider's metal lay in the machine's old shadow: take that shading back out.
rows = im[1570:1660, 1130:1960].max(2)
lit = np.array([np.median(q[q > 6]) if (q > 6).any() else 6 for q in rows])
lit = cv2.GaussianBlur(lit.astype(np.float32)[:, None], (1, 9), 0)[:, 0]
gain = np.ones(H, np.float32)
gain[1570:1660] = np.clip(np.median(lit[50:]) / np.maximum(lit, 6), 1, 4)
lifted = im * np.where(im.max(2) > 70, 1, gain[:, None])[..., None]
# The bare plate.
sm = cv2.resize(im, None, fx=.25, fy=.25, interpolation=cv2.INTER_AREA)
hs = cv2.resize(hole, sm.shape[1::-1], interpolation=cv2.INTER_AREA)
odd = blur(((sm.max(2) > 58) | (sm.max(2) - sm.min(2) > 14)).astype(np.float32), 2) > .05
bad = (hs > 0) | odd
good = (~bad).astype(np.float32)
t, have = np.zeros_like(sm), np.zeros(good.shape, np.float32)
for s in (3, 8, 20, 60):
    n = blur(sm * good[..., None], s) / np.maximum(blur(good, s), 1e-6)[..., None]
    ok = (blur(good, s) > .08) & (have == 0)
    t[ok] = n[ok]
    have[ok] = 1
t[good > 0] = sm[good > 0]
for s in (12, 6, 3):
    for _ in range(15):
        n = blur(t, s)
        t[bad] = n[bad]
tone = cv2.resize(blur(t, 2), (W, H), interpolation=cv2.INTER_CUBIC)
g = im[100:210, 2440:2740]
g = np.clip(g - blur(g, 12), -4.5, 4.5)
g = np.concatenate([g, g[:, ::-1]], 1)
g = np.concatenate([g, g[::-1]], 0)
g = np.tile(g, (H // 220 + 1, W // 600 + 1, 1))[:H, :W]
a = np.clip(blur(hole, 3) * 1.6 - .3, 0, 1)
a[ink] = 0
o = im + a[..., None] * (tone + g - im)
M = np.float32([[S, 0, CX * (1 - S)], [0, S, CY * (1 - S)]])
small, mm = cv2.warpAffine(im, M, (W, H), flags=cv2.INTER_CUBIC), cv2.warpAffine(mach, M, (W, H))
mm[ink] = 0
o += mm[..., None] * (small - o)
for m, src in ((up, im), (agg, lifted)):
    k = np.roll(m, -UP, 0)[..., None]
    o += k * (np.roll(src, -UP, 0) - o)
o = o.clip(0, 255)

# ---- Radio ------------------------------------------------------------------
# Two half-size knobs: Warm's metal for Mix, Rust's for Filter, with a green light.
RING, CAPC = [(235.4, 297.7), None, (1442.6, 297.3)], [(229.5, 295.0), None, (1450.0, 295.5)]
GREEN = np.array([95, 255, 120], np.float32) / 255
N, F = 960, 4
yy, xx = (np.mgrid[0:N, 0:N].astype(np.float32) + .5) / F - N / F / 2          # as if full size, from the middle


def small_knob(i):
    pick = lambda img, X, Y: cv2.remap(img, ((X + .5) * 2 - .5).astype(np.float32), ((Y + .5) * 2 - .5).astype(np.float32), cv2.INTER_CUBIC)
    (rx, ry), (cx, cy) = RING[i], CAPC[i]
    still = pick(panel_full, xx + rx, yy + ry).clip(0, 255)
    q = np.hypot(xx, yy)
    core = pick(panel_full, xx + cx, yy + cy).clip(0, 255)
    still += (smooth(66, 70, q) * (1 - smooth(75, 77.5, q)))[..., None] * (20 - still)
    still += (1 - smooth(69, 73, q))[..., None] * (core - still)
    lit = pick(rings, xx + rx - (int(rx) - 120) + 240 * i, yy + ry - (int(ry) - 120)).clip(0, 255)
    white = lit.min(2)
    lit = .6 * white[..., None] + 1.3 * (lit.max(2) - white)[..., None] * GREEN
    cover = np.clip((92.3 - q) * F / 4 + .5, 0, 1)
    r = lambda z: cv2.resize(z, (N // 4, N // 4), interpolation=cv2.INTER_AREA)
    return r(still), r(lit), r(cover)[..., None]


# The corner, in panel pixels: Layout::radio.
RX, RY, RW, RH = 118, 728, 256, 198
KNOBS = ((0, 223, 1583), (2, 447, 1583))
face = o.copy()
glow = np.zeros_like(o)
for i, x, y in KNOBS:
    still, lit, cover = small_knob(i)
    q = (slice(y - 120, y + 120), slice(x - 120, x + 120))
    d = np.hypot(*np.meshgrid(np.arange(240) + .5 - 120, np.arange(240) + .5 - 125))
    face[q] *= (1 - .62 * np.exp(-np.maximum(d - 90, 0) / 9))[..., None]
    face[q] += cover * (still - face[q])
    inner = np.hypot(*np.meshgrid(np.arange(240) + .5 - 120, np.arange(240) + .5 - 120)) < 112
    glow[q] = np.where(inner[..., None], lit, glow[q])
text(face, "RADIO", 335, 1469, 43, 1, 108)
text(face, "MIX", 223, 1727, 28, 1, 118)
text(face, "FILTER", 447, 1727, 28, 1, 118)
q = (slice((RY - 34) * 2, (RY - 34 + RH) * 2), slice((RX - 69) * 2, (RX - 69 + RW) * 2))
save("radio.png", face[q], [cv2.IMWRITE_PNG_COMPRESSION, 9])
save("radio-lit.jpg", glow[q], JPG)

# ---- Wobble's lit ring still had the old Mono, Stereo and Wide on it: use the top half's light there.
part = rings[:, 3 * 480:4 * 480]
yy, xx = np.mgrid[0:480, 0:480].astype(np.float32)
mx, my = 2 * (1443.4 - (1443 - 120)) + .5, 2 * (574.3 - (574 - 120)) + .5
r = np.hypot(xx - mx, yy - my)
flip = cv2.remap(part, xx, (2 * my - yy).astype(np.float32), cv2.INTER_LINEAR, borderMode=cv2.BORDER_REFLECT)
k = (smooth(181, 184, r) * smooth(40, 80, yy - my))[..., None]
part += k * (flip - part)

panel_full[VY:VY + H, VX:VX + W] = o
save("panel.jpg", panel_full, JPG)
save("rings.jpg", rings, JPG)
