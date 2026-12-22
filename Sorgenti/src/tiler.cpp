// Nyxia XP - finestre affiancate automaticamente (come Hyprland, disposizione "dwindle") e recupero delle
// finestre che si aprono con la barra del titolo fuori dallo schermo (monitor posti in alto, monitor piccoli).
//
// Affiancamento (facoltativo, spunta nel pannello): ogni finestra nuova si apre sul monitor dove si trova il mouse
// e occupa tutto lo spazio (su uno schermo ultra-largo, 21:9 e oltre, meta' schermo); la seconda divide lo schermo,
// la terza divide di nuovo la meta' piu' recente, e cosi' via.
// Spostamento:
//  - col mouse: la finestra spostata o ristretta diventa "libera": resta esattamente dove la lasci (anche sopra
//    le altre) e il suo posto nella griglia resta vuoto, cosi' le altre non si muovono e si vede il desktop.
//    Doppio clic sulla barra del titolo (cioe' "ingrandisci") di una finestra libera: torna nella griglia, al suo
//    posto se e' ancora sul suo schermo, altrimenti nel posto libero dello schermo dove si trova ora (e lo schermo
//    che ha lasciato si ridistribuisce). Con Maiusc premuto al rilascio invece entra subito nella griglia:
//    sopra un'altra finestra si scambiano di posto;
//  - Win+Maiusc+frecce: scambio con la finestra accanto in quella direzione; al bordo passa al monitor che sta
//    fisicamente in quella direzione (monitor sopra, a sinistra, ...), e il puntatore la segue.
//  - Win+Maiusc+F stacca/riattacca la finestra dalla griglia.
// Ogni posizionamento viene ricontrollato: se la finestra cambia monitor e Windows la ridimensiona per la scala
// diversa, o se il programma non si lascia stringere fino al suo riquadro, la si rimette a posto o almeno dentro
// il suo schermo, cosi' non sborda sugli altri monitor.
// Ogni finestra resta legata al suo schermo fisico: quando uno schermo si spegne (blocco, sospensione, DisplayPort che
// si "stacca") Windows sposta le sue finestre su quelli rimasti; qui non entrano nella griglia degli altri e, quando
// lo schermo si riaccende, tornano al loro posto (anche quelle libere e staccate, dove le avevi messe).
// Nessuna iniezione: solo eventi di accessibilita' (WinEvent) e SetWindowPos, come fanno i window manager per Windows.
#include "luna.h"
#include "i18n.h"
#include <shellscalingapi.h>
#include <wtsapi32.h>
#include <climits>
#include <cstdlib>

namespace Tiler {

#define WM_TL_NEW   (WM_APP + 70)     // wParam finestra, lParam 1 = resta sul suo monitor (ripristino, cambio desktop)
#define WM_TL_GONE  (WM_APP + 71)
#define WM_TL_MOVED (WM_APP + 72)
#define WM_TL_KEY   (WM_APP + 73)
#define WM_TL_DRAG  (WM_APP + 74)
#define WM_TL_FG    (WM_APP + 75)
#ifndef EVENT_OBJECT_CLOAKED
#define EVENT_OBJECT_CLOAKED   0x8017
#define EVENT_OBJECT_UNCLOAKED 0x8018
#endif

struct Pending { ULONGLONG t; bool own; };
struct Target { RECT r; ULONGLONG t; int tries; };

static HWND g_msg = nullptr;
static HWINEVENTHOOK g_hooks[6] = {};
static HHOOK g_kbd = nullptr;
static bool g_tiling = false;
static std::vector<HWND> g_order;                 // ordine nella griglia (anche fra monitor diversi)
static std::map<HWND, HMONITOR> g_mon;
static std::set<HWND> g_float;                    // staccate con Win+Maiusc+F (le altre occupano il loro spazio)
static std::set<HWND> g_free;                     // finestre libere (spostate/ristrette col mouse): il loro posto resta vuoto
static std::map<HWND, Pending> g_pending;        // finestre appena comparse: si sistemano dopo un attimo
static std::map<HWND, ULONGLONG> g_shownAt;       // quando sono comparse (le app che nascono "nascoste" da DWM)
static std::map<HWND, POINT> g_showPt;            // dov'era il mouse nell'istante in cui sono comparse
static std::map<HWND, Target> g_target;           // posizione voluta: si ricontrolla
static std::map<HWND, HMONITOR> g_max;            // finestre della griglia a schermo intero (e su quale schermo)
static HWND g_drag = nullptr;                     // finestra che l'utente sta spostando/ridimensionando
static RECT g_dragStart{};
static bool g_swallow[256] = {};                  // tasti gia' gestiti: si mangiano anche ripetizione e rilascio
// schermi che si spengono e si riaccendono
struct Spot { std::wstring key; RECT r; bool away; };
static std::map<HWND, std::wstring> g_home;       // schermo fisico di ogni finestra della griglia (g_mon = nullptr se spento)
static std::map<HWND, Spot> g_spot;               // finestre libere/staccate: dove le hai messe, rispetto al loro schermo
static bool g_waiting = false;                    // ci sono finestre che aspettano il loro schermo
static ULONGLONG g_topoAt = 0, g_wakeAt = 0;      // ultimo cambio di schermi / ultimo sblocco o risveglio
static bool g_locked = false, g_displayOn = true;
static HPOWERNOTIFY g_pwr = nullptr;
static std::wstring g_lastSig;
static int g_lastAway = 0;

static bool Cloaked(HWND h) { DWORD c = 0; DwmGetWindowAttribute(h, DWMWA_CLOAKED, &c, sizeof c); return c != 0; }
static bool FrameRect(HWND h, RECT* r) {
    if (SUCCEEDED(DwmGetWindowAttribute(h, DWMWA_EXTENDED_FRAME_BOUNDS, r, sizeof *r))) return true;
    return GetWindowRect(h, r) != 0;
}
// identita' stabile di uno schermo: uscita della scheda video + monitor collegato. Gli HMONITOR invece cambiano
// ogni volta che uno schermo si spegne e si riaccende.
static std::wstring MonKey(HMONITOR m) {
    MONITORINFOEXW mi{}; mi.cbSize = sizeof mi;
    if (!m || !GetMonitorInfoW(m, &mi)) return L"";
    std::wstring k = mi.szDevice;
    DISPLAY_DEVICEW dd{}; dd.cb = sizeof dd;
    for (DWORD i = 0; EnumDisplayDevicesW(mi.szDevice, i, &dd, EDD_GET_DEVICE_INTERFACE_NAME); i++, dd.cb = sizeof dd)
        if (dd.StateFlags & DISPLAY_DEVICE_ACTIVE) { k += L'|'; k += dd.DeviceID; break; }
    return k;
}
static bool Near(const RECT& a, const RECT& b, int tol) {
    return std::abs(a.left - b.left) <= tol && std::abs(a.top - b.top) <= tol && std::abs(a.right - b.right) <= tol && std::abs(a.bottom - b.bottom) <= tol;
}
static bool Skipped(HWND h) {
    wchar_t c[128] = L""; GetClassNameW(h, c, 128);
    static const wchar_t* skip[] = { L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd", L"Progman", L"WorkerW", L"#32770", L"OperationStatusWindow",
        L"Windows.UI.Core.CoreWindow", L"OpenShell.CMenuContainer", L"NyxiaXP.SubMenu", L"NyxiaXP.Power", L"NyxiaXP.Splash", L"NyxiaXP.Welcome",
        L"XamlExplorerHostIslandWindow", L"TopLevelWindowForOverflowXamlIsland", L"ForegroundStaging", L"MultitaskingViewFrame" };
    for (auto* s : skip) if (!_wcsicmp(c, s)) return true;
    return false;
}
// finestra "normale" che si puo' affiancare: visibile, ridimensionabile, non di sistema, non a schermo intero
static bool Tileable(HWND h) {
    if (!h || !IsWindow(h) || !IsWindowVisible(h) || IsIconic(h) || Cloaked(h)) return false;
    if (GetAncestor(h, GA_ROOT) != h || GetWindow(h, GW_OWNER)) return false;
    LONG st = GetWindowLongW(h, GWL_STYLE), ex = GetWindowLongW(h, GWL_EXSTYLE);
    if ((st & WS_CHILD) || !(st & WS_THICKFRAME) || !(st & (WS_CAPTION | WS_MAXIMIZEBOX))) return false;
    if (ex & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE)) return false;
    if (g_float.count(h) || g_free.count(h) || Skipped(h)) return false;
    RECT r; GetWindowRect(h, &r);
    MONITORINFO mi{ sizeof mi }; GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi);
    if (EqualRect(&r, &mi.rcMonitor)) return false;              // giochi e video a schermo intero: non si toccano
    return true;
}
// t = rettangolo visibile voluto (senza i bordi invisibili di Windows 11)
static void Place(HWND h, RECT t, int tries = 0) {
    RECT wr, fr; GetWindowRect(h, &wr); FrameRect(h, &fr);
    bool zoomed = IsZoomed(h) != 0;
    if (!zoomed && Near(fr, t, 1)) { g_target.erase(h); return; }   // gia' al suo posto: niente sfarfallio
    if (zoomed) { ShowWindowAsync(h, SW_SHOWNOACTIVATE); g_max.erase(h); }   // ingrandita: torna normale senza rubare il fuoco
    int ml = fr.left - wr.left, mt = fr.top - wr.top, mr = wr.right - fr.right, mb = wr.bottom - fr.bottom;
    SetWindowPos(h, nullptr, t.left - ml, t.top - mt, (t.right - t.left) + ml + mr, (t.bottom - t.top) + mt + mb,
                 SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_ASYNCWINDOWPOS);
    g_target[h] = Target{ t, GetTickCount64(), tries };
}
// finestra libera che tiene ancora occupato (vuoto) il suo posto nella griglia
static bool Holder(HWND h) { return g_free.count(h) && IsWindow(h) && IsWindowVisible(h) && !IsIconic(h); }
// divisione dello schermo: la linea fra la finestra "owner" e il resto della sua zona (si sposta trascinando
// il bordo fra due finestre)
struct Split { HWND owner; bool vertical; int pos; RECT region; };
static std::map<HWND, double> g_ratio;            // proporzione della divisione di ogni finestra (0.5 = meta')
// finestra libera che ha ceduto il suo posto a una finestra nuova -> finestra che l'ha preso: la zona di quella
// finestra (e di quelle che poi la dividono) e' lo spazio libero intorno alla finestra libera, senza coprirla
struct Pin { HWND anchor; bool tail; };            // tail: il posto ceduto era l'ultimo (la zona che si divide)
static std::map<HWND, Pin> g_pin;

