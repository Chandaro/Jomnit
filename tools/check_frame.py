"""Cheap local image check (prints one line per frame instead of sending images anywhere).
   python -I tools/check_frame.py shot.png [frames_per_row]
Reports, per frame of a contact sheet: % green foliage pixels in the upper 45% (only tree crowns can
be green there), % sky-blue, mean brightness, % near-white (overexposure) and % near-black."""
import sys

import numpy as np
from PIL import Image

img = np.asarray(Image.open(sys.argv[1]).convert("RGB")).astype(np.float32)
cols = int(sys.argv[2]) if len(sys.argv) > 2 else 2
H, W, _ = img.shape
rows = max(1, round(H / (W / cols * 0.56)))
fh, fw = H // rows, W // cols
for r in range(rows):
    for c in range(cols):
        f = img[r * fh:(r + 1) * fh, c * fw:(c + 1) * fw]
        f = f[int(fh * 0.06):]                       # drop the window title bar
        top = f[: int(f.shape[0] * 0.45)]
        R, G, B = top[..., 0], top[..., 1], top[..., 2]
        green = ((G > R * 1.08) & (G > B * 1.15) & (G > 40)).mean() * 100
        sky = ((B > R * 1.15) & (B > 90)).mean() * 100
        lum = f.mean(axis=2)
        print(f"frame{r * cols + c}: foliage_above_horizon={green:5.1f}%  sky={sky:5.1f}%  brightness={lum.mean():5.1f}  white={(lum > 235).mean() * 100:4.1f}%  black={(lum < 15).mean() * 100:4.1f}%")
