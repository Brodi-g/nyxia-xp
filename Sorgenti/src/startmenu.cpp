// Nyxia XP - menu Start di Windows XP (Luna), disegnato interamente in codice.
//
// * Si apre con il tasto Windows, Ctrl+Esc o il pulsante "start" della barra XP (RetroBar), senza
//   iniettare nulla in Esplora risorse: un hook di tastiera a basso livello intercetta solo la pressione
//   isolata del tasto Windows (le combinazioni Win+E, Win+R, ... restano di Windows). Se l'agente si
//   blocca, Windows rimuove l'hook da solo e il tasto Windows torna normale.
// * Contenuti reali: programmi piu' usati (dati di Windows), browser e posta predefiniti, tutti i
//   programmi del menu Start e le app di Windows, documenti recenti.
// * "Disconnetti" e "Spegni computer" mostrano le finestre di XP (con lo schermo che sfuma in grigio)
//   e usano le funzioni ufficiali di Windows.
#include "luna.h"
#include "i18n.h"
#include <shobjidl.h>
#include <powrprof.h>
#define SECURITY_WIN32
#include <security.h>
#include <secext.h>
#include <sddl.h>
#include <shellscalingapi.h>
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "powrprof.lib")
#pragma comment(lib, "secur32.lib")
#pragma comment(lib, "version.lib")

using namespace Gdiplus;

namespace StartMenu {

static const ULONG_PTR NYX_INPUT_TAG = 0x4E595849;          // "NYXI": input sintetico generato da noi
static HHOOK g_kbd = nullptr;
static HHOOK g_mouse = nullptr;      // attivo solo a menu aperto: un clic fuori lo chiude
static HWND g_owner = nullptr;                              // "OpenShell.COwnerWindow": RetroBar usa il tasto Windows
static HWND g_menu = nullptr;
static HWND g_msg = nullptr;
static bool g_winDown = false, g_winCombo = false;
static ULONGLONG g_lastClose = 0;
#define WM_SM_TOGGLE (WM_APP + 300)
#define WM_SM_RESULTS (WM_APP + 302)  // risultati della ricerca nel menu Start (lParam: SmResults*)
#define WM_SM_SEARCH (WM_APP + 301)   // apre la ricerca XP (wParam: primo carattere digitato)
static bool g_xpSearch = true;
static float g_scale = 1.0f;          // dimensione elementi scelta nel pannello         // ricerca in stile XP al posto di quella di Windows 11
static DWORD g_swallowVk = 0;          // tasto della combinazione Win+S / Win+F gia' gestito da noi

// ------------------------------------------------------------------ icone della shell (nitide a ogni DPI)
static std::map<std::wstring, Bitmap*> g_icons;
static Bitmap* ShellIcon(const std::wstring& parse, int px) {
    std::wstring key = parse + L"|" + std::to_wstring(px);
    auto it = g_icons.find(key); if (it != g_icons.end()) return it->second;
    Bitmap* out = nullptr;
    IShellItemImageFactory* f = nullptr;
    if (SUCCEEDED(SHCreateItemFromParsingName(parse.c_str(), nullptr, IID_PPV_ARGS(&f))) && f) {
        HBITMAP hb = nullptr;
        if (SUCCEEDED(f->GetImage(SIZE{ px, px }, SIIGBF_ICONONLY | SIIGBF_BIGGERSIZEOK, &hb)) && hb) {
            BITMAP bm{}; GetObjectW(hb, sizeof bm, &bm);
            if (bm.bmBitsPixel == 32 && bm.bmBits) {
                out = new Bitmap(bm.bmWidth, bm.bmHeight, PixelFormat32bppPARGB);
                BitmapData bd; Rect r(0, 0, bm.bmWidth, bm.bmHeight);
                if (out->LockBits(&r, ImageLockModeWrite, PixelFormat32bppPARGB, &bd) == Ok) {
                    for (int y = 0; y < bm.bmHeight; y++) {
                        const BYTE* src = (const BYTE*)bm.bmBits + (bm.bmHeight - 1 - y) * bm.bmWidthBytes;   // DIB dal basso
                        BYTE* dst = (BYTE*)bd.Scan0 + y * bd.Stride;
                        for (int x = 0; x < bm.bmWidth; x++) {
                            BYTE a = src[x * 4 + 3];
                            dst[x * 4 + 0] = (BYTE)(src[x * 4 + 0] * a / 255); dst[x * 4 + 1] = (BYTE)(src[x * 4 + 1] * a / 255);
                            dst[x * 4 + 2] = (BYTE)(src[x * 4 + 2] * a / 255); dst[x * 4 + 3] = a;
                        }
                    }
                    out->UnlockBits(&bd);
                }
            }
            DeleteObject(hb);
        }
        f->Release();
    }
    g_icons[key] = out;
    return out;
}

// ------------------------------------------------------------------ voci
struct Item {
    std::wstring name, sub, target, args, icon;   // icon: nome immagine XP (Dati\ui) oppure percorso shell
    bool bold = false, submenu = false, sep = false, shellIcon = false, header = false;
    int kind = 0;                                   // 0 avvia, 1 tutti i programmi, 2 recenti, 10+ azioni speciali
    std::vector<Item> children;                     // per le cartelle di "Tutti i programmi"
};
enum { K_RUN = 0, K_ALLPROGS = 1, K_RECENT = 2, K_SEARCH = 10, K_LOGOFF = 11, K_SHUTDOWN = 12, K_FOLDER = 13 };

static std::wstring ExeDescription(const std::wstring& exe) {
    DWORD h = 0, n = GetFileVersionInfoSizeW(exe.c_str(), &h);
    if (n) {
        std::vector<BYTE> b(n);
        if (GetFileVersionInfoW(exe.c_str(), 0, n, b.data())) {
            struct LC { WORD l, c; }* tr = nullptr; UINT tl = 0;
            if (VerQueryValueW(b.data(), L"\\VarFileInfo\\Translation", (void**)&tr, &tl) && tl >= sizeof(LC)) {
                wchar_t* d = nullptr; UINT dl = 0;
                if (VerQueryValueW(b.data(), Fmt(L"\\StringFileInfo\\%04x%04x\\FileDescription", tr->l, tr->c).c_str(), (void**)&d, &dl) && dl > 1) return d;
            }
        }
    }
    std::wstring f = FileName(exe); size_t dot = f.rfind(L'.'); return dot == std::wstring::npos ? f : f.substr(0, dot);
}
static std::wstring Rot13(std::wstring s) {
    for (auto& c : s) { if (c >= L'a' && c <= L'z') c = L'a' + (c - L'a' + 13) % 26; else if (c >= L'A' && c <= L'Z') c = L'A' + (c - L'A' + 13) % 26; }
    return s;
}
// programmi usati di frequente (stessa fonte del menu Start di XP: UserAssist)
static std::vector<Item> Frequent(size_t max) {
    struct E { std::wstring path; DWORD count; };
    std::vector<E> all;
    for (const wchar_t* g : { L"{CEBFF5CD-ACE2-4F4F-9178-9926F41749EA}", L"{F4E57C4B-2036-45F0-A9AB-443BCFE33D9F}" }) {
        HKEY k; std::wstring sub = std::wstring(L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\UserAssist\\") + g + L"\\Count";
        if (RegOpenKeyExW(HKEY_CURRENT_USER, sub.c_str(), 0, KEY_READ, &k) != ERROR_SUCCESS) continue;
        wchar_t name[1024]; static BYTE data[8192];
        for (DWORD i = 0;; i++) {
            DWORD nl = 1024, dl = sizeof data, t;
            LSTATUS st = RegEnumValueW(k, i, name, &nl, nullptr, &t, data, &dl);
            if (st == ERROR_NO_MORE_ITEMS) break;
            if (st != ERROR_SUCCESS) continue;                  // voce troppo grande o illeggibile: salta, non fermarti
            if (dl < 16) continue;
            std::wstring n = Rot13(name);
            DWORD count = *(DWORD*)(data + 4);
            if (!count) continue;
            // {GUID cartella nota}\percorso
            if (n.size() > 38 && n[0] == L'{' && n[37] == L'}') {
                GUID id; if (SUCCEEDED(CLSIDFromString(n.substr(0, 38).c_str(), &id))) { std::wstring base = KnownFolder(id); if (!base.empty()) n = base + n.substr(38); }
            }
            all.push_back({ n, count });
        }
        RegCloseKey(k);
    }
    std::sort(all.begin(), all.end(), [](const E& a, const E& b) { return a.count > b.count; });
    std::vector<Item> out; std::set<std::wstring> seen;
    std::wstring self = Lower(Paths::Exe);
    for (auto& e : all) {
        std::wstring l = Lower(e.path);
        bool exe = l.size() > 4 && l.compare(l.size() - 4, 4, L".exe") == 0, lnk = l.size() > 4 && l.compare(l.size() - 4, 4, L".lnk") == 0;
        bool aumid = !exe && !lnk && l.find(L'!') != std::wstring::npos && l.find(L'\\') == std::wstring::npos;
        if (!exe && !lnk && !aumid) continue;
        if ((exe || lnk) && !FileExists(e.path)) continue;
        if (l.find(L"explorer.exe") != std::wstring::npos || l.find(L"rundll32") != std::wstring::npos || l.find(L"nyxiaxp") != std::wstring::npos ||
            l.find(L"uninst") != std::wstring::npos || l.find(L"setup") != std::wstring::npos || l.find(L"\\windows\\system32\\") != std::wstring::npos && l.find(L"notepad") == std::wstring::npos && l.find(L"mspaint") == std::wstring::npos && l.find(L"calc") == std::wstring::npos)
            continue;
        Item it;
        if (aumid) { it.target = L"shell:AppsFolder\\" + e.path; it.icon = it.target; }
        else { it.target = e.path; it.icon = e.path; }
        it.shellIcon = true;
        if (lnk) { std::wstring f = FileName(e.path); it.name = f.substr(0, f.size() - 4); }
        else if (exe) it.name = ExeDescription(e.path);
        else {
            IShellItem* si = nullptr; wchar_t* dn = nullptr;
            if (SUCCEEDED(SHCreateItemFromParsingName(it.target.c_str(), nullptr, IID_PPV_ARGS(&si))) && si) { si->GetDisplayName(SIGDN_NORMALDISPLAY, &dn); si->Release(); }
            if (!dn) continue; it.name = dn; CoTaskMemFree(dn);
        }
        if (it.name.empty() || seen.count(Lower(it.name))) continue;
        seen.insert(Lower(it.name));
        out.push_back(it);
        if (out.size() >= max) break;
    }
    return out;
}
static bool DefaultApp(const wchar_t* proto, std::wstring& exe, std::wstring& friendly) {
    wchar_t b[MAX_PATH * 2]; DWORD n = (DWORD)std::size(b);
    if (FAILED(AssocQueryStringW(ASSOCF_NONE, ASSOCSTR_EXECUTABLE, proto, L"open", b, &n))) return false;
    exe = b; n = (DWORD)std::size(b);
    friendly = SUCCEEDED(AssocQueryStringW(ASSOCF_NONE, ASSOCSTR_FRIENDLYAPPNAME, proto, L"open", b, &n)) ? b : ExeDescription(exe);
    return true;
}
// albero di "Tutti i programmi": menu Start dell'utente + quello comune, cartelle unite per nome
static void Scan(const std::wstring& dir, std::vector<Item>& into) {
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.cFileName[0] == L'.' || (fd.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN)) continue;
        std::wstring p = dir + L"\\" + fd.cFileName, n = fd.cFileName;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            Item* f = nullptr;
            for (auto& x : into) if (x.submenu && !_wcsicmp(x.name.c_str(), n.c_str())) f = &x;
            if (!f) { Item ni; ni.name = n; ni.submenu = true; ni.kind = K_FOLDER; ni.icon = L"sm_programmi"; into.push_back(ni); f = &into.back(); }
            Scan(p, f->children);
        } else {
            std::wstring l = Lower(n);
            if (l == L"desktop.ini") continue;
            size_t dot = n.rfind(L'.');
            Item it; it.name = dot == std::wstring::npos ? n : n.substr(0, dot); it.target = p; it.icon = p; it.shellIcon = true;
            bool dup = false; for (auto& x : into) if (!x.submenu && !_wcsicmp(x.name.c_str(), it.name.c_str())) dup = true;
            if (!dup) into.push_back(it);
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}
static void SortTree(std::vector<Item>& v) {
    std::sort(v.begin(), v.end(), [](const Item& a, const Item& b) {
        if (a.submenu != b.submenu) return a.submenu > b.submenu;          // cartelle prima, come in XP
        return CompareStringEx(LOCALE_NAME_USER_DEFAULT, NORM_IGNORECASE, a.name.c_str(), -1, b.name.c_str(), -1, nullptr, nullptr, 0) == CSTR_LESS_THAN; });
    for (auto& x : v) if (x.submenu) SortTree(x.children);
}
static std::vector<Item> AllPrograms() {
    std::vector<Item> v;
    Scan(KnownFolder(FOLDERID_CommonPrograms), v);
    Scan(KnownFolder(FOLDERID_Programs), v);
    // app di Windows (Store e sistema), raggiungibili come in Windows 11
    Item apps; apps.name = T(S_SM_APPS); apps.submenu = true; apps.kind = K_FOLDER; apps.icon = L"sm_app";
    IShellItem* af = nullptr;
    if (SUCCEEDED(SHGetKnownFolderItem(FOLDERID_AppsFolder, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(&af))) && af) {
        IEnumShellItems* en = nullptr;
        if (SUCCEEDED(af->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(&en))) && en) {
            IShellItem* si; ULONG got;
            while (en->Next(1, &si, &got) == S_OK) {
                wchar_t* dn = nullptr; wchar_t* pn = nullptr;
                si->GetDisplayName(SIGDN_NORMALDISPLAY, &dn); si->GetDisplayName(SIGDN_PARENTRELATIVEPARSING, &pn);
                if (dn && pn && wcschr(pn, L'!')) {               // solo le app "moderne" (le altre sono gia' nelle cartelle)
                    Item it; it.name = dn; it.target = std::wstring(L"shell:AppsFolder\\") + pn; it.icon = it.target; it.shellIcon = true;
                    apps.children.push_back(it);
                }
                CoTaskMemFree(dn); CoTaskMemFree(pn); si->Release();
            }
            en->Release();
        }
        af->Release();
    }
    SortTree(v);
    SortTree(apps.children);
    if (!apps.children.empty()) v.insert(v.begin(), apps);
    if (v.empty()) { Item e; e.name = T(S_SM_EMPTY); v.push_back(e); }
    return v;
}
static std::vector<Item> Recent() {
    struct F { std::wstring p; FILETIME t; };
    std::vector<F> fs;
    std::wstring dir = KnownFolder(FOLDERID_Recent);
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((dir + L"\\*.lnk").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) { do fs.push_back({ dir + L"\\" + fd.cFileName, fd.ftLastWriteTime }); while (FindNextFileW(h, &fd)); FindClose(h); }
    std::sort(fs.begin(), fs.end(), [](const F& a, const F& b) { return CompareFileTime(&a.t, &b.t) > 0; });
    std::vector<Item> v;
    for (auto& f : fs) {
        if (v.size() >= 15) break;
        std::wstring n = FileName(f.p); n = n.substr(0, n.size() - 4);
        Item it; it.name = n; it.target = f.p; it.icon = f.p; it.shellIcon = true; v.push_back(it);
    }
    if (v.empty()) { Item e; e.name = T(S_SM_EMPTY); v.push_back(e); }
    return v;
}

