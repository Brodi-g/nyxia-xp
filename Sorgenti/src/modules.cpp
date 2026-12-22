// Nyxia XP - applicazione e ripristino del tema, modulo per modulo.
//
// Regole:
//  * ogni valore toccato e' salvato prima (Backup::Set*), una sola volta;
//  * ogni valore appartiene a un solo modulo (niente doppioni che si sovrascrivono);
//  * i moduli si possono riapplicare piu' volte (idempotenti) e disattivare singolarmente;
//  * cio' che Esplora risorse riscrive all'uscita (posizioni icone, barra) viene ripristinato
//    mentre Esplora risorse e' fermo.
#include "nyx.h"
#include "i18n.h"
#include <sddl.h>
#include <aclapi.h>
#include <shobjidl.h>
#include <shellscalingapi.h>
#include <taskschd.h>
#pragma comment(lib, "taskschd.lib")
#pragma comment(lib, "oleaut32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "user32.lib")

namespace Frames { void ResetAll(); }

namespace Theme {
static const wchar_t *M_BASE = L"base", *M_WALL = L"sfondo", *M_BAR = L"barra", *M_START = L"start", *M_FRAMES = L"finestre",
                     *M_COLORS = L"colori", *M_ICONS = L"icone", *M_ICONSADM = L"icone_admin", *M_CURSORS = L"cursori",
                     *M_COPY = L"copia", *M_MENU = L"menu", *M_SOUNDS = L"suoni", *M_MSSTYLES = L"stile", *M_THUMBS = L"anteprime", *M_EXPLORER = L"esplora", *M_SCALE = L"dimensione";
static const wchar_t* K_THEMEMGR = L"Software\\Microsoft\\Windows\\CurrentVersion\\ThemeManager";
static const wchar_t* K_THEMES = L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes";
static const wchar_t* K_CLASSES_CLSID = L"Software\\Classes\\CLSID\\";

static const wchar_t* K_RUN = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const wchar_t* K_PERSONALIZE = L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";
static const wchar_t* K_COLORS = L"Control Panel\\Colors";
static const wchar_t* K_DESKTOP = L"Control Panel\\Desktop";
static const wchar_t* K_WINMETRICS = L"Control Panel\\Desktop\\WindowMetrics";
static const wchar_t* K_CURSORS = L"Control Panel\\Cursors";
static const wchar_t* K_WALLPAPERS = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Wallpapers";
static const wchar_t* K_HIDEICONS = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\HideDesktopIcons\\NewStartPanel";
static const wchar_t* K_CLSIDUSER = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\CLSID\\";
static const wchar_t* K_DESKBAGS = L"Software\\Microsoft\\Windows\\Shell\\Bags\\1\\Desktop";
static const wchar_t* K_OPSTATUS = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\OperationStatusManager";
static const wchar_t* K_CTXMENU = L"Software\\Classes\\CLSID\\{86ca1aa0-34aa-4e8b-a509-50c905bae2a2}";
static const wchar_t* K_STUCK = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StuckRects3";
static const wchar_t* K_MMSTUCK = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\MMStuckRects3";
static const wchar_t* K_ADV = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced";
static const wchar_t* K_SHELLICONS = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Shell Icons";

static const wchar_t* CLSID_PC = L"{20D04FE0-3AEA-1069-A2D8-08002B30309D}";
static const wchar_t* CLSID_BIN = L"{645FF040-5081-101B-9F08-00AA002F954E}";
static const wchar_t* CLSID_NET = L"{F02C1A0D-BE21-4350-88B0-7367FC96EF3C}";
static const wchar_t* CLSID_USER = L"{59031a47-3f72-44a7-89c5-5595fe6b30ee}";

static std::wstring InstData() { return Paths::Install + L"\\Dati"; }
static std::wstring InstComp() { return Paths::Install + L"\\Componenti"; }
static std::wstring AdminStateFile() { return Paths::State + L"\\backup_admin.dat"; }
static std::wstring ProgramDataDir() { return ExpandEnv(L"%ProgramData%\\NyxiaXP"); }

static bool AdminApplied() {
    std::string raw = ReadFileA(AdminStateFile());
    return raw.find("\nA\ticone_admin") != std::string::npos;
}

bool IsActive() { Backup::SetFilePath(Paths::State + L"\\backup.dat"); Backup::Load(); return Backup::Applied(M_BASE) || AdminApplied(); }

// ======================================================================== installazione file
bool InstallFiles(Progress& p, std::wstring& err) {
    EnsureDir(Paths::Install); EnsureDir(Paths::State);
    std::wstring src = Paths::Source;
    if (!DirExists(src + L"\\Dati")) { err = T(S_ERR_NODATA); return false; }
    if (_wcsicmp(Paths::Exe.c_str(), Paths::InstallExe().c_str())) {
        CleanOldExes();
        const std::wstring dst = Paths::InstallExe();
        bool ok = false;
        for (int i = 0; i < 20 && !ok; i++) {                         // l'agente potrebbe tenerlo aperto per un attimo
            SetFileAttributesW(dst.c_str(), FILE_ATTRIBUTE_NORMAL);
            ok = CopyFileW(Paths::Exe.c_str(), dst.c_str(), FALSE) != 0;
            if (!ok && i >= 3 && FileExists(dst)) {
                // ancora in uso da una finestra delle cartelle aperta: la copia in uso si mette da parte (si puo'
                // rinominare anche mentre gira) e al suo posto va la nuova; quella vecchia si toglie quando e' libera
                std::wstring aside = dst + L".vecchio" + std::to_wstring(GetTickCount64());
                if (MoveFileExW(dst.c_str(), aside.c_str(), MOVEFILE_REPLACE_EXISTING)) {
                    ok = CopyFileW(Paths::Exe.c_str(), dst.c_str(), FALSE) != 0;
                    if (!ok) MoveFileExW(aside.c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING);
                }
            }
            if (!ok) Sleep(250);
        }
        if (!ok) Log(L"installazione: NyxiaXP.exe non aggiornato (%u)", GetLastError());
    }
    p.status(T(S_ST_COPYFILES));
    if (_wcsicmp(src.c_str(), Paths::Install.c_str())) {
        // cartella del programma scaricato: il logo XP preparato dal pannello installato finisce anche li'
        IniSet(Paths::ConfigIni(), L"Percorsi", L"Origine", src);
        if (!CopyTree(src + L"\\Dati", InstData())) { err = T(S_ERR_COPY); return false; }
        if (DirExists(src + L"\\Componenti")) {
            p.status(T(S_ST_COPYCOMP));
            CopyTree(src + L"\\Componenti", InstComp());
        }
    }
    Paths::Data = InstData();
    return true;
}

// ======================================================================== agente
static HWND AgentWnd() { return FindWindowW(NYX_AGENT_CLASS, nullptr); }
static bool RunLogonTaskNow();
void StartAgent() {
    if (AgentWnd()) { PostMessageW(AgentWnd(), WM_NYX_RELOAD, 0, 0); return; }
    // dall'attivita' pianificata: il guardiano e' l'attivita' stessa, e i suoi controlli periodici restano silenziosi
    if (RunLogonTaskNow()) for (int i = 0; i < 100 && !AgentWnd(); i++) Sleep(100);
    if (AgentWnd()) return;
    HANDLE h = RunAsync(Paths::InstallExe(), L"/agent", false, nullptr, Paths::Install.c_str());
    if (h) CloseHandle(h);
    for (int i = 0; i < 100 && !AgentWnd(); i++) Sleep(100);
}
bool StopAgent(DWORD waitMs) {
    bool graceful = true;
    SignalAgentStop();                       // chiusura voluta: il guardiano non fa ripartire l'agente
    HWND w = AgentWnd();
    if (w) {
        DWORD pid = 0; GetWindowThreadProcessId(w, &pid);
        HANDLE h = OpenProcess(SYNCHRONIZE | PROCESS_TERMINATE, FALSE, pid);
        PostMessageW(w, WM_NYX_QUIT, 0, 0);
        if (h) {
            if (WaitForSingleObject(h, waitMs) != WAIT_OBJECT_0) { graceful = false; TerminateProcess(h, 1); WaitForSingleObject(h, 3000); }
            CloseHandle(h);
        }
    }
    // guardiano ed eventuali altre istanze dell'agente (solo loro: le finestre delle cartelle aperte restano aperte).
    // Il guardiano si chiude da solo appena l'agente non c'e' piu': gli si lascia qualche secondo.
    ULONGLONG until = GetTickCount64() + 4000;
    for (DWORD pid : FindProcesses(L"NyxiaXP.exe", Paths::Install)) {
        if (pid == GetCurrentProcessId()) continue;
        std::wstring cl = Lower(ProcessCmdLine(pid));
        if (cl.find(L"/agent") == std::wstring::npos) continue;
        bool guardian = cl.find(L"/agent-run") == std::wstring::npos;
        if (guardian) {
            HANDLE g = OpenProcess(SYNCHRONIZE | PROCESS_TERMINATE, FALSE, pid);
            if (g) {
                ULONGLONG now = GetTickCount64();
                if (WaitForSingleObject(g, now < until ? (DWORD)(until - now) : 0) != WAIT_OBJECT_0) { TerminateProcess(g, 1); WaitForSingleObject(g, 2000); }
                CloseHandle(g);
            }
        } else { KillProcess(pid); graceful = false; }
    }
    return graceful;
}
// copie del programma messe da parte mentre erano in uso (finestre delle cartelle aperte): si tolgono appena libere
void CleanOldExes() {
    WIN32_FIND_DATAW fd; HANDLE f = FindFirstFileW((Paths::Install + L"\\NyxiaXP.exe.vecchio*").c_str(), &fd);
    if (f == INVALID_HANDLE_VALUE) return;
    do { std::wstring p = Paths::Install + L"\\" + fd.cFileName; SetFileAttributesW(p.c_str(), FILE_ATTRIBUTE_NORMAL); DeleteFileW(p.c_str()); } while (FindNextFileW(f, &fd));
    FindClose(f);
}

// ======================================================================== conflitti
std::vector<std::wstring> DetectConflicts(Config& c, bool adjust) {
    std::vector<std::wstring> r;
    auto running = [](const wchar_t* exe) { return !FindProcesses(exe).empty(); };
    if (running(L"wallpaper64.exe") || running(L"wallpaper32.exe"))
        r.push_back(T(S_CF_WE));
    if (running(L"Lively.exe"))
        r.push_back(T(S_CF_LIVELY));
    bool sab = RegKeyExists(HKEY_CURRENT_USER, L"Software\\StartIsBack") || DirExists(ExpandEnv(L"%ProgramFiles%\\StartAllBack"));
    bool ep = DirExists(ExpandEnv(L"%ProgramFiles%\\ExplorerPatcher"));
    if (sab || ep) {
        r.push_back(Fmt(T(S_CF_STARTMENU), sab ? L"StartAllBack" : L"ExplorerPatcher"));
        if (adjust) c.startmenu = false;
    }
    // un Open-Shell installato dall'utente: il menu Start XP di Nyxia non si sovrappone
    for (DWORD pid : FindProcesses(L"StartMenu.exe")) {
        std::wstring pth = Lower(ProcessPath(pid));
        if (pth.find(L"open-shell") != std::wstring::npos || pth.find(L"classic shell") != std::wstring::npos) {
            r.push_back(Fmt(T(S_CF_STARTMENU), L"Open-Shell")); if (adjust) c.startmenu = false; break;
        }
    }
    if (running(L"windhawk.exe"))
        r.push_back(T(S_CF_WINDHAWK));
    if (running(L"DisplayFusion.exe"))
        r.push_back(T(S_CF_DISPLAYFUSION));
    if (running(L"TranslucentTB.exe"))
        r.push_back(T(S_CF_TRANSLUCENT));
    return r;
}

// ======================================================================== avvio all'accesso
// Windows esegue la chiave Run in coda, un programma alla volta, aspettando fino a 30 secondi ciascuno: con molti
// programmi di avvio Nyxia partiva diversi minuti dopo l'accesso (visto: 7+ minuti) e intanto non c'era nessuna barra.
// Un'attivita' pianificata "all'accesso" del solo utente corrente parte subito e non richiede l'amministratore.
// La chiave Run resta come riserva: un solo agente alla volta, il secondo si chiude da solo.
static std::wstring UserSid() {
    HANDLE tok = nullptr; std::wstring out;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) return out;
    DWORD n = 0; GetTokenInformation(tok, TokenUser, nullptr, 0, &n);
    std::vector<BYTE> buf(n ? n : 1);
    if (n && GetTokenInformation(tok, TokenUser, buf.data(), n, &n)) {
        LPWSTR s = nullptr;
        if (ConvertSidToStringSidW(((TOKEN_USER*)buf.data())->User.Sid, &s)) { out = s; LocalFree(s); }
    }
    CloseHandle(tok);
    return out;
}
static std::wstring LogonTaskName(const std::wstring& sid) { return L"Nyxia XP - avvio (" + sid + L")"; }
static std::wstring XmlEsc(const std::wstring& s) {
    std::wstring o;
    for (wchar_t c : s) switch (c) { case L'&': o += L"&amp;"; break; case L'<': o += L"&lt;"; break; case L'>': o += L"&gt;"; break; case L'"': o += L"&quot;"; break; default: o += c; }
    return o;
}
// esegue f con la cartella principale dell'Utilita' di pianificazione
static bool WithTaskRoot(const std::function<bool(ITaskFolder*)>& f) {
    HRESULT ci = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    bool ok = false;
    ITaskService* svc = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_TaskScheduler, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&svc)))) {
        VARIANT e; VariantInit(&e);
        if (SUCCEEDED(svc->Connect(e, e, e, e))) {
            ITaskFolder* root = nullptr; BSTR r = SysAllocString(L"\\");
            if (SUCCEEDED(svc->GetFolder(r, &root)) && root) { ok = f(root); root->Release(); }
            SysFreeString(r);
        }
        svc->Release();
    }
    if (SUCCEEDED(ci)) CoUninitialize();
    return ok;
}
// Attivita': all'accesso, a ogni sblocco del PC e ogni 5 minuti. Finche' il guardiano (l'attivita' stessa) e' in
// esecuzione, gli avvii successivi vengono ignorati (IgnoreNew): servono solo se il guardiano non c'e' piu'.
static std::wstring LogonTaskXml(const std::wstring& sid, bool full) {
    std::wstring u = XmlEsc(sid);
    std::wstring trig = full
        ? L"<LogonTrigger><Repetition><Interval>PT5M</Interval><StopAtDurationEnd>false</StopAtDurationEnd></Repetition><Enabled>true</Enabled><UserId>" + u + L"</UserId></LogonTrigger>"
          L"<SessionStateChangeTrigger><Enabled>true</Enabled><StateChange>SessionUnlock</StateChange><UserId>" + u + L"</UserId></SessionStateChangeTrigger>"
        : L"<LogonTrigger><Enabled>true</Enabled><UserId>" + u + L"</UserId></LogonTrigger>";
    return
        L"<?xml version=\"1.0\" encoding=\"UTF-16\"?>"
        L"<Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">"
        L"<RegistrationInfo><Author>Nyxia XP</Author><Description>Nyxia XP: barra e menu Start XP subito all'accesso e sempre attivi / XP taskbar and Start menu right at sign-in, always running</Description></RegistrationInfo>"
        L"<Triggers>" + trig + L"</Triggers>"
        L"<Principals><Principal id=\"Author\"><UserId>" + u + L"</UserId><LogonType>InteractiveToken</LogonType><RunLevel>LeastPrivilege</RunLevel></Principal></Principals>"
        L"<Settings><MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy><DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>"
        L"<StopIfGoingOnBatteries>false</StopIfGoingOnBatteries><AllowHardTerminate>true</AllowHardTerminate><StartWhenAvailable>false</StartWhenAvailable>"
        L"<RunOnlyIfNetworkAvailable>false</RunOnlyIfNetworkAvailable><IdleSettings><StopOnIdleEnd>false</StopOnIdleEnd><RestartOnIdle>false</RestartOnIdle></IdleSettings>"
        L"<AllowStartOnDemand>true</AllowStartOnDemand><Enabled>true</Enabled><Hidden>false</Hidden><RunOnlyIfIdle>false</RunOnlyIfIdle>"
        L"<ExecutionTimeLimit>PT0S</ExecutionTimeLimit><Priority>4</Priority></Settings>"
        L"<Actions Context=\"Author\"><Exec><Command>\"" + XmlEsc(Paths::InstallExe()) + L"\"</Command><Arguments>/agent</Arguments>"
        L"<WorkingDirectory>" + XmlEsc(Paths::Install) + L"</WorkingDirectory></Exec></Actions></Task>";
}
bool InstallLogonTask() {
    std::wstring sid = UserSid();
    if (sid.empty()) { Log(L"avvio all'accesso: utente non identificato, resta solo la chiave Run"); return false; }
    HRESULT hr = E_FAIL; bool full = true;
    for (int pass = 0; pass < 2 && FAILED(hr); pass++) {
        full = pass == 0;                    // riserva: solo "all'accesso", se questa versione di Windows rifiuta il resto
        std::wstring xml = LogonTaskXml(sid, full);
        WithTaskRoot([&](ITaskFolder* root) {
            BSTR name = SysAllocString(LogonTaskName(sid).c_str()), x = SysAllocString(xml.c_str());
            VARIANT e; VariantInit(&e);
            IRegisteredTask* t = nullptr;
            hr = root->RegisterTask(name, x, TASK_CREATE_OR_UPDATE, e, e, TASK_LOGON_INTERACTIVE_TOKEN, e, &t);
            if (t) t->Release();
            SysFreeString(name); SysFreeString(x);
            return SUCCEEDED(hr);
        });
    }
    Log(L"avvio all'accesso: attivita' pianificata %s (0x%08X)", SUCCEEDED(hr) ? (full ? L"pronta (accesso, sblocco, controllo ogni 5 minuti)" : L"pronta (solo all'accesso)") : L"non creata, resta la chiave Run", (unsigned)hr);
    return SUCCEEDED(hr);
}
// avvia subito l'attivita' (come all'accesso): il guardiano diventa l'attivita' in esecuzione
static bool RunLogonTaskNow() {
    std::wstring sid = UserSid(); if (sid.empty()) return false;
    return WithTaskRoot([&](ITaskFolder* root) {
        BSTR name = SysAllocString(LogonTaskName(sid).c_str());
        IRegisteredTask* t = nullptr; bool ok = false;
        if (SUCCEEDED(root->GetTask(name, &t)) && t) {
            VARIANT e; VariantInit(&e); IRunningTask* rt = nullptr;
            ok = SUCCEEDED(t->Run(e, &rt));
            if (rt) rt->Release();
            t->Release();
        }
        SysFreeString(name);
        return ok;
    });
}
void RemoveLogonTask() {
    std::wstring sid = UserSid(); if (sid.empty()) return;
    WithTaskRoot([&](ITaskFolder* root) {
        BSTR name = SysAllocString(LogonTaskName(sid).c_str());
        HRESULT hr = root->DeleteTask(name, 0);
        SysFreeString(name);
        if (SUCCEEDED(hr)) Log(L"avvio all'accesso: attivita' pianificata rimossa");
        return SUCCEEDED(hr);
    });
}

