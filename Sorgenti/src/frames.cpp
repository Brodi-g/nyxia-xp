// Nyxia XP - barre del titolo "Luna": blu XP per la finestra attiva, azzurro tenue per le inattive,
// testo bianco, bordo blu, angoli in stile XP.
// Usa solo l'API ufficiale DWM (DwmSetWindowAttribute) da processo esterno: nessuna iniezione,
// nessuna modifica ai file di sistema. Allo stop ogni finestra toccata torna allo stato di Windows.
#include "nyx.h"

namespace Frames {
#ifndef DWMWA_BORDER_COLOR
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#define DWMWA_BORDER_COLOR 34
#define DWMWA_CAPTION_COLOR 35
#define DWMWA_TEXT_COLOR 36
#endif
static const DWORD COLOR_DEFAULT = 0xFFFFFFFF;
static const COLORREF CAP_ACTIVE = RGB(0x00, 0x54, 0xE3), CAP_INACTIVE = RGB(0x7A, 0x96, 0xDF);
static const COLORREF TXT_ACTIVE = RGB(0xFF, 0xFF, 0xFF), TXT_INACTIVE = RGB(0xD8, 0xE4, 0xF8);
static const COLORREF BRD_ACTIVE = RGB(0x08, 0x31, 0xD9), BRD_INACTIVE = RGB(0x7A, 0x93, 0xDF);

static std::set<HWND> g_touched;
static HWND g_active = nullptr;
static HWINEVENTHOOK g_hooks[3] = {};
static bool g_on = false;
static int g_corner = 3;
static DWORD g_myPid = GetCurrentProcessId();

static bool Eligible(HWND h) {
    if (!IsWindow(h) || GetAncestor(h, GA_ROOT) != h) return false;
    LONG st = GetWindowLongW(h, GWL_STYLE);
    if ((st & WS_CAPTION) != WS_CAPTION) return false;                 // solo finestre con barra del titolo
    if (st & WS_CHILD) return false;
    DWORD pid; GetWindowThreadProcessId(h, &pid);
    if (pid == g_myPid) return false;                                    // le nostre si disegnano da sole
    wchar_t cls[64]; GetClassNameW(h, cls, 64);
    if (!wcscmp(cls, L"OperationStatusWindow")) return false;           // gestita dalla copia XP
    if (!wcscmp(cls, L"Windows.UI.Core.CoreWindow") || !wcscmp(cls, L"ApplicationFrameWindow") && false) return false;
    return true;
}
static void Paint(HWND h, bool active) {
    if (!Eligible(h)) return;
    COLORREF cap = active ? CAP_ACTIVE : CAP_INACTIVE, txt = active ? TXT_ACTIVE : TXT_INACTIVE, brd = active ? BRD_ACTIVE : BRD_INACTIVE;
    DWORD corner = (DWORD)g_corner;
    if (FAILED(DwmSetWindowAttribute(h, DWMWA_CAPTION_COLOR, &cap, sizeof cap))) return;
    DwmSetWindowAttribute(h, DWMWA_TEXT_COLOR, &txt, sizeof txt);
    DwmSetWindowAttribute(h, DWMWA_BORDER_COLOR, &brd, sizeof brd);
    if (g_corner) DwmSetWindowAttribute(h, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof corner);
    g_touched.insert(h);
}
static void Unpaint(HWND h) {
    if (!IsWindow(h)) return;
    DWORD def = COLOR_DEFAULT, corner = 0;
    DwmSetWindowAttribute(h, DWMWA_CAPTION_COLOR, &def, sizeof def);
    DwmSetWindowAttribute(h, DWMWA_TEXT_COLOR, &def, sizeof def);
    DwmSetWindowAttribute(h, DWMWA_BORDER_COLOR, &def, sizeof def);
    DwmSetWindowAttribute(h, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof corner);
}
static void SetActive(HWND h) {
    HWND root = h ? GetAncestor(h, GA_ROOTOWNER) : nullptr;
    HWND top = h ? GetAncestor(h, GA_ROOT) : nullptr;
    if (g_active && g_active != top) Paint(g_active, false);
    g_active = top;
    if (top) Paint(top, true);
    (void)root;
}
static void CALLBACK OnEvent(HWINEVENTHOOK, DWORD ev, HWND h, LONG obj, LONG child, DWORD, DWORD) {
    if (!g_on || obj != OBJID_WINDOW || child != CHILDID_SELF || !h) return;
    switch (ev) {
    case EVENT_SYSTEM_FOREGROUND: SetActive(h); break;
    case EVENT_OBJECT_SHOW: if (GetAncestor(h, GA_ROOT) == h) Paint(h, GetForegroundWindow() == h); break;
    case EVENT_OBJECT_DESTROY: g_touched.erase(h); if (g_active == h) g_active = nullptr; break;
    }
}
void Refresh() {
    if (!g_on) return;
    HWND fg = GetForegroundWindow();
    EnumWindows([](HWND h, LPARAM lp) -> BOOL { if (IsWindowVisible(h)) Paint(h, h == (HWND)lp); return TRUE; }, (LPARAM)GetAncestor(fg, GA_ROOT));
    g_active = GetAncestor(fg, GA_ROOT);
}
void Start(const Config& c) {
    if (g_on) { g_corner = c.corners; Refresh(); return; }
    g_on = true; g_corner = c.corners;
    g_hooks[0] = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, OnEvent, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    g_hooks[1] = SetWinEventHook(EVENT_OBJECT_SHOW, EVENT_OBJECT_SHOW, nullptr, OnEvent, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    g_hooks[2] = SetWinEventHook(EVENT_OBJECT_DESTROY, EVENT_OBJECT_DESTROY, nullptr, OnEvent, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    Refresh();
}
void Stop() {
    if (!g_on) return;
    g_on = false;
    for (auto& h : g_hooks) if (h) { UnhookWinEvent(h); h = nullptr; }
    for (HWND h : g_touched) Unpaint(h);
    g_touched.clear(); g_active = nullptr;
}
void ResetAll() {
    EnumWindows([](HWND h, LPARAM) -> BOOL {
        LONG st = GetWindowLongW(h, GWL_STYLE);
        if ((st & WS_CAPTION) == WS_CAPTION) Unpaint(h);
        return TRUE; }, 0);
}
}
