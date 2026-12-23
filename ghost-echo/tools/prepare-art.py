#!/usr/bin/env python3
"""Cuts the design into the pictures the plug-in needs.

    prepare-art.py            (run from anywhere; needs numpy, scipy, opencv)

panel.jpg  the frame, title and main ghost at twice the design's size, with the controls
           taken out. The plug-in draws the controls itself, sharp at any size.
ghosts.jpg, smoke.jpg  the blue ghosts, see ghosts.py.
knob.png   one clean knob without pointer, light or ticks, at 3 pixels per design pixel.
"""
from pathlib import Path
import cv2
import numpy as np
from scipy.ndimage import distance_transform_edt, gaussian_filter, label, map_coordinates
from ghosts import split

HERE = Path(__file__).parent
OUT = HERE.parent / "Resources"
big = cv2.imread(str(HERE / "design-2x.png")).astype(np.float32)

# ---- Panel: black out everything left and right of the ghosts, inside the frame ----
panel = big.copy()
bg = np.array([2.6, 0.6, 0.8], np.float32)        # the design's own near-black
h, w = panel.shape[:2]
yy, xx = np.mgrid[0:h, 0:w].astype(np.float32) / 2
inside = np.minimum.reduce([yy - 24, 1000 - yy])
left = np.minimum.reduce([xx - 24, 345 - xx, inside])
right = np.minimum.reduce([xx - 1200, 1512 - xx, inside])
mask = np.clip(np.maximum(left, right) / 6, 0, 1)[..., None]
panel = panel * (1 - mask) + bg * mask

# The blue ghosts are 10% darker than in the design. The main ghost is the big pale shape
# around (700, 600); next to it, anything pale (its outline and smoke) is left alone.
red = gaussian_filter(big[..., 2], 1)
parts, _ = label(red > 110)
near = distance_transform_edt(parts != parts[1200, 1400]) / 2          # design pixels away from it
pale = np.clip((red - 35) / 45, 0, 1) * np.clip((60 - near) / 15, 0, 1)
edge = np.interp(yy, [200, 290, 360, 440, 500, 590, 640], [690, 690, 740, 780, 790, 760, 850])
blue = np.clip((xx - edge) / 4, 0, 1) * np.clip((yy - 211) / 4, 0, 1) * np.clip((640 - yy) / 8, 0, 1)
panel *= 1 - 0.10 * (blue * (1 - pale))[..., None]

# All the ghosts together, 5% smaller, to leave room for the slider underneath.
GHOST_SIZE, GHOST_X, GHOST_Y = 0.95, 795, 330                  # the point that stays put
ghosts = np.clip(np.minimum.reduce([xx - 345, 1200 - xx, yy - 211, 900 - yy]) / 3, 0, 1)[..., None]
layer = (panel - bg) * ghosts
move = np.float32([[GHOST_SIZE, 0, 2 * GHOST_X * (1 - GHOST_SIZE)], [0, GHOST_SIZE, 2 * GHOST_Y * (1 - GHOST_SIZE)]])
panel = panel - layer + cv2.warpAffine(layer, move, (w, h), flags=cv2.INTER_CUBIC)

# The blue ghosts go on pictures of their own, because the knobs change them.
for name, picture in zip(("panel.jpg", "ghosts.jpg", "smoke.jpg"), split(np.clip(panel, 0, 255))):
    cv2.imwrite(str(OUT / name), np.clip(picture + 0.5, 0, 255).astype(np.uint8), [cv2.IMWRITE_JPEG_QUALITY, 95])

# ---- Knob: the design's three knobs unrolled (angle x radius), averaged and cleaned ----
CENTRES = [(1345.15, 352.07), (196.0, 741.0), (1340.7, 741.43)]
A, RMAX, FINE = 1440, 125, 4
ang = np.radians(np.arange(A) * 360 / A)[:, None]              # clockwise from the top
rad = (np.arange(RMAX * FINE) / FINE)[None, :]
polar = []
for cx, cy in CENTRES:
    x, y = (cx + rad * np.sin(ang) + 0.5) * 2 - 0.5, (cy - rad * np.cos(ang) + 0.5) * 2 - 0.5
    polar.append(np.stack([map_coordinates(big[..., c], [y, x], order=1) for c in range(3)], -1))
polar = np.median(polar, 0)
grey = polar @ np.array([0.114, 0.587, 0.299], np.float32)

deg = np.arange(A) * 360 / A
R = lambda r: int(r * FINE)

# The pointer: bridge the metal from one side of it to the other.
a0, a1 = 22, 60
i0, i1 = int(a0 * A / 360), int(a1 * A / 360)
t = np.linspace(0, 1, i1 - i0)[:, None]
bridge = grey[i0 - 8:i0].mean(0) * (1 - t) + grey[i1:i1 + 8].mean(0) * t
where = np.clip((rad - 22) / 10, 0, 1) * np.clip((84 - rad) / 3, 0, 1)
grey[i0:i1] += where * (bridge - grey[i0:i1])

# The light on the left also tints the rim: mirror the unlit right side there.
mirror = grey[(-np.arange(A)) % A]
side = np.clip(np.minimum((deg - 255) / 8, 1), 0, 1)
side = np.maximum(side, np.clip((6 - deg) / 6, 0, 1))[:, None]
edge = np.clip((rad - 79) / 3, 0, 1)
grey = grey * (1 - side * edge) + mirror * side * edge
top = np.abs((deg + 180) % 360 - 180) < 6                      # the light's round end
for i in np.where(top)[0]:
    grey[i, R(79):] = grey[int(6.5 * A / 360), R(79):]

grey = gaussian_filter(grey, (3, 0.6), mode=("wrap", "nearest"))

S = 3
n = 250 * S
yy, xx = (np.mgrid[0:n, 0:n] + 0.5) / S - 125
r, a = np.hypot(xx, yy), (np.degrees(np.arctan2(xx, -yy)) % 360) * A / 360
wrapped = np.vstack([grey, grey[:2]])
knob = map_coordinates(wrapped, [a, np.minimum(r, RMAX - 1) * FINE], order=1)
alpha = np.clip((108.6 - r) / 1.6, 0, 1)
knob = np.clip(knob, 0, 255)
cv2.imwrite(str(OUT / "knob.png"), np.dstack([knob, knob, knob, alpha * 255]).round().astype(np.uint8))
