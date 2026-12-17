# -*- coding: utf-8 -*-
"""
Nyxia XP - pipeline asset (1/3): Bliss HD "cielo sereno" + maschera del prato.

Input  : Background.jpg (Bliss originale 4400x3300, con nuvole)
         Paesaggio verde sotto cielo limpido.png (Bliss senza nuvole, 1448x1086)
Output : Dati/sfondi/bliss_sereno.jpg   -> Bliss HD con il cielo ricostruito (senza nuvole)
         Dati/sfondi/prato_maschera.png -> alpha del primo piano (prato + colline), 8 bit
         Dati/sfondi/bliss.jpg          -> Bliss classico (copia dell'originale)

Il cielo viene ricostruito con un modello polinomiale stimato sui pixel di cielo
limpido dell'originale (stessi colori, nessuna giunzione visibile), piu' una grana
leggera per evitare il banding. Il bordo del prato e' calcolato alla risoluzione
piena con un classificatore colore (erba = verde dominante, colline/alberi = scuri),
guidato dalla linea d'orizzonte dell'immagine senza nuvole.
"""
import sys, os
sys.path.append(os.path.expandvars(r"%APPDATA%\Python\Python314\site-packages"))
import numpy as np
from PIL import Image, ImageFilter

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "NyxiaXP", "Dati", "sfondi")
PREV = sys.argv[1] if len(sys.argv) > 1 else None
os.makedirs(OUT, exist_ok=True)

hd_img = Image.open(os.path.join(ROOT, "Background.jpg")).convert("RGB")
cl_img = Image.open(os.path.join(ROOT, "Paesaggio verde sotto cielo limpido.png")).convert("RGB")
W, H = hd_img.size
hd = np.asarray(hd_img).astype(np.float32)
cl = np.asarray(cl_img).astype(np.float32)
h, w, _ = cl.shape

# ---------------------------------------------------------------- 1. maschera guida (immagine senza nuvole)
def lum(a):
    return 0.299 * a[..., 0] + 0.587 * a[..., 1] + 0.114 * a[..., 2]

def ground_score(a):
    """0 = cielo/nuvola, 1 = prato/colline/alberi (morbido sul bordo)."""
    r, g, b = a[..., 0], a[..., 1], a[..., 2]
    grass = np.clip((g - b - 4.0) / 26.0, 0, 1)
    l = lum(a)
    dark = np.clip((165.0 - l) / 40.0, 0, 1) * np.clip((95.0 - (b - r)) / 35.0, 0, 1)
    return np.maximum(grass, dark)

# cielo dell'immagine limpida: modello liscio (polinomio) stimato sulla parte alta,
# poi "terra" = pixel che si discostano dal cielo (cattura anche le colline azzurrine lontane)
cy = (np.arange(h, dtype=np.float64) / h)[:, None].repeat(w, 1)
cx = (np.arange(w, dtype=np.float64) / w)[None, :].repeat(h, 0)
def design_c(X, Y, deg=3):
    return np.stack([(X ** i) * (Y ** j) for i in range(deg + 1) for j in range(deg + 1 - i)], 1)
# pixel di cielo dell'immagine limpida: azzurri e luminosi (esclude prato e colline scure)
lc = lum(cl)
top = (((cl[..., 2] - cl[..., 1]) > 22) & (cl[..., 2] > 175) & (cy < 0.72)).ravel()
Dc = design_c(cx.ravel()[top], cy.ravel()[top], 4)
skyc = np.zeros_like(cl)
Dall = design_c(cx.ravel(), cy.ravel(), 4)
for c in range(3):
    cf, *_ = np.linalg.lstsq(Dc, cl[..., c].ravel()[top].astype(np.float64), rcond=None)
    skyc[..., c] = (Dall @ cf).reshape(h, w)
# il modello sopra l'orizzonte e' estrapolato: usa un riferimento "riga per riga" vicino all'orizzonte
distc = np.sqrt(((cl - skyc) ** 2).sum(-1))
solid = (distc > 38) | (ground_score(cl) > 0.5)
hor_cl = np.zeros(w, np.int32)
for x in range(w):
    col = solid[:, x].astype(np.int32)
    run = np.convolve(col, np.ones(10, np.int32), "valid")
    hor_cl[x] = int(np.argmax(run == 10))
# smussa piccole irregolarita' (rumore), mantenendo i profili delle colline
hor_cl = np.minimum(hor_cl, np.convolve(np.pad(hor_cl, 2, mode="edge"), np.ones(5) / 5, "valid").astype(np.int32) + 2)
# porta l'orizzonte in coordinate HD (+4px: scostamento misurato tra le due immagini)
xs_hd = np.arange(W)
hor_hd = np.interp(xs_hd * (w / W), np.arange(w), hor_cl * (H / h)) + 4.0