// ------------------------------------------------------------------ azioni
static void Launch(const Item& it) {
    if (it.target.empty()) return;
    if (it.target.rfind(L"shell:", 0) == 0 || it.target.rfind(L"ms-settings:", 0) == 0 || it.target.rfind(L"http", 0) == 0) {
        wchar_t win[MAX_PATH]; GetWindowsDirectoryW(win, MAX_PATH);
        // cartelle (Documenti, Immagini...): "Apri" normale, cosi' si aprono con Esplora risorse XP se e' attivo
        if (it.target.rfind(L"shell:", 0) == 0 && it.target.rfind(L"shell:::", 0) != 0) ShellExecuteW(nullptr, L"open", it.target.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        else if (it.target.rfind(L"shell:", 0) == 0) ShellExecuteW(nullptr, L"open", (std::wstring(win) + L"\\explorer.exe").c_str(), it.target.c_str(), nullptr, SW_SHOWNORMAL);
        else ShellExecuteW(nullptr, L"open", it.target.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return;
    }
    SHELLEXECUTEINFOW sei{ sizeof sei }; sei.fMask = SEE_MASK_FLAG_NO_UI | SEE_MASK_INVOKEIDLIST;
    sei.lpFile = it.target.c_str(); sei.lpParameters = it.args.empty() ? nullptr : it.args.c_str(); sei.nShow = SW_SHOWNORMAL;
    sei.lpDirectory = nullptr;
    ShellExecuteExW(&sei);
}
static void SendKeys(std::initializer_list<WORD> down) {
    std::vector<INPUT> in;
    for (WORD k : down) { INPUT i{}; i.type = INPUT_KEYBOARD; i.ki.wVk = k; i.ki.dwExtraInfo = NYX_INPUT_TAG; in.push_back(i); }
    for (auto it = down.end(); it != down.begin();) { --it; INPUT i{}; i.type = INPUT_KEYBOARD; i.ki.wVk = *it; i.ki.dwFlags = KEYEVENTF_KEYUP; i.ki.dwExtraInfo = NYX_INPUT_TAG; in.push_back(i); }
    SendInput((UINT)in.size(), in.data(), sizeof(INPUT));
}
static void OpenSearch(wchar_t ch = 0) {
    if (g_xpSearch) { PostMessageW(g_msg, WM_SM_SEARCH, ch, 0); return; }
    SendKeys({ VK_LWIN, 'S' });
    if (ch) {
        Sleep(450);
        INPUT in[2]{}; in[0].type = in[1].type = INPUT_KEYBOARD;
        in[0].ki.wScan = ch; in[0].ki.dwFlags = KEYEVENTF_UNICODE; in[0].ki.dwExtraInfo = NYX_INPUT_TAG;
        in[1] = in[0]; in[1].ki.dwFlags |= KEYEVENTF_KEYUP;
        SendInput(2, in, sizeof(INPUT));
    }
}
static bool EnableShutdownPrivilege() {
    HANDLE tok; if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &tok)) return false;
    TOKEN_PRIVILEGES tp{ 1 }; LookupPrivilegeValueW(nullptr, SE_SHUTDOWN_NAME, &tp.Privileges[0].Luid); tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    BOOL ok = AdjustTokenPrivileges(tok, FALSE, &tp, 0, nullptr, nullptr) && GetLastError() == ERROR_SUCCESS;
    CloseHandle(tok); return ok;
}

// ------------------------------------------------------------------ schermo che sfuma in grigio (come XP)
static HWND g_gray = nullptr;
static HBITMAP g_grayColor = nullptr, g_grayBw = nullptr; static int g_grayW = 0, g_grayH = 0, g_grayStep = 0; static RECT g_grayRc{};
static LRESULT CALLBACK GrayProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_TIMER) {
        g_grayStep = std::min(20, g_grayStep + 1);
        HDC sdc = GetDC(nullptr), a = CreateCompatibleDC(sdc), b = CreateCompatibleDC(sdc);
        HGDIOBJ oa = SelectObject(a, g_grayColor), ob = SelectObject(b, g_grayBw);
        HDC wdc = GetDC(h);
        BitBlt(wdc, 0, 0, g_grayW, g_grayH, a, 0, 0, SRCCOPY);
        BLENDFUNCTION bf{ AC_SRC_OVER, 0, (BYTE)(g_grayStep * 255 / 20), 0 };
        GdiAlphaBlend(wdc, 0, 0, g_grayW, g_grayH, b, 0, 0, g_grayW, g_grayH, bf);
        ReleaseDC(h, wdc); SelectObject(a, oa); SelectObject(b, ob); DeleteDC(a); DeleteDC(b); ReleaseDC(nullptr, sdc);
        if (g_grayStep >= 20) KillTimer(h, 1);
        return 0;
    }
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_PAINT) { PAINTSTRUCT ps; BeginPaint(h, &ps); EndPaint(h, &ps); g_grayStep = std::max(0, g_grayStep - 1); SetTimer(h, 1, 60, nullptr); return 0; }
    if (m == WM_SETCURSOR) { SetCursor(LoadCursorW(nullptr, IDC_ARROW)); return TRUE; }
    return DefWindowProcW(h, m, w, l);
}
static void GrayOn() {
    g_grayRc = RECT{ GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN), 0, 0 };
    g_grayW = GetSystemMetrics(SM_CXVIRTUALSCREEN); g_grayH = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    HDC sdc = GetDC(nullptr);
    BITMAPINFO bi{}; bi.bmiHeader = { sizeof(BITMAPINFOHEADER), g_grayW, -g_grayH, 1, 32, BI_RGB };
    void* cb = nullptr; void* gb = nullptr;
    g_grayColor = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, &cb, nullptr, 0);
    g_grayBw = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, &gb, nullptr, 0);
    HDC m = CreateCompatibleDC(sdc); HGDIOBJ o = SelectObject(m, g_grayColor);
    BitBlt(m, 0, 0, g_grayW, g_grayH, sdc, g_grayRc.left, g_grayRc.top, SRCCOPY | CAPTUREBLT);
    SelectObject(m, o); DeleteDC(m); ReleaseDC(nullptr, sdc);
    GdiFlush();
    BYTE* c = (BYTE*)cb; BYTE* g = (BYTE*)gb; size_t n = (size_t)g_grayW * g_grayH;
    for (size_t i = 0; i < n; i++) { BYTE y = (BYTE)((c[i * 4 + 2] * 77 + c[i * 4 + 1] * 150 + c[i * 4] * 29) >> 8); g[i * 4] = g[i * 4 + 1] = g[i * 4 + 2] = y; g[i * 4 + 3] = 255; }
    static bool reg = false;
    if (!reg) { WNDCLASSEXW wc{ sizeof wc }; wc.lpfnWndProc = GrayProc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"NyxiaXP.Gray"; RegisterClassExW(&wc); reg = true; }
    g_grayStep = 0;
    g_gray = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"NyxiaXP.Gray", L"", WS_POPUP, g_grayRc.left, g_grayRc.top, g_grayW, g_grayH, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    ShowWindow(g_gray, SW_SHOWNOACTIVATE);
    SetTimer(g_gray, 1, 60, nullptr);
}
static void GrayOff() {
    if (g_gray) { DestroyWindow(g_gray); g_gray = nullptr; }
    if (g_grayColor) { DeleteObject(g_grayColor); g_grayColor = nullptr; }
    if (g_grayBw) { DeleteObject(g_grayBw); g_grayBw = nullptr; }
}

