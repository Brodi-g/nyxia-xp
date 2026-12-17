# -*- coding: utf-8 -*-
"""
Nyxia XP - tema "Nyxia XP" per RetroBar (barra delle applicazioni XP nitida a ogni DPI).

Parte dal tema "Windows XP Blue" di RetroBar (Apache-2.0, (c) Sam Johnson / RetroBar contributors)
e sostituisce le bitmap a 1x (pulsante Start 99x33, bandierina 25x20) con versioni a 3x, e attiva le
icone grandi (32px ridotte invece di 16px ingrandite). Il percorso delle immagini viene completato
all'installazione ({{DIR}}).

Uso: python build_retrobar.py <cartella RetroBar-master estratta> <immagine logo XP>
"""
import os, sys, re
sys.path.append(os.path.expandvars(r"%APPDATA%\Python\Python314\site-packages"))
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "NyxiaXP", "Dati", "retrobar")
os.makedirs(OUT, exist_ok=True)
RB, LOGO = sys.argv[1], sys.argv[2]
RES = os.path.join(RB, "RetroBar", "Resources")
K = 3

# ---------------------------------------------------------------- pulsante Start a 3x (3 stati)
src = Image.open(os.path.join(RES, "startxpbluebutton.png")).convert("RGBA")       # 99x99 (3 stati da 33)
W1, H1 = 99, 33
states = []
for i in range(3):
    st = src.crop((0, i * H1, W1, (i + 1) * H1))
    # gradiente: colonna centrale ingrandita in modo liscio (niente blocchi)
    big = st.convert("RGBa").resize((W1 * K, H1 * K), Image.BICUBIC).convert("RGBA")
    # forma: bordo destro arrotondato ricostruito in vettoriale e supercampionato
    SS = 4
    m = Image.new("L", (W1 * K * SS, H1 * K * SS), 0)
    d = ImageDraw.Draw(m)
    r = 15.5 * K * SS
    w, h = W1 * K * SS, H1 * K * SS
    right = w - 2.2 * K * SS
    d.rectangle([0, 0, right - r, h], fill=255)
    d.rounded_rectangle([0, 0, right, h - 0.5 * K * SS], radius=r, fill=255)
    m = m.resize((W1 * K, H1 * K), Image.LANCZOS)
    alpha = np.minimum(np.asarray(big.getchannel("A")).astype(np.float32), np.asarray(m).astype(np.float32))
    # dove l'originale era trasparente per l'antialias a 1x, usa il colore piu' vicino della stessa riga
    px = np.asarray(big).astype(np.float32)
    for y in range(px.shape[0]):
        row = px[y]
        solid = np.where(row[:, 3] > 200)[0]
        if solid.size:
            last = solid.max()
            row[last + 1:, :3] = row[last, :3]
    px[..., 3] = alpha
    states.append(Image.fromarray(np.clip(px, 0, 255).astype(np.uint8), "RGBA"))
btn = Image.new("RGBA", (W1 * K, H1 * K * 3), (0, 0, 0, 0))
for i, st in enumerate(states):
    btn.alpha_composite(st, (0, i * H1 * K))
btn.save(os.path.join(OUT, "start_button.png"), optimize=True)

# ---------------------------------------------------------------- bandierina a 3x (con ombra come l'originale)
logo = Image.open(LOGO).convert("RGBA")
lw, lh = 25 * K, 20 * K
bb = logo.getbbox(); logo = logo.crop(bb)
scale = min((lw - 2 * K) / logo.width, (lh - 2 * K) / logo.height)
lg = logo.convert("RGBa").resize((max(1, int(logo.width * scale)), max(1, int(logo.height * scale))), Image.LANCZOS).convert("RGBA")
canvas = Image.new("RGBA", (lw, lh), (0, 0, 0, 0))
shadow = Image.new("RGBA", lg.size, (0, 40, 0, 0)); shadow.putalpha(lg.getchannel("A").point(lambda v: int(v * 0.45)))
shadow = shadow.filter(ImageFilter.GaussianBlur(K * 0.6))
ox, oy = (lw - lg.width) // 2, (lh - lg.height) // 2
canvas.alpha_composite(shadow, (ox + K, oy + K))
canvas.alpha_composite(lg, (ox, oy))
canvas.save(os.path.join(OUT, "start_logo.png"), optimize=True)

# ---------------------------------------------------------------- XAML
x = open(os.path.join(RB, "RetroBar", "Themes", "Windows XP Blue.xaml"), encoding="utf-8-sig").read()
x = x.replace('UriSource="../Resources/startxpblue.png"', 'UriSource="{{DIR}}/start_logo.png"')
x = x.replace('UriSource="../Resources/startxpbluebutton.png"', 'UriSource="{{DIR}}/start_button.png"')
x = re.sub(r'UriSource="\.\./Resources/([^"]+)"', r'UriSource="pack://application:,,,/RetroBar;component/Resources/\1"', x)
x = re.sub(r'Source="\.\./Resources/([^"]+)"', r'Source="pack://application:,,,/RetroBar;component/Resources/\1"', x)
head = ('<!-- Nyxia XP: derivato dal tema "Windows XP Blue" di RetroBar.\n'
        '     Copyright Sam Johnson and community contributors, https://github.com/dremin/RetroBar\n'
        '     Apache License 2.0: http://www.apache.org/licenses/LICENSE-2.0\n'
        '     Modificato da Nyxia: grafica del pulsante Start e logo ad alta risoluzione, icone grandi. -->\n')
x = x.replace('xmlns:system="clr-namespace:System;assembly=mscorlib">',
              'xmlns:system="clr-namespace:System;assembly=mscorlib">\n    <system:Boolean x:Key="UseLargeIcons">True</system:Boolean>', 1)
open(os.path.join(OUT, "Nyxia XP.xaml"), "w", encoding="utf-8").write(head + x)
print("retrobar theme ok", btn.size, canvas.size, x.count("{{DIR}}"))