// rettangolo vuoto piu' grande dentro "area" che non tocca nessuno degli ostacoli
static RECT LargestEmpty(const RECT& area, const std::vector<RECT>& obs) {
    std::vector<LONG> xs{ area.left, area.right }, ys{ area.top, area.bottom };
    for (auto& o : obs) {
        if (o.left > area.left && o.left < area.right) xs.push_back(o.left);
        if (o.right > area.left && o.right < area.right) xs.push_back(o.right);
        if (o.top > area.top && o.top < area.bottom) ys.push_back(o.top);
        if (o.bottom > area.top && o.bottom < area.bottom) ys.push_back(o.bottom);
    }
    std::sort(xs.begin(), xs.end()); xs.erase(std::unique(xs.begin(), xs.end()), xs.end());
    std::sort(ys.begin(), ys.end()); ys.erase(std::unique(ys.begin(), ys.end()), ys.end());
    RECT best{}; long long ba = 0;
    for (size_t i = 0; i < xs.size(); i++) for (size_t j = i + 1; j < xs.size(); j++)
        for (size_t k = 0; k < ys.size(); k++) for (size_t l = k + 1; l < ys.size(); l++) {
            RECT c{ xs[i], ys[k], xs[j], ys[l] };
            long long a = (long long)(c.right - c.left) * (c.bottom - c.top);
            if (a <= ba) continue;
            bool hit = false;
            for (auto& o : obs) if (o.left < c.right && o.right > c.left && o.top < c.bottom && o.bottom > c.top) { hit = true; break; }
            if (!hit) { best = c; ba = a; }
        }
    return best;
}
static int Dpi(HMONITOR m) { UINT dx = 96, dy = 96; GetDpiForMonitor(m, MDT_EFFECTIVE_DPI, &dx, &dy); return (int)dx; }
static bool Roomy(const RECT& e, int dpi) { return e.right - e.left >= MulDiv(320, dpi, 96) && e.bottom - e.top >= MulDiv(240, dpi, 96); }
// rettangolo della finestra x allargato del margine, se e' una finestra visibile che conta come ostacolo
static bool Obstacle(HWND x, int gap, RECT* o) {
    if (!IsWindow(x) || !IsWindowVisible(x) || IsIconic(x) || IsZoomed(x) || Cloaked(x) || !FrameRect(x, o)) return false;
    InflateRect(o, gap, gap);
    return true;
}
// zona r senza le finestre libere che hanno ceduto il posto a "anchor" (se resta abbastanza spazio)
static RECT AroundPinned(HWND anchor, RECT r, int gap, int dpi, bool tail) {
    std::vector<RECT> obs;
    for (auto& p : g_pin) {
        RECT o, i;
        if (p.second.anchor == anchor && p.second.tail == tail && g_free.count(p.first) && Obstacle(p.first, gap, &o) && IntersectRect(&i, &o, &r)) obs.push_back(o);
    }
    if (obs.empty()) return r;
    RECT e = LargestEmpty(r, obs);
    return Roomy(e, dpi) ? e : r;
}
// riquadri della griglia di un monitor, nell'ordine (compresi i posti vuoti delle finestre libere)
static std::vector<std::pair<HWND, RECT>> Slots(HMONITOR mon, std::vector<Split>* splits = nullptr) {
    std::vector<std::pair<HWND, RECT>> out;
    if (!mon) return out;
    std::vector<HWND> ws;
    for (HWND h : g_order) { auto it = g_mon.find(h); if (it != g_mon.end() && it->second == mon && (Tileable(h) || Holder(h))) ws.push_back(h); }
    if (ws.empty()) return out;
    MONITORINFO mi{ sizeof mi }; if (!GetMonitorInfoW(mon, &mi)) return out;
    int dpi = Dpi(mon), gap = MulDiv(6, dpi, 96);
    RECT r = mi.rcWork; InflateRect(&r, -gap, -gap);
    // schermo ultra-largo (21:9 e oltre): una finestra da sola occupa meta' schermo (a sinistra) e l'altra meta' resta
    // libera per la prossima, che la occupa; dalla seconda finestra in poi la divisione e' quella normale. Il bordo
    // destro della finestra da sola si puo' trascinare (la proporzione resta, anche quando arriva la seconda).
    bool wide = (long long)(mi.rcWork.right - mi.rcWork.left) * 10 >= (long long)(mi.rcWork.bottom - mi.rcWork.top) * 20;
    for (size_t i = 0; i < ws.size(); i++) {
        r = AroundPinned(ws[i], r, gap, dpi, true);            // zona ereditata da una finestra libera: solo lo spazio libero
        RECT t = r;
        bool half = wide && ws.size() == 1;
        if (i + 1 < ws.size() || half) {                         // dwindle: si divide il lato piu' lungo
            auto ra = g_ratio.find(ws[i]);
            double k = ra != g_ratio.end() ? ra->second : 0.5;
            RECT before = r;
            bool vert = half || r.right - r.left >= r.bottom - r.top;
            int m;
            if (vert) { m = r.left + (int)std::lround((r.right - r.left) * k); t.right = m - gap / 2; r.left = m + gap / 2; }
            else { m = r.top + (int)std::lround((r.bottom - r.top) * k); t.bottom = m - gap / 2; r.top = m + gap / 2; }
            if (splits) splits->push_back(Split{ ws[i], vert, m, before });
        }
        t = AroundPinned(ws[i], t, gap, dpi, false);           // posto in mezzo ereditato: solo il suo riquadro
        out.push_back({ ws[i], t });
    }
    return out;
}
// le finestre libere restano dove sono; quelle a schermo intero restano a schermo intero (il loro posto resta
// riservato) tranne "force", che l'utente ha appena rimesso nella griglia
static void Retile(HMONITOR mon, HWND force = nullptr) {
    for (auto& s : Slots(mon)) {
        if (g_free.count(s.first) || (s.first != force && IsZoomed(s.first))) continue;
        Place(s.first, s.second);
    }
}
// posto lasciato vuoto da una finestra libera con abbastanza spazio libero accanto a lei (il piu' grande)
static HWND BestHole(HMONITOR m, bool* tail) {
    HWND best = nullptr; long long ba = 0;
    int dpi = Dpi(m), gap = MulDiv(6, dpi, 96);
    auto slots = Slots(m);
    for (size_t k = 0; k < slots.size(); k++) {
        auto& s = slots[k]; HWND x = s.first;
        if (!Holder(x) || Cloaked(x)) continue;
        RECT e = s.second, o, i;
        if (Obstacle(x, gap, &o) && IntersectRect(&i, &o, &s.second)) e = LargestEmpty(s.second, { o });
        if (!Roomy(e, dpi)) continue;
        long long a = (long long)(e.right - e.left) * (e.bottom - e.top);
        if (a > ba) { ba = a; best = x; *tail = k + 1 == slots.size(); }
    }
    return best;
}
// la finestra nuova h prende il posto lasciato vuoto dalla finestra libera x (cosi' le altre non si muovono e lei
// occupa lo spazio libero che si vede); x resta libera dov'e', senza piu' un posto riservato
static void TakeHole(HWND h, HWND x, bool tail) {
    g_order.erase(std::remove(g_order.begin(), g_order.end(), h), g_order.end());
    g_order.insert(std::find(g_order.begin(), g_order.end(), x), h);
    g_order.erase(std::remove(g_order.begin(), g_order.end(), x), g_order.end());
    auto ra = g_ratio.find(x); if (ra != g_ratio.end()) { g_ratio[h] = ra->second; g_ratio.erase(x); }   // stessa divisione
    for (auto& p : g_pin) if (p.second.anchor == x) p.second.anchor = h;   // la sua zona passa alla nuova
    g_pin[x] = Pin{ h, tail };
    g_mon.erase(x); g_home.erase(x); g_max.erase(x); g_target.erase(x);
    wchar_t a[64] = L"", b[64] = L""; GetClassNameW(h, a, 64); GetClassNameW(x, b, 64);
    Log(L"finestra nuova %s nello spazio libero lasciato da %s", a, b);
}
static void RetileAll() { std::set<HMONITOR> ms; for (auto& kv : g_mon) ms.insert(kv.second); for (HMONITOR m : ms) Retile(m); }
static void Forget(HWND h) {
    g_target.erase(h); g_max.erase(h); g_ratio.erase(h);
    for (auto p = g_pin.begin(); p != g_pin.end();) { if (p->second.anchor == h) p = g_pin.erase(p); else ++p; }
    auto it = g_mon.find(h); if (it == g_mon.end()) return;
    HMONITOR m = it->second; g_mon.erase(it); g_home.erase(h);
    g_order.erase(std::remove(g_order.begin(), g_order.end(), h), g_order.end());
    Retile(m);
}
static void SetMon(HWND h, HMONITOR m) { g_mon[h] = m; if (m) g_home[h] = MonKey(m); }
static void Adopt(HWND h, HMONITOR m) {
    if (!g_mon.count(h)) g_order.push_back(h);
    SetMon(h, m);
}
// mette h nella griglia del monitor m in testa (a sinistra/in alto) o in coda (a destra/in basso)
static void MoveTo(HWND h, HMONITOR m, bool front) {
    g_order.erase(std::remove(g_order.begin(), g_order.end(), h), g_order.end());
    auto pos = g_order.end();
    if (front) for (auto it = g_order.begin(); it != g_order.end(); ++it) { auto f = g_mon.find(*it); if (f != g_mon.end() && f->second == m) { pos = it; break; } }
    g_order.insert(pos, h);
    SetMon(h, m);
}

