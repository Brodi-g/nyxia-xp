// Nyxia XP - agente in background (si avvia all'accesso mentre il tema XP e' attivo).
// Tiene in vita barra XP e menu Start XP, anima lo sfondo, colora le barre del titolo e
// sostituisce la finestra di copia. Consumo minimo: dorme sugli eventi di sistema.
#include "luna.h"
#include "i18n.h"
#include <mmsystem.h>
#include <wtsapi32.h>
#pragma comment(lib, "winmm.lib")

namespace Theme { void WallpaperEngineControl(const wchar_t* cmd); std::wstring OpenShellExe(); }

static Config g_cfg;
static HWND g_wnd = nullptr;
static UINT WM_TASKBARCREATED = 0;
static NOTIFYICONDATAW g_nid{};
static bool g_quitting = false;

struct Child {
    std::wstring exe, args, name;
    bool dotnet = false;
    HANDLE proc = nullptr; DWORD pid = 0;
    std::vector<ULONGLONG> restarts;
};
static Child g_bar;

static std::wstring Comp() { return Paths::Install + L"\\Componenti"; }

static std::vector<wchar_t> EnvWithDotnet() {
    // ambiente corrente + runtime .NET privato (nessuna installazione di sistema)
    std::map<std::wstring, std::wstring, std::less<>> env;
    std::vector<std::pair<std::wstring, std::wstring>> order;
    wchar_t* block = GetEnvironmentStringsW();
    for (wchar_t* p = block; *p; p += wcslen(p) + 1) {
        std::wstring kv = p; size_t eq = kv.find(L'=', 1);
        if (eq == std::wstring::npos) continue;
        order.push_back({ kv.substr(0, eq), kv.substr(eq + 1) });
    }
    FreeEnvironmentStringsW(block);
    std::wstring root = Comp() + L"\\dotnet", cache = Comp() + L"\\RetroBar\\cache";
    EnsureDir(cache);
    auto setv = [&](const std::wstring& k, const std::wstring& v) {
        for (auto& e : order) if (!_wcsicmp(e.first.c_str(), k.c_str())) { e.second = v; return; }
        order.push_back({ k, v });
    };
    setv(L"DOTNET_ROOT", root); setv(L"DOTNET_ROOT_X64", root); setv(L"DOTNET_BUNDLE_EXTRACT_BASE_DIR", cache);
    setv(L"DOTNET_CLI_TELEMETRY_OPTOUT", L"1");
    std::sort(order.begin(), order.end(), [](auto& a, auto& b) { return _wcsicmp(a.first.c_str(), b.first.c_str()) < 0; });
    std::vector<wchar_t> out;
    for (auto& e : order) { std::wstring s = e.first + L"=" + e.second; out.insert(out.end(), s.begin(), s.end()); out.push_back(0); }
    out.push_back(0);
    return out;
}

static bool Alive(Child& c) {
    if (!c.proc) return false;
    if (WaitForSingleObject(c.proc, 0) == WAIT_TIMEOUT) return true;
    CloseHandle(c.proc); c.proc = nullptr; c.pid = 0; return false;
}
static void Launch(Child& c) {
    if (Alive(c) || !FileExists(c.exe)) return;
    // gia' in esecuzione (per esempio dopo un riavvio dell'agente)? adotta il processo
    auto running = FindProcesses(FileName(c.exe), DirName(c.exe));
    if (!running.empty()) { c.pid = running[0]; c.proc = OpenProcess(SYNCHRONIZE | PROCESS_TERMINATE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, c.pid); return; }
    ULONGLONG now = GetTickCount64();
    c.restarts.erase(std::remove_if(c.restarts.begin(), c.restarts.end(), [&](ULONGLONG t) { return now - t > 10 * 60 * 1000; }), c.restarts.end());
    if (c.restarts.size() >= 5) {                           // si arresta da solo di continuo: non insistere
        // sicurezza: la barra di Windows 11 torna visibile, cosi' non si resta mai senza barra
        if (c.dotnet) {
            for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, L"Shell_TrayWnd", nullptr));) ShowWindow(w, SW_SHOWNA);
            for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, L"Shell_SecondaryTrayWnd", nullptr));) ShowWindow(w, SW_SHOWNA);
        }
        return;
    }
    c.restarts.push_back(now);
    std::vector<wchar_t> env; if (c.dotnet) env = EnvWithDotnet();
    c.proc = RunAsync(c.exe, c.args, false, c.dotnet ? env.data() : nullptr, DirName(c.exe).c_str(), &c.pid);
    Log(L"agente: avviato %s (pid %u)", c.name.c_str(), c.pid);
}
static void StopChild(Child& c, bool openShell) {
    if (openShell && FileExists(c.exe) && Lower(c.exe).find(Lower(Paths::Install)) == 0) RunWait(c.exe, L"-exit", 6000);
    for (DWORD pid : FindProcesses(FileName(c.exe), Paths::Install)) CloseProcessGracefully(pid, 4000);
    if (c.proc) { CloseHandle(c.proc); c.proc = nullptr; c.pid = 0; }
}

