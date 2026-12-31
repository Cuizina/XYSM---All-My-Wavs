#!/usr/bin/env python3
"""Makes the pictures for Fkr Upr 1.1 (Formant look and unlock scene) from Tommy's design.

Run once from the fkr-upr folder:  python3 tools/prepare-formant-art.py
Needs Pillow, numpy and the Inter font (Inter-SemiBold.otf, Inter-Regular.otf).
Everything here follows the approved pictures and video: project files
fkr-upr/idea-formant-9.png and fkr-upr/idea-unlock-scene-6.mp4 (scripts in idea-source/).

Writes into Resources/ and Source/SceneData.h:
  panel.png    the face without knobs and their old names, ALL MY WAVS in gray (art pixels)
  knobs.png    the three original knobs side by side (320 x 320 each), old names removed
  labels.png   LAYERS / DRIVE / WIDTH, see-through, panel pixels (rows labelsTop..)
  formant.png  FORMANT word, ticks and groove, see-through
  thumb.png    the slider's handle with its shadow
  clean.png    the logo area wiped clean (smooth panel colour; grain is added in the plugin)
  wipe.png     for each pixel of the logo area, when the squeegee first passes (ms, red*256+green)
               and how much of the pixel it takes then (blue); wipe2.png: when the rest goes
  bar.png, bartext.png, check.png, checkgreen.png   the search bar, 2x
"""
import math, os, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
RES = os.path.join(ROOT, 'Resources')
FONTS = [p for p in ['/usr/share/fonts/opentype/inter/', '/Library/Fonts/', os.path.expanduser('~/Library/Fonts/')] if os.path.exists(os.path.join(p, 'Inter-SemiBold.otf'))]
FONT = FONTS[0] if FONTS else sys.exit('Inter font not found')

OFF = 36                      # panel (view) pixel = art pixel - 36
VW, VH = 1327, 1028
art = Image.open(os.path.join(RES, 'design.png')).convert('RGB')
A = np.array(art).astype(np.float32)
AH, AW = A.shape[:2]

# ---------------------------------------------------------------- knobs and names
old_centres = [(291, 838), (697, 839), (1106, 838)]     # art pixels
R = 158
label_boxes_view = [(176, 566, 340, 658), (585, 566, 745, 658), (980, 566, 1170, 658)]

