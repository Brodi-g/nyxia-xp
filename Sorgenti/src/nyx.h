// Nyxia XP - trasforma graficamente Windows 11 in Windows XP (e ritorno).
// Header comune.
#pragma once
#ifndef UNICODE
#define UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <objbase.h>
#include <string>
#include <vector>
#include <map>
#include <set>
#include <functional>
#include <memory>
#include <mutex>
#include <atomic>
#include <thread>
#include <algorithm>
#include <cmath>

namespace Gdiplus { class Graphics; class Bitmap; }

#define NYX_VERSION L"1.0"
#define NYX_APPNAME L"Nyxia XP"

// ------------------------------------------------------------------ messaggi IPC verso l'agente
#define NYX_AGENT_CLASS L"NyxiaXP.Agent"
#define WM_NYX_QUIT      (WM_APP + 101)   // chiusura pulita (ripristina finestre, ferma barra/menu)
#define WM_NYX_RELOAD    (WM_APP + 102)   // rilegge la configurazione
#define WM_NYX_ANIMPAUSE (WM_APP + 103)   // wParam: 1 pausa, 0 riprendi, 2 alterna
#define WM_NYX_SHOWPANEL (WM_APP + 104)
#define WM_NYX_LOGO      (WM_APP + 105)   // logo del pulsante start cambiato: wParam 1 = Windows XP, 0 = Nyxia
#define NYX_GUARD_MUTEX  L"NyxiaXP.Guardian"    // un solo guardiano per sessione
#define NYX_STOP_EVENT   L"NyxiaXP.AgentStop"   // chiusura voluta dell'agente: il guardiano non lo fa ripartire

// ------------------------------------------------------------------ configurazione scelta dall'utente
struct Config {
    int  wallpaper   = 1;     // 0 = Bliss classico, 1 = Bliss animato (nuvole), 2 = non modificare
    bool taskbar     = true;  // barra XP (RetroBar)
    bool startmenu   = true;  // menu Start XP (Open-Shell)
    bool frames      = false; // (scelta dell'utente: finestre normali di Windows, senza barre del titolo colorate)  // barre del titolo blu + caratteri XP
    bool colors      = true;  // colori di sistema XP, tema chiaro, niente trasparenze
    bool icons       = true;  // icone XP (desktop + cartelle/unita')
    bool cursors     = true;  // puntatori XP
    bool copydlg     = true;  // finestra di copia XP animata
    bool ctxmenu     = true;  // menu contestuale classico
    bool sounds      = true;  // suoni (solo se presenti in Dati\suoni)
    bool msstyles    = false; // stile finestre XP completo (richiede sblocco temi di terze parti)
    bool noThumbs    = true;  // cartelle XP anche con contenuto (in Esplora risorse XP; le foto tengono l'anteprima)
    bool xpSearch    = true;  // ricerca in stile XP (Start, Win+S, Win+F) al posto di quella di Windows 11
    bool wifiIcon    = true;
    bool xpExplorer  = true;
    bool tiling      = false; // finestre affiancate automaticamente (stile Hyprland)
    int  uiScale     = 100;   // dimensione elementi (%): caratteri, barra, icone del desktop e menu Start insieme
    bool scaleCustom = false; // regolazione dei singoli elementi
    int  scaleFont = 100, scaleBar = 100, scaleIcons = 100, scaleStart = 100;
    int  ScaleFont() const  { return scaleCustom ? scaleFont : uiScale; }
    int  ScaleBar() const   { return scaleCustom ? scaleBar : uiScale; }
    int  ScaleIcons() const { return scaleCustom ? scaleIcons : uiScale; }
    int  ScaleStart() const { return scaleCustom ? scaleStart : uiScale; }  // le cartelle si aprono con Esplora risorse XP (finestra XP di Nyxia)  // icona della rete senza fili XP nell'area di notifica
    bool logoXp      = false; // logo del pulsante start: false = Nyxia (predefinito), true = Windows XP fornito dall'utente
    // avanzate (config.ini)
    int  fps         = 30;    // fotogrammi/s dello sfondo animato
    int  cloudSpeed  = 100;   // % velocita' nuvole
    int  cloudCount  = 100;   // % densita' nuvole
    int  corners     = 3;     // DWM_WINDOW_CORNER_PREFERENCE: 1 = squadrati, 3 = arrotondati piccoli
    bool pauseOnFull = true;  // ferma l'animazione quando lo schermo e' coperto
    bool copyDetails = true;  // dettagli avanzati aperti di default
    void Load(const std::wstring& ini);
    void Save(const std::wstring& ini) const;
};