// finestra con la barra del titolo fuori dall'area visibile: rientra (con o senza affiancamento)
static void Rescue(HWND h) {
    if (!IsWindow(h) || !IsWindowVisible(h) || IsIconic(h) || IsZoomed(h) || Cloaked(h)) return;
    if (GetAncestor(h, GA_ROOT) != h) return;
    LONG st = GetWindowLongW(h, GWL_STYLE), ex = GetWindowLongW(h, GWL_EXSTYLE);
    if ((st & WS_CHILD) || (ex & WS_EX_TOOLWINDOW) || !(st & (WS_CAPTION | WS_THICKFRAME)) || Skipped(h)) return;
    RECT f; if (!FrameRect(h, &f)) return;
    MONITORINFO mi{ sizeof mi }; GetMonitorInfoW(MonitorFromRect(&f, MONITOR_DEFAULTTONEAREST), &mi);
    RECT w = mi.rcWork;
    if (EqualRect(&f, &mi.rcMonitor)) return;
    bool bad = f.top < w.top - 2 || f.top > w.bottom - 30 || f.right < w.left + 60 || f.left > w.right - 60;
    if (!bad) return;
    int W = std::min((int)(f.right - f.left), (int)(w.right - w.left)), H = std::min((int)(f.bottom - f.top), (int)(w.bottom - w.top));
    RECT t; t.left = std::clamp((int)f.left, (int)w.left, (int)w.right - W); t.top = std::clamp((int)f.top, (int)w.top, (int)w.bottom - H);
    t.right = t.left + W; t.bottom = t.top + H;
    Place(h, t);
    Log(L"finestra riportata nello schermo (%d,%d -> %d,%d)", f.left, f.top, t.left, t.top);
}
// dove l'utente ha messo una finestra libera o staccata, rispetto al suo schermo (per rimettercela se lo schermo si
// spegne e si riaccende)
static void Remember(HWND h) {
    RECT f; auto t = g_target.find(h);
    if (t != g_target.end()) f = t->second.r; else if (!FrameRect(h, &f)) return;
    HMONITOR m = MonitorFromRect(&f, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{ sizeof mi }; if (!GetMonitorInfoW(m, &mi)) return;
    OffsetRect(&f, -mi.rcMonitor.left, -mi.rcMonitor.top);
    g_spot[h] = Spot{ MonKey(m), f, false };
}

// ricontrollo dei posizionamenti: cambio di scala fra monitor, programmi con una dimensione minima
static void Verify() {
    ULONGLONG now = GetTickCount64();
    std::vector<std::pair<HWND, Target>> redo;
    for (auto it = g_target.begin(); it != g_target.end();) {
        HWND h = it->first; Target tg = it->second;
        if (!IsWindow(h) || h == g_drag || IsIconic(h)) { it = g_target.erase(it); continue; }
        if (now - tg.t < 220) { ++it; continue; }
        it = g_target.erase(it);
        RECT f; if (!FrameRect(h, &f) || Near(f, tg.r, 2)) continue;
        if (tg.tries < 3) { redo.push_back({ h, tg }); continue; }
        // il programma non si lascia stringere fino al suo riquadro: almeno resta tutto dentro il suo monitor
        MONITORINFO mi{ sizeof mi }; GetMonitorInfoW(MonitorFromRect(&tg.r, MONITOR_DEFAULTTONEAREST), &mi);
        RECT w = mi.rcWork; int W = f.right - f.left, H = f.bottom - f.top;
        int x = std::clamp((int)tg.r.left, (int)w.left, std::max((int)w.left, (int)w.right - W));
        int y = std::clamp((int)tg.r.top, (int)w.top, std::max((int)w.top, (int)w.bottom - H));
        if (x != f.left || y != f.top) {
            RECT wr; GetWindowRect(h, &wr);
            SetWindowPos(h, nullptr, wr.left + (x - f.left), wr.top + (y - f.top), 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_ASYNCWINDOWPOS);
        }
        wchar_t c[64] = L""; GetClassNameW(h, c, 64);
        Log(L"affiancamento: %s non si stringe a %dx%d (resta %dx%d), tenuta dentro il suo schermo", c, tg.r.right - tg.r.left, tg.r.bottom - tg.r.top, W, H);
    }
    for (auto& r : redo) Place(r.first, r.second.r, r.second.tries + 1);
}

static void OnNew(HWND h, bool own) {
    POINT pt; bool havePt = false;
    auto sp = g_showPt.find(h);
    if (sp != g_showPt.end()) { pt = sp->second; havePt = true; g_showPt.erase(sp); }
    if (!IsWindow(h)) return;
    if (g_tiling && Tileable(h)) {
        bool fresh = !g_mon.count(h);
        if (fresh) {
            wchar_t cls[64] = L""; GetClassNameW(h, cls, 64);
            HMONITOR m;
            // le cartelle (Esplora risorse XP) nascono gia' sul monitor del clic: restano li'
            if (own || !_wcsicmp(cls, L"NyxiaXP.Luna")) m = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
            else {                                   // altri programmi: monitor del mouse quando la finestra e' comparsa
                if (!havePt) GetCursorPos(&pt);
                m = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
            }
            // se una finestra libera ha lasciato del posto vuoto, la nuova va li' (anche se non e' meta' schermo)
            bool tail = false;
            HWND hole = own ? nullptr : BestHole(m, &tail);
            Adopt(h, m);
            if (hole) TakeHole(h, hole, tail);
        }
        // finestra nuova che si apre ingrandita (Chrome, ...): entra nella griglia; una che torna da ridotta a icona
        // o da un altro desktop resta com'era (anche a schermo intero)
        Retile(g_mon[h], fresh && !own ? h : nullptr);
        return;
    }
    Rescue(h);
}
// finestra attivata che non e' nella griglia (comparsa in un modo che non ha generato eventi): entra ora
static void OnForeground(HWND h) {
    if (!g_tiling || !h) return;
    h = GetAncestor(h, GA_ROOT);
    if (!h || g_mon.count(h) || g_pending.count(h) || h == g_drag || !Tileable(h)) return;
    Adopt(h, MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST));
    Retile(g_mon[h]);
}
static void OnDragStart(HWND h) {
    g_drag = h; g_target.erase(h);
    if (!FrameRect(h, &g_dragStart)) SetRectEmpty(&g_dragStart);
}
// l'utente ha trascinato il bordo fra due finestre della griglia: le due si ridistribuiscono lo spazio (si sposta
// la linea di divisione) e restano nella griglia. Falso se nessun bordo spostato e' un bordo interno.
static bool AdjustSplit(HWND h, const RECT& a, const RECT& b) {
    auto it = g_mon.find(h); if (it == g_mon.end() || !it->second) return false;
    HMONITOR m = it->second;
    std::vector<Split> sp; Slots(m, &sp);
    if (sp.empty()) return false;
    int dpi = Dpi(m), gap = MulDiv(6, dpi, 96), tol = MulDiv(16, dpi, 96);
    auto overlap = [](LONG a1, LONG a2, LONG b1, LONG b2) { return std::min(a2, b2) - std::max(a1, b1) > 0; };
    bool any = false;
    for (auto& s : sp) {
        int moved = INT_MIN;                                  // nuova posizione della linea
        if (s.vertical && overlap(a.top, a.bottom, s.region.top, s.region.bottom)) {
            if (std::abs(b.right - a.right) > 2 && std::abs(a.right + gap / 2 - s.pos) <= tol) moved = b.right + gap / 2;
            else if (std::abs(b.left - a.left) > 2 && std::abs(a.left - gap / 2 - s.pos) <= tol) moved = b.left - gap / 2;
            if (moved != INT_MIN) g_ratio[s.owner] = std::clamp((double)(moved - s.region.left) / std::max(1L, s.region.right - s.region.left), 0.12, 0.88);
        } else if (!s.vertical && overlap(a.left, a.right, s.region.left, s.region.right)) {
            if (std::abs(b.bottom - a.bottom) > 2 && std::abs(a.bottom + gap / 2 - s.pos) <= tol) moved = b.bottom + gap / 2;
            else if (std::abs(b.top - a.top) > 2 && std::abs(a.top - gap / 2 - s.pos) <= tol) moved = b.top - gap / 2;
            if (moved != INT_MIN) g_ratio[s.owner] = std::clamp((double)(moved - s.region.top) / std::max(1L, s.region.bottom - s.region.top), 0.12, 0.88);
        }
        if (moved != INT_MIN) any = true;
    }
    if (!any) return false;
    g_target.erase(h);
    Retile(m, h);
    wchar_t cls[64] = L""; GetClassNameW(h, cls, 64);
    Log(L"bordo fra finestre spostato (%s): spazio ridistribuito", cls);
    return true;
}
static void OnMoved(HWND h) {
    bool wasDrag = g_drag == h; RECT start = g_dragStart; g_drag = nullptr;
    if (!IsWindow(h)) return;
    if (!g_tiling || (!Tileable(h) && !g_free.count(h))) { Rescue(h); if (g_tiling && g_float.count(h)) Remember(h); return; }
    RECT f; FrameRect(h, &f);
    if (wasDrag && Near(f, start, 3)) return;                // clic sulla barra del titolo senza spostarla
    // ridimensionata (non spostata) dal bordo che confina con un'altra finestra: si ridistribuisce lo spazio
    bool resized = std::abs((f.right - f.left) - (start.right - start.left)) > 3 || std::abs((f.bottom - f.top) - (start.bottom - start.top)) > 3;
    if (wasDrag && resized && !g_free.count(h) && AdjustSplit(h, start, f)) return;
    POINT pt; GetCursorPos(&pt);
    HMONITOR to = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    wchar_t cls[64] = L""; GetClassNameW(h, cls, 64);
    if (!(GetAsyncKeyState(VK_SHIFT) & 0x8000)) {
        // finestra libera: resta dove l'hai messa, anche sopra le altre; il suo posto nella griglia resta vuoto
        // (le altre finestre non si muovono). Doppio clic sulla barra del titolo per rimetterla nella griglia.
        bool was = g_free.count(h) != 0;
        g_free.insert(h); g_target.erase(h);
        Rescue(h);                                           // solo se la barra del titolo e' finita fuori dallo schermo
        Remember(h);
        if (!was) Log(L"finestra libera: %s", cls);
        return;
    }
    // Maiusc premuto al rilascio: entra subito nella griglia del monitor sotto il puntatore
    g_free.erase(h); g_spot.erase(h); g_pin.erase(h);
    bool known = g_mon.count(h) && g_mon[h];                 // (se il suo schermo e' spento conta come nuova)
    HMONITOR from = known ? g_mon[h] : to;
    // finestra della griglia sotto il puntatore (per lo scambio)
    HWND target = nullptr;
    for (auto& s : Slots(to)) if (s.first != h && PtInRect(&s.second, pt)) target = s.first;
    if (!known) {                                            // non era nella griglia: prende il posto libero
        if (target) {
            g_order.erase(std::remove(g_order.begin(), g_order.end(), h), g_order.end());
            g_order.insert(std::find(g_order.begin(), g_order.end(), target), h);
            SetMon(h, to);
        } else Adopt(h, to);
        Retile(to);
        return;
    }
    if (target) {                                            // lasciata sopra un'altra: si scambiano di posto
        auto a = std::find(g_order.begin(), g_order.end(), h), b = std::find(g_order.begin(), g_order.end(), target);
        if (a != g_order.end() && b != g_order.end()) std::iter_swap(a, b);
        SetMon(target, from); SetMon(h, to);
    } else if (to != from) MoveTo(h, to, false);             // lasciata su un altro monitor: primo posto libero
    Retile(from); if (to != from) Retile(to);
}
// finestra libera che torna a seguire le regole: al suo posto se e' ancora sul suo schermo, altrimenti nel posto
// libero dello schermo dove si trova ora, e lo schermo che ha lasciato si ridistribuisce
static void Rejoin(HWND h) {
    g_free.erase(h); g_spot.erase(h); g_pin.erase(h);
    if (!IsWindow(h)) return;
    HMONITOR cur = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
    auto it = g_mon.find(h);
    HMONITOR old = it != g_mon.end() ? it->second : nullptr;
    if (old != cur) MoveTo(h, cur, false);
    if (old && old != cur) Retile(old);
    Retile(cur, h);
    wchar_t cls[64] = L""; GetClassNameW(h, cls, 64);
    Log(L"finestra libera di nuovo nella griglia: %s%s", cls, old && old != cur ? L" (su un altro schermo)" : L"");
}
// finestra della griglia che esce dallo schermo intero (doppio clic, pulsante, Win+Giu'): torna al suo posto se
// era a schermo intero sul suo schermo, altrimenti si ritaglia un posto nello schermo dove era a schermo intero
static void Unmaximized(HWND h, HMONITOR zm) {
    auto it = g_mon.find(h); if (it == g_mon.end() || !IsWindow(h)) return;
    HMONITOR old = it->second;
    MONITORINFO mi{ sizeof mi };
    HMONITOR cur = (zm && GetMonitorInfoW(zm, &mi)) ? zm : MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
    if (old != cur) { MoveTo(h, cur, false); if (old) Retile(old); }
    Retile(cur, h);
    wchar_t cls[64] = L""; GetClassNameW(h, cls, 64);
    Log(L"schermo intero finito: %s di nuovo nella griglia%s", cls, old != cur ? L" (su un altro schermo)" : L"");
}
// una finestra si e' chiusa: lo spazio che lascia lo prendono le altre di quello schermo, anche quelle libere
// (tornano nella griglia dello schermo dove si trovano)
static void FillAfterClose(HMONITOR m) {
    std::vector<HWND> fr;
    for (HWND x : g_free) {                                   // con o senza posto riservato
        if (!IsWindow(x) || !IsWindowVisible(x) || IsIconic(x) || Cloaked(x)) continue;
        auto it = g_mon.find(x);
        if ((it != g_mon.end() && it->second == m) || MonitorFromWindow(x, MONITOR_DEFAULTTONEAREST) == m) fr.push_back(x);
    }
    for (HWND x : fr) Rejoin(x);
}

