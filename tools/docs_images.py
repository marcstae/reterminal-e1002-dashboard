#!/usr/bin/env python3
"""Builds every picture in docs/img from the code and the logs in docs/logs.

    python3 tools/docs_images.py

Uses only the bundled demo data (host/demo) and the free Kodak test images
(downloaded once to .cache/kodak), so no private data ends up in the pictures.
"""
import os, re, subprocess, sys, urllib.request

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy.ndimage import gaussian_filter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import dither_eval as de  # noqa: E402

IMG = os.path.join(ROOT, "docs", "img")
LOGS = os.path.join(ROOT, "docs", "logs")
BUILD = os.path.join(ROOT, "host", "build")
KODAK = os.path.join(ROOT, ".cache", "kodak")

INK, MUTED, SURFACE = (11, 11, 11), (82, 81, 78), (252, 252, 251)
STD = dict(os.environ, DITHER="linear")  # README pictures show the default dithering, whatever config.h says


def font(size, bold=False, mono=False):
    for path, idx in ([("/System/Library/Fonts/Menlo.ttc", 1 if bold else 0)] if mono else
                      [("/System/Library/Fonts/HelveticaNeue.ttc", 1 if bold else 0),
                       ("/System/Library/Fonts/Helvetica.ttc", 1 if bold else 0)]):
        if os.path.exists(path):
            return ImageFont.truetype(path, size, index=idx)
    return ImageFont.load_default()


def up(im, k):
    return im.resize((im.width * k, im.height * k), Image.NEAREST)


def kodak(n):
    os.makedirs(KODAK, exist_ok=True)
    p = os.path.join(KODAK, f"kodim{n:02d}.png")
    if not os.path.exists(p):
        urllib.request.urlretrieve(f"https://r0k.us/graphics/kodak/kodak/kodim{n:02d}.png", p)
    return p