// ======================================================================== BASE
static std::wstring StartMenuDir() { return KnownFolder(FOLDERID_Programs) + L"\\Nyxia XP"; }
static void ApplyBase(const Config& c) {
    Backup::SetString(M_BASE, HKEY_CURRENT_USER, K_RUN, L"NyxiaXP", L"\"" + Paths::InstallExe() + L"\" /agent");
    InstallLogonTask();
    std::wstring dir = StartMenuDir();
    Backup::SaveDirExists(M_BASE, dir);
    EnsureDir(dir);
    CreateShortcut(dir + L"\\" + T(S_LNK_PANEL) + L".lnk", Paths::InstallExe(), L"", T(S_LNK_PANEL_D), InstData() + L"\\icone\\nyxia.ico");
    CreateShortcut(dir + L"\\" + T(S_LNK_RESTORE) + L".lnk", Paths::InstallExe(), L"/restore", T(S_LNK_RESTORE_D), InstData() + L"\\icone\\ripristina.ico");
    c.Save(Paths::ConfigIni());
    Backup::SetApplied(M_BASE, true);
}

// ======================================================================== SFONDO
static IDesktopWallpaper* Dw() {
    IDesktopWallpaper* d = nullptr;
    CoCreateInstance(__uuidof(DesktopWallpaper), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&d));
    return d;
}
static std::wstring WePath() {
    for (const wchar_t* n : { L"wallpaper64.exe", L"wallpaper32.exe" }) {
        auto v = FindProcesses(n);
        if (!v.empty()) return ProcessPath(v[0]);
    }
    return L"";
}
void WallpaperEngineControl(const wchar_t* cmd) {
    std::wstring p = WePath();
    if (p.empty()) return;
    RunWait(p, std::wstring(L"-control ") + cmd, 8000, true);
}
static void ApplyWallpaper(const Config& c) {
    if (!Backup::Applied(M_WALL)) {
        if (IDesktopWallpaper* d = Dw()) {
            UINT n = 0; d->GetMonitorDevicePathCount(&n);
            Backup::SetMisc(M_WALL, L"monitor_count", std::to_wstring(n));
            for (UINT i = 0; i < n; i++) {
                LPWSTR id = nullptr, wp = nullptr;
                if (SUCCEEDED(d->GetMonitorDevicePathAt(i, &id)) && id) {
                    d->GetWallpaper(id, &wp);
                    Backup::SetMisc(M_WALL, Fmt(L"monitor%u_id", i), id);
                    Backup::SetMisc(M_WALL, Fmt(L"monitor%u_sfondo", i), wp ? wp : L"");
                }
                CoTaskMemFree(id); CoTaskMemFree(wp);
            }
            DESKTOP_WALLPAPER_POSITION pos = DWPOS_FILL; d->GetPosition(&pos);
            Backup::SetMisc(M_WALL, L"posizione", std::to_wstring((int)pos));
            d->Release();
        }
        Backup::SaveTree(M_WALL, HKEY_CURRENT_USER, K_WALLPAPERS);
        for (const wchar_t* v : { L"Wallpaper", L"WallpaperStyle", L"TileWallpaper", L"WallpaperOriginX", L"WallpaperOriginY", L"TranscodedImageCache", L"TranscodedImageCount" })
            Backup::SaveValue(M_WALL, HKEY_CURRENT_USER, K_DESKTOP, v);
        for (int i = 0; i < 8; i++) Backup::SaveValue(M_WALL, HKEY_CURRENT_USER, K_DESKTOP, Fmt(L"TranscodedImageCache_%03d", i));
        std::wstring themes = KnownFolder(FOLDERID_RoamingAppData) + L"\\Microsoft\\Windows\\Themes\\";
        Backup::SaveFile(M_WALL, themes + L"TranscodedWallpaper");
        for (int i = 0; i < 8; i++) Backup::SaveFile(M_WALL, themes + Fmt(L"Transcoded_%03d", i));
        std::wstring we = WePath();
        if (!we.empty()) { Backup::SetMisc(M_WALL, L"wallpaper_engine", we); }
        Backup::SetApplied(M_WALL, true);
    }
    std::wstring img = InstData() + (c.wallpaper == 1 ? L"\\sfondi\\bliss_nuvole.jpg" : L"\\sfondi\\bliss.jpg");
    if (IDesktopWallpaper* d = Dw()) {
        d->Enable(TRUE);
        d->SetPosition(DWPOS_FILL);
        HRESULT hr = d->SetWallpaper(nullptr, img.c_str());
        if (FAILED(hr)) Log(L"SetWallpaper fallito %08X", hr);
        d->Release();
    }
    WallpaperEngineControl(L"stop");
}
static void RestoreWallpaperRegistry() { Backup::RestoreModule(M_WALL); }
static void RestoreWallpaperLive() {
    if (IDesktopWallpaper* d = Dw()) {
        int pos = _wtoi(Backup::GetMisc(M_WALL, L"posizione", L"4").c_str());
        d->SetPosition((DESKTOP_WALLPAPER_POSITION)pos);
        int n = _wtoi(Backup::GetMisc(M_WALL, L"monitor_count", L"0").c_str());
        std::wstring themes = KnownFolder(FOLDERID_RoamingAppData) + L"\\Microsoft\\Windows\\Themes\\";
        for (int i = 0; i < n; i++) {
            std::wstring id = Backup::GetMisc(M_WALL, Fmt(L"monitor%d_id", i));
            std::wstring wp = Backup::GetMisc(M_WALL, Fmt(L"monitor%d_sfondo", i));
            if (id.empty()) continue;
            if (!wp.empty() && !FileExists(wp)) {
                // il file originale non esiste piu': usa la copia transcodificata salvata da Windows
                std::wstring tw = themes + L"TranscodedWallpaper", keep = themes + L"NyxiaXP_sfondo_originale.jpg";
                if (FileExists(tw) && CopyFileW(tw.c_str(), keep.c_str(), FALSE)) wp = keep;
            }
            HRESULT hr = d->SetWallpaper(id.c_str(), wp.c_str());
            if (FAILED(hr)) Log(L"ripristino sfondo monitor %d: %08X", i, hr);
        }
        d->Release();
    }
    std::wstring we = Backup::GetMisc(M_WALL, L"wallpaper_engine");
    if (!we.empty()) {
        if (!WePath().empty()) WallpaperEngineControl(L"play");
        else if (FileExists(we)) { HANDLE h = RunAsync(we, L"", false, nullptr, DirName(we).c_str()); if (h) CloseHandle(h); }
    }
}