static void Supervise() {
    if (g_quitting) return;
    if (!FindWindowW(L"Shell_TrayWnd", nullptr) && !FindWindowW(L"Progman", nullptr)) return;     // Esplora risorse non pronto
    if (g_cfg.taskbar) Launch(g_bar);

}

static void SuppressWallpaperEngine() {
    if (g_cfg.wallpaper == 2) return;
    // Wallpaper Engine disegna nello stesso livello dello sfondo: mettilo in stop mentre il tema e' attivo
    bool weVisible = false;
    HWND progman = FindWindowW(L"Progman", nullptr);
    std::vector<HWND> layers;
    if (progman) { layers.push_back(progman); for (HWND w = nullptr; (w = FindWindowExW(progman, w, L"WorkerW", nullptr));) layers.push_back(w); }
    for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, L"WorkerW", nullptr));) layers.push_back(w);
    for (HWND l : layers)
        for (const wchar_t* cls : { L"WPEDesktopDX11Window", L"WPEDesktopCEFWindow" })
            for (HWND c = nullptr; (c = FindWindowExW(l, c, cls, nullptr));) if (IsWindowVisible(c)) weVisible = true;
    static ULONGLONG last = 0;
    if (weVisible && GetTickCount64() - last > 60000) { last = GetTickCount64(); Theme::WallpaperEngineControl(L"stop"); Log(L"agente: Wallpaper Engine in stop"); }
    // con il Bliss classico, se un'app di sfondi animati resta attiva, il Bliss viene mostrato sopra di essa
    if (g_cfg.wallpaper == 0 && !LiveWallpaper::Running()) {
        bool thirdParty = weVisible || !FindProcesses(L"Lively.exe").empty();
        if (thirdParty) { Log(L"agente: sfondo animato di terze parti attivo, mostro il Bliss classico sopra"); LiveWallpaper::Start(g_cfg, true); }
    }
}

static void ApplyConfig() {
    g_cfg.Load(Paths::ConfigIni());
    Paths::Data = Paths::Install + L"\\Dati";
    Logo::Use(g_cfg.logoXp);
    g_bar = Child{}; g_bar.name = L"RetroBar"; g_bar.exe = Comp() + L"\\RetroBar\\RetroBar.exe"; g_bar.dotnet = true;
    StartMenu::SetXpSearch(g_cfg.xpSearch);
    StartMenu::SetScale(g_cfg.ScaleStart());
    if (g_cfg.startmenu) StartMenu::Start(); else StartMenu::Stop();
    if (g_cfg.wifiIcon) XpWifi::Start(); else XpWifi::Stop();
    Tiler::Start(g_cfg.tiling);           // sempre attivo per riportare nello schermo le finestre; affiancamento se scelto
    if (g_cfg.frames) Frames::Start(g_cfg); else Frames::Stop();
    if (g_cfg.copydlg) CopySkin::Start(g_cfg); else CopySkin::Stop();
    LiveWallpaper::Stop();
    if (g_cfg.wallpaper == 1) LiveWallpaper::Start(g_cfg);
    Supervise();
}

