# -*- coding: utf-8 -*-
"""
Nyxia XP - pipeline asset (3/3): puntatori del mouse in stile Windows XP.

Disegnati in vettoriale (spazio 32x32) e renderizzati a 32/48/64/96/128 px con
supersampling: nitidi a ogni scala DPI. La freccia a 32 px e' la bitmap classica.
Output: Dati/cursori/*.cur e *.ani (clessidra animata con sabbia che scende e capovolgimento).
"""
import sys, os, struct, io, math
sys.path.append(os.path.expandvars(r"%APPDATA%\Python\Python314\site-packages"))
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "NyxiaXP", "Dati", "cursori")
PREV = sys.argv[1] if len(sys.argv) > 1 else None
os.makedirs(OUT, exist_ok=True)
SIZES = [32, 48, 64, 96, 128]
SS = 8  # supersampling

BLACK = (0, 0, 0, 255)
WHITE = (255, 255, 255, 255)

# ------------------------------------------------------------------ primitive
class Canvas:
    """Disegno in unita' 32x32, raster a size*SS."""
    def __init__(self, size):
        self.size = size
        self.k = size / 32.0
        self.n = size * SS
        self.img = Image.new("RGBA", (self.n, self.n), (0, 0, 0, 0))

    def P(self, pts, dx=0, dy=0, s=1.0, cx=0, cy=0):
        f = self.k * SS
        return [((cx + (x - cx) * s + dx) * f, (cy + (y - cy) * s + dy) * f) for x, y in pts]

    def mask(self):
        return Image.new("L", (self.n, self.n), 0)

    def erode(self, m, units):
        r = max(1, int(round(units * self.k * SS)))
        a = np.asarray(m) > 127
        # erosione con elemento circolare via distanza (veloce con numpy: shift ripetuti)
        out = a.copy()
        for dy in range(-r, r + 1):
            for dx in range(-r, r + 1):
                if dx * dx + dy * dy > r * r:
                    continue
                sh = np.zeros_like(a)
                ys = slice(max(0, dy), self.n + min(0, dy)); yd = slice(max(0, -dy), self.n + min(0, -dy))
                xs = slice(max(0, dx), self.n + min(0, dx)); xd = slice(max(0, -dx), self.n + min(0, -dx))
                sh[yd, xd] = a[ys, xs]
                out &= sh
        return Image.fromarray((out * 255).astype(np.uint8), "L")

    def outlined(self, shape_mask, outline=1.0, fill=WHITE, stroke=BLACK):
        """Forma piena 'stroke' con interno 'fill' (bordo di 'outline' unita')."""
        inner = self.erode(shape_mask, outline)
        self.img.paste(Image.new("RGBA", self.img.size, stroke), (0, 0), shape_mask)
        self.img.paste(Image.new("RGBA", self.img.size, fill), (0, 0), inner)

    def poly_mask(self, pts, **kw):
        m = self.mask()
        ImageDraw.Draw(m).polygon(self.P(pts, **kw), fill=255)
        return m

    def result(self):
        return self.img.convert("RGBa").resize((self.size, self.size), Image.LANCZOS).convert("RGBA")

def union(*ms):
    a = np.zeros_like(np.asarray(ms[0]), dtype=np.uint8)
    for m in ms:
        a = np.maximum(a, np.asarray(m))
    return Image.fromarray(a, "L")

# ------------------------------------------------------------------ freccia
ARROW_BITMAP = [
    "B...........",
    "BB..........",
    "BWB.........",
    "BWWB........",
    "BWWWB.......",
    "BWWWWB......",
    "BWWWWWB.....",
    "BWWWWWWB....",
    "BWWWWWWWB...",
    "BWWWWWWWWB..",
    "BWWWWWWWWWB.",
    "BWWWWWWBBBBB",
    "BWWWBWWB....",
    "BWWBBWWB....",
    "BWB..BWWB...",
    "BB...BWWB...",
    "B.....BWWB..",
    "......BWWB..",
    ".......BB...",
]
ARROW_POLY = [(0, 0), (12, 11.2), (12, 12), (7.9, 12), (10.15, 17.2), (9.2, 19), (7.4, 19), (5.1, 13.6), (4.5, 13.2), (1, 16.6), (0, 17)]

