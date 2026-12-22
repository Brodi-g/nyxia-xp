// Nyxia XP - punto di ingresso.
//   NyxiaXP.exe                    pannello
//   NyxiaXP.exe /restore           ripristina Windows 11 (chiede conferma)
//   NyxiaXP.exe /agent             guardiano dell'agente (avviato all'accesso): avvia /agent-run e lo fa ripartire
//   NyxiaXP.exe /agent-run         agente in background (barra, menu Start, sfondo animato, finestre affiancate...)
//   NyxiaXP.exe /admin ...         operazioni che richiedono amministratore (icone di cartelle/unita')
//   NyxiaXP.exe /wallpaper-test N  prova dello sfondo animato per N secondi
//   NyxiaXP.exe /selftest          verifica del sistema di backup/ripristino (registro di prova)
#include "luna.h"
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "wtsapi32.lib")
#pragma comment(lib, "powrprof.lib")

static int SelfTest() {
    // prova completa del motore di backup su una chiave di prova: scrive, modifica, ripristina e confronta
    const wchar_t* K = L"Software\\NyxiaXP_Test";
    RegDeleteTreeW(HKEY_CURRENT_USER, K);
    HKEY k; RegCreateKeyExW(HKEY_CURRENT_USER, (std::wstring(K) + L"\\Albero\\Sotto").c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &k, nullptr);
    DWORD v = 42; RegSetValueExW(k, L"Numero", 0, REG_DWORD, (BYTE*)&v, 4);
    const wchar_t* txt = L"originale"; RegSetValueExW(k, L"Testo", 0, REG_SZ, (BYTE*)txt, 20); RegCloseKey(k);
    RegCreateKeyExW(HKEY_CURRENT_USER, K, 0, nullptr, 0, KEY_WRITE, nullptr, &k, nullptr);
    RegSetValueExW(k, L"Esistente", 0, REG_SZ, (BYTE*)L"si", 6); RegCloseKey(k);
    Backup::SetFilePath(Paths::State + L"\\selftest.dat");
    DeleteFileW(Backup::FilePath().c_str());
    Backup::Load();
    Backup::SetString(L"test", HKEY_CURRENT_USER, K, L"Esistente", L"modificato");
    Backup::SetDword(L"test", HKEY_CURRENT_USER, K, L"Nuovo", 7);
    Backup::SetString(L"test", HKEY_CURRENT_USER, K, L"Esistente", L"modificato2");   // seconda scrittura: il backup resta l'originale
    Backup::SaveTree(L"test", HKEY_CURRENT_USER, std::wstring(K) + L"\\Albero");
    RegDeleteTreeW(HKEY_CURRENT_USER, (std::wstring(K) + L"\\Albero").c_str());
    RegCreateKeyExW(HKEY_CURRENT_USER, (std::wstring(K) + L"\\Albero\\Intruso").c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &k, nullptr); RegCloseKey(k);
    Backup::SaveKey(L"test", HKEY_CURRENT_USER, std::wstring(K) + L"\\NuovaChiave");
    RegCreateKeyExW(HKEY_CURRENT_USER, (std::wstring(K) + L"\\NuovaChiave").c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &k, nullptr); RegCloseKey(k);
    // ricarica da disco (come dopo un riavvio) e ripristina
    Backup::Load();
    Backup::RestoreModule(L"test");
    int fails = 0;
    std::wstring s; DWORD d;
    if (!RegGetString(HKEY_CURRENT_USER, K, L"Esistente", s) || s != L"si") { fails++; Log(L"selftest: Esistente errato"); }
    if (RegGetDword(HKEY_CURRENT_USER, K, L"Nuovo", d)) { fails++; Log(L"selftest: Nuovo non rimosso"); }
    if (!RegGetDword(HKEY_CURRENT_USER, std::wstring(K) + L"\\Albero\\Sotto", L"Numero", d) || d != 42) { fails++; Log(L"selftest: albero numero"); }
    if (!RegGetString(HKEY_CURRENT_USER, std::wstring(K) + L"\\Albero\\Sotto", L"Testo", s) || s != L"originale") { fails++; Log(L"selftest: albero testo"); }
    if (RegKeyExists(HKEY_CURRENT_USER, std::wstring(K) + L"\\Albero\\Intruso")) { fails++; Log(L"selftest: intruso non rimosso"); }
    if (RegKeyExists(HKEY_CURRENT_USER, std::wstring(K) + L"\\NuovaChiave")) { fails++; Log(L"selftest: chiave nuova non rimossa"); }
    RegDeleteTreeW(HKEY_CURRENT_USER, K); RegDeleteKeyW(HKEY_CURRENT_USER, K);
    DeleteFileW(Backup::FilePath().c_str());
    Log(L"selftest: %s (%d errori)", fails ? L"FALLITO" : L"OK", fails);
    return fails;
}