// ------------------------------------------------------------------ finestre "Disconnetti" / "Spegni computer" di XP
class PowerDlg : public LunaWindow {
public:
    bool shutdown = false; int result = 0; int hot = -1, down = -1; bool shiftHib = false;
    struct Btn { const wchar_t* img; Str text; int id; RECT r; };
    std::vector<Btn> btns;
    // finestra senza cornice: disegno completo come in XP (banda blu scura, centro azzurro, banda inferiore)
    static constexpr int DW = 314, DH = 200;
    HWND h = nullptr; float s = 1;
    static LRESULT CALLBACK Proc(HWND hw, UINT m, WPARAM w, LPARAM l) {
        PowerDlg* d = (PowerDlg*)GetWindowLongPtrW(hw, GWLP_USERDATA);
        if (m == WM_NCCREATE) { d = (PowerDlg*)((CREATESTRUCTW*)l)->lpCreateParams; SetWindowLongPtrW(hw, GWLP_USERDATA, (LONG_PTR)d); d->h = hw; }
        if (!d) return DefWindowProcW(hw, m, w, l);
        switch (m) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(hw, &ps); d->Paint(dc); EndPaint(hw, &ps); return 0; }
        case WM_MOUSEMOVE: { int x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l); int nh = d->HitBtn(x, y); if (nh != d->hot) { d->hot = nh; InvalidateRect(hw, nullptr, FALSE); }
            TRACKMOUSEEVENT t{ sizeof t, TME_LEAVE, hw, 0 }; TrackMouseEvent(&t); return 0; }
        case WM_MOUSELEAVE: d->hot = -1; InvalidateRect(hw, nullptr, FALSE); return 0;
        case WM_LBUTTONDOWN: d->down = d->HitBtn(GET_X_LPARAM(l), GET_Y_LPARAM(l)); SetCapture(hw); InvalidateRect(hw, nullptr, FALSE); return 0;
        case WM_LBUTTONUP: { int b = d->HitBtn(GET_X_LPARAM(l), GET_Y_LPARAM(l)); int was = d->down; d->down = -1; ReleaseCapture(); InvalidateRect(hw, nullptr, FALSE);
            if (b >= 0 && b == was) { d->result = d->btns[b].id; DestroyWindow(hw); } return 0; }
        case WM_KEYDOWN: if (w == VK_ESCAPE) { d->result = 0; DestroyWindow(hw); } if (w == VK_SHIFT && d->shutdown) { d->shiftHib = true; InvalidateRect(hw, nullptr, FALSE); } return 0;
        case WM_KEYUP: if (w == VK_SHIFT && d->shutdown) { d->shiftHib = false; InvalidateRect(hw, nullptr, FALSE); } return 0;
        case WM_ACTIVATE: if (LOWORD(w) == WA_INACTIVE && !d->result) { /* resta aperta come in XP */ } return 0;
        case WM_DESTROY: PostQuitMessage(0); return 0;
        }
        return DefWindowProcW(hw, m, w, l);
    }
    int HitBtn(int x, int y) { for (int i = 0; i < (int)btns.size(); i++) { RECT r = Scale(btns[i].r); if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) return i; } return -1; }
    RECT Scale(RECT r) { return RECT{ (LONG)(r.left * s), (LONG)(r.top * s), (LONG)(r.right * s), (LONG)(r.bottom * s) }; }
    void Paint(HDC hdc) {
        int W = (int)(DW * s), H = (int)(DH * s);
        HDC mem = CreateCompatibleDC(hdc); HBITMAP bmp = CreateCompatibleBitmap(hdc, W, H); HGDIOBJ old = SelectObject(mem, bmp);
        {
            Graphics g(mem); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
            float top = 44 * s, bot = 44 * s;
            SolidBrush tb(Color(255, 0x00, 0x30, 0x9C)); g.FillRectangle(&tb, RectF(0, 0, (REAL)W, top));
            LinearGradientBrush mid(PointF(0, top), PointF(0, H - bot), Color(255, 0x7A, 0x96, 0xDF), Color(255, 0x5A, 0x7E, 0xDC));
            g.FillRectangle(&mid, RectF(0, top, (REAL)W, H - top - bot));
            SolidBrush bb(Color(255, 0x00, 0x30, 0x9C)); g.FillRectangle(&bb, RectF(0, H - bot, (REAL)W, bot));
            // linea chiara sotto il titolo
            LinearGradientBrush ln(PointF(0, 0), PointF((REAL)W, 0), Color(255, 0x5A, 0x7E, 0xDC), Color(255, 0x5A, 0x7E, 0xDC));
            Color lc[] = { Color(255,0x2A,0x52,0xBE), Color(255,0xC7,0xD6,0xF7), Color(255,0x2A,0x52,0xBE) }; float lp[] = { 0, .5f, 1 }; ln.SetInterpolationColors(lc, lp, 3);
            g.FillRectangle(&ln, RectF(0, top, (REAL)W, std::max(1.0f, 1.5f * s)));
            RECT tr{ (LONG)(12 * s), 0, (LONG)(W - 60 * s), (LONG)top };
            Luna::Text(g, T(shutdown ? S_SD_TITLE : S_LO_TITLE), tr, RGB(255, 255, 255), Luna::Font((int)(18 * s), FW_NORMAL, L"Franklin Gothic Medium"), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            int ls = (int)(30 * s);
            Luna::DrawImg(g, Luna::Img(Logo::Name(), ls), W - ls - 12 * s, (top - ls) / 2, (REAL)ls, (REAL)ls);
            for (int i = 0; i < (int)btns.size(); i++) {
                RECT r = Scale(btns[i].r);
                int is = (int)(33 * s);
                float ix = r.left + (r.right - r.left - is) / 2.0f, iy = (float)r.top;
                const wchar_t* img = btns[i].img; Str txt = btns[i].text;
                if (shiftHib && btns[i].id == 1) { img = L"sm_iberna"; txt = S_SD_HIBERNATE; }
                if (hot == i) { SolidBrush glow(Color(70, 255, 255, 255)); g.FillEllipse(&glow, ix - 4 * s, iy - 4 * s, is + 8 * s, is + 8 * s); }
                Luna::DrawImg(g, Luna::Img(img, is), ix + (down == i ? 1 : 0), iy + (down == i ? 1 : 0), (REAL)is, (REAL)is);
                RECT tx{ r.left - (LONG)(10 * s), (LONG)(iy + is + 4 * s), r.right + (LONG)(10 * s), r.bottom + (LONG)(10 * s) };
                Luna::Text(g, T(txt), tx, RGB(255, 255, 255), Luna::Font((int)(11 * s), hot == i ? FW_BOLD : FW_NORMAL), DT_CENTER | DT_TOP | DT_WORDBREAK);
            }
            // pulsante Annulla (stile XP) nella banda inferiore
            RECT cr{ (LONG)(W - 87 * s), (LONG)(H - bot + 11 * s), (LONG)(W - 12 * s), (LONG)(H - bot + 33 * s) };
            Luna::Button(g, RectF((REAL)cr.left, (REAL)cr.top, (REAL)(cr.right - cr.left), (REAL)(cr.bottom - cr.top)), hot == 99 ? 1 : 0, false, true, s);
            Luna::Text(g, T(S_MB_CANCEL), cr, RGB(0, 0, 0), Luna::Font((int)(11 * s)), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        BitBlt(hdc, 0, 0, W, H, mem, 0, 0, SRCCOPY); SelectObject(mem, old); DeleteObject(bmp); DeleteDC(mem);
    }
    int Run() {
        if (shutdown) btns = { { L"sm_standby", S_SD_STANDBY, 1, { 36, 64, 96, 140 } }, { L"sm_spegni", S_SD_OFF, 2, { 127, 64, 187, 140 } }, { L"sm_riavvia", S_SD_RESTART, 3, { 218, 64, 278, 140 } } };
        else btns = { { L"sm_cambia_utente", S_LO_SWITCH, 4, { 60, 64, 140, 140 } }, { L"sm_disconnetti", S_LO_LOGOFF, 5, { 174, 64, 254, 140 } } };
        btns.push_back({ L"", S_MB_CANCEL, 0, { DW - 87, DH - 33, DW - 12, DH - 11 } });
        static bool reg = false;
        if (!reg) { WNDCLASSEXW wc{ sizeof wc }; wc.style = CS_DROPSHADOW; wc.lpfnWndProc = Proc; wc.hInstance = GetModuleHandleW(nullptr); wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.lpszClassName = L"NyxiaXP.Power"; RegisterClassExW(&wc); reg = true; }
        POINT pt; GetCursorPos(&pt);
        HMONITOR mon = MonitorFromPoint(pt, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO mi{ sizeof mi }; GetMonitorInfoW(mon, &mi);
        UINT dx = 96, dy = 96; GetDpiForMonitor(mon, MDT_EFFECTIVE_DPI, &dx, &dy); s = dx / 96.0f;
        int W = (int)(DW * s), H = (int)(DH * s);
        GrayOn();
        HWND hw = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"NyxiaXP.Power", T(shutdown ? S_SD_TITLE : S_LO_TITLE), WS_POPUP,
                                  (mi.rcMonitor.left + mi.rcMonitor.right - W) / 2, (mi.rcMonitor.top + mi.rcMonitor.bottom - H) / 2, W, H, nullptr, nullptr, GetModuleHandleW(nullptr), this);
        DWORD corner = 1; DwmSetWindowAttribute(hw, 33, &corner, sizeof corner);
        ShowWindow(hw, SW_SHOW); SetForegroundWindow(hw);
        MSG m; while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
        GrayOff();
        return result;
    }
};
static void DoPower(bool shutdown) {
    PowerDlg d; d.shutdown = shutdown;
    bool hib = false;
    int r = d.Run();
    hib = d.shiftHib;
    DWORD reason = SHTDN_REASON_MAJOR_OTHER | SHTDN_REASON_MINOR_OTHER | SHTDN_REASON_FLAG_PLANNED;
    // come in XP: suono di chiusura / disconnessione prima di uscire. Si usa l'evento dello schema suoni
    // (impostato dal modulo Suoni): se non c'e' nessun suono assegnato non si sente nulla.
    auto exitSound = [](const wchar_t* ev) { PlaySoundW(ev, nullptr, SND_ALIAS | SND_SYNC | SND_NODEFAULT | SND_SYSTEM); };
    switch (r) {
    case 1: SetSuspendState(hib ? TRUE : FALSE, FALSE, FALSE); break;                       // standby / sospensione
    case 2: exitSound(L"SystemExit"); EnableShutdownPrivilege(); ExitWindowsEx(EWX_SHUTDOWN | EWX_POWEROFF | EWX_HYBRID_SHUTDOWN, reason); break;
    case 3: exitSound(L"SystemExit"); EnableShutdownPrivilege(); ExitWindowsEx(EWX_REBOOT, reason); break;
    case 4: LockWorkStation(); break;                                                       // cambia utente (schermata di Windows)
    case 5: exitSound(L"WindowsLogoff"); ExitWindowsEx(EWX_LOGOFF, reason); break;
    }
}

// ------------------------------------------------------------------ menu a cascata (Tutti i programmi, Documenti recenti)
class SubMenu;
static std::vector<SubMenu*> g_subs;
static void CloseSubsFrom(size_t level);
static void CloseAll();

static constexpr int ITEM_H = 22;
class SubMenu {
public:
    HWND h = nullptr; float s = 1; size_t level = 0;
    std::vector<Item> items; int hot = -1, cols = 1, rows = 0, colW = 0;
    ULONGLONG hoverT = 0; int hoverItem = -1;
    static LRESULT CALLBACK Proc(HWND hw, UINT m, WPARAM w, LPARAM l) {
        SubMenu* sm = (SubMenu*)GetWindowLongPtrW(hw, GWLP_USERDATA);
        if (m == WM_NCCREATE) { sm = (SubMenu*)((CREATESTRUCTW*)l)->lpCreateParams; SetWindowLongPtrW(hw, GWLP_USERDATA, (LONG_PTR)sm); sm->h = hw; }
        if (!sm) return DefWindowProcW(hw, m, w, l);
        return sm->Handle(m, w, l);
    }
    RECT ItemRect(int i) {
        int c = i / rows, r = i % rows;
        return RECT{ (LONG)((c * colW + 1) * s), (LONG)((r * ITEM_H + 2) * s), (LONG)(((c + 1) * colW + 1) * s), (LONG)(((r + 1) * ITEM_H + 2) * s) };
    }
    int Hit(int x, int y) { for (int i = 0; i < (int)items.size(); i++) { RECT r = ItemRect(i); if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) return i; } return -1; }
    void Open(int i);
    LRESULT Handle(UINT m, WPARAM w, LPARAM l) {
        switch (m) {
        case WM_ERASEBKGND: return 1;
        case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
        case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); Paint(dc); EndPaint(h, &ps); return 0; }
        case WM_MOUSEMOVE: {
            int i = Hit(GET_X_LPARAM(l), GET_Y_LPARAM(l));
            if (i != hot) { hot = i; InvalidateRect(h, nullptr, FALSE); hoverItem = i; SetTimer(h, 1, 350, nullptr); }
            return 0; }
        case WM_TIMER: KillTimer(h, 1);
            if (hoverItem >= 0 && hoverItem == hot) { if (items[hot].submenu) Open(hot); else CloseSubsFrom(level + 1); }
            return 0;
        case WM_LBUTTONUP: {
            int i = Hit(GET_X_LPARAM(l), GET_Y_LPARAM(l));
            if (i < 0) return 0;
            if (items[i].submenu) { Open(i); return 0; }
            Item it = items[i]; CloseAll(); Launch(it); return 0; }
        }
        return DefWindowProcW(h, m, w, l);
    }
    void Paint(HDC hdc) {
        RECT rc; GetClientRect(h, &rc); int W = rc.right, H = rc.bottom;
        HDC mem = CreateCompatibleDC(hdc); HBITMAP bmp = CreateCompatibleBitmap(hdc, W, H); HGDIOBJ old = SelectObject(mem, bmp);
        {
            Graphics g(mem); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetInterpolationMode(InterpolationModeHighQualityBicubic); g.SetPixelOffsetMode(PixelOffsetModeHalf);
            SolidBrush bg(Color(255, 255, 255, 255)); g.FillRectangle(&bg, 0, 0, W, H);
            HFONT f = Luna::Font((int)std::lround(11 * s));
            int is = (int)std::lround(16 * s);
            for (int i = 0; i < (int)items.size(); i++) {
                RECT r = ItemRect(i);
                bool hv = (i == hot);
                if (hv) { SolidBrush hb(Color(255, 0x31, 0x6A, 0xC5)); g.FillRectangle(&hb, RectF((REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top))); }
                Bitmap* ic = items[i].shellIcon ? ShellIcon(items[i].icon, is) : Luna::Img(items[i].icon.empty() ? L"sm_programmi" : items[i].icon, is);
                if (ic) Luna::DrawImg(g, ic, r.left + 6 * s, r.top + (r.bottom - r.top - is) / 2.0f, (REAL)is, (REAL)is);
                RECT tr{ (LONG)(r.left + 30 * s), r.top, (LONG)(r.right - 18 * s), r.bottom };
                Luna::Text(g, items[i].name, tr, hv ? RGB(255, 255, 255) : RGB(0, 0, 0), f, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                if (items[i].submenu) {
                    SolidBrush ab(hv ? Color(255, 255, 255, 255) : Color(255, 0, 0, 0));
                    float ax = r.right - 11 * s, ay = (r.top + r.bottom) / 2.0f;
                    PointF tri[] = { PointF(ax, ay - 3.5f * s), PointF(ax + 3.5f * s, ay), PointF(ax, ay + 3.5f * s) }; g.FillPolygon(&ab, tri, 3);
                }
            }
            Pen bd(Color(255, 0xA0, 0xA0, 0xA0), 1); g.DrawRectangle(&bd, 0, 0, W - 1, H - 1);
        }
        BitBlt(hdc, 0, 0, W, H, mem, 0, 0, SRCCOPY); SelectObject(mem, old); DeleteObject(bmp); DeleteDC(mem);
    }
    // upward = true: anchor e' l'angolo in BASSO a sinistra (Tutti i programmi, come in XP: il menu cresce
    // verso l'alto dal pulsante e, se non c'e' spazio, si divide in colonne invece di uscire dallo schermo)
    void Show(POINT anchor, int anchorH, HMONITOR mon, bool upward = false) {
        UINT dx = 96, dy = 96; GetDpiForMonitor(mon, MDT_EFFECTIVE_DPI, &dx, &dy); s = dx / 96.0f * g_scale;
        MONITORINFO mi{ sizeof mi }; GetMonitorInfoW(mon, &mi);
        HFONT f = Luna::Font((int)std::lround(11 * s));
        int maxText = 0; for (auto& it : items) maxText = std::max(maxText, (int)Luna::Measure(it.name, f).cx);
        colW = std::clamp((int)(maxText / s) + 56, 150, 360);
        int availH = upward ? (int)anchor.y - (int)mi.rcWork.top : (int)(mi.rcWork.bottom - mi.rcWork.top);
        int maxRows = std::max(1, (int)((availH / s - 6) / ITEM_H));
        cols = ((int)items.size() + maxRows - 1) / maxRows; rows = ((int)items.size() + cols - 1) / cols;
        int W = (int)((cols * colW + 2) * s), H = (int)((rows * ITEM_H + 4) * s);
        int x = anchor.x, y = upward ? (int)anchor.y - H : (int)anchor.y - (int)(2 * s);
        if (y + H > mi.rcWork.bottom) y = (int)mi.rcWork.bottom - H;
        if (y < mi.rcWork.top) y = (int)mi.rcWork.top;
        if (x + W > mi.rcWork.right) x = upward ? std::max((int)mi.rcWork.left, (int)mi.rcWork.right - W)
                                                : std::max((int)mi.rcWork.left, (int)anchor.x - W - (int)(anchorH));
        static bool reg = false;
        if (!reg) { WNDCLASSEXW wc{ sizeof wc }; wc.style = CS_DROPSHADOW; wc.lpfnWndProc = Proc; wc.hInstance = GetModuleHandleW(nullptr); wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.lpszClassName = L"NyxiaXP.SubMenu"; RegisterClassExW(&wc); reg = true; }
        h = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"NyxiaXP.SubMenu", L"", WS_POPUP, x, y, W, H, g_menu, nullptr, GetModuleHandleW(nullptr), this);
        DWORD corner = 1; DwmSetWindowAttribute(h, 33, &corner, sizeof corner);
        ShowWindow(h, SW_SHOWNOACTIVATE);
    }
};
static void CloseSubsFrom(size_t level) {
    while (g_subs.size() > level) { SubMenu* s = g_subs.back(); g_subs.pop_back(); if (s->h) DestroyWindow(s->h); delete s; }
}
void SubMenu::Open(int i) {
    CloseSubsFrom(level + 1);
    SubMenu* sm = new SubMenu(); sm->level = level + 1; sm->items = items[i].children;
    if (sm->items.empty()) { Item e; e.name = T(S_SM_EMPTY); sm->items.push_back(e); }
    RECT r = ItemRect(i); POINT p{ r.right, r.top }; ClientToScreen(h, &p);
    g_subs.push_back(sm);
    sm->Show(p, (int)((colW) * s), MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST));
}

