// Nyxia XP - utilita' generali
#include "nyx.h"
#include <tlhelp32.h>
#include <psapi.h>
#include <stdarg.h>
#include <stdio.h>

#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "advapi32.lib")

namespace Paths {
std::wstring Exe, ExeDir, Source, Install, State, Data;

static bool HasData(const std::wstring& base) { return DirExists(base + L"\\Dati\\sfondi"); }

void Init() {
    wchar_t buf[MAX_PATH * 2];
    GetModuleFileNameW(nullptr, buf, (DWORD)std::size(buf));
    Exe = buf;
    ExeDir = DirName(Exe);
    Install = ExpandEnv(L"%LOCALAPPDATA%\\NyxiaXP");
    State = Install + L"\\stato";
    // sorgente: la cartella dell'eseguibile se contiene i dati, altrimenti il genitore (cartella build)
    if (HasData(ExeDir)) Source = ExeDir;
    else if (HasData(DirName(ExeDir) + L"\\NyxiaXP")) Source = DirName(ExeDir) + L"\\NyxiaXP";
    else if (HasData(DirName(DirName(ExeDir)) + L"\\NyxiaXP")) Source = DirName(DirName(ExeDir)) + L"\\NyxiaXP";
    else Source = ExeDir;
    Data = HasData(Source) ? Source + L"\\Dati" : Install + L"\\Dati";
}
std::wstring InstallExe() { return Install + L"\\NyxiaXP.exe"; }
std::wstring ConfigIni() { return Install + L"\\config.ini"; }
std::wstring DataOf(const std::wstring& base) { return base + L"\\Dati"; }
std::wstring Ui(const std::wstring& name) { return Data + L"\\ui\\" + name; }
}

std::wstring Fmt(const wchar_t* fmt, ...) {
    wchar_t buf[4096];
    va_list ap; va_start(ap, fmt);
    _vsnwprintf_s(buf, _TRUNCATE, fmt, ap);
    va_end(ap);
    return buf;
}

std::wstring ExpandEnv(const std::wstring& s) {
    wchar_t buf[4096];
    DWORD n = ExpandEnvironmentStringsW(s.c_str(), buf, (DWORD)std::size(buf));
    return (n && n < std::size(buf)) ? std::wstring(buf) : s;
}

std::wstring KnownFolder(REFKNOWNFOLDERID id) {
    PWSTR p = nullptr; std::wstring r;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p))) r = p;
    CoTaskMemFree(p);
    return r;
}

bool FileExists(const std::wstring& p) {
    DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}
bool DirExists(const std::wstring& p) {
    DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}
