#!/usr/bin/env python3
"""Spat's drawings: cuts the character sheet (tools/spat/sheet.png, made with an image AI) into the poses and the
face parts, and writes them as LVGL images (RGB565A8) to firmware/core/spat_art.h.

  python3 tools/spat_art.py [--preview out.png]

Needs numpy, scipy and Pillow. The sheet: a row of 7 bodies without a face (neutral, listening, thinking, talking,
happy, sad, cheeky with a spray can) and a row of face parts, white ink with black lines on a dark background.
The dark background (and its glow) is cut away; the glass of the bulb is left a little see-through, so the glow that
Spat draws behind it (in the colour of its mood) shines through. Closed eyes, happy eyes and the small mouths are
drawn here (on the sheet they are black on black).
"""
import sys, os
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
from scipy import ndimage as nd

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SHEET = os.path.join(ROOT, 'tools', 'spat', 'sheet.png')
OUT = os.path.join(ROOT, 'firmware', 'core', 'spat_art.h')
BODY_CENTRES = [130, 360, 578, 780, 990, 1205, 1400]          # x of the 7 bodies on the sheet
BODY_NAMES = ['neutral', 'listen', 'think', 'talk', 'happy', 'sad', 'cheeky']
FACES = {'eyes': (15, 690, 228, 840), 'sad_eyes': (615, 690, 835, 840), 'grin': (990, 690, 1150, 855),
         'open': (1165, 680, 1330, 860), 'smirk': (1350, 690, 1505, 850)}
EYE_W, MOUTH_W = 90, 50      # face parts, scaled to the glass (about 135 px wide on the sheet)
INK = (242, 242, 238)
GLASS_ALPHA = 0.6            # dark glass that lets the glow behind it (drawn by the code, in the mood colour) through

g = np.asarray(Image.open(SHEET).convert('L')).astype(np.int16)


def cut(x0, y0, x1, y1, dk):
    """The drawing in a box: black (<= dk) and white (>= 200) lines, minus the background, holes filled."""
    c = g[y0:y1, x0:x1]
    core = (c <= dk) | (c >= 200)
    lab, n = nd.label(core)
    border = set(np.unique(np.concatenate([lab[0], lab[-1], lab[:, 0], lab[:, -1]]))) - {0}
    sz = nd.sum(np.ones_like(lab), lab, range(1, n + 1))
    keep = np.array([False] + [(i not in border) and sz[i - 1] >= 5 for i in range(1, n + 1)])
    m = keep[lab]
    f = nd.binary_fill_holes(m)
    holes, hn = nd.label(f & ~m)
    if hn:   # a hole is part of the drawing, unless it is a big piece of the grey background (between arm and body)
        mid = ((c > 14) & (c < 200)).astype(float)
        frac = nd.mean(mid, holes, range(1, hn + 1))
        hs = nd.sum(np.ones_like(holes), holes, range(1, hn + 1))
        good = np.array([False] + [fr < .35 or s < 350 for fr, s in zip(frac, hs)])
        m = m | good[holes]
    m = nd.binary_closing(m, iterations=1) | m
    return c, m


