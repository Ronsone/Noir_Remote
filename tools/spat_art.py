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
PARTS = os.path.join(ROOT, 'tools', 'spat', 'parts.png')
PART_BODIES = [(165, 15, 500, 450), (585, 15, 920, 450), (1035, 15, 1385, 450)]
# glove: box on the parts sheet, (pivot x, y as part of the picture, direction of the fingers), mirror for the left
GLOVE_NAMES = ['open', 'fist', 'point', 'thumb', 'wave', 'cup', 'peace', 'can']
GLOVES = {'open': ((15, 440, 240, 640), (.5, .95, 270), True), 'fist': ((240, 440, 400, 640), (.5, .95, 270), True),
          'point': ((420, 440, 595, 640), (.1, .62, 0), False), 'thumb': ((600, 440, 745, 640), (.5, .95, 270), True),
          'wave': ((765, 440, 960, 640), (.5, .95, 270), True), 'cup': ((960, 440, 1120, 640), (.5, .95, 270), False),
          'peace': ((1120, 440, 1295, 640), (.5, .95, 270), True), 'can': ((1300, 430, 1480, 660), (.45, .95, 270), True)}
SHOE_NAMES = ['stand', 'tap', 'jump']
SHOES = {'stand': ((45, 670, 335, 930), (.68, .22, 180), False), 'tap': ((410, 670, 690, 930), (.62, .25, 200), False),
         'jump': ((1210, 670, 1440, 930), (.4, .12, 120), True)}
BODY_SCALE, GLOVE_SCALE, SHOE_SCALE, FACE_SCALE = .6, .42, .34, 1.15
FACES = {'eyes': (15, 690, 228, 840), 'sad_eyes': (615, 690, 835, 840), 'grin': (990, 690, 1150, 855),
         'open': (1165, 680, 1330, 860), 'smirk': (1350, 690, 1505, 850)}
EYE_W, MOUTH_W = 90, 50      # face parts, scaled to the glass (about 135 px wide on the sheet)
INK = (242, 242, 238)
GLASS_ALPHA = 0.6            # dark glass that lets the glow behind it (drawn by the code, in the mood colour) through

g = np.asarray(Image.open(SHEET).convert('L')).astype(np.int16)


def cut(x0, y0, x1, y1, dk, src=None):
    """The drawing in a box: black (<= dk) and white (>= 200) lines, minus the background, holes filled."""
    c = (g if src is None else src)[y0:y1, x0:x1]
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


def cut_white(x0, y0, x1, y1, src, largest=False):
    """For a sheet with a (near) black background: start from the white, fill it, add the black line around it and
    the black drips that hang from it."""
    c = src[y0:y1, x0:x1]
    b = nd.binary_closing(c >= 190, iterations=2)
    f = nd.binary_fill_holes(b)
    lab, n = nd.label(f)
    sz = nd.sum(np.ones_like(lab), lab, range(1, n + 1))
    f = np.isin(lab, [i + 1 for i in range(n) if sz[i] >= 150])
    if largest:   # only the piece in the middle: the white parts close together with the most white
        gr, gn = nd.label(nd.binary_dilation(f, iterations=10))
        f &= gr == int(np.argmax(nd.sum(f, gr, range(1, gn + 1)))) + 1
    m = f | (nd.binary_dilation(f, iterations=7) & (c <= 70))
    m = nd.binary_fill_holes(m)
    dk, dn = nd.label((c <= 14) & ~m)
    near = nd.binary_dilation(m, iterations=2)
    edge = set(np.unique(np.concatenate([dk[0], dk[-1], dk[:, 0], dk[:, -1]]))) - {0}
    dsz = nd.sum(np.ones_like(dk), dk, range(1, dn + 1))
    for i in range(1, dn + 1):
        if i not in edge and dsz[i - 1] < 2500 and (near & (dk == i)).any():
            m |= dk == i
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