static void TrayAdd() {
    g_nid = NOTIFYICONDATAW{ sizeof g_nid };
    g_nid.hWnd = g_wnd; g_nid.uID = 1; g_nid.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE; g_nid.uCallbackMessage = WM_APP + 1;
    g_nid.hIcon = (HICON)LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    wcsncpy_s(g_nid.szTip, T(S_TRAY_TIP), _TRUNCATE);
    Shell_NotifyIconW(NIM_ADD, &g_nid);
}
static void TrayMenu() {
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, 1, T(S_TRAY_PANEL));
    if (g_cfg.wallpaper == 1 && LiveWallpaper::Running()) AppendMenuW(m, MF_STRING, 2, LiveWallpaper::Paused() ? T(S_TRAY_ANIM_RESUME) : T(S_TRAY_ANIM_PAUSE));
    AppendMenuW(m, MF_STRING, 3, T(S_TRAY_RESTART));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, 4, (std::wstring(T(S_TRAY_RESTORE)) + L"\tCtrl+Alt+Maiusc+R").c_str());
    SetMenuDefaultItem(m, 1, FALSE);
    POINT p; GetCursorPos(&p);
    SetForegroundWindow(g_wnd);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, p.x, p.y, 0, g_wnd, nullptr);
    DestroyMenu(m);
    switch (cmd) {
    case 1: { HANDLE h = RunAsync(Paths::InstallExe(), L"", false); if (h) CloseHandle(h); break; }
    case 2: LiveWallpaper::SetPaused(!LiveWallpaper::Paused()); break;
    case 3: StopChild(g_bar, false); g_bar.restarts.clear(); StartMenu::Stop(); if (g_cfg.startmenu) StartMenu::Start(); Supervise(); break;
    case 4: { HANDLE h = RunAsync(Paths::InstallExe(), L"/restore", false); if (h) CloseHandle(h); break; }
    }
}

static void Shutdown() {
    if (g_quitting) return;
    g_quitting = true;
    Log(L"agente: chiusura");
    CopySkin::Stop();
    Frames::Stop();
    LiveWallpaper::Stop();
    StartMenu::Stop();
    XpWifi::Stop();
    Tiler::Stop();
    StopChild(g_bar, false);
    Shell_NotifyIconW(NIM_DELETE, &g_nid);
}