// ======================================================================== COLORI
static const wchar_t* COLOR_NAMES[31] = { L"Scrollbar", L"Background", L"ActiveTitle", L"InactiveTitle", L"Menu", L"Window", L"WindowFrame", L"MenuText", L"WindowText", L"TitleText",
    L"ActiveBorder", L"InactiveBorder", L"AppWorkspace", L"Hilight", L"HilightText", L"ButtonFace", L"ButtonShadow", L"GrayText", L"ButtonText", L"InactiveTitleText",
    L"ButtonHilight", L"ButtonDkShadow", L"ButtonLight", L"InfoText", L"InfoWindow", L"ButtonAlternateFace", L"HotTrackingColor", L"GradientActiveTitle", L"GradientInactiveTitle", L"MenuHilight", L"MenuBar" };
static const COLORREF XP_COLORS[31] = { RGB(212,208,200), RGB(0,78,152), RGB(0,84,227), RGB(122,150,223), RGB(255,255,255), RGB(255,255,255), RGB(0,0,0), RGB(0,0,0), RGB(0,0,0), RGB(255,255,255),
    RGB(212,208,200), RGB(212,208,200), RGB(128,128,128), RGB(49,106,197), RGB(255,255,255), RGB(236,233,216), RGB(172,168,153), RGB(172,168,153), RGB(0,0,0), RGB(216,228,248),
    RGB(255,255,255), RGB(113,111,100), RGB(241,239,226), RGB(0,0,0), RGB(255,255,225), RGB(181,181,181), RGB(0,0,128), RGB(61,149,255), RGB(157,185,235), RGB(49,106,197), RGB(236,233,216) };

static void ApplyColors() {
    if (!Backup::HasMisc(M_COLORS, L"syscolors")) {
        COLORREF cur[31]; for (int i = 0; i < 31; i++) cur[i] = GetSysColor(i);
        Backup::SetMisc(M_COLORS, L"syscolors", Hex((BYTE*)cur, sizeof cur));
    }
    for (int i = 0; i < 31; i++)
        Backup::SetString(M_COLORS, HKEY_CURRENT_USER, K_COLORS, COLOR_NAMES[i], Fmt(L"%d %d %d", GetRValue(XP_COLORS[i]), GetGValue(XP_COLORS[i]), GetBValue(XP_COLORS[i])));
    Backup::SetDword(M_COLORS, HKEY_CURRENT_USER, K_PERSONALIZE, L"AppsUseLightTheme", 1);
    Backup::SetDword(M_COLORS, HKEY_CURRENT_USER, K_PERSONALIZE, L"SystemUsesLightTheme", 1);
    Backup::SetDword(M_COLORS, HKEY_CURRENT_USER, K_PERSONALIZE, L"EnableTransparency", 0);
    // colore principale (accento) blu Luna: Cerca, Notifiche, Impostazioni e i riquadri di Windows 11 diventano blu XP
    // invece del colore personale (es. viola). Il colore originale viene salvato e rimesso al ripristino.
    {
        static const BYTE pal[32] = {                           // R,G,B,A dal piu' chiaro al piu' scuro
            0xB7, 0xD3, 0xFF, 0xFF,  0x8D, 0xB6, 0xFF, 0xFF,  0x5A, 0x92, 0xF5, 0xFF,  0x00, 0x54, 0xE3, 0xFF,
            0x00, 0x46, 0xC0, 0xFF,  0x00, 0x37, 0x9A, 0xFF,  0x00, 0x2A, 0x78, 0xFF,  0x88, 0x17, 0x98, 0x00 };
        const wchar_t* K_ACCENT = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Accent";
        const wchar_t* K_DWM = L"Software\\Microsoft\\Windows\\DWM";
        Backup::SetBinary(M_COLORS, HKEY_CURRENT_USER, K_ACCENT, L"AccentPalette", pal, sizeof pal);
        Backup::SetDword(M_COLORS, HKEY_CURRENT_USER, K_ACCENT, L"AccentColorMenu", 0xFFE35400);   // ABGR di #0054E3
        Backup::SetDword(M_COLORS, HKEY_CURRENT_USER, K_ACCENT, L"StartColorMenu", 0xFFC04600);    // ABGR di #0046C0
        Backup::SetDword(M_COLORS, HKEY_CURRENT_USER, K_DWM, L"AccentColor", 0xFFE35400);
        Backup::SetDword(M_COLORS, HKEY_CURRENT_USER, K_DWM, L"ColorizationColor", 0xC40054E3);     // ARGB
        Backup::SetDword(M_COLORS, HKEY_CURRENT_USER, K_DWM, L"ColorizationAfterglow", 0xC40054E3);
        Backup::SetDword(M_COLORS, HKEY_CURRENT_USER, K_PERSONALIZE, L"ColorPrevalence", 1);
        Backup::SetDword(M_COLORS, HKEY_CURRENT_USER, K_DWM, L"ColorPrevalence", 0);              // finestre normali: il blu non colora le barre del titolo
    }
    Backup::SetApplied(M_COLORS, true);
    INT idx[31]; for (int i = 0; i < 31; i++) idx[i] = i;
    SetSysColors(31, idx, XP_COLORS);
    BroadcastSettingChange(L"ImmersiveColorSet");
}
static void RestoreColors() {
    Backup::RestoreModule(M_COLORS);
    auto b = Unhex(Backup::GetMisc(M_COLORS, L"syscolors"));
    if (b.size() == 31 * sizeof(COLORREF)) { INT idx[31]; for (int i = 0; i < 31; i++) idx[i] = i; SetSysColors(31, idx, (COLORREF*)b.data()); }
    BroadcastSettingChange(L"ImmersiveColorSet");
}

// ======================================================================== FINESTRE (caratteri)
static void SetFace(LOGFONTW& lf, const wchar_t* face, int pt, int weight, UINT dpi) {
    wcscpy_s(lf.lfFaceName, face); lf.lfHeight = -MulDiv(pt, dpi, 72); lf.lfWeight = weight; lf.lfWidth = 0;
    lf.lfItalic = 0; lf.lfCharSet = DEFAULT_CHARSET; lf.lfQuality = CLEARTYPE_QUALITY;
}
static void ApplyFrames() {
    NONCLIENTMETRICSW ncm{ sizeof ncm };
    LOGFONTW icon{};
    if (!Backup::HasMisc(M_FRAMES, L"ncm")) {
        SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof ncm, &ncm, 0);
        SystemParametersInfoW(SPI_GETICONTITLELOGFONT, sizeof icon, &icon, 0);
        Backup::SaveTree(M_FRAMES, HKEY_CURRENT_USER, K_WINMETRICS);
        Backup::SetMisc(M_FRAMES, L"ncm", Hex((BYTE*)&ncm, sizeof ncm));
        Backup::SetMisc(M_FRAMES, L"iconfont", Hex((BYTE*)&icon, sizeof icon));
    }
    auto b = Unhex(Backup::GetMisc(M_FRAMES, L"ncm")); if (b.size() == sizeof ncm) memcpy(&ncm, b.data(), sizeof ncm);
    auto bi = Unhex(Backup::GetMisc(M_FRAMES, L"iconfont")); if (bi.size() == sizeof icon) memcpy(&icon, bi.data(), sizeof icon);
    UINT dpi = GetDpiForSystem();
    SetFace(ncm.lfCaptionFont, L"Trebuchet MS", 10, FW_BOLD, dpi);
    SetFace(ncm.lfSmCaptionFont, L"Tahoma", 8, FW_BOLD, dpi);
    SetFace(ncm.lfMenuFont, L"Tahoma", 8, FW_NORMAL, dpi);
    SetFace(ncm.lfStatusFont, L"Tahoma", 8, FW_NORMAL, dpi);
    SetFace(ncm.lfMessageFont, L"Tahoma", 8, FW_NORMAL, dpi);
    SetFace(icon, L"Tahoma", 8, FW_NORMAL, dpi);
    SystemParametersInfoW(SPI_SETNONCLIENTMETRICS, sizeof ncm, &ncm, SPIF_UPDATEINIFILE);
    SystemParametersInfoW(SPI_SETICONTITLELOGFONT, sizeof icon, &icon, SPIF_UPDATEINIFILE);
    BroadcastSettingChange(L"WindowMetrics");
    Backup::SetApplied(M_FRAMES, true);
}
static void RestoreFrames() {
    NONCLIENTMETRICSW ncm{ sizeof ncm }; LOGFONTW icon{};
    auto b = Unhex(Backup::GetMisc(M_FRAMES, L"ncm"));
    auto bi = Unhex(Backup::GetMisc(M_FRAMES, L"iconfont"));
    if (b.size() == sizeof ncm) { memcpy(&ncm, b.data(), sizeof ncm); SystemParametersInfoW(SPI_SETNONCLIENTMETRICS, sizeof ncm, &ncm, SPIF_UPDATEINIFILE); }
    if (bi.size() == sizeof icon) { memcpy(&icon, bi.data(), sizeof icon); SystemParametersInfoW(SPI_SETICONTITLELOGFONT, sizeof icon, &icon, SPIF_UPDATEINIFILE); }
    Backup::RestoreModule(M_FRAMES);            // valori di registro esattamente come prima
    BroadcastSettingChange(L"WindowMetrics");
}