def lamp(c, mm):
    """A bulb: the picture (dark glass a little see-through), its filament cut out (glow + core), the glass box and the
    bottom of the screw base (where the legs go)."""
    dk = mm & (c <= 40)
    dark, dn = nd.label(nd.binary_opening(dk, iterations=6))   # thin links broken
    sizes = nd.sum(np.ones_like(dark), dark, range(1, dn + 1))
    gl = dark == (int(np.argmax(sizes)) + 1)
    gl = nd.binary_fill_holes(nd.binary_dilation(gl, iterations=7) & dk) & mm & (c <= 120)
    hull = nd.binary_fill_holes(nd.binary_closing(gl, iterations=18)) & ~nd.binary_dilation(~nd.binary_fill_holes(mm), iterations=2)
    ys, xs = np.where(gl)
    cx, gy0, gy1, gw = (xs.min() + xs.max()) / 2, ys.min(), ys.max(), xs.max() - xs.min()
    # the filament: the white in the middle of the lower glass (zigzag and its wires)
    yy, xx = np.mgrid[0:c.shape[0], 0:c.shape[1]]
    band = (np.abs(xx - cx) < gw * .34) & (yy > gy0 + (gy1 - gy0) * .36)
    fil = hull & band & (c >= 150)
    c = c.copy()
    c[nd.binary_dilation(fil, iterations=2) & hull & band] = 8
    gl = hull & ~(c >= 150)
    alpha = mm * 255.0
    alpha[gl] = 255 * GLASS_ALPHA
    im, bb = crop(rgba(c, mm, alpha))
    ys, xs = np.where(gl)
    P = 30
    fy, fx = np.where(fil)
    y0, x0, y1, x1 = fy.min() - P, fx.min() - P, fy.max() + P + 1, fx.max() + P + 1
    fm = np.zeros((y1 - y0, x1 - x0), np.float32)
    sy0, sx0 = max(0, y0), max(0, x0)
    fm[sy0 - y0:sy0 - y0 + min(y1, fil.shape[0]) - sy0, sx0 - x0:sx0 - x0 + min(x1, fil.shape[1]) - sx0] = fil[sy0:y1, sx0:x1]
    hl = np.zeros_like(fm, bool)
    hl[sy0 - y0:sy0 - y0 + min(y1, fil.shape[0]) - sy0, sx0 - x0:sx0 - x0 + min(x1, fil.shape[1]) - sx0] = hull[sy0:y1, sx0:x1]
    line = np.asarray(Image.fromarray((fm * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(.7))).astype(np.float32)
    near = np.asarray(Image.fromarray((nd.binary_dilation(fm > 0, iterations=2) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(5))).astype(np.float32)
    far = np.asarray(Image.fromarray((nd.binary_dilation(fm > 0, iterations=6) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(14))).astype(np.float32)
    a = np.maximum(line, np.maximum(near * .6, far * .4))
    a = np.minimum(a, hl * 255 + line)   # the light stays in the glass
    w8 = np.full(fm.shape, 255, np.uint8)
    fim = Image.merge('RGBA', [Image.fromarray(w8)] * 3 + [Image.fromarray(a.clip(0, 255).astype(np.uint8))])
    core = Image.merge('RGBA', [Image.fromarray(w8)] * 3 + [Image.fromarray(line.clip(0, 255).astype(np.uint8))])
    my, mx = np.where(mm)
    bot = my.max()
    bxs = mx[my >= bot - 6]
    return dict(im=im, gx0=xs.min() - bb[0], gy0=ys.min() - bb[1], gx1=xs.max() - bb[0], gy1=ys.max() - bb[1],
                fil=fim, core=core, fx=x0 - bb[0], fy=y0 - bb[1], bx=int(bxs.mean()) - bb[0], by=bot - bb[1])


def scaled(d, f):
    """A lamp dict, scaled by f (pictures and coordinates)."""
    out = {}
    for k, v in d.items():
        if isinstance(v, Image.Image):
            out[k] = v.resize((max(1, round(v.width * f)), max(1, round(v.height * f))), Image.LANCZOS)
        else:
            out[k] = int(round(v * f))
    return out


def parts():
    """The parts sheet: 3 bulbs (cap to the right, more to the right, to the left), 8 gloves, shoes."""
    src = np.asarray(Image.open(PARTS).convert('L')).astype(np.int16)
    lamps = []
    for box in PART_BODIES:
        c, m = cut_white(*box, src)
        lamps.append(scaled(lamp(c, m), BODY_SCALE))
    def piece(box, f, piv, flip):
        c, m = cut_white(*box, src, largest=True)
        im, _ = crop(rgba(c, m))
        im = im.resize((max(1, round(im.width * f)), max(1, round(im.height * f))), Image.LANCZOS)
        px, py, dr = piv
        a = (im, round(px * im.width), round(py * im.height), dr)
        mi = im.transpose(Image.FLIP_LEFT_RIGHT)
        b = (mi, im.width - 1 - a[1], a[2], (180 - dr) % 360)
        return (b, a) if flip else (a, b)   # [0]: for the hand / foot on the left of the screen, [1]: on the right
    gloves = [piece(GLOVES[k][0], GLOVE_SCALE, GLOVES[k][1], GLOVES[k][2]) for k in GLOVE_NAMES]
    shoes = [piece(SHOES[k][0], SHOE_SCALE, SHOES[k][1], SHOES[k][2]) for k in SHOE_NAMES]
    return lamps, gloves, shoes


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


FREE_GLOVES = ('open', 'fist', 'point')


def turned(im, px, py, a):
    """The picture turned a degrees clockwise (on the screen) round px, py: the picture, cropped, and where px, py went."""
    r = int(np.ceil(max(np.hypot(x - px, y - py) for x in (0, im.width) for y in (0, im.height)))) + 2
    pad = Image.new('RGBA', (2 * r, 2 * r), (0, 0, 0, 0))
    pad.paste(im, (r - px, r - py))
    # rotate in premultiplied form, so the see-through edge does not pick up black
    a_ = np.asarray(pad).astype(np.float32)
    al = a_[..., 3:4] / 255
    pm = Image.fromarray(np.concatenate([a_[..., :3] * al, a_[..., 3:4]], -1).round().astype(np.uint8), 'RGBA')
    rt = np.asarray(pm.rotate(-a, Image.BICUBIC, center=(r, r))).astype(np.float32)
    al = rt[..., 3:4] / 255
    rgb = np.where(al > 0, rt[..., :3] / np.maximum(al, 1e-6), 0).clip(0, 255)
    out = Image.fromarray(np.concatenate([rgb, rt[..., 3:4]], -1).round().astype(np.uint8), 'RGBA')
    out, bb = crop(out)
    return out, r - bb[0], r - bb[1]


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
    L, G, Sh = parts()
    F = faces()
    F.update(drawn())
    F = {k: v.resize((max(1, round(v.width * FACE_SCALE)), max(1, round(v.height * FACE_SCALE))), Image.LANCZOS) for k, v in F.items()}
    if '--preview' in sys.argv:
        out = sys.argv[sys.argv.index('--preview') + 1]
        im = Image.new('RGB', (1500, 700), (60, 90, 140))
        x = 10
        for l in L:
            im.paste(l['im'], (x, 10), l['im']); x += l['im'].width + 20
        x = 10
        for row, y in ((G, 330), (Sh, 480)):
            x = 10
            for pair in row:
                for (p, px, py, dr) in pair:
                    im.paste(p, (x, y), p)
                    ImageDraw.Draw(im).ellipse([x + px - 3, y + py - 3, x + px + 3, y + py + 3], fill=(255, 0, 0))
                    x += p.width + 12
        im.save(out)
        return
    src = ['#pragma once', "// Spat's drawings, made by tools/spat_art.py from tools/spat/parts.png (body, gloves, shoes) and",
           '// tools/spat/sheet.png (face) - do not edit by hand. Every picture is RGB565A8: w*h RGB565 pixels, then w*h alpha.',
           '#include <cstdint>', 'namespace noir {', 'namespace spat {', 'namespace art {', '',
           'struct Img { const uint8_t *px; int w, h; };',
           '// a turned glove: the picture and where its wrist is in it',
           'struct Rot { const Img *img; int px, py; };', '']
    meta = []
    for i, l in enumerate(L):
        n = 'lamp%d' % i
        src += [c_array(n, l['im']), c_array(n + '_fil', l['fil']), c_array(n + '_core', l['core'])]
        meta.append(f'  {{&{n}, &{n}_fil, &{n}_core, {l["fx"]}, {l["fy"]}, {l["gx0"]}, {l["gy0"]}, {l["gx1"]}, {l["gy1"]}, {l["bx"]}, {l["by"]}}},')
    # gloves come pre-turned in steps (the panel's GPU draws turned RGB565A8 pictures as stripes): free hands all the
    # way round in 15 degree steps, the upright ones (thumb, wave, ...) only tilt a little
    glove_meta = []
    for n, pair in zip(GLOVE_NAMES, G):
        free = n in FREE_GLOVES
        a0, step, cnt = (-180, 15, 24) if free else (-45, 15, 7)
        ent = []
        for side, (p, px, py, dr) in zip('lr', pair):
            rows_ = []
            for k in range(cnt):
                im, qx, qy = turned(p, px, py, a0 + k * step)
                nm = f'glove_{n}_{side}_{k}'
                src.append(c_array(nm, im))
                rows_.append(f'{{&{nm}, {qx}, {qy}}}')
            src.append(f'static const Rot glove_{n}_{side}[{cnt}] = {{' + ', '.join(rows_) + '};')
            ent.append(f'{{{dr}, {cnt}, {a0}, {step}, glove_{n}_{side}}}')
        glove_meta.append('  {' + ', '.join(ent) + '},')
    part_meta = {'glove': glove_meta}
    for kind, names, rows in (('shoe', SHOE_NAMES, Sh),):
        lines = []
        for n, pair in zip(names, rows):
            ent = []
            for side, (p, px, py, dr) in zip('lr', pair):
                nm = f'{kind}_{n}_{side}'
                src.append(c_array(nm, p))
                ent.append(f'{{&{nm}, {px}, {py}, {dr}}}')
            lines.append('  {' + ', '.join(ent) + '},')
        part_meta[kind] = lines
    for k, im in F.items():
        src.append(c_array('face_' + k, im))
    src += ['// a lamp: the picture, its filament (glow, tinted / core, white hot) at fx, fy, the glass box, the bottom of the base',
            'struct Lamp { const Img *img, *fil, *core; int fx, fy, gx0, gy0, gx1, gy1, bx, by; };',
            'enum { CAP_RIGHT, CAP_RIGHTER, CAP_LEFT };',
            'static const Lamp lamps[3] = {\n' + '\n'.join(meta) + '\n};',
            '// a glove or a shoe, for the left and the right of the screen: the picture, its pivot (wrist / ankle) and the',
            '// direction (degrees, 0 = right, 90 = down) the fingers / toes point in the drawing',
            'struct Piece { const Img *img; int px, py, dir; };',
            'enum { ' + ', '.join('G_' + n.upper() for n in GLOVE_NAMES) + ' };',
            '// a glove: the direction its fingers point in the drawing, and n pictures turned a0, a0 + step, ... degrees',
            '// (clockwise on the screen)',
            'struct Glove { int dir, n, a0, step; const Rot *rot; };',
            'static const Glove gloves[%d][2] = {\n' % len(G) + '\n'.join(part_meta['glove']) + '\n};',
            'enum { ' + ', '.join('S_' + n.upper() for n in SHOE_NAMES) + ' };',
            'static const Piece shoes[%d][2] = {\n' % len(Sh) + '\n'.join(part_meta['shoe']) + '\n};',
            '', '}  // namespace art', '}  // namespace spat', '}  // namespace noir', '']
    open(OUT, 'w').write('\n'.join(src))
    print('wrote', OUT, os.path.getsize(OUT) // 1024, 'KB source')


if __name__ == '__main__':
    main()