// ------------------------------------------------------------------ percorsi
namespace Paths {
    extern std::wstring Exe;          // eseguibile corrente
    extern std::wstring ExeDir;       // cartella dell'eseguibile
    extern std::wstring Source;       // cartella del programma "sorgente" (con Dati e Componenti)
    extern std::wstring Install;      // %LOCALAPPDATA%\NyxiaXP
    extern std::wstring State;        // %LOCALAPPDATA%\NyxiaXP\stato
    extern std::wstring Data;         // <base>\Dati (installazione se presente, altrimenti sorgente)
    void Init();
    std::wstring InstallExe();
    std::wstring ConfigIni();
    std::wstring DataOf(const std::wstring& base);
    std::wstring Ui(const std::wstring& name);   // Dati\ui\name
}

// ------------------------------------------------------------------ utilita'
std::wstring Fmt(const wchar_t* fmt, ...);
std::wstring ExpandEnv(const std::wstring& s);
std::wstring KnownFolder(REFKNOWNFOLDERID id);
bool FileExists(const std::wstring& p);
bool DirExists(const std::wstring& p);
bool EnsureDir(const std::wstring& p);
bool DeleteTree(const std::wstring& p);
bool CopyTree(const std::wstring& from, const std::wstring& to, std::function<void(const std::wstring&)> onFile = nullptr);
std::string  ReadFileA(const std::wstring& p);
bool WriteFileA(const std::wstring& p, const std::string& data);
std::string  ToUtf8(const std::wstring& s);
std::wstring FromUtf8(const std::string& s);
std::wstring Hex(const BYTE* p, size_t n);
std::vector<BYTE> Unhex(const std::wstring& s);
std::wstring Trim(const std::wstring& s);
std::wstring Lower(std::wstring s);
std::wstring PathJoin(const std::wstring& a, const std::wstring& b);
std::wstring DirName(const std::wstring& p);
std::wstring FileName(const std::wstring& p);
void Log(const wchar_t* fmt, ...);
void LogException(const wchar_t* who, EXCEPTION_POINTERS* ep);   // errore fatale: riga nel registro senza memoria nuova ne' lucchetti
std::wstring IniGet(const std::wstring& ini, const wchar_t* sec, const wchar_t* key, const wchar_t* def = L"");
void IniSet(const std::wstring& ini, const wchar_t* sec, const wchar_t* key, const std::wstring& v);
bool IsElevated();
DWORD RunWait(const std::wstring& exe, const std::wstring& args, DWORD timeoutMs = INFINITE, bool hidden = true, const wchar_t* env = nullptr, const wchar_t* cwd = nullptr);
HANDLE RunAsync(const std::wstring& exe, const std::wstring& args, bool hidden, const wchar_t* env = nullptr, const wchar_t* cwd = nullptr, DWORD* pid = nullptr);
bool RunElevatedWait(const std::wstring& exe, const std::wstring& args, DWORD* exitCode);
std::vector<DWORD> FindProcesses(const std::wstring& exeName, const std::wstring& fullPathPrefix = L"");
std::wstring ProcessPath(DWORD pid);
std::wstring ProcessCmdLine(DWORD pid);     // riga di comando di un processo dello stesso utente ("" se non leggibile)
bool KillProcess(DWORD pid, DWORD waitMs = 3000);
bool CloseProcessGracefully(DWORD pid, DWORD waitMs);
bool CreateShortcut(const std::wstring& lnk, const std::wstring& target, const std::wstring& args, const std::wstring& desc, const std::wstring& icon, int iconIdx = 0);
void BroadcastSettingChange(const wchar_t* area);
float DpiScaleFor(HWND h);
UINT  DpiFor(HWND h);
std::wstring WinVerString();
DWORD WinBuild();

// ------------------------------------------------------------------ backup / ripristino (backup.cpp)
namespace Backup {
    // ogni modifica al sistema passa da qui: il valore originale viene salvato
    // (una sola volta) prima di essere toccato.
    bool Load();                                  // legge stato\backup.dat
    bool Save();
    bool Any();
    bool Applied(const wchar_t* module);
    void SetApplied(const wchar_t* module, bool on);
    std::vector<std::wstring> AppliedModules();

