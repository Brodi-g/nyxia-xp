# -*- coding: utf-8 -*-
"""
Nyxia XP - pipeline asset (2/3): nuvole, icone, immagini UI, miniature, sfondo statico "nuvole".

Uso: python build_assets.py <cartella_icone_estratte> <cartella_nuvole_estratte> [cartella_anteprime]
"""
import sys, os, struct, io, random, math
sys.path.append(os.path.expandvars(r"%APPDATA%\Python\Python314\site-packages"))
import numpy as np
from PIL import Image, ImageFilter

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
DATI = os.path.join(ROOT, "NyxiaXP", "Dati")
ICONS_SRC, CLOUDS_SRC = sys.argv[1], sys.argv[2]
PREV = sys.argv[3] if len(sys.argv) > 3 else None
for d in ("nuvole", "icone", "ui", "sfondi"):
    os.makedirs(os.path.join(DATI, d), exist_ok=True)

# ------------------------------------------------------------------ indice PSD
PSD = {}
for root, ds, fs in os.walk(ICONS_SRC):
    if "__MACOSX" in root:
        continue
    for f in fs:
        if f.lower().endswith((".psd", ".png")):
            PSD.setdefault(os.path.splitext(f)[0], os.path.join(root, f))

_cache = {}
def src(name):
    if name not in _cache:
        im = Image.open(PSD[name])
        im = im.convert("RGBA")
        # rende quadrata (i PNG del logo non lo sono)
        if im.width != im.height:
            s = max(im.size)
            c = Image.new("RGBA", (s, s), (0, 0, 0, 0))
            c.paste(im, ((s - im.width) // 2, (s - im.height) // 2))
            im = c
        _cache[name] = im
    return _cache[name]

def scaled(im, size):
    """Ridimensionamento in alfa premoltiplicato (niente aloni scuri) + nitidezza sulle taglie piccole."""
    pm = im.convert("RGBa")
    cur = pm
    while cur.width > size * 4:                          # riduzione a scalini: piu' nitida
        cur = cur.resize((cur.width // 2, cur.height // 2), Image.LANCZOS)
    cur = cur.resize((size, size), Image.LANCZOS)
    out = cur.convert("RGBA")
    if size <= 32:
        rgb = out.convert("RGB").filter(ImageFilter.UnsharpMask(radius=0.6, percent=60, threshold=1))
        out = Image.merge("RGBA", (*rgb.split(), out.getchannel("A")))
    return out

def bmp_entry(im):
    """Voce ICO in formato DIB 32 bit (BGRA bottom-up + maschera AND)."""
    w, h = im.size
    px = np.asarray(im).astype(np.uint8)
    bgra = px[::-1, :, [2, 1, 0, 3]].tobytes()
    row = ((w + 31) // 32) * 4
    andmask = bytearray(row * h)
    a = px[::-1, :, 3]
    for y in range(h):
        for x in range(w):
            if a[y, x] == 0:
                andmask[y * row + x // 8] |= 0x80 >> (x % 8)
    hdr = struct.pack("<IiiHHIIiiII", 40, w, h * 2, 1, 32, 0, len(bgra) + len(andmask), 0, 0, 0, 0)
    return hdr + bgra + bytes(andmask)

def png_bytes(im):
    b = io.BytesIO(); im.save(b, "PNG", optimize=True); return b.getvalue()

def write_ico(path, images):
    entries = []
    for im in images:
        data = png_bytes(im) if im.width >= 256 else bmp_entry(im)
        entries.append((im.width, im.height, data))
    out = io.BytesIO()
    out.write(struct.pack("<HHH", 0, 1, len(entries)))
    off = 6 + 16 * len(entries)
    for w, h, data in entries:
        out.write(struct.pack("<BBBBHHII", w % 256, h % 256, 0, 0, 1, 32, len(data), off))
        off += len(data)
    for _, _, data in entries:
        out.write(data)
    open(path, "wb").write(out.getvalue())

ICO_SIZES = [16, 20, 24, 32, 40, 48, 64, 96, 128, 256]
ICONS = {
    # desktop / shell
    "computer": "My Computer", "documenti": "My Documents", "rete": "My Network Places",
    "cestino_vuoto": "Recycle Bin (empty)", "cestino_pieno": "Recycle Bin (full)",
    "pannello": "Control Panel", "cartella": "Folder Closed", "cartella_aperta": "Folder Opened",
    "disco": "Local Disk", "cd": "Optical Drive", "rimovibile": "Removable Media",
    "disco_rete": "Network Drive", "disco_rete_off": "Network Drive Disconnected", "floppy": "Floppy Disk",
    "collegamento": "Shortcut overlay",
    # programma
    "copia": "Copy", "sposta": "Move To", "elimina": "Explorer Delete",
    "ripristina": "System Restore",
    # cartelle note e tipi di file
    "immagini": "My Pictures", "musica": "My Music", "video": "My Videos", "download": "Move To", "desktop": "Desktop",
    "stampanti": "Printers and Faxes", "file_testo": "TXT", "file_bat": "BAT", "file_reg": "Registry Document", "file_inf": "INF",
    "file_generico": "Default", "applicazione": "Application Window", "stampante": "Printer", "condivisione": "Sharing Hand",
    # archivi e altri tipi di file
    "file_zip": "Zip folder", "file_cab": "CAB", "file_dll": "DLL", "file_html": "HTML",
}
for out, name in ICONS.items():
    im = src(name)
    write_ico(os.path.join(DATI, "icone", out + ".ico"), [scaled(im, s) for s in ICO_SIZES])
print("icone:", len(ICONS))

UI = {
    "msg_errore": "Critical", "msg_info": "Information", "msg_avviso": "Alert",
    "msg_domanda": "Question", "cartella_aperta": "Folder Opened", "cartella_chiusa": "Folder Closed",
    "documento": "Generic Document", "cestino_vuoto": "Recycle Bin (empty)", "cestino_pieno": "Recycle Bin (full)",
    "conflitto": "Copying Conflict", "copia": "Copy", "sposta": "Move To", "elimina": "Explorer Delete",
    "sfondo": "Desktop", "barra": "Taskbar and Start Menu", "finestre": "Appearance", "colori": "Display Properties",
    "icone": "My Computer", "puntatori": "Mouse", "menu": "Properties", "suoni": "Volume",
    "ripristina": "System Restore", "applica": "Theme", "scudo": "Security - Ok", "successo": "Success",
    "cartelle": "Folder Options", "rete_wifi": "Wireless Network Connection", "wizard": "Wizard", "pausa": "Stop", "riprendi": "Play", "info_bar": "Information Bar",
    # menu Start XP
    "sm_documenti": "My Documents", "sm_recenti": "Recent Documents", "sm_immagini": "My Pictures", "sm_musica": "My Music",
    "sm_computer": "My Computer", "sm_pannello": "Control Panel", "sm_predefiniti": "Default Programs", "sm_stampanti": "Printers and Faxes",
    "sm_guida": "Help and Support", "sm_cerca": "Search", "sm_esegui": "Run", "sm_disconnetti": "Logout", "sm_spegni": "Power",
    "sm_rete": "My Network Places", "sm_video": "My Videos", "sm_download": "Move To", "sm_internet": "Internet Explorer 6",
    "sm_posta": "Outlook Express", "sm_cartella": "Folder Closed", "sm_programmi": "Start Menu Programs", "sm_utente": "User Accounts",
    "sm_cambia_utente": "Switch User", "sm_standby": "Standby", "sm_riavvia": "Restart", "sm_iberna": "Hibernate", "sm_app": "Programs",
}
for out, name in UI.items():
    im = src(name)
    for s in (16, 24, 32, 48, 64, 96):
        scaled(im, s).save(os.path.join(DATI, "ui", "%s_%d.png" % (out, s)), optimize=True)
print("ui:", len(UI))

# ------------------------------------------------------------------ nuvole
# "lontane" = piatte/sfilacciate (vicino all'orizzonte), "vicine" = cumuli gonfi
FAR = [3, 4, 6, 12, 13, 20, 30, 47, 79, 89, 99, 100, 63, 52]
NEAR = [1, 8, 14, 16, 21, 28, 29, 32, 40, 42, 53, 56, 57, 58, 66, 68, 71, 73, 78, 80, 88, 95]
ndir = os.path.join(DATI, "nuvole")
for f in os.listdir(ndir):
    os.remove(os.path.join(ndir, f))
cloud_imgs = {}
def prep_cloud(n, maxw):
    im = Image.open(os.path.join(CLOUDS_SRC, "%02d.png" % n)).convert("RGBA")
    a = np.asarray(im.getchannel("A"))
    ys, xs = np.nonzero(a > 6)
    im = im.crop((xs.min(), ys.min(), xs.max() + 1, ys.max() + 1))
    if im.width > maxw:
        h = int(im.height * maxw / im.width)
        im = im.convert("RGBa").resize((maxw, h), Image.LANCZOS).convert("RGBA")
    # leggera intonazione "Bliss": ombre un filo piu' azzurre, alte luci bianche
    px = np.asarray(im).astype(np.float32)
    l = px[..., :3].mean(-1, keepdims=True) / 255.0
    tint = np.array([0.93, 0.96, 1.0], np.float32)
    px[..., :3] = px[..., :3] * (tint + (1 - tint) * l)
    return Image.fromarray(np.clip(px, 0, 255).astype(np.uint8), "RGBA")
for kind, lst, maxw in (("lontana", FAR, 760), ("vicina", NEAR, 900)):
    for n in lst:
        im = prep_cloud(n, maxw)
        name = "%s_%02d.png" % (kind, n)
        im.save(os.path.join(ndir, name), optimize=True)
        cloud_imgs[name] = im
print("nuvole:", len(cloud_imgs))

# ------------------------------------------------------------------ sfondo statico "con nuvole animate"
bg = Image.open(os.path.join(DATI, "sfondi", "bliss_sereno.jpg")).convert("RGB")
mask = Image.open(os.path.join(DATI, "sfondi", "prato_maschera.png")).convert("L")
W, H = bg.size
rnd = random.Random(2001)
scene = bg.convert("RGBA")
# orizzonte medio (prima riga con prato) per la prospettiva
m = np.asarray(mask)
hor = int(np.median([np.argmax(m[:, x] > 128) for x in range(0, W, 50)]))
layers = []
for i in range(16):
    depth = rnd.random()                                 # 0 = lontana (orizzonte), 1 = vicina (alto)
    names = [k for k in cloud_imgs if k.startswith("lontana" if depth < 0.35 else "vicina")]
    im = cloud_imgs[rnd.choice(names)]
    scale = (0.30 + 0.75 * depth) * (W / 4400.0) * 1.15
    cw, ch = int(im.width * scale), int(im.height * scale)
    y = int(hor - ch * 0.55 - depth * (hor * 0.80))
    x = rnd.randint(-cw // 3, W - cw * 2 // 3)
    layers.append((depth, im.resize((cw, ch), Image.LANCZOS), x, y, 0.82 + 0.18 * depth))
# colore medio del cielo riga per riga (come il motore animato): le nuvole prendono l'azzurro nelle ombre
bga = np.asarray(bg).astype(np.float32); mk = np.asarray(mask)
skyrow = np.zeros((H, 3), np.float32); last = np.array([90, 140, 240], np.float32)
for yy in range(H):
    sel = mk[yy, ::8] < 10
    if sel.sum() > 4: last = bga[yy, ::8][sel].mean(0)
    skyrow[yy] = last
def grade(im, y0, depth):
    px = np.asarray(im).astype(np.float32)
    a = px[..., 3:4] / 255.0
    rgb = px[..., :3]
    rows = np.clip(np.arange(im.height) + y0, 0, H - 1)
    sky = skyrow[rows][:, None, :]
    lum = (0.299 * rgb[..., 0:1] + 0.587 * rgb[..., 1:2] + 0.114 * rgb[..., 2:3]) / 255.0
    k = np.minimum(0.42 * (1 - lum) ** 2 * 1.6, 0.6)
    haze = 0.30 * (1 - depth)
    rgb = rgb + (sky - rgb) * k
    rgb = rgb + (sky - rgb) * haze
    a2 = a * (1 - 0.25 * haze)
    out = np.concatenate([rgb, a2 * 255.0], -1)
    return Image.fromarray(np.clip(out, 0, 255).astype(np.uint8), "RGBA")
for depth, im, x, y, op in sorted(layers, key=lambda t: t[0]):
    im = grade(im, y, depth)
    scene.alpha_composite(im, (max(x, -im.width), y))
fg = bg.convert("RGBA"); fg.putalpha(mask)
scene.alpha_composite(fg)
scene.convert("RGB").save(os.path.join(DATI, "sfondi", "bliss_nuvole.jpg"), quality=93, subsampling=0, optimize=True)

# ------------------------------------------------------------------ miniature per il pannello (2x)
TW, TH = 400, 300
Image.open(os.path.join(DATI, "sfondi", "bliss.jpg")).convert("RGB").resize((TW, TH), Image.LANCZOS).save(os.path.join(DATI, "ui", "mini_bliss.png"))
bg.resize((TW, TH), Image.LANCZOS).save(os.path.join(DATI, "ui", "mini_sereno.png"))
fgm = bg.convert("RGBA"); fgm.putalpha(mask)
fgm.convert("RGBa").resize((TW, TH), Image.LANCZOS).convert("RGBA").save(os.path.join(DATI, "ui", "mini_prato.png"))
for i, n in enumerate(["vicina_08", "vicina_21", "vicina_57", "lontana_30", "vicina_78", "lontana_13"]):
    im = cloud_imgs[n + ".png"]
    s = (70 if n.startswith("vicina") else 60) / im.width
    im.convert("RGBa").resize((max(1, int(im.width * s)), max(1, int(im.height * s))), Image.LANCZOS).convert("RGBA").save(os.path.join(DATI, "ui", "mini_nuvola_%d.png" % i))
print("ok")

if PREV:
    scene.convert("RGB").resize((1100, 825), Image.LANCZOS).save(os.path.join(PREV, "nuvole_statico.jpg"), quality=88)
    sheet = Image.new("RGB", (8 * 64, 5 * 64), (236, 233, 216))
    for i, out in enumerate(list(ICONS)[:40]):
        ic = Image.open(os.path.join(DATI, "icone", out + ".ico"))
        ic.size = (32, 32); ic = ic.convert("RGBA")
        sheet.paste(ic, ((i % 8) * 64 + 16, (i // 8) * 64 + 16), ic)
    sheet.save(os.path.join(PREV, "ico32.png"))