// ======================================================================== ICONE (utente)
static void ApplyIcons() {
    std::wstring ic = InstData() + L"\\icone\\";
    for (const wchar_t* id : { CLSID_PC, CLSID_BIN, CLSID_NET, CLSID_USER }) {
        Backup::SetDword(M_ICONS, HKEY_CURRENT_USER, K_HIDEICONS, id, 0);
        Backup::SaveTree(M_ICONS, HKEY_CURRENT_USER, std::wstring(K_CLSIDUSER) + id);
    }
    Backup::SaveTree(M_ICONS, HKEY_CURRENT_USER, K_DESKBAGS);
    auto set = [&](const wchar_t* id, const wchar_t* name, const std::wstring& val) {
        HKEY k; std::wstring sub = std::wstring(K_CLSIDUSER) + id + L"\\DefaultIcon";
        if (RegCreateKeyExW(HKEY_CURRENT_USER, sub.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &k, nullptr) == ERROR_SUCCESS) {
            RegSetValueExW(k, name, 0, REG_SZ, (const BYTE*)val.c_str(), (DWORD)((val.size() + 1) * 2)); RegCloseKey(k);
        }
    };
    set(CLSID_PC, nullptr, ic + L"computer.ico,0");
    set(CLSID_NET, nullptr, ic + L"rete.ico,0");
    set(CLSID_USER, nullptr, ic + L"documenti.ico,0");
    set(CLSID_BIN, L"empty", ic + L"cestino_vuoto.ico,0");
    set(CLSID_BIN, L"full", ic + L"cestino_pieno.ico,0");
    // icona corrente del cestino in base allo stato
    SHQUERYRBINFO qi{ sizeof qi }; SHQueryRecycleBinW(nullptr, &qi);
    set(CLSID_BIN, nullptr, ic + (qi.i64NumItems ? L"cestino_pieno.ico,0" : L"cestino_vuoto.ico,0"));
    // nomi XP
    auto name = [&](const wchar_t* id, const wchar_t* n) {
        HKEY k; std::wstring sub = std::wstring(K_CLSIDUSER) + id;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, sub.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &k, nullptr) == ERROR_SUCCESS) {
            RegSetValueExW(k, nullptr, 0, REG_SZ, (const BYTE*)n, (DWORD)((wcslen(n) + 1) * 2)); RegCloseKey(k);
        }
    };
    name(CLSID_PC, T(S_DESK_PC));
    name(CLSID_NET, T(S_DESK_NET));
    // cartelle note (Documenti, Immagini, Musica, Video, Download, Desktop, Pannello di controllo, Home...)
    struct KF { const wchar_t* clsid; const wchar_t* ico; } kf[] = {
        { L"{d3162b92-9365-467a-956b-92703aca08af}", L"documenti" }, { L"{A8CDFF1C-4878-43be-B5FD-F8091C1C60D0}", L"documenti" },
        { L"{24ad3ad4-a569-4530-98e1-ab02f9417aa8}", L"immagini" }, { L"{3ADD1653-EB32-4cb0-BBD7-DFA0ABB5ACCA}", L"immagini" },
        { L"{3dfdf296-dbec-4fb4-81d1-6a3438bcf4de}", L"musica" }, { L"{1CF1260C-4DD0-4ebb-811F-33C572699FDE}", L"musica" },
        { L"{f86fa3ab-70d2-4fc7-9c99-fcbf05467f3a}", L"video" }, { L"{A0953C92-50DC-43bf-BE83-3742FED03C9C}", L"video" },
        { L"{088e3905-0323-4b02-9826-5d99428e115f}", L"download" }, { L"{374DE290-123F-4565-9164-39C4925E467B}", L"download" },
        { L"{B4BFCC3A-DB2C-424C-B029-7FE99A87C641}", L"desktop" },
        { L"{5399E694-6CE5-4D6C-8FCE-1D8870FDCBA0}", L"pannello" }, { L"{21EC2020-3AEA-1069-A2DD-08002B30309D}", L"pannello" },
        { L"{26EE0668-A00A-44D7-9371-BEB064C98683}", L"pannello" },
        { L"{f874310e-b6b7-47dc-bc84-b9e6b38f5903}", L"cartella_aperta" },
        { L"{2227A280-3AEA-1069-A2DE-08002B30309D}", L"stampanti" },
    };
    for (auto& k : kf) {
        std::wstring sub = std::wstring(K_CLASSES_CLSID) + k.clsid;
        Backup::SaveTree(M_ICONS, HKEY_CURRENT_USER, sub);
        HKEY h;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, (sub + L"\\DefaultIcon").c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &h, nullptr) == ERROR_SUCCESS) {
            std::wstring v = ic + k.ico + L".ico,0";
            RegSetValueExW(h, nullptr, 0, REG_SZ, (const BYTE*)v.c_str(), (DWORD)((v.size() + 1) * 2)); RegCloseKey(h);
        }
    }
    // tipi di file comuni con l'icona XP (solo per questo utente, l'associazione dei programmi non cambia)
    // Per ogni estensione si usa il "tipo" (ProgID) che Windows usa davvero su questo PC: quello predefinito
    // e quello scelto dall'utente (es. 7-Zip, WinRAR, Blocco note). L'intera chiave viene salvata prima.
    struct FT { const wchar_t* ext; const wchar_t* ico; } ft[] = {
        { L".zip", L"file_zip" }, { L".7z", L"file_zip" }, { L".rar", L"file_zip" }, { L".tar", L"file_zip" }, { L".gz", L"file_zip" },
        { L".tgz", L"file_zip" }, { L".bz2", L"file_zip" }, { L".xz", L"file_zip" }, { L".cab", L"file_cab" },
        { L".txt", L"file_testo" }, { L".ini", L"file_testo" }, { L".log", L"file_testo" }, { L".bat", L"file_bat" }, { L".cmd", L"file_bat" },
        { L".reg", L"file_reg" }, { L".inf", L"file_inf" }, { L".dll", L"file_dll" }, { L".htm", L"file_html" }, { L".html", L"file_html" },
    };
    std::set<std::wstring> done;
    auto setIcon = [&](const std::wstring& progId, const wchar_t* ico) {
        if (progId.empty() || progId.size() > 200 || progId.find(L'\\') != std::wstring::npos || !done.insert(Lower(progId)).second) return;
        if (!_wcsnicmp(progId.c_str(), L"AppX", 4)) return;              // app dello Store: registrazione di sistema, non si tocca
        std::wstring sub = L"Software\\Classes\\" + progId;
        Backup::SaveTree(M_ICONS, HKEY_CURRENT_USER, sub);
        HKEY h;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, (sub + L"\\DefaultIcon").c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &h, nullptr) == ERROR_SUCCESS) {
            std::wstring v = ic + ico + L".ico,0";
            RegSetValueExW(h, nullptr, 0, REG_EXPAND_SZ, (const BYTE*)v.c_str(), (DWORD)((v.size() + 1) * 2)); RegCloseKey(h);
        }
    };
    for (auto& f : ft) {
        std::wstring pid;
        if (RegGetString(HKEY_CLASSES_ROOT, f.ext, L"", pid)) setIcon(pid, f.ico);
        std::wstring uc;
        if (RegGetString(HKEY_CURRENT_USER, std::wstring(L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\FileExts\\") + f.ext + L"\\UserChoice", L"ProgId", uc)) setIcon(uc, f.ico);
    }
    setIcon(L"Unknown", L"file_generico");
    // zip/7z/rar in Windows 11 sono "cartelle" con un proprio CLSID: l'icona viene presa da li'
    for (const wchar_t* pid : { L"CompressedFolder", L"ArchiveFolder" }) {
        std::wstring clsid;
        if (!RegGetString(HKEY_CLASSES_ROOT, std::wstring(pid) + L"\\CLSID", L"", clsid) || clsid.size() != 38 || clsid[0] != L'{') continue;
        std::wstring sub = std::wstring(K_CLASSES_CLSID) + clsid;
        Backup::SaveTree(M_ICONS, HKEY_CURRENT_USER, sub);
        HKEY h;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, (sub + L"\\DefaultIcon").c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &h, nullptr) == ERROR_SUCCESS) {
            std::wstring v = ic + L"file_zip.ico,0";
            RegSetValueExW(h, nullptr, 0, REG_EXPAND_SZ, (const BYTE*)v.c_str(), (DWORD)((v.size() + 1) * 2)); RegCloseKey(h);
        }
    }
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    Backup::SetApplied(M_ICONS, true);
}

// ---------------------------------------------------------------- posizioni esatte delle icone del desktop
#include <exdisp.h>
static bool DesktopView(IFolderView** fv, IShellFolder** sf) {
    *fv = nullptr; *sf = nullptr;
    IShellWindows* sw = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellWindows, nullptr, CLSCTX_LOCAL_SERVER, IID_PPV_ARGS(&sw)))) return false;
    VARIANT loc; VariantInit(&loc); loc.vt = VT_I4; loc.lVal = CSIDL_DESKTOP;
    VARIANT empty; VariantInit(&empty);
    long hwnd = 0; IDispatch* disp = nullptr;
    bool ok = false;
    if (SUCCEEDED(sw->FindWindowSW(&loc, &empty, SWC_DESKTOP, &hwnd, SWFO_NEEDDISPATCH, &disp)) && disp) {
        IServiceProvider* sp = nullptr; IShellBrowser* sb = nullptr; IShellView* sv = nullptr;
        if (SUCCEEDED(disp->QueryInterface(IID_PPV_ARGS(&sp))) && SUCCEEDED(sp->QueryService(SID_STopLevelBrowser, IID_PPV_ARGS(&sb))) &&
            SUCCEEDED(sb->QueryActiveShellView(&sv)) && SUCCEEDED(sv->QueryInterface(IID_PPV_ARGS(fv))) && SUCCEEDED((*fv)->GetFolder(IID_PPV_ARGS(sf))))
            ok = true;
        if (sv) sv->Release(); if (sb) sb->Release(); if (sp) sp->Release(); disp->Release();
    }
    sw->Release();
    return ok;
}
static void SaveDesktopPositions() {
    if (Backup::HasMisc(M_ICONS, L"posizioni")) return;
    IFolderView* fv; IShellFolder* sf;
    if (!DesktopView(&fv, &sf)) { Log(L"posizioni icone: desktop non disponibile"); return; }
    std::wstring all; IEnumIDList* en = nullptr; int n = 0;
    if (SUCCEEDED(fv->Items(SVGIO_ALLVIEW, IID_PPV_ARGS(&en))) && en) {
        PITEMID_CHILD pidl; ULONG got;
        while (en->Next(1, &pidl, &got) == S_OK) {
            POINT pt; STRRET sr; wchar_t* name = nullptr;
            if (SUCCEEDED(fv->GetItemPosition(pidl, &pt)) && SUCCEEDED(sf->GetDisplayNameOf(pidl, SHGDN_INFOLDER | SHGDN_FORPARSING, &sr)) && SUCCEEDED(StrRetToStrW(&sr, pidl, &name))) {
                all += std::wstring(name) + L"|" + std::to_wstring(pt.x) + L"|" + std::to_wstring(pt.y) + L"\x1f"; n++;
                CoTaskMemFree(name);
            }
            CoTaskMemFree(pidl);
        }
        en->Release();
    }
    sf->Release(); fv->Release();
    Backup::SetMisc(M_ICONS, L"posizioni", all);
    Log(L"posizioni icone salvate: %d", n);
}
static void RestoreDesktopPositions() {
    std::wstring all = Backup::GetMisc(M_ICONS, L"posizioni");
    if (all.empty()) return;
    IFolderView* fv = nullptr; IShellFolder* sf = nullptr;
    for (int i = 0; i < 30 && !DesktopView(&fv, &sf); i++) Sleep(300);
    if (!fv) return;
    int n = 0; size_t a = 0;
    while (a < all.size()) {
        size_t b = all.find(L'\x1f', a); if (b == std::wstring::npos) break;
        std::wstring e = all.substr(a, b - a); a = b + 1;
        size_t p1 = e.rfind(L'|'), p0 = e.rfind(L'|', p1 - 1);
        if (p0 == std::wstring::npos) continue;
        std::wstring name = e.substr(0, p0); POINT pt{ _wtoi(e.substr(p0 + 1, p1 - p0 - 1).c_str()), _wtoi(e.substr(p1 + 1).c_str()) };
        PIDLIST_RELATIVE pidl = nullptr;
        if (SUCCEEDED(sf->ParseDisplayName(nullptr, nullptr, (LPWSTR)name.c_str(), nullptr, &pidl, nullptr)) && pidl) {
            PCUITEMID_CHILD c = (PCUITEMID_CHILD)pidl;
            if (SUCCEEDED(fv->SelectAndPositionItems(1, &c, &pt, SVSI_POSITIONITEM))) n++;
            CoTaskMemFree(pidl);
        }
    }
    sf->Release(); fv->Release();
    Log(L"posizioni icone ripristinate: %d", n);
}