// b sta oltre il bordo di a nella direzione vk? dist = distanza fra i bordi, ov = sovrapposizione sull'altro asse
static bool Beyond(const RECT& a, const RECT& b, int vk, int tol, long long* dist, long long* ov) {
    auto overlap = [](long a1, long a2, long b1, long b2) { return (long long)std::max(0L, std::min(a2, b2) - std::max(a1, b1)); };
    switch (vk) {
    case VK_LEFT:  if (b.right > a.left + tol) return false;  *dist = a.left - b.right;  *ov = overlap(a.top, a.bottom, b.top, b.bottom); return true;
    case VK_RIGHT: if (b.left < a.right - tol) return false;  *dist = b.left - a.right;  *ov = overlap(a.top, a.bottom, b.top, b.bottom); return true;
    case VK_UP:    if (b.bottom > a.top + tol) return false;  *dist = a.top - b.bottom;  *ov = overlap(a.left, a.right, b.left, b.right); return true;
    default:       if (b.top < a.bottom - tol) return false;  *dist = b.top - a.bottom;  *ov = overlap(a.left, a.right, b.left, b.right); return true;
    }
}
// la scelta migliore: prima chi e' affacciato (sovrapposizione > 0), poi il piu' vicino, poi il piu' affacciato
static bool Better(long long d, long long ov, long long bd, long long bov) {
    bool f = ov > 0, bf = bov > 0;
    if (f != bf) return f;
    if (d != bd) return d < bd;
    return ov > bov;
}
struct MonList { std::vector<std::pair<HMONITOR, RECT>> v; };
static BOOL CALLBACK CollectMon(HMONITOR m, HDC, LPRECT r, LPARAM l) { ((MonList*)l)->v.push_back({ m, *r }); return TRUE; }
static HMONITOR MonitorToward(HMONITOR from, int vk) {
    MONITORINFO mi{ sizeof mi }; if (!GetMonitorInfoW(from, &mi)) return nullptr;
    MonList ml; EnumDisplayMonitors(nullptr, nullptr, CollectMon, (LPARAM)&ml);
    HMONITOR best = nullptr; long long bd = LLONG_MAX, bov = -1;
    for (auto& m : ml.v) {
        if (m.first == from) continue;
        long long d, ov;
        if (!Beyond(mi.rcMonitor, m.second, vk, 8, &d, &ov)) continue;
        if (!best || Better(d, ov, bd, bov)) { best = m.first; bd = d; bov = ov; }
    }
    return best;
}
static const wchar_t* KeyName(int vk) { return vk == VK_LEFT ? L"sinistra" : vk == VK_RIGHT ? L"destra" : vk == VK_UP ? L"su" : vk == VK_DOWN ? L"giu'" : L"F"; }
static void OnKey(int vk) {
    HWND h = GetAncestor(GetForegroundWindow(), GA_ROOT);
    if (!h) return;
    wchar_t cls[64] = L""; GetClassNameW(h, cls, 64);
    if (g_free.count(h)) { Rejoin(h); if (vk == 'F') return; }   // finestra libera: prima torna nella griglia
    auto dm = g_mon.find(h);
    if (dm != g_mon.end() && !dm->second) {                   // il suo schermo e' spento: resta su quello dove si trova
        HMONITOR cur = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
        MoveTo(h, cur, false); Retile(cur);
    }
    if (vk == 'F') {                                          // stacca / riattacca dalla griglia
        if (g_float.count(h)) {
            g_float.erase(h); g_spot.erase(h);
            if (Tileable(h)) { Adopt(h, MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST)); Retile(g_mon[h], h); }
            Log(L"Win+Maiusc+F: %s di nuovo nella griglia", cls);
        } else if (g_mon.count(h)) {
            HMONITOR m = g_mon[h]; g_float.insert(h); Forget(h);
            MONITORINFO mi{ sizeof mi }; GetMonitorInfoW(m, &mi); RECT w = mi.rcWork;
            int W = (w.right - w.left) * 6 / 10, H = (w.bottom - w.top) * 6 / 10;
            Place(h, RECT{ w.left + (w.right - w.left - W) / 2, w.top + (w.bottom - w.top - H) / 2, w.left + (w.right - w.left + W) / 2, w.top + (w.bottom - w.top + H) / 2 });
            SetWindowPos(h, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
            Remember(h);
            Log(L"Win+Maiusc+F: %s staccata dalla griglia", cls);
        }
        return;
    }
    if (!Tileable(h)) { Log(L"Win+Maiusc+%s: %s non si puo' affiancare", KeyName(vk), cls); return; }
    if (!g_mon.count(h)) Adopt(h, MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST));
    HMONITOR m = g_mon[h];
    // 1) finestra accanto nella direzione, sullo stesso monitor (in base ai riquadri della griglia)
    auto slots = Slots(m);
    RECT hs{}; bool have = false;
    for (auto& s : slots) if (s.first == h) { hs = s.second; have = true; }
    if (!have) FrameRect(h, &hs);
    HWND best = nullptr; long long bd = LLONG_MAX, bov = -1;
    for (auto& s : slots) {
        if (s.first == h) continue;
        long long d, ov;
        if (!Beyond(hs, s.second, vk, 4, &d, &ov) || ov <= 0) continue;
        if (!best || Better(d, ov, bd, bov)) { best = s.first; bd = d; bov = ov; }
    }
    if (best) {
        auto a = std::find(g_order.begin(), g_order.end(), h), b = std::find(g_order.begin(), g_order.end(), best);
        if (a != g_order.end() && b != g_order.end()) std::iter_swap(a, b);
        Retile(m, h);
        Log(L"Win+Maiusc+%s: %s scambiata con la finestra accanto", KeyName(vk), cls);
        return;
    }
    // 2) al bordo: passa al monitor che sta fisicamente in quella direzione
    HMONITOR to = MonitorToward(m, vk);
    if (!to) { Log(L"Win+Maiusc+%s: nessun monitor in quella direzione", KeyName(vk)); return; }
    MoveTo(h, to, vk == VK_RIGHT || vk == VK_DOWN);          // entra dal lato da cui arriva
    Retile(m); Retile(to, h);
    for (auto& s : Slots(to)) if (s.first == h) SetCursorPos((s.second.left + s.second.right) / 2, (s.second.top + s.second.bottom) / 2);
    Log(L"Win+Maiusc+%s: %s spostata sul monitor accanto", KeyName(vk), cls);
}

