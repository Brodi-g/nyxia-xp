# Componenti, risorse e crediti di terze parti

Nyxia XP è distribuito con licenza MIT (vedi `LICENSE`). I componenti e le risorse qui sotto
mantengono le proprie licenze. **Nel repository pubblico ci sono solo i sorgenti e le risorse create
da Nyxia.** Tutto ciò che appartiene a terzi viene scaricato dalle fonti ufficiali
(`Sorgenti/scarica_componenti.ps1`, con verifica dell'impronta) oppure ricavato in locale dai file
dell'utente (`Sorgenti/prepara_dati.ps1`).

> **Scope of the license (English).** The MIT license in `LICENSE` covers the Nyxia XP source code,
> build scripts and the assets created by Nyxia (mouse pointers drawn in code, Nyxia logo and
> advertising graphics). Third-party components and assets keep their own licenses, listed below.
> "Windows", "Windows XP", the Windows logo, the Bliss photograph and the Windows XP sounds are
> trademarks / copyrighted works of Microsoft Corporation and are not included; this project is not
> affiliated with or endorsed by Microsoft.

| Componente / risorsa | Autore / fonte | Licenza | Nel repository | Note |
|---|---|---|---|---|
| **RetroBar** 1.22.122 (barra XP) | Sam Johnson (dremin) e contributori, https://github.com/dremin/RetroBar | Apache License 2.0 | No (scaricato) | SHA-256 zip `6AB0D097…A128`. Il tema "Nyxia XP" deriva dal tema "Windows XP Blue" di RetroBar (Apache 2.0). Modifiche: grafica ad alta risoluzione, icone grandi, immagini caricate in memoria. RetroBar include gong-wpf-dragdrop (BSD 3-Clause). |
| **.NET Desktop Runtime** 10.0.15 | Microsoft, https://dotnet.microsoft.com | MIT | No (scaricato) | Impronte SHA-512 ufficiali verificate, file firmati Microsoft. Usato solo da RetroBar, in modo privato (nessuna installazione di sistema). |
| **Icone Windows XP** (pacchetto PSD "Windows XP Icons") | ricostruzioni ad alta risoluzione della comunità | CC0 1.0 | No (generate in locale) | Le forme originali sono design Microsoft. |
| **Nuvole "Cloud Textures"** | Resource Boy, https://resourceboy.com | Licenza Resource Boy | No (generate in locale) | Uso consentito dentro applicazioni (anche commerciali). **Vietata la ridistribuzione dei file da soli.** |
| **Fotografia "Bliss"** | Charles O'Rear, © Microsoft Corporation | Tutti i diritti riservati | No | Lo sfondo HD "senza nuvole" e la maschera del prato vengono ricavati in locale dalla copia dell'utente. |
| **Suoni di Windows XP** | © Microsoft Corporation (2001). Fonte: "ALL Windows XP Sounds", Internet Archive, https://archive.org/details/windowsxpstartup_201910 | Tutti i diritti riservati | No (ricavati in locale) | Facoltativi. Dall'archivio si leggono solo i `.wav` con nomi noti, verificati e riscritti puliti. |
| **Logo Windows XP** (bandierina) | Marchio Microsoft | Tutti i diritti riservati | No | Non incluso. Chi lo vuole sceglie un proprio file SVG/PNG/JPG nel pannello e Nyxia XP lo adatta sul suo PC. Il logo predefinito del pulsante start è il logo Nyxia. |
| **Luna10** (stile finestre opzionale) | vaporvance, DeviantArt | Termini dell'autore | No | Facoltativo, fornito dall'utente. L'autore chiede di essere contattato prima di includerlo in un progetto. |
| **Windhawk** (opzionale) | Michael Maltsev (Ramen Software), https://windhawk.net | GPL-3.0 | No | Installato dall'utente solo per lo "Stile finestre XP completo". |
| **Mod "UXTheme hook"** (opzionale) | rounk-ctrl, https://github.com/rounk-ctrl | Open source (catalogo mod Windhawk) | No | Come sopra. |
| **Font** Tahoma, Trebuchet MS, Franklin Gothic | Microsoft (font di Windows) | Licenza di Windows | No | Solo richiamati per nome, già presenti in Windows. |
| Grafica annuncio, logo e icona **Nyxia** | © Nyxia, https://nyxia.it | MIT (con il resto del progetto) | Sì | Puntatori del mouse XP: disegnati in codice da Nyxia XP. |
| Anteprima `docs/preview.jpg` | Nyxia | — | Sì | Immagine dimostrativa composta con le risorse del tema. Lo sfondo è la fotografia Bliss (© Microsoft), ridotta e mostrata solo a scopo illustrativo: non è un file utilizzabile dal programma. |

## Ispirazione e riferimenti (nessun file incluso)
- **XP.css** di Adam Hammad (botoxparty), MIT, https://github.com/botoxparty/XP.css: riferimento per
  i colori e le sfumature del tema Luna. Le finestre di Nyxia XP sono disegnate in codice.
- **Windows XP Theme for Windows 11** di Luka, MIT: consultato come riferimento.
- **Open-Shell Menu** (Ivo Beltchev e The Open-Shell Team), MIT: studiato come riferimento per il menu
  Start classico. Il menu Start XP di Nyxia XP è scritto da zero.
- Schermate di Windows XP raccolte in `Ispirazione/` (solo in locale) come confronto visivo.

## Marchi
Windows, Windows XP, il logo Windows, la fotografia Bliss e i suoni di Windows XP sono marchi o opere
protette di Microsoft Corporation. Nyxia XP è un progetto indipendente, non affiliato né
approvato da Microsoft.