// ======================================================================== ICONE (cartelle/unita' - amministratore)
// cartella in ProgramData creata in modo sicuro: niente collegamenti/junction preesistenti,
// permessi espliciti (SYSTEM e Administrators: controllo completo; Users: sola lettura)
static bool IsReparse(const std::wstring& p) { DWORD a = GetFileAttributesW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_REPARSE_POINT); }
static bool SecureDir(const std::wstring& p) {
    if (IsReparse(p)) { Log(L"admin: %s era un collegamento, rimosso", p.c_str()); RemoveDirectoryW(p.c_str()); }
    SECURITY_ATTRIBUTES sa{ sizeof sa }; PSECURITY_DESCRIPTOR sd = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)(A;OICI;0x1200a9;;;BU)", SDDL_REVISION_1, &sd, nullptr)) return false;
    sa.lpSecurityDescriptor = sd;
    if (!CreateDirectoryW(p.c_str(), &sa) && GetLastError() != ERROR_ALREADY_EXISTS) { LocalFree(sd); return false; }
    // se esisteva gia', imposta comunque i permessi corretti
    SetFileSecurityW(p.c_str(), DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION, sd);
    LocalFree(sd);
    return DirExists(p) && !IsReparse(p);
}
static bool EndsWithI(const std::wstring& s, const std::wstring& suf) { return s.size() >= suf.size() && !_wcsicmp(s.c_str() + s.size() - suf.size(), suf.c_str()); }
int AdminMain(const std::wstring& op, const std::wstring& stateFile, const std::wstring& dataDir) {
    // accetta solo le due operazioni previste e solo i percorsi del programma
    if (op != L"apply-icons" && op != L"restore-icons") return 2;
    if (!EndsWithI(stateFile, L"\\NyxiaXP\\stato\\backup_admin.dat") || !EndsWithI(dataDir, L"\\NyxiaXP\\Dati")) return 3;
    if (IsReparse(DirName(stateFile)) || IsReparse(dataDir)) return 4;
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    Backup::SetFilePath(stateFile);
    Backup::Load();
    std::wstring pd = ProgramDataDir();
    if (op == L"apply-icons") {
        Backup::SaveDirExists(M_ICONSADM, pd);
        if (!SecureDir(pd) || !SecureDir(pd + L"\\icone")) { Log(L"admin: cartella sicura non disponibile"); return 5; }
        for (const wchar_t* f : { L"cartella", L"cartella_aperta", L"disco", L"cd", L"rimovibile", L"disco_rete", L"disco_rete_off", L"floppy", L"collegamento",
                                  L"file_generico", L"applicazione", L"stampante", L"rete", L"condivisione", L"cestino_vuoto", L"cestino_pieno" })
            CopyFileW((dataDir + L"\\icone\\" + f + L".ico").c_str(), (pd + L"\\icone\\" + f + L".ico").c_str(), FALSE);
        Backup::SaveKey(M_ICONSADM, HKEY_LOCAL_MACHINE, K_SHELLICONS);
        struct { const wchar_t* idx; const wchar_t* f; } map[] = {
            { L"3", L"cartella" }, { L"4", L"cartella_aperta" }, { L"8", L"disco" }, { L"11", L"cd" }, { L"7", L"rimovibile" },
            { L"9", L"disco_rete" }, { L"10", L"disco_rete_off" }, { L"6", L"floppy" }, { L"29", L"collegamento" },
            { L"0", L"file_generico" }, { L"2", L"applicazione" }, { L"16", L"stampante" }, { L"17", L"rete" }, { L"28", L"condivisione" },
            { L"31", L"cestino_vuoto" }, { L"32", L"cestino_pieno" } };
        for (auto& m : map) Backup::SetString(M_ICONSADM, HKEY_LOCAL_MACHINE, K_SHELLICONS, m.idx, pd + L"\\icone\\" + m.f + L".ico,0");
        Backup::SetApplied(M_ICONSADM, true);
        return 0;
    }
    if (op == L"restore-icons") {
        Backup::RestoreModule(M_ICONSADM);
        DeleteTree(pd);
        Backup::ForgetModule(M_ICONSADM);
        DeleteFileW(stateFile.c_str());
        return 0;
    }
    return 2;
}
static int RunAdmin(const wchar_t* op) {
    DWORD code = 99;
    std::wstring args = Fmt(L"/admin %s \"%s\" \"%s\"", op, AdminStateFile().c_str(), InstData().c_str());
    Welcome::Suspend(true);                                                     // la conferma di Windows deve essere visibile
    bool ok = RunElevatedWait(Paths::InstallExe(), args, &code);
    Welcome::Suspend(false);
    if (!ok) return -1;                                                         // UAC rifiutato
    return (int)code;
}

// ======================================================================== PUNTATORI
static void ApplyCursors() {
    Backup::SaveTree(M_CURSORS, HKEY_CURRENT_USER, K_CURSORS);
    std::wstring d = InstData() + L"\\cursori\\";
    struct { const wchar_t* k; const wchar_t* f; } map[] = {
        { L"Arrow", L"xp_freccia.cur" }, { L"Help", L"xp_aiuto.cur" }, { L"AppStarting", L"xp_lavoro.ani" }, { L"Wait", L"xp_occupato.ani" },
        { L"Crosshair", L"xp_croce.cur" }, { L"IBeam", L"xp_testo.cur" }, { L"No", L"xp_no.cur" }, { L"SizeNS", L"xp_ns.cur" },
        { L"SizeWE", L"xp_ew.cur" }, { L"SizeNWSE", L"xp_nwse.cur" }, { L"SizeNESW", L"xp_nesw.cur" }, { L"SizeAll", L"xp_sposta.cur" }, { L"UpArrow", L"xp_su.cur" } };
    for (auto& m : map) Backup::SetString(M_CURSORS, HKEY_CURRENT_USER, K_CURSORS, m.k, d + m.f, REG_EXPAND_SZ);
    Backup::SetString(M_CURSORS, HKEY_CURRENT_USER, K_CURSORS, L"", L"Windows XP (Nyxia)");
    Backup::SetDword(M_CURSORS, HKEY_CURRENT_USER, K_CURSORS, L"Scheme Source", 1);
    Backup::SetApplied(M_CURSORS, true);
    SystemParametersInfoW(SPI_SETCURSORS, 0, nullptr, 0);
}
static void RestoreCursors() { Backup::RestoreModule(M_CURSORS); SystemParametersInfoW(SPI_SETCURSORS, 0, nullptr, 0); }

// ======================================================================== COPIA, MENU CONTESTUALE, SUONI
static void ApplyCopy() { Backup::SetDword(M_COPY, HKEY_CURRENT_USER, K_OPSTATUS, L"EnthusiastMode", 1); Backup::SetApplied(M_COPY, true); }
static void ApplyCodeMenu() {
    std::wstring code;
    for (const wchar_t* p : { L"%LOCALAPPDATA%\\Programs\\Microsoft VS Code\\Code.exe", L"%ProgramFiles%\\Microsoft VS Code\\Code.exe" })
        if (FileExists(ExpandEnv(p))) { code = ExpandEnv(p); break; }
    if (code.empty()) return;
    struct V { const wchar_t* key; const wchar_t* arg; } vs[] = { { L"*\\shell\\VSCode", L"%1" }, { L"Directory\\shell\\VSCode", L"%V" }, { L"Directory\\Background\\shell\\VSCode", L"%V" } };
    for (auto& v : vs) {
        std::wstring sub = std::wstring(L"Software\\Classes\\") + v.key;
        if (RegKeyExists(HKEY_CURRENT_USER, sub) && !Backup::HasMisc(M_MENU, L"code_" + std::wstring(v.key))) continue;   // gia' messo da VS Code: non si tocca
        Backup::SaveTree(M_MENU, HKEY_CURRENT_USER, sub);
        Backup::SetMisc(M_MENU, L"code_" + std::wstring(v.key), L"1");
        HKEY k;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, sub.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &k, nullptr) == ERROR_SUCCESS) {
            std::wstring name = T(S_MENU_OPENCODE), icon = L"\"" + code + L"\"";
            RegSetValueExW(k, nullptr, 0, REG_SZ, (const BYTE*)name.c_str(), (DWORD)((name.size() + 1) * 2));
            RegSetValueExW(k, L"Icon", 0, REG_SZ, (const BYTE*)icon.c_str(), (DWORD)((icon.size() + 1) * 2));
            RegCloseKey(k);
        }
        if (RegCreateKeyExW(HKEY_CURRENT_USER, (sub + L"\\command").c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &k, nullptr) == ERROR_SUCCESS) {
            std::wstring cmd = L"\"" + code + L"\" \"" + v.arg + L"\"";
            RegSetValueExW(k, nullptr, 0, REG_SZ, (const BYTE*)cmd.c_str(), (DWORD)((cmd.size() + 1) * 2));
            RegCloseKey(k);
        }
    }
}
static void ApplyMenu() {
    Backup::SaveTree(M_MENU, HKEY_CURRENT_USER, K_CTXMENU);
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, (std::wstring(K_CTXMENU) + L"\\InprocServer32").c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &k, nullptr) == ERROR_SUCCESS) {
        RegSetValueExW(k, nullptr, 0, REG_SZ, (const BYTE*)L"", 2); RegCloseKey(k);
    }
    Backup::SetApplied(M_MENU, true);
}
struct SoundMap { const wchar_t* app; const wchar_t* ev; const wchar_t* file; };
static const SoundMap SOUNDS[] = {
    { L".Default", L".Default", L"predefinito.wav" }, { L".Default", L"SystemAsterisk", L"asterisco.wav" },
    { L".Default", L"SystemExclamation", L"esclamazione.wav" }, { L".Default", L"SystemHand", L"errore.wav" },
    { L".Default", L"SystemNotification", L"notifica.wav" }, { L".Default", L"Notification.Default", L"notifica.wav" },
    { L".Default", L"DeviceConnect", L"dispositivo_collegato.wav" }, { L".Default", L"DeviceDisconnect", L"dispositivo_scollegato.wav" },
    { L".Default", L"WindowsLogon", L"accesso.wav" }, { L".Default", L"WindowsLogoff", L"disconnessione.wav" },
    { L".Default", L"SystemExit", L"chiusura.wav" }, { L".Default", L"MailBeep", L"posta.wav" },
    { L".Default", L"DeviceFail", L"dispositivo_errore.wav" }, { L".Default", L"PrintComplete", L"stampa.wav" },
    { L".Default", L"CriticalBatteryAlarm", L"batteria_critica.wav" }, { L".Default", L"LowBatteryAlarm", L"batteria_scarica.wav" },
    { L"Explorer", L"EmptyRecycleBin", L"cestino.wav" }, { L"Explorer", L"Navigating", L"navigazione.wav" },
    { L"Explorer", L"BlockedPopup", L"popup_bloccato.wav" }, { L"Explorer", L"SecurityBand", L"barra_informazioni.wav" } };
// (avvio.wav, il suono di avvio di XP, lo suona l'agente all'accesso: Windows 11 non lo permette dallo schema)
bool SoundsAvailable() {
    for (auto& s : SOUNDS) if (FileExists(Paths::Data + L"\\suoni\\" + s.file)) return true;
    return false;
}
static void ApplySounds() {
    bool any = false;
    for (auto& s : SOUNDS) {
        std::wstring f = InstData() + L"\\suoni\\" + s.file;
        std::wstring key = Fmt(L"AppEvents\\Schemes\\Apps\\%s\\%s\\.Current", s.app, s.ev);
        if (!FileExists(f) || !RegKeyExists(HKEY_CURRENT_USER, key)) continue;     // solo eventi gia' presenti: nessuna chiave nuova
        Backup::SetString(M_SOUNDS, HKEY_CURRENT_USER, key, L"", f);
        any = true;
    }
    if (any) { Backup::SetString(M_SOUNDS, HKEY_CURRENT_USER, L"AppEvents\\Schemes", L"", L".Current"); Backup::SetApplied(M_SOUNDS, true); }
}