def erase_labels(img_arr):
    a = img_arr
    view = a[OFF:OFF + VH, OFF:OFF + VW]
    bg = np.median(view[560:660, 20:120].reshape(-1, 3), axis=0)
    rng = np.random.default_rng(1)
    for x0, y0, x1, y1 in label_boxes_view:
        reg = view[y0:y1, x0:x1]
        m = np.ones(reg.shape[:2], bool); m[:4, :] = m[-4:, :] = m[:, :4] = m[:, -4:] = False
        k = np.array(Image.fromarray((m * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(3)))[..., None] / 255.0
        noise = rng.normal(0, 1.2, reg.shape)
        view[y0:y1, x0:x1] = reg * (1 - k) + (bg + noise) * k
    return a

# knobs strip: original knob surroundings, old names taken out
K = erase_labels(A.copy())
strip = np.zeros((320, 960, 3), np.float32)
for i, (cx, cy) in enumerate(old_centres):
    strip[:, i * 320:(i + 1) * 320] = K[cy - 160:cy + 160, cx - 160:cx + 160]
Image.fromarray(np.clip(strip + 0.5, 0, 255).astype(np.uint8)).save(os.path.join(RES, 'knobs.png'), optimize=True)

# panel: knobs removed (as knobs.py did), names removed, gray mark
P = A.copy()
mask = Image.new('L', (AW, AH), 0); md = ImageDraw.Draw(mask)
for cx, cy in old_centres:
    md.ellipse([cx - R - 6, cy - R - 6, cx + R + 6, cy + R + 6], fill=255)
m = np.array(mask) > 0
rows = np.arange(AH)[:, None]
sel = (~m) & (rows > 640 + OFF) & (rows < 1000 + OFF) & (np.arange(AW)[None, :] >= OFF) & (np.arange(AW)[None, :] < OFF + VW)
fillc = np.median(P[sel], axis=0)
soft = np.array(mask.filter(ImageFilter.GaussianBlur(4))).astype(np.float32)[..., None] / 255
P = P * (1 - soft) + fillc * soft
P = erase_labels(P)
mark = np.array(Image.open(os.path.join(HERE, 'mark-gray.png')).convert('RGB')).astype(np.float32)
P[OFF + 950:OFF + 950 + mark.shape[0], OFF + 1110:OFF + 1110 + mark.shape[1]] = mark
Image.fromarray(np.clip(P + 0.5, 0, 255).astype(np.uint8)).save(os.path.join(RES, 'panel.png'), optimize=True)

# names (labels.py), drawn see-through
S = 4
LT, LB = 600, 660                      # panel rows kept
lay = Image.new('RGBA', (VW * S, (LB - LT) * S), (0, 0, 0, 0)); d = ImageDraw.Draw(lay)
font = ImageFont.truetype(FONT + 'Inter-SemiBold.otf', 25 * S)
for word, cx, col in [('LAYERS', 255, (220, 34, 242)), ('DRIVE', 661, (26, 250, 250)), ('WIDTH', 1070, (33, 238, 14))]:
    sp = 6 * S; ws = [d.textlength(c, font=font) for c in word]; tot = sum(ws) + sp * (len(word) - 1)
    x = cx * S - tot / 2
    for c, w in zip(word, ws):
        d.text((x, (617 - LT) * S), c, font=font, fill=col + (255,)); x += w + sp
lay.resize((VW, LB - LT), Image.LANCZOS).save(os.path.join(RES, 'labels.png'), optimize=True)

# ---------------------------------------------------------------- Formant slider (draw.py)
GRAY = (160, 160, 160)
Lr = 284 * 0.8 * 1.1; FCX = 665; x0f, x1f = FCX - Lr / 2, FCX + Lr / 2; TY = 962; TRACK = 12; TW, TH = 26, 42
OX, OY, CW, CH = 500, 870, 330, 140
sc = lambda v, o: int(round((v - o) * S))
st = Image.new('RGBA', (CW * S, CH * S), (0, 0, 0, 0)); d = ImageDraw.Draw(st)
fontf = ImageFont.truetype(FONT + 'Inter-SemiBold.otf', 25 * S)
ws = [d.textlength(c, font=fontf) for c in 'FORMANT']; sp = 6 * S; tot = sum(ws) + sp * 6
lx = sc((x0f + x1f) / 2, OX) - tot / 2
for c, w in zip('FORMANT', ws):
    d.text((lx, sc(TY - 72, OY)), c, font=fontf, fill=GRAY + (255,)); lx += w + sp
for i in range(11):
    x = x0f + 10 + (x1f - x0f - 20) * i / 10; lg = i == 5
    for ya, yb in ((TY - 30, TY - 20 + (0 if lg else 2)), (TY + 20 - (0 if lg else 2), TY + 30)):
        d.rounded_rectangle([sc(x - 1.2, OX), sc(ya, OY), sc(x + 1.2, OX), sc(yb, OY)], radius=S, fill=GRAY + (255,))
d.rounded_rectangle([sc(x0f - 2, OX), sc(TY - TRACK / 2 - 2, OY), sc(x1f + 2, OX), sc(TY + TRACK / 2 + 2, OY)], radius=(TRACK / 2 + 2) * S, fill=(52, 52, 52, 255))
d.rounded_rectangle([sc(x0f, OX), sc(TY - TRACK / 2, OY), sc(x1f, OX), sc(TY + TRACK / 2, OY)], radius=TRACK / 2 * S, fill=(8, 8, 8, 255))
st.resize((CW, CH), Image.LANCZOS).save(os.path.join(RES, 'formant.png'), optimize=True)

# handle with its shadow, 2x, centred in a 60 x 80 panel-pixel box
HB_W, HB_H, T2 = 60, 80, 2
hb = Image.new('RGBA', (HB_W * S, HB_H * S), (0, 0, 0, 0))
hx, hy = HB_W / 2, HB_H / 2
sh = Image.new('RGBA', hb.size, (0, 0, 0, 0))
ImageDraw.Draw(sh).rounded_rectangle([int((hx - TW / 2 + 2) * S), int((hy - TH / 2 + 4) * S), int((hx + TW / 2 + 2) * S), int((hy + TH / 2 + 5) * S)], radius=5 * S, fill=(0, 0, 0, 200))
sh = sh.resize((HB_W, HB_H), Image.LANCZOS).filter(ImageFilter.GaussianBlur(3)).resize(hb.size, Image.BICUBIC)
hb.alpha_composite(sh)
th = Image.new('RGBA', (TW * S, TH * S), (0, 0, 0, 0)); td = ImageDraw.Draw(th)
for py in range(th.height):
    t = py / th.height; v = int(78 - 50 * t) if t < 0.5 else int(28 + 12 * (t - 0.5))
    td.line([(0, py), (th.width, py)], fill=(v, v, v, 255))
tm = Image.new('L', th.size, 0); ImageDraw.Draw(tm).rounded_rectangle([0, 0, th.width - 1, th.height - 1], radius=5 * S, fill=255)
rim = Image.new('RGBA', th.size, (0, 0, 0, 0)); rd = ImageDraw.Draw(rim)
rd.rounded_rectangle([0, 0, th.width - 1, th.height - 1], radius=5 * S, outline=(120, 120, 120, 255), width=int(1.2 * S))
rd.line([(4 * S, 1.5 * S), (th.width - 4 * S, 1.5 * S)], fill=(170, 170, 170, 255), width=S)
rd.rounded_rectangle([int((TW / 2 - 1.6) * S), int((TH / 2 - 11) * S), int((TW / 2 + 1.6) * S), int((TH / 2 + 11) * S)], radius=int(1.6 * S), fill=GRAY + (255,))
th.alpha_composite(rim)
th.putalpha(Image.fromarray(np.minimum(np.array(th.split()[3]), np.array(tm))))
hb.alpha_composite(th, (int((hx - TW / 2) * S), int((hy - TH / 2) * S)))
hb.resize((HB_W * T2, HB_H * T2), Image.LANCZOS).save(os.path.join(RES, 'thumb.png'), optimize=True)

# ---------------------------------------------------------------- scene: clean logo area
LOGO_ROWS = 673
view = P[OFF:OFF + VH, OFF:OFF + VW]
Lm = view.mean(2)
med = float(np.median(Lm[300:500, 20:80]))
clean = np.array(Image.fromarray(np.clip(view, 0, med + 1).astype(np.uint8)).filter(ImageFilter.GaussianBlur(30))).astype(np.float32)
clean = np.maximum(clean, med - 1.5)[:LOGO_ROWS]
Image.fromarray(np.clip(clean + 0.5, 0, 255).astype(np.uint8)).save(os.path.join(RES, 'clean.png'), optimize=True)

# ---------------------------------------------------------------- scene: squeegee timing map
xl, xr = 40, 1320; dy_, sp_, a0, nstr = 70, 75, 30, 5
pts = []
def line(x0, y0, x1, y1, n=400):
    for i in range(n): pts.append((x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n))
def turn(x, y0, y1, side, n=60, rx=45):
    cy = (y0 + y1) / 2; ry = (y1 - y0) / 2
    for i in range(n + 1):
        t = math.pi * i / n
        pts.append((x + side * rx * math.sin(t), cy - ry * math.cos(t)))
y = a0
for k in range(nstr):
    x0, x1 = (xr, xl) if k % 2 == 0 else (xl, xr)
    line(x0, y, x1, y + dy_); y += dy_
    if k < nstr - 1: turn(x1, y, y + sp_, -1 if k % 2 == 0 else 1); y += sp_
pts = np.array(pts)
seg = np.r_[0, np.cumsum(np.hypot(*np.diff(pts, axis=0).T))]
total = seg[-1]
HOLD0, MOVE, PAUSE = 0.8, 0.62, 0.28
UNIT_B = [0.0] + [float(seg[min(k * (400 + 61) + 399, len(seg) - 1)]) for k in range(nstr)]
UNIT_B[-1] = float(total)
ss = lambda t: t * t * (3 - 2 * t)
def s_at(t):
    u = t - HOLD0
    if u <= 0: return 0.0
    for k in range(nstr):
        if u < MOVE:
            v = u / MOVE; v = 0.35 * v + 0.65 * ss(v)
            return UNIT_B[k] + (UNIT_B[k + 1] - UNIT_B[k]) * v
        u -= MOVE
        if k < nstr - 1:
            if u < PAUSE: return UNIT_B[k + 1]
            u -= PAUSE
    return float(total)
WEND = HOLD0 + nstr * MOVE + (nstr - 1) * PAUSE
# time at which the blade reaches each point of the path
ts = np.arange(0, WEND + 0.001, 1 / 2000.0)
sv = np.array([s_at(t) for t in ts])
pt_time = np.interp(seg, sv, ts)            # sv rises; flat parts are the pauses
blade = 232.0
G = 4                                        # work at 4x: 16 samples per pixel
NEVER = 1.0e9
Tm = np.full((LOGO_ROWS * G, VW * G), NEVER, np.float32)
for i in range(len(pts)):
    x, y = pts[i]; j = min(i + 1, len(pts) - 1)
    dx, dy = pts[j] - pts[max(i - 1, 0)]; n = math.hypot(dx, dy) or 1
    tx_, ty_ = dx / n, dy / n
    bx, by = -ty_ + 0.08 * tx_, tx_ + 0.08 * ty_; nb = math.hypot(bx, by); bx, by = bx / nb, by / nb; h = blade / 2
    p0 = (G * (x - bx * h), G * (y - by * h)); p1 = (G * (x + bx * h), G * (y + by * h))
    bx0 = int(max(0, min(p0[0], p1[0]) - 20)); bx1 = int(min(VW * G, max(p0[0], p1[0]) + 20))
    by0 = int(max(0, min(p0[1], p1[1]) - 20)); by1 = int(min(LOGO_ROWS * G, max(p0[1], p1[1]) + 20))
    if bx1 <= bx0 or by1 <= by0: continue
    im = Image.new('L', (bx1 - bx0, by1 - by0), 0)
    ImageDraw.Draw(im).line([(p0[0] - bx0, p0[1] - by0), (p1[0] - bx0, p1[1] - by0)], fill=255, width=7 * G)
    hit = np.array(im) > 0
    reg = Tm[by0:by1, bx0:bx1]
    reg[hit & (reg == NEVER)] = pt_time[i] * 1000.0
Tm = np.where(Tm == NEVER, WEND * 1000.0, Tm)          # the far left edge: gone when the wipe ends
T4 = Tm.reshape(LOGO_ROWS, G, VW, G).transpose(0, 2, 1, 3).reshape(LOGO_ROWS, VW, G * G)
t1 = T4.min(axis=2)
first = T4 <= (t1[..., None] + 25.0)
share = first.sum(axis=2) / float(G * G)
T1 = np.where(first, T4, 0).sum(axis=2) / first.sum(axis=2)
rest = ~first
Tlater = np.where(rest.any(axis=2), np.where(rest, T4, 0).sum(axis=2) / np.maximum(rest.sum(axis=2), 1), T1)
def save16(arr, extra, name):
    v = np.clip(np.round(arr), 0, 65535).astype(np.uint32)
    rgb = np.zeros((LOGO_ROWS, VW, 3), np.uint8)
    rgb[..., 0] = v >> 8; rgb[..., 1] = v & 255; rgb[..., 2] = extra
    Image.fromarray(rgb).save(os.path.join(RES, name), optimize=True)
save16(T1, np.round(share * 255).astype(np.uint8), 'wipe.png')
save16(Tlater, 0, 'wipe2.png')

# ---------------------------------------------------------------- scene: search bar (2x)
BW, BH, PAD = 600, 70, 40
fs = ImageFont.truetype(FONT + 'Inter-Regular.otf', 28 * S)
GREEN = (33, 238, 14)
w, h = (BW + 2 * PAD) * S, (BH + 2 * PAD) * S
bar = Image.new('RGBA', (w, h), (0, 0, 0, 0))
sh = Image.new('RGBA', (w, h), (0, 0, 0, 0))
ImageDraw.Draw(sh).rounded_rectangle([PAD * S, (PAD + 6) * S, (PAD + BW) * S, (PAD + BH + 6) * S], radius=BH // 2 * S, fill=(0, 0, 0, 170))
bar.alpha_composite(sh.filter(ImageFilter.GaussianBlur(10 * S)))
d = ImageDraw.Draw(bar)
d.rounded_rectangle([PAD * S, PAD * S, (PAD + BW) * S, (PAD + BH) * S], radius=BH // 2 * S, fill=(30, 30, 30, 255), outline=(78, 78, 78, 255), width=int(1.5 * S))
mx, my = PAD + 38, PAD + BH / 2
d.ellipse([(mx - 10) * S, (my - 11) * S, (mx + 8) * S, (my + 7) * S], outline=(120, 120, 120, 255), width=int(2.6 * S))
d.line([((mx + 5.5) * S, (my + 4.5) * S), ((mx + 13) * S, (my + 12) * S)], fill=(120, 120, 120, 255), width=int(2.8 * S))
B2 = 2
bar.resize(((BW + 2 * PAD) * B2, (BH + 2 * PAD) * B2), Image.LANCZOS).save(os.path.join(RES, 'bar.png'), optimize=True)

word = 'create formant'
TX0 = PAD + 66
tw = int(d.textlength(word, font=fs) / S) + 8
txt = Image.new('RGBA', (tw * S, BH * S), (0, 0, 0, 0))
ImageDraw.Draw(txt).text((0, BH / 2 * S), word, font=fs, fill=(214, 214, 214, 255), anchor='lm')
txt.resize((tw * B2, BH * B2), Image.LANCZOS).save(os.path.join(RES, 'bartext.png'), optimize=True)
widths = [ImageDraw.Draw(txt).textlength(word[:i], font=fs) / S for i in range(len(word) + 1)]

def check(green):
    CB = 70
    im = Image.new('RGBA', (CB * S, CB * S), (0, 0, 0, 0))
    kx = ky = CB / 2
    pts_ = [((kx - 11) * S, (ky + 1) * S), ((kx - 3) * S, (ky + 9) * S), ((kx + 13) * S, (ky - 9) * S)]
    col = GREEN if green else (120, 120, 120)
    if green:
        gl = Image.new('RGBA', im.size, (0, 0, 0, 0)); gd = ImageDraw.Draw(gl)
        gd.line(pts_, fill=GREEN + (255,), width=int(12 * S), joint='curve')
        gd.ellipse([(kx - 26) * S, (ky - 26) * S, (kx + 26) * S, (ky + 26) * S], fill=GREEN + (95,))
        im.alpha_composite(gl.filter(ImageFilter.GaussianBlur(9 * S)))
    dd = ImageDraw.Draw(im)
    dd.line(pts_, fill=col + (255,), width=int(4 * S), joint='curve')
    for p_ in (pts_[0], pts_[2]):
        r = 2 * S; dd.ellipse([p_[0] - r, p_[1] - r, p_[0] + r, p_[1] + r], fill=col + (255,))
    return im.resize((CB * B2, CB * B2), Image.LANCZOS)
check(False).save(os.path.join(RES, 'check.png'), optimize=True)
check(True).save(os.path.join(RES, 'checkgreen.png'), optimize=True)

# ---------------------------------------------------------------- timing, as in the approved video
import random
random.seed(7)
T_POP = WEND + 0.5
T_TYPE = T_POP + 2.3
times = []; t = T_TYPE
for ch in word:
    times.append(t); t += 0.075 + random.random() * 0.07 + (0.12 if ch == ' ' else 0)
T_TYPED = t

with open(os.path.join(ROOT, 'Source', 'SceneData.h'), 'w') as f:
    f.write('#pragma once\n// Made by tools/prepare-formant-art.py. Panel pixels unless noted.\n\nnamespace SceneData\n{\n')
    f.write(f'    constexpr int labelsTop = {LT};\n')
    f.write(f'    constexpr int formantX = {OX}, formantY = {OY};\n')
    f.write(f'    constexpr float trackLeft = {x0f:.3f}f, trackRight = {x1f:.3f}f, trackY = {TY}.0f, trackHeight = {TRACK}.0f;\n')
    f.write(f'    constexpr float thumbBoxW = {HB_W}.0f, thumbBoxH = {HB_H}.0f, thumbDetail = {T2}.0f;\n')
    f.write(f'    constexpr int logoRows = {LOGO_ROWS};\n')
    f.write(f'    constexpr float wipeEnd = {WEND:.4f}f;\n')
    f.write(f'    constexpr float searchW = {BW}.0f, searchH = {BH}.0f, searchPad = {PAD}.0f, searchCentreX = 664.0f, searchCentreY = 330.0f, searchDetail = {B2}.0f;\n')
    f.write(f'    constexpr float textX = {TX0}.0f, checkX = {PAD + BW - 46}.0f, checkBox = 70.0f;\n')
    f.write('    constexpr const char* word = "create formant";\n')
    f.write('    constexpr float letterRight[] = { ' + ', '.join(f'{v:.2f}f' for v in widths) + ' };\n')
    f.write('    constexpr float letterTime[] = { ' + ', '.join(f'{v:.4f}f' for v in times) + ' };\n')
    f.write(f'    constexpr float popTime = {T_POP:.4f}f, typeStart = {T_TYPE:.4f}f, typed = {T_TYPED:.4f}f;\n')
    f.write('}\n')
print('done; wipe ends', WEND, 'typed', T_TYPED)