static LONG WINAPI LogCrash(EXCEPTION_POINTERS* ep) {
    LogException(L"programma", ep);
    CopySkin::EmergencyRestore();
    return EXCEPTION_CONTINUE_SEARCH;
}

// Indurimento del processo: DLL solo da System32, niente immagini da rete o a bassa integrita',
// controlli rigidi sugli handle. La parte amministratore accetta solo DLL firmate Microsoft e
// disattiva i vecchi punti di estensione (AppInit, hook globali di altri programmi).
static void HardenProcess(bool elevatedHelper, bool shellHost) {
    if (shellHost) {
        // finestra delle cartelle: come Esplora risorse carica le estensioni dei programmi installati (voci del
        // tasto destro, anteprime, trascinamento). Molte hanno DLL di supporto nella propria cartella e alcune
        // usano handle in modo impreciso: con le DLL cercate solo in System32 o con i controlli rigidi sugli handle
        // si interromperebbero in silenzio. Restano i blocchi che non toccano il funzionamento.
        PROCESS_MITIGATION_IMAGE_LOAD_POLICY il{}; il.NoRemoteImages = 1; il.NoLowMandatoryLabelImages = 1; il.PreferSystem32Images = 1;
        SetProcessMitigationPolicy(ProcessImageLoadPolicy, &il, sizeof il);
        return;
    }
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    PROCESS_MITIGATION_IMAGE_LOAD_POLICY il{}; il.NoRemoteImages = 1; il.NoLowMandatoryLabelImages = 1; il.PreferSystem32Images = 1;
    SetProcessMitigationPolicy(ProcessImageLoadPolicy, &il, sizeof il);
    PROCESS_MITIGATION_STRICT_HANDLE_CHECK_POLICY sh{}; sh.RaiseExceptionOnInvalidHandleReference = 1; sh.HandleExceptionsPermanentlyEnabled = 1;
    SetProcessMitigationPolicy(ProcessStrictHandleCheckPolicy, &sh, sizeof sh);
    if (elevatedHelper) {
        PROCESS_MITIGATION_EXTENSION_POINT_DISABLE_POLICY ep{}; ep.DisableExtensionPoints = 1;
        SetProcessMitigationPolicy(ProcessExtensionPointDisablePolicy, &ep, sizeof ep);
        PROCESS_MITIGATION_BINARY_SIGNATURE_POLICY bs{}; bs.MicrosoftSignedOnly = 1;
        SetProcessMitigationPolicy(ProcessSignaturePolicy, &bs, sizeof bs);
    }
}