// ======================================================================== BARRA XP (RetroBar)
// tema "Nyxia XP": copia del tema XP Blue con grafica ad alta risoluzione e icone grandi (nitido a ogni DPI).
// Le immagini sono lette subito in memoria (CacheOption OnLoad): RetroBar non tiene bloccato nessun file,
// cosi' il logo si puo' cambiare mentre la barra e' attiva.
static void WriteBarTheme(bool logoXp) {
    std::string tpl = ReadFileA(InstData() + L"\\retrobar\\Nyxia XP.xaml");
    if (tpl.empty()) return;
    std::wstring rb = ExpandEnv(L"%LOCALAPPDATA%\\RetroBar");
    std::wstring imgDir = InstData() + L"\\retrobar";
    std::string uri = "file:///" + ToUtf8(imgDir); for (auto& ch : uri) if (ch == '\\') ch = '/';
    auto all = [&](const std::string& a, const std::string& b) { for (size_t p = 0; (p = tpl.find(a, p)) != std::string::npos; p += b.size()) tpl.replace(p, a.size(), b); };
    all("{{DIR}}/start_logo.png", "{{DIR}}/" + ToUtf8(Logo::StartFile(InstData(), logoXp)));
    // immagini del pulsante "mostra desktop" presenti solo nelle versioni piu' recenti di RetroBar: se mancano,
    // RetroBar scarta tutto il tema e torna allo stile Windows 95. Il pulsante e' disattivato: basta un'immagine valida.
    all("pack://application:,,,/RetroBar;component/Resources/desktopxp-sm.png", "{{DIR}}/start_button.png");
    all("pack://application:,,,/RetroBar;component/Resources/desktopxp-lg.png", "{{DIR}}/start_button.png");
    all("UriSource=\"{{DIR}}/", "CacheOption=\"OnLoad\" UriSource=\"{{DIR}}/");
    all("{{DIR}}", uri);
    EnsureDir(rb + L"\\Themes");
    WriteFileA(rb + L"\\Themes\\Nyxia XP.xaml", tpl);
}
static std::string Fmt2(double v);
static double g_barScale = 1.0;           // dimensione della barra (RetroBar TaskbarScale)
static void ApplyTaskbar(bool logoXp) {
    std::wstring rb = ExpandEnv(L"%LOCALAPPDATA%\\RetroBar");
    if (!Backup::Applied(M_BAR)) {
        Backup::SaveDirExists(M_BAR, rb);
        Backup::SaveFile(M_BAR, rb + L"\\settings.json");
        Backup::SaveDirExists(M_BAR, rb + L"\\Themes");
        Backup::SaveFile(M_BAR, rb + L"\\Themes\\Nyxia XP.xaml");
        Backup::SaveDirExists(M_BAR, ExpandEnv(L"%TEMP%\\.net\\RetroBar"));
        Backup::SaveValue(M_BAR, HKEY_CURRENT_USER, K_STUCK, L"Settings");
        Backup::SaveTree(M_BAR, HKEY_CURRENT_USER, K_MMSTUCK);
        APPBARDATA ab{ sizeof ab }; ab.hWnd = FindWindowW(L"Shell_TrayWnd", nullptr);
        Backup::SetMisc(M_BAR, L"appbar_state", std::to_wstring((UINT)SHAppBarMessage(ABM_GETSTATE, &ab)));
        Backup::SetDword(M_BAR, HKEY_CURRENT_USER, K_ADV, L"TaskbarAl", 0);
        // un RetroBar gia' in uso dall'utente viene chiuso e poi riavviato al ripristino
        for (DWORD pid : FindProcesses(L"RetroBar.exe")) {
            std::wstring p = ProcessPath(pid);
            if (Lower(p).find(Lower(Paths::Install)) == 0) continue;
            Backup::SetMisc(M_BAR, L"retrobar_utente", p);
            CloseProcessGracefully(pid, 4000);
        }
    }
    // barra su tutti gli schermi: la mostra RetroBar. Quella di Windows 11 sugli altri schermi va tolta, altrimenti,
    // anche nascosta, continua a riservare il suo spazio e la barra XP resta sollevata dal bordo (visto su 3 monitor).
    if (!Backup::HasMisc(M_BAR, L"mm_originale")) {
        DWORD mm0 = 1; RegGetDword(HKEY_CURRENT_USER, K_ADV, L"MMTaskbarEnabled", mm0);
        Backup::SetMisc(M_BAR, L"mm_originale", std::to_wstring(mm0));
    }
    DWORD mm = (DWORD)_wtoi(Backup::GetMisc(M_BAR, L"mm_originale", L"1").c_str()), mode = 0;
    RegGetDword(HKEY_CURRENT_USER, K_ADV, L"MMTaskbarMode", mode);
    int rbMode = mode == 1 ? 2 : mode == 2 ? 1 : 0;
    if (mm) {
        Backup::SetDword(M_BAR, HKEY_CURRENT_USER, K_ADV, L"MMTaskbarEnabled", 0);
        BroadcastSettingChange(L"TraySettings");
    }
    std::string json = "{\n"
        "  \"Language\": \"System\",\n"
        "  \"Theme\": \"Nyxia XP\",\n"
        "  \"ShowQuickLaunch\": true,\n"
        "  \"ShowClock\": true,\n"
        "  \"CollapseNotifyIcons\": true,\n"
        "  \"ShowTaskThumbnails\": true,\n"
        "  \"LockTaskbar\": true,\n"
        "  \"CheckForUpdates\": false,\n"
        "  \"AllowFontSmoothing\": true,\n"
        "  \"ShowDesktopButton\": false,\n"
        "  \"ShowStartButtonMultiMon\": true,\n"           // pulsante start su ogni schermo (il menu si apre su quello cliccato)
        "  \"ShowMultiMon\": " + std::string(mm ? "true" : "false") + ",\n"
        "  \"MultiMonMode\": " + std::to_string(rbMode) + ",\n"
        "  \"TaskbarScale\": " + Fmt2(g_barScale) + ",\n"
        "  \"ClockClickAction\": 0,\n"           // come XP: clic sull'orologio = niente, doppio clic = Data e ora
        "  \"ShowExitMenuItem\": false\n"
        "}\n";
    EnsureDir(rb);
    WriteFileA(rb + L"\\settings.json", json);
    WriteBarTheme(logoXp);
    Backup::SetApplied(M_BAR, true);
}
// impostazioni della barra scritte da versioni precedenti: aggiunge quelle nuove senza toccare il resto.
// Solo se la barra usa il tema Nyxia XP (cioe' e' la nostra), da chiamare con RetroBar fermo.
void UpgradeBarSettings() {
    std::wstring f = ExpandEnv(L"%LOCALAPPDATA%\\RetroBar\\settings.json");
    std::string s = ReadFileA(f);
    if (s.empty() || s.find("\"Nyxia XP\"") == std::string::npos) return;
    const std::string key = "\"ShowStartButtonMultiMon\"";
    size_t k = s.find(key);
    if (k == std::string::npos) {
        size_t b = s.find('{');
        if (b == std::string::npos) return;
        s.insert(b + 1, "\n  " + key + ": true,");
    } else {
        size_t v = s.find_first_not_of(" \t\r\n:", k + key.size());
        if (v == std::string::npos || s.compare(v, 4, "true") == 0) return;
        if (s.compare(v, 5, "false") != 0) return;
        s.replace(v, 5, "true");
    }
    if (WriteFileA(f, s)) Log(L"barra XP: pulsante Start attivato su tutti gli schermi");
}
static void RestoreTaskbarLive() {
    // riporta visibile la barra di Windows 11 (RetroBar la nasconde mentre e' attivo)
    UINT st = (UINT)_wtoi(Backup::GetMisc(M_BAR, L"appbar_state", L"0").c_str());
    APPBARDATA ab{ sizeof ab }; ab.hWnd = FindWindowW(L"Shell_TrayWnd", nullptr); ab.lParam = st;
    if (ab.hWnd) SHAppBarMessage(ABM_SETSTATE, &ab);
    for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, L"Shell_TrayWnd", nullptr));) ShowWindow(w, SW_SHOWNA);
    for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, L"Shell_SecondaryTrayWnd", nullptr));) ShowWindow(w, SW_SHOWNA);
    std::wstring user = Backup::GetMisc(M_BAR, L"retrobar_utente");
    if (!user.empty() && FileExists(user)) { HANDLE h = RunAsync(user, L"", false, nullptr, DirName(user).c_str()); if (h) CloseHandle(h); }
}
// fine sessione (spegnimento, riavvio, disconnessione): RetroBar viene chiuso senza poter rimettere la barra di
// Windows com'era, che resterebbe "nascondi automaticamente" anche al prossimo accesso: fino alla partenza di Nyxia
// non ci sarebbe nessuna barra. Qui la si rimette com'era prima del tema (in memoria e nel registro); al prossimo
// accesso la barra XP la nasconde di nuovo appena parte.
void NativeTaskbarForNextLogon() {
    Backup::SetFilePath(Paths::State + L"\\backup.dat"); Backup::Load();
    if (!Backup::Applied(M_BAR)) return;
    UINT st = (UINT)_wtoi(Backup::GetMisc(M_BAR, L"appbar_state", L"0").c_str());
    APPBARDATA ab{ sizeof ab }; ab.hWnd = FindWindowW(L"Shell_TrayWnd", nullptr); ab.lParam = st;
    if (ab.hWnd) SHAppBarMessage(ABM_SETSTATE, &ab);
    HKEY k;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, K_STUCK, 0, KEY_QUERY_VALUE | KEY_SET_VALUE, &k) == ERROR_SUCCESS) {
        BYTE b[256]; DWORD n = sizeof b, type = 0;
        if (RegQueryValueExW(k, L"Settings", nullptr, &type, b, &n) == ERROR_SUCCESS && type == REG_BINARY && n > 8) {
            BYTE nb = (BYTE)((b[8] & ~1) | ((st & ABS_AUTOHIDE) ? 1 : 0));          // bit 0: nascondi automaticamente
            if (nb != b[8]) { b[8] = nb; RegSetValueExW(k, L"Settings", 0, REG_BINARY, b, n); }
        }
        RegCloseKey(k);
    }
    Log(L"fine sessione: barra di Windows rimessa visibile per il prossimo accesso");
}

// ======================================================================== MENU START XP (Nyxia)
std::wstring OpenShellExe() { return L""; }
static void ApplyStartMenu() {
    // il menu Start XP e' disegnato dall'agente: qui solo l'esistenza delle sue impostazioni
    Backup::SaveDirExists(M_START, Paths::Install + L"\\menu");
    Backup::SetApplied(M_START, true);
}
static void StopOpenShellOurs() {}
static void RestoreStartMenuAfter() {}