def draw_arrow(cv, dx=0, dy=0):
    if cv.size == 32 and dx == 0 and dy == 0:
        return None
    cv.outlined(cv.poly_mask(ARROW_POLY, dx=dx, dy=dy), 1.0)

def arrow_img(size):
    if size == 32:
        im = Image.new("RGBA", (32, 32), (0, 0, 0, 0))
        for y, row in enumerate(ARROW_BITMAP):
            for x, ch in enumerate(row):
                if ch == "B": im.putpixel((x, y), BLACK)
                elif ch == "W": im.putpixel((x, y), WHITE)
        return im
    cv = Canvas(size); draw_arrow(cv); return cv.result()

# ------------------------------------------------------------------ clessidra
def hourglass(cv, t, cx=16, cy=16, s=1.0, rot=0.0):
    """t = 0..1 avanzamento della sabbia. Disegna su un livello separato (per ruotarlo)."""
    layer = Canvas(cv.size)
    P = lambda pts: [(cx + (x - 16) * s, cy + (y - 16) * s) for x, y in pts]
    cap_t = P([(8.5, 4.5), (23.5, 4.5), (23.5, 7.6), (8.5, 7.6)])
    cap_b = P([(8.5, 24.4), (23.5, 24.4), (23.5, 27.5), (8.5, 27.5)])
    glass = P([(10, 7.4), (22, 7.4), (22, 10.2), (17.2, 15.2), (17.2, 16.8), (22, 21.8), (22, 24.6),
               (10, 24.6), (10, 21.8), (14.8, 16.8), (14.8, 15.2), (10, 10.2)])
    gm = layer.poly_mask(glass)
    inner = layer.erode(gm, 1.0)
    layer.img.paste(Image.new("RGBA", layer.img.size, BLACK), (0, 0), gm)
    layer.img.paste(Image.new("RGBA", layer.img.size, (250, 252, 255, 255)), (0, 0), inner)
    # sabbia
    f = layer.k * SS
    ia = np.asarray(inner) > 127
    yy = (np.arange(layer.n)[:, None] / f).repeat(layer.n, 1)
    xx = (np.arange(layer.n)[None, :] / f).repeat(layer.n, 0)
    top0, neck, bot1 = cy + (8.6 - 16) * s, cy, cy + (23.6 - 16) * s
    lvl_top = top0 + (neck - top0) * (0.15 + 0.85 * t)            # superficie che scende
    sand_top = ia & (yy >= lvl_top) & (yy <= neck)
    pile_h = (bot1 - neck) * (0.08 + 0.80 * t)
    mound = bot1 - pile_h - 1.6 * s * (1 - np.clip(np.abs(xx - cx) / (5.5 * s), 0, 1))
    sand_bot = ia & (yy >= mound) & (yy > neck)
    stream = ia & (np.abs(xx - cx) < 0.55 * s) & (yy > neck - 0.5) & (yy < bot1) & (t < 0.97)
    sand = sand_top | sand_bot | stream
    sand_col = Image.new("RGBA", layer.img.size, (40, 40, 40, 255))
    layer.img.paste(sand_col, (0, 0), Image.fromarray((sand * 255).astype(np.uint8), "L"))
    for cap in (cap_t, cap_b):
        m = layer.poly_mask(cap)
        layer.img.paste(Image.new("RGBA", layer.img.size, BLACK), (0, 0), m)
        hi = layer.poly_mask([(cap[0][0] + 1.2 * s, cap[0][1] + 0.8 * s), (cap[1][0] - 1.2 * s, cap[1][1] + 0.8 * s),
                              (cap[1][0] - 1.2 * s, cap[1][1] + 1.6 * s), (cap[0][0] + 1.2 * s, cap[0][1] + 1.6 * s)])
        layer.img.paste(Image.new("RGBA", layer.img.size, (120, 120, 120, 255)), (0, 0), hi)
    # bordo bianco esterno sottile per leggibilita' su sfondi scuri
    full = layer.img.getchannel("A")
    halo = full.filter(ImageFilter.MaxFilter(max(3, int(layer.k * SS) | 1)))
    base = Image.new("RGBA", layer.img.size, (0, 0, 0, 0))
    base.paste(Image.new("RGBA", layer.img.size, WHITE), (0, 0), halo)
    base.alpha_composite(layer.img)
    if rot:
        c = (cx * layer.k * SS, cy * layer.k * SS)
        base = base.rotate(-rot, resample=Image.BICUBIC, center=c)
    cv.img.alpha_composite(base)

