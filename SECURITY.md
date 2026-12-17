# Sicurezza di Nyxia XP

Nyxia XP cambia **solo l'aspetto grafico** di Windows 11. Questo documento riassume l'audit di
sicurezza e le scelte fatte per non indebolire il sistema.

## Cosa NON fa (modalità predefinita)
- Non modifica file di sistema, driver, servizi, criteri di sicurezza, firewall, Defender o UAC.
- Non inietta codice in Esplora risorse o in altri processi: barre del titolo via API ufficiale DWM,
  finestra di copia via UI Automation (accessibilità), menu Start tramite hook di tastiera a basso
  livello (se l'agente si blocca, Windows rimuove l'hook da solo).
- Nessuna connessione di rete. Si aprono solo il client di posta / il browser quando l'utente
  clicca sui contatti Nyxia.
- Nessuna installazione di sistema: RetroBar e il runtime .NET sono privati nella cartella
  `%LOCALAPPDATA%\NyxiaXP`. Il ripristino la elimina.

## Backup e ripristino
- Ogni valore modificato viene salvato prima della modifica, una sola volta. I salvataggi
  successivi non sovrascrivono mai l'originale. Il file è scritto in modo atomico dopo ogni voce,
  quindi un'interruzione resta ripristinabile.
- Il ripristino è verificato confrontando il registro prima e dopo, valore per valore.
- Copie `.reg` di sicurezza in `stato\reg_originali`. Dopo il ripristino l'ultimo backup resta in
  `%TEMP%\NyxiaXP_ultimo_backup`.
- Ripristino d'emergenza sempre disponibile: **Ctrl+Alt+Maiusc+R**, icona nell'area di notifica,
  collegamento "Ripristina Windows 11" nel menu Start, oppure `NyxiaXP.exe /restore`.

## Indurimento dell'eseguibile
- Compilato con `/GS`, `/sdl`, Control Flow Guard, compatibilità CET (shadow stack), ASLR a 64 bit,
  DEP, CRT statico.
- `/DEPENDENTLOADFLAG:0x800` e `SetDefaultDllDirectories(System32)`: le DLL vengono caricate solo
  da System32. Niente "DLL planting" accanto all'eseguibile.
- Mitigazioni di processo: niente immagini da percorsi di rete o a bassa integrità, controlli rigidi
  sugli handle.
- La parte amministratore (solo per le icone di cartelle e unità):
  - accetta solo DLL firmate Microsoft e disattiva i punti di estensione legacy;
  - accetta solo due operazioni e solo i percorsi del programma;
  - crea `%ProgramData%\NyxiaXP` con permessi espliciti (SYSTEM/Administrators: controllo completo,
    Users: sola lettura), rifiutando junction e collegamenti preesistenti;
  - copia solo file `.ico` da un elenco fisso.

## File scelti dall'utente (logo e suoni)
- Logo del pulsante start: il file SVG/PNG/JPG scelto viene solo letto, al massimo 32 MB e 16384 pixel
  per lato. Dall'SVG vengono tolti DOCTYPE, entità esterne, script, `foreignObject` e immagini
  collegate (restano solo quelle incorporate). Disegno e decodifica sono fatti da Direct2D e WIC, i
  componenti di Windows. Le uscite sono solo PNG nella cartella dei dati del programma.
- Suoni XP: dall'archivio si leggono in memoria solo i `.wav` con nomi noti. Ogni suono viene
  verificato (WAV PCM, durata ragionevole) e riscritto pulito. Eseguibili o altri file presenti
  nell'archivio non vengono mai estratti né aperti. Il modulo Suoni assegna solo eventi che esistono
  già in Windows, quindi il ripristino non lascia chiavi nuove nel registro.

## Resistenza agli aggiornamenti di Windows
- Finestra di copia: se un aggiornamento cambia la finestra originale e non riesce a leggerla,
  la finestra di Windows ricompare dopo 1,5 s. Non resta mai nascosto nulla.
- Sfondo animato: se cambia la struttura del desktop resta lo sfondo statico. Si ricostruisce da
  solo dopo il riavvio di Esplora risorse o se cambiano i monitor.
- Barra XP: se RetroBar si arresta ripetutamente, torna visibile la barra di Windows 11.
- Stile finestre XP completo (opzionale): a ogni accesso viene controllato. Se lo sblocco smette
  di funzionare, si torna subito allo stile originale di Windows invece di restare con il tema
  "classico".

## Componenti di terze parti
- Runtime .NET: impronte SHA-512 ufficiali e firma Microsoft verificate.
- RetroBar: release ufficiale GitHub con impronta SHA-256 fissata. Non è firmato digitalmente
  dall'autore, ma l'impronta impedisce sostituzioni.
- Opzione "Stile finestre XP completo": **bloccata su Windows 11 24H2 e successivi (build 26100+).**
  Il 03/12/2026, su build 26300, il tema Luna10 caricato con Windhawk + "UXTheme hook" ha fatto
  arrestare DWM (`dwmredir.dll`, eccezione 0x80070005): schermo nero e sessione disattivata
  all'accesso. Da allora l'opzione non si può attivare su queste versioni, l'installazione guidata non
  parte e, a ogni accesso, se il tema di terze parti risulta attivo viene rimesso quello di Windows.
- Sulle versioni precedenti, l'opzione **riduce la sicurezza mentre è attiva**. Richiede Windhawk
  e il mod "UXTheme hook", che disattivano il controllo della firma dei temi dentro i processi di
  Windows. I file di tema sono stati usati in attacchi reali (ThemeBleed, CVE-2023-38146): usare
  solo temi da fonti fidate. L'opzione è disattivata di default.

## Segnalare un problema
Scrivi a info@nyxia.it.
