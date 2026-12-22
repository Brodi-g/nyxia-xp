<div align="center">

<img src="NyxiaXP/Dati/ui/nyxia_96.png" width="80" alt="Nyxia">

# Nyxia XP

**Windows 11 · Windows XP look**

![Windows 11 x64](https://img.shields.io/badge/Windows%2011-x64-245edc)
![C++17 Win32](https://img.shields.io/badge/C%2B%2B17-Win32%20native-3c8b2c)
![License MIT](https://img.shields.io/badge/license-MIT-ffb000)
![5 languages](https://img.shields.io/badge/EN%20%C2%B7%20IT%20%C2%B7%20ES%20%C2%B7%20FR%20%C2%B7%20DE-5%20languages-1a4fb8)

🇬🇧 [English](#english) · 🇮🇹 [Italiano](#italiano) · 🇪🇸 [Español](#espanol) · 🇫🇷 [Français](#francais) · 🇩🇪 [Deutsch](#deutsch)

<img src="docs/preview.jpg" alt="Nyxia XP: Bliss wallpaper and XP taskbar on Windows 11" width="100%">

<sub>Preview built from the theme's own resources (taskbar, start button, Nyxia logo, icons) at 150% scale.</sub>

</div>

---

<a id="english"></a>
## 🇬🇧 English

**Windows 11 with the look of Windows XP.** Visuals only: security, updates and apps stay Windows 11. One click takes you back.

Nyxia XP is a native C++ program, with no runtime to install, that applies and restores the Windows XP look.

### What it changes
- 🌄 **Bliss wallpaper**, classic or **animated**: clouds drift slowly behind the hill on every monitor. It pauses by itself when the screen is covered.
- 🟩 **XP taskbar on every monitor**, each with its own start button. The **XP Start menu**, written from scratch, opens on the screen you click: All Programs, My Recent Documents, Log Off and Turn Off Computer in XP style.
- 🔍 **Search inside the Start menu**: type and results (apps and files) appear in the left column. Win+S and Win+F work too.
- 📁 **XP file explorer**: folders open in an XP window with menus, toolbar, blue task pane or "Folders" tree. Copy, cut, paste and drag and drop work as usual. Like in XP, folders always keep their yellow XP icon, even when they contain photos: inside XP windows photos, videos and documents show their thumbnails, while the desktop shows icons only, as in XP.
- 📋 **XP copy dialog** with the animated folder, green progress bar and details. When Windows needs to ask you something (a file that already exists, for example) its own dialog appears.
- 🎨 **Blue Luna title bars**, XP system colors, **XP icons** (My Computer, folders, drives, zip archives…) and **XP mouse pointers** drawn in code.
- 📶 **XP wireless network icon** next to the clock, with the "Choose a wireless network" window.
- 🔊 **XP sounds** (startup, log off, notifications…), if you have the files locally.
- 🪟 **Hyprland-style tiling** (optional, off by default): every window opens on the mouse's monitor and the screen splits automatically (on an ultrawide monitor a single window takes half the screen). Win+Shift+arrows swaps windows or moves them to the monitor in that direction. A window moved with the mouse floats where you drop it; double-click its title bar to put it back in the grid.
- 🛡️ **Always on**: a small guardian keeps Nyxia XP running from sign-in onwards. If it ever stops or freezes, it starts again by itself within seconds.
- 🌍 **5 languages**: Italian, English, Spanish, French and German, picked from the Windows language.

### Start button logo
The default logo is the **Nyxia logo in XP colors**. The Windows XP logo is a Microsoft trademark and **is not included**: if you want it, pick your own SVG, PNG or JPG file in the panel and Nyxia XP adapts it on your PC.

### Back to Windows 11
Panel → **Restore Windows 11**, or **Ctrl+Alt+Shift+R**, or `NyxiaXP.exe /restore`.
Every setting is saved before it is changed and put back exactly as it was.

### Build from source
1. Requirements: Visual Studio Build Tools (C++), Python 3 with Pillow and numpy.
2. `Sorgenti\scarica_componenti.ps1` downloads RetroBar and the .NET runtime from their official sources and verifies their hashes.
3. `Sorgenti\prepara_dati.ps1` builds the images locally from **your own** files (Bliss photo, Resource Boy clouds, XP icon pack, optional XP sounds). No third-party assets are in this repository.
4. `Sorgenti\build.bat` produces `NyxiaXP\NyxiaXP.exe`.

### Full XP window style (optional, Windows 11 23H2 and earlier only)
XP frames, buttons (red X) and menus need a theme unlock (**Windhawk** with the **UXTheme hook** mod) and the **Luna10** theme. **On Windows 11 24H2 and later (build 26100+) this option is blocked**: a third-party theme loaded this way makes DWM crash and the screen stays black at sign-in. Nyxia XP does not apply it and, if it finds that theme active, puts the Windows style back. Details in [SECURITY.md](SECURITY.md).

### Security and privacy
No network connections, no services, no system files changed in the default mode. Built with CFG, CET, ASLR and DEP; DLLs load only from System32. See [SECURITY.md](SECURITY.md).

---

<a id="italiano"></a>
## 🇮🇹 Italiano

**Windows 11 con l'aspetto di Windows XP.** Cambia solo la grafica: sicurezza, aggiornamenti e programmi restano quelli di Windows 11. Si torna indietro con un clic.

Nyxia XP è un programma nativo in C++, senza runtime da installare, che applica e ripristina l'aspetto di Windows XP.

### Cosa trasforma
- 🌄 **Sfondo Bliss**, classico oppure **animato**: le nuvole scorrono piano dietro la collina, su tutti i monitor. Si ferma da solo quando lo schermo è coperto.
- 🟩 **Barra delle applicazioni XP su ogni monitor**, ognuna con il suo pulsante start. Il **menu Start XP**, scritto da zero, si apre sullo schermo dove clicchi: Tutti i programmi, Documenti recenti, Disconnetti e Spegni computer in stile XP.
- 🔍 **Ricerca nel menu Start**: scrivi e i risultati (programmi e file) compaiono nella colonna sinistra. Funziona anche con Win+S e Win+F.
- 📁 **Esplora risorse XP**: le cartelle si aprono in una finestra XP con menu, barra degli strumenti, riquadro attività blu o albero "Cartelle". Copia, taglia, incolla e trascinamento funzionano come sempre. Come in XP, le cartelle tengono sempre l'icona gialla di XP, anche quando contengono foto: nelle finestre XP foto, video e documenti mostrano l'anteprima, mentre sul desktop si vedono solo icone, come in XP.
- 📋 **Finestra di copia XP** con la cartella animata, la barra verde e i dettagli. Quando Windows deve chiederti qualcosa (per esempio un file già esistente) compare la sua finestra.
- 🎨 **Barre del titolo blu Luna**, colori di sistema XP, **icone XP** (Risorse del computer, cartelle, unità, archivi zip…) e **puntatori del mouse XP** disegnati in codice.
- 📶 **Icona della rete senza fili XP** vicino all'orologio, con la finestra "Scegliere una rete senza fili".
- 🔊 **Suoni XP** (avvio, disconnessione, notifiche…), se hai i file in locale.
- 🪟 **Finestre affiancate con tasti stile Hyprland** (facoltativo, spento di default): ogni finestra si apre sul monitor del mouse e lo schermo si divide da solo (su un monitor ultra-largo una finestra da sola ne occupa metà). Win+Maiusc+frecce scambia le finestre o le passa al monitor in quella direzione. Una finestra spostata col mouse resta libera dove la lasci; doppio clic sulla barra del titolo e torna nella griglia.
- 🛡️ **Sempre attivo**: un piccolo guardiano tiene in vita Nyxia XP dall'accesso in poi. Se si ferma o si blocca, riparte da solo in pochi secondi.
- 🌍 **5 lingue**: italiano, inglese, spagnolo, francese e tedesco, scelte in base alla lingua di Windows.

### Logo del pulsante start
Il logo predefinito è quello di **Nyxia con i colori XP**. Il logo di Windows XP è un marchio Microsoft e **non è incluso**: se lo vuoi, scegli nel pannello un tuo file SVG, PNG o JPG e Nyxia XP lo adatta sul tuo PC.

### Tornare a Windows 11
Pannello → **Ripristina Windows 11**, oppure **Ctrl+Alt+Maiusc+R**, oppure `NyxiaXP.exe /restore`.
Ogni impostazione toccata viene salvata prima della modifica e rimessa esattamente com'era.

### Compilare dai sorgenti
1. Requisiti: Visual Studio Build Tools (C++), Python 3 con Pillow e numpy.
2. `Sorgenti\scarica_componenti.ps1` scarica RetroBar e il runtime .NET dalle fonti ufficiali e ne verifica le impronte.
3. `Sorgenti\prepara_dati.ps1` prepara in locale le immagini dai **tuoi** file (foto Bliss, nuvole Resource Boy, pacchetto icone XP, suoni XP facoltativi). Il repository non contiene risorse di terzi.
4. `Sorgenti\build.bat` crea `NyxiaXP\NyxiaXP.exe`.

### Stile finestre XP completo (facoltativo, solo fino a Windows 11 23H2)
Cornici, pulsanti (X rossa) e menu in stile XP richiedono uno sblocco dei temi (**Windhawk** con il mod **UXTheme hook**) e il tema **Luna10**. **Su Windows 11 24H2 e successivi (build 26100+) l'opzione è bloccata**: con un tema di terze parti caricato così DWM si arresta e lo schermo resta nero all'accesso. Nyxia XP non la applica e, se trova quel tema attivo, rimette lo stile di Windows. Dettagli in [SECURITY.md](SECURITY.md).

### Sicurezza e privacy
Nessuna connessione di rete, nessun servizio, nessun file di sistema modificato nella modalità predefinita. Eseguibile con CFG, CET, ASLR e DEP; DLL caricate solo da System32. Vedi [SECURITY.md](SECURITY.md).

---

<a id="espanol"></a>
## 🇪🇸 Español

**Windows 11 con el aspecto de Windows XP.** Solo cambia la parte gráfica: la seguridad, las actualizaciones y los programas siguen siendo los de Windows 11. Se vuelve atrás con un clic.

Nyxia XP es un programa nativo en C++, sin runtime que instalar, que aplica y restaura el aspecto de Windows XP.

### Qué cambia
- 🌄 **Fondo Bliss**, clásico o **animado**: las nubes pasan despacio detrás de la colina, en todos los monitores. Se detiene solo cuando la pantalla está tapada.
- 🟩 **Barra de tareas XP en cada monitor**, cada una con su botón Inicio. El **menú Inicio XP**, escrito desde cero, se abre en la pantalla donde haces clic: Todos los programas, Documentos recientes, Cerrar sesión y Apagar equipo al estilo XP.
- 🔍 **Búsqueda dentro del menú Inicio**: escribe y los resultados (programas y archivos) aparecen en la columna izquierda. También con Win+S y Win+F.
- 📁 **Explorador XP**: las carpetas se abren en una ventana XP con menús, barra de herramientas, panel de tareas azul o árbol "Carpetas". Copiar, cortar, pegar y arrastrar funcionan como siempre. Como en XP, las carpetas mantienen siempre su icono amarillo de XP, aunque contengan fotos: en las ventanas XP, fotos, vídeos y documentos muestran su vista previa, y en el escritorio solo se ven iconos, como en XP.
- 📋 **Ventana de copia XP** con la carpeta animada, la barra verde y los detalles. Cuando Windows necesita preguntarte algo (por ejemplo, un archivo que ya existe) aparece su propia ventana.
- 🎨 **Barras de título azules Luna**, colores del sistema XP, **iconos XP** (Mi PC, carpetas, unidades, archivos zip…) y **punteros del ratón XP** dibujados en código.
- 📶 **Icono de red inalámbrica XP** junto al reloj, con la ventana "Elegir una red inalámbrica".
- 🔊 **Sonidos XP** (inicio, cierre de sesión, notificaciones…), si tienes los archivos en tu equipo.
- 🪟 **Ventanas en mosaico con teclas al estilo Hyprland** (opcional, desactivado por defecto): cada ventana se abre en el monitor del ratón y la pantalla se divide sola (en un monitor ultrapanorámico, una ventana sola ocupa la mitad). Win+Mayús+flechas intercambia ventanas o las pasa al monitor en esa dirección. Una ventana movida con el ratón queda libre donde la sueltas; doble clic en su barra de título y vuelve a la cuadrícula.
- 🛡️ **Siempre activo**: un pequeño guardián mantiene Nyxia XP en marcha desde el inicio de sesión. Si se detiene o se bloquea, vuelve a arrancar solo en pocos segundos.
- 🌍 **5 idiomas**: italiano, inglés, español, francés y alemán, según el idioma de Windows.

### Logotipo del botón Inicio
El logotipo predeterminado es el de **Nyxia con los colores de XP**. El logotipo de Windows XP es una marca de Microsoft y **no está incluido**: si lo quieres, elige en el panel tu propio archivo SVG, PNG o JPG y Nyxia XP lo adapta en tu equipo.

### Volver a Windows 11
Panel → **Restaurar Windows 11**, o **Ctrl+Alt+Mayús+R**, o `NyxiaXP.exe /restore`.
Cada ajuste se guarda antes de cambiarlo y se deja exactamente como estaba.

### Compilar desde el código fuente
1. Requisitos: Visual Studio Build Tools (C++), Python 3 con Pillow y numpy.
2. `Sorgenti\scarica_componenti.ps1` descarga RetroBar y el runtime de .NET de sus fuentes oficiales y verifica sus hashes.
3. `Sorgenti\prepara_dati.ps1` prepara las imágenes en tu equipo a partir de **tus** archivos (foto Bliss, nubes de Resource Boy, paquete de iconos XP, sonidos XP opcionales). El repositorio no contiene recursos de terceros.
4. `Sorgenti\build.bat` genera `NyxiaXP\NyxiaXP.exe`.

### Estilo de ventanas XP completo (opcional, solo hasta Windows 11 23H2)
Los marcos, botones (X roja) y menús XP necesitan desbloquear los temas (**Windhawk** con el mod **UXTheme hook**) y el tema **Luna10**. **En Windows 11 24H2 y posteriores (build 26100+) la opción está bloqueada**: con un tema de terceros cargado así, DWM se detiene y la pantalla queda negra al iniciar sesión. Nyxia XP no la aplica y, si encuentra ese tema activo, vuelve a poner el estilo de Windows. Detalles en [SECURITY.md](SECURITY.md).

### Seguridad y privacidad
Sin conexiones de red, sin servicios y sin modificar archivos del sistema en el modo predeterminado. Ejecutable con CFG, CET, ASLR y DEP; las DLL solo se cargan desde System32. Ver [SECURITY.md](SECURITY.md).

---

<a id="francais"></a>
## 🇫🇷 Français

**Windows 11 avec l'apparence de Windows XP.** Seul l'aspect graphique change : la sécurité, les mises à jour et les programmes restent ceux de Windows 11. Un clic suffit pour revenir en arrière.

Nyxia XP est un programme natif en C++, sans runtime à installer, qui applique et restaure l'apparence de Windows XP.

### Ce qu'il transforme
- 🌄 **Fond d'écran Bliss**, classique ou **animé** : les nuages passent lentement derrière la colline, sur tous les écrans. Il se met en pause tout seul quand l'écran est couvert.
- 🟩 **Barre des tâches XP sur chaque écran**, chacune avec son bouton Démarrer. Le **menu Démarrer XP**, écrit de zéro, s'ouvre sur l'écran où vous cliquez : Tous les programmes, Mes documents récents, Fermer la session et Arrêter l'ordinateur à la manière de XP.
- 🔍 **Recherche dans le menu Démarrer** : tapez et les résultats (programmes et fichiers) apparaissent dans la colonne de gauche. Win+S et Win+F fonctionnent aussi.
- 📁 **Explorateur XP** : les dossiers s'ouvrent dans une fenêtre XP avec menus, barre d'outils, volet des tâches bleu ou arborescence « Dossiers ». Copier, couper, coller et glisser-déposer fonctionnent comme d'habitude. Comme dans XP, les dossiers gardent toujours leur icône jaune de XP, même quand ils contiennent des photos : dans les fenêtres XP, photos, vidéos et documents affichent leur aperçu, et le bureau n'affiche que des icônes, comme dans XP.
- 📋 **Fenêtre de copie XP** avec le dossier animé, la barre verte et les détails. Quand Windows doit vous poser une question (un fichier qui existe déjà, par exemple), sa propre fenêtre apparaît.
- 🎨 **Barres de titre bleues Luna**, couleurs système XP, **icônes XP** (Poste de travail, dossiers, lecteurs, archives zip…) et **pointeurs de souris XP** dessinés en code.
- 📶 **Icône réseau sans fil XP** près de l'horloge, avec la fenêtre « Choisir un réseau sans fil ».
- 🔊 **Sons XP** (démarrage, fermeture de session, notifications…), si vous avez les fichiers sur votre PC.
- 🪟 **Fenêtres en mosaïque avec raccourcis façon Hyprland** (facultatif, désactivé par défaut) : chaque fenêtre s'ouvre sur l'écran de la souris et l'écran se partage tout seul (sur un écran ultra-large, une fenêtre seule en occupe la moitié). Win+Maj+flèches échange les fenêtres ou les envoie vers l'écran dans cette direction. Une fenêtre déplacée à la souris reste libre là où vous la posez ; un double-clic sur sa barre de titre la remet dans la grille.
- 🛡️ **Toujours actif** : un petit gardien maintient Nyxia XP en marche dès l'ouverture de session. S'il s'arrête ou se bloque, il redémarre tout seul en quelques secondes.
- 🌍 **5 langues** : italien, anglais, espagnol, français et allemand, selon la langue de Windows.

### Logo du bouton Démarrer
Le logo par défaut est celui de **Nyxia aux couleurs de XP**. Le logo de Windows XP est une marque de Microsoft et **n'est pas inclus** : si vous le souhaitez, choisissez dans le panneau votre propre fichier SVG, PNG ou JPG et Nyxia XP l'adapte sur votre PC.

### Revenir à Windows 11
Panneau → **Restaurer Windows 11**, ou **Ctrl+Alt+Maj+R**, ou `NyxiaXP.exe /restore`.
Chaque réglage est sauvegardé avant d'être modifié puis remis exactement comme avant.

### Compiler depuis les sources
1. Prérequis : Visual Studio Build Tools (C++), Python 3 avec Pillow et numpy.
2. `Sorgenti\scarica_componenti.ps1` télécharge RetroBar et le runtime .NET depuis leurs sources officielles et vérifie leurs empreintes.
3. `Sorgenti\prepara_dati.ps1` prépare les images sur votre PC à partir de **vos** fichiers (photo Bliss, nuages Resource Boy, pack d'icônes XP, sons XP facultatifs). Le dépôt ne contient aucune ressource tierce.
4. `Sorgenti\build.bat` génère `NyxiaXP\NyxiaXP.exe`.

### Style de fenêtres XP complet (facultatif, jusqu'à Windows 11 23H2 seulement)
Les cadres, boutons (X rouge) et menus XP demandent un déblocage des thèmes (**Windhawk** avec le mod **UXTheme hook**) et le thème **Luna10**. **Sous Windows 11 24H2 et versions ultérieures (build 26100+), l'option est bloquée** : avec un thème tiers chargé ainsi, DWM s'arrête et l'écran reste noir à l'ouverture de session. Nyxia XP ne l'applique pas et, s'il trouve ce thème actif, remet le style de Windows. Détails dans [SECURITY.md](SECURITY.md).

### Sécurité et confidentialité
Aucune connexion réseau, aucun service, aucun fichier système modifié dans le mode par défaut. Exécutable compilé avec CFG, CET, ASLR et DEP ; les DLL ne sont chargées que depuis System32. Voir [SECURITY.md](SECURITY.md).

---

<a id="deutsch"></a>
## 🇩🇪 Deutsch

**Windows 11 im Look von Windows XP.** Nur die Optik ändert sich: Sicherheit, Updates und Programme bleiben die von Windows 11. Ein Klick bringt alles zurück.

Nyxia XP ist ein natives C++-Programm ohne zu installierende Laufzeitumgebung, das den Windows-XP-Look anwendet und wiederherstellt.

### Was sich ändert
- 🌄 **Bliss-Hintergrund**, klassisch oder **animiert**: Wolken ziehen langsam hinter dem Hügel vorbei, auf allen Bildschirmen. Er pausiert von selbst, wenn der Bildschirm verdeckt ist.
- 🟩 **XP-Taskleiste auf jedem Bildschirm**, jede mit eigener Start-Schaltfläche. Das von Grund auf neu geschriebene **XP-Startmenü** öffnet sich auf dem Bildschirm, auf dem Sie klicken: Alle Programme, Zuletzt verwendete Dokumente, Abmelden und Ausschalten im XP-Stil.
- 🔍 **Suche im Startmenü**: Tippen Sie los, und die Ergebnisse (Programme und Dateien) erscheinen in der linken Spalte. Auch mit Win+S und Win+F.
- 📁 **XP-Explorer**: Ordner öffnen sich in einem XP-Fenster mit Menüs, Symbolleiste, blauem Aufgabenbereich oder „Ordner“-Baum. Kopieren, Ausschneiden, Einfügen und Ziehen funktionieren wie gewohnt. Wie in XP behalten Ordner immer ihr gelbes XP-Symbol, auch wenn sie Fotos enthalten: In XP-Fenstern zeigen Fotos, Videos und Dokumente ihre Vorschau, auf dem Desktop erscheinen wie in XP nur Symbole.
- 📋 **XP-Kopierdialog** mit animiertem Ordner, grünem Fortschrittsbalken und Details. Wenn Windows etwas fragen muss (zum Beispiel bei einer bereits vorhandenen Datei), erscheint sein eigenes Fenster.
- 🎨 **Blaue Luna-Titelleisten**, XP-Systemfarben, **XP-Symbole** (Arbeitsplatz, Ordner, Laufwerke, ZIP-Archive…) und **XP-Mauszeiger**, im Code gezeichnet.
- 📶 **XP-Symbol für Drahtlosnetzwerke** neben der Uhr, mit dem Fenster „Drahtlosnetzwerk auswählen“.
- 🔊 **XP-Sounds** (Start, Abmelden, Benachrichtigungen…), wenn die Dateien lokal vorhanden sind.
- 🪟 **Fenster-Kacheln mit Tasten im Hyprland-Stil** (optional, standardmäßig aus): Jedes Fenster öffnet sich auf dem Bildschirm der Maus, und der Bildschirm wird automatisch aufgeteilt (auf einem Ultrawide-Bildschirm belegt ein einzelnes Fenster die Hälfte). Win+Umschalt+Pfeiltasten tauscht Fenster oder schiebt sie auf den Bildschirm in dieser Richtung. Ein mit der Maus verschobenes Fenster bleibt frei dort, wo Sie es ablegen; ein Doppelklick auf die Titelleiste setzt es zurück ins Raster.
- 🛡️ **Immer aktiv**: Ein kleiner Wächter hält Nyxia XP ab der Anmeldung am Laufen. Stoppt oder hängt es einmal, startet es in wenigen Sekunden von selbst neu.
- 🌍 **5 Sprachen**: Italienisch, Englisch, Spanisch, Französisch und Deutsch, passend zur Windows-Sprache.

### Logo der Start-Schaltfläche
Standardmäßig wird das **Nyxia-Logo in XP-Farben** verwendet. Das Windows-XP-Logo ist eine Marke von Microsoft und **nicht enthalten**: Wer es möchte, wählt im Einstellungsfenster eine eigene SVG-, PNG- oder JPG-Datei, und Nyxia XP passt sie auf dem eigenen PC an.

### Zurück zu Windows 11
Einstellungsfenster → **Windows 11 zurück**, oder **Strg+Alt+Umschalt+R**, oder `NyxiaXP.exe /restore`.
Jede Einstellung wird vor der Änderung gesichert und danach genau so wiederhergestellt, wie sie war.

### Aus dem Quellcode erstellen
1. Voraussetzungen: Visual Studio Build Tools (C++), Python 3 mit Pillow und numpy.
2. `Sorgenti\scarica_componenti.ps1` lädt RetroBar und die .NET-Laufzeit von den offiziellen Quellen und prüft die Prüfsummen.
3. `Sorgenti\prepara_dati.ps1` erstellt die Bilder lokal aus **Ihren eigenen** Dateien (Bliss-Foto, Resource-Boy-Wolken, XP-Symbolpaket, optionale XP-Sounds). Das Repository enthält keine Ressourcen Dritter.
4. `Sorgenti\build.bat` erzeugt `NyxiaXP\NyxiaXP.exe`.

### Vollständiger XP-Fensterstil (optional, nur bis Windows 11 23H2)
XP-Rahmen, -Schaltflächen (rotes X) und -Menüs brauchen eine Design-Freischaltung (**Windhawk** mit dem Mod **UXTheme hook**) und das Design **Luna10**. **Unter Windows 11 24H2 und neuer (Build 26100+) ist die Option gesperrt**: Ein so geladenes Design eines Drittanbieters lässt DWM abstürzen, und der Bildschirm bleibt bei der Anmeldung schwarz. Nyxia XP wendet sie nicht an und stellt den Windows-Stil wieder her, falls dieses Design aktiv ist. Details in [SECURITY.md](SECURITY.md).

### Sicherheit und Datenschutz
Keine Netzwerkverbindungen, keine Dienste, keine geänderten Systemdateien im Standardmodus. Kompiliert mit CFG, CET, ASLR und DEP; DLLs werden nur aus System32 geladen. Siehe [SECURITY.md](SECURITY.md).

---

<div align="center">

### License · Credits

Nyxia XP code and Nyxia assets: [MIT](LICENSE). Third-party components and credits: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

Windows, Windows XP, the Windows logo, the Bliss photograph and the Windows XP sounds belong to Microsoft Corporation.
Nyxia XP is an independent project, not affiliated with or endorsed by Microsoft.

**Software, websites, UI/UX design: [nyxia.it](https://nyxia.it) · info@nyxia.it**

</div>
