# -*- coding: utf-8 -*-
"""
Nyxia XP - suoni di Windows XP (facoltativi).

I suoni di Windows XP sono opere protette di Microsoft e NON sono nel repository: si ricavano qui,
sul PC dell'utente, da un archivio che l'utente si procura (per esempio "ALL Windows XP Sounds",
https://archive.org/details/windowsxpstartup_201910).

Sicurezza: dall'archivio si leggono SOLO file .wav con nomi noti, in memoria. Nient'altro viene estratto
(eseguibili, script, ecc. vengono ignorati). Ogni suono viene verificato (WAV PCM valido, durata
ragionevole) e riscritto "pulito" (solo formato e campioni, nessun altro blocco di dati).

Uso: build_sounds.py <archivio.zip | cartella> [altro archivio.zip | cartella ...]
Uscita: NyxiaXP/Dati/suoni/<nome>.wav
"""
import os, sys, io, wave, zipfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "NyxiaXP", "Dati", "suoni")

# nome in Nyxia XP -> nomi possibili nell'archivio (originale XP, poi nomi brevi di altri pacchetti)
MAP = {
    "predefinito.wav":            ["Windows XP Ding.wav", "xpding.wav"],
    "asterisco.wav":              ["Windows XP Error.wav", "xperror.wav"],
    "esclamazione.wav":           ["Windows XP Exclamation.wav", "xpexcl.wav"],
    "errore.wav":                 ["Windows XP Critical Stop.wav", "xpcrtstp.wav"],
    "notifica.wav":               ["Windows XP Balloon.wav", "xpballn.wav"],
    "dispositivo_collegato.wav":  ["Windows XP Hardware Insert.wav", "xphdinst.wav"],
    "dispositivo_scollegato.wav": ["Windows XP Hardware Remove.wav", "xphdrem.wav"],
    "dispositivo_errore.wav":     ["Windows XP Hardware Fail.wav", "xphdfail.wav"],
    "accesso.wav":                ["Windows XP Logon Sound.wav", "xplogon.wav"],
    "disconnessione.wav":         ["Windows XP Logoff Sound.wav", "xplogoff.wav"],
    "chiusura.wav":               ["Windows XP Shutdown.wav", "xpshutdn.wav"],
    "avvio.wav":                  ["Windows XP Startup.wav", "xpstartu.wav"],
    "posta.wav":                  ["Windows XP Notify.wav", "xpnotify.wav"],
    "stampa.wav":                 ["Windows XP Print complete.wav", "xpprint.wav"],
    "batteria_critica.wav":       ["Windows XP Battery Critical.wav", "xpbatcrt.wav"],
    "batteria_scarica.wav":       ["Windows XP Battery Low.wav", "xpbatlow.wav"],
    "cestino.wav":                ["Windows XP Recycle.wav", "xprecycl.wav"],
    "navigazione.wav":            ["Windows XP Start.wav", "xpstart.wav"],
    "popup_bloccato.wav":         ["Windows XP Pop-up Blocked.wav"],
    "barra_informazioni.wav":     ["Windows XP Information Bar.wav"],
}
MAX_BYTES = 16 * 1024 * 1024
MAX_SECONDS = 30


def sources(paths):
    """Restituisce {nome file in minuscolo: funzione che legge i byte} per i soli .wav."""
    found = {}
    for p in paths:
        if not p or not os.path.exists(p):
            continue
        if os.path.isdir(p):
            for dp, _, files in os.walk(p):
                for f in files:
                    full = os.path.join(dp, f)
                    if f.lower().endswith(".wav") and not os.path.islink(full) and os.path.getsize(full) <= MAX_BYTES:
                        found.setdefault(f.lower(), (lambda full=full: open(full, "rb").read()))
        elif zipfile.is_zipfile(p):
            z = zipfile.ZipFile(p)
            for info in z.infolist():
                name = info.filename.replace("\\", "/").split("/")[-1]
                if info.is_dir() or not name.lower().endswith(".wav") or info.file_size > MAX_BYTES:
                    continue
                found.setdefault(name.lower(), (lambda z=z, info=info: z.read(info)))
    return found


def clean_wav(data):
    with wave.open(io.BytesIO(data), "rb") as w:
        ch, sw, fr, n = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
        if w.getcomptype() != "NONE" or ch not in (1, 2) or sw not in (1, 2, 3) or not (8000 <= fr <= 96000):
            raise ValueError("formato non supportato")
        if n / fr > MAX_SECONDS:
            raise ValueError("troppo lungo")
        frames = w.readframes(n)
    out = io.BytesIO()
    with wave.open(out, "wb") as w:
        w.setnchannels(ch); w.setsampwidth(sw); w.setframerate(fr); w.writeframes(frames)
    return out.getvalue(), n / fr


def main():
    src = sources(sys.argv[1:])
    if not src:
        print("suoni: nessun archivio trovato (facoltativo, si salta)")
        return
    os.makedirs(OUT, exist_ok=True)
    ok = 0
    for target, names in MAP.items():
        for n in names:
            if n.lower() in src:
                try:
                    data, sec = clean_wav(src[n.lower()]())
                except Exception as e:
                    print("  scartato %s: %s" % (n, e)); continue
                open(os.path.join(OUT, target), "wb").write(data)
                ok += 1
                break
        else:
            print("  mancante:", target)
    print("suoni:", ok, "di", len(MAP))


if __name__ == "__main__":
    main()