bool EnsureDir(const std::wstring& p) {
    if (DirExists(p)) return true;
    return SHCreateDirectoryExW(nullptr, p.c_str(), nullptr) == ERROR_SUCCESS || DirExists(p);
}
bool DeleteTree(const std::wstring& p) {
    if (p.size() < 8) return false;                 // protezione: mai percorsi tipo "C:\"
    if (FileExists(p)) { SetFileAttributesW(p.c_str(), FILE_ATTRIBUTE_NORMAL); return DeleteFileW(p.c_str()) != 0; }
    if (!DirExists(p)) return true;
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((p + L"\\*").c_str(), &fd);
    bool ok = true;
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
            std::wstring c = p + L"\\" + fd.cFileName;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) {           // non seguire i collegamenti
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) RemoveDirectoryW(c.c_str()); else DeleteFileW(c.c_str());
            } else if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ok &= DeleteTree(c);
            else { SetFileAttributesW(c.c_str(), FILE_ATTRIBUTE_NORMAL); if (!DeleteFileW(c.c_str())) ok = false; }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    if (!RemoveDirectoryW(p.c_str())) ok = false;
    return ok;
}
bool CopyTree(const std::wstring& from, const std::wstring& to, std::function<void(const std::wstring&)> onFile) {
    if (!EnsureDir(to)) return false;
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((from + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return false;
    bool ok = true;
    do {
        if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
        std::wstring s = from + L"\\" + fd.cFileName, d = to + L"\\" + fd.cFileName;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { ok &= CopyTree(s, d, onFile); continue; }
        // salta i file identici (reinstallazione veloce)
        WIN32_FILE_ATTRIBUTE_DATA da;
        if (GetFileAttributesExW(d.c_str(), GetFileExInfoStandard, &da) &&
            da.nFileSizeLow == fd.nFileSizeLow && da.nFileSizeHigh == fd.nFileSizeHigh &&
            CompareFileTime(&da.ftLastWriteTime, &fd.ftLastWriteTime) == 0) continue;
        if (onFile) onFile(fd.cFileName);
        SetFileAttributesW(d.c_str(), FILE_ATTRIBUTE_NORMAL);
        if (!CopyFileW(s.c_str(), d.c_str(), FALSE)) { ok = false; Log(L"copia fallita %s (%u)", d.c_str(), GetLastError()); }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return ok;
}
std::string ReadFileA(const std::wstring& p) {
    HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return {};
    LARGE_INTEGER sz; GetFileSizeEx(h, &sz);
    std::string s((size_t)sz.QuadPart, '\0'); DWORD rd = 0;
    if (sz.QuadPart) ReadFile(h, &s[0], (DWORD)sz.QuadPart, &rd, nullptr);
    CloseHandle(h); s.resize(rd); return s;
}
bool WriteFileA(const std::wstring& p, const std::string& data) {
    std::wstring tmp = p + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD wr = 0; BOOL ok = WriteFile(h, data.data(), (DWORD)data.size(), &wr, nullptr);
    FlushFileBuffers(h); CloseHandle(h);
    if (!ok || wr != data.size()) { DeleteFileW(tmp.c_str()); return false; }
    return MoveFileExW(tmp.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}
std::string ToUtf8(const std::wstring& s) {
    if (s.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    std::string r(n, '\0'); WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), &r[0], n, nullptr, nullptr); return r;
}
std::wstring FromUtf8(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring r(n, L'\0'); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &r[0], n); return r;
}
std::wstring Hex(const BYTE* p, size_t n) {
    static const wchar_t* d = L"0123456789ABCDEF";
    std::wstring r; r.reserve(n * 2);
    for (size_t i = 0; i < n; i++) { r += d[p[i] >> 4]; r += d[p[i] & 15]; }
    return r;
}
std::vector<BYTE> Unhex(const std::wstring& s) {
    auto v = [](wchar_t c) -> int { return c >= L'0' && c <= L'9' ? c - L'0' : c >= L'A' && c <= L'F' ? c - L'A' + 10 : c >= L'a' && c <= L'f' ? c - L'a' + 10 : 0; };
    std::vector<BYTE> r(s.size() / 2);
    for (size_t i = 0; i < r.size(); i++) r[i] = (BYTE)(v(s[2 * i]) * 16 + v(s[2 * i + 1]));
    return r;
}
std::wstring Trim(const std::wstring& s) {
    size_t a = s.find_first_not_of(L" \t\r\n"), b = s.find_last_not_of(L" \t\r\n");
    return a == std::wstring::npos ? L"" : s.substr(a, b - a + 1);
}
std::wstring Lower(std::wstring s) { CharLowerBuffW(&s[0], (DWORD)s.size()); return s; }
std::wstring PathJoin(const std::wstring& a, const std::wstring& b) {
    if (a.empty()) return b;
    return (a.back() == L'\\' ? a : a + L"\\") + b;
}
std::wstring DirName(const std::wstring& p) { size_t i = p.find_last_of(L"\\/"); return i == std::wstring::npos ? L"" : p.substr(0, i); }
std::wstring FileName(const std::wstring& p) { size_t i = p.find_last_of(L"\\/"); return i == std::wstring::npos ? p : p.substr(i + 1); }

static std::mutex g_logMx;
void Log(const wchar_t* fmt, ...) {
    wchar_t buf[2048];
    va_list ap; va_start(ap, fmt); _vsnwprintf_s(buf, _TRUNCATE, fmt, ap); va_end(ap);
    SYSTEMTIME st; GetLocalTime(&st);
    std::wstring line = Fmt(L"%04d-%02d-%02d %02d:%02d:%02d.%03d [%u] %s\r\n", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, GetCurrentProcessId(), buf);
    OutputDebugStringW(line.c_str());
    std::lock_guard<std::mutex> lk(g_logMx);
    if (Paths::Install.empty()) return;
    EnsureDir(Paths::Install);
    std::wstring path = Paths::Install + L"\\nyxia.log";
    HANDLE h = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    LARGE_INTEGER sz; GetFileSizeEx(h, &sz);
    if (sz.QuadPart > 2 * 1024 * 1024) { CloseHandle(h); DeleteFileW(path.c_str()); h = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, 0, nullptr); if (h == INVALID_HANDLE_VALUE) return; }
    std::string u = ToUtf8(line); DWORD wr; WriteFile(h, u.data(), (DWORD)u.size(), &wr, nullptr); CloseHandle(h);
}

// errore fatale: una riga nel registro senza allocare memoria e senza il lucchetto di Log (il thread che si e'
// fermato potrebbe tenerlo, o la memoria del processo potrebbe essere rovinata)
void LogException(const wchar_t* who, EXCEPTION_POINTERS* ep) {
    static volatile LONG once = 0;
    if (InterlockedExchange(&once, 1) || Paths::Install.empty()) return;
    ULONG_PTR addr = ep && ep->ExceptionRecord ? (ULONG_PTR)ep->ExceptionRecord->ExceptionAddress : 0;
    DWORD code = ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionCode : 0;
    HMODULE mod = nullptr; wchar_t modPath[MAX_PATH] = L"?"; const wchar_t* modName = modPath;
    if (addr && GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)addr, &mod) && mod) {
        GetModuleFileNameW(mod, modPath, MAX_PATH);
        const wchar_t* s = wcsrchr(modPath, L'\\'); if (s) modName = s + 1;
    }
    SYSTEMTIME st; GetLocalTime(&st);
    wchar_t line[512];
    _snwprintf_s(line, _TRUNCATE, L"%04d-%02d-%02d %02d:%02d:%02d.%03d [%u] ERRORE GRAVE %s: codice %08X in %s+%IX (thread %u)\r\n",
        st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, GetCurrentProcessId(), who, code, modName,
        mod ? addr - (ULONG_PTR)mod : addr, GetCurrentThreadId());
    wchar_t path[MAX_PATH + 32];
    if (_snwprintf_s(path, _TRUNCATE, L"%s\\nyxia.log", Paths::Install.c_str()) < 0) return;
    char u[1600]; int n = WideCharToMultiByte(CP_UTF8, 0, line, -1, u, (int)sizeof u, nullptr, nullptr);
    if (n <= 1) return;
    HANDLE h = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD wr; WriteFile(h, u, (DWORD)(n - 1), &wr, nullptr); CloseHandle(h);
}