// ------------------------------------------------------------------ menu principale
class MainMenu {
public:
    float s = 1; HMONITOR mon = nullptr;
    std::vector<Item> left, right;             // colonne
    Item allProgs;
    std::wstring user; Bitmap* userPic = nullptr;
    int hot = -1, hotCol = -1, footerHot = -1;
    static constexpr int MW = 414, HEAD = 64, FOOT = 42, COLW = 194;
    int leftH = 0, rightH = 0, bodyH = 0;
    struct Slot { int col; int idx; RECT r; };
    std::vector<Slot> slots;
    int kbd = -1;
    // ricerca nel menu Start (in stile XP: casella Luna in fondo alla colonna sinistra)
    static constexpr int SEARCHH = 34;
    std::vector<Item> normalLeft;
    Item searchBox;
    std::wstring query;
    unsigned qgen = 0;
    bool caret = true;
    int fixedBody = 0;

    void Build() {
        left.clear(); right.clear(); slots.clear();
        // utente
        wchar_t nm[256]; ULONG n = 256;
        if (GetUserNameExW(NameDisplay, nm, &n) && nm[0]) user = nm; else { DWORD k = 256; GetUserNameW(nm, &k); user = nm; }
        userPic = nullptr;
        {
            // immagine dell'account di Windows (se c'e'), altrimenti una delle immagini utente di XP
            HANDLE tok; DWORD sz = 0; std::wstring sid;
            if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) {
                GetTokenInformation(tok, TokenUser, nullptr, 0, &sz); std::vector<BYTE> b(sz);
                if (GetTokenInformation(tok, TokenUser, b.data(), sz, &sz)) { LPWSTR ss = nullptr; if (ConvertSidToStringSidW(((TOKEN_USER*)b.data())->User.Sid, &ss)) { sid = ss; LocalFree(ss); } }
                CloseHandle(tok);
            }
            std::wstring pic;
            if (!sid.empty()) for (const wchar_t* v : { L"Image192", L"Image96", L"Image208", L"Image240" })
                if (RegGetString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\AccountPicture\\Users\\" + sid, v, pic) && FileExists(pic)) break; else pic.clear();
            // la sagoma grigia predefinita di Windows 11 non e' "XP": in quel caso usa l'immagine utente di XP
            if (!pic.empty() && Lower(pic).find(L"\\programdata\\microsoft\\user account pictures\\") == std::wstring::npos)
                userPic = Luna::ImgFile(pic, (int)(48 * s), (int)(48 * s));
            if (!userPic) userPic = Luna::Img(L"sm_utente", (int)(48 * s));
        }
        // colonna sinistra: Internet, Posta, programmi piu' usati
        std::wstring exe, fr;
        if (DefaultApp(L"http", exe, fr)) { Item it; it.name = T(S_SM_INTERNET); it.sub = fr; it.target = exe; it.icon = exe; it.shellIcon = true; it.bold = true; left.push_back(it); }
        if (DefaultApp(L"mailto", exe, fr)) { Item it; it.name = T(S_SM_EMAIL); it.sub = fr; it.target = L"mailto:"; it.icon = exe; it.shellIcon = true; it.bold = true; left.push_back(it); }
        if (!left.empty()) { Item sp; sp.sep = true; left.push_back(sp); }
        auto freq = Frequent(6);
    if (freq.size() < 6) {
        // completa con le app fissate sulla barra (o se Windows non registra i programmi usati)
        std::wstring pin = KnownFolder(FOLDERID_RoamingAppData) + L"\\Microsoft\\Internet Explorer\\Quick Launch\\User Pinned\\TaskBar";
        WIN32_FIND_DATAW fd; HANDLE fh = FindFirstFileW((pin + L"\\*.lnk").c_str(), &fd);
        if (fh != INVALID_HANDLE_VALUE) {
            do {
                if (freq.size() >= 6) break;
                Item it; std::wstring n = fd.cFileName; it.name = n.substr(0, n.size() - 4); it.target = pin + L"\\" + n; it.icon = it.target; it.shellIcon = true;
                bool dup = false; for (auto& f : freq) if (!_wcsicmp(f.name.c_str(), it.name.c_str())) dup = true;
                for (auto& l2 : left) if (!l2.sub.empty() && Lower(it.name).find(Lower(l2.sub)) != std::wstring::npos) dup = true;
                if (!dup) freq.push_back(it);
            } while (FindNextFileW(fh, &fd));
            FindClose(fh);
        }
    }
    for (auto& it : freq) left.push_back(it);
        allProgs.name = T(S_SM_ALLPROGS); allProgs.kind = K_ALLPROGS; allProgs.bold = true;
        // colonna destra
        auto add = [&](Str t, const wchar_t* icon, const std::wstring& target, bool bold, int kind = K_RUN) { Item it; it.name = T(t); it.icon = icon; it.target = target; it.bold = bold; it.kind = kind; it.submenu = kind == K_RECENT; right.push_back(it); };
        auto sep = [&] { Item it; it.sep = true; right.push_back(it); };
        add(S_SM_DOCS, L"sm_documenti", L"shell:Personal", true);
        add(S_SM_RECENT, L"sm_recenti", L"", true, K_RECENT);
        add(S_SM_PICS, L"sm_immagini", L"shell:My Pictures", true);
        add(S_SM_MUSIC, L"sm_musica", L"shell:My Music", true);
        add(S_SM_PC, L"sm_computer", L"shell:MyComputerFolder", true);
        sep();
        wchar_t sys[MAX_PATH]; GetSystemDirectoryW(sys, MAX_PATH);
        add(S_SM_CONTROL, L"sm_pannello", std::wstring(sys) + L"\\control.exe", false);
        add(S_SM_DEFAULTS, L"sm_predefiniti", L"ms-settings:defaultapps", false);
        add(S_SM_PRINTERS, L"sm_stampanti", L"ms-settings:printers", false);
        sep();
        add(S_SM_HELP, L"sm_guida", L"https://support.microsoft.com/windows", false);
        add(S_SM_SEARCH, L"sm_cerca", L"", false, K_SEARCH);
        add(S_SM_RUN, L"sm_esegui", L"shell:::{2559a1f3-21d7-11d4-bdaf-00c04f60b9f0}", false);
        normalLeft = left;
        searchBox.name = T(S_SM_SEARCHBOX); searchBox.kind = K_SEARCH;
        Layout();
    }
    void Layout() {
        slots.clear();
        int y = HEAD + 2 + 6;
        for (int i = 0; i < (int)left.size(); i++) {
            int hh = left[i].sep ? 9 : left[i].header ? 22 : !query.empty() ? 28 : (!left[i].sub.empty() ? 40 : 36);
            slots.push_back({ 0, i, RECT{ 2, y, COLW, y + hh } }); y += hh;
        }
        leftH = y;
        int ry = HEAD + 2 + 6;
        for (int i = 0; i < (int)right.size(); i++) {
            int hh = right[i].sep ? 9 : 30;
            slots.push_back({ 1, i, RECT{ COLW + 1, ry, MW - 3, ry + hh } }); ry += hh;
        }
        rightH = ry;
        // l'altezza resta quella del menu normale anche mentre si mostrano i risultati
        int bodyBottom = fixedBody ? fixedBody : std::max(leftH + 8 + 36 + SEARCHH, rightH + 6);
        if (!fixedBody) fixedBody = bodyBottom;
        slots.push_back({ 2, 0, RECT{ 2, bodyBottom - 36 - SEARCHH, COLW, bodyBottom - 4 - SEARCHH } });   // Tutti i programmi
        slots.push_back({ 3, 0, RECT{ 8, bodyBottom - SEARCHH + 2, COLW - 8, bodyBottom - 8 } });         // casella di ricerca
        bodyH = bodyBottom;
    }
    int Height() { return bodyH + FOOT; }
    RECT Dev(RECT r) { return RECT{ (LONG)(r.left * s), (LONG)(r.top * s), (LONG)(r.right * s), (LONG)(r.bottom * s) }; }
    RECT FooterBtn(int i) {
        int y = bodyH + 7, w0 = 118, w1 = 158;
        if (i == 0) return RECT{ MW - w1 - w0 - 8, y, MW - w1 - 8, y + 28 };
        return RECT{ MW - w1 - 4, y, MW - 4, y + 28 };
    }
    int HitSlot(int x, int y) {
        for (int i = 0; i < (int)slots.size(); i++) {
            RECT r = Dev(slots[i].r);
            if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) {
                const Item& it = SlotItem(i);
                return (it.sep || it.header) ? -1 : i;
            }
        }
        return -1;
    }
    int HitFooter(int x, int y) { for (int i = 0; i < 2; i++) { RECT r = Dev(FooterBtn(i)); if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) return i; } return -1; }
    Item& SlotItem(int i) { return slots[i].col == 0 ? left[slots[i].idx] : slots[i].col == 1 ? right[slots[i].idx] : slots[i].col == 2 ? allProgs : searchBox; }
    int ResultCapacity() const { return (fixedBody - 36 - SEARCHH - 8) - (HEAD + 8); }
    void ShowResults(const std::vector<XpSearch::Hit>& apps, const std::vector<XpSearch::Hit>& files) {
        left.clear();
        int cap = ResultCapacity(), used = 28;                         // spazio per "Mostra tutti i risultati"
        auto addHeader = [&](Str t) { Item h; h.header = true; h.name = T(t); left.push_back(h); used += 22; };
        auto addHit = [&](const XpSearch::Hit& x) {
            Item it; it.name = x.name; it.shellIcon = true;
            if (x.app) { it.target = L"shell:AppsFolder\\" + x.path; it.icon = it.target; }
            else { it.target = x.path; it.icon = x.path; it.sub = DirName(x.path); }
            left.push_back(it); used += 28;
        };
        size_t na = apps.size(), nf = files.size();
        if (na) { addHeader(S_SM_RES_PROGS); for (size_t i = 0; i < na && used + 28 <= cap - (nf ? 50 : 0); i++) addHit(apps[i]); }
        if (nf) { addHeader(S_SM_RES_FILES); for (size_t i = 0; i < nf && used + 28 <= cap; i++) addHit(files[i]); }
        if (!na && !nf) { Item h; h.header = true; h.name = T(S_SM_RES_NONE); left.push_back(h); }
        Item more; more.name = T(S_SM_RES_ALL); more.kind = K_SEARCH; more.args = query; more.icon = L"sm_cerca"; left.push_back(more);
        Layout();
        hot = -1;
        for (int i = 0; i < (int)slots.size(); i++) if (slots[i].col == 0 && !SlotItem(i).header && !SlotItem(i).sep) { hot = i; break; }
    }
    void OnQuery() {
        caret = true;
        if (query.empty()) { ++qgen; left = normalLeft; Layout(); hot = -1; if (g_menu) { KillTimer(g_menu, 5); InvalidateRect(g_menu, nullptr, FALSE); } return; }
        if (g_menu) { SetTimer(g_menu, 5, 140, nullptr); InvalidateRect(g_menu, nullptr, FALSE); }
    }

    void Paint(HDC hdc) {
        int W = (int)(MW * s), H = (int)(Height() * s);
        HDC mem = CreateCompatibleDC(hdc); HBITMAP bmp = CreateCompatibleBitmap(hdc, W, H); HGDIOBJ old = SelectObject(mem, bmp);
        {
            Graphics g(mem); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetInterpolationMode(InterpolationModeHighQualityBicubic); g.SetPixelOffsetMode(PixelOffsetModeHalf);
            g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
            float hh = HEAD * s, fh = FOOT * s, by = (float)(bodyH * s);
            SolidBrush white(Color(255, 255, 255, 255)); g.FillRectangle(&white, 0, 0, W, H);
            // intestazione blu (angoli superiori arrotondati come XP)
            {
                std::unique_ptr<GraphicsPath> p(Luna::RoundRect(0, 0, (REAL)W, hh + 2, 6 * s, true, false));
                Color c[] = { Color(255,0x1C,0x6B,0xD5), Color(255,0x3A,0x8A,0xEA), Color(255,0x19,0x63,0xD0), Color(255,0x11,0x57,0xC6), Color(255,0x0E,0x4F,0xBC) };
                float pp[] = { 0, .06f, .2f, .85f, 1 };
                Luna::Gradient(g, RectF(0, 0, (REAL)W, hh), c, pp, 5, true, p.get());
                LinearGradientBrush hl(PointF(0, 0), PointF((REAL)W * 0.6f, 0), Color(60, 255, 255, 255), Color(0, 255, 255, 255));
                g.FillRectangle(&hl, RectF(0, 1, (REAL)W, 2 * s));
            }
            // foto utente con cornice bianca
            float px = 6 * s, py = 7 * s, ps = 48 * s;
            std::unique_ptr<GraphicsPath> fr(Luna::RoundRect(px - 2 * s, py - 2 * s, ps + 4 * s, ps + 4 * s, 4 * s));
            SolidBrush shadow(Color(80, 0, 20, 70)); g.TranslateTransform(1.5f * s, 1.5f * s); g.FillPath(&shadow, fr.get()); g.ResetTransform();
            SolidBrush fw(Color(255, 255, 255, 255)); g.FillPath(&fw, fr.get());
            if (userPic) { std::unique_ptr<GraphicsPath> ip(Luna::RoundRect(px, py, ps, ps, 3 * s)); Region o; g.GetClip(&o); g.SetClip(ip.get(), CombineModeIntersect); g.DrawImage(userPic, RectF(px, py, ps, ps)); g.SetClip(&o); }
            RECT ur{ (LONG)(64 * s), 0, (LONG)(W - 8 * s), (LONG)hh };
            HFONT uf = Luna::Font((int)std::lround(15 * s), FW_BOLD, L"Trebuchet MS");
            RECT us = ur; OffsetRect(&us, (int)std::max(1.0f, s), (int)std::max(1.0f, s));
            Luna::Text(g, user, us, RGB(0x0B, 0x2E, 0x83), uf, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            Luna::Text(g, user, ur, RGB(255, 255, 255), uf, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            // linea arancio sotto l'intestazione
            LinearGradientBrush ob(PointF(0, 0), PointF((REAL)W, 0), Color(255, 0, 0, 0), Color(255, 0, 0, 0));
            Color oc[] = { Color(255,0x2F,0x6F,0xDB), Color(255,0xF8,0xA1,0x4B), Color(255,0xF8,0xA1,0x4B), Color(255,0x2F,0x6F,0xDB) }; float op[] = { 0, .35f, .65f, 1 };
            ob.SetInterpolationColors(oc, op, 4); g.FillRectangle(&ob, RectF(0, hh, (REAL)W, 2 * s));
            // colonna destra azzurra
            SolidBrush rb(Color(255, 0xD3, 0xE5, 0xFA)); g.FillRectangle(&rb, RectF(COLW * s, hh + 2 * s, W - COLW * s, by - hh - 2 * s));
            Pen rl(Color(255, 0x95, 0xBD, 0xEE), std::max(1.0f, s)); g.DrawLine(&rl, COLW * s, hh + 2 * s, COLW * s, by);
            // voci
            for (int i = 0; i < (int)slots.size(); i++) {
                Item& it = SlotItem(i); RECT r = Dev(slots[i].r);
                int col = slots[i].col;
                if (it.sep) {
                    float y = (r.top + r.bottom) / 2.0f;
                    LinearGradientBrush sb(PointF((REAL)r.left, 0), PointF((REAL)r.right, 0), Color(0, 0xB0, 0xB0, 0xB0), Color(0, 0xB0, 0xB0, 0xB0));
                    Color scc[] = { Color(0,0xB0,0xB0,0xB0), col == 1 ? Color(255,0xA9,0xC3,0xE9) : Color(255,0xD5,0xD5,0xD5), Color(0,0xB0,0xB0,0xB0) }; float sp[] = { 0, .5f, 1 };
                    sb.SetInterpolationColors(scc, sp, 3); g.FillRectangle(&sb, RectF(r.left + 8 * s, y, r.right - r.left - 16 * s, std::max(1.0f, s)));
                    continue;
                }
                if (it.header) {
                    RECT tr{ (LONG)(r.left + 8 * s), r.top, (LONG)(r.right - 6 * s), r.bottom };
                    Luna::Text(g, it.name, tr, RGB(0x6B, 0x6B, 0x6B), Luna::Font((int)std::lround(10 * s), FW_BOLD), DT_LEFT | DT_BOTTOM | DT_SINGLELINE);
                    LinearGradientBrush lb(PointF((REAL)r.left, 0), PointF((REAL)r.right, 0), Color(255, 0xA9, 0xC3, 0xE9), Color(0, 0xA9, 0xC3, 0xE9));
                    g.FillRectangle(&lb, RectF(r.left + 8 * s, r.bottom - 1 * s, r.right - r.left - 16 * s, std::max(1.0f, s)));
                    continue;
                }
                if (col == 3) {   // casella di ricerca: bianca, bordo Luna, lente e testo
                    float bx = (float)r.left, byy = (float)r.top, bw = (float)(r.right - r.left), bh = (float)(r.bottom - r.top);
                    std::unique_ptr<GraphicsPath> bp(Luna::RoundRect(bx, byy, bw, bh, 3 * s));
                    SolidBrush wb(Color(255, 255, 255, 255)); g.FillPath(&wb, bp.get());
                    Pen bpn(query.empty() ? Color(255, 0x7F, 0x9D, 0xB9) : Color(255, 0x31, 0x6A, 0xC5), std::max(1.0f, s)); g.DrawPath(&bpn, bp.get());
                    int ms = (int)std::lround(16 * s);
                    Luna::DrawImg(g, Luna::Img(L"sm_cerca", ms), bx + 6 * s, byy + (bh - ms) / 2, (REAL)ms, (REAL)ms);
                    RECT tr{ (LONG)(bx + 12 * s + ms), (LONG)byy, (LONG)(bx + bw - 6 * s), (LONG)(byy + bh) };
                    HFONT bf = Luna::Font((int)std::lround(11 * s));
                    if (query.empty()) Luna::Text(g, it.name, tr, RGB(0x8C, 0x8C, 0x8C), Luna::Font((int)std::lround(11 * s), FW_NORMAL, L"Tahoma", true), DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                    else Luna::Text(g, query, tr, RGB(0, 0, 0), bf, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                    if (caret) {
                        SIZE ts = query.empty() ? SIZE{ 0, 0 } : Luna::Measure(query, bf, 0, DT_SINGLELINE | DT_NOPREFIX);
                        float cx = std::min((float)tr.right - 2, tr.left + (float)ts.cx + 1);
                        Pen cp(Color(255, 0, 0, 0), std::max(1.0f, s)); g.DrawLine(&cp, cx, byy + 7 * s, cx, byy + bh - 7 * s);
                    }
                    continue;
                }
                bool hv = (i == hot);
                if (hv) { SolidBrush hb(Color(255, 0x31, 0x6A, 0xC5)); g.FillRectangle(&hb, RectF((REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top))); }
                int is = (int)std::lround((col == 1 ? 24 : (!query.empty() ? 20 : 32)) * s);
                if (col == 2) {   // Tutti i programmi: testo a destra + freccia verde
                    RECT tr{ r.left, r.top, (LONG)(r.right - 46 * s), r.bottom };
                    Luna::Text(g, it.name, tr, hv ? RGB(255, 255, 255) : RGB(0, 0, 0), Luna::Font((int)std::lround(11 * s), FW_BOLD), DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
                    float ax = r.right - 30 * s, ay = (r.top + r.bottom) / 2.0f, ar = 9 * s;
                    LinearGradientBrush gb(PointF(0, ay - ar), PointF(0, ay + ar), Color(255, 0x6B, 0xD5, 0x5A), Color(255, 0x1E, 0x8E, 0x1C));
                    std::unique_ptr<GraphicsPath> gp(Luna::RoundRect(ax - ar, ay - ar, 2 * ar, 2 * ar, 3 * s)); g.FillPath(&gb, gp.get());
                    SolidBrush wt(Color(255, 255, 255, 255)); PointF tri[] = { PointF(ax - 3 * s, ay - 5 * s), PointF(ax + 5 * s, ay), PointF(ax - 3 * s, ay + 5 * s) }; g.FillPolygon(&wt, tri, 3);
                    // separatore sopra
                    LinearGradientBrush sb(PointF((REAL)r.left, 0), PointF((REAL)r.right, 0), Color(0, 0xD5, 0xD5, 0xD5), Color(0, 0xD5, 0xD5, 0xD5));
                    Color scc[] = { Color(0,0xD5,0xD5,0xD5), Color(255,0xD5,0xD5,0xD5), Color(0,0xD5,0xD5,0xD5) }; float sp[] = { 0, .5f, 1 };
                    sb.SetInterpolationColors(scc, sp, 3); g.FillRectangle(&sb, RectF(r.left + 8 * s, r.top - 3 * s, r.right - r.left - 16 * s, std::max(1.0f, s)));
                    continue;
                }
                Bitmap* ic = it.shellIcon ? ShellIcon(it.icon, is) : Luna::Img(it.icon, is);
                if (ic) Luna::DrawImg(g, ic, r.left + 6 * s, r.top + (r.bottom - r.top - is) / 2.0f, (REAL)is, (REAL)is);
                COLORREF tc = hv ? RGB(255, 255, 255) : (col == 1 ? RGB(0x00, 0x13, 0x6B) : RGB(0, 0, 0));
                RECT tr{ (LONG)(r.left + is + 12 * s), r.top, (LONG)(r.right - (it.submenu ? 16 : 4) * s), r.bottom };
                HFONT tf = Luna::Font((int)std::lround(11 * s), it.bold ? FW_BOLD : FW_NORMAL);
                if (!it.sub.empty() && !query.empty()) {   // risultato file: nome e cartella sulla stessa riga
                    Luna::Text(g, it.name, tr, tc, tf, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
                } else if (!it.sub.empty()) {
                    RECT t1 = tr; t1.bottom = (r.top + r.bottom) / 2 + (LONG)(1 * s);
                    RECT t2 = tr; t2.top = t1.bottom - (LONG)(1 * s);
                    Luna::Text(g, it.name, t1, tc, tf, DT_LEFT | DT_BOTTOM | DT_SINGLELINE | DT_END_ELLIPSIS);
                    Luna::Text(g, it.sub, t2, hv ? RGB(255, 255, 255) : RGB(0x80, 0x80, 0x80), Luna::Font((int)std::lround(11 * s)), DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
                } else Luna::Text(g, it.name, tr, tc, tf, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                if (it.submenu) {
                    SolidBrush ab(hv ? Color(255, 255, 255, 255) : Color(255, 0x00, 0x13, 0x6B));
                    float ax = r.right - 10 * s, ay = (r.top + r.bottom) / 2.0f;
                    PointF tri[] = { PointF(ax, ay - 3.5f * s), PointF(ax + 3.5f * s, ay), PointF(ax, ay + 3.5f * s) }; g.FillPolygon(&ab, tri, 3);
                }
            }
            // barra inferiore con Disconnetti / Spegni computer
            {
                Color c[] = { Color(255,0x3A,0x81,0xE5), Color(255,0x1C,0x63,0xD2), Color(255,0x0F,0x55,0xC4), Color(255,0x0B,0x49,0xB3) }; float pp[] = { 0, .1f, .8f, 1 };
                Luna::Gradient(g, RectF(0, by, (REAL)W, fh), c, pp, 4);
                const wchar_t* icons[] = { L"sm_disconnetti", L"sm_spegni" }; Str texts[] = { S_SM_LOGOFF, S_SM_SHUTDOWN };
                for (int i = 0; i < 2; i++) {
                    RECT r = Dev(FooterBtn(i));
                    if (footerHot == i) { std::unique_ptr<GraphicsPath> hp(Luna::RoundRect((REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top), 3 * s)); SolidBrush hb(Color(60, 255, 255, 255)); g.FillPath(&hb, hp.get()); }
                    int is = (int)std::lround(22 * s);
                    Luna::DrawImg(g, Luna::Img(icons[i], is), r.left + 3 * s, r.top + (r.bottom - r.top - is) / 2.0f, (REAL)is, (REAL)is);
                    RECT tr{ (LONG)(r.left + is + 8 * s), r.top, r.right, r.bottom };
                    Luna::Text(g, T(texts[i]), tr, RGB(255, 255, 255), Luna::Font((int)std::lround(11 * s)), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
                }
            }
            Pen bd(Color(255, 0x0A, 0x3E, 0xAF), std::max(1.0f, s));
            std::unique_ptr<GraphicsPath> outline(Luna::RoundRect(0.5f, 0.5f, W - 1.0f, H - 1.0f, 6 * s, true, false));
            g.DrawPath(&bd, outline.get());
        }
        BitBlt(hdc, 0, 0, W, H, mem, 0, 0, SRCCOPY); SelectObject(mem, old); DeleteObject(bmp); DeleteDC(mem);
    }
    void Activate(int slot) {
        Item& it = SlotItem(slot);
        if (it.kind == K_ALLPROGS || it.kind == K_RECENT) {
            CloseSubsFrom(0);
            SubMenu* sm = new SubMenu(); sm->level = 0;
            sm->items = it.kind == K_ALLPROGS ? AllPrograms() : Recent();
            RECT r = Dev(slots[slot].r); POINT p{ it.kind == K_ALLPROGS ? r.right : (LONG)(MW * s), r.top };
            if (it.kind == K_ALLPROGS) { p.x = (LONG)(COLW * s); p.y = r.bottom; }
            ClientToScreen(g_menu, &p);
            g_subs.push_back(sm);
            sm->Show(p, 0, mon, it.kind == K_ALLPROGS);                          // Tutti i programmi: verso l'alto, come in XP
            return;
        }
        if (it.kind == K_SEARCH && it.args.empty()) { caret = true; if (g_menu) InvalidateRect(g_menu, nullptr, FALSE); return; }
        Item copy = it;
        CloseAll();
        if (copy.kind == K_SEARCH) { XpSearch::Open(copy.args); return; }
        Launch(copy);
    }
};
static MainMenu* g_main = nullptr;

static void CloseAll() {
    if (g_mouse) { UnhookWindowsHookEx(g_mouse); g_mouse = nullptr; }
    CloseSubsFrom(0);
    if (g_menu) { HWND h = g_menu; g_menu = nullptr; DestroyWindow(h); g_lastClose = GetTickCount64(); }
    delete g_main; g_main = nullptr;
}

struct SmRes { unsigned gen; std::vector<XpSearch::Hit> apps, files; };   // risultati della ricerca nel menu Start

// clic fuori dal menu (desktop, finestre, barra): chiude come in XP, anche quando Windows non ha dato il fuoco al menu
static LRESULT CALLBACK MouseProc(int code, WPARAM w, LPARAM l) {
    if (code == HC_ACTION && g_menu && (w == WM_LBUTTONDOWN || w == WM_RBUTTONDOWN || w == WM_MBUTTONDOWN || w == WM_XBUTTONDOWN)) {
        POINT pt = ((MSLLHOOKSTRUCT*)l)->pt;
        RECT r; bool inside = GetWindowRect(g_menu, &r) && PtInRect(&r, pt);
        for (auto* sm : g_subs) if (sm->h && GetWindowRect(sm->h, &r) && PtInRect(&r, pt)) inside = true;
        if (!inside) PostMessageW(g_menu, WM_CLOSE, 0, 0);
    }
    return CallNextHookEx(g_mouse, code, w, l);
}

static LRESULT CALLBACK MenuProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    MainMenu* mm = g_main;
    if (!mm) return DefWindowProcW(h, m, w, l);
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); mm->Paint(dc); EndPaint(h, &ps); return 0; }
    case WM_MOUSEMOVE: {
        int x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l);
        int i = mm->HitSlot(x, y), f = mm->HitFooter(x, y);
        if (i != mm->hot || f != mm->footerHot) {
            mm->hot = i; mm->footerHot = f; InvalidateRect(h, nullptr, FALSE);
            SetTimer(h, 2, 400, nullptr);
        }
        TRACKMOUSEEVENT t{ sizeof t, TME_LEAVE, h, 0 }; TrackMouseEvent(&t);
        return 0; }
    case WM_TIMER:
        if (w == 6) { mm->caret = !mm->caret; InvalidateRect(h, nullptr, FALSE); return 0; }
        if (w == 5) {
            KillTimer(h, 5);
            unsigned my = ++mm->qgen; std::wstring q = mm->query; HWND hw = h;
            std::thread([my, q, hw] {
                CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
                SmRes* r = new SmRes{ my, XpSearch::FindApps(q, 8), XpSearch::FindFiles(q, 8) };
                if (!IsWindow(hw) || !PostMessageW(hw, WM_SM_RESULTS, 0, (LPARAM)r)) delete r;
                CoUninitialize();
            }).detach();
            return 0;
        }
        if (w == 2) {
            KillTimer(h, 2);
            if (mm->hot >= 0) { Item& it = mm->SlotItem(mm->hot); if (it.kind == K_ALLPROGS || it.kind == K_RECENT) mm->Activate(mm->hot); else CloseSubsFrom(0); }
        }
        return 0;
    case WM_MOUSELEAVE: if (g_subs.empty()) { mm->hot = -1; mm->footerHot = -1; InvalidateRect(h, nullptr, FALSE); } return 0;
    case WM_LBUTTONUP: {
        int x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l);
        int f = mm->HitFooter(x, y);
        if (f >= 0) { CloseAll(); DoPower(f == 1); return 0; }
        int i = mm->HitSlot(x, y);
        if (i >= 0) mm->Activate(i);
        return 0; }
    case WM_ACTIVATE:
        if (LOWORD(w) == WA_INACTIVE) {
            // chiude quando si clicca altrove (ma non quando si passa ai sottomenu, che non prendono il fuoco)
            HWND other = (HWND)l; wchar_t cls[64] = L""; if (other) GetClassNameW(other, cls, 64);
            if (wcscmp(cls, L"NyxiaXP.SubMenu")) PostMessageW(h, WM_CLOSE, 0, 0);
        }
        return 0;
    case WM_KEYDOWN: {
        if (w == VK_ESCAPE) { if (!g_subs.empty()) CloseSubsFrom(0); else if (!mm->query.empty()) { mm->query.clear(); mm->OnQuery(); } else CloseAll(); return 0; }
        // navigazione da tastiera tra le voci
        std::vector<int> nav; for (int i = 0; i < (int)mm->slots.size(); i++) if (!mm->SlotItem(i).sep && !mm->SlotItem(i).header && mm->slots[i].col != 3) nav.push_back(i);
        int pos = -1; for (int i = 0; i < (int)nav.size(); i++) if (nav[i] == mm->hot) pos = i;
        if (w == VK_DOWN || w == VK_UP) { int n = (int)nav.size(); pos = pos < 0 ? 0 : (pos + (w == VK_DOWN ? 1 : n - 1)) % n; mm->hot = nav[pos]; InvalidateRect(h, nullptr, FALSE); }
        else if (w == VK_RIGHT || w == VK_LEFT) {
            int want = w == VK_RIGHT ? 1 : 0;
            for (int i : nav) if (mm->slots[i].col == want) { mm->hot = i; break; }
            InvalidateRect(h, nullptr, FALSE);
        } else if (w == VK_RETURN && mm->hot >= 0) mm->Activate(mm->hot);
        return 0; }
    case WM_CHAR:
        if (w == 8) { if (!mm->query.empty()) { mm->query.pop_back(); mm->OnQuery(); } }
        else if (w >= 32 && w != 127 && mm->query.size() < 120) { CloseSubsFrom(0); mm->query.push_back((wchar_t)w); mm->OnQuery(); }
        return 0;
    case WM_SM_RESULTS: {
        SmRes* r = (SmRes*)l;
        if (r && r->gen == mm->qgen && !mm->query.empty()) { mm->ShowResults(r->apps, r->files); InvalidateRect(h, nullptr, FALSE); }
        delete r;
        return 0; }
    case WM_LBUTTONDOWN: {
        // clic nel menu fuori da "Tutti i programmi" / "Documenti recenti": chiude i sottomenu aperti (come XP)
        if (!g_subs.empty()) {
            int i = mm->HitSlot(GET_X_LPARAM(l), GET_Y_LPARAM(l));
            if (i < 0 || (mm->SlotItem(i).kind != K_ALLPROGS && mm->SlotItem(i).kind != K_RECENT)) CloseSubsFrom(0);
        }
        return 0; }
    case WM_CLOSE: CloseAll(); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

static void OpenMenu(HMONITOR mon) {
    if (g_menu) { CloseAll(); return; }
    g_main = new MainMenu();
    UINT dx = 96, dy = 96; GetDpiForMonitor(mon, MDT_EFFECTIVE_DPI, &dx, &dy);
    g_main->s = dx / 96.0f * g_scale; g_main->mon = mon;
    g_main->Build();
    MONITORINFO mi{ sizeof mi }; GetMonitorInfoW(mon, &mi);
    int W = (int)(MainMenu::MW * g_main->s), H = (int)(g_main->Height() * g_main->s);
    int x = mi.rcWork.left, y = mi.rcWork.bottom - H;               // sopra il pulsante start, in basso a sinistra
    static bool reg = false;
    // stessa classe del menu di Open-Shell: RetroBar lo riconosce (pulsante start premuto e posizione corretta)
    if (!reg) { WNDCLASSEXW wc{ sizeof wc }; wc.style = CS_DROPSHADOW; wc.lpfnWndProc = MenuProc; wc.hInstance = GetModuleHandleW(nullptr); wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.lpszClassName = L"OpenShell.CMenuContainer"; RegisterClassExW(&wc); reg = true; }
    g_menu = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"OpenShell.CMenuContainer", L"Start", WS_POPUP, x, std::max((int)mi.rcWork.top, y), W, H, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    DWORD corner = 1; DwmSetWindowAttribute(g_menu, 33, &corner, sizeof corner);
    HRGN rg = CreateRoundRectRgn(0, 0, W + 1, H + 1 + (int)(12 * g_main->s), (int)(12 * g_main->s), (int)(12 * g_main->s));
    HRGN rb = CreateRectRgn(0, (int)(6 * g_main->s), W, H); CombineRgn(rg, rg, rb, RGN_OR); DeleteObject(rb); SetWindowRgn(g_menu, rg, FALSE);
    ShowWindow(g_menu, SW_SHOW);
    SetForegroundWindow(g_menu);
    SetFocus(g_menu);
    if (!g_mouse) g_mouse = SetWindowsHookExW(WH_MOUSE_LL, MouseProc, GetModuleHandleW(nullptr), 0);
    SetTimer(g_menu, 6, GetCaretBlinkTime() ? GetCaretBlinkTime() : 530, nullptr);     // cursore lampeggiante nella casella di ricerca
}

// ------------------------------------------------------------------ tasto Windows
static LRESULT CALLBACK KbdProc(int code, WPARAM w, LPARAM l) {
    if (code == HC_ACTION) {
        auto* k = (KBDLLHOOKSTRUCT*)l;
        if (k->dwExtraInfo == NYX_INPUT_TAG) return CallNextHookEx(g_kbd, code, w, l);
        bool down = (w == WM_KEYDOWN || w == WM_SYSKEYDOWN), up = (w == WM_KEYUP || w == WM_SYSKEYUP);
        if (k->vkCode == VK_LWIN || k->vkCode == VK_RWIN) {
            if (down) { if (!g_winDown) { g_winDown = true; g_winCombo = false; } }
            else if (up && g_winDown) {
                g_winDown = false;
                if (!g_winCombo) {
                    // tasto Windows da solo: maschera il menu Start di Windows 11 e apre quello XP
                    INPUT in[2]{}; in[0].type = in[1].type = INPUT_KEYBOARD; in[0].ki.wVk = in[1].ki.wVk = 0xE8;
                    in[1].ki.dwFlags = KEYEVENTF_KEYUP; in[0].ki.dwExtraInfo = in[1].ki.dwExtraInfo = NYX_INPUT_TAG;
                    SendInput(2, in, sizeof(INPUT));
                    PostMessageW(g_msg, WM_SM_TOGGLE, 0, 0);
                }
            }
        } else if (down && g_menu && !g_winDown && !(GetAsyncKeyState(VK_LWIN) & 0x8000) && !(GetAsyncKeyState(VK_RWIN) & 0x8000)) {
            bool ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0, alt = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
            switch (k->vkCode) {
            case VK_ESCAPE: PostMessageW(g_menu, WM_KEYDOWN, VK_ESCAPE, 0); return 1;
            case VK_RETURN: case VK_UP: case VK_DOWN: case VK_LEFT: case VK_RIGHT:
                if (!ctrl && !alt) { PostMessageW(g_menu, WM_KEYDOWN, k->vkCode, 0); return 1; } break;
            case VK_BACK: if (!ctrl && !alt) { PostMessageW(g_menu, WM_CHAR, 8, 0); return 1; } break;
            }
            if (ctrl == alt) {                                     // nessun modificatore, oppure AltGr (Ctrl+Alt) per @ # [ ]
                BYTE ks[256] = {};
                if (GetAsyncKeyState(VK_SHIFT) & 0x8000) ks[VK_SHIFT] = 0x80;
                if (GetKeyState(VK_CAPITAL) & 1) ks[VK_CAPITAL] = 0x01;
                if (ctrl && alt) { ks[VK_CONTROL] = 0x80; ks[VK_MENU] = 0x80; }
                HWND fg = GetForegroundWindow();
                HKL hkl = GetKeyboardLayout(fg ? GetWindowThreadProcessId(fg, nullptr) : 0);
                wchar_t buf[4] = {};
                int n = ToUnicodeEx(k->vkCode, k->scanCode, ks, buf, 4, 0x4, hkl);   // 0x4: non altera lo stato della tastiera
                if (n == 1 && buf[0] >= 32) { PostMessageW(g_menu, WM_CHAR, buf[0], 0); return 1; }
            }
        } else if (up && g_swallowVk == k->vkCode) {
            g_swallowVk = 0; return 1;
        } else if (down) {
            if (g_winDown) g_winCombo = true;
            if (g_winDown && g_xpSearch && (k->vkCode == 'S' || k->vkCode == 'F') &&
                !(GetAsyncKeyState(VK_SHIFT) & 0x8000) && !(GetAsyncKeyState(VK_CONTROL) & 0x8000) && !(GetAsyncKeyState(VK_MENU) & 0x8000)) {
                // solo Win+S / Win+F senza altri tasti: Win+Maiusc+S (cattura schermo) e simili restano di Windows
                // Win+S / Win+F: ricerca XP. Un tasto neutro "spezza" il tasto Windows cosi' non si apre il menu di Windows 11.
                INPUT in[2]{}; in[0].type = in[1].type = INPUT_KEYBOARD; in[0].ki.wVk = in[1].ki.wVk = 0xE8;
                in[1].ki.dwFlags = KEYEVENTF_KEYUP; in[0].ki.dwExtraInfo = in[1].ki.dwExtraInfo = NYX_INPUT_TAG;
                SendInput(2, in, sizeof(INPUT));
                g_swallowVk = k->vkCode;
                PostMessageW(g_msg, WM_SM_SEARCH, 0, 0);
                return 1;
            }
            if (k->vkCode == VK_ESCAPE && (GetAsyncKeyState(VK_CONTROL) & 0x8000) && !g_winDown) { PostMessageW(g_msg, WM_SM_TOGGLE, 0, 0); return 1; }
        }
    }
    return CallNextHookEx(g_kbd, code, w, l);
}
static int LogSeh(EXCEPTION_POINTERS* ep) {
    HMODULE mod = GetModuleHandleW(nullptr);
    Log(L"menu Start: eccezione 0x%08X a RVA 0x%llX", ep->ExceptionRecord->ExceptionCode, (unsigned long long)((BYTE*)ep->ExceptionRecord->ExceptionAddress - (BYTE*)mod));
    return EXCEPTION_EXECUTE_HANDLER;
}
// il puntatore e' sopra una barra XP (RetroBar)?
static bool OverTaskbar(POINT pt) {
    HWND h = WindowFromPoint(pt); if (!h) return false;
    h = GetAncestor(h, GA_ROOT);
    DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
    static DWORD barPid = 0;
    if (pid && pid == barPid) return true;
    if (pid && Lower(FileName(ProcessPath(pid))) == L"retrobar.exe") { barPid = pid; return true; }
    return false;
}
static void SafeOpenMenu(HMONITOR mon) { __try { OpenMenu(mon); } __except (LogSeh(GetExceptionInformation())) {} }
static LRESULT CALLBACK MsgProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_SM_SEARCH) { CloseAll(); XpSearch::Open(w ? std::wstring(1, (wchar_t)w) : std::wstring()); return 0; }
    if (m == WM_SM_TOGGLE) {
        if (g_menu) { CloseAll(); return 0; }
        if (GetTickCount64() - g_lastClose < 250) return 0;          // il clic sul pulsante start appena chiuso non riapre
        POINT pt; GetCursorPos(&pt);
        HWND fg = GetForegroundWindow();
        HMONITOR mon = MonitorFromPoint(pt, MONITOR_DEFAULTTOPRIMARY);
        // pulsante start della barra XP (ce n'e' uno per schermo): il menu si apre sullo schermo del pulsante cliccato.
        // Tasto Windows: sullo schermo della finestra in uso, come Windows.
        if (!OverTaskbar(pt) && !(GetAsyncKeyState(VK_LBUTTON) & 0x8000) && fg) mon = MonitorFromWindow(fg, MONITOR_DEFAULTTOPRIMARY);
        try { SafeOpenMenu(mon); }
        catch (const std::exception& e) { Log(L"menu Start: errore all'apertura (%S)", e.what()); CloseAll(); }
        catch (...) { Log(L"menu Start: errore all'apertura"); CloseAll(); }
        if (!g_menu) Log(L"menu Start: finestra non creata (%u)", GetLastError());
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

void SetXpSearch(bool on) { g_xpSearch = on; }
void SetScale(int percent) { g_scale = std::clamp(percent, 75, 250) / 100.0f; }
void Start() {
    if (g_kbd) return;
    GfxInit();
    WNDCLASSEXW wc{ sizeof wc }; wc.lpfnWndProc = MsgProc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"NyxiaXP.StartMsg";
    RegisterClassExW(&wc);
    g_msg = CreateWindowExW(0, L"NyxiaXP.StartMsg", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
    // RetroBar: se esiste questa finestra, il pulsante start invia il tasto Windows (che intercettiamo noi)
    WNDCLASSEXW oc{ sizeof oc }; oc.lpfnWndProc = DefWindowProcW; oc.hInstance = GetModuleHandleW(nullptr); oc.lpszClassName = L"OpenShell.COwnerWindow";
    RegisterClassExW(&oc);
    g_owner = CreateWindowExW(WS_EX_TOOLWINDOW, L"OpenShell.COwnerWindow", L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    g_kbd = SetWindowsHookExW(WH_KEYBOARD_LL, KbdProc, GetModuleHandleW(nullptr), 0);
    Log(L"menu Start XP attivo (hook %p)", g_kbd);
}
void Stop() {
    CloseAll();
    if (g_kbd) { UnhookWindowsHookEx(g_kbd); g_kbd = nullptr; }
    if (g_owner) { DestroyWindow(g_owner); g_owner = nullptr; }
    if (g_msg) { DestroyWindow(g_msg); g_msg = nullptr; }
    for (auto& kv : g_icons) delete kv.second;
    g_icons.clear();
}
bool Running() { return g_kbd != nullptr; }
}
