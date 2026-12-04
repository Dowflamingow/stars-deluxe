#!/usr/bin/env python3
"""cutout.py IN.png OUT.png: lift the logo off its flat navy background (14, 27, 46).
Everything inside the logo's outline stays opaque with its own colours; outside it (the soft
outer glow) each pixel is un-blended against the known background, so the glow keeps its
softness over any sky. Needs Pillow and numpy."""
import sys
import numpy as np
from PIL import Image, ImageDraw

BG = np.array([14, 27, 46], dtype=np.float32)
src = np.asarray(Image.open(sys.argv[1]).convert("RGB")).astype(np.float32)
d = src - BG
up = np.where(d > 0, d / (255.0 - BG), 0)
down = np.where(d < 0, -d / BG, 0)
alpha = np.clip(np.maximum(up, down).max(axis=2), 0, 1)          # least alpha that explains c
# Outside: flood from the border over faint pixels (alpha < 0.45): the glow and background.
mask = Image.fromarray(np.where(alpha < 0.45, 0, 255).astype(np.uint8)).copy()   # a copy: fromarray shares a read-only buffer
for corner in [(0, 0), (mask.width - 1, 0), (0, mask.height - 1), (mask.width - 1, mask.height - 1)]:
    if mask.getpixel(corner) == 0:
        ImageDraw.floodfill(mask, corner, 128)
outside = np.asarray(mask) == 128
a = np.where(outside, alpha, 1.0)
safe = np.maximum(a, 1e-3)[..., None]
colour = np.where(outside[..., None], BG + d / safe, src)
out = np.dstack([np.clip(colour, 0, 255), np.clip(a * 255, 0, 255)]).astype(np.uint8)
Image.fromarray(out).save(sys.argv[2])
print("opaque px", int((~outside).sum()), "glow px", int((outside & (alpha > 0.01)).sum()))
