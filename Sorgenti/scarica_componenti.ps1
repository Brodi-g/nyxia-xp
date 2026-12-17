# Nyxia XP - scarica i componenti esterni dalle fonti ufficiali e ne verifica l'integrita'.
#   RetroBar 1.22.122 (Apache-2.0)            https://github.com/dremin/RetroBar
#   .NET Desktop Runtime 10.0.15 (MIT)        https://dotnet.microsoft.com  (file firmati Microsoft)
# I file vengono accettati SOLO se l'impronta SHA corrisponde a quella fissata qui sotto.
# Uso: powershell -ExecutionPolicy Bypass -File scarica_componenti.ps1
$ErrorActionPreference = 'Stop'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12 -bor [Net.SecurityProtocolType]::Tls13
$root = Split-Path -Parent $PSScriptRoot
$comp = Join-Path $root 'NyxiaXP\Componenti'
$tmp  = Join-Path ([IO.Path]::GetTempPath()) ('nyxia_comp_' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force $tmp, $comp | Out-Null

$files = @(
  @{ Url='https://github.com/dremin/RetroBar/releases/download/v1.22.122/RetroBar.Portable.zip'; Alg='SHA256';
     Hash='6AB0D0972535E5EFEDC13C83403B52883EDB06881D2D6AA18BF8AF379BC7A128' },
  @{ Url='https://builds.dotnet.microsoft.com/dotnet/Runtime/10.0.15/dotnet-runtime-10.0.15-win-x64.zip'; Alg='SHA512';
     Hash='06F0BEDD59AE4AC722ADA805A6D6BBF605BCDC790C71F59B7003878072902B5CDE5DEC8C40C0BAA81192660D4748E9D79AFDBDCB0C0EA9D6B821D0A044C4C6DD' },
  @{ Url='https://builds.dotnet.microsoft.com/dotnet/WindowsDesktop/10.0.15/windowsdesktop-runtime-10.0.15-win-x64.zip'; Alg='SHA512';
     Hash='D82EE2E70F0C1EE7AF3A908A944541993782AA80A3FD2B2E02A3FDF27EDC81C0AD946F14A3FE34BAE295F1B7A23F5D35A466239726E4457BB200DE0344E077C4' }
)
foreach ($f in $files) {
  $out = Join-Path $tmp (Split-Path $f.Url -Leaf)
  Write-Host "Download $($f.Url)"
  Invoke-WebRequest -UseBasicParsing -Uri $f.Url -OutFile $out
  $h = (Get-FileHash $out -Algorithm $f.Alg).Hash
  if ($h -ne $f.Hash) { throw "Impronta NON valida per $out ($h). Download scartato." }
  Write-Host "  impronta verificata"
}
$rb = Join-Path $comp 'RetroBar'; New-Item -ItemType Directory -Force $rb | Out-Null
Expand-Archive -Force (Join-Path $tmp 'RetroBar.Portable.zip') (Join-Path $tmp 'rb')
Copy-Item (Join-Path $tmp 'rb\64-bit\*') $rb -Force
$dn = Join-Path $comp 'dotnet'; New-Item -ItemType Directory -Force $dn | Out-Null
Expand-Archive -Force (Join-Path $tmp 'dotnet-runtime-10.0.15-win-x64.zip') $dn
Expand-Archive -Force (Join-Path $tmp 'windowsdesktop-runtime-10.0.15-win-x64.zip') $dn
# i file del runtime devono essere firmati da Microsoft
foreach ($bin in @("$dn\dotnet.exe", "$dn\host\fxr\10.0.15\hostfxr.dll")) {
  $sig = Get-AuthenticodeSignature $bin
  if ($sig.Status -ne 'Valid' -or $sig.SignerCertificate.Subject -notmatch 'O=Microsoft Corporation') { throw "Firma non valida: $bin" }
}
Remove-Item -Recurse -Force $tmp
Write-Host "Componenti pronti in $comp"
