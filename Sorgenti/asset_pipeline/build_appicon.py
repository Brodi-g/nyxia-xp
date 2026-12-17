# -*- coding: utf-8 -*-
"""
Nyxia XP - icona del programma: logo Nyxia (luna e stelle, da Progetti/Social/output/html/nyxia.js)
su un quadrato blu notte arrotondato. Renderizzata con Edge headless (vettoriale) e salvata come .ico
multi-dimensione. Nessun logo di terze parti nell'icona del programma.
"""
import os, sys, re, subprocess, tempfile, io, struct
sys.path.append(os.path.expandvars(r"%APPDATA%\Python\Python314\site-packages"))
import numpy as np
from PIL import Image

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SRCJS = os.path.expandvars(r"%USERPROFILE%\Desktop\Progetti\Social\output\html\nyxia.js")
EDGE = r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe"
TMP = sys.argv[1] if len(sys.argv) > 1 else tempfile.mkdtemp()
os.makedirs(TMP, exist_ok=True)

js = open(SRCJS, encoding="utf-8").read()
mark = re.search(r"const MARK = `(.*?)`;", js, re.S).group(1).replace("#FFFC00", "#F4FF2B")
html = """<!doctype html><html><head><meta charset="utf-8"><style>
html,body{margin:0;padding:0;background:transparent}
.tile{width:1024px;height:1024px;border-radius:220px;overflow:hidden;
 background:radial-gradient(70% 70% at 60% 35%, #23408F 0%, #0F1E4A 55%, #070D24 100%);
 display:flex;align-items:center;justify-content:center;box-shadow: inset 0 0 0 10px rgba(124,196,255,.35)}
svg{width:760px;height:760px;filter:drop-shadow(0 0 26px rgba(244,255,43,.35))}
</style></head><body><div class="tile"><svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 199.12 199.12">""" + mark + """</svg></div></body></html>"""
f = os.path.join(TMP, "appicon.html"); open(f, "w", encoding="utf-8").write(html)
png = os.path.join(TMP, "appicon.png")
subprocess.run([EDGE, "--headless=new", "--disable-gpu", "--hide-scrollbars", "--user-data-dir=" + os.path.join(TMP, "edge_profile"),
                "--window-size=1024,1024", "--default-background-color=00000000", "--screenshot=" + png, "file:///" + f.replace("\\", "/")],
               capture_output=True, timeout=120)
im = Image.open(png).convert("RGBA").crop((0, 0, 1024, 1024))

def scaled(im, size):
    pm = im.convert("RGBa"); cur = pm
    while cur.width > size * 4: cur = cur.resize((cur.width // 2, cur.height // 2), Image.LANCZOS)
    return cur.resize((size, size), Image.LANCZOS).convert("RGBA")
def bmp_entry(im):
    w, h = im.size; px = np.asarray(im).astype(np.uint8)
    bgra = px[::-1, :, [2, 1, 0, 3]].tobytes(); row = ((w + 31) // 32) * 4; andm = bytearray(row * h); a = px[::-1, :, 3]
    for y in range(h):
        for x in range(w):
            if a[y, x] == 0: andm[y * row + x // 8] |= 0x80 >> (x % 8)
    return struct.pack("<IiiHHIIiiII", 40, w, h * 2, 1, 32, 0, len(bgra) + len(andm), 0, 0, 0, 0) + bgra + bytes(andm)
sizes = [16, 20, 24, 32, 40, 48, 64, 96, 128, 256]
entries = []
for s in sizes:
    img = scaled(im, s)
    if s >= 256: b = io.BytesIO(); img.save(b, "PNG", optimize=True); data = b.getvalue()
    else: data = bmp_entry(img)
    entries.append((s, data))
out = io.BytesIO(); out.write(struct.pack("<HHH", 0, 1, len(entries))); off = 6 + 16 * len(entries)
for s, d in entries: out.write(struct.pack("<BBBBHHII", s % 256, s % 256, 0, 0, 1, 32, len(d), off)); off += len(d)
for _, d in entries: out.write(d)
open(os.path.join(ROOT, "NyxiaXP", "Dati", "icone", "nyxia.ico"), "wb").write(out.getvalue())
for s in (16, 24, 32, 48, 64, 96):
    scaled(im, s).save(os.path.join(ROOT, "NyxiaXP", "Dati", "ui", "nyxia_%d.png" % s), optimize=True)
scaled(im, 128).save(os.path.join(TMP, "appicon_preview.png"))
print("icona Nyxia ok")
