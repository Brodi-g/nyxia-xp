# -*- coding: utf-8 -*-
"""
Nyxia XP - logo del pulsante "start".

Predefinito: logo Nyxia (luna e stelle, vettoriale da nyxia.js) con i colori del logo di Windows XP
(rosso, verde, blu, giallo) con riflesso lucido e ombra, renderizzato con Edge headless.
Uscite:
  Dati/ui/logo_nyxia_<n>.png        (16..96)  + copia attiva Dati/ui/logo_<n>.png
  Dati/retrobar/start_logo_nyxia.png (75x60, 3x) + copia attiva start_logo.png
Facoltativo (solo in locale, escluso da GitHub): se esiste il PNG originale del logo XP del
pacchetto icone, prepara anche logo_xp_<n>.png / start_logo_xp.png (stesso adattamento dell'app).
"""
import os, sys, re, subprocess, tempfile, shutil
sys.path.append(os.path.expandvars(r"%APPDATA%\Python\Python314\site-packages"))
from PIL import Image, ImageFilter

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
DATI = os.path.join(ROOT, "NyxiaXP", "Dati")
SRCJS = os.path.expandvars(r"%USERPROFILE%\Desktop\Progetti\Social\output\html\nyxia.js")
EDGE = r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe"
TMP = sys.argv[1] if len(sys.argv) > 1 else tempfile.mkdtemp()
XP_ORIG = sys.argv[2] if len(sys.argv) > 2 else ""
os.makedirs(TMP, exist_ok=True)

js = open(SRCJS, encoding="utf-8").read()
mark = re.search(r"const MARK = `(.*?)`;", js, re.S).group(1)
paths = re.findall(r'd="([^"]+)"', mark)
# colori Windows XP (lucidi): falce destra verde, falce sinistra rossa, stelle gialla/gialla/blu
grads = {
    "r": ("#FF8A55", "#E8471D", "#B5300C"),
    "g": ("#B7E64A", "#74BE24", "#3F8E14"),
    "b": ("#6CCBFF", "#1C8DEB", "#0A58B8"),
    "y": ("#FFE57A", "#FFBB1C", "#E09100"),
}
assign = ["g", "r", "y", "y", "b"]
defs = ""
for k, (c0, c1, c2) in grads.items():
    defs += ('<linearGradient id="%s" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="%s"/>'
             '<stop offset=".5" stop-color="%s"/><stop offset="1" stop-color="%s"/></linearGradient>' % (k, c0, c1, c2))
defs += ('<linearGradient id="gloss" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#fff" stop-opacity=".55"/>'
         '<stop offset=".45" stop-color="#fff" stop-opacity=".12"/><stop offset=".55" stop-color="#fff" stop-opacity="0"/></linearGradient>'
         '<filter id="sh" x="-20%" y="-20%" width="140%" height="140%"><feDropShadow dx="3" dy="5" stdDeviation="4" flood-color="#001a40" flood-opacity=".35"/></filter>')
body = ""
for d, k in zip(paths, assign):
    body += '<path d="%s" fill="url(#%s)"/><path d="%s" fill="url(#gloss)"/>' % (d, k, d)
svg = ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 199.12 199.12" width="1024" height="1024"><defs>%s</defs>'
       '<g filter="url(#sh)">%s</g></svg>' % (defs, body))
html = '<!doctype html><html><body style="margin:0;background:transparent">%s</body></html>' % svg
f = os.path.join(TMP, "logo.html"); open(f, "w", encoding="utf-8").write(html)
png = os.path.join(TMP, "logo.png")
subprocess.run([EDGE, "--headless=new", "--disable-gpu", "--hide-scrollbars", "--user-data-dir=" + os.path.join(TMP, "edge"),
                "--window-size=1024,1024", "--default-background-color=00000000", "--screenshot=" + png, "file:///" + f.replace("\\", "/")],
               capture_output=True, timeout=120)
nyx = Image.open(png).convert("RGBA").crop((0, 0, 1024, 1024))

def fit(im, w, h, pad=0.04):
    bb = im.getbbox(); im = im.crop(bb)
    k = min(w * (1 - 2 * pad) / im.width, h * (1 - 2 * pad) / im.height)
    nw, nh = max(1, round(im.width * k)), max(1, round(im.height * k))
    pm = im.convert("RGBa")
    while pm.width > nw * 4: pm = pm.resize((pm.width // 2, pm.height // 2), Image.LANCZOS)
    pm = pm.resize((nw, nh), Image.LANCZOS).convert("RGBA")
    c = Image.new("RGBA", (w, h), (0, 0, 0, 0)); c.alpha_composite(pm, ((w - nw) // 2, (h - nh) // 2)); return c

def emit(im, tag):
    for n in (16, 24, 32, 48, 64, 96):
        fit(im, n, n).save(os.path.join(DATI, "ui", "logo_%s_%d.png" % (tag, n)), optimize=True)
    fit(im, 75, 60, 0.02).save(os.path.join(DATI, "retrobar", "start_logo_%s.png" % tag), optimize=True)

emit(nyx, "nyxia")
if XP_ORIG and os.path.exists(XP_ORIG):
    emit(Image.open(XP_ORIG).convert("RGBA"), "xp")          # solo in locale (escluso da GitHub)
# copia attiva predefinita: logo Nyxia con i colori XP
for n in (16, 24, 32, 48, 64, 96):
    shutil.copyfile(os.path.join(DATI, "ui", "logo_nyxia_%d.png" % n), os.path.join(DATI, "ui", "logo_%d.png" % n))
shutil.copyfile(os.path.join(DATI, "retrobar", "start_logo_nyxia.png"), os.path.join(DATI, "retrobar", "start_logo.png"))
fit(nyx, 160, 160).save(os.path.join(TMP, "preview.png"))
print("logo ok")