# ------------------------------------------------------------------ dashboard
def dashboard():
    subprocess.run([os.path.join(ROOT, "tools", "preview.sh"), "--demo"], check=True, stdout=subprocess.DEVNULL, env=STD)
    look = Image.open(os.path.join(BUILD, "preview_look.png")).convert("RGB")
    native = Image.open(os.path.join(BUILD, "preview_native.png")).convert("RGB")
    up(look, 2).save(os.path.join(IMG, "dashboard.png"), optimize=True)

    # numbered areas
    im = up(look, 2)
    d = ImageDraw.Draw(im, "RGBA")
    # the 4-day tile is as wide as its content: find its left edge (first light pixel after the
    # black gutter right of the agenda tile) in the native render
    # (row 446 is below all tile content; the gutter is the only black run of 6+ px there)
    row = [sum(native.getpixel((x, 446))) < 60 for x in range(300, 512)]
    fx, run = 400, 0
    for i, dark in enumerate(row):
        run = run + 1 if dark else 0
        if run >= 6 and i + 1 < len(row) and not row[i + 1]:
            fx = 300 + i + 1
            break
    # (number, box in panel pixels, badge centre in panel pixels or None = top right corner)
    areas = [(1, (2, 2, 146, 136), (128, 20)), (2, (142, 2, 518, 136), (318, 116)),
             (3, (2, 134, 518, 226), (490, 152)), (4, (2, 224, fx - 4, 456), (fx - 30, 244)),
             (5, (fx - 6, 224, 518, 456), (500, 244)), (6, (514, 2, 798, 376), None),
             (7, (514, 374, 798, 456), (780, 392)), (8, (2, 451, 798, 480), (145, 466))]
    f = font(30, bold=True)
    for n, (x0, y0, x1, y1), badge in areas:
        d.rounded_rectangle((2 * x0, 2 * y0, 2 * x1, 2 * y1), 10, outline=(42, 120, 214, 255), width=5)
        cx, cy = (2 * x1 - 26, 2 * y0 + 26) if badge is None else (2 * badge[0], 2 * badge[1])
        d.ellipse((cx - 22, cy - 22, cx + 22, cy + 22), fill=(42, 120, 214, 255))
        d.text((cx, cy + 1), str(n), font=f, fill="white", anchor="mm")
    im.save(os.path.join(IMG, "aufbau.png"), optimize=True)

    # what the controller receives vs. what the panel looks like (photo + text detail)
    box = (530, 92, 690, 197)
    a, b = up(native.crop(box), 4), up(look.crop(box), 4)
    W, H, top, gap = a.width, a.height, 56, 24
    out = Image.new("RGB", (2 * W + gap, H + top), SURFACE)
    out.paste(a, (0, top)); out.paste(b, (W + gap, top))
    d = ImageDraw.Draw(out)
    d.text((0, 14), "Was die Firmware sendet: 6 Farbcodes", font=font(26, True), fill=INK)
    d.text((W + gap, 14), "Wie das Panel sie zeigt (gemessen)", font=font(26, True), fill=INK)
    out.save(os.path.join(IMG, "farben.png"), optimize=True)

    # the ventilation coach, big over the dashboard (winter, humid room in an old building)
    env = dict(STD, INDOOR="21.5,61", OUTDOOR="3,85")
    now = open(os.path.join(ROOT, "host", "demo", "now.txt")).read().strip()
    subprocess.run([os.path.join(BUILD, "preview"), "render", os.path.join(ROOT, "host", "demo"),
                    os.path.join(BUILD, "coach"), "0", now], check=True, stdout=subprocess.DEVNULL, env=env)
    up(Image.open(os.path.join(BUILD, "coach_look.png")).convert("RGB"), 2).save(os.path.join(IMG, "lueften.png"), optimize=True)
    # the other variants side by side: humid room (blue), heat (green), the small hint after hiding it
    variants = [("Feuchte Raumluft: blau", dict(INDOOR="21,63", OUTDOOR="11,72")),
                ("Hitze, draussen kühler: grün", dict(INDOOR="27.5,50", OUTDOOR="24,55")),
                ("Nach dem Ausblenden: Hinweis unten", dict(INDOOR="21,63", OUTDOOR="11,72", AIR_HINT="1"))]
    tw, th, gap, top = 520, 312, 20, 40
    sheet = Image.new("RGB", (3 * tw + 2 * gap, th + top), SURFACE)
    d = ImageDraw.Draw(sheet)
    for i, (label, extra) in enumerate(variants):
        subprocess.run([os.path.join(BUILD, "preview"), "render", os.path.join(ROOT, "host", "demo"),
                        os.path.join(BUILD, f"coach{i}"), "0", now], check=True, stdout=subprocess.DEVNULL,
                       env=dict(STD, **extra))
        im = Image.open(os.path.join(BUILD, f"coach{i}_look.png")).convert("RGB").resize((tw, th), Image.LANCZOS)
        sheet.paste(im, (i * (tw + gap), top))
        d.text((i * (tw + gap), 8), label, font=font(22, True), fill=INK)
    sheet.save(os.path.join(IMG, "lueften_varianten.png"), optimize=True)

    subprocess.run([os.path.join(BUILD, "preview"), "icons", os.path.join(BUILD, "icons.png")], check=True)
    icons = Image.open(os.path.join(BUILD, "icons.png")).convert("RGB").crop((0, 0, 800, 280))
    up(icons, 2).save(os.path.join(IMG, "wettersymbole.png"), optimize=True)


# ------------------------------------------------------------------ dithering
VARIANTS = [("Original", None),
            ("Gewählt (ΔE 10,8)", de.TABLE[0][1]),
            ("paperlesspaper-Standard (ΔE 18,1)", de.TABLE[4][1]),
            ("naiv: reine RGB-Farben (ΔE 24,0)", de.TABLE[5][1])]


def panel_srgb():
    """mean measured palette, white-adapted (as the eye sees it), as 8-bit sRGB"""
    pal = np.mean([de.adapted(t) for t in de.TRUTH], 0)
    return (de.l2s(np.clip(pal, 0, 1)) * 255 + 0.5).astype(np.uint8)