def rgba(c, m, alpha=None):
    a = (m * 255).astype(np.float32) if alpha is None else alpha
    a = np.asarray(Image.fromarray(a.clip(0, 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(.6)))
    a = np.minimum(a, (nd.binary_dilation(m, iterations=1) * 255)).astype(np.uint8)
    v = c.clip(0, 255).astype(np.uint8)
    r = (v.astype(np.float32) / 255 * INK[0]).astype(np.uint8)
    gg = (v.astype(np.float32) / 255 * INK[1]).astype(np.uint8)
    b = (v.astype(np.float32) / 255 * INK[2]).astype(np.uint8)
    return Image.merge('RGBA', [Image.fromarray(r), Image.fromarray(gg), Image.fromarray(b), Image.fromarray(a)])


def crop(im):
    bb = im.getchannel('A').getbbox()
    return im.crop(bb), bb


def bodies():
    c, m = cut(0, 150, 1536, 640, 14)
    lab, n = nd.label(m)
    com = nd.center_of_mass(m, lab, range(1, n + 1))
    own = np.full(n + 1, -1)
    for i, (cy, cx) in enumerate(com):
        own[i + 1] = int(np.argmin([abs(cx - q) for q in BODY_CENTRES]))
    out = []
    for f in range(7):
        mm = (own[lab] == f) & m
        # the glass: the biggest dark area inside the white outline, in the upper part
        dk = mm & (c <= 40)
        dark, dn = nd.label(nd.binary_opening(dk, iterations=6))   # thin links (to the arms and legs) broken
        sizes = nd.sum(np.ones_like(dark), dark, range(1, dn + 1))
        gl = dark == (int(np.argmax(sizes)) + 1)
        gl = nd.binary_fill_holes(nd.binary_dilation(gl, iterations=7) & dk) & mm & (c <= 120)
        # the filament: cut out as its own picture (with a soft halo), so Spat can light it in the colour of its mood
        hull = nd.binary_fill_holes(nd.binary_closing(gl, iterations=6))
        ys, xs = np.where(gl)
        cx, gy0, gy1, gw = (xs.min() + xs.max()) / 2, ys.min(), ys.max(), xs.max() - xs.min()
        wl, wn = nd.label(hull & ~gl & mm)
        c = c.copy()
        fil = np.zeros_like(mm)
        for i, (py, px) in enumerate(nd.center_of_mass(wl, wl, range(1, wn + 1))):
            comp = wl == i + 1
            if abs(px - cx) < gw * .3 and py > gy0 + (gy1 - gy0) * .4 and comp.sum() < gw * gw * .2:
                fill = nd.binary_dilation(comp, iterations=2) & hull
                fil |= comp
                c[fill] = 8
                gl = gl | fill
        alpha = mm * 255.0
        alpha[gl] = 255 * GLASS_ALPHA
        im, bb = crop(rgba(c, mm, alpha))
        ys, xs = np.where(gl)
        # the filament: white lines on a soft halo, white (the code tints it)
        P = 30
        fy, fx = np.where(fil)
        y0, x0, y1, x1 = fy.min() - P, fx.min() - P, fy.max() + P + 1, fx.max() + P + 1
        fm = fil[y0:y1, x0:x1].astype(np.float32)
        line = np.asarray(Image.fromarray((fm * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(.7))).astype(np.float32)
        near = np.asarray(Image.fromarray((nd.binary_dilation(fm > 0, iterations=2) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(5))).astype(np.float32)
        far = np.asarray(Image.fromarray((nd.binary_dilation(fm > 0, iterations=6) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(14))).astype(np.float32)
        a = np.maximum(line, np.maximum(near * .6, far * .4))
        a = np.minimum(a, nd.binary_dilation(hull, iterations=0)[y0:y1, x0:x1] * 255 + line)   # the light stays in the glass
        w8 = np.full(fm.shape, 255, np.uint8)
        fim = Image.merge('RGBA', [Image.fromarray(w8)] * 3 + [Image.fromarray(a.clip(0, 255).astype(np.uint8))])
        core = Image.merge('RGBA', [Image.fromarray(w8)] * 3 + [Image.fromarray(line.clip(0, 255).astype(np.uint8))])
        out.append(dict(im=im, gx0=xs.min() - bb[0], gy0=ys.min() - bb[1], gx1=xs.max() - bb[0], gy1=ys.max() - bb[1],
                        fil=fim, core=core, fx=x0 - bb[0], fy=y0 - bb[1]))
    return out


def faces():
    out = {}
    for k, (x0, y0, x1, y1) in FACES.items():
        c, m = cut(x0, y0, x1, y1, 7)
        # black strokes on their own (brows, little lines) would vanish on the black glass: they become white ink
        bright = nd.binary_dilation(m & (c >= 200), iterations=3)
        dk, dn = nd.label(m & (c < 100))
        c = c.copy()
        for i in range(1, dn + 1):
            comp = dk == i
            if not (comp & bright).any():
                c[nd.binary_dilation(comp, iterations=1) & m] = 255 - c[nd.binary_dilation(comp, iterations=1) & m]
        im, _ = crop(rgba(c, m))
        w = EYE_W if 'eyes' in k else MOUTH_W
        out[k] = im.resize((w, max(1, round(im.height * w / im.width))), Image.LANCZOS)
    return out


def drawn():
    """Face parts that are black on black on the sheet: drawn here, white ink, 4x and scaled down."""
    S = 4

    def canvas(w, h):
        return Image.new('RGBA', (w * S, h * S), (0, 0, 0, 0))

    def done(im, w, h):
        return im.resize((w, h), Image.LANCZOS)

    out = {}
    W, H = EYE_W, 30
    im = canvas(W, H); d = ImageDraw.Draw(im)   # closed eyes: two smiling lines
    for cx in (W * .27, W * .73):
        d.arc([(cx - 16) * S, (2) * S, (cx + 16) * S, (26) * S], 20, 160, fill=INK + (255,), width=5 * S)
    out['blink'] = done(im, W, H)
    im = canvas(W, H); d = ImageDraw.Draw(im)   # happy eyes: ^ ^
    for cx in (W * .27, W * .73):
        d.arc([(cx - 15) * S, (6) * S, (cx + 15) * S, (36) * S], 200, 340, fill=INK + (255,), width=6 * S)
    out['joy'] = done(im, W, H)
    w, h = 34, 18
    im = canvas(w, h); d = ImageDraw.Draw(im)   # a small closed smile
    d.arc([2 * S, -10 * S, (w - 2) * S, (h - 3) * S], 25, 155, fill=INK + (255,), width=4 * S)
    out['smile'] = done(im, w, h)
    im = canvas(w, h); d = ImageDraw.Draw(im)   # sad: the smile upside down
    d.arc([2 * S, 3 * S, (w - 2) * S, (h + 14) * S], 205, 335, fill=INK + (255,), width=4 * S)
    out['frown'] = done(im, w, h)
    w = h = 20
    im = canvas(w, h); d = ImageDraw.Draw(im)   # o: listening
    d.ellipse([3 * S, 2 * S, (w - 3) * S, (h - 2) * S], outline=INK + (255,), width=4 * S)
    out['o'] = done(im, w, h)
    return out


def c_array(name, im):
    a = np.asarray(im.convert('RGBA')).astype(np.uint16)
    r, gg, b, al = a[..., 0], a[..., 1], a[..., 2], a[..., 3]
    px = ((r >> 3) << 11) | ((gg >> 2) << 5) | (b >> 3)
    data = px.astype('<u2').tobytes() + al.astype(np.uint8).tobytes()
    lines = [','.join(str(x) for x in data[k:k + 40]) for k in range(0, len(data), 40)]
    w, h = im.size
    return (f'static const uint8_t {name}_px[{len(data)}] = {{\n' + ',\n'.join(lines) + '};\n'
            f'static const Img {name} = {{{name}_px, {w}, {h}}};\n')


def main():
    B = bodies()
    F = faces()
    F.update(drawn())
    if '--preview' in sys.argv:
        prev(B, F, sys.argv[sys.argv.index('--preview') + 1])
        return
    src = ['#pragma once', "// Spat's drawings, made by tools/spat_art.py from tools/spat/sheet.png - do not edit by hand.",
           '// Every picture is RGB565A8: w*h RGB565 pixels, then w*h alpha bytes.',
           '#include <cstdint>', 'namespace noir {', 'namespace spat {', 'namespace art {', '',
           'struct Img { const uint8_t *px; int w, h; };', '']
    meta = []
    for i, b in enumerate(B):
        n = BODY_NAMES[i]
        src.append(c_array('body_' + n, b['im']))
        src.append(c_array('fil_' + n, b['fil']))
        src.append(c_array('core_' + n, b['core']))
        meta.append(f'  {{&body_{n}, &fil_{n}, &core_{n}, {b["fx"]}, {b["fy"]}, {b["gx0"]}, {b["gy0"]}, {b["gx1"]}, {b["gy1"]}}},')
    for k, im in F.items():
        src.append(c_array('face_' + k, im))
    src.append('// a pose: the body, its filament (white, lit in the colour of the mood) at fx, fy, and the box of the glass')
    src.append('// fil: the filament with its glow (tinted), core: only its lines (white hot); both at fx, fy in the body')
    src.append('struct Pose { const Img *body, *fil, *core; int fx, fy, gx0, gy0, gx1, gy1; };')
    src.append('enum { NEUTRAL, LISTEN, THINK, TALK, HAPPY, SAD, CHEEKY };')
    src.append('static const Pose poses[7] = {\n' + '\n'.join(meta) + '\n};')
    src += ['', '}  // namespace art', '}  // namespace spat', '}  // namespace noir', '']
    open(OUT, 'w').write('\n'.join(src))
    print('wrote', OUT, os.path.getsize(OUT) // 1024, 'KB source')


def prev(B, F, path):
    cols = [(79, 182, 255), (255, 210, 58), (92, 242, 196), (255, 158, 44), (106, 114, 255), (255, 255, 255), (255, 255, 255)]
    looks = [('neutral', 'eyes', 'smile'), ('listen', 'eyes', 'o'), ('think', 'eyes', 'smirk'), ('talk', 'eyes', 'open'),
             ('happy', 'joy', 'open'), ('sad', 'sad_eyes', 'frown'), ('cheeky', 'eyes', 'smirk')]
    order = [1, 2, 3, 4, 5, 6, 0]
    im = Image.new('RGB', (300 * 7, 440), (0, 0, 0))
    for j, i in enumerate(order):
        b = B[i]; col = cols[[1, 2, 3, 4, 5, 6, 0].index(i)] if i else (255, 255, 255)
        name, eyes, mouth = looks[i]
        ox = j * 300 + 150 - (b['gx0'] + b['gx1']) // 2; oy = 420 - b['im'].height
        gcx, gcy = ox + (b['gx0'] + b['gx1']) / 2, oy + (b['gy0'] + b['gy1']) / 2
        im.paste(b['im'], (ox, oy), b['im'])
        f = b['fil']; fa = f.getchannel('A')
        tint = Image.merge('RGBA', [Image.new('L', f.size, v) for v in col] + [fa])
        lines = Image.merge('RGBA', [Image.new('L', f.size, min(255, v // 2 + 140)) for v in col] + [fa.point(lambda q: 255 if q > 200 else 0)])
        im.paste(tint, (ox + b['fx'], oy + b['fy']), tint)
        im.paste(lines, (ox + b['fx'], oy + b['fy']), lines)
        gh = b['gy1'] - b['gy0']
        e = F[eyes]; mo = F[mouth]
        ex, ey = gcx, oy + b['gy0'] + gh * .36
        mx, my = gcx, oy + b['gy0'] + gh * .58
        im.paste(e, (int(ex - e.width / 2), int(ey - e.height / 2)), e)
        im.paste(mo, (int(mx - mo.width / 2), int(my - mo.height / 2)), mo)
    im.save(path)


if __name__ == '__main__':
    main()