// gli schermi sono cambiati (spento col blocco o la sospensione, riacceso, risoluzione, ...). Ogni finestra resta
// legata al suo schermo fisico: se manca, resta dove Windows l'ha appoggiata (fuori dalla griglia degli altri);
// quando lo schermo torna, torna al suo posto.
static void OnTopology() {
    if (!g_tiling) return;
    g_target.clear();
    MonList ml; EnumDisplayMonitors(nullptr, nullptr, CollectMon, (LPARAM)&ml);
    std::map<std::wstring, std::pair<HMONITOR, RECT>> cur;
    for (auto& m : ml.v) cur[MonKey(m.first)] = { m.first, m.second };
    std::set<HWND> away, back;
    for (auto& kv : g_mon) {
        auto hk = g_home.find(kv.first);
        auto c = hk != g_home.end() ? cur.find(hk->second) : cur.end();
        if (c == cur.end()) { kv.second = nullptr; away.insert(kv.first); continue; }
        if (!kv.second) back.insert(kv.first);
        kv.second = c->second.first;                         // handle nuovo dello stesso schermo
    }
    for (auto& s : g_spot) {
        HWND h = s.first; if (!IsWindow(h)) continue;
        auto c = cur.find(s.second.key);
        if (c == cur.end()) { s.second.away = true; away.insert(h); continue; }
        if (!s.second.away) continue;
        s.second.away = false;
        if (IsIconic(h) || IsZoomed(h)) continue;
        RECT t = s.second.r; OffsetRect(&t, c->second.second.left, c->second.second.top);
        RECT f; if (FrameRect(h, &f) && Near(f, t, 2)) continue;
        Place(h, t); back.insert(h);
    }
    g_waiting = !away.empty();
    RetileAll();
    std::wstring sig;
    for (auto& c : cur) { RECT r = c.second.second; wchar_t b[48]; swprintf_s(b, L" %dx%d", (int)(r.right - r.left), (int)(r.bottom - r.top)); sig += b; }
    if (sig != g_lastSig || (int)away.size() != g_lastAway || !back.empty())
        Log(L"schermi cambiati: %u collegati (%s ), %u finestre aspettano il loro schermo, %u tornate al loro posto",
            (unsigned)cur.size(), sig.c_str(), (unsigned)away.size(), (unsigned)back.size());
    g_lastSig = sig; g_lastAway = (int)away.size();
}
// uno schermo non si e' riacceso (scollegato davvero): le sue finestre restano sugli schermi dove si trovano ora
static void Settle() {
    g_waiting = false; g_lastAway = 0;
    unsigned n = 0;
    for (auto& kv : g_mon) if (!kv.second && IsWindow(kv.first)) { SetMon(kv.first, MonitorFromWindow(kv.first, MONITOR_DEFAULTTONEAREST)); n++; }
    std::vector<HWND> loose;
    for (auto& s : g_spot) if (s.second.away && IsWindow(s.first)) loose.push_back(s.first);
    for (HWND h : loose) { g_target.erase(h); Remember(h); }
    RetileAll();
    Log(L"uno schermo non si e' riacceso: %u finestre restano sugli schermi collegati", n + (unsigned)loose.size());
}