std::wstring IniGet(const std::wstring& ini, const wchar_t* sec, const wchar_t* key, const wchar_t* def) {
    wchar_t buf[2048]; GetPrivateProfileStringW(sec, key, def, buf, (DWORD)std::size(buf), ini.c_str()); return buf;
}
void IniSet(const std::wstring& ini, const wchar_t* sec, const wchar_t* key, const std::wstring& v) {
    EnsureDir(DirName(ini));
    WritePrivateProfileStringW(sec, key, v.c_str(), ini.c_str());
}

void Config::Load(const std::wstring& ini) {
    auto I = [&](const wchar_t* k, int def) { return _wtoi(IniGet(ini, L"Tema", k, std::to_wstring(def).c_str()).c_str()); };
    wallpaper = I(L"Sfondo", wallpaper);
    taskbar = I(L"Barra", taskbar) != 0; startmenu = I(L"MenuStart", startmenu) != 0;
    frames = I(L"Finestre", frames) != 0; colors = I(L"Colori", colors) != 0; icons = I(L"Icone", icons) != 0;
    cursors = I(L"Puntatori", cursors) != 0; copydlg = I(L"Copia", copydlg) != 0; ctxmenu = I(L"MenuContestuale", ctxmenu) != 0;
    sounds = I(L"Suoni", sounds) != 0;
    msstyles = I(L"StileFinestre", msstyles) != 0; noThumbs = I(L"CartelleSenzaAnteprime", noThumbs) != 0;
    logoXp = I(L"LogoXP", logoXp) != 0;
    xpSearch = I(L"RicercaXP", xpSearch) != 0; wifiIcon = I(L"IconaWifi", wifiIcon) != 0; xpExplorer = I(L"EsploraXP", xpExplorer) != 0; tiling = I(L"Affiancamento", tiling) != 0;
    uiScale = std::clamp(I(L"Dimensione", uiScale), 75, 250); scaleCustom = I(L"DimensionePersonale", scaleCustom) != 0;
    scaleFont = std::clamp(I(L"DimCaratteri", scaleFont), 75, 250); scaleBar = std::clamp(I(L"DimBarra", scaleBar), 75, 250);
    scaleIcons = std::clamp(I(L"DimIcone", scaleIcons), 75, 250); scaleStart = std::clamp(I(L"DimStart", scaleStart), 75, 250);
    auto A = [&](const wchar_t* k, int def) { return _wtoi(IniGet(ini, L"Avanzate", k, std::to_wstring(def).c_str()).c_str()); };
    fps = std::clamp(A(L"FotogrammiSecondo", fps), 5, 144);
    cloudSpeed = std::clamp(A(L"VelocitaNuvole", cloudSpeed), 10, 1000);
    cloudCount = std::clamp(A(L"DensitaNuvole", cloudCount), 0, 300);
    corners = std::clamp(A(L"AngoliFinestre", corners), 0, 3);
    pauseOnFull = A(L"PausaSchermoCoperto", pauseOnFull) != 0;
    copyDetails = A(L"DettagliCopia", copyDetails) != 0;
}
void Config::Save(const std::wstring& ini) const {
    auto S = [&](const wchar_t* k, int v) { IniSet(ini, L"Tema", k, std::to_wstring(v)); };
    S(L"Sfondo", wallpaper); S(L"Barra", taskbar); S(L"MenuStart", startmenu); S(L"Finestre", frames); S(L"Colori", colors);
    S(L"Icone", icons); S(L"Puntatori", cursors); S(L"Copia", copydlg); S(L"MenuContestuale", ctxmenu); S(L"Suoni", sounds);
    S(L"StileFinestre", msstyles); S(L"CartelleSenzaAnteprime", noThumbs); S(L"LogoXP", logoXp); S(L"RicercaXP", xpSearch); S(L"IconaWifi", wifiIcon); S(L"EsploraXP", xpExplorer); S(L"Affiancamento", tiling); S(L"Dimensione", uiScale); S(L"DimensionePersonale", scaleCustom); S(L"DimCaratteri", scaleFont); S(L"DimBarra", scaleBar); S(L"DimIcone", scaleIcons); S(L"DimStart", scaleStart);
    auto A = [&](const wchar_t* k, int v) { IniSet(ini, L"Avanzate", k, std::to_wstring(v)); };
    A(L"FotogrammiSecondo", fps); A(L"VelocitaNuvole", cloudSpeed); A(L"DensitaNuvole", cloudCount);
    A(L"AngoliFinestre", corners); A(L"PausaSchermoCoperto", pauseOnFull); A(L"DettagliCopia", copyDetails);
}

