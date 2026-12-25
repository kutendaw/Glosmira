# SPDX-FileCopyrightText: 2026 Glosmira contributors
# SPDX-License-Identifier: AGPL-3.0-only
"""Draws the Glosmira icon (needs numpy, pillow, scipy): a sound wave made of chrome thorns on black."""
import numpy as np, sys
from PIL import Image
from scipy.ndimage import gaussian_filter as blur
def draw(size, small=False):
    ss = 4 if size > 300 else 8; n = size * ss; y, x = np.mgrid[0:n, 0:n] / (n / 2) - 1 + 1 / n
    m = np.zeros((n, n), bool)
    def needle(cx, cy, w, h, p=.52): return (np.abs((x - cx) / w)) ** p + (np.abs((y - cy) / h)) ** p < 1
    def claw(cx, cy, r, off, sx, sy, lim):      # crescent: big disc minus a shifted one, cut to a hook
        a, b = (x - cx) * sx, (y - cy) * sy
        return (a * a + b * b < r * r) & ((a - off) ** 2 + (b + off * .55) ** 2 > (r * .985) ** 2) & (b > lim)
    k = 2.1 if small else 1
    bars = [(0, .95, .26), (.38, .72, .2), (.72, .46, .16)] if small else [(0, .88, .13), (.17, .46, .075), (.33, .66, .085), (.49, .30, .06), (.63, .42, .06), (.77, .16, .045)]
    for cx, h, w in bars:
        for s in ((1, -1) if cx else (1,)): m |= needle(s * cx, 0, w * (1.5 if small else 1.25), h)
    m |= needle(0, 0, .93, .05 * k)
    if not small:
        for s in (1, -1):
            for t in (1, -1):
                m |= claw(s * .02, t * .02, .50, .055, s, t, .06) | claw(s * .30, t * .03, .30, .04, s, t, .04)
                m |= needle(s * .33, t * .40, .15, .022) | needle(0, t * .56, .20, .026)
        m &= ~((np.abs(x) / .055) ** .8 + (np.abs(y) / .11) ** .8 < 1)     # the void in the centre
    f = m.astype(float); soft = blur(f, n * .006); gy, gx = np.gradient(blur(f, n * .004)); light = np.clip((gx + gy) * n * .012, -1, 1)
    band = .5 + .5 * np.sin(y * 9 + x * 2.2)                                # chrome reflections
    v = np.clip(.62 + .33 * band + .35 * light, 0, 1)[..., None]
    chrome = v * np.array([.93, .97, 1.0]) + (1 - v) * np.array([.05, .16, .17])
    d = np.sqrt(x * x + y * y); bg = np.array([.028, .03, .04]) + np.clip(1 - d, 0, 1)[..., None] * np.array([.02, .05, .055])
    glow = blur(f, n * .035)[..., None] * np.array([.10, .62, .55]) * (.5 if small else .8)
    img = bg + glow; a = f[..., None]; img = img * (1 - a) + chrome * a
    q = np.maximum(np.abs(x), np.abs(y)); r = .42; cx, cy = np.maximum(np.abs(x) - (.97 - r), 0), np.maximum(np.abs(y) - (.97 - r), 0); alpha = ((np.hypot(cx, cy) < r) & (q < .97)).astype(float)
    out = np.dstack([np.clip(img, 0, 1), alpha]).reshape(size, ss, size, ss, 4).mean((1, 3)); return Image.fromarray((out * 255 + .5).astype('uint8'), 'RGBA')
if __name__ == '__main__':
    o = sys.argv[1]; draw(512).save(o + '/icon.png'); draw(32, True).save(o + '/icon_small.png')
    sheet = Image.new('RGBA', (800, 540), (120, 124, 132, 255)); a = draw(512); sheet.alpha_composite(a, (14, 14)); sheet.alpha_composite(a.resize((128, 128), 1), (560, 20)); sheet.alpha_composite(a.resize((48, 48), 1), (560, 180)); s = draw(32, True); sheet.alpha_composite(s, (640, 188)); sheet.alpha_composite(s.resize((16, 16), 1), (700, 196)); sheet.alpha_composite(s.resize((160, 160), 0), (560, 270)); sheet.convert('RGB').save(sys.argv[2])
