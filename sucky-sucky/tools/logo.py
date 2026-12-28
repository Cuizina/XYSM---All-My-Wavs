"""Draws Resources/logo.png: SUCKY in inflated bubble letters, on nothing. Needs numpy, scipy, Pillow.
Usage: python3 tools/logo.py Resources/logo.png

Every letter is made of straight lines and parts of ellipses, all by the same rules: the same
fatness (a little more at the bottom), the same rounding where strokes meet, the same outline.
The shine comes from real balloon shapes: the skin is blown up inside each outline."""
import sys
import numpy as np
from PIL import Image
from scipy.ndimage import distance_transform_edt, gaussian_filter, zoom
from scipy.sparse import coo_matrix
from scipy.sparse.linalg import splu

W, H, AA = 2000, 1000, 2                    # finished size, and how much finer it is drawn
PAD = 50                                    # room around it for the letters' shadows, cut off at the end
UNIT = 540                                  # pixels per letter size, in the finished picture
FAT, HEAVY, WEB = .148, .10, .025           # half a stroke, how much fatter at the bottom, rounding in the corners
THIN, THICK = 9, 15                         # outlines: between letters, and around the whole word

rgb = lambda s: np.array([int(s[i:i + 2], 16) for i in (0, 2, 4)], np.float32) / 255
DEEP, DARK, BODY, GLOW, PALE, WHITE, LINE = map(rgb, ("b93a74", "e06a9d", "f897bf", "ffa6cd", "ffcfe2", "ffffff", "94255a"))


def line(x0, y0, x1, y1): t = np.linspace(0, 1, 400)[:, None]; return np.array([x0, y0]) * (1 - t) + np.array([x1, y1]) * t
def arc(cx, cy, rx, ry, a, b): t = np.radians(np.linspace(a, b, 700)); return np.stack([cx + rx * np.cos(t), cy + ry * np.sin(t)], 1)


def bend(a, b, c): t = np.linspace(0, 1, 700)[:, None]; return np.array(a) * (1 - t) ** 2 + np.array(b) * 2 * t * (1 - t) + np.array(c) * t ** 2


S = [arc(0, -.215, .215, .215, -38, -270), arc(0, .215, .225, .215, -90, 142)]
U = [line(-.205, -.42, -.205, .20), arc(0, .20, .205, .22, 180, 0), line(.205, .20, .205, -.42)]
C = [arc(.02, 0, .235, .42, -68, -318)]
K = [line(-.235, -.42, -.235, .42), bend((.235, -.42), (.09, -.10), (-.12, 0)), bend((-.12, 0), (.10, .08), (.25, .42))]
Y = [line(-.225, -.42, -.225, -.22), arc(0, -.22, .225, .25, 180, 0), line(.225, -.22, .225, -.42), line(0, .03, 0, .42)]
#          strokes, centre x, y, turn, size, fatness, rounding in the corners; from back to front. The K has three strokes in
#          the middle, so they are slimmer. The thick side of the C sits in the middle, where the skin is pinched.
LETTERS = [(S, 266, 506, -6, 1.06, 1, 1), (Y, 1722, 506, 5, 1.04, .96, 2.5), (K, 1392, 500, -2, 1.05, .86, 1), (U, 660, 512, 4, 1.04, 1, 1), (C, 1066, 494, -4, 1.12, 1, 1)]
WEAVE = 2, 1, 520                           # after letter 2 (K), letter 1 (Y) is drawn again below this height, so its foot lies over the K

yy, xx = np.mgrid[0:(H + 2 * PAD) * AA, 0:(W + 2 * PAD) * AA].astype(np.float32) / AA - PAD
soft = lambda a, b, t: np.clip((t - a) / (b - a), 0, 1) ** 2 * (3 - 2 * np.clip((t - a) / (b - a), 0, 1))
unit = lambda v: np.array(v, np.float32) / np.linalg.norm(v)


def outside(mask):
    """Distance to the shape in finished pixels, negative inside, without steps."""
    d = distance_transform_edt(~mask) - distance_transform_edt(mask)
    return gaussian_filter(d.astype(np.float32), 1.2 * AA) / AA