    void SaveValue(const wchar_t* module, HKEY root, const std::wstring& sub, const std::wstring& name);
    void SaveKey(const wchar_t* module, HKEY root, const std::wstring& sub);          // esistenza della chiave
    void SaveTree(const wchar_t* module, HKEY root, const std::wstring& sub);         // intero albero
    void SaveFile(const wchar_t* module, const std::wstring& path);                   // copia di sicurezza / esistenza
    void SaveDirExists(const wchar_t* module, const std::wstring& path);
    void SetMisc(const wchar_t* module, const std::wstring& name, const std::wstring& val);
    std::wstring GetMisc(const wchar_t* module, const std::wstring& name, const std::wstring& def = L"");
    bool HasMisc(const wchar_t* module, const std::wstring& name);

    // scritture con backup automatico
    bool SetDword(const wchar_t* m, HKEY root, const std::wstring& sub, const std::wstring& name, DWORD v);
    bool SetString(const wchar_t* m, HKEY root, const std::wstring& sub, const std::wstring& name, const std::wstring& v, DWORD type = REG_SZ);
    bool SetBinary(const wchar_t* m, HKEY root, const std::wstring& sub, const std::wstring& name, const void* p, DWORD n);
    bool DeleteValue(const wchar_t* m, HKEY root, const std::wstring& sub, const std::wstring& name);

    void RestoreModule(const wchar_t* module);    // ripristina tutto cio' che e' stato salvato per il modulo
    void ForgetModule(const wchar_t* module);
    void ExportRegSafety(HKEY root, const std::wstring& sub);   // .reg di sicurezza (una tantum)
    std::wstring FilePath();
    void SetFilePath(const std::wstring& p);      // per l'helper amministratore
}

// lettura registro semplice
bool RegGetDword(HKEY root, const std::wstring& sub, const std::wstring& name, DWORD& out);
bool RegGetString(HKEY root, const std::wstring& sub, const std::wstring& name, std::wstring& out);
bool RegGetBinary(HKEY root, const std::wstring& sub, const std::wstring& name, std::vector<BYTE>& out);
bool RegKeyExists(HKEY root, const std::wstring& sub);

// ------------------------------------------------------------------ moduli (modules.cpp)
struct Progress {
    std::function<void(const std::wstring&)> status;
};
namespace Theme {
    bool IsActive();
    bool Apply(const Config& c, Progress& p, std::wstring& err, bool& adminDeclined);
    bool Restore(Progress& p, std::wstring& err);
    int  AdminMain(const std::wstring& op, const std::wstring& stateFile, const std::wstring& dataDir);
    void RestartExplorer(bool clearIconCache, std::function<void()> whileDown = nullptr);
    bool InstallFiles(Progress& p, std::wstring& err);
    void StartAgent();
    bool StopAgent(DWORD waitMs);
    void CleanOldExes();                   // toglie le copie vecchie del programma messe da parte mentre erano in uso
    void UpgradeBarSettings();             // aggiunge alla barra XP le impostazioni introdotte dopo l'installazione
    void UpgradeThumbs();                  // opzione "cartelle XP" attiva ma applicata da una versione precedente: completa
    std::wstring DescribeState();
    bool SoundsAvailable();
    std::vector<std::wstring> DetectConflicts(Config& c, bool adjust);
    void WallpaperEngineControl(const wchar_t* cmd);
    std::wstring OpenShellExe();
    bool MsstylesReady();
    bool MsstylesSupported();       // false su Windows 11 24H2+ (DWM si arresta con temi di terze parti)
    void CheckMsstyles();
    void SetLogo(bool xp);
    void ApplyScaleNow(const Config& c);   // dimensione elementi: subito, se il tema e' attivo          // applica subito la scelta del logo (barra XP e menu Start)
    bool InstallLogonTask();               // avvio immediato all'accesso (attivita' pianificata dell'utente, senza amministratore)
    void RemoveLogonTask();
    void NativeTaskbarForNextLogon();      // fine sessione: la barra di Windows non resta nascosta finche' Nyxia non riparte
}