static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_TASKBARCREATED && WM_TASKBARCREATED) {
        TrayAdd(); LiveWallpaper::OnExplorerRestart(); Frames::Refresh();
        SetTimer(h, 2, 3000, nullptr);
        return 0;
    }
    switch (m) {
    case WM_TIMER:
        if (w == 1) { Supervise(); SuppressWallpaperEngine(); }
        if (w == 2) { KillTimer(h, 2); Supervise(); }
        return 0;
    case WM_APP + 1:
        if (l == WM_RBUTTONUP || l == WM_CONTEXTMENU) TrayMenu();
        else if (l == WM_LBUTTONDBLCLK) { HANDLE x = RunAsync(Paths::InstallExe(), L"", false); if (x) CloseHandle(x); }
        return 0;
    case WM_HOTKEY: if (w == 77) { HANDLE x = RunAsync(Paths::InstallExe(), L"/restore", false); if (x) CloseHandle(x); } return 0;
    case WM_NYX_RELOAD: ApplyConfig(); return 0;
    case WM_NYX_LOGO:
        // nuovo logo: menu Start e pannelli lo ridisegnano, la barra XP si riavvia per rileggere il tema
        g_cfg.Load(Paths::ConfigIni());
        Logo::Use(g_cfg.logoXp);
        StartMenu::SetScale(g_cfg.ScaleStart());
        Luna::FlushImages(L"logo");
        if (g_cfg.taskbar) { StopChild(g_bar, false); g_bar.restarts.clear(); Supervise(); }
        return 0;
    case WM_NYX_ANIMPAUSE: LiveWallpaper::SetPaused(w == 2 ? !LiveWallpaper::Paused() : w == 1); return 0;
    case WM_NYX_QUIT: SignalAgentStop(); Shutdown(); DestroyWindow(h); return 0;
    case WM_QUERYENDSESSION: return TRUE;
    case WM_ENDSESSION:
        // disconnessione/spegnimento: il tema resta, i processi si chiudono. La barra di Windows torna com'era, cosi'
        // al prossimo accesso c'e' sempre una barra anche nei secondi prima che riparta quella XP.
        if (w) { SignalAgentStop(); CopySkin::EmergencyRestore(); LiveWallpaper::Stop(); if (g_cfg.taskbar) Theme::NativeTaskbarForNextLogon(); }
        return 0;
    case WM_DISPLAYCHANGE: LiveWallpaper::OnDisplayChange(); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

// accesso a Windows avvenuto da pochi minuti (in dubbio: si')
static bool JustLoggedOn() {
    WTSINFOW* wi = nullptr; DWORD n = 0; bool r = true;
    if (WTSQuerySessionInformationW(WTS_CURRENT_SERVER_HANDLE, WTS_CURRENT_SESSION, WTSSessionInfo, (LPWSTR*)&wi, &n) && wi) {
        FILETIME now; GetSystemTimeAsFileTime(&now);
        ULONGLONG t = ((ULONGLONG)now.dwHighDateTime << 32) | now.dwLowDateTime, logon = (ULONGLONG)wi->LogonTime.QuadPart;
        if (logon && t > logon) r = t - logon < 10ULL * 60 * 10000000ULL;
        WTSFreeMemory(wi);
    }
    return r;
}
static LONG WINAPI Crash(EXCEPTION_POINTERS* ep) {
    // in caso di errore imprevisto: una riga nel registro (dove e' successo), niente lasciato "nascosto";
    // poi il guardiano fa ripartire l'agente
    LogException(L"agente", ep);
    CopySkin::EmergencyRestore();
    Frames::ResetAll();
    return EXCEPTION_CONTINUE_SEARCH;
}

// ======================================================================== guardiano
// "/agent" (attivita' pianificata all'accesso, chiave Run, pannello) avvia questo processo minimo, che avvia l'agente
// vero ("/agent-run") e lo tiene in vita. Prima, se l'agente si arrestava per un errore, sfondo animato, finestre
// affiancate, menu Start XP e finestra di copia sparivano fino al riavvio successivo (visto: 5 giorni).
//  - l'agente si chiude per un errore -> riparte subito (con pause crescenti se continua a chiudersi);
//  - l'agente non risponde da 2 minuti -> si chiude e riparte;
//  - l'agente si chiude apposta (codice 0, oppure NYX_STOP_EVENT: ripristino, aggiornamento, fine sessione) -> il
//    guardiano si chiude con lui.
void SignalAgentStop() {
    HANDLE e = OpenEventW(EVENT_MODIFY_STATE, FALSE, NYX_STOP_EVENT);
    if (e) { SetEvent(e); CloseHandle(e); }
}
static bool SessionEnding() { return GetSystemMetrics(SM_SHUTTINGDOWN) != 0; }
static HWND AgentWindowOf(DWORD pid) {
    for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, NYX_AGENT_CLASS, nullptr));) {
        DWORD p = 0; GetWindowThreadProcessId(w, &p);
        if (p == pid) return w;
    }
    return nullptr;
}
int RunGuardian() {
    HANDLE mx = CreateMutexW(nullptr, TRUE, NYX_GUARD_MUTEX);
    if (!mx || GetLastError() == ERROR_ALREADY_EXISTS) { if (mx) CloseHandle(mx); return 0; }   // c'e' gia' un guardiano
    HANDLE stop = CreateEventW(nullptr, TRUE, FALSE, NYX_STOP_EVENT);
    if (stop) ResetEvent(stop);
    auto stopped = [&](DWORD ms) { return (stop && WaitForSingleObject(stop, ms) == WAIT_OBJECT_0) || SessionEnding(); };
    std::vector<ULONGLONG> fails;
    int rc = 0;
    for (;;) {
        // sempre il programma installato: dopo un aggiornamento riparte la versione nuova
        std::wstring exe = Paths::InstallExe();
        if (!FileExists(exe)) { wchar_t me[MAX_PATH]; GetModuleFileNameW(nullptr, me, MAX_PATH); exe = me; }
        DWORD pid = 0;
        HANDLE h = RunAsync(exe, L"/agent-run", false, nullptr, Paths::Install.c_str(), &pid);
        if (!h) { Log(L"guardiano: l'agente non parte"); rc = 1; break; }
        bool quit = false; int hung = 0; ULONGLONG hungSince = 0;
        for (;;) {
            HANDLE w[2] = { h, stop };
            DWORD r = WaitForMultipleObjects(stop ? 2 : 1, w, FALSE, 10000);
            if (r == WAIT_OBJECT_0) break;                                     // agente chiuso
            if (r == WAIT_OBJECT_0 + 1) { WaitForSingleObject(h, 20000); quit = true; break; }   // chiusura voluta
            // controllo di vita: la finestra dell'agente risponde? (manca durante l'avvio, che aspetta la barra di Windows)
            HWND aw = AgentWindowOf(pid);
            DWORD_PTR res = 0;
            if (!aw || SendMessageTimeoutW(aw, WM_NULL, 0, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 5000, &res)) { hung = 0; continue; }
            if (!hung++) hungSince = GetTickCount64();
            // bloccato da 2 minuti di fila (almeno 6 controlli falliti: un risveglio dalla sospensione non basta)
            if (hung >= 6 && GetTickCount64() - hungSince >= 110000 && !SessionEnding()) {
                Log(L"guardiano: l'agente non risponde da 2 minuti, lo riavvio");
                TerminateProcess(h, 0xDEAD0001); WaitForSingleObject(h, 5000);
                break;
            }
        }
        DWORD code = 0; GetExitCodeProcess(h, &code); CloseHandle(h);
        if (quit || code == 0 || stopped(1500)) break;                       // chiusura voluta / fine sessione
        ULONGLONG now = GetTickCount64();
        fails.erase(std::remove_if(fails.begin(), fails.end(), [&](ULONGLONG t) { return now - t > 10 * 60 * 1000; }), fails.end());
        fails.push_back(now);
        static const DWORD pause[] = { 0, 3000, 15000, 60000, 300000 };     // si chiude di continuo: non insistere a raffica
        DWORD p = pause[std::min<size_t>(fails.size() - 1, std::size(pause) - 1)];
        Log(L"guardiano: l'agente si e' chiuso per un errore (codice %08X), riparte%s", code, p ? Fmt(L" fra %u secondi", p / 1000).c_str() : L" subito");
        if (p && stopped(p)) break;
    }
    if (stop) CloseHandle(stop);
    CloseHandle(mx);
    return rc;
}

