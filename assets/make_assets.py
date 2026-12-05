#!/usr/bin/env python3
"""Asher OS asset generator.

Makes every picture, icon, loader, wallpaper and font the OS loads from the
iPod's disk, drawn from code so there is no outside artwork in this project.
Everything comes out plain: black backgrounds, white glyphs.

    python3 assets/make_assets.py              # -> build/assets/.rockbox/...
    python3 assets/make_assets.py --builtin    # also redraw the pictures that
                                               #    are compiled into the firmware
                                               #    (boot logo, power-down, USB)

Needs: Python 3.8+, Pillow, numpy. Fonts also need the `convttf` tool, which
build.sh compiles from source/tools/convttf.c (skip fonts with --no-fonts).

Change a look: edit the colours and draw_* functions below, run again, copy
build/assets/.rockbox onto the iPod (or rebuild the zip with build.sh).
"""
import argparse, math, os, shutil, struct, subprocess, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
FONTS = os.path.join(HERE, "fonts")
SS = 4                                   # supersampling for smooth edges

WHITE, BLACK = (255, 255, 255), (0, 0, 0)
GREY1, GREY2, GREY3 = (28, 28, 30), (58, 58, 60), (142, 142, 147)
CREAM = (236, 228, 207)                  # MoonPod text colour (matches moonpod.cfg)


# ---------------------------------------------------------------- file formats
def rgb565(img):
    a = np.asarray(img.convert("RGB"), dtype=np.uint16)
    return (((a[..., 0] >> 3) << 11) | ((a[..., 1] >> 2) << 5) | (a[..., 2] >> 3)).astype("<u2")


def save_asi(img, path):
    """ASI1: u16 w, u16 h, rgb565 pixels, then one alpha byte per pixel."""
    img = img.convert("RGBA")
    w, h = img.size
    with open(path, "wb") as f:
        f.write(b"ASI1" + struct.pack("<HH", w, h))
        f.write(rgb565(img).tobytes())
        f.write(np.asarray(img)[..., 3].astype(np.uint8).tobytes())


def save_awp(frames, ms, path):
    """AWP1: u16 w, h, frame count, ms per frame, then rgb565 frames."""
    w, h = frames[0].size
    with open(path, "wb") as f:
        f.write(b"AWP1" + struct.pack("<HHHH", w, h, len(frames), ms))
        for fr in frames:
            f.write(rgb565(fr).tobytes())


def save_bmp(img, path):
    img.convert("RGB").save(path)        # 24-bit BMP; Rockbox converts at build/load time


def font(name, px):
    return ImageFont.truetype(os.path.join(FONTS, name + ".ttf"), px)


# ---------------------------------------------------------------- drawing kit
def canvas(w, h, bg=(0, 0, 0, 0)):
    im = Image.new("RGBA", (w * SS, h * SS), bg)
    return im, ImageDraw.Draw(im)


def done(im, w, h):
    return im.resize((w, h), Image.LANCZOS)