int APIENTRY wWinMain(HINSTANCE, HINSTANCE, LPWSTR, int) {
    SetUnhandledExceptionFilter(LogCrash);
    {
        int ac = 0; LPWSTR* av = CommandLineToArgvW(GetCommandLineW(), &ac);
        bool admin = ac > 1 && !_wcsicmp(av[1], L"/admin");
        bool shellHost = ac > 1 && !_wcsicmp(av[1], L"/explore");
        LocalFree(av);
        HardenProcess(admin, shellHost);
    }
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    INITCOMMONCONTROLSEX ic{ sizeof ic, ICC_STANDARD_CLASSES }; InitCommonControlsEx(&ic);
    Paths::Init();
    int argc = 0; LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::wstring a1 = argc > 1 ? Lower(argv[1]) : L"";
    int rc = 0;
    if (a1 == L"/agent") rc = RunGuardian();          // guardiano: avvia l'agente e lo tiene in vita
    else if (a1 == L"/agent-run") rc = RunAgent();
    else if (a1 == L"/restore") rc = RunPanel(1);
    else if (a1 == L"/apply") rc = RunPanel(2);
    else if (a1 == L"/restore-now") rc = RunPanel(3);
    else if (a1 == L"/admin" && argc >= 5) rc = Theme::AdminMain(argv[2], argv[3], argv[4]);
    else if (a1 == L"/wallpaper-test") rc = LiveWallpaper::RunTest(argc > 2 ? _wtoi(argv[2]) : 15);
    else if (a1 == L"/selftest") rc = SelfTest();
    else if (a1 == L"/explore") rc = XpExplorer::Run(argc > 2 ? argv[2] : L"");
    else if (a1 == L"/logo-import" && argc > 3) {
        // prova dell'adattamento del logo: NyxiaXP.exe /logo-import <file svg/png/jpg> <cartella di uscita>
        std::wstring e;
        rc = Logo::Import(argv[2], e, argv[3]) ? 0 : 1;
        if (rc) Log(L"logo-import: %s", e.c_str());
    }
    else if (a1 == L"/startmenu-test") {
        // apre il menu Start XP (simulando il tasto Windows), lo lascia aperto per N secondi, poi chiude tutto
        GfxInit();
        Paths::Data = Paths::Source + L"\\Dati";
        StartMenu::Start();
        ULONGLONG t0 = GetTickCount64(), end = t0 + 1000ULL * (argc > 2 ? _wtoi(argv[2]) : 10);
        bool sent = false;
        while (GetTickCount64() < end) {
            if (!sent && GetTickCount64() - t0 > 600) {
                INPUT in[2]{}; in[0].type = in[1].type = INPUT_KEYBOARD; in[0].ki.wVk = in[1].ki.wVk = VK_LWIN; in[1].ki.dwFlags = KEYEVENTF_KEYUP;
                SendInput(2, in, sizeof(INPUT)); sent = true;
            }
            MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
            MsgWaitForMultipleObjects(0, nullptr, FALSE, 30, QS_ALLINPUT);
        }
        StartMenu::Stop();
    }
    else if (a1 == L"/copy-test" || a1 == L"/frames-test") {
        // prova isolata di un singolo modulo per N secondi (poi tutto torna com'era)
        GfxInit();
        Config c; c.Load(Paths::ConfigIni());
        Paths::Data = Paths::Source + L"\\Dati";
        if (a1 == L"/copy-test") CopySkin::Start(c); else Frames::Start(c);
        ULONGLONG end = GetTickCount64() + 1000ULL * (argc > 2 ? _wtoi(argv[2]) : 30);
        while (GetTickCount64() < end) {
            MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { if (m.message == WM_QUIT) Log(L"test: WM_QUIT ricevuto"); TranslateMessage(&m); DispatchMessageW(&m); }
            MsgWaitForMultipleObjects(0, nullptr, FALSE, 50, QS_ALLINPUT);
        }
        Log(L"test: fine ciclo, mancano %lld ms", (long long)(end - GetTickCount64()));
        if (a1 == L"/copy-test") CopySkin::Stop(); else Frames::Stop();
        Log(L"test: terminato");
    }
    else rc = RunPanel(0);
    LocalFree(argv);
    CoUninitialize();
    return rc;
}