# ------------------------------------------------------------------ forme semplici
def double_arrow(cv, angle):
    """Freccia doppia nera con bordo bianco, centrata (ridimensionamento)."""
    L, hw, hh, sw = 9.5, 4.2, 4.4, 1.0
    pts = [(-L, 0), (-L + hh, -hw), (-L + hh, -sw), (L - hh, -sw), (L - hh, -hw), (L, 0), (L - hh, hw), (L - hh, sw), (-L + hh, sw), (-L + hh, hw)]
    a = math.radians(angle)
    pts = [(16 + x * math.cos(a) - y * math.sin(a), 16 + x * math.sin(a) + y * math.cos(a)) for x, y in pts]
    inner = cv.poly_mask(pts)
    outer = inner.filter(ImageFilter.MaxFilter(int(cv.k * SS * 2) | 1))
    cv.img.paste(Image.new("RGBA", cv.img.size, WHITE), (0, 0), outer)
    cv.img.paste(Image.new("RGBA", cv.img.size, BLACK), (0, 0), inner)

def move_cross(cv):
    ms = []
    for ang in (0, 90):
        L, hw, hh, sw = 10.5, 4.2, 4.2, 1.0
        pts = [(-L, 0), (-L + hh, -hw), (-L + hh, -sw), (L - hh, -sw), (L - hh, -hw), (L, 0), (L - hh, hw), (L - hh, sw), (-L + hh, sw), (-L + hh, hw)]
        a = math.radians(ang)
        ms.append(cv.poly_mask([(16 + x * math.cos(a) - y * math.sin(a), 16 + x * math.sin(a) + y * math.cos(a)) for x, y in pts]))
    inner = union(*ms)
    outer = inner.filter(ImageFilter.MaxFilter(int(cv.k * SS * 2) | 1))
    cv.img.paste(Image.new("RGBA", cv.img.size, WHITE), (0, 0), outer)
    cv.img.paste(Image.new("RGBA", cv.img.size, BLACK), (0, 0), inner)

def ibeam(cv):
    w = 0.6
    pts_v = [(16 - w, 7), (16 + w, 7), (16 + w, 25), (16 - w, 25)]
    top = [(12.5, 5.6), (19.5, 5.6), (19.5, 6.9), (12.5, 6.9)]
    bot = [(12.5, 25.1), (19.5, 25.1), (19.5, 26.4), (12.5, 26.4)]
    mid = [(13.5, 15.4), (18.5, 15.4), (18.5, 16.6), (13.5, 16.6)]
    inner = union(cv.poly_mask(pts_v), cv.poly_mask(top), cv.poly_mask(bot), cv.poly_mask(mid))
    outer = inner.filter(ImageFilter.MaxFilter(int(cv.k * SS * 2) | 1))
    cv.img.paste(Image.new("RGBA", cv.img.size, WHITE), (0, 0), outer)
    cv.img.paste(Image.new("RGBA", cv.img.size, BLACK), (0, 0), inner)

def cross(cv):
    w = 0.55
    inner = union(cv.poly_mask([(16 - w, 4), (16 + w, 4), (16 + w, 28), (16 - w, 28)]),
                  cv.poly_mask([(4, 16 - w), (28, 16 - w), (28, 16 + w), (4, 16 + w)]))
    outer = inner.filter(ImageFilter.MaxFilter(int(cv.k * SS * 2) | 1))
    cv.img.paste(Image.new("RGBA", cv.img.size, WHITE), (0, 0), outer)
    cv.img.paste(Image.new("RGBA", cv.img.size, BLACK), (0, 0), inner)

