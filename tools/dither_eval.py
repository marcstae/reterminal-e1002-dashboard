"""
Spectra-6 dithering evaluation.

Idea: dither each test image with a variant, simulate how the panel shows it
(using several *measured* Spectra-6 palettes as "truth"), then compare to the
ideal image with an S-CIELAB style metric (opponent colour space + human
contrast-sensitivity blur at a given viewing distance, then CIE76 dE).

The eye adapts to the paper white, so everything is evaluated white-adapted:
palette colours are divided (in linear RGB) by the panel's white, and the
target is the original with black-point compensation to the panel's black.
"""
import sys, glob, itertools, json, math, os, time
import numpy as np
from PIL import Image
from numba import njit
from scipy.ndimage import gaussian_filter

HERE = os.path.dirname(os.path.abspath(__file__))
W, H = 288, 162   # photo slot on the display

def hexrgb(h):
    h = h.lstrip('#'); return [int(h[i:i+2], 16) / 255 for i in (0, 2, 4)]

# order: black, white, yellow, red, blue, green
PALETTES = {
    'pure':     ['000000', 'FFFFFF', 'FFFF00', 'FF0000', '0000FF', '00FF00'],
    'pp':       ['1F2226', 'B9C7C9', 'C1BB1E', '62201E', '233F8E', '35563A'],  # paperlesspaper spectra6
    'aitjcize': ['020202', 'BEC8C8', 'CDCA00', '871300', '05409E', '27663C'],
    'boeber':   ['1f2226', 'd6d6d6', 'dbd529', 'ea4843', '416ce1', '067406'],
    'legacy':   ['191E21', 'e8e8e8', 'efde44', 'b21318', '2157ba', '125f20'],
}
PAL = {k: np.array([hexrgb(c) for c in v]) for k, v in PALETTES.items()}
TRUTH = ['pp', 'aitjcize', 'boeber', 'legacy']

# ---------------------------------------------------------------- colour math
M_RGB2XYZ = np.array([[0.4124564, 0.3575761, 0.1804375],
                      [0.2126729, 0.7151522, 0.0721750],
                      [0.0193339, 0.1191920, 0.9503041]])
M_XYZ2RGB = np.linalg.inv(M_RGB2XYZ)
WHITE = np.array([0.95047, 1.0, 1.08883])

def s2l(c): c = np.asarray(c, float); return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
def l2s(c): c = np.clip(c, 0, 1); return np.where(c <= 0.0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - 0.055)
def _f(t): return np.where(t > 0.008856, np.cbrt(t), 7.787 * t + 16 / 116)
def xyz2lab(x):
    f = _f(x / WHITE)
    return np.stack([116 * f[..., 1] - 16, 500 * (f[..., 0] - f[..., 1]), 200 * (f[..., 1] - f[..., 2])], -1)
def lin2lab(c): return xyz2lab(c @ M_RGB2XYZ.T)
def lab2lin(lab):
    fy = (lab[..., 0] + 16) / 116; fx = fy + lab[..., 1] / 500; fz = fy - lab[..., 2] / 200
    def inv(f): return np.where(f ** 3 > 0.008856, f ** 3, (f - 16 / 116) / 7.787)
    xyz = np.stack([inv(fx), inv(fy), inv(fz)], -1) * WHITE
    return xyz @ M_XYZ2RGB.T

def adapted(name):
    """palette in linear RGB, white-adapted (von Kries in RGB)."""
    lin = s2l(PAL[name]); return lin / lin[1]

# ---------------------------------------------------------------- S-CIELAB
M_XYZ2OPP = np.array([[0.279, 0.720, -0.107], [-0.449, 0.290, -0.077], [0.086, -0.590, 0.501]])
M_OPP2XYZ = np.linalg.inv(M_XYZ2OPP)
SPREADS = [  # (weights, spreads in degrees)  Zhang & Wandell 1996
    ([1.00327, 0.114416, -0.117686], [0.05, 0.225, 7.0]),
    ([0.616725, 0.383275], [0.0685, 0.826]),
    ([0.567885, 0.432115], [0.0920, 0.6451]),
]
def scielab_filter(lin, ppd):
    opp = (lin @ M_RGB2XYZ.T) @ M_XYZ2OPP.T
    out = np.empty_like(opp)
    for ch, (ws, ss) in enumerate(SPREADS):
        acc = np.zeros(opp.shape[:2]); ws = np.array(ws) / sum(ws)
        for w, s in zip(ws, ss):
            sigma = s * ppd / math.sqrt(2)
            if sigma > 4 * max(opp.shape[:2]):
                acc += w * opp[..., ch].mean()
            else:
                acc += w * gaussian_filter(opp[..., ch], sigma, mode='reflect', truncate=3.0)
        out[..., ch] = acc
    return xyz2lab(np.maximum(out @ M_OPP2XYZ.T, 0))

