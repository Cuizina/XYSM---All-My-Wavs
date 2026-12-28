"""Draws Resources/logo.png: SUCK in inflated bubble letters, on nothing. Needs numpy, scipy, Pillow.
Usage: python3 tools/logo.py Resources/logo.png"""
import sys
import numpy as np
from PIL import Image
from scipy.interpolate import splev, splprep
from scipy.ndimage import gaussian_filter
from scipy.spatial import cKDTree

W, H, AA = 1800, 1000, 2                    # finished size, and how much finer it is drawn
w, h = W * AA, H * AA
UNIT = 640 * AA                             # pixels per letter height
FAT = 0.152                                 # half the thickness of a letter
NARROW = .82                                # letters are this much slimmer than their middle lines below
yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)

rgb = lambda s: np.array([int(s[i:i + 2], 16) for i in (0, 2, 4)], np.float32) / 255
DEEP, DARK, BODY, PALE, WHITE, LINE = map(rgb, ("c2447c", "e0709f", "f79cc0", "ffd0e2", "fff6fa", "9c2a60"))


def curve(points):
    p = np.array(points, float).T
    t, _ = splprep(p, s=0, k=min(3, p.shape[1] - 1))
    return np.array(splev(np.linspace(0, 1, 900), t)).T


# Middle lines of the letters, y down, fatness per letter part.
S = [[(.25, -.30), (.13, -.41), (-.05, -.43), (-.22, -.35), (-.24, -.18), (-.10, -.05), (.10, .03), (.25, .16), (.23, .34), (.05, .43), (-.13, .42), (-.27, .30)]]
U = [[(-.25, -.42), (-.26, -.15), (-.25, .12), (-.17, .34), (0, .42), (.17, .34), (.25, .12), (.26, -.15), (.25, -.42)]]
C = [[(.24, -.27), (.12, -.40), (-.05, -.42), (-.20, -.30), (-.27, -.05), (-.24, .20), (-.12, .38), (.06, .43), (.20, .35), (.27, .23)]]
K = [[(-.23, -.42), (-.24, 0), (-.23, .42)], [(-.12, .04), (.06, -.12), (.25, -.41)], [(-.04, -.02), (.12, .16), (.28, .42)]]
#          strokes, centre x, y, turn, size, drawn from back to front
LETTERS = [(S, 285, 500, -8, 1.06), (K, 1500, 500, 7, 1.04), (U, 690, 522, 4, 1.02), (C, 1090, 486, -5, 1.06)]


def soft(a, b, t): return np.clip((t - a) / (b - a), 0, 1) ** 2 * (3 - 2 * np.clip((t - a) / (b - a), 0, 1))


colour = np.zeros((h, w, 3), np.float32) + LINE
alpha = np.zeros((h, w), np.float32)


def over(c, a):
    """Puts colour c with cover a on top of what is there (premultiplied)."""
    global colour, alpha
    a = a[..., None]
    colour = colour * (1 - a) + c * a
    alpha = alpha * (1 - a[..., 0]) + a[..., 0]


colour *= 0
for strokes, cx, cy, turn, size in LETTERS:
    a = np.radians(turn); m = np.array([[np.cos(a), np.sin(a)], [-np.sin(a), np.cos(a)]])
    pts = np.concatenate([curve(s) for s in strokes]) * [NARROW, 1] @ m * UNIT * size + np.array([cx, cy]) * AA
    d = np.full((h, w), UNIT * .3, np.float32)
    x0, y0 = np.maximum(pts.min(0) - UNIT * .3, 0).astype(int); x1, y1 = (pts.max(0) + UNIT * .3).astype(int); box = np.s_[y0:y1, x0:x1]
    near = cKDTree(pts[::3]).query(np.stack([xx[box], yy[box]], -1).reshape(-1, 2), workers=-1, distance_upper_bound=UNIT * .3)[0]
    d[box] = np.minimum(near, UNIT * .3).reshape(xx[box].shape)
    r = FAT * UNIT * size
    inside = np.clip(r - d + .5, 0, 1)
    line = 13 * AA

    # Its shadow on the letters behind it, then its outline.
    cast = gaussian_filter(np.roll(np.clip(r + line - d + .5, 0, 1), (10 * AA, 4 * AA), (0, 1)), 12 * AA) * .45 * (alpha > .5)
    colour = colour * (1 - cast[..., None]) + LINE * cast[..., None] * alpha[..., None]
    over(LINE, np.clip(r + line - d + .5, 0, 1))

    # An air-filled skin over the middle line.
    z = np.sqrt(np.maximum(r * r - d * d, 0)); z = gaussian_filter(z, 5 * AA)
    gy, gx = np.gradient(z); n = np.stack([-gx, -gy, np.full_like(z, .85)], -1); n /= np.linalg.norm(n, axis=-1, keepdims=True)
    sun = np.array([-.42, -.68, .6]); sun /= np.linalg.norm(sun)
    lit = n @ sun
    c = DEEP + (DARK - DEEP) * soft(-.55, .0, lit)[..., None]
    c = c + (BODY - c) * soft(-.1, .55, lit)[..., None]
    c = c + (PALE - c) * (soft(.5, 1.0, lit) * .9)[..., None]
    bounce = soft(.55, .95, n @ np.array([.35, .85, .39])) * .35       # light coming back from below
    c = c + (PALE - c) * bounce[..., None]
    glint = soft(.955, .985, n @ (np.array([-.36, -.62, .70]) / np.linalg.norm([-.36, -.62, .70])))
    c = c + (WHITE - c) * (glint * .95)[..., None]
    over(c, inside)

flat = np.where(alpha[..., None] > 1e-4, colour / np.maximum(alpha[..., None], 1e-4), LINE)
out = np.dstack([flat, alpha]).clip(0, 1)
pre = out.copy(); pre[..., :3] *= pre[..., 3:]
small = pre.reshape(H, AA, W, AA, 4).mean((1, 3))
small[..., :3] /= np.maximum(small[..., 3:], 1e-4)
Image.fromarray((small.clip(0, 1) * 255 + .5).astype(np.uint8), "RGBA").save(sys.argv[1], optimize=True)