def no_sign(cv):
    f = cv.k * SS
    m = cv.mask(); d = ImageDraw.Draw(m)
    R, r = 9.5, 6.6
    d.ellipse([(16 - R) * f, (16 - R) * f, (16 + R) * f, (16 + R) * f], fill=255)
    d.ellipse([(16 - r) * f, (16 - r) * f, (16 + r) * f, (16 + r) * f], fill=0)
    a = math.radians(45); w = 1.45
    pts = [(16 + x * math.cos(a) - y * math.sin(a), 16 + x * math.sin(a) + y * math.cos(a)) for x, y in [(-r - 0.3, -w), (r + 0.3, -w), (r + 0.3, w), (-r - 0.3, w)]]
    d.polygon([(x * f, y * f) for x, y in pts], fill=255)
    outer = m.filter(ImageFilter.MaxFilter(int(f * 2) | 1))
    cv.img.paste(Image.new("RGBA", cv.img.size, WHITE), (0, 0), outer)
    cv.img.paste(Image.new("RGBA", cv.img.size, BLACK), (0, 0), m)

def up_arrow(cv):
    pts = [(16, 3), (23, 11), (18.2, 11), (18.2, 28), (13.8, 28), (13.8, 11), (9, 11)]
    cv.outlined(cv.poly_mask(pts), 1.0)

def question(cv, x0, y0, s):
    """Punto interrogativo nero con bordo bianco."""
    f = cv.k * SS
    m = cv.mask(); d = ImageDraw.Draw(m)
    def X(x): return (x0 + x * s) * f
    def Y(y): return (y0 + y * s) * f
    d.arc([X(0), Y(0), X(8), Y(8)], 190, 400, fill=255, width=max(1, int(2.0 * s * f)))
    d.line([X(4.6), Y(7.2), X(4.0), Y(9.2), X(4.0), Y(10.6)], fill=255, width=max(1, int(2.0 * s * f)))
    d.rectangle([X(3.0), Y(11.8), X(5.0), Y(13.8)], fill=255)
    outer = m.filter(ImageFilter.MaxFilter(int(f * 2) | 1))
    cv.img.paste(Image.new("RGBA", cv.img.size, WHITE), (0, 0), outer)
    cv.img.paste(Image.new("RGBA", cv.img.size, BLACK), (0, 0), m)