int RunAgent() {
    HANDLE mx = CreateMutexW(nullptr, TRUE, L"NyxiaXP.Agent");
    if (GetLastError() == ERROR_ALREADY_EXISTS) return 0;                     // un solo agente alla volta
    SetUnhandledExceptionFilter(Crash);
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
    GfxInit();
    // all'accesso aspetta che il desktop sia pronto
    for (int i = 0; i < 120 && !FindWindowW(L"Shell_TrayWnd", nullptr); i++) Sleep(500);
    WM_TASKBARCREATED = RegisterWindowMessageW(L"TaskbarCreated");
    WNDCLASSEXW wc{ sizeof wc }; wc.lpfnWndProc = WndProc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = NYX_AGENT_CLASS;
    RegisterClassExW(&wc);
    g_wnd = CreateWindowExW(WS_EX_TOOLWINDOW, NYX_AGENT_CLASS, L"Nyxia XP Agente", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    ChangeWindowMessageFilterEx(g_wnd, WM_TASKBARCREATED, MSGFLT_ALLOW, nullptr);
    ChangeWindowMessageFilterEx(g_wnd, WM_NYX_QUIT, MSGFLT_ALLOW, nullptr);
    ChangeWindowMessageFilterEx(g_wnd, WM_NYX_RELOAD, MSGFLT_ALLOW, nullptr);
    ChangeWindowMessageFilterEx(g_wnd, WM_NYX_LOGO, MSGFLT_ALLOW, nullptr);
    Log(L"agente: avvio %s", WinVerString().c_str());
    TrayAdd();
    RegisterHotKey(g_wnd, 77, MOD_CONTROL | MOD_ALT | MOD_SHIFT | MOD_NOREPEAT, 'R');
    if (FindProcesses(L"RetroBar.exe", Paths::Install).empty()) Theme::UpgradeBarSettings();   // prima che parta la barra
    Theme::UpgradeThumbs();
    ApplyConfig();
    // suono di avvio di Windows XP all'accesso (modulo Suoni attivo e file presente): non quando l'agente riparte
    // a sessione gia' aperta (aggiornamento, pannello), dove suonerebbe a sorpresa
    if (g_cfg.sounds && JustLoggedOn()) {
        std::wstring snd = Paths::Install + L"\\Dati\\suoni\\avvio.wav";
        if (FileExists(snd)) PlaySoundW(snd.c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
    }
    Theme::CheckMsstyles();          // sempre: se un tema di terze parti e' rimasto attivo dove non e' sicuro, torna quello di Windows
    Theme::CleanOldExes();           // copie del programma messe da parte durante un aggiornamento, ora libere
    // avvio immediato al prossimo accesso (anche per chi aveva applicato il tema con una versione precedente)
    std::thread([] { Theme::InstallLogonTask(); }).detach();
    SetTimer(g_wnd, 1, 5000, nullptr);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    Shutdown();
    CloseHandle(mx);
    return 0;
}