PPD = {'50cm': 50 * 10 * math.tan(math.radians(1)) / 0.199,   # ~44 px/deg
       '30cm': 30 * 10 * math.tan(math.radians(1)) / 0.199}   # ~26 px/deg (close look)

# ---------------------------------------------------------------- dithering
KERNELS = {
    'fs':      [(1, 0, 7), (-1, 1, 3), (0, 1, 5), (1, 1, 1)],
    'jjn':     [(1, 0, 7), (2, 0, 5), (-2, 1, 3), (-1, 1, 5), (0, 1, 7), (1, 1, 5), (2, 1, 3),
                (-2, 2, 1), (-1, 2, 3), (0, 2, 5), (1, 2, 3), (2, 2, 1)],
    'stucki':  [(1, 0, 8), (2, 0, 4), (-2, 1, 2), (-1, 1, 4), (0, 1, 8), (1, 1, 4), (2, 1, 2),
                (-2, 2, 1), (-1, 2, 2), (0, 2, 4), (1, 2, 2), (2, 2, 1)],
    'burkes':  [(1, 0, 8), (2, 0, 4), (-2, 1, 2), (-1, 1, 4), (0, 1, 8), (1, 1, 4), (2, 1, 2)],
    'sierra3': [(1, 0, 5), (2, 0, 3), (-2, 1, 2), (-1, 1, 4), (0, 1, 5), (1, 1, 4), (2, 1, 2),
                (-1, 2, 2), (0, 2, 3), (1, 2, 2)],
    'sierra2': [(1, 0, 4), (2, 0, 3), (-2, 1, 1), (-1, 1, 2), (0, 1, 3), (1, 1, 2), (2, 1, 1)],
    'sierralite': [(1, 0, 2), (-1, 1, 1), (0, 1, 1)],
    'atkinson': [(1, 0, 1), (2, 0, 1), (-1, 1, 1), (0, 1, 1), (1, 1, 1), (0, 2, 1)],
}
def kern(name):
    k = KERNELS[name]; tot = sum(w for _, _, w in k)
    if name == 'atkinson': tot = 8  # Atkinson deliberately diffuses only 6/8
    return np.array([[dx, dy, w / tot] for dx, dy, w in k])

@njit(cache=True)
def _lab1(r, g, b):
    x = 0.4124564 * r + 0.3575761 * g + 0.1804375 * b
    y = 0.2126729 * r + 0.7151522 * g + 0.0721750 * b
    z = 0.0193339 * r + 0.1191920 * g + 0.9503041 * b
    x /= 0.95047; z /= 1.08883
    fx = x ** (1 / 3) if x > 0.008856 else 7.787 * x + 16 / 116
    fy = y ** (1 / 3) if y > 0.008856 else 7.787 * y + 16 / 116
    fz = z ** (1 / 3) if z > 0.008856 else 7.787 * z + 16 / 116
    return 116 * fy - 16, 500 * (fx - fy), 200 * (fy - fz)

@njit(cache=True)
def diffuse(img, pal, pal_lab, k, serp, damp, match_lab, lin, clampv):
    """img/pal in working space (sRGB-gamma or linear RGB, 0..1).
    match_lab: choose nearest in CIELAB (needs linear values -> converts)."""
    h, w, _ = img.shape
    buf = img.copy()
    out = np.zeros((h, w), np.int32)
    n = pal.shape[0]
    for y in range(h):
        rev = serp and (y % 2 == 1)
        for i in range(w):
            x = w - 1 - i if rev else i
            r, g, b = buf[y, x, 0], buf[y, x, 1], buf[y, x, 2]
            if clampv:
                r = min(max(r, -0.1), 1.1); g = min(max(g, -0.1), 1.1); b = min(max(b, -0.1), 1.1)
            best = 0; bd = 1e30
            if match_lab:
                if lin:
                    L, A, B = _lab1(max(r, 0.0), max(g, 0.0), max(b, 0.0))
                else:
                    rr = max(r, 0.0); gg = max(g, 0.0); bb = max(b, 0.0)
                    rr = rr / 12.92 if rr <= 0.04045 else ((rr + 0.055) / 1.055) ** 2.4
                    gg = gg / 12.92 if gg <= 0.04045 else ((gg + 0.055) / 1.055) ** 2.4
                    bb = bb / 12.92 if bb <= 0.04045 else ((bb + 0.055) / 1.055) ** 2.4
                    L, A, B = _lab1(rr, gg, bb)
                for p in range(n):
                    d = (L - pal_lab[p, 0]) ** 2 + (A - pal_lab[p, 1]) ** 2 + (B - pal_lab[p, 2]) ** 2
                    if d < bd: bd = d; best = p
            else:
                for p in range(n):
                    d = (r - pal[p, 0]) ** 2 + (g - pal[p, 1]) ** 2 + (b - pal[p, 2]) ** 2
                    if d < bd: bd = d; best = p
            out[y, x] = best
            er = (r - pal[best, 0]) * damp; eg = (g - pal[best, 1]) * damp; eb = (b - pal[best, 2]) * damp
            for j in range(k.shape[0]):
                dx = int(k[j, 0]); dy = int(k[j, 1]); wt = k[j, 2]
                if rev: dx = -dx
                xx = x + dx; yy = y + dy
                if 0 <= xx < w and yy < h:
                    buf[yy, xx, 0] += er * wt; buf[yy, xx, 1] += eg * wt; buf[yy, xx, 2] += eb * wt
    return out