bool IsElevated() {
    HANDLE tok; TOKEN_ELEVATION e{}; DWORD n;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) return false;
    BOOL ok = GetTokenInformation(tok, TokenElevation, &e, sizeof e, &n);
    CloseHandle(tok);
    return ok && e.TokenIsElevated;
}

HANDLE RunAsync(const std::wstring& exe, const std::wstring& args, bool hidden, const wchar_t* env, const wchar_t* cwd, DWORD* pid) {
    std::wstring cmd = L"\"" + exe + L"\"" + (args.empty() ? L"" : L" " + args);
    STARTUPINFOW si{ sizeof si }; PROCESS_INFORMATION pi{};
    si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = hidden ? SW_HIDE : SW_SHOWNORMAL;
    std::vector<wchar_t> c(cmd.begin(), cmd.end()); c.push_back(0);
    if (!CreateProcessW(exe.c_str(), c.data(), nullptr, nullptr, FALSE, CREATE_UNICODE_ENVIRONMENT | (hidden ? CREATE_NO_WINDOW : 0),
                        (LPVOID)env, cwd, &si, &pi)) {
        Log(L"CreateProcess fallito %s (%u)", exe.c_str(), GetLastError());
        return nullptr;
    }
    CloseHandle(pi.hThread);
    if (pid) *pid = pi.dwProcessId;
    return pi.hProcess;
}
DWORD RunWait(const std::wstring& exe, const std::wstring& args, DWORD timeoutMs, bool hidden, const wchar_t* env, const wchar_t* cwd) {
    HANDLE h = RunAsync(exe, args, hidden, env, cwd);
    if (!h) return (DWORD)-1;
    DWORD code = (DWORD)-2;
    if (WaitForSingleObject(h, timeoutMs) == WAIT_OBJECT_0) GetExitCodeProcess(h, &code);
    CloseHandle(h);
    return code;
}
bool RunElevatedWait(const std::wstring& exe, const std::wstring& args, DWORD* exitCode) {
    SHELLEXECUTEINFOW sei{ sizeof sei };
    sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    sei.lpVerb = L"runas"; sei.lpFile = exe.c_str(); sei.lpParameters = args.c_str(); sei.nShow = SW_HIDE;
    if (!ShellExecuteExW(&sei) || !sei.hProcess) return false;
    WaitForSingleObject(sei.hProcess, 120000);
    DWORD code = 1; GetExitCodeProcess(sei.hProcess, &code); CloseHandle(sei.hProcess);
    if (exitCode) *exitCode = code;
    return true;
}
std::wstring ProcessPath(DWORD pid) {
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return L"";
    wchar_t buf[MAX_PATH * 2]; DWORD n = (DWORD)std::size(buf); std::wstring r;
    if (QueryFullProcessImageNameW(h, 0, buf, &n)) r = buf;
    CloseHandle(h); return r;
}
std::wstring ProcessCmdLine(DWORD pid) {
    typedef LONG(NTAPI* QueryInfo)(HANDLE, ULONG, PVOID, ULONG, PULONG);
    static QueryInfo q = (QueryInfo)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationProcess");
    struct UStr { USHORT Length, MaximumLength; PWSTR Buffer; };
    if (!q) return L"";
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return L"";
    std::wstring r; ULONG len = 0;
    q(h, 60 /* ProcessCommandLineInformation */, nullptr, 0, &len);
    if (len >= sizeof(UStr) && len < 65536) {
        std::vector<BYTE> b(len);
        if (q(h, 60, b.data(), len, &len) >= 0) {
            const UStr* u = (const UStr*)b.data();
            if (u->Buffer && (BYTE*)u->Buffer >= b.data() && (BYTE*)u->Buffer + u->Length <= b.data() + b.size()) r.assign(u->Buffer, u->Length / sizeof(wchar_t));
        }
    }
    CloseHandle(h); return r;
}
std::vector<DWORD> FindProcesses(const std::wstring& exeName, const std::wstring& prefix) {
    std::vector<DWORD> r;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return r;
    PROCESSENTRY32W pe{ sizeof pe };
    DWORD mySession = 0; ProcessIdToSessionId(GetCurrentProcessId(), &mySession);
    for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe)) {
        if (_wcsicmp(pe.szExeFile, exeName.c_str())) continue;
        DWORD s = 0; ProcessIdToSessionId(pe.th32ProcessID, &s);
        if (s != mySession) continue;
        if (!prefix.empty()) {
            std::wstring p = Lower(ProcessPath(pe.th32ProcessID));
            if (p.compare(0, prefix.size(), Lower(prefix))) continue;
        }
        r.push_back(pe.th32ProcessID);
    }
    CloseHandle(snap);
    return r;
}
bool KillProcess(DWORD pid, DWORD waitMs) {
    HANDLE h = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pid);
    if (!h) return false;
    TerminateProcess(h, 0);
    bool ok = WaitForSingleObject(h, waitMs) == WAIT_OBJECT_0;
    CloseHandle(h); return ok;
}
struct CloseCtx { DWORD pid; int n; };
bool CloseProcessGracefully(DWORD pid, DWORD waitMs) {
    HANDLE h = OpenProcess(SYNCHRONIZE | PROCESS_TERMINATE, FALSE, pid);
    if (!h) return true;
    CloseCtx ctx{ pid, 0 };
    EnumWindows([](HWND w, LPARAM lp) -> BOOL {
        auto* c = (CloseCtx*)lp; DWORD p; GetWindowThreadProcessId(w, &p);
        if (p == c->pid) { PostMessageW(w, WM_CLOSE, 0, 0); c->n++; }
        return TRUE; }, (LPARAM)&ctx);
    bool ok = WaitForSingleObject(h, waitMs) == WAIT_OBJECT_0;
    if (!ok) { TerminateProcess(h, 0); WaitForSingleObject(h, 3000); }
    CloseHandle(h);
    return ok;
}
bool CreateShortcut(const std::wstring& lnk, const std::wstring& target, const std::wstring& args, const std::wstring& desc, const std::wstring& icon, int iconIdx) {
    IShellLinkW* sl = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&sl)))) return false;
    sl->SetPath(target.c_str()); sl->SetArguments(args.c_str()); sl->SetDescription(desc.c_str());
    sl->SetWorkingDirectory(DirName(target).c_str());
    if (!icon.empty()) sl->SetIconLocation(icon.c_str(), iconIdx);
    IPersistFile* pf = nullptr; bool ok = false;
    if (SUCCEEDED(sl->QueryInterface(IID_PPV_ARGS(&pf)))) { ok = SUCCEEDED(pf->Save(lnk.c_str(), TRUE)); pf->Release(); }
    sl->Release();
    return ok;
}
void BroadcastSettingChange(const wchar_t* area) {
    DWORD_PTR r;
    SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)area, SMTO_ABORTIFHUNG | SMTO_NOTIMEOUTIFNOTHUNG, 3000, &r);
}
UINT DpiFor(HWND h) { UINT d = h ? GetDpiForWindow(h) : GetDpiForSystem(); return d ? d : 96; }
float DpiScaleFor(HWND h) { return DpiFor(h) / 96.0f; }
DWORD WinBuild() {
    typedef LONG(WINAPI * RtlGetVersion_t)(OSVERSIONINFOEXW*);
    OSVERSIONINFOEXW v{ sizeof v };
    auto f = (RtlGetVersion_t)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion");
    if (f) f(&v);
    return v.dwBuildNumber;
}
std::wstring WinVerString() { return Fmt(L"Windows build %u", WinBuild()); }
