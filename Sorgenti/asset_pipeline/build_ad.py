# -*- coding: utf-8 -*-
"""
Nyxia XP - annuncio Nyxia mostrato durante l'installazione (5 lingue).

Usa la grafica originale "Siti web che si fanno notare" (Progetti/Social/output/html/08-creativita-visiva.html,
formato orizzontale 1200x628) senza modificarla: crea una copia temporanea con i testi tradotti
(stesso CSS, stesso JS, stessi asset) e la renderizza con Microsoft Edge headless a 2x.
Le aree cliccabili (email e pulsante) vengono misurate nel DOM e salvate in un file .txt.

Output: NyxiaXP/Dati/ui/annuncio_<lingua>.png  +  annuncio_<lingua>.txt (rettangoli cliccabili)
"""
import os, sys, subprocess, re, tempfile, html, shutil
sys.path.append(os.path.expandvars(r"%APPDATA%\Python\Python314\site-packages"))
from PIL import Image

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "NyxiaXP", "Dati", "ui")
SRC = os.path.expandvars(r"%USERPROFILE%\Desktop\Progetti\Social\output\html")
EDGE = r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe"
TMP = sys.argv[1] if len(sys.argv) > 1 else tempfile.mkdtemp()
os.makedirs(TMP, exist_ok=True)

EMAIL = "info@nyxia.it"
TEXT = {
    "it": ("Ti piace", "Nyxia XP?", "Ti servono software, siti web o design UI/UX? Contatta Nyxia:", "Contattaci"),
    "en": ("Do you like", "Nyxia XP?", "Need software, websites or UI/UX design? Get in touch with Nyxia:", "Contact us"),
    "es": ("\u00bfTe gusta", "Nyxia XP?", "\u00bfNecesitas software, sitios web o dise\u00f1o UI/UX? Contacta con Nyxia:", "Cont\u00e1ctanos"),
    "fr": ("Vous aimez", "Nyxia XP\u00a0?", "Besoin d'un logiciel, d'un site web ou d'un design UI/UX\u00a0? Contactez Nyxia\u00a0:", "Nous contacter"),
    "de": ("Gef\u00e4llt dir", "Nyxia XP?", "Software, Websites oder UI/UX-Design gesucht? Kontaktiere Nyxia:", "Kontakt aufnehmen"),
}

src = open(os.path.join(SRC, "08-creativita-visiva.html"), encoding="utf-8").read()
head = src[: src.index("</head>")]
base = "file:///" + SRC.replace("\\", "/") + "/"
head = head.replace("<head>", '<head>\n<base href="%s">' % base, 1)

for lang, (l1, l2, sub, cta) in TEXT.items():
    section = (
        '<section class="art hz v08" data-deep="neb,planet,orbits" id="orizzontale">\n'
        '  <div class="layer base"></div>\n'
        '  <canvas class="stars" data-seed="83" data-n="220" data-bright="4"></canvas>\n'
        '  <span class="logo"></span>\n'
        '  <h1 class="h"><span class="line">%s</span><span class="line grad-text">%s</span></h1>\n'
        '  <img class="astro" src="../assets/astro-orbita.png" alt="">\n'
        '  <p class="sub">%s <b id="mail">%s</b></p>\n'
        '  <a class="cta" id="cta">%s</a>\n'
        '  <div class="vignette"></div><div class="grain"></div>\n'
        '</section>\n' % (html.escape(l1), html.escape(l2), html.escape(sub), EMAIL, html.escape(cta)))
    page = head + """
<style>
  body.sheet { padding: 0 !important; gap: 0 !important; background: #030712 !important; }
  body.sheet::before { display: none !important; content: none !important; }
  #orizzontale h1.h { top: 118px !important; bottom: auto !important; }
  #orizzontale .sub { top: 300px !important; width: 470px !important; }
  #orizzontale a.cta { top: 449px !important; bottom: auto !important; }
  #mail { color: #7CC4FF; text-decoration: underline; text-underline-offset: 4px; white-space: nowrap; }
</style>
</head>
<body class="sheet">
""" + section + """
<script src="nyxia.js"></script>
<script>
  setTimeout(function () {
    function r(id) { var b = document.getElementById(id).getBoundingClientRect(); return [Math.round(b.left), Math.round(b.top), Math.round(b.right), Math.round(b.bottom)].join(','); }
    var p = document.createElement('pre'); p.id = 'rects'; p.style.display = 'none';
    p.textContent = 'MAIL=' + r('mail') + ';CTA=' + r('cta') + ';';
    document.body.appendChild(p);
  }, 600);
</script>
</body></html>"""
    f = os.path.join(TMP, "annuncio_%s.html" % lang)
    open(f, "w", encoding="utf-8").write(page)
    url = "file:///" + f.replace("\\", "/")
    prof = os.path.join(TMP, "edge_profile")
    common = [EDGE, "--headless=new", "--disable-gpu", "--hide-scrollbars", "--no-first-run", "--user-data-dir=" + prof,
              "--window-size=1200,628", "--force-device-scale-factor=2", "--virtual-time-budget=4000", "--allow-file-access-from-files"]
    png = os.path.join(TMP, "annuncio_%s.png" % lang)
    subprocess.run(common + ["--screenshot=" + png, url], capture_output=True, timeout=120)
    dom = subprocess.run(common + ["--dump-dom", url], capture_output=True, timeout=120).stdout.decode("utf-8", "ignore")
    m = re.search(r"MAIL=([\d,]+);CTA=([\d,]+);", dom)
    im = Image.open(png).convert("RGB")
    if im.size != (2400, 1256):
        im = im.crop((0, 0, 2400, 1256))
    im.save(os.path.join(OUT, "annuncio_%s.png" % lang), optimize=True)
    rects = "MAIL=%s\nCTA=%s\n" % (m.group(1), m.group(2)) if m else "MAIL=56,300,500,360\nCTA=56,449,400,513\n"
    open(os.path.join(OUT, "annuncio_%s.txt" % lang), "w").write(rects)
    print(lang, im.size, rects.replace("\n", " "))