// ======================================================================== CARTELLE XP ANCHE CON CONTENUTO (opzione)
// le cartelle si aprono con Esplora risorse XP (solo per questo utente; l'intera chiave viene salvata prima)
static void ApplyXpExplorer() {
    std::wstring sub = L"Software\\Classes\\Folder\\shell\\open";
    Backup::SaveTree(M_EXPLORER, HKEY_CURRENT_USER, sub);
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, (sub + L"\\command").c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &k, nullptr) == ERROR_SUCCESS) {
        std::wstring v = L"\"" + Paths::InstallExe() + L"\" /explore \"%1\"";
        RegSetValueExW(k, nullptr, 0, REG_SZ, (const BYTE*)v.c_str(), (DWORD)((v.size() + 1) * 2));
        RegSetValueExW(k, L"DelegateExecute", 0, REG_SZ, (const BYTE*)L"", 2);     // senza questo Windows userebbe il suo Esplora risorse
        RegCloseKey(k);
    }
    Backup::SetApplied(M_EXPLORER, true);
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
}
// ---------------------------------------------------------------- dimensione elementi
static std::string Fmt2(double v) { char b[32]; sprintf_s(b, "%.2f", v); return b; }
static bool DesktopIconSize(int* get, int set) {
    IFolderView* fv = nullptr; IShellFolder* sf = nullptr; bool ok = false;
    if (!DesktopView(&fv, &sf)) return false;
    IFolderView2* f2 = nullptr;
    if (SUCCEEDED(fv->QueryInterface(IID_PPV_ARGS(&f2)))) {
        FOLDERVIEWMODE m; int sz = 0;
        if (SUCCEEDED(f2->GetViewModeAndIconSize(&m, &sz))) { if (get) *get = sz; ok = true; if (set > 0) ok = SUCCEEDED(f2->SetViewModeAndIconSize(m, set)); }
        f2->Release();
    }
    fv->Release(); if (sf) sf->Release();
    return ok;
}
static void SetFonts(const NONCLIENTMETRICSW& n, const LOGFONTW& it) {
    NONCLIENTMETRICSW c = n; LOGFONTW i = it;
    SystemParametersInfoW(SPI_SETNONCLIENTMETRICS, sizeof c, &c, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
    SystemParametersInfoW(SPI_SETICONTITLELOGFONT, sizeof i, &i, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
}
static void RestoreScale() {
    auto n = Unhex(Backup::GetMisc(M_SCALE, L"ncm")), it = Unhex(Backup::GetMisc(M_SCALE, L"icontitle"));
    if (n.size() == sizeof(NONCLIENTMETRICSW) && it.size() == sizeof(LOGFONTW)) SetFonts(*(NONCLIENTMETRICSW*)n.data(), *(LOGFONTW*)it.data());
    int ic = _wtoi(Backup::GetMisc(M_SCALE, L"iconsize").c_str());
    if (ic > 0) DesktopIconSize(nullptr, ic);
    Backup::RestoreModule(M_SCALE);
}
static void ApplyScale(const Config& c) {
    int f = c.ScaleFont(), ic = c.ScaleIcons();
    if (f == 100 && ic == 100) { if (Backup::Applied(M_SCALE)) { RestoreScale(); Backup::ForgetModule(M_SCALE); } return; }
    if (!Backup::HasMisc(M_SCALE, L"ncm")) {
        NONCLIENTMETRICSW n{ sizeof n }; LOGFONTW it{};
        SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof n, &n, 0);
        SystemParametersInfoW(SPI_GETICONTITLELOGFONT, sizeof it, &it, 0);
        Backup::SetMisc(M_SCALE, L"ncm", Hex((BYTE*)&n, sizeof n));
        Backup::SetMisc(M_SCALE, L"icontitle", Hex((BYTE*)&it, sizeof it));
        int sz = 0; if (DesktopIconSize(&sz, 0)) Backup::SetMisc(M_SCALE, L"iconsize", std::to_wstring(sz));
    }
    // sempre a partire dai valori originali: ripetere "Applica" non ingrandisce due volte
    auto n0 = Unhex(Backup::GetMisc(M_SCALE, L"ncm")), it0 = Unhex(Backup::GetMisc(M_SCALE, L"icontitle"));
    if (n0.size() == sizeof(NONCLIENTMETRICSW) && it0.size() == sizeof(LOGFONTW)) {
        NONCLIENTMETRICSW n = *(NONCLIENTMETRICSW*)n0.data(); LOGFONTW it = *(LOGFONTW*)it0.data();
        auto sc = [&](LOGFONTW& lf) { lf.lfHeight = MulDiv(lf.lfHeight, f, 100); };
        sc(n.lfCaptionFont); sc(n.lfSmCaptionFont); sc(n.lfMenuFont); sc(n.lfStatusFont); sc(n.lfMessageFont); sc(it);
        n.iCaptionHeight = MulDiv(n.iCaptionHeight, f, 100); n.iMenuHeight = MulDiv(n.iMenuHeight, f, 100); n.iSmCaptionHeight = MulDiv(n.iSmCaptionHeight, f, 100);
        n.iCaptionWidth = MulDiv(n.iCaptionWidth, f, 100); n.iMenuWidth = MulDiv(n.iMenuWidth, f, 100); n.iSmCaptionWidth = MulDiv(n.iSmCaptionWidth, f, 100);
        SetFonts(n, it);
    }
    int ic0 = _wtoi(Backup::GetMisc(M_SCALE, L"iconsize").c_str());
    if (ic0 > 0) DesktopIconSize(nullptr, std::clamp(MulDiv(ic0, ic, 100), 16, 256));
    Backup::SetApplied(M_SCALE, true);
    Log(L"dimensione elementi: caratteri %d%%, icone %d%%, barra %d%%, menu Start %d%%", f, ic, c.ScaleBar(), c.ScaleStart());
}
void ApplyScaleNow(const Config& c) {
    if (!IsActive()) return;
    Backup::SetFilePath(Paths::State + L"\\backup.dat"); Backup::Load();
    c.Save(Paths::ConfigIni());
    ApplyScale(c);
    g_barScale = c.ScaleBar() / 100.0;
    if (Backup::Applied(M_BAR)) ApplyTaskbar(c.logoXp);
    if (HWND a = AgentWnd()) PostMessageW(a, WM_NYX_LOGO, c.logoXp ? 1 : 0, 0);     // l'agente rilegge le impostazioni e riavvia la barra
}

// ======================================================================== STILE FINESTRE XP COMPLETO (opzione con sblocco)
static std::wstring FindMsstyles(const std::wstring& dir) {
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return L"";
    std::wstring found;
    do {
        if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
        std::wstring p = dir + L"\\" + fd.cFileName;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { found = FindMsstyles(p); }
        else if (Lower(p).size() > 9 && Lower(p).rfind(L".msstyles") == Lower(p).size() - 9) {
            // preferisce lo stile "luna" (blu) se ce ne sono piu' di uno
            if (found.empty() || Lower(fd.cFileName).find(L"luna") != std::wstring::npos) found = p;
        }
    } while (FindNextFileW(h, &fd) && (found.empty() || Lower(found).find(L"luna") == std::wstring::npos));
    FindClose(h);
    return found;
}
// Windows 11 24H2 e successivi (build 26100+): con un tema di terze parti caricato tramite lo sblocco, DWM
// (il componente che disegna le finestre) si arresta in dwmredir.dll e la sessione resta nera all'accesso.
// Visto su build 26300 il 03/12/2026. Su queste versioni l'opzione e' bloccata, senza eccezioni.
bool MsstylesSupported() { return WinBuild() < 26100; }
bool MsstylesReady() {
    return MsstylesSupported() && !FindProcesses(L"windhawk.exe").empty() && !FindMsstyles(Paths::Data + L"\\stile_finestre").empty();
}
typedef HRESULT(WINAPI* SetSystemVisualStyle_t)(LPCWSTR, LPCWSTR, LPCWSTR, int);
static HRESULT SetVisualStyle(const std::wstring& file, const std::wstring& color, const std::wstring& size) {
    HMODULE ux = LoadLibraryW(L"uxtheme.dll");
    auto f = ux ? (SetSystemVisualStyle_t)GetProcAddress(ux, MAKEINTRESOURCEA(65)) : nullptr;
    if (!f) return E_NOTIMPL;
    return f(file.c_str(), color.c_str(), size.c_str(), 0);
}
static std::wstring CurrentStyle() {
    wchar_t f[MAX_PATH] = L""; GetCurrentThemeName(f, MAX_PATH, nullptr, 0, nullptr, 0); return f;
}
static bool ApplyMsstyles() {
    std::wstring ms = FindMsstyles(InstData() + L"\\stile_finestre");
    if (ms.empty() || FindProcesses(L"windhawk.exe").empty()) { Log(L"stile finestre: requisiti mancanti"); return false; }
    if (!Backup::Applied(M_MSSTYLES)) {
        Backup::SaveTree(M_MSSTYLES, HKEY_CURRENT_USER, K_THEMEMGR);
        Backup::SaveValue(M_MSSTYLES, HKEY_CURRENT_USER, K_THEMES, L"CurrentTheme");
        std::wstring dll, col, sz;
        RegGetString(HKEY_CURRENT_USER, K_THEMEMGR, L"DllName", dll); RegGetString(HKEY_CURRENT_USER, K_THEMEMGR, L"ColorName", col); RegGetString(HKEY_CURRENT_USER, K_THEMEMGR, L"SizeName", sz);
        Backup::SetMisc(M_MSSTYLES, L"dll", dll); Backup::SetMisc(M_MSSTYLES, L"color", col); Backup::SetMisc(M_MSSTYLES, L"size", sz);
    }
    HRESULT hr = SetVisualStyle(ms, L"NormalColor", L"NormalSize");
    Sleep(800);
    std::wstring now = Lower(CurrentStyle());
    if (FAILED(hr) || now.find(Lower(FileName(ms))) == std::wstring::npos) {
        // lo sblocco non e' attivo: torna subito allo stile originale (mai lasciare Windows senza tema)
        Log(L"stile finestre: non applicato (%08X, attuale %s) -> ripristino", hr, now.c_str());
        std::wstring dll = ExpandEnv(Backup::GetMisc(M_MSSTYLES, L"dll"));
        if (!dll.empty()) SetVisualStyle(dll, Backup::GetMisc(M_MSSTYLES, L"color", L"NormalColor"), Backup::GetMisc(M_MSSTYLES, L"size", L"NormalSize"));
        Backup::RestoreModule(M_MSSTYLES); Backup::ForgetModule(M_MSSTYLES);
        return false;
    }
    Backup::SetApplied(M_MSSTYLES, true);
    Log(L"stile finestre XP applicato: %s", ms.c_str());
    return true;
}
// chiamato dall'agente all'accesso: se uno sblocco smette di funzionare (aggiornamento di Windows),
// Windows ripiegherebbe sul tema "classico": si torna subito allo stile originale, pulito.
// cambio del logo dal pannello: se il tema e' attivo, barra XP e menu Start si aggiornano subito
void SetLogo(bool xp) {
    if (xp && !Logo::XpAvailable(Paths::Data)) xp = false;
    Logo::Use(xp);
    if (!IsActive()) return;                                       // tema non attivo: la scelta vale al prossimo "Applica"
    bool ready = xp && Logo::XpAvailable(InstData());
    IniSet(Paths::ConfigIni(), L"Tema", L"LogoXP", ready ? L"1" : L"0");
    if (Backup::Applied(M_BAR)) WriteBarTheme(ready);
    if (HWND a = AgentWnd()) PostMessageW(a, WM_NYX_LOGO, ready ? 1 : 0, 0);
    Log(L"logo: %s", ready ? L"Windows XP" : L"Nyxia");
}

void CheckMsstyles() {
    Backup::SetFilePath(Paths::State + L"\\backup.dat"); Backup::Load();
    if (!Backup::Applied(M_MSSTYLES)) return;
    std::wstring ms = FindMsstyles(InstData() + L"\\stile_finestre");
    std::wstring now = Lower(CurrentStyle());
    if (MsstylesSupported() && !ms.empty() && now.find(Lower(FileName(ms))) != std::wstring::npos && !FindProcesses(L"windhawk.exe").empty()) return;
    Log(L"stile finestre XP non piu' attivo (%s): ritorno allo stile originale", now.c_str());
    std::wstring dll = ExpandEnv(Backup::GetMisc(M_MSSTYLES, L"dll"));
    if (!dll.empty()) SetVisualStyle(dll, Backup::GetMisc(M_MSSTYLES, L"color", L"NormalColor"), Backup::GetMisc(M_MSSTYLES, L"size", L"NormalSize"));
}
static void RestoreMsstyles() {
    std::wstring dll = ExpandEnv(Backup::GetMisc(M_MSSTYLES, L"dll"));
    if (!dll.empty()) {
        HRESULT hr = SetVisualStyle(dll, Backup::GetMisc(M_MSSTYLES, L"color", L"NormalColor"), Backup::GetMisc(M_MSSTYLES, L"size", L"NormalSize"));
        Log(L"stile finestre: ripristino %s (%08X)", dll.c_str(), hr);
    }
    Backup::RestoreModule(M_MSSTYLES);
}

// ======================================================================== Esplora risorse
void RestartExplorer(bool clearIconCache, std::function<void()> whileDown) {
    HWND tray = FindWindowW(L"Shell_TrayWnd", nullptr);
    DWORD pid = 0;
    if (tray) GetWindowThreadProcessId(tray, &pid);
    if (pid) {
        HANDLE h = OpenProcess(SYNCHRONIZE | PROCESS_TERMINATE, FALSE, pid);
        PostMessageW(tray, WM_USER + 436, 0, 0);                  // uscita pulita (salva le impostazioni)
        if (h) {
            if (WaitForSingleObject(h, 8000) != WAIT_OBJECT_0) { TerminateProcess(h, 0); WaitForSingleObject(h, 4000); }
            CloseHandle(h);
        }
        Sleep(400);
    }
    if (whileDown) whileDown();
    if (clearIconCache) {
        std::wstring la = ExpandEnv(L"%LOCALAPPDATA%");
        DeleteFileW((la + L"\\IconCache.db").c_str());
        WIN32_FIND_DATAW fd; std::wstring dir = la + L"\\Microsoft\\Windows\\Explorer\\";
        HANDLE f = FindFirstFileW((dir + L"iconcache_*.db").c_str(), &fd);
        if (f != INVALID_HANDLE_VALUE) { do { DeleteFileW((dir + fd.cFileName).c_str()); } while (FindNextFileW(f, &fd)); FindClose(f); }
    }
    wchar_t win[MAX_PATH]; GetWindowsDirectoryW(win, MAX_PATH);
    HANDLE e = RunAsync(std::wstring(win) + L"\\explorer.exe", L"", false, nullptr, win);
    if (e) CloseHandle(e);
    for (int i = 0; i < 200 && !FindWindowW(L"Shell_TrayWnd", nullptr); i++) Sleep(100);
    Sleep(1500);
    if (clearIconCache) {
        wchar_t sys[MAX_PATH]; GetSystemDirectoryW(sys, MAX_PATH);
        RunWait(std::wstring(sys) + L"\\ie4uinit.exe", L"-show", 15000);
    }
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
}

// ======================================================================== cartelle XP (solo icone, come XP)
// Windows disegna una cartella con dentro foto o documenti come una cartella di Windows 11 con l'anteprima del contenuto,
// e non ha un'impostazione solo per le cartelle: con "solo icone" (come XP) sul desktop ogni cartella resta la cartella XP.
// Le finestre delle cartelle XP mostrano comunque l'anteprima di foto, video e documenti (la disegnano da se').
// L'impostazione si applica subito, senza riavviare Esplora risorse.
static void IconsOnlyNow() {
    DWORD v = 0; RegGetDword(HKEY_CURRENT_USER, K_ADV, L"IconsOnly", v);
    SHELLSTATEW ss{}; ss.fIconsOnly = v != 0;
    SHGetSetSettings(&ss, SSF_ICONSONLY, TRUE);
    DWORD_PTR r = 0;
    SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)L"ShellState", SMTO_ABORTIFHUNG, 3000, &r);
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST | SHCNF_FLUSHNOWAIT, nullptr, nullptr);
}
static void ApplyThumbs() {
    DWORD v = 0; RegGetDword(HKEY_CURRENT_USER, K_ADV, L"IconsOnly", v);
    bool was = Backup::Applied(M_THUMBS);
    if (!was || v != 1) { Backup::SetDword(M_THUMBS, HKEY_CURRENT_USER, K_ADV, L"IconsOnly", 1); IconsOnlyNow(); }
    if (!was) { Backup::SetApplied(M_THUMBS, true); Log(L"cartelle XP: Windows mostra solo icone, le finestre XP disegnano le anteprime delle foto"); }
}
// versioni precedenti: l'opzione "cartelle XP" era attiva ma Windows mostrava le cartelle con l'anteprima del contenuto
void UpgradeThumbs() {
    Backup::SetFilePath(Paths::State + L"\\backup.dat"); Backup::Load();
    if (!Backup::Applied(M_BASE)) return;
    Config c; c.Load(Paths::ConfigIni());
    if (c.noThumbs && !Backup::Applied(M_THUMBS)) ApplyThumbs();
}