// ------------------------------------------------------------------ logo del pulsante start (logo.cpp)
namespace Logo {
    const wchar_t* Name();          // immagine attiva in Dati\ui: "logo_nyxia" (predefinito) o "logo_xp"
    void Use(bool xp);              // il logo XP si usa solo se e' stato preparato
    bool UsingXp();
    bool XpAvailable(const std::wstring& data);
    std::wstring StartFile(const std::wstring& data, bool xp);   // immagine per il pulsante start di RetroBar
    bool Import(const std::wstring& file, std::wstring& err, const std::wstring& onlyDir = L"");   // SVG/PNG/JPG del logo di Windows -> logo XP adattato
}

// ------------------------------------------------------------------ interfaccia Luna (gfx.cpp / luna.cpp)
void GfxInit();
void GfxShutdown();
int  XpMessageBox(HWND owner, const std::wstring& title, const std::wstring& text, int icon, int buttons, int defButton = 0);
// icon: 0 nessuna, 1 info, 2 avviso, 3 errore, 4 domanda, 5 successo ; buttons: 0 OK, 1 OK/Annulla, 2 Si/No
enum { XPMB_OK = 1, XPMB_CANCEL = 2, XPMB_YES = 6, XPMB_NO = 7 };

// ------------------------------------------------------------------ schermata "benvenuto" (welcome.cpp)
namespace Welcome {
    void Show(const std::wstring& big, const std::wstring& status, bool restoring);
    void SetStatus(const std::wstring& s);
    void Hide();
    void Suspend(bool hidden);       // nasconde temporaneamente (es. durante la conferma amministratore)
    void ShowSplash();               // annuncio Nyxia all'apertura del programma
}

// ------------------------------------------------------------------ pannello (panel.cpp)
int RunPanel(int mode);          // 0 pannello, 1 ripristino con conferma, 2 applica silenzioso, 3 ripristino silenzioso

// ------------------------------------------------------------------ agente (agent.cpp)
int RunAgent();                  // agente vero ("/agent-run")
int RunGuardian();               // "/agent": avvia l'agente e lo fa ripartire se si chiude per un errore o si blocca
void SignalAgentStop();          // l'agente si sta chiudendo apposta (ripristino, aggiornamento, fine sessione)

// ------------------------------------------------------------------ sfondo animato (wallpaper.cpp)
namespace LiveWallpaper {
    bool Start(const Config& c, bool staticBliss = false);   // staticBliss: solo Bliss classico (sopra app di terze parti)
    bool Running();
    void Stop();
    void SetPaused(bool p);
    bool Paused();
    void OnExplorerRestart();
    void OnDisplayChange();
    int  RunTest(int seconds);   // finestra di prova
}

// ------------------------------------------------------------------ barre del titolo (frames.cpp)
namespace Frames {
    void Start(const Config& c);
    void Stop();          // riporta tutte le finestre allo stato originale
    void Refresh();
    void ResetAll();      // emergenza: azzera colori/angoli DWM su tutte le finestre
}

// ------------------------------------------------------------------ menu Start XP (startmenu.cpp)
namespace StartMenu {
    void Start();
    void SetXpSearch(bool on);
    void SetScale(int percent);     // dimensione del menu Start      // ricerca in stile XP al posto di quella di Windows 11
    void Stop();
    bool Running();
}

// ------------------------------------------------------------------ ricerca XP (search.cpp) e rete senza fili XP (wifi.cpp)
namespace XpSearch {
    struct Hit { std::wstring name, path; bool app; };   // app: path = id in shell:AppsFolder
    void Open(const std::wstring& initial = L"");
    std::vector<Hit> FindApps(const std::wstring& q, size_t max);    // programmi (menu Start + Store)
    std::vector<Hit> FindFiles(const std::wstring& q, size_t max);   // file nell'indice di Windows (cartella utente)
}
namespace XpWifi { void Start(); void Stop(); }
namespace XpExplorer { int Run(const std::wstring& target); }
namespace Tiler { void Start(bool tiling); void Stop(); }   // finestre affiancate (stile Hyprland) + finestre fuori schermo   // Esplora risorse XP (una finestra per processo)

// ------------------------------------------------------------------ copia file XP (copyskin.cpp)
namespace CopySkin {
    void Start(const Config& c);
    void Stop();          // rende di nuovo visibili le finestre di copia originali
    void EmergencyRestore();
}