# ------------------------------------------------------------------ scrittura .cur / .ani
def dib(im):
    w, h = im.size
    px = np.asarray(im).astype(np.uint8)
    bgra = px[::-1, :, [2, 1, 0, 3]].tobytes()
    row = ((w + 31) // 32) * 4
    andm = bytearray(row * h)
    a = px[::-1, :, 3]
    for y in range(h):
        for x in range(w):
            if a[y, x] == 0:
                andm[y * row + x // 8] |= 0x80 >> (x % 8)
    return struct.pack("<IiiHHIIiiII", 40, w, h * 2, 1, 32, 0, len(bgra) + len(andm), 0, 0, 0, 0) + bgra + bytes(andm)

def cur_bytes(images, hot):
    """images: {size: Image}, hot: (x,y) in unita' 32."""
    out = io.BytesIO()
    items = sorted(images.items())
    out.write(struct.pack("<HHH", 0, 2, len(items)))
    off = 6 + 16 * len(items)
    datas = []
    for s, im in items:
        d = dib(im)
        hx = int(round(hot[0] * s / 32.0)); hy = int(round(hot[1] * s / 32.0))
        out.write(struct.pack("<BBBBHHII", s % 256, s % 256, 0, 0, hx, hy, len(d), off))
        off += len(d); datas.append(d)
    for d in datas:
        out.write(d)
    return out.getvalue()

def chunk(tag, data):
    pad = b"\0" if len(data) % 2 else b""
    return tag + struct.pack("<I", len(data)) + data + pad

def ani_bytes(frames, hot, jiffies):
    anih = struct.pack("<IIIIIIIII", 36, len(frames), len(frames), 0, 0, 0, 0, jiffies, 1)
    fram = b"fram" + b"".join(chunk(b"icon", cur_bytes(f, hot)) for f in frames)
    body = b"ACON" + chunk(b"anih", anih) + chunk(b"LIST", fram)
    return b"RIFF" + struct.pack("<I", len(body)) + body

def render(fn):
    return {s: fn(s) for s in SIZES}

def save_cur(name, fn, hot):
    imgs = render(fn)
    open(os.path.join(OUT, name + ".cur"), "wb").write(cur_bytes(imgs, hot))
    return imgs

# ------------------------------------------------------------------ set XP
previews = {}
previews["freccia"] = save_cur("xp_freccia", arrow_img, (0, 0))

def help_img(s):
    cv = Canvas(s)
    base = arrow_img(s).resize((s * SS, s * SS), Image.NEAREST) if s == 32 else None
    if base is not None:
        cv.img.alpha_composite(base)
    else:
        draw_arrow(cv)
    question(cv, 13.5, 11.5, 0.95)
    return cv.result()
previews["aiuto"] = save_cur("xp_aiuto", help_img, (0, 0))

def mk(fn):
    def f(s):
        cv = Canvas(s); fn(cv); return cv.result()
    return f
previews["testo"] = save_cur("xp_testo", mk(ibeam), (16, 16))
previews["croce"] = save_cur("xp_croce", mk(cross), (16, 16))
previews["no"] = save_cur("xp_no", mk(no_sign), (16, 16))
previews["ns"] = save_cur("xp_ns", mk(lambda cv: double_arrow(cv, 90)), (16, 16))
previews["ew"] = save_cur("xp_ew", mk(lambda cv: double_arrow(cv, 0)), (16, 16))
previews["nwse"] = save_cur("xp_nwse", mk(lambda cv: double_arrow(cv, 45)), (16, 16))
previews["nesw"] = save_cur("xp_nesw", mk(lambda cv: double_arrow(cv, -45)), (16, 16))
previews["sposta"] = save_cur("xp_sposta", mk(move_cross), (16, 16))
previews["su"] = save_cur("xp_su", mk(up_arrow), (16, 3))

# clessidra animata: 14 fotogrammi di sabbia + 4 di capovolgimento
def busy_frames(small=False):
    frames = []
    steps = [(i / 13.0, 0) for i in range(14)] + [(1.0, a) for a in (45, 90, 135)]
    for t, rot in steps:
        def fn(s, t=t, rot=rot):
            cv = Canvas(s)
            if small:
                if s == 32:
                    cv.img.alpha_composite(arrow_img(32).resize((s * SS, s * SS), Image.NEAREST))
                else:
                    draw_arrow(cv)
                hourglass(cv, t, cx=21.5, cy=22.5, s=0.52, rot=rot)
            else:
                hourglass(cv, t, rot=rot)
            return cv.result()
        frames.append(render(fn))
    return frames
bf = busy_frames(False)
open(os.path.join(OUT, "xp_occupato.ani"), "wb").write(ani_bytes(bf, (16, 16), 7))
wf = busy_frames(True)
open(os.path.join(OUT, "xp_lavoro.ani"), "wb").write(ani_bytes(wf, (0, 0), 7))
previews["occupato"] = bf[5]; previews["lavoro"] = wf[5]
print("cursori ok")

if PREV:
    names = list(previews)
    sheet = Image.new("RGBA", (len(names) * 80, 240), (180, 200, 230, 255))
    for i, n in enumerate(names):
        for j, s in enumerate((32, 48, 64)):
            im = previews[n][s]
            sheet.alpha_composite(im, (i * 80 + 8, [4, 40, 92][j] + 10))
    big = Image.new("RGBA", (18 * 70, 70), (230, 230, 230, 255))
    for i, f in enumerate(bf):
        big.alpha_composite(f[64], (i * 70 + 3, 3))
    sheet.convert("RGB").save(os.path.join(PREV, "cursori.png"))
    big.convert("RGB").save(os.path.join(PREV, "clessidra.png"))