# ---------------------------------------------------------------- 2. alpha a piena risoluzione
yy = np.arange(H, dtype=np.float32)[:, None]
dist = yy - hor_hd[None, :]                      # <0 sopra l'orizzonte, >0 sotto
gs_hd = ground_score(hd)
# colline lontane: scure rispetto al cielo, non bianche (nuvole)
lh = lum(hd)
hills = np.clip((150.0 - lh) / 35.0, 0, 1) * np.clip((hd[..., 2] - 60.0) / 40.0, 0, 1)
gs_hd = np.maximum(gs_hd, hills)
band = 14.0
alpha = np.where(dist > band, 1.0, 0.0).astype(np.float32)
inband = np.abs(dist) <= band
alpha[inband] = gs_hd[inband]
# nella banda alta (sopra l'orizzonte) solo pixel davvero "terra" possono restare
up = (dist < -2) & inband
alpha[up] = np.where(gs_hd[up] > 0.85, gs_hd[up], 0.0)
# continuita' verticale: sotto l'orizzonte niente buchi di cielo
low = (dist > 3) & inband
alpha[low] = np.maximum(alpha[low], 0.98)
# leggero anti-alias (1px)
a_img = Image.fromarray((np.clip(alpha, 0, 1) * 255).astype(np.uint8), "L")
a_img = a_img.filter(ImageFilter.GaussianBlur(0.6))
alpha = np.asarray(a_img).astype(np.float32) / 255.0

# ---------------------------------------------------------------- 3. modello del cielo
# base: il cielo liscio dell'immagine limpida (gradiente completo, anche negli angoli),
# rimappato sui colori del Bliss originale con una regressione per canale.
sky_base = np.stack([np.asarray(Image.fromarray(skyc[..., c].astype(np.float32), "F").resize((W, H), Image.BILINEAR)) for c in range(3)], -1)
nx = (np.arange(W, dtype=np.float32) / W)[None, :].repeat(H, 0)
ny = (np.arange(H, dtype=np.float32) / H)[:, None].repeat(W, 1)
r, g, b = hd[..., 0], hd[..., 1], hd[..., 2]
skymask = (alpha < 0.01) & (dist < -25) & ((b - r) > 85) & (b > 150) & ((b - g) > 25)
idx = np.flatnonzero(skymask.ravel())
rng = np.random.default_rng(7)
idx = rng.choice(idx, size=min(400000, idx.size), replace=False)
def feats(sb, X, Y):
    return np.stack([sb[:, 0], sb[:, 1], sb[:, 2], np.ones_like(X), X, Y, X * Y, X * X, Y * Y], 1)
F = feats(sky_base.reshape(-1, 3)[idx].astype(np.float64), nx.ravel()[idx].astype(np.float64), ny.ravel()[idx].astype(np.float64))
coefs = []
for c in range(3):
    v = hd[..., c].ravel()[idx].astype(np.float64)
    keep = np.ones(v.size, bool)
    for _ in range(4):
        cf, *_ = np.linalg.lstsq(F[keep], v[keep], rcond=None)
        res = v - F @ cf
        sd = res[keep].std()
        keep = np.abs(res) < 2.2 * sd
    coefs.append(cf)
    print("canale", "RGB"[c], "sd residuo", round(float(sd), 2))
sky = np.zeros_like(hd)
for y0 in range(0, H, 300):
    y1 = min(H, y0 + 300)
    Ff = feats(sky_base[y0:y1].reshape(-1, 3), nx[y0:y1].ravel(), ny[y0:y1].ravel())
    for c in range(3):
        sky[y0:y1, :, c] = (Ff @ coefs[c]).reshape(y1 - y0, W)
# il polinomio tende a "risalire" sul bordo alto (dove l'originale aveva nuvole):
# sopra y_ref il cielo prosegue la tendenza (piu' scuro e saturo verso lo zenit)
y_ref = int(H * 0.10); y_ref2 = int(H * 0.16)
slope = (sky[y_ref] - sky[y_ref2]) / float(y_ref2 - y_ref)          # variazione per pixel verso l'alto
for yy_ in range(0, y_ref):
    t = (y_ref - yy_)
    sky[yy_] = sky[y_ref] + slope * t * 0.85
# grana fotografica leggera (anti-banding), correlata come il rumore JPEG originale
noise = rng.normal(0, 1.3, (H, W)).astype(np.float32)
noise = np.asarray(Image.fromarray(((noise * 20) + 128).clip(0, 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(0.7))).astype(np.float32)
noise = (noise - 128) / 20 * 1.6
sky += noise[..., None]

# ---------------------------------------------------------------- 4. composizione
A = alpha[..., None]
out = A * hd + (1 - A) * sky
out_img = Image.fromarray(np.clip(out + 0.5, 0, 255).astype(np.uint8), "RGB")
out_img.save(os.path.join(OUT, "bliss_sereno.jpg"), quality=94, subsampling=0, optimize=True)
a_img.save(os.path.join(OUT, "prato_maschera.png"), optimize=True)
hd_img.save(os.path.join(OUT, "bliss.jpg"), quality=95, subsampling=0, optimize=True)
print("ok", W, H)

if PREV:
    out_img.resize((1100, 825), Image.LANCZOS).save(os.path.join(PREV, "sereno_small.jpg"), quality=88)
    box = (2700, 1650, 4400, 2150)
    out_img.crop(box).resize((1190, 350), Image.LANCZOS).save(os.path.join(PREV, "sereno_crop.jpg"), quality=92)
    test = Image.new("RGB", (W, H), (255, 0, 255))
    test.paste(out_img, (0, 0), a_img)
    test.crop((2700, 1700, 3900, 2000)).save(os.path.join(PREV, "mask_crop.jpg"), quality=92)
