"""Lifts the four blue ghosts off the panel, so the plug-in can fade them in with Wet,
add them one by one with Feedback and turn them into smoke with Reverb.

split(panel) gives three pictures:
  the panel without the blue ghosts (the main ghost keeps its glow),
  ghosts: the four of them side by side on black, nearest first, at the panel's size,
  smoke:  one row per ghost, one column per step of Reverb (STEPS), at half that size.
Adding the four ghosts to the panel gives the original picture again.
GhostTrail.h has the same BOX and STEPS.
"""
import cv2
import numpy as np
from scipy.ndimage import distance_transform_edt

BOX = (690, 150, 1230, 680)                                    # design pixels, around all the blue
STEPS = (0.12, 0.25, 0.40, 0.55, 0.70, 0.85, 1.0)
SIZES = (1, 0.72, 0.52, 0.42)                                  # of each ghost, next to the nearest

# Outlines in panel pixels from ORIGIN. Each blue ghost's covers more than the ghost where
# there is only black, and follows it closely where another one is behind.
ORIGIN = (1400, 420)
MAIN = [(-900,208), (0,208), (20,218), (50,240), (80,262), (95,285), (108,297), (122,301), (135,314),
    (150,333), (163,355), (178,370), (186,385), (190,405), (190,425), (187,445), (178,460), (165,467),
    (153,469), (154,490), (158,510), (165,524), (180,534), (188,532), (187,515), (196,503), (204,498),
    (215,496), (232,494), (245,487), (251,475), (249,460), (243,449), (232,443), (216,441), (232,437),
    (247,440), (259,450), (265,468), (262,487), (250,500), (235,507), (220,516), (208,528), (203,542),
    (206,556), (214,573), (219,590), (220,610), (219,630), (213,648), (202,667), (188,688), (170,704),
    (152,715), (180,717), (210,722), (240,731), (270,742), (300,757), (330,790), (334,1400), (-900,1400)]
GHOST_1 = [(60,-40), (200,60), (300,90), (375,150), (415,196), (428,211), (442,225), (450,245), (462,258),
    (469,280), (468,298), (460,316), (478,308), (495,307), (508,316), (514,331), (509,347), (494,356),
    (462,357), (476,370), (482,390), (483,412), (478,438), (464,460), (446,474), (480,474), (515,483),
    (540,501), (553,522), (554,540), (550,556), (556,572), (590,625), (630,665), (700,645), (900,680),
    (900,900), (60,900)]
GHOST_2 = [(60,-400), (585,-400), (585,95), (560,112), (600,139), (622,164), (632,166), (642,184), (650,196),
    (654,212), (650,228), (641,243), (650,258), (657,275), (659,292), (654,312), (640,330), (625,338),
    (660,333), (695,344), (715,366), (720,388), (745,398), (790,430), (940,425), (940,900), (60,900)]
GHOST_3 = [(60,-500), (720,-500), (722,72), (755,95), (764,108), (774,128), (775,142), (768,158), (778,177),
    (779,196), (770,214), (757,222), (790,220), (812,236), (824,258), (819,276), (808,285), (830,310),
    (930,310), (940,900), (60,900)]


def outline(points, shape, soft):
    mask = np.zeros(shape, np.uint8)
    corners = np.round((np.array(points, np.float32) + ORIGIN) * 16).astype(np.int32)
    cv2.fillPoly(mask, [corners], 255, cv2.LINE_AA, 4)
    mask = mask.astype(np.float32) / 255
    return cv2.GaussianBlur(mask, (0, 0), soft) if soft else mask