BAYER8 = None
def bayer(n=8):
    m = np.array([[0]])
    while m.shape[0] < n:
        m = np.block([[4 * m, 4 * m + 2], [4 * m + 3, 4 * m + 1]])
    return (m + 0.5) / m.size

def ordered(img_lin, pal_lin, strength=0.35):
    """ordered dither: add threshold noise in linear RGB then nearest in Lab."""
    t = bayer(8); h, w, _ = img_lin.shape
    tt = np.tile(t, (h // 8 + 1, w // 8 + 1))[:h, :w][..., None] - 0.5
    noisy = np.clip(img_lin + tt * strength, 0, 1)
    lab = lin2lab(noisy); plab = lin2lab(pal_lin)
    d = ((lab[:, :, None, :] - plab[None, None]) ** 2).sum(-1)
    return d.argmin(-1)

# ---------------------------------------------------------------- variants
def run_variant(src_lin, v):
    """src_lin: original image, linear RGB 0..1 (neutral white).  returns index map."""
    pd = v['pal']
    if pd == 'pure':
        pal_lin = s2l(PAL['pure'])
    elif pd == 'mean':
        pal_lin = np.mean([adapted(t) for t in TRUTH], 0)
    elif pd.startswith('raw:'):           # paperlesspaper style: raw calibrated colours, DRC
        pal_lin = s2l(PAL[pd[4:]])
    else:
        pal_lin = adapted(pd)
    img = src_lin.copy()
    # black point compensation into the dither palette's range
    blk = pal_lin[0]; wht = pal_lin[1]
    if v.get('bpc', True):
        img = blk + (wht - blk) * img if pd.startswith('raw:') else blk + (1 - blk) * img
    if v.get('sat', 1.0) != 1.0:
        lab = lin2lab(img); lab[..., 1:] *= v['sat']; img = np.clip(lab2lin(lab), 0, 1)
    if v['algo'] == 'ordered':
        return ordered(img, pal_lin, v.get('strength', 0.35))
    space = v['space']
    if space == 'lin':
        work, pal_w = img, pal_lin
    else:
        work, pal_w = l2s(img), l2s(pal_lin)
    pal_lab = lin2lab(pal_lin)
    return diffuse(np.ascontiguousarray(work), np.ascontiguousarray(pal_w), np.ascontiguousarray(pal_lab),
                   kern(v['algo']), v.get('serp', True), v.get('damp', 1.0),
                   v['match'] == 'lab', space == 'lin', v.get('clamp', True))

def load_images(imgdir):
    imgs = []
    for f in sorted(glob.glob(os.path.join(imgdir, '*.png')) + glob.glob(os.path.join(imgdir, '*.jpg'))):
        im = Image.open(f).convert('RGB')
        w, h = im.size  # centre-crop to the 16:9 photo slot, like the firmware
        if w * H > h * W: cw = h * W // H; im = im.crop(((w - cw) // 2, 0, (w - cw) // 2 + cw, h))
        else: ch = w * H // W; im = im.crop((0, (h - ch) // 2, w, (h - ch) // 2 + ch))
        im = im.resize((W, H), Image.LANCZOS)
        imgs.append((os.path.basename(f), s2l(np.asarray(im) / 255.0)))
    # synthetic: hue sweep (x) vs lightness (y) + gray ramp at bottom
    xs = np.linspace(0, 1, W); ys = np.linspace(0, 1, H)
    import colorsys
    syn = np.zeros((H, W, 3))
    for yi, yv in enumerate(ys):
        for xi, xv in enumerate(xs):
            if yv > 0.85: syn[yi, xi] = xv
            else: syn[yi, xi] = colorsys.hls_to_rgb(xv, 0.15 + 0.7 * (1 - yv / 0.85), 0.9)
    imgs.append(('synthetic', s2l(syn)))
    return imgs

def prepare_targets(imgs):
    T = {}
    for name, lin in imgs:
        for t in TRUTH:
            blk = adapted(t)[0]
            tgt = blk + (1 - blk) * lin
            for dk, ppd in PPD.items():
                T[(name, t, dk)] = scielab_filter(tgt, ppd)
    return T

def score(imgs, T, v):
    errs = []
    for name, lin in imgs:
        idx = run_variant(lin, v)
        for t in TRUTH:
            sim = adapted(t)[idx]
            for dk, ppd in PPD.items():
                de = np.sqrt(((scielab_filter(sim, ppd) - T[(name, t, dk)]) ** 2).sum(-1)).mean()
                errs.append(de)
    return float(np.mean(errs))

def vname(v):
    return ' '.join(f'{k}={v[k]}' for k in sorted(v))

# the variants of the README table (label, variant)
TABLE = [
    ('Gewählt: linear, Sierra Lite, gemittelte Palette',
     dict(algo='sierralite', space='lin', match='rgb', serp=True, pal='mean', clamp=True, damp=1.0)),
    ('gleich, aber Floyd-Steinberg',
     dict(algo='fs', space='lin', match='rgb', serp=True, pal='mean', clamp=True, damp=1.0)),
    ('gleich, aber nur aitjcize-Palette',
     dict(algo='sierralite', space='lin', match='rgb', serp=True, pal='aitjcize', clamp=True, damp=1.0)),
    ('Fehlerdiffusion im sRGB-Raum',
     dict(algo='fs', space='srgb', match='rgb', serp=True, pal='mean')),
    ('paperlesspaper-Standard',
     dict(algo='fs', space='srgb', match='rgb', serp=True, pal='raw:pp')),
    ('naiv: reine RGB-Farben',
     dict(algo='fs', space='srgb', match='rgb', serp=True, pal='pure')),
    ('Bayer (geordnet)',
     dict(algo='ordered', space='lin', match='lab', pal='mean', strength=0.35)),
]

if __name__ == '__main__':
    # python3 tools/dither_eval.py 1|table [--imgs DIR]       stage 1 search / README table
    # python3 tools/dither_eval.py 2 '<variant-json>' [--imgs DIR]   stage 2 around a base
    args = sys.argv[1:]
    imgdir = os.path.join(HERE, 'imgs')
    if '--imgs' in args:
        k = args.index('--imgs'); imgdir = args[k + 1]; del args[k:k + 2]
    t0 = time.time()
    imgs = load_images(imgdir)
    T = prepare_targets(imgs)
    print(f'{len(imgs)} images ({imgdir} + synthetic), targets ready in {time.time()-t0:.1f}s', flush=True)
    stage = args[0] if args else '1'
    results = []
    if stage == 'table':
        for label, v in TABLE:
            s = score(imgs, T, v)
            results.append((s, {**v, 'label': label}))
            print(f'{s:7.2f}  {label}', flush=True)
        with open(os.path.join(HERE, 'results_table.json'), 'w') as f:
            json.dump(results, f, indent=1)
        print(f'done in {time.time()-t0:.0f}s')
        sys.exit(0)
    if stage == '1':
        variants = []
        for algo in KERNELS:
            for space, match in [('srgb', 'rgb'), ('srgb', 'lab'), ('lin', 'lab'), ('lin', 'rgb')]:
                for serp in (False, True):
                    variants.append(dict(algo=algo, space=space, match=match, serp=serp, pal='mean'))
        variants.append(dict(algo='ordered', space='lin', match='lab', pal='mean', strength=0.35))
        variants.append(dict(algo='ordered', space='lin', match='lab', pal='mean', strength=0.6))
        # paperlesspaper defaults as reference (raw calibrated palette, DRC, sRGB euclid, FS serpentine)
        variants.append(dict(algo='fs', space='srgb', match='rgb', serp=True, pal='raw:pp'))
        variants.append(dict(algo='fs', space='srgb', match='rgb', serp=True, pal='pure'))
    else:
        base = json.loads(args[1])
        variants = []
        for pal in ['mean', 'pp', 'aitjcize', 'boeber', 'legacy', 'pure']:
            for damp in (1.0, 0.9, 0.8):
                for sat in (1.0, 1.2):
                    for clamp in (True, False):
                        variants.append({**base, 'pal': pal, 'damp': damp, 'sat': sat, 'clamp': clamp})
    for v in variants:
        s = score(imgs, T, v)
        results.append((s, v))
        print(f'{s:7.3f}  {vname(v)}', flush=True)
    results.sort(key=lambda r: r[0])
    print('\n=== TOP 12 ===')
    for s, v in results[:12]:
        print(f'{s:7.3f}  {vname(v)}')
    with open(os.path.join(HERE, f'results_stage{stage}.json'), 'w') as f:
        json.dump([(s, v) for s, v in results], f, indent=1)
    print(f'done in {time.time()-t0:.0f}s')