static void CALLBACK OnEvent(HWINEVENTHOOK, DWORD ev, HWND h, LONG obj, LONG child, DWORD, DWORD) {
    if (!h || obj != OBJID_WINDOW || child != CHILDID_SELF || !g_msg) return;
    switch (ev) {
    case EVENT_OBJECT_SHOW: {
        // stesso thread della finestra di servizio (eventi "fuori contesto"): niente concorrenza sulla mappa
        if (g_tiling && g_showPt.size() < 512 && GetAncestor(h, GA_ROOT) == h) { POINT p; if (GetCursorPos(&p)) g_showPt[h] = p; }
        PostMessageW(g_msg, WM_TL_NEW, (WPARAM)h, 0);
        break; }
    case EVENT_SYSTEM_MINIMIZEEND: case EVENT_OBJECT_UNCLOAKED: PostMessageW(g_msg, WM_TL_NEW, (WPARAM)h, 1); break;
    case EVENT_OBJECT_HIDE: case EVENT_OBJECT_DESTROY:          // chiusa (lParam 1)
        if (g_tiling) PostMessageW(g_msg, WM_TL_GONE, (WPARAM)h, 1);
        break;
    case EVENT_SYSTEM_MINIMIZESTART: case EVENT_OBJECT_CLOAKED:  // ridotta a icona / altro desktop virtuale
        if (g_tiling) PostMessageW(g_msg, WM_TL_GONE, (WPARAM)h, 0);
        break;
    case EVENT_SYSTEM_MOVESIZESTART: PostMessageW(g_msg, WM_TL_DRAG, (WPARAM)h, 0); break;
    case EVENT_SYSTEM_MOVESIZEEND: PostMessageW(g_msg, WM_TL_MOVED, (WPARAM)h, 0); break;
    case EVENT_SYSTEM_FOREGROUND: if (g_tiling) PostMessageW(g_msg, WM_TL_FG, (WPARAM)h, 0); break;
    }
}
static LRESULT CALLBACK Kbd(int code, WPARAM w, LPARAM l) {
    if (code == HC_ACTION && g_tiling) {
        auto* k = (KBDLLHOOKSTRUCT*)l;
        DWORD vk = k->vkCode & 0xFF;
        bool down = w == WM_KEYDOWN || w == WM_SYSKEYDOWN, up = w == WM_KEYUP || w == WM_SYSKEYUP;
        if (up && g_swallow[vk]) { g_swallow[vk] = false; return 1; }
        if (down && k->dwExtraInfo != 0x4E595849 /* tasti generati da Nyxia */ && (vk == VK_LEFT || vk == VK_RIGHT || vk == VK_UP || vk == VK_DOWN || vk == 'F')) {
            if (g_swallow[vk]) return 1;                     // ripetizione del tasto tenuto premuto: una mossa sola
            bool win = ((GetAsyncKeyState(VK_LWIN) | GetAsyncKeyState(VK_RWIN)) & 0x8000) != 0;
            bool shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0, ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0, alt = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
            if (win && shift && !ctrl && !alt) {
                HWND fg = GetAncestor(GetForegroundWindow(), GA_ROOT);
                if (fg && (g_mon.count(fg) || g_float.count(fg) || g_free.count(fg) || Tileable(fg))) {
                    // tasto neutro: ne' Windows ne' il menu Start XP devono credere che il tasto Windows sia stato premuto da solo
                    INPUT in[2]{}; in[0].type = in[1].type = INPUT_KEYBOARD; in[0].ki.wVk = in[1].ki.wVk = 0xE8; in[1].ki.dwFlags = KEYEVENTF_KEYUP;
                    SendInput(2, in, sizeof(INPUT));
                    g_swallow[vk] = true;
                    PostMessageW(g_msg, WM_TL_KEY, vk, 0);
                    return 1;
                }
            }
        }
    }
    return CallNextHookEx(g_kbd, code, w, l);
}
static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_TL_NEW: {
        HWND x = (HWND)w; ULONGLONG now = GetTickCount64();
        bool own = l != 0;
        if (!own) g_shownAt[x] = now;
        else { auto s = g_shownAt.find(x); if (s != g_shownAt.end() && now - s->second < 4000) own = false; }   // app nata "nascosta": e' nuova
        auto p = g_pending.find(x);
        if (p != g_pending.end()) { p->second.t = now; p->second.own = p->second.own && own; }
        else g_pending[x] = Pending{ now, own };
        return 0; }
    case WM_TL_GONE: {
        HWND x = (HWND)w;
        g_pending.erase(x); g_showPt.erase(x); if (g_drag == x) g_drag = nullptr;
        auto it = g_mon.find(x);
        HMONITOR m = it != g_mon.end() ? it->second : nullptr;
        Forget(x);
        if (l && m) FillAfterClose(m);
        return 0; }
    case WM_TL_DRAG: OnDragStart((HWND)w); return 0;
    case WM_TL_MOVED: OnMoved((HWND)w); return 0;
    case WM_TL_KEY: OnKey((int)w); return 0;
    case WM_TL_FG: OnForeground((HWND)w); return 0;
    case WM_TIMER: {
        if (w == 2) { KillTimer(h, 2); OnTopology(); SetTimer(h, 3, 2500, nullptr); return 0; }
        if (w == 3) { KillTimer(h, 3); OnTopology(); return 0; }   // seconda passata: Windows a volte risposta dopo
        ULONGLONG now = GetTickCount64();
        for (auto it = g_pending.begin(); it != g_pending.end();) {
            if (now - it->second.t >= 250) { HWND x = it->first; bool own = it->second.own; it = g_pending.erase(it); OnNew(x, own); } else ++it;
        }
        for (auto it = g_shownAt.begin(); it != g_shownAt.end();) { if (now - it->second > 5000) it = g_shownAt.erase(it); else ++it; }
        // pulizia: finestre chiuse senza evento
        for (auto it = g_mon.begin(); it != g_mon.end();) { if (!IsWindow(it->first)) { HMONITOR mm = it->second; HWND x = it->first; it = g_mon.erase(it); g_home.erase(x); g_order.erase(std::remove(g_order.begin(), g_order.end(), x), g_order.end()); Retile(mm); } else ++it; }
        for (auto it = g_float.begin(); it != g_float.end();) { if (!IsWindow(*it)) it = g_float.erase(it); else ++it; }
        for (auto it = g_spot.begin(); it != g_spot.end();) { if (!IsWindow(it->first)) it = g_spot.erase(it); else ++it; }
        for (auto it = g_home.begin(); it != g_home.end();) { if (!g_mon.count(it->first)) it = g_home.erase(it); else ++it; }
        // uno schermo spento non torna entro 30 secondi da quando sei di nuovo davanti al PC: scollegato davvero
        if (g_waiting && !g_locked && g_displayOn && now - std::max(g_topoAt, g_wakeAt) > 30000) Settle();
        // finestre libere: chiuse -> si dimenticano; "ingrandite" (doppio clic sulla barra del titolo, pulsante
        // ingrandisci, Win+Su) -> al posto dello schermo intero tornano nella griglia
        std::vector<HWND> back;
        for (auto it = g_free.begin(); it != g_free.end();) {
            if (!IsWindow(*it)) { it = g_free.erase(it); continue; }
            if (g_tiling && *it != g_drag && IsZoomed(*it)) back.push_back(*it);
            ++it;
        }
        for (HWND x : back) Rejoin(x);
        // finestre della griglia a schermo intero: il loro posto resta riservato; quando escono dallo schermo intero
        // tornano nella griglia dello schermo dove erano a schermo intero
        std::vector<std::pair<HWND, HMONITOR>> unmax;
        if (g_tiling) for (auto& kv : g_mon) {
            HWND x = kv.first;
            if (g_free.count(x) || !kv.second || !IsWindow(x)) continue;
            if (IsZoomed(x)) {
                if (x == g_drag || g_target.count(x)) continue;          // la stiamo rimettendo noi nella griglia
                HMONITOR zm = MonitorFromWindow(x, MONITOR_DEFAULTTONEAREST);
                auto mx = g_max.find(x);
                if (mx == g_max.end()) { g_max[x] = zm; wchar_t c[64] = L""; GetClassNameW(x, c, 64); Log(L"schermo intero: %s", c); }
                else mx->second = zm;
            } else {
                auto mx = g_max.find(x);
                if (mx == g_max.end()) continue;
                HMONITOR zm = mx->second; g_max.erase(mx);
                if (x != g_drag && !IsIconic(x)) unmax.push_back({ x, zm });   // trascinata: diventa libera (OnMoved)
            }
        }
        for (auto& u : unmax) Unmaximized(u.first, u.second);
        for (auto it = g_max.begin(); it != g_max.end();) { if (!g_mon.count(it->first)) it = g_max.erase(it); else ++it; }
        for (auto it = g_ratio.begin(); it != g_ratio.end();) { if (!g_mon.count(it->first)) it = g_ratio.erase(it); else ++it; }
        for (auto it = g_pin.begin(); it != g_pin.end();) { if (!IsWindow(it->first) || !g_free.count(it->first) || !g_mon.count(it->second.anchor)) it = g_pin.erase(it); else ++it; }
        Verify();
        return 0; }
    case WM_DISPLAYCHANGE:                                    // schermi cambiati: si aspetta che si assestino (arrivano a raffica)
        g_topoAt = GetTickCount64(); g_target.clear();
        SetTimer(h, 2, 800, nullptr); return 0;
    case WM_SETTINGCHANGE:                                    // la barra ha cambiato lo spazio libero (avvio, dimensione)
        if (w == SPI_SETWORKAREA) SetTimer(h, 2, 800, nullptr);
        return 0;
    case WM_WTSSESSION_CHANGE:
        if (w == WTS_SESSION_LOCK) g_locked = true;
        else if (w == WTS_SESSION_UNLOCK) { g_locked = false; g_wakeAt = GetTickCount64(); SetTimer(h, 2, 800, nullptr); }
        return 0;
    case WM_POWERBROADCAST:
        if (w == PBT_POWERSETTINGCHANGE) {
            auto* ps = (POWERBROADCAST_SETTING*)l;
            if (ps && ps->PowerSetting == GUID_CONSOLE_DISPLAY_STATE && ps->DataLength >= sizeof(DWORD)) {
                bool on = *(DWORD*)ps->Data != 0;
                if (on && !g_displayOn) g_wakeAt = GetTickCount64();
                g_displayOn = on;
            }
        } else if (w == PBT_APMRESUMEAUTOMATIC || w == PBT_APMRESUMESUSPEND) { g_wakeAt = GetTickCount64(); SetTimer(h, 2, 800, nullptr); }
        return TRUE;
    }
    return DefWindowProcW(h, m, w, l);
}
static BOOL CALLBACK AdoptExisting(HWND h, LPARAM) {
    if (Tileable(h)) Adopt(h, MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST));
    return TRUE;
}