def glyph(d, kind, cx, cy, r, col):
    """Draw a menu glyph centred at (cx, cy), roughly r big (all in SS units)."""
    if kind == "music":                  # two beamed notes
        hw, hh = r * 0.30, r * 0.22
        for x in (cx - r * 0.42, cx + r * 0.38):
            y = cy + r * 0.48 if x < cx else cy + r * 0.34
            d.ellipse([x - hw, y - hh, x + hw, y + hh], fill=col)
            d.rectangle([x + hw - r * 0.12, y - r * 0.95, x + hw, y], fill=col)
        x0, x1 = cx - r * 0.42 + hw - r * 0.12, cx + r * 0.38 + hw
        d.polygon([(x0, cy - r * 0.47), (x1, cy - r * 0.61), (x1, cy - r * 0.38), (x0, cy - r * 0.24)], fill=col)
    elif kind == "play":
        d.polygon([(cx - r * 0.42, cy - r * 0.62), (cx + r * 0.62, cy), (cx - r * 0.42, cy + r * 0.62)], fill=col)
    elif kind == "pause":
        for x in (cx - r * 0.42, cx + r * 0.14):
            d.rectangle([x, cy - r * 0.6, x + r * 0.28, cy + r * 0.6], fill=col)
    elif kind == "settings":             # gear
        pts = []
        for i in range(48):
            a = i / 48 * 2 * math.pi
            rr = r * (0.78 if (i // 3) % 2 == 0 else 0.6)
            pts.append((cx + rr * math.cos(a), cy + rr * math.sin(a)))
        d.polygon(pts, fill=col)
        d.ellipse([cx - r * 0.26, cy - r * 0.26, cx + r * 0.26, cy + r * 0.26], fill=(0, 0, 0, 0))
    elif kind == "stats":                # three bars
        bw = r * 0.34
        for i, hgt in enumerate((0.55, 0.95, 1.3)):
            x = cx - r * 0.62 + i * r * 0.46
            d.rounded_rectangle([x, cy + r * 0.62 - r * hgt, x + bw, cy + r * 0.62], r * 0.06, fill=col)
    elif kind in ("next", "prev", "ff", "rew"):
        flip = kind in ("prev", "rew")
        def tri(x0):
            p = [(x0, cy - r * 0.55), (x0 + r * 0.55, cy), (x0, cy + r * 0.55)]
            return [(2 * cx - x, y) for x, y in p] if flip else p
        d.polygon(tri(cx - r * 0.6), fill=col)
        d.polygon(tri(cx - r * 0.05), fill=col)
        if kind in ("next", "prev"):
            x = cx + r * 0.5 if not flip else cx - r * 0.62
            d.rectangle([x, cy - r * 0.55, x + r * 0.12, cy + r * 0.55], fill=col)


def icon(kind, size, shape, selected, pixel=False):
    """One main-menu icon: a glyph on a plain dark tile."""
    im, d = canvas(size, size)
    s = size * SS
    pad = SS * 2
    ring = WHITE if selected else GREY2
    wd = SS * (3 if selected else 2) * (3 if pixel else 1)   # pixel icons shrink 3x, so thicker
    if shape == "circle":
        d.ellipse([pad, pad, s - pad, s - pad], fill=GREY1, outline=ring, width=wd)
    else:
        d.rounded_rectangle([pad, pad, s - pad, s - pad], s * 0.22, fill=GREY1, outline=ring, width=wd)
    glyph(d, kind, s / 2, s / 2, s * 0.27, WHITE)
    out = done(im, size, size)
    if pixel:                            # chunky pixel look for MoonPod
        small = out.resize((size // 3, size // 3), Image.BILINEAR)
        out = small.resize((size, size), Image.NEAREST)
        a = np.asarray(out).copy()
        a[..., 3] = np.where(a[..., 3] > 100, 255, 0)
        out = Image.fromarray(a, "RGBA")
    return out


def text_img(txt, fnt, col, outline=None, h=None):
    l, t, r, b = fnt.getbbox(txt)
    w, hh = r - l + 4, (h or (b - t + 4))
    im = Image.new("RGBA", (w, hh), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    y = (hh - (b - t)) // 2 - t
    if outline:
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                d.text((2 - l + dx, y + dy), txt, font=fnt, fill=outline)
    d.text((2 - l, y), txt, font=fnt, fill=col)
    return im


def spinner_frames(w, h, n, bg, fg, label=None, cy=None, rad=None):
    """iOS-style spinner: 12 spokes, the bright one walks round."""
    frames = []
    rad = rad or min(w, h) * 0.22
    cy = cy if cy is not None else h / 2
    for f in range(n):
        im, d = canvas(w, h, bg + (255,))
        cx, c = w * SS / 2, cy * SS
        for i in range(12):
            a = (i / 12) * 2 * math.pi - math.pi / 2
            k = ((i - f * 12 / n) % 12) / 12          # 0..1, 1 = head
            col = tuple(int(bg[j] + (fg[j] - bg[j]) * (0.2 + 0.8 * k)) for j in range(3))
            r0, r1 = rad * 0.5 * SS, rad * SS
            d.line([(cx + r0 * math.cos(a), c + r0 * math.sin(a)),
                    (cx + r1 * math.cos(a), c + r1 * math.sin(a))], fill=col, width=int(rad * 0.22 * SS))
        if label:
            fnt = font("Inter-SemiBold", 15 * SS)
            tw = d.textlength(label, font=fnt)
            d.text((cx - tw / 2, (h - 26) * SS), label, font=fnt, fill=fg)
        frames.append(done(im, w, h).convert("RGB"))
    return frames


def moon(phase, size, lit=CREAM, dark=(40, 40, 50)):
    """phase 0..7: new, waxing crescent, first quarter, waxing gibbous, full, ..."""
    s = size * SS
    yy, xx = np.mgrid[0:s, 0:s]
    x = (xx - s / 2 + 0.5) / (s / 2 - SS)
    y = (yy - s / 2 + 0.5) / (s / 2 - SS)
    inside = x * x + y * y <= 1
    a = phase / 8 * 2 * math.pi
    edge = math.cos(a) * np.sqrt(np.clip(1 - y * y, 0, 1))
    on = (x > edge) if phase <= 4 else (x < -edge)
    img = np.zeros((s, s, 4), np.uint8)
    img[inside & on] = lit + (255,)
    img[inside & ~on] = dark + (255,)
    return Image.fromarray(img, "RGBA").resize((size, size), Image.LANCZOS)


def stats_bg():
    """Stats: four plain windows. Positions must match ART_/WALL_/INFO_/MOON_
    in source/apps/asher/asher_stats.c (the code draws inside the bodies)."""
    im = Image.new("RGB", (320, 240), BLACK)
    d = ImageDraw.Draw(im)
    f = font("Inter-SemiBold", 10)
    for (x0, y0, x1, y1), title in (((6, 36, 134, 174), "artwork"), ((140, 36, 314, 174), "wallpaper"),
                                    ((6, 181, 206, 236), "now playing"), ((212, 181, 314, 236), "moon")):
        d.rounded_rectangle([x0, y0, x1, y1], 4, fill=(242, 242, 247))
        d.rounded_rectangle([x0, y0, x1, y0 + 14], 4, fill=(44, 44, 48))
        d.rectangle([x0, y0 + 8, x1, y0 + 14], fill=(44, 44, 48))
        d.text((x0 + 5, y0 + 7), title, font=f, fill=WHITE, anchor="lm")
    return im


# ---------------------------------------------------------------- wallpapers
def wall_frames(kind, n=8, w=320, h=240):
    rng = np.random.default_rng(7)
    frames = []
    yy = np.linspace(0, 1, h)[:, None, None]

    def grad(top, bot):
        g = np.array(top)[None, None, :] * (1 - yy) + np.array(bot)[None, None, :] * yy
        return np.repeat(g, w, axis=1)

    stars = rng.integers(0, [w, h * 2 // 3], size=(70, 2))
    phase = rng.random(70) * 2 * math.pi
    drops = rng.integers(0, [w, h], size=(90, 2))
    for f in range(n):
        t = f / n
        if kind in ("sky_morning", "sky_midday", "sky_night", "stars", "moonnight"):
            top, bot = {"sky_morning": ((40, 60, 110), (230, 150, 110)),
                        "sky_midday": ((40, 110, 200), (150, 200, 240)),
                        "sky_night": ((5, 8, 25), (25, 30, 60)),
                        "stars": ((0, 0, 0), (0, 0, 0)),
                        "moonnight": ((8, 10, 30), (20, 22, 55))}[kind]
            a = grad(top, bot)
            if kind in ("sky_night", "stars", "moonnight"):
                for (sx, sy), p in zip(stars, phase):
                    v = 120 + 135 * (0.5 + 0.5 * math.sin(p + t * 2 * math.pi))
                    a[sy, sx] = (v, v, v)
            im = Image.fromarray(a.astype(np.uint8))
            if kind == "moonnight":
                im.paste(moon(3, 60), (230, 30), moon(3, 60))
        elif kind == "rain":
            im = Image.fromarray(grad((10, 12, 18), (20, 24, 32)).astype(np.uint8))
            d = ImageDraw.Draw(im)
            for x, y in drops:
                y2 = (y + t * h) % h
                d.line([(x, y2), (x - 2, y2 + 9)], fill=(90, 100, 120))
        elif kind == "waves":
            im = Image.new("RGB", (w, h), (12, 14, 20))
            d = ImageDraw.Draw(im)
            for k in range(7):
                pts = [(x, 120 + k * 16 - 40 + 10 * math.sin(x / 40 + k * 0.7 + t * 2 * math.pi))
                       for x in range(0, w + 4, 4)]
                c = 60 + k * 18
                d.line(pts, fill=(c, c, c + 10), width=2)
        elif kind == "gradient":
            s = 0.5 + 0.5 * math.sin(t * 2 * math.pi)
            im = Image.fromarray(grad((20 + 20 * s, 20, 40), (10, 30 + 20 * s, 50)).astype(np.uint8))
        frames.append(im.convert("RGB"))
    return frames


WALLPAPERS = ["sky_morning", "sky_midday", "sky_night", "stars", "rain", "waves", "gradient", "moonnight"]


# ---------------------------------------------------------------- skins
def bar_from(top, bot, line, w=320, h=30):
    yy = np.linspace(0, 1, h)[:, None, None]
    a = np.array(top)[None, None] * (1 - yy) + np.array(bot)[None, None] * yy
    a = np.repeat(a, w, axis=1)
    a[-1] = line
    return Image.fromarray(a.astype(np.uint8))


SKINS = {   # name: (bar top, bar bottom, line, body top, body bottom)
    "asher_dark":     ((20, 20, 24), (10, 10, 12), (60, 60, 64), (0, 0, 0), (0, 0, 0)),
    "asher_orig":     ((236, 236, 240), (200, 202, 208), (150, 150, 156), (255, 255, 255), (255, 255, 255)),
    "asher_darkpod":  ((40, 40, 44), (20, 20, 22), (70, 70, 74), (0, 0, 0), (0, 0, 0)),
    "asher_modern27": ((242, 242, 247), (242, 242, 247), (229, 229, 234), (242, 242, 247), (242, 242, 247)),
    "asher_moon":     ((10, 10, 14), (10, 10, 14), (60, 58, 70), (10, 10, 14), (10, 10, 14)),
}


def skin_back(top, bot, line, b0, b1):
    im = Image.new("RGB", (320, 240))
    im.paste(bar_from(top, bot, line), (0, 0))
    yy = np.linspace(0, 1, 210)[:, None, None]
    body = np.repeat(np.array(b0)[None, None] * (1 - yy) + np.array(b1)[None, None] * yy, 320, axis=1)
    im.paste(Image.fromarray(body.astype(np.uint8)), (0, 30))
    return im


# ---------------------------------------------------------------- built-in pictures
MAGENTA = (255, 0, 255)                   # Rockbox's "transparent" colour


def key(im):
    """Drawn on black so soft edges blend to black; then pure black -> transparent."""
    a = np.asarray(im.convert("RGB")).copy()
    a[a.max(axis=2) < 12] = MAGENTA
    return Image.fromarray(a)


def builtin(dst):
    big = font("Inter-ExtraBold", 54)
    small = font("Inter-SemiBold", 14)

    def screen(lines):
        im = Image.new("RGB", (320, 240), BLACK)
        d = ImageDraw.Draw(im)
        for txt, fnt, col, y in lines:
            d.text((160, y), txt, font=fnt, fill=col, anchor="mm")
        return im

    # boot logo (file name kept, picture is full screen)
    save_bmp(screen([("ASHER OS", big, WHITE, 108), ("open source iPod firmware", small, GREY3, 150)]),
             os.path.join(dst, "rockboxlogo.320x98x16.bmp"))
    im = Image.new("RGB", (220, 68), BLACK)
    ImageDraw.Draw(im).text((110, 34), "ASHER OS", font=font("Inter-ExtraBold", 34), fill=WHITE, anchor="mm")
    save_bmp(im, os.path.join(dst, "rockboxlogo.220x68x16.bmp"))
    # power down: background, the "sun" that sinks, and the 5..1 countdown digits
    pd = screen([("Powering down", font("Inter-Bold", 22), WHITE, 186),
                 ("press Menu to cancel", small, GREY3, 222)])
    ImageDraw.Draw(pd).line([(40, 150), (280, 150)], fill=GREY2, width=1)
    save_bmp(pd, os.path.join(dst, "pdsky.320x240x16.bmp"))
    sun = Image.new("RGB", (94, 94), BLACK)
    ImageDraw.Draw(sun).ellipse([4, 4, 89, 89], fill=GREY2)   # grey, so the white digits show on it
    save_bmp(key(sun), os.path.join(dst, "pdsun.94x94x16.bmp"))
    dig = Image.new("RGB", (380, 104), BLACK)
    dd = ImageDraw.Draw(dig)
    for i, n in enumerate("54321"):
        dd.text((38 + i * 76, 52), n, font=font("Inter-ExtraBold", 90), fill=WHITE, anchor="mm")
    save_bmp(key(dig), os.path.join(dst, "pddigits.380x104x16.bmp"))
    # USB screens
    save_bmp(screen([("Connected", font("Inter-Bold", 30), WHITE, 150),
                     ("drag music onto the iPod drive", small, GREY3, 186),
                     ("eject it before unplugging", small, GREY3, 206)]),
             os.path.join(dst, "usbbg.320x240x16.bmp"))
    save_bmp(screen([("OK to disconnect", font("Inter-Bold", 30), WHITE, 120)]),
             os.path.join(dst, "usbok.320x240x16.bmp"))
    st = Image.new("RGB", (176, 116), BLACK)
    d = ImageDraw.Draw(st)
    d.rounded_rectangle([40, 30, 150, 86], 10, fill=GREY2, outline=WHITE, width=3)
    d.rectangle([14, 42, 42, 74], fill=GREY3)
    d.rectangle([20, 50, 28, 56], fill=GREY1)
    d.rectangle([20, 60, 28, 66], fill=GREY1)
    save_bmp(key(st), os.path.join(dst, "usbstick.176x116x16.bmp"))


# ---------------------------------------------------------------- 3D lettering (.atf)
def make_atf(path, h, cap_w):
    """ATF1: u8 height, first char, count, pad; per glyph u16 x, u8 width,
    u8 advance; u16 atlas width; then 3 planes (outline, 3D side, face) of
    atlas_width * height bytes. Letters are Oswald Bold (SIL OFL)."""
    first, count = 32, 95
    size = h
    while True:                          # biggest size whose letters + 3px fit the height
        f = font("Oswald-Bold", size)
        _, t, _, b = f.getbbox("ÅHgjy|")
        if b - t + (3 if h >= 20 else 2) <= h:
            break
        size -= 1
    base = 1 - t
    glyphs = []
    for c in range(first, first + count):
        ch = chr(c)
        adv = int(round(f.getlength(ch)))
        w = adv + 3
        m = Image.new("L", (w, h), 0)
        ImageDraw.Draw(m).text((1, base), ch, font=f, fill=255)
        face = np.asarray(m) > 100
        side = np.zeros_like(face)
        side[1:, 1:] |= face[:-1, :-1]
        if h >= 20:                      # deeper 3D side only on the big size
            side[2:, 2:] |= face[:-2, :-2]
        solid = face | side
        out = solid.copy()
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                out |= np.roll(np.roll(solid, dy, 0), dx, 1)
        glyphs.append((out, side & ~face, face, w, adv + 1))
    aw = sum(g[3] for g in glyphs)
    assert aw <= cap_w, f"{path}: atlas {aw} wider than the firmware buffer {cap_w}"
    planes = [np.zeros((h, aw), np.uint8) for _ in range(3)]
    meta, x = b"", 0
    for out, side, face, w, adv in glyphs:
        for p, m in zip(planes, (out, side, face)):
            p[:, x:x + w] = m * 255
        meta += struct.pack("<HBB", x, w, adv)
        x += w
    with open(path, "wb") as fh:
        fh.write(b"ATF1" + bytes([h, first, count, 0]) + meta + struct.pack("<H", aw))
        for p in planes:
            fh.write(p.tobytes())


# ---------------------------------------------------------------- fonts
FONT_LIST = [  # output name, source ttf, pixel size
    ("13-Inter-Regular", "Inter-Regular", 13), ("13-Inter-SemiBold", "Inter-SemiBold", 13),
    ("15-Inter-SemiBold", "Inter-SemiBold", 15), ("20-Inter-SemiBold", "Inter-SemiBold", 20),
    ("22-Inter-ExtraBold", "Inter-ExtraBold", 22), ("26-InterDisplay-Bold", "Inter-Bold", 26),
    ("13-Nunito-SemiBold", "Nunito-SemiBold", 13), ("13-Nunito-Bold", "Nunito-Bold", 13),
    ("15-Nunito-ExtraBold", "Nunito-ExtraBold", 15), ("19-Nunito-ExtraBold", "Nunito-ExtraBold", 19),
    ("14-PixelifyCrisp", "PixelifySans-Regular", 14), ("18-PixelifyCrisp", "PixelifySans-Regular", 18),
    ("22-PixelifyCrisp", "PixelifySans-Regular", 22), ("21-Jacquard12", "Jacquard12-Regular", 21),
    ("10-Asher-Retro", "VT323-Regular", 10), ("20-Asher-Retro", "VT323-Regular", 20),
]


def make_fonts(dst, convttf):
    for out, src, px in FONT_LIST:
        subprocess.run([convttf, "-p", str(px), "-s", "32", "-l", "383", "-o",
                        os.path.join(dst, out + ".fnt"), os.path.join(FONTS, src + ".ttf")],
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for f in os.listdir(FONTS):
        if f.endswith("-OFL.txt"):
            shutil.copy(os.path.join(FONTS, f), dst)


# ---------------------------------------------------------------- main
def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "assets"))
    ap.add_argument("--builtin", action="store_true", help="redraw firmware pictures in source/")
    ap.add_argument("--no-fonts", action="store_true")
    ap.add_argument("--convttf", default=os.path.join(ROOT, "build", "convttf"))
    a = ap.parse_args()

    rb = os.path.join(a.out, ".rockbox")
    ui, wp = os.path.join(rb, "asher", "ui"), os.path.join(rb, "asher", "wallpaper")
    for p in (ui, wp, os.path.join(rb, "fonts")):
        os.makedirs(p, exist_ok=True)

    # main menu icons: plain (Retro), m_ (Modern), md_ (Dark), p_ (MoonPod)
    for kind in ("music", "play", "settings", "stats"):
        for pre, size, sel, shape, pix in (("", 66, 80, "circle", False), ("m_", 78, 92, "square", False),
                                           ("md_", 54, 62, "square", False), ("p_", 66, 80, "circle", True)):
            save_asi(icon(kind, size, shape, False, pix), os.path.join(ui, f"{pre}{kind}.asi"))
            save_asi(icon(kind, sel, shape, True, pix), os.path.join(ui, f"{pre}{kind}_s.asi"))
    lbl = font("Inter-Bold", 13)
    for k, t in (("music", "Music"), ("play", "Now Playing"), ("settings", "Settings"), ("stats", "Stats")):
        save_asi(text_img(t, lbl, WHITE, BLACK, 17), os.path.join(ui, f"lbl_{k}.asi"))
    # status bars and plain backgrounds
    save_asi(bar_from((20, 20, 24), (10, 10, 12), (60, 60, 64)), os.path.join(ui, "bar_dark.asi"))
    save_asi(bar_from((236, 236, 240), (200, 202, 208), (150, 150, 156)), os.path.join(ui, "bar_light.asi"))
    save_asi(bar_from((248, 248, 250), (248, 248, 250), (229, 229, 234)), os.path.join(ui, "bar_modern.asi"))
    save_asi(Image.new("RGB", (320, 240), BLACK), os.path.join(ui, "m_npbg.asi"))
    save_asi(stats_bg(), os.path.join(ui, "stats_bg.asi"))
    # small transport buttons (Modern now playing)
    for k in ("ff", "next", "prev", "rew"):
        im, d = canvas(14, 14)
        glyph(d, k, 7 * SS, 7 * SS, 6 * SS, GREY3)
        save_asi(done(im, 14, 14), os.path.join(ui, f"m_np_{k}.asi"))
    for k in ("play", "pause"):
        im, d = canvas(30, 30)
        d.ellipse([SS, SS, 29 * SS, 29 * SS], fill=GREY1)
        glyph(d, k, 15 * SS + (SS if k == "play" else 0), 15 * SS, 8 * SS, WHITE)
        save_asi(done(im, 30, 30), os.path.join(ui, f"m_np_{k}.asi"))
    # no-artwork placeholder
    im, d = canvas(70, 70)
    d.rounded_rectangle([0, 0, 70 * SS - 1, 70 * SS - 1], 10 * SS, fill=GREY1)
    glyph(d, "music", 35 * SS, 35 * SS, 20 * SS, GREY3)
    save_asi(done(im, 70, 70), os.path.join(ui, "note.asi"))
    # moon phases, MoonPod logo and mascot
    for i in range(8):
        save_asi(moon(i, 34), os.path.join(ui, f"moon{i}.asi"))
    save_asi(text_img("MoonPod", font("Jacquard12-Regular", 26), CREAM, None, 28), os.path.join(ui, "mp_logo.asi"))
    m = Image.new("RGBA", (44, 40), (0, 0, 0, 0))
    m.paste(moon(1, 36), (4, 2), moon(1, 36))
    save_asi(m, os.path.join(ui, "mp_mascot.asi"))
    # loaders (spinners) and USB animations
    save_awp(spinner_frames(112, 112, 12, BLACK, WHITE), 90, os.path.join(ui, "ldr_moon.awp"))
    save_awp(spinner_frames(113, 150, 12, BLACK, WHITE, "Loading", cy=60), 80, os.path.join(ui, "ldr_music.awp"))
    save_awp(spinner_frames(194, 72, 12, BLACK, WHITE, rad=22), 80, os.path.join(ui, "ldr_np.awp"))
    save_awp(spinner_frames(320, 175, 12, BLACK, WHITE, rad=26), 90, os.path.join(ui, "ldr_stats.awp"))
    save_awp(spinner_frames(100, 120, 12, WHITE, (60, 60, 67), "Loading", cy=48), 90, os.path.join(ui, "m_ldr.awp"))
    usb = []
    for f in range(12):
        im, d = canvas(100, 132, WHITE + (255,))
        d.rounded_rectangle([30 * SS, 40 * SS, 70 * SS, 100 * SS], 8 * SS, fill=(60, 60, 67))
        d.rectangle([38 * SS, 22 * SS, 62 * SS, 40 * SS], fill=GREY3)
        for k in range(3):
            on = (f // 4) == k
            d.ellipse([(36 + k * 12) * SS, 112 * SS, (42 + k * 12) * SS, 118 * SS],
                      fill=(60, 60, 67) if on else (200, 200, 205))
        usb.append(done(im, 100, 132).convert("RGB"))
    save_awp(usb, 120, os.path.join(ui, "m_usb.awp"))
    tf = font("Inter-Bold", 24)
    txt = []
    for t in ("Connected", "OK to disconnect"):
        im = Image.new("RGB", (260, 36), WHITE)
        ImageDraw.Draw(im).text((130, 18), t, font=tf, fill=BLACK, anchor="mm")
        txt.append(im)
    save_awp(txt, 1000, os.path.join(ui, "m_usbtxt.awp"))
    # 3D lettering; widths must fit the buffers in asher_font3d.c (32*1300, 20*900, 16*760)
    make_atf(os.path.join(ui, "f3d_big.atf"), 26, 32 * 1300 // 26)
    make_atf(os.path.join(ui, "f3d_small.atf"), 16, 20 * 900 // 16)
    make_atf(os.path.join(ui, "f3d_tiny.atf"), 12, 16 * 760 // 12)
    with open(os.path.join(ui, "version.txt"), "w") as f:
        f.write("2.7\n")   # must match ASHER_ASSETS_VERSION in asher_ui.h

    # wallpapers: full size, _p (224x168 preview) and _s (160x120 small)
    for name in WALLPAPERS:
        fr = wall_frames(name)
        save_awp(fr, 150, os.path.join(wp, name + ".awp"))
        save_awp([x.resize((224, 168), Image.LANCZOS) for x in fr], 150, os.path.join(wp, name + "_p.awp"))
        save_awp([x.resize((160, 120), Image.LANCZOS) for x in fr], 150, os.path.join(wp, name + "_s.awp"))

    # themes, skins (text files copied, skin pictures drawn here)
    shutil.copytree(os.path.join(HERE, "themes"), os.path.join(rb, "asher", "themes"), dirs_exist_ok=True)
    wps = os.path.join(rb, "wps")
    shutil.copytree(os.path.join(HERE, "wps"), wps, dirs_exist_ok=True)
    for name, (t, b, l, b0, b1) in SKINS.items():
        os.makedirs(os.path.join(wps, name), exist_ok=True)
        save_bmp(skin_back(t, b, l, b0, b1), os.path.join(wps, name, "back.bmp"))
        save_bmp(bar_from(t, b, l), os.path.join(wps, name, "bar.bmp"))

    if not a.no_fonts:
        if not os.path.exists(a.convttf):
            sys.exit("convttf not found: run ./build.sh fonts (or pass --convttf PATH, or --no-fonts)")
        make_fonts(os.path.join(rb, "fonts"), a.convttf)
    if a.builtin:
        builtin(os.path.join(ROOT, "source", "apps", "bitmaps", "native"))
    print("assets written to", a.out)


if __name__ == "__main__":
    main()