def lift(panel):
    """The panel without the blue ghosts, the four ghosts, and what the main ghost covers."""
    shape = panel.shape[:2]
    y, x = np.mgrid[0:shape[0], 0:shape[1]]
    x, y = x - ORIGIN[0], y - ORIGIN[1]
    main, solid = outline(MAIN, shape, 0.9), outline(MAIN, shape, 0) > 0.5

    # The main ghost's glow, measured where there is only black behind it.
    away = distance_transform_edt(~solid)
    black = ((x > 195) & (x < 225) & (y > 672) & (y < 712)) | ((x > 5) & (x < 75) & (y > 120) & (y < 260))
    n = np.arange(60)
    rings = [panel[black & (away.astype(int) == i) & ~solid] for i in n]
    known = [i for i in n if len(rings[i]) > 5]
    glow = np.zeros(panel.shape, np.float32)
    for c in range(3):
        fall = np.minimum.accumulate(np.interp(n, known, [np.median(rings[i][:, c]) for i in known]))
        fall = np.maximum(fall - fall[45], 0) * np.clip((45 - n) / 10, 0, 1)
        glow[..., c] = np.interp(away, n, fall)
    clean = np.minimum(panel, glow + np.array([2.6, 0.6, 0.8], np.float32))

    where = ((x >= 70) & (y >= 2) & (y < 860) & (x < 960)).astype(np.float32)
    where = cv2.GaussianBlur(where, (0, 0), 1.5) * np.clip((x - 78) / 8, 0, 1)
    blue = (panel - clean) * ((1 - main) * where)[..., None].astype(np.float32)
    ghosts, rest = [], np.ones(shape, np.float32)
    for points in (GHOST_1, GHOST_2, GHOST_3):
        mask = outline(points, shape, 1.2)
        ghosts.append(blue * (rest * mask)[..., None])
        rest = rest * (1 - mask)
    ghosts.append(blue * rest[..., None])
    return panel - blue, ghosts, main


def make_smoke(ghosts, covered, behind):
    """Softer and softer edges, then drifting apart along the swirls of a still wind."""
    h, w = covered.shape
    rng = np.random.default_rng(7)

    def noise(scale):
        n = rng.standard_normal((h // 2 + 80, w // 2 + 80)).astype(np.float32)
        n = cv2.GaussianBlur(n, (0, 0), scale / 2)[40:40 + h // 2, 40:40 + w // 2]
        return cv2.resize((n - n.mean()) / n.std(), (w, h), interpolation=cv2.INTER_CUBIC)

    down, right = np.gradient(30 * noise(30) + 9 * noise(11))
    wind_x, wind_y = down, -right
    speed = np.sqrt((wind_x ** 2 + wind_y ** 2).mean())
    wind_x, wind_y = wind_x / speed + 0.25, wind_y / speed - 0.45     # it also rises a little
    thick = noise(16) * 0.6 + noise(6) * 0.4
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    seen = 1 - covered
    show = seen * behind * np.clip(np.minimum.reduce([xx, w - 1 - xx, yy, h - 1 - yy]) / 20, 0, 1)

    def soften(a, by):      # without darkening next to the main ghost
        near = np.maximum(cv2.GaussianBlur(seen, (0, 0), by), 0.25)[..., None]
        return cv2.GaussianBlur(a * seen[..., None], (0, 0), by) / near

    rows = []
    for ghost, size in zip(ghosts, SIZES):
        row = []
        for r in STEPS:
            a = soften(ghost, (min(r / 0.12, 1) + 4.5 * r ** 1.2) * size ** 0.7)
            q = max(0, (r - 0.12) / 0.88)
            reach = 36 * q ** 1.15 * size ** 0.6
            if reach > 0:
                px, py, total, weights = xx.copy(), yy.copy(), np.zeros_like(a), 0
                for k in range(28):
                    weight = 1 - 0.6 * k / 28
                    total += weight * cv2.remap(a, px, py, cv2.INTER_LINEAR, borderValue=0)
                    weights += weight
                    ux, uy = (cv2.remap(v, px, py, cv2.INTER_LINEAR, borderMode=cv2.BORDER_REPLICATE) for v in (wind_x, wind_y))
                    px, py = px - ux * reach / 28, py - uy * reach / 28
                a = total / weights * (1 - 0.3 * q) + a * 0.3 * q
                a *= np.exp(0.3 * q * thick - 0.04)[..., None]
            row.append(a * (1 + 0.22 * r) * show[..., None])
        rows.append(np.hstack(row))
    return np.vstack(rows)


def split(panel):
    base, ghosts, main = lift(panel)
    x0, y0, x1, y1 = (2 * v for v in BOX)
    crop = [g[y0:y1, x0:x1] for g in ghosts]
    half = lambda a: cv2.resize(a, None, fx=0.5, fy=0.5, interpolation=cv2.INTER_AREA)
    behind = 1 - np.clip(half(base[y0:y1, x0:x1]).max(-1) / 200, 0, 1)      # the title is in front
    behind[70:] = 1
    return base, np.hstack(crop), make_smoke([half(g) for g in crop], half(main[y0:y1, x0:x1]), behind)