void Start(bool tiling) {
    if (!g_msg) {
        WNDCLASSEXW wc{ sizeof wc }; wc.lpfnWndProc = Proc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"NyxiaXP.Tiler";
        RegisterClassExW(&wc);
        g_msg = CreateWindowExW(WS_EX_TOOLWINDOW, L"NyxiaXP.Tiler", L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        DWORD f = WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS;
        g_hooks[0] = SetWinEventHook(EVENT_OBJECT_SHOW, EVENT_OBJECT_HIDE, nullptr, OnEvent, 0, 0, f);
        g_hooks[1] = SetWinEventHook(EVENT_OBJECT_DESTROY, EVENT_OBJECT_DESTROY, nullptr, OnEvent, 0, 0, f);
        g_hooks[2] = SetWinEventHook(EVENT_SYSTEM_MOVESIZESTART, EVENT_SYSTEM_MOVESIZEEND, nullptr, OnEvent, 0, 0, f);
        g_hooks[3] = SetWinEventHook(EVENT_SYSTEM_MINIMIZESTART, EVENT_SYSTEM_MINIMIZEEND, nullptr, OnEvent, 0, 0, f);
        g_hooks[4] = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, OnEvent, 0, 0, f);
        g_hooks[5] = SetWinEventHook(EVENT_OBJECT_CLOAKED, EVENT_OBJECT_UNCLOAKED, nullptr, OnEvent, 0, 0, f);
        SetTimer(g_msg, 1, 120, nullptr);
        WTSRegisterSessionNotification(g_msg, NOTIFY_FOR_THIS_SESSION);
        g_pwr = RegisterPowerSettingNotification(g_msg, &GUID_CONSOLE_DISPLAY_STATE, DEVICE_NOTIFY_WINDOW_HANDLE);
    }
    bool was = g_tiling;
    g_tiling = tiling;
    if (tiling && !g_kbd) g_kbd = SetWindowsHookExW(WH_KEYBOARD_LL, Kbd, GetModuleHandleW(nullptr), 0);
    if (!tiling && g_kbd) { UnhookWindowsHookEx(g_kbd); g_kbd = nullptr; }
    if (tiling && !was) {                                     // le finestre gia' aperte entrano nella griglia del loro monitor
        g_order.clear(); g_mon.clear(); g_home.clear(); g_spot.clear(); g_max.clear(); g_ratio.clear(); g_pin.clear(); g_waiting = false;
        EnumWindows(AdoptExisting, 0);
        std::reverse(g_order.begin(), g_order.end());          // dalla piu' vecchia in basso alla piu' recente
        RetileAll();
        Log(L"affiancamento finestre attivo (%u finestre)", (unsigned)g_order.size());
    }
    if (!tiling && was) { g_order.clear(); g_mon.clear(); g_home.clear(); g_spot.clear(); g_float.clear(); g_free.clear(); g_target.clear(); g_max.clear(); g_ratio.clear(); g_pin.clear(); g_waiting = false; Log(L"affiancamento finestre disattivato"); }
}
void Stop() {
    for (auto& hk : g_hooks) if (hk) { UnhookWinEvent(hk); hk = nullptr; }
    if (g_kbd) { UnhookWindowsHookEx(g_kbd); g_kbd = nullptr; }
    if (g_pwr) { UnregisterPowerSettingNotification(g_pwr); g_pwr = nullptr; }
    if (g_msg) { WTSUnRegisterSessionNotification(g_msg); DestroyWindow(g_msg); g_msg = nullptr; }
    g_tiling = false; g_order.clear(); g_mon.clear(); g_home.clear(); g_spot.clear(); g_float.clear(); g_free.clear(); g_pending.clear(); g_target.clear(); g_shownAt.clear(); g_showPt.clear(); g_drag = nullptr; g_waiting = false; g_max.clear(); g_ratio.clear(); g_pin.clear();
}

}   // namespace Tiler