def load_slot(path):
    im = Image.open(path).convert("RGB")
    w, h = im.size
    ch = w * de.H // de.W
    im = im.crop((0, (h - ch) // 2, w, (h - ch) // 2 + ch)).resize((de.W, de.H), Image.LANCZOS)
    return im, de.s2l(np.asarray(im) / 255.0)


def simulate(path, eye=False):
    """index maps shown with the panel colours. eye=True: as seen from a little distance,
    i.e. neighbouring dots mixed in linear light (a browser that shrinks the raw pixels mixes
    them in gamma space instead, which makes linear-light dithering look too dark)."""
    orig, lin = load_slot(path)
    pal = panel_srgb()
    pal_lin = np.mean([de.adapted(t) for t in de.TRUTH], 0)
    tiles = []
    for label, v in VARIANTS:
        if not eye:
            tiles.append((label, orig if v is None else Image.fromarray(pal[de.run_variant(lin, v)])))
            continue
        src = (pal_lin[0] + (1 - pal_lin[0]) * lin) if v is None else pal_lin[de.run_variant(lin, v)]
        seen = np.stack([gaussian_filter(src[..., ch], 1.3, mode="reflect") for ch in range(3)], -1)
        tiles.append((label, Image.fromarray((de.l2s(np.clip(seen, 0, 1)) * 255 + 0.5).astype(np.uint8))))
    return tiles


def dithering():
    tiles = simulate(kodak(3), eye=True)
    k, gap, top = 2, 20, 46
    tw, th = de.W * k, de.H * k
    out = Image.new("RGB", (2 * tw + gap, 2 * (th + top) + gap // 2), SURFACE)
    d = ImageDraw.Draw(out)
    for i, (label, im) in enumerate(tiles):
        x, y = (i % 2) * (tw + gap), (i // 2) * (th + top + gap // 2)
        d.text((x, y + 10), label, font=font(24, i == 1), fill=INK)
        out.paste(im.resize((tw, th), Image.BICUBIC), (x, y + top))
    out.save(os.path.join(IMG, "dithering_vergleich.png"), optimize=True)

    # pixel detail
    tiles = simulate(kodak(23))
    box, k = (150, 28, 222, 82), 5
    cw, chh = (box[2] - box[0]) * k, (box[3] - box[1]) * k
    out = Image.new("RGB", (4 * cw + 3 * 14, chh + 44), SURFACE)
    d = ImageDraw.Draw(out)
    for i, (label, im) in enumerate(tiles):
        x = i * (cw + 14)
        d.text((x, 8), label.split(" (")[0], font=font(22, i == 1), fill=INK)
        out.paste(up(im.crop(box), k), (x, 44))
    out.save(os.path.join(IMG, "dithering_zoom.png"), optimize=True)


# ------------------------------------------------------------------ left button: SRF story or NASA's picture of the day
def demo_galaxy():
    """made-up spiral galaxy for the APOD demo (real APOD pictures are mostly copyrighted)"""
    rng = np.random.default_rng(7)
    W, H = 960, 640
    y, x = np.mgrid[0:H, 0:W].astype(float)
    cx, cy = W * 0.52, H * 0.5
    dx, dy = (x - cx), (y - cy) * 1.7
    r = np.hypot(dx, dy) + 1e-6
    th = np.arctan2(dy, dx)
    img = np.exp(-(r / 38) ** 2)[..., None] * [1.0, 0.85, 0.55] * 1.6
    disk = np.exp(-r / 170)
    img = img + gaussian_filter(((np.cos(2 * (th - np.log(r / 30) / 0.32)) + 1) / 2) ** 3 * disk, 3)[..., None] * [0.45, 0.6, 1.0] * 1.4
    dust = (np.cos(2 * (th - np.log(r / 30) / 0.32) + 0.9) + 1) / 2
    img *= 1 - 0.55 * (gaussian_filter(dust ** 6 * disk, 2) / disk.max())[..., None] * (r < 260)[..., None]
    for _ in range(60):
        a, rr = rng.uniform(0, 2 * np.pi), rng.uniform(70, 230)
        px, py = cx + rr * np.cos(a), cy + rr * np.sin(a) / 1.7
        img += np.exp(-((x - px) ** 2 + (y - py) ** 2) / 8)[..., None] * [1.0, 0.35, 0.6] * rng.uniform(0.4, 1.0)
    stars = np.zeros((H, W))
    stars.flat[rng.integers(0, H * W, 900)] = rng.uniform(0.3, 1.0, 900) ** 3 * 6
    img += gaussian_filter(stars, 0.8)[..., None] * [0.95, 0.95, 1.0]
    img += gaussian_filter(rng.normal(0, 1, (H, W)), 30)[..., None] * [0.03, 0.0, 0.02]
    img = np.clip(img, 0, None)
    img = img / (1 + img)
    Image.fromarray(np.clip(img ** 0.8 * 255, 0, 255).astype(np.uint8)).save(
        os.path.join(ROOT, "host", "demo", "apod.jpg"), quality=88)


def news_or_apod():
    now = open(os.path.join(ROOT, "host", "demo", "now.txt")).read().strip()
    tiles = []
    for label, extra in [("SRF-Meldung", {}), ("linke Taste: NASA-Bild des Tages", {"APOD": "1"})]:
        out = os.path.join(BUILD, "tile_apod" if extra else "tile_srf")
        subprocess.run([os.path.join(BUILD, "preview"), "render", os.path.join(ROOT, "host", "demo"), out, "0", now],
                       check=True, stdout=subprocess.DEVNULL, env=dict(STD, **extra))
        tiles.append((label, Image.open(out + "_look.png").convert("RGB").crop((512, 0, 800, 380))))
    k, gap, top = 2, 40, 44
    tw, th = 288 * k, 380 * k
    im = Image.new("RGB", (2 * tw + gap, th + top), SURFACE)
    d = ImageDraw.Draw(im)
    for i, (label, t) in enumerate(tiles):
        x = i * (tw + gap)
        d.text((x, 8), label, font=font(24, True), fill=INK)
        im.paste(up(t, k), (x, top))
    mx, my = tw + gap // 2, top + th // 2  # a drawn double arrow (the fonts have no ⇄)
    for sy, sx in [(-7, 1), (7, -1)]:
        d.line((mx - 13, my + sy, mx + 13, my + sy), fill=MUTED, width=3)
        tip = mx + 13 * sx
        d.polygon([(tip + 4 * sx, my + sy), (tip - 5 * sx, my + sy - 6), (tip - 5 * sx, my + sy + 6)], fill=MUTED)
    im.save(os.path.join(IMG, "apod.png"), optimize=True)


# ------------------------------------------------------------------ the two dithering methods in the firmware
def dithering_methods():
    """the demo news photo and plain colour patches, dithered by the firmware code (host preview)
    with the measured default and with the epdoptimize port"""
    now = open(os.path.join(ROOT, "host", "demo", "now.txt")).read().strip()
    looks, natives = {}, {}
    for m in ("linear", "epd"):
        subprocess.run([os.path.join(BUILD, "preview"), "render", os.path.join(ROOT, "host", "demo"),
                        os.path.join(BUILD, f"dm_{m}"), "0", now], check=True, stdout=subprocess.DEVNULL,
                       env=dict(os.environ, DITHER=m))
        looks[m] = Image.open(os.path.join(BUILD, f"dm_{m}_look.png")).convert("RGB")
        natives[m] = np.asarray(Image.open(os.path.join(BUILD, f"dm_{m}_native.png")).convert("RGB"))
    ys, xs = np.nonzero((natives["linear"] != natives["epd"]).any(-1))  # the photo is all that differs
    box = (xs.min(), ys.min(), xs.max() + 1, ys.max() + 1)
    swatches = [("Mittelgrau", "128,128,128"), ("Hautton", "224,172,140"), ("Himmel", "110,170,230"),
                ("Laub", "80,120,50"), ("Cyan", "0,255,255")]
    rows = [("Standard: lineares Licht, Sierra Lite", "linear"), ("epdoptimize «balanced» (paperlesspaper)", "epd")]
    k, gap, top, lab = 2, 24, 44, 34
    pw, ph = (box[2] - box[0]) * k, (box[3] - box[1]) * k
    sw_img, cw = {}, (box[2] - box[0]) // len(swatches)
    for _, m in rows:
        out = os.path.join(BUILD, f"sw_{m}.png")
        subprocess.run([os.path.join(BUILD, "preview"), "swatches", out, m] + [c for _, c in swatches], check=True)
        raw = Image.open(out).convert("RGB")
        strip = Image.new("RGB", (cw * len(swatches), raw.height), SURFACE)
        for j in range(len(swatches)):
            strip.paste(raw.crop((j * 120, 0, j * 120 + cw - 2, raw.height)), (j * cw, 0))
        sw_img[m] = up(strip, k)
    W = 2 * pw + gap
    H = top + ph + gap + lab + sw_img["linear"].height + 30
    im = Image.new("RGB", (W, H), SURFACE)
    d = ImageDraw.Draw(im)
    for i, (title, m) in enumerate(rows):
        x = i * (pw + gap)
        d.text((x, 8), title, font=font(24, True), fill=INK)
        im.paste(up(looks[m].crop(box), k), (x, top))
        sw = sw_img[m]
        y = top + ph + gap
        d.text((x, y), "Flächen: " + " · ".join(n for n, _ in swatches), font=font(19), fill=MUTED)
        im.paste(sw, (x, y + lab))
    im = im.crop((0, 0, W, top + ph + gap + lab + sw.height + 4))
    im.save(os.path.join(IMG, "dithering_methoden.png"), optimize=True)


# ------------------------------------------------------------------ updates over the network
def chart_updates():
    """how a release travels: plain text only on the Mac and on the device, ciphertext in between"""
    W, H, k = 1640, 560, 1
    im = Image.new("RGB", (W, H), SURFACE)
    d = ImageDraw.Draw(im)
    green, grey, accent = (229, 243, 233), (238, 238, 235), (0, 110, 60)
    zones = [(20, 520, green, "Klartext und Schlüssel"), (540, 1100, grey, "Die Firmware bleibt verschlüsselt"),
             (1120, 1620, green, "Start erst nach der Prüfung")]
    for x0, x1, col, label in zones:
        d.rounded_rectangle((x0, 20, x1, H - 20), 22, fill=col)
        d.text((x0 + 24, 36), label, font=font(21, True), fill=accent if col == green else MUTED)

    def box(x0, y0, x1, title, lines, step):
        lh = 33
        y1 = y0 + 62 + lh * len(lines)
        d.rounded_rectangle((x0, y0, x1, y1), 16, fill=(255, 255, 255), outline=(205, 204, 196), width=2)
        d.ellipse((x0 + 18, y0 + 16, x0 + 50, y0 + 48), fill=INK)
        d.text((x0 + 34, y0 + 32), str(step), font=font(19, True), fill=(255, 255, 255), anchor="mm")
        d.text((x0 + 62, y0 + 17), title, font=font(23, True), fill=INK)
        for i, t in enumerate(lines):
            d.text((x0 + 24, y0 + 62 + i * lh), t, font=font(20), fill=MUTED)
        return y1

    def arrow(x0, y0, x1, y1, label):
        d.line((x0, y0, x1, y1), fill=INK, width=4)
        import math
        a = math.atan2(y1 - y0, x1 - x0)
        tip = [(x1, y1), (x1 - 18 * math.cos(a - 0.45), y1 - 18 * math.sin(a - 0.45)),
               (x1 - 18 * math.cos(a + 0.45), y1 - 18 * math.sin(a + 0.45))]
        d.polygon(tip, fill=INK)
        mx, my = (x0 + x1) / 2, (y0 + y1) / 2
        if x0 == x1:  # vertical: label to the right of the line
            d.text((mx + 14, my), label, font=font(19, True), fill=INK, anchor="lm")
        else:  # horizontal: label above the line
            d.text((mx, my - 20), label, font=font(19, True), fill=INK, anchor="mm")

    box(50, 90, 490, "tools/release.sh auf dem Mac", ["Firmware bauen", "Mit AES-256-GCM verschlüsseln",
                                                       "Manifest mit ECDSA P-256 signieren", "Paket mit dem Build vergleichen"], 1)
    b2 = box(590, 90, 1050, "Update-Server auf dev", ["Host und Access-JWT prüfen", "Nur manifest.bin und fw-*.enc liefern",
                                                  "Zugriff über die Docker-Bridge"], 2)
    b3 = b2 + 60
    box(590, b3, 1050, "Cloudflare Tunnel + Access", ["lässt nur das Service Token durch", "sonst 401 am Rand"], 3)
    box(1150, 236, 1590, "reTerminal beim Aufwachen", ["Signatur, Version, Layout und Akku prüfen",
                                                       "In den freien App-Slot entschlüsseln", "GCM-Tag und SHA-256 prüfen",
                                                       "Nach dem Bildwechsel bestätigen"], 4)
    arrow(490, 175, 590, 175, "ssh")
    arrow(820, b2, 820, b3, "holt")
    arrow(1050, b3 + 63, 1150, b3 + 63, "HTTPS")
    d.text((W / 2, H - 46), "Der private Signaturschlüssel bleibt auf dem Mac. Das Release-Skript signiert das Manifest automatisch.",
           font=font(19), fill=MUTED, anchor="mm")
    im.save(os.path.join(IMG, "updates.png"), optimize=True)


# ------------------------------------------------------------------ charts
def read_table(name):
    rows = []
    for line in open(os.path.join(LOGS, name), encoding="utf-8"):
        m = re.match(r"\s*([\d.]+)\s{2}(.+)$", line.rstrip())
        if m:
            rows.append((m.group(2), float(m.group(1))))
    return rows


def chart_dithering():
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    from matplotlib.patches import FancyBboxPatch

    srf, kod = read_table("dither_table_srf.log"), read_table("dither_table_kodak.log")
    labels = [l for l, _ in kod]
    series = [("13 SRF-Newsbilder", dict(srf), "#2a78d6"), ("25 Kodak-Testbilder", dict(kod), "#eb6834")]
    plt.rcParams.update({"font.family": "Helvetica Neue", "font.size": 11})
    fig, ax = plt.subplots(figsize=(9, 4.6), dpi=160)
    fig.patch.set_facecolor("#fcfcfb"); ax.set_facecolor("#fcfcfb")
    bh, pitch = 0.30, 1.0
    for si, (name, vals, col) in enumerate(series):
        for i, l in enumerate(labels):
            v = vals[l]
            y = i * pitch + (si - 0.5) * (bh + 0.06)
            ax.add_patch(FancyBboxPatch((0, y - bh / 2), v, bh, boxstyle="round,pad=0,rounding_size=0.08",
                                        mutation_aspect=0.25, linewidth=0, facecolor=col))
            ax.text(v + 0.3, y, f"{v:.1f}".replace(".", ","), va="center", fontsize=9.5, color="#0b0b0b")
    ax.set_yticks([i * pitch for i in range(len(labels))])
    ax.set_yticklabels(labels)
    ax.get_yticklabels()[0].set_fontweight("bold")
    ax.invert_yaxis()
    ax.set_xlim(0, 31)
    ax.set_ylim(len(labels) - 0.4, -0.6)
    ax.set_xlabel("mittlere Farbabweichung ΔE (S-CIELAB) · kleiner ist besser", color="#52514e")
    ax.xaxis.grid(True, color="#e4e3df", linewidth=0.8); ax.set_axisbelow(True)
    for s in ("top", "right", "left"):
        ax.spines[s].set_visible(False)
    ax.spines["bottom"].set_color("#c3c2b7")
    ax.tick_params(axis="y", length=0, colors="#0b0b0b"); ax.tick_params(axis="x", colors="#52514e")
    handles = [plt.Rectangle((0, 0), 1, 1, color=c) for _, _, c in series]
    ax.legend(handles, [n for n, _, _ in series], loc="lower left", bbox_to_anchor=(0, 1.0), ncol=2, frameon=False)
    fig.tight_layout()
    fig.savefig(os.path.join(IMG, "dithering_messung.png"), facecolor=fig.get_facecolor())
    plt.close(fig)


def chart_cycle():
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    # the last wake-up in the log (a timer wake: Wi-Fi without scan, no fuel prices due)
    log = open(os.path.join(LOGS, "geraet_aufwachen.log"), encoding="utf-8").read().split("== eink-dashboard")[-1]

    def ms(*pats):  # sum of the matching durations, 0 if none is in this wake-up
        return sum(int(m.group(1)) for p in pats for m in re.finditer(p, log)) / 1000

    phases = [("WLAN", ms(r"Wi-Fi ok \(.*?in (\d+) ms"), "#2a78d6"),
              ("Wetter", ms(r"weather.json: \d+ bytes in (\d+) ms"), "#eb6834"),
              ("Kalender", ms(r"cal.ics: \d+ bytes in (\d+) ms"), "#1baf7a"),
              ("News", ms(r"news2?.xml: \d+ bytes in (\d+) ms"), "#eda100"),
              ("Foto", ms(r"photo.jpg: \d+ bytes in (\d+) ms"), "#7f63c8"),
              ("Benzin", ms(r"fuel: \d+ bytes in (\d+) ms", r"fuel average: \d+ bytes in (\d+) ms"), "#b5651d"),
              ("Rendern", ms(r"rendered in (\d+) ms"), "#e87ba4"),
              ("Panel-Refresh", ms(r"panel refreshed in (\d+) ms"), "#008300")]
    phases = [p for p in phases if p[1] > 0]
    plt.rcParams.update({"font.family": "Helvetica Neue", "font.size": 11})
    fig, ax = plt.subplots(figsize=(9, 1.9), dpi=160)
    fig.patch.set_facecolor("#fcfcfb"); ax.set_facecolor("#fcfcfb")
    x = 0
    for i, (name, dur, col) in enumerate(phases):
        ax.barh(0, dur - 0.08, left=x + 0.04, height=0.42, color=col, linewidth=0)
        lab = f"{name}\n{dur:.1f} s".replace(".", ",")
        if dur > 8:
            ax.text(x + dur / 2, 0, lab.replace("\n", "  "), ha="center", va="center", color="white", fontweight="bold")
        else:
            ax.text(x + dur / 2, 0.36 if i % 2 == 0 else -0.36, lab, ha="center",
                    va="bottom" if i % 2 == 0 else "top", fontsize=9.5, color="#0b0b0b")
        x += dur
    ax.text(x + 0.6, 0, f"wach {x:.0f} s,\ndann Deep Sleep\nbis :00 / :30".replace(".", ","),
            va="center", fontsize=9.5, color="#52514e")
    ax.set_xlim(0, x + 7); ax.set_ylim(-0.95, 0.95)
    ax.set_yticks([])
    ax.set_xlabel("Sekunden nach dem Aufwachen (gemessen am Gerät)", color="#52514e")
    for s in ("top", "right", "left"):
        ax.spines[s].set_visible(False)
    ax.spines["bottom"].set_color("#c3c2b7"); ax.tick_params(axis="x", colors="#52514e")
    fig.tight_layout()
    fig.savefig(os.path.join(IMG, "ablauf.png"), facecolor=fig.get_facecolor())
    plt.close(fig)


# ------------------------------------------------------------------ test runs
def terminal(blocks, out):
    """renders command + output like a terminal window"""
    f, fb = font(17, mono=True), font(17, bold=True, mono=True)
    lines = []
    for cmd, text in blocks:
        lines.append(("cmd", "$ " + cmd))
        lines += [("out", l) for l in text.rstrip("\n").split("\n")]
        lines.append(("out", ""))
    lines.pop()
    lh, pad, bar = 25, 22, 34
    w = max(int(f.getlength(t)) for _, t in lines) + 2 * pad
    h = bar + pad + lh * len(lines) + pad
    im = Image.new("RGB", (max(w, 760), h), (30, 31, 34))
    d = ImageDraw.Draw(im)
    d.rectangle((0, 0, im.width, bar), fill=(52, 53, 58))
    for i, c in enumerate([(255, 95, 87), (254, 188, 46), (40, 200, 64)]):
        d.ellipse((14 + i * 22, 11, 26 + i * 22, 23), fill=c)
    y = bar + pad
    for kind, t in lines:
        col = (230, 230, 230)
        if kind == "cmd":
            col = (120, 190, 255)
        elif "OK" in t or "Gewählt" in t or " 0 failed" in t:
            col = (110, 215, 120)
        d.text((pad, y), t, font=fb if kind == "cmd" else f, fill=col)
        y += lh
    im.save(out, optimize=True)


def tests():
    ics = open(os.path.join(LOGS, "test_ics.log"), encoding="utf-8").read()
    dt = open(os.path.join(LOGS, "dither_table_kodak.log"), encoding="utf-8").read()
    dt = "\n".join(l for l in dt.splitlines() if not l.startswith("done"))
    core = open(os.path.join(LOGS, "test_core.log"), encoding="utf-8").read()
    terminal([("python3 tests/test_ics.py", ics),
              ("tools/test_core.sh", core),
              ("python3 tools/dither_eval.py table --imgs .cache/kodak", dt)],
             os.path.join(IMG, "tests.png"))


if __name__ == "__main__":
    os.makedirs(IMG, exist_ok=True)
    if not os.path.exists(os.path.join(ROOT, "host", "demo", "apod.jpg")):
        demo_galaxy()
    dashboard()
    news_or_apod()
    dithering()
    dithering_methods()
    chart_dithering()
    chart_updates()
    chart_cycle()
    tests()
    print("docs/img:", ", ".join(sorted(os.listdir(IMG))))
