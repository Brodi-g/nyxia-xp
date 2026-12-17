@echo off
rem Nyxia XP - compilazione (Visual Studio Build Tools, C++17, ottimizzazione massima, CRT statico)
setlocal
set VSDIR=
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set VSDIR=%%i
if "%VSDIR%"=="" (echo Visual Studio Build Tools non trovati & exit /b 1)
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0src"
if not exist obj mkdir obj
rc /nologo /fo obj\app.res app.rc || exit /b 1
cl /nologo /c /O2 /Oi /GL /Gy /GS /sdl /guard:cf /MT /Zi /Fdobj\ /EHsc /std:c++17 /utf-8 /W3 /permissive- /DUNICODE /D_UNICODE /DNDEBUG /Foobj\ ^
   i18n.cpp util.cpp backup.cpp luna.cpp welcome.cpp modules.cpp panel.cpp wallpaper.cpp frames.cpp copyskin.cpp startmenu.cpp search.cpp wifi.cpp explorer.cpp tiler.cpp logo.cpp agent.cpp main.cpp || exit /b 1
link /nologo /LTCG /GUARD:CF /CETCOMPAT /DYNAMICBASE /HIGHENTROPYVA /NXCOMPAT /DEPENDENTLOADFLAG:0x800 /DEBUG:FULL /PDB:obj\NyxiaXP.pdb /MAP:obj\NyxiaXP.map /OPT:REF /OPT:ICF /SUBSYSTEM:WINDOWS /MANIFEST:NO /OUT:"%~dp0..\NyxiaXP\NyxiaXP.exe" ^
   obj\*.obj obj\app.res user32.lib gdi32.lib shell32.lib ole32.lib oleaut32.lib advapi32.lib comctl32.lib uxtheme.lib || exit /b 1
echo OK: %~dp0..\NyxiaXP\NyxiaXP.exe