def balloon(mask):
    """The height of a skin blown up inside the outline: solves for even pressure, then rounds it."""
    index = -np.ones(mask.shape, int); index[mask] = np.arange(mask.sum()); n = mask.sum()
    rows, cols = [np.arange(n)], [np.arange(n)]; vals = [np.full(n, 4.0)]
    for axis, step in ((0, 1), (0, -1), (1, 1), (1, -1)):
        other = np.roll(index, step, axis)[mask]; ok = other >= 0
        rows.append(np.arange(n)[ok]); cols.append(other[ok]); vals.append(np.full(ok.sum(), -1.0))
    u = np.zeros(mask.shape); u[mask] = splu(coo_matrix((np.concatenate(vals), (np.concatenate(rows), np.concatenate(cols)))).tocsc()).solve(np.full(n, 2.0))
    return u


def shape(strokes, cx, cy, turn, size, thick, corners):
    a = np.radians(turn); m = np.array([[np.cos(a), np.sin(a)], [-np.sin(a), np.cos(a)]])
    mid = np.concatenate(strokes); fat = FAT * thick * (1 + HEAVY * mid[:, 1] / .42)
    mid = mid @ m * UNIT * size + [cx, cy]; fat = fat * UNIT * size
    (x0, y0), (x1, y1) = ((mid.min(0) - 160 + PAD) * AA).astype(int), ((mid.max(0) + 160 + PAD) * AA).astype(int)
    assert x0 >= 0 and y0 >= 0 and x1 <= xx.shape[1] and y1 <= xx.shape[0], 'a letter comes too close to the edge'
    box = np.s_[y0:y1, x0:x1]
    d = np.full(xx[box].shape, 1e9, np.float32)
    for (px, py), r in zip(mid[::7], fat[::7]): np.minimum(d, np.hypot(xx[box] - px, yy[box] - py) - r, out=d)
    web = WEB * corners * UNIT * size                 # fill the sharp inner corners: grow, then shrink again
    d = outside(outside(d < web) < -web)
    z = zoom(balloon(d[::4, ::4] < 0) * (4 / AA) ** 2, 4, order=3)[:d.shape[0], :d.shape[1]]
    z = np.sqrt(gaussian_filter(np.maximum(np.pad(z, [(0, a - b) for a, b in zip(d.shape, z.shape)]), 0), 3 * AA))
    return box, d, z


def paint(box, d, z, below):
    """One letter: its shadow on what lies under it, its outline, its skin."""
    global colour, alpha
    part = yy[box] >= below
    c, a = colour[box], alpha[box]
    cover = np.clip(.5 - (d - THIN) * AA, 0, 1)
    cast = (gaussian_filter(np.roll(cover, (9 * AA, 5 * AA), (0, 1)), 11 * AA) * .5 * part * a)[..., None]
    c = c * (1 - cast) + LINE * cast
    edge = (cover * part)[..., None]; c = c * (1 - edge) + LINE * edge; a = a * (1 - edge[..., 0]) + edge[..., 0]

    gy, gx = np.gradient(z, 1 / AA); n = np.stack([-gx, -gy, np.full_like(z, .8)], -1); n /= np.linalg.norm(n, axis=-1, keepdims=True)
    lit = n @ unit([-.38, -.70, .60])
    skin = DEEP + (DARK - DEEP) * soft(-.65, -.05, lit)[..., None]
    skin += (BODY - skin) * soft(-.15, .60, lit)[..., None]
    skin += (PALE - skin) * (soft(.55, 1.0, lit) * .85)[..., None]
    skin += (GLOW - skin) * (soft(.62, .98, n @ unit([.40, .84, .36])) * .55)[..., None]        # light coming back from below
    skin += (WHITE - skin) * (soft(.968, .986, n @ unit([-.34, -.66, .67])) * .95)[..., None]     # the shine
    fill = (np.clip(.5 - d * AA, 0, 1) * part)[..., None]
    colour[box] = c * (1 - fill) + skin * fill; alpha[box] = a


letters = [shape(*l) for l in LETTERS]
word = np.full(xx.shape, 1e9, np.float32)
for box, d, _ in letters: word[box] = np.minimum(word[box], d)
alpha = np.clip(.5 - (word - THICK) * AA, 0, 1); colour = LINE * alpha[..., None]
order = [(i, -1) for i in range(len(letters))]; order.insert(WEAVE[0] + 1, WEAVE[1:])
for i, below in order: paint(*letters[i], below)

small = np.dstack([colour, alpha])[PAD * AA:-PAD * AA, PAD * AA:-PAD * AA].reshape(H, AA, W, AA, 4).mean((1, 3))
small[..., :3] = np.where(small[..., 3:] > 1e-3, small[..., :3] / np.maximum(small[..., 3:], 1e-3), LINE)
Image.fromarray((small.clip(0, 1) * 255 + .5).astype(np.uint8), "RGBA").save(sys.argv[1], optimize=True)
