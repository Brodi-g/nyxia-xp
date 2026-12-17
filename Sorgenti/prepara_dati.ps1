# Nyxia XP - genera la cartella NyxiaXP\Dati a partire dai TUOI file locali.
# Nel repository non ci sono immagini di terzi: la foto Bliss (copyright Microsoft), le nuvole
# Resource Boy (non ridistribuibili da sole) e le icone XP vengono elaborate qui, sul tuo PC.
#
# Servono, nella cartella principale del progetto:
#   Background.jpg                               foto Bliss originale (4400x3300 consigliata)
#   Paesaggio verde sotto cielo limpido.png      Bliss senza nuvole (serve per la maschera del prato)
#   Resource-Boy-Cloud-Textures.zip              https://resourceboy.com (nuvole PNG)
#   Tema\Windows.XP.Icons.zip                    pacchetto icone XP (licenza CC0)
# Facoltativi:
#   Tema\RetroBar-master.zip                     sorgenti RetroBar: rigenera il tema barra "Nyxia XP" (gia' incluso)
#   Sound\windowsxpstartup_201910.zip            suoni di Windows XP, https://archive.org/details/windowsxpstartup_201910
#   grafica Nyxia (solo per chi mantiene il progetto): logo, icona e annuncio sono gia' inclusi nel repository
# Uso: powershell -ExecutionPolicy Bypass -File prepara_dati.ps1
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$py = (Get-Command python).Source
$work = Join-Path ([IO.Path]::GetTempPath()) ('nyxia_dati_' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force $work | Out-Null
Expand-Archive -Force (Join-Path $root 'Resource-Boy-Cloud-Textures.zip') (Join-Path $work 'clouds')
Expand-Archive -Force (Join-Path $root 'Tema\Windows.XP.Icons.zip') (Join-Path $work 'icons')
$ap = Join-Path $PSScriptRoot 'asset_pipeline'
$xpLogo = Join-Path $work 'icons\Windows XP Icons\Components\XP logo - RGB.png'
& $py -E "$ap\build_sky.py"
& $py -E "$ap\build_assets.py" (Join-Path $work 'icons') (Join-Path $work 'clouds\Resource Boy - Cloud Textures')
& $py -E "$ap\build_cursors.py"
$rbZip = Join-Path $root 'Tema\RetroBar-master.zip'
if (Test-Path $rbZip) {
  Expand-Archive -Force $rbZip (Join-Path $work 'retrobar')
  & $py -E "$ap\build_retrobar.py" (Join-Path $work 'retrobar\RetroBar-master') $xpLogo
} else { Write-Host 'Tema barra: uso quello incluso (NyxiaXP\Dati\retrobar).' }
# grafica Nyxia: si rigenera solo se c'e' il sorgente originale, altrimenti restano i file inclusi.
# Il logo XP del pacchetto icone resta solo in locale; il logo predefinito del pulsante start e' quello Nyxia.
if (Test-Path (Join-Path $env:USERPROFILE 'Desktop\Progetti\Social\output\html\nyxia.js')) {
  & $py -E "$ap\build_logo.py" (Join-Path $work 'logo') $xpLogo
  & $py -E "$ap\build_appicon.py" (Join-Path $work 'icon')
  & $py -E "$ap\build_ad.py" (Join-Path $work 'ad')
} else { Write-Host 'Grafica Nyxia: uso quella inclusa.' }
# suoni XP (facoltativi): solo i .wav con nomi noti, verificati e riscritti puliti. Nessun altro file viene estratto.
$snd = Join-Path $root 'Sound\windowsxpstartup_201910.zip'
if (Test-Path $snd) { & $py -E "$ap\build_sounds.py" $snd } else { Write-Host 'Suoni XP: archivio non presente, salto.' }
Remove-Item -Recurse -Force $work
Write-Host 'Dati pronti.'