// ======================================================================== orchestrazione
struct Mod { const wchar_t* name; bool Config::* flag; };

bool Apply(const Config& cfg, Progress& p, std::wstring& err, bool& adminDeclined) {
    Config c = cfg;
    adminDeclined = false;
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    EnsureDir(Paths::State);
    Backup::SetFilePath(Paths::State + L"\\backup.dat");
    Backup::Load();
    bool first = !Backup::Applied(M_BASE);
    Log(L"=== APPLICA (prima volta: %d) %s", first, WinVerString().c_str());
    p.status(first ? T(S_ST_SAVING) : T(S_ST_UPDATING));
    StopAgent(8000);
    if (!InstallFiles(p, err)) return false;
    if (!c.sounds || !SoundsAvailable()) c.sounds = false;
    if (c.logoXp && !Logo::XpAvailable(InstData())) c.logoXp = false;      // logo XP scelto ma non preparato: resta Nyxia
    Logo::Use(c.logoXp);

    bool needExplorer = first;
    bool iconsBefore = Backup::Applied(M_ICONS), menuBefore = Backup::Applied(M_MENU);
    // --- modulo per modulo: attiva, aggiorna o disattiva
    p.status(T(S_ST_LOADING));
    ApplyBase(c);
    if (c.wallpaper != 2) { p.status(T(S_ST_WALL)); ApplyWallpaper(c); }
    else if (Backup::Applied(M_WALL)) { RestoreWallpaperRegistry(); RestoreWallpaperLive(); Backup::ForgetModule(M_WALL); }

    if (c.colors) { p.status(T(S_ST_COLORS)); ApplyColors(); }
    else if (Backup::Applied(M_COLORS)) { RestoreColors(); Backup::ForgetModule(M_COLORS); }

    if (c.frames) { p.status(T(S_ST_FRAMES)); ApplyFrames(); }
    else if (Backup::Applied(M_FRAMES)) { RestoreFrames(); Backup::ForgetModule(M_FRAMES); }

    if (c.cursors) { p.status(T(S_ST_CURSORS)); ApplyCursors(); }
    else if (Backup::Applied(M_CURSORS)) { RestoreCursors(); Backup::ForgetModule(M_CURSORS); }

    if (c.copydlg) ApplyCopy(); else if (Backup::Applied(M_COPY)) { Backup::RestoreModule(M_COPY); Backup::ForgetModule(M_COPY); }

    if (c.sounds) { p.status(T(S_ST_SOUNDS)); ApplySounds(); }
    else if (Backup::Applied(M_SOUNDS)) { Backup::RestoreModule(M_SOUNDS); Backup::ForgetModule(M_SOUNDS); }

    g_barScale = c.ScaleBar() / 100.0;
    if (c.taskbar) { p.status(T(S_ST_BAR)); ApplyTaskbar(c.logoXp); }
    else if (Backup::Applied(M_BAR)) { Backup::RestoreModule(M_BAR); RestoreTaskbarLive(); Backup::ForgetModule(M_BAR); needExplorer = true; }

    if (c.startmenu) { p.status(T(S_ST_START)); ApplyStartMenu(); }
    else if (Backup::Applied(M_START)) { StopOpenShellOurs(); Backup::RestoreModule(M_START); RestoreStartMenuAfter(); Backup::ForgetModule(M_START); }

    if (c.ctxmenu) { if (!menuBefore) { ApplyMenu(); needExplorer = true; } ApplyCodeMenu(); Backup::SetApplied(M_MENU, true); }
    else if (menuBefore) { Backup::RestoreModule(M_MENU); Backup::ForgetModule(M_MENU); needExplorer = true; }

    bool restoreIconsWhileDown = false;
    if (c.icons) { p.status(T(S_ST_ICONS)); SaveDesktopPositions(); ApplyIcons(); if (!iconsBefore) needExplorer = true; }
    else if (iconsBefore) restoreIconsWhileDown = true, needExplorer = true;

    // icone di cartelle e unita' (richiede conferma amministratore)
    if (c.icons && !AdminApplied()) {
        p.status(T(S_ST_ICONS_ADMIN));
        int r = RunAdmin(L"apply-icons");
        if (r == -1) adminDeclined = true; else needExplorer = true;
    } else if (!c.icons && AdminApplied()) {
        int r = RunAdmin(L"restore-icons");
        if (r == -1) adminDeclined = true; else needExplorer = true;
    }

    ApplyScale(c);
    if (c.xpExplorer) ApplyXpExplorer();
    else if (Backup::Applied(M_EXPLORER)) { Backup::RestoreModule(M_EXPLORER); Backup::ForgetModule(M_EXPLORER); SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr); }
    // "cartelle XP anche con contenuto": Windows mostra solo icone (come XP), le finestre delle cartelle XP disegnano
    // da se' le anteprime di foto, video e documenti
    if (c.noThumbs) ApplyThumbs();
    else if (Backup::Applied(M_THUMBS)) { Backup::RestoreModule(M_THUMBS); Backup::ForgetModule(M_THUMBS); IconsOnlyNow(); }

    if (needExplorer) {
        p.status(T(S_ST_EXPLORER));
        RestartExplorer(true, [&] { if (restoreIconsWhileDown) { Backup::RestoreModule(M_ICONS); Backup::ForgetModule(M_ICONS); } });
    }
    // stile finestre XP completo (solo se scelto e se lo sblocco e' presente)
    if (c.msstyles && !MsstylesSupported()) { Log(L"stile finestre XP completo: non disponibile su build %u (DWM si arresta), saltato", WinBuild()); c.msstyles = false; }
    if (c.msstyles) { p.status(T(S_ST_MSSTYLES)); ApplyMsstyles(); }
    else if (Backup::Applied(M_MSSTYLES)) { RestoreMsstyles(); Backup::ForgetModule(M_MSSTYLES); }
    p.status(T(S_ST_STARTING));
    StartAgent();
    Log(L"=== APPLICA completato");
    return true;
}

bool Restore(Progress& p, std::wstring& err) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    Backup::SetFilePath(Paths::State + L"\\backup.dat");
    Backup::Load();
    Log(L"=== RIPRISTINA");
    p.status(T(S_ST_STOPPING));
    RemoveLogonTask();                       // prima di fermare l'agente: i controlli periodici non devono farlo ripartire
    bool graceful = StopAgent(12000);
    // si torna a Windows 11: anche le finestre di Esplora risorse XP si chiudono (la cartella del programma va rimossa)
    for (DWORD pid : FindProcesses(L"NyxiaXP.exe", Paths::Install)) if (pid != GetCurrentProcessId()) CloseProcessGracefully(pid, 3000);
    for (DWORD pid : FindProcesses(L"RetroBar.exe", Paths::Install)) CloseProcessGracefully(pid, 4000);
    StopOpenShellOurs();
    if (!graceful) Frames::ResetAll();

    p.status(T(S_ST_RESTORING));
    if (Backup::Applied(M_MSSTYLES)) RestoreMsstyles();
    if (Backup::Applied(M_THUMBS)) { Backup::RestoreModule(M_THUMBS); IconsOnlyNow(); }
    if (Backup::Applied(M_EXPLORER)) { Backup::RestoreModule(M_EXPLORER); SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr); }
    if (Backup::Applied(M_SCALE)) RestoreScale();
    if (Backup::Applied(M_SOUNDS)) { Backup::RestoreModule(M_SOUNDS); }
    if (Backup::Applied(M_MENU)) Backup::RestoreModule(M_MENU);
    if (Backup::Applied(M_COPY)) Backup::RestoreModule(M_COPY);
    if (Backup::Applied(M_CURSORS)) RestoreCursors();
    if (Backup::Applied(M_FRAMES)) RestoreFrames();
    if (Backup::Applied(M_COLORS)) RestoreColors();
    if (Backup::Applied(M_START)) { Backup::RestoreModule(M_START); RestoreStartMenuAfter(); }
    bool hadWall = Backup::Applied(M_WALL);
    if (hadWall) RestoreWallpaperRegistry();

    bool adminFail = false;
    if (AdminApplied()) {
        p.status(T(S_ST_ICONS_ADMIN_R));
        int r = RunAdmin(L"restore-icons");
        if (r != 0) adminFail = true;
    }
    Backup::RestoreModule(M_BASE);
    RemoveLogonTask();

    p.status(T(S_ST_EXPLORER));
    bool hadBar = Backup::Applied(M_BAR), hadIcons = Backup::Applied(M_ICONS);
    RestartExplorer(true, [&] {
        // cio' che Esplora risorse riscrive quando si chiude va ripristinato mentre e' fermo
        if (hadIcons) Backup::RestoreModule(M_ICONS);
        if (hadBar) Backup::RestoreModule(M_BAR);
        if (hadWall) RestoreWallpaperRegistry();
    });
    if (hadBar) RestoreTaskbarLive();
    if (hadWall) { p.status(T(S_ST_WALL_R)); RestoreWallpaperLive(); RestoreWallpaperRegistry(); }
    if (hadIcons) RestoreDesktopPositions();
    BroadcastSettingChange(L"ImmersiveColorSet");

    if (adminFail) {
        err = T(S_ERR_ADMIN_RESTORE);
        // stato minimo per poter ripetere: resta solo la parte amministratore
        for (auto& m : Backup::AppliedModules()) Backup::ForgetModule(m.c_str());
        Backup::SetApplied(M_BASE, false);
        Log(L"=== RIPRISTINA incompleto (amministratore annullato)");
        return false;
    }
    p.status(T(S_ST_CLEANUP));
    // copia di sicurezza dell'ultimo backup (e del registro attivita') nella cartella temporanea, poi rimozione completa
    std::wstring keep = ExpandEnv(L"%TEMP%\\NyxiaXP_ultimo_backup");
    DeleteTree(keep); CopyTree(Paths::State, keep);
    CopyFileW((Paths::Install + L"\\nyxia.log").c_str(), (keep + L"\\nyxia.log").c_str(), FALSE);
    if (Lower(Paths::Exe).find(Lower(Paths::Install)) == 0) {
        wchar_t sys[MAX_PATH]; GetSystemDirectoryW(sys, MAX_PATH);
        if (EndsWithI(Paths::Install, L"\\NyxiaXP") && Paths::Install.find(L'%') == std::wstring::npos && Paths::Install.find(L'"') == std::wstring::npos) {
            HANDLE h = RunAsync(std::wstring(sys) + L"\\cmd.exe", L"/d /c ping 127.0.0.1 -n 4 >nul & rmdir /s /q \"" + Paths::Install + L"\"", true);
            if (h) CloseHandle(h);
        }
        HANDLE h = nullptr;
        if (h) CloseHandle(h);
    } else DeleteTree(Paths::Install);
    Log(L"=== RIPRISTINA completato");
    return true;
}

std::wstring DescribeState() {
    Backup::SetFilePath(Paths::State + L"\\backup.dat");
    Backup::Load();
    if (!Backup::Applied(M_BASE) && AdminApplied()) return T(S_STATE_PENDING);
    if (!Backup::Applied(M_BASE)) return T(S_STATE_ORIG);
    return T(S_STATE_XP);
}
}
