// Nyxia XP - finestra di copia file in stile Windows XP.
//
// La copia/spostamento/eliminazione resta QUELLA DI WINDOWS (stessa sicurezza, stessi conflitti,
// stesse prestazioni). La finestra originale di Windows 11 (OperationStatusWindow) viene resa
// invisibile e al suo posto appare la finestra XP: cartelle animate con i fogli che volano, barra
// di avanzamento a blocchi verdi e dettagli avanzati (velocita' con grafico, byte, elementi, tempi).
// I comandi (Annulla, Pausa, Sostituisci/Ignora) vengono inoltrati alla finestra vera tramite
// UI Automation. Qualsiasi richiesta che la finestra XP non conosce (errori, permessi, scelta file
// per file) fa ricomparire subito la finestra originale: niente resta mai bloccato.
#include "luna.h"
#include "i18n.h"
#include <UIAutomation.h>
#include <shobjidl.h>
#pragma comment(lib, "uiautomationcore.lib")

using namespace Gdiplus;

namespace CopySkin {

#define WM_COPY_SNAPSHOT (WM_APP + 210)

// ------------------------------------------------------------------ istantanea dello stato
struct TileSnap {
    std::wstring tile, startText, from, to, summary, item, timeLeft, itemsLeft, conflictText;
    double progress = -1;            // 0..1, -1 = indeterminato
    bool paused = false, hasPause = false, hasCancel = false, conflict = false, unknown = false;
};
struct WinSnap { HWND hwnd; bool visible; std::vector<TileSnap> tiles; };
struct Snapshot { std::vector<WinSnap> wins; };

struct Cmd { HWND hwnd; std::wstring tile, aid; bool closeWindow = false; };

static std::thread g_worker;
static std::atomic<bool> g_run{ false };
static std::mutex g_cmdMx;
static std::vector<Cmd> g_cmds;
static HWND g_msgWnd = nullptr;
static Config g_cfg;
static std::map<HWND, LONG> g_hidden;          // finestre originali nascoste -> stile originale
static std::mutex g_hiddenMx;
static std::set<HWND> g_revealed;              // finestre mostrate per un'interazione che solo Windows sa gestire
static std::set<HWND> g_keepShown;             // le stesse, lette anche dal thread di lettura (protette da g_hiddenMx)

// ------------------------------------------------------------------ nascondi / mostra la finestra originale
static void HideNative(HWND h) {
    std::lock_guard<std::mutex> lk(g_hiddenMx);
    if (g_hidden.count(h) || g_keepShown.count(h)) return;     // una domanda di Windows in attesa resta visibile
    LONG ex = GetWindowLongW(h, GWL_EXSTYLE);
    g_hidden[h] = ex;
    SetWindowLongW(h, GWL_EXSTYLE, (ex | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW) & ~WS_EX_APPWINDOW);
    SetLayeredWindowAttributes(h, 0, 0, LWA_ALPHA);
    ITaskbarList* tl = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&tl)))) { tl->HrInit(); tl->DeleteTab(h); tl->Release(); }
}
static void ShowNative(HWND h) {
    std::lock_guard<std::mutex> lk(g_hiddenMx);
    auto it = g_hidden.find(h);
    if (it == g_hidden.end()) return;
    if (IsWindow(h)) {
        SetLayeredWindowAttributes(h, 0, 255, LWA_ALPHA);
        SetWindowLongW(h, GWL_EXSTYLE, it->second);
        SetWindowPos(h, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        if (IsWindowVisible(h)) {
            ITaskbarList* tl = nullptr;
            if (SUCCEEDED(CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&tl)))) { tl->HrInit(); tl->AddTab(h); tl->Release(); }
        }
    }
    g_hidden.erase(it);
}
// domanda che solo Windows sa gestire: la finestra vera ricompare e resta visibile finche' non ha risposta
// (il thread di lettura nasconde ogni finestra nuova: senza questo segno la rinasconderebbe subito)
static void Reveal(HWND h) {
    { std::lock_guard<std::mutex> lk(g_hiddenMx); g_keepShown.insert(h); }
    ShowNative(h);
    SetWindowPos(h, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SetForegroundWindow(h);
    FLASHWINFO fi{ sizeof fi, h, FLASHW_ALL | FLASHW_TIMERNOFG, 3, 0 }; FlashWindowEx(&fi);
}
static void Conceal(HWND h) {
    { std::lock_guard<std::mutex> lk(g_hiddenMx); g_keepShown.erase(h); }
    HideNative(h);
}
static void Forget(HWND h) { std::lock_guard<std::mutex> lk(g_hiddenMx); g_keepShown.erase(h); }
void EmergencyRestore() {
    std::vector<HWND> v;
    { std::lock_guard<std::mutex> lk(g_hiddenMx); for (auto& kv : g_hidden) v.push_back(kv.first); }
    for (HWND h : v) ShowNative(h);
}

// ------------------------------------------------------------------ lettura UI Automation (thread dedicato)
static IUIAutomation* A = nullptr;
static IUIAutomationCacheRequest* g_cache = nullptr;

static std::wstring CachedStr(IUIAutomationElement* e, PROPERTYID id) {
    VARIANT v; VariantInit(&v); std::wstring r;
    if (SUCCEEDED(e->GetCachedPropertyValue(id, &v)) && v.vt == VT_BSTR && v.bstrVal) r = v.bstrVal;
    VariantClear(&v); return r;
}
static int CachedInt(IUIAutomationElement* e, PROPERTYID id) {
    VARIANT v; VariantInit(&v); int r = 0;
    if (SUCCEEDED(e->GetCachedPropertyValue(id, &v)) && v.vt == VT_I4) r = v.lVal;
    VariantClear(&v); return r;
}
static double CachedDbl(IUIAutomationElement* e, PROPERTYID id, double def) {
    VARIANT v; VariantInit(&v); double r = def;
    if (SUCCEEDED(e->GetCachedPropertyValue(id, &v)) && v.vt == VT_R8) r = v.dblVal;
    VariantClear(&v); return r;
}
static IUIAutomationElement* FindById(IUIAutomationElement* root, const std::wstring& aid, TreeScope scope = TreeScope_Descendants) {
    VARIANT v; v.vt = VT_BSTR; v.bstrVal = SysAllocString(aid.c_str());
    IUIAutomationCondition* c = nullptr; A->CreatePropertyCondition(UIA_AutomationIdPropertyId, v, &c); VariantClear(&v);
    IUIAutomationElement* r = nullptr; if (c) { root->FindFirst(scope, c, &r); c->Release(); }
    return r;
}
static void Invoke(IUIAutomationElement* e) {
    IUIAutomationInvokePattern* ip = nullptr;
    if (e && SUCCEEDED(e->GetCurrentPatternAs(UIA_InvokePatternId, IID_PPV_ARGS(&ip))) && ip) { ip->Invoke(); ip->Release(); }
}

static void ReadWindow(HWND h, WinSnap& ws, std::set<HWND>& expanded) {
    IUIAutomationElement* root = nullptr;
    if (FAILED(A->ElementFromHandle(h, &root)) || !root) return;
    IUIAutomationCondition* tc = nullptr; A->CreateTrueCondition(&tc);
    IUIAutomationElementArray* all = nullptr;
    root->FindAllBuildCache(TreeScope_Descendants, tc, g_cache, &all);
    int n = 0; if (all) all->get_Length(&n);
    // gli elementi arrivano in ordine di albero: ogni eltTileN apre una nuova operazione
    TileSnap* cur = nullptr; RECT curRect{};
    bool haveItemsLeft = false; IUIAutomationElement* modeBtn = nullptr;
    for (int i = 0; i < n; i++) {
        IUIAutomationElement* e = nullptr; all->GetElement(i, &e); if (!e) continue;
        std::wstring aid = CachedStr(e, UIA_AutomationIdPropertyId), name = CachedStr(e, UIA_NamePropertyId);
        int ct = CachedInt(e, UIA_ControlTypePropertyId);
        RECT er{};
        { VARIANT v; VariantInit(&v);
          if (SUCCEEDED(e->GetCachedPropertyValue(UIA_BoundingRectanglePropertyId, &v)) && (v.vt == (VT_R8 | VT_ARRAY)) && v.parray) {
              double* d = nullptr; SafeArrayAccessData(v.parray, (void**)&d);
              if (d) er = RECT{ (LONG)d[0], (LONG)d[1], (LONG)(d[0] + d[2]), (LONG)(d[1] + d[3]) };
              SafeArrayUnaccessData(v.parray); }
          VariantClear(&v); }
        // la barra del titolo e tutto cio' che sta fuori dal riquadro dell'operazione non appartiene al riquadro
        if (ct == UIA_TitleBarControlTypeId || ct == UIA_MenuBarControlTypeId) { cur = nullptr; e->Release(); continue; }
        if (cur && aid.rfind(L"eltTile", 0) != 0 && !IsRectEmpty(&er) && !IsRectEmpty(&curRect)) {
            RECT in; if (!IntersectRect(&in, &er, &curRect) || (in.right - in.left) * (in.bottom - in.top) < (er.right - er.left) * (er.bottom - er.top) / 2) {
                if (aid == L"eltDisplayModeBtn") { modeBtn = e; e->AddRef(); }
                e->Release(); continue;
            }
        }
        if (aid.rfind(L"eltTile", 0) == 0) { ws.tiles.push_back({}); cur = &ws.tiles.back(); cur->tile = aid; curRect = er; }
        else if (aid == L"eltDisplayModeBtn") { modeBtn = e; e->AddRef(); }
        else if (cur) {
            if (aid == L"eltStartText") cur->startText = name;
            else if (aid == L"eltFirstLocation") cur->from = name;
            else if (aid == L"eltSecondLocation") cur->to = name;
            else if (aid == L"eltSummary") cur->summary = name;
            else if (aid == L"eltItemName") cur->item = name;
            else if (aid == L"eltTimeRemaining") cur->timeLeft = name;
            else if (aid == L"eltItemsRemaining") { cur->itemsLeft = name; haveItemsLeft = true; }
            else if (aid == L"eltConflictInterruptDescription" || aid == L"eltInterruptDescription") cur->conflictText = name;
            else if (aid == L"eltProgressBar") cur->progress = CachedDbl(e, UIA_RangeValueValuePropertyId, -1000) / 1000.0;
            else if (aid == L"eltPauseButton") {
                cur->hasPause = true;
                static std::map<std::wstring, std::wstring> first;            // nome iniziale (operazione attiva) per finestra+riquadro
                if (first.size() > 256) first.clear();                        // finestre chiuse da tempo: non crescere all'infinito
                std::wstring key = std::to_wstring((ULONG_PTR)h) + L"|" + cur->tile;
                if (!first.count(key)) first[key] = name;
                cur->paused = name != first[key];
            }
            else if (aid == L"eltCancelButton") cur->hasCancel = true;
            else if (aid == L"IdTileKeepSource" || aid == L"IdTileKeepDest" || aid == L"IdTileDecideForEach") cur->conflict = true;
            else if (ct == UIA_ButtonControlTypeId || ct == UIA_CheckBoxControlTypeId || ct == UIA_RadioButtonControlTypeId || ct == UIA_EditControlTypeId || ct == UIA_ListControlTypeId)
                cur->unknown = true;                                   // richiesta che solo Windows sa gestire
        }
        e->Release();
    }
    for (auto& t : ws.tiles) {
        if (t.progress < -0.5) {
            t.progress = -1;
            // ripiego: percentuale dal testo di riepilogo ("Completamento operazione: 37%")
            size_t pc = t.summary.rfind(L'%');
            if (pc != std::wstring::npos) {
                size_t b = pc; while (b > 0 && iswdigit(t.summary[b - 1])) b--;
                if (b < pc) t.progress = _wtoi(t.summary.substr(b, pc - b).c_str()) / 100.0;
            }
        }
    }
    // mostra i dettagli (velocita'/elementi) nella finestra nascosta: servono per i nostri dettagli avanzati
    if (modeBtn) {
        if (!haveItemsLeft && !expanded.count(h) && !ws.tiles.empty() && !ws.tiles[0].conflict) { Invoke(modeBtn); expanded.insert(h); }
        modeBtn->Release();
    }
    if (all) all->Release();
    tc->Release(); root->Release();
}

static void WorkerMain() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&A)))) { CoUninitialize(); return; }
    IUIAutomation2* a2 = nullptr;
    if (SUCCEEDED(A->QueryInterface(IID_PPV_ARGS(&a2)))) { a2->put_ConnectionTimeout(2000); a2->put_TransactionTimeout(2000); a2->Release(); }
    A->CreateCacheRequest(&g_cache);
    g_cache->AddPattern(UIA_RangeValuePatternId);
    for (PROPERTYID p : { UIA_AutomationIdPropertyId, UIA_NamePropertyId, UIA_ControlTypePropertyId, UIA_RangeValueValuePropertyId, UIA_BoundingRectanglePropertyId })
        g_cache->AddProperty(p);
    std::set<HWND> expanded;
    while (g_run) {
        // comandi dall'interfaccia XP
        std::vector<Cmd> cmds;
        { std::lock_guard<std::mutex> lk(g_cmdMx); cmds.swap(g_cmds); }
        for (auto& c : cmds) {
            if (c.closeWindow) { PostMessageW(c.hwnd, WM_CLOSE, 0, 0); continue; }
            IUIAutomationElement* root = nullptr;
            if (SUCCEEDED(A->ElementFromHandle(c.hwnd, &root)) && root) {
                IUIAutomationElement* tile = c.tile.empty() ? nullptr : FindById(root, c.tile);
                IUIAutomationElement* b = FindById(tile ? tile : root, c.aid);
                if (b) { Invoke(b); b->Release(); }
                if (tile) tile->Release();
                root->Release();
            }
        }
        // finestre di avanzamento di Windows
        auto* snap = new Snapshot();
        for (HWND h = nullptr; (h = FindWindowExW(nullptr, h, L"OperationStatusWindow", nullptr));) {
            WinSnap ws{ h, IsWindowVisible(h) != 0 };
            if (ws.visible) { HideNative(h); ReadWindow(h, ws, expanded); }
            snap->wins.push_back(std::move(ws));
        }
        for (auto it = expanded.begin(); it != expanded.end();) it = IsWindow(*it) ? std::next(it) : expanded.erase(it);
        // tutto cio' che serve dall'istantanea va letto PRIMA di consegnarla: appena inviata, la finestra la usa e
        // la cancella (leggerla dopo faceva arrestare l'agente: 15/12 e 17/12, lettura di memoria gia' liberata)
        bool busy = false; for (auto& w : snap->wins) if (w.visible) busy = true;
        if (!PostMessageW(g_msgWnd, WM_COPY_SNAPSHOT, 0, (LPARAM)snap)) delete snap;
        snap = nullptr;
        for (int i = 0; i < (busy ? 5 : 12) && g_run; i++) Sleep(25);     // 5 Hz durante una copia, ~3 Hz a riposo
    }
    if (g_cache) { g_cache->Release(); g_cache = nullptr; }
    A->Release(); A = nullptr;
    CoUninitialize();
}
static void Send(HWND h, const std::wstring& tile, const std::wstring& aid, bool close = false) {
    std::lock_guard<std::mutex> lk(g_cmdMx); g_cmds.push_back({ h, tile, aid, close });
}

// ------------------------------------------------------------------ formattazione
static double ParseNum(std::wstring s) {
    std::wstring t; for (wchar_t c : s) if (iswdigit(c) || c == L',' || c == L'.') t += c;
    if (t.empty()) return -1;
    size_t comma = t.find(L','), dot = t.find(L'.');
    if (comma != std::wstring::npos) { t.erase(std::remove(t.begin(), t.end(), L'.'), t.end()); std::replace(t.begin(), t.end(), L',', L'.'); }
    else if (dot != std::wstring::npos && t.size() - dot - 1 == 3) t.erase(std::remove(t.begin(), t.end(), L'.'), t.end());   // separatore delle migliaia
    return _wtof(t.c_str());
}
static double ParseBytes(const std::wstring& s) {
    double v = ParseNum(s); if (v < 0) return -1;
    std::wstring l = L" " + Lower(s) + L" ";
    auto has = [&](const wchar_t* a, const wchar_t* b) { return l.find(a) != std::wstring::npos || l.find(b) != std::wstring::npos; };
    if (has(L"tb", L" to ")) return v * 1099511627776.0;          // TB / To (francese)
    if (has(L"gb", L" go ")) return v * 1073741824.0;
    if (has(L"mb", L" mo ")) return v * 1048576.0;
    if (has(L"kb", L" ko ")) return v * 1024.0;
    return v;
}
static std::wstring FmtBytes(double b) {
    const wchar_t* u[] = { L"byte", L"KB", L"MB", L"GB", L"TB" }; int i = 0;
    while (b >= 1024 && i < 4) { b /= 1024; i++; }
    std::wstring s = i == 0 ? Fmt(L"%.0f", b) : b < 10 ? Fmt(L"%.2f", b) : b < 100 ? Fmt(L"%.1f", b) : Fmt(L"%.0f", b);
    std::replace(s.begin(), s.end(), L'.', L',');
    return s + L" " + u[i];
}
static std::wstring FmtTime(double sec) {
    int s = (int)std::lround(sec);
    if (s < 60) return Fmt(T(s == 1 ? S_T_SEC1 : S_T_SECN), s);
    if (s < 3600) return Fmt(T(S_T_MIN), s / 60, s % 60);
    return Fmt(T(S_T_HOUR), s / 3600, (s % 3600) / 60);
}

// ------------------------------------------------------------------ finestra XP "Conferma sostituzione file"
class CopyDlg;
class ConflictDlg : public LunaWindow {
public:
    HWND native; std::wstring tile; CopyDlg* parent = nullptr;
    void OnClick(Ctl* c) override;
    bool OnCloseRequest() override { Send(native, tile, L"", true); DestroyWindow(hwnd); return false; }
};

// ------------------------------------------------------------------ finestra XP di copia
enum { ID_CANCEL = 1, ID_DETAILS, ID_PAUSE, ID_ANIM, ID_GRAPH };
class CopyDlg : public LunaWindow {
public:
    HWND native = nullptr; std::wstring tile;
    TileSnap s;
    int kind = 0;                      // 0 copia, 1 spostamento, 2 eliminazione
    bool details = true;
    ULONGLONG t0 = GetTickCount64(), lastSample = 0;
    double animT = 0; ULONGLONG lastAnim = GetTickCount64();
    double total = -1, speed = 0, lastDone = -1; ULONGLONG lastDoneT = 0;
    double lastRem = -1; ULONGLONG lastRemT = 0; bool remSpeedOk = false;
    std::vector<float> hist;           // storico velocita' (grafico)
    std::unique_ptr<ConflictDlg> conflict;
    bool hiddenForNative = false;

    static constexpr int BASE_H = 178, DET_H = 212;
    void Build(bool det) {
        details = det;
        cw = 380; ch = BASE_H + (details ? DET_H : 0); hasMin = true;
        icon = kind == 2 ? L"elimina" : kind == 1 ? L"sposta" : L"copia";
        title = T(kind == 2 ? S_CP_DELETE : kind == 1 ? S_CP_MOVE : S_CP_COPY);
        ctls.clear();
        Ctl* a = Add(Ctl::Custom, ID_ANIM, 12, 8, 356, 62);
        a->paint = [this](Graphics& g, RECT d, float sc) { DrawAnim(g, d, sc); };
        Ctl* l1 = Add(Ctl::Label, 10, 12, 76, 356, 15); l1->fmt = DT_LEFT | DT_SINGLELINE | DT_PATH_ELLIPSIS;
        Ctl* l2 = Add(Ctl::Label, 11, 12, 93, 356, 15); l2->fmt = DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS;
        Ctl* pb = Add(Ctl::Custom, 12, 12, 114, 270, 17);
        pb->paint = [this](Graphics& g, RECT d, float sc) {
            RectF r((REAL)d.left, (REAL)d.top, (REAL)(d.right - d.left), (REAL)(d.bottom - d.top));
            Luna::ProgressBar(g, r, s.progress, sc, s.progress < 0 ? (GetTickCount64() % 1600) / 1600.0 : -1);
        };
        Ctl* l3 = Add(Ctl::Label, 13, 12, 138, 270, 15); l3->fmt = DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS;
        Add(Ctl::Button, ID_CANCEL, 293, 111, 75, 23, T(S_MB_CANCEL));
        Add(Ctl::Button, ID_DETAILS, 12, 154, 104, 21, T(details ? S_CP_LESS : S_CP_MORE));
        Add(Ctl::Button, ID_PAUSE, 122, 154, 80, 21, T(s.paused ? S_CP_RESUME : S_CP_PAUSE));
        if (details) {
            Add(Ctl::Group, 0, 8, BASE_H - 4, 364, DET_H - 6, T(S_CP_ADVANCED));
            Ctl* gr = Add(Ctl::Custom, ID_GRAPH, 18, BASE_H + 16, 344, 64);
            gr->paint = [this](Graphics& g, RECT d, float sc) { DrawGraph(g, d, sc); };
            const wchar_t* labels[] = { T(S_CP_SPEED), T(S_CP_DONE), T(S_CP_ITEMSLEFT), T(S_CP_ELAPSED), T(S_CP_TIMELEFT_L), T(S_CP_ITEM) };
            for (int i = 0; i < 6; i++) {
                int y = BASE_H + 88 + i * 16;
                Ctl* k = Add(Ctl::Label, 0, 18, y, 118, 15, labels[i]); k->color = RGB(0x40, 0x40, 0x40); k->fmt = DT_LEFT | DT_SINGLELINE;
                Ctl* v = Add(Ctl::Label, 20 + i, 138, y, 226, 15);   // fino al bordo del riquadro v->fmt = DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS; v->bold = i < 2;
            }
        }
        UpdateTexts();
    }
    void Apply(const TileSnap& n) {
        bool wasPaused = s.paused;
        s = n;
        int k = 0; std::wstring st = Lower(s.startText);
        auto any = [&](std::initializer_list<const wchar_t*> w) { for (auto x : w) if (st.find(x) != std::wstring::npos) return true; return false; };
        if (any({ L"elimin", L"delet", L"cestino", L"recycl", L"suppr", L"corbeille", L"l\x00F6sch", L"losch", L"papierkorb", L"papelera", L"borrand" })) k = 2;
        else if (any({ L"spost", L"mov", L"d\x00E9plac", L"deplac", L"verschieb", L"traslad" })) k = 1;
        if (k != kind) { kind = k; Build(details); Resize(cw, ch); }
        // stima di velocita' e byte totali
        double rem = -1;
        size_t lp = s.itemsLeft.find(L'('), rp = s.itemsLeft.find(L')');
        if (lp != std::wstring::npos && rp != std::wstring::npos && rp > lp) rem = ParseBytes(s.itemsLeft.substr(lp + 1, rp - lp - 1));
        if (rem >= 0 && s.progress >= 0 && s.progress < 0.98) {
            double est = rem / std::max(0.02, 1.0 - s.progress);
            total = total < 0 ? est : total * 0.8 + est * 0.2;
        }
        ULONGLONG now = GetTickCount64();
        if (rem >= 0) {
            if (lastRem >= 0 && now > lastRemT && rem < lastRem) {
                double inst = (lastRem - rem) * 1000.0 / (now - lastRemT);
                speed = speed <= 0 ? inst : speed * 0.8 + inst * 0.2;
                lastRem = rem; lastRemT = now; remSpeedOk = true;
            } else if (lastRem < 0 || rem > lastRem) { lastRem = rem; lastRemT = now; }
            if (s.paused) speed *= 0.5;
            if (total < 0 && s.progress >= 0 && s.progress < 0.98) total = rem / std::max(0.02, 1.0 - s.progress);
        }
        if (!remSpeedOk && total > 0 && s.progress >= 0) {
            double done = total * s.progress;
            if (lastDone >= 0 && now > lastDoneT) {
                double inst = (done - lastDone) * 1000.0 / (now - lastDoneT);
                if (s.paused) inst = 0;
                if (inst >= 0) speed = speed <= 0 ? inst : speed * 0.75 + inst * 0.25;
            }
            lastDone = done; lastDoneT = now;
        }
        if (now - lastSample > 500) { lastSample = now; hist.push_back((float)std::max(0.0, speed)); if (hist.size() > 120) hist.erase(hist.begin()); }
        if (wasPaused != s.paused && Get(ID_PAUSE)) Get(ID_PAUSE)->text = T(s.paused ? S_CP_RESUME : S_CP_PAUSE);
        int pct = s.progress >= 0 ? (int)std::lround(s.progress * 100) : 0;
        std::wstring wt = Fmt(L"%d%% - ", pct) + (s.paused ? std::wstring(T(S_CP_PAUSED)) : title);
        SetWindowTextW(hwnd, wt.c_str());
        if (ITaskbarList3* tl = TaskbarList()) {
            if (s.progress >= 0) { tl->SetProgressState(hwnd, s.paused ? TBPF_PAUSED : TBPF_NORMAL); tl->SetProgressValue(hwnd, (ULONGLONG)(s.progress * 1000), 1000); }
            else tl->SetProgressState(hwnd, TBPF_INDETERMINATE);
        }
        UpdateTexts();
        Invalidate();
    }
    ITaskbarList3* tbl = nullptr;
    ITaskbarList3* TaskbarList() {
        if (!tbl && SUCCEEDED(CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&tbl)))) tbl->HrInit();
        return tbl;
    }
    void UpdateTexts() {
        auto set = [&](int id, const std::wstring& t) { if (Ctl* c = Get(id)) c->text = t; };
        std::wstring item = s.item;
        if (item.empty()) item = s.progress < 0 ? T(kind == 2 ? S_CP_PREP_DELETE : kind == 1 ? S_CP_PREP_MOVE : S_CP_PREP_COPY) : s.summary;
        set(10, item);
        std::wstring ft = s.to.empty() || kind == 2 ? Fmt(T(S_CP_FROM), s.from.c_str()) : Fmt(T(S_CP_FROMTO), s.from.c_str(), s.to.c_str());
        set(11, s.from.empty() ? L"" : ft);
        std::wstring tl = s.paused ? T(S_CP_OPPAUSED) : s.timeLeft;
        bool hasDigit = std::any_of(s.timeLeft.begin(), s.timeLeft.end(), [](wchar_t c) { return iswdigit(c); });   // "calcolo..." in qualsiasi lingua
        if (!s.paused && !hasDigit) {
            if (speed > 1 && total > 0 && s.progress >= 0) tl = Fmt(T(S_CP_TIMEABOUT), FmtTime(total * (1 - s.progress) / speed).c_str());
            else tl = T(S_CP_CALCTIME);
        } else if (!s.paused) tl = Fmt(T(S_CP_TIMELEFT), s.timeLeft.c_str());
        set(13, tl);
        if (details) {
            set(20, speed > 0 ? FmtBytes(speed) + L"/s" : std::wstring(T(s.paused ? S_CP_PAUSED : S_CP_CALC)));
            set(21, total > 0 && s.progress >= 0 ? Fmt(T(S_CP_OF), FmtBytes(total * s.progress).c_str(), FmtBytes(total).c_str()) + Fmt(L"  (%d%%)", (int)std::lround(s.progress * 100)) : std::wstring(L"-"));
            set(22, s.itemsLeft.empty() ? L"-" : s.itemsLeft);
            set(23, FmtTime((GetTickCount64() - t0) / 1000.0));
            set(24, (s.timeLeft.empty() ? L"-" : s.timeLeft));
            set(25, s.item.empty() ? L"-" : s.item);
        }
    }
    // --- animazione: fogli che volano da una cartella all'altra (o nel Cestino)
    void DrawAnim(Graphics& g, RECT d, float sc) {
        float w = (float)(d.right - d.left), h = (float)(d.bottom - d.top);
        Region oldClip; g.GetClip(&oldClip);
        g.SetClip(Rect(d.left, d.top, (INT)w, (INT)h), CombineModeIntersect);
        int fs = (int)std::lround(44 * sc), ps = (int)std::lround(22 * sc);
        float lx = d.left + 10 * sc, rx = d.right - fs - 10 * sc, fy = d.top + h - fs - 1 * sc;
        Bitmap* left = Luna::Img(L"cartella_aperta", fs);
        Bitmap* right = Luna::Img(kind == 2 ? L"cestino_vuoto" : L"cartella_aperta", fs);
        Bitmap* paper = Luna::Img(L"documento", ps);
        Luna::DrawImg(g, left, lx, fy);
        Luna::DrawImg(g, right, rx, fy);
        if (paper) {
            float x0 = lx + fs * 0.30f, x1 = rx + fs * 0.22f, y0 = fy + fs * 0.10f;
            float arc = std::max(4.0f, (y0 - d.top) - 2 * sc);                    // il picco tocca il bordo alto del riquadro
            for (int i = 0; i < 3; i++) {
                float t = (float)std::fmod(animT / 3.0 + i / 3.0, 1.0);   // un foglio ogni secondo, volo di 3 s (solo grafica)
                float x = x0 + (x1 - x0) * t, y = y0 - (float)std::sin(t * 3.14159f) * arc;
                float flip = (float)std::cos(t * 3.14159f * 2.0f);                 // il foglio si gira in volo
                float alpha = std::min(1.0f, std::min(t, 1 - t) * 7.0f);
                GraphicsState st = g.Save();
                g.TranslateTransform(x + ps / 2.0f, y + ps / 2.0f);
                g.RotateTransform(-25 + 50 * t);
                g.ScaleTransform(0.35f + 0.65f * std::fabs(flip), 1.0f);
                Luna::DrawImg(g, paper, -ps / 2.0f, -ps / 2.0f, (REAL)ps, (REAL)ps, alpha);
                g.Restore(st);
            }
            // le cartelle davanti ai fogli (i fogli escono ed entrano "dentro")
            GraphicsState st = g.Save();
            g.SetClip(Rect((INT)lx, (INT)(fy + fs * 0.45f), fs, (INT)(fs * 0.55f)), CombineModeIntersect);
            Luna::DrawImg(g, left, lx, fy);
            g.Restore(st);
            if (kind != 2) {
                st = g.Save();
                g.SetClip(Rect((INT)rx, (INT)(fy + fs * 0.45f), fs, (INT)(fs * 0.55f)), CombineModeIntersect);
                Luna::DrawImg(g, right, rx, fy);
                g.Restore(st);
            }
        }
        g.SetClip(&oldClip);
    }
    // --- grafico della velocita' (stile Task Manager di XP)
    void DrawGraph(Graphics& g, RECT d, float sc) {
        RectF r((REAL)d.left, (REAL)d.top, (REAL)(d.right - d.left), (REAL)(d.bottom - d.top));
        SolidBrush bk(Color(255, 0, 0, 0)); g.FillRectangle(&bk, r);
        Pen grid(Color(255, 0x00, 0x80, 0x40), 1);
        float cell = 12 * sc, off = (float)std::fmod((GetTickCount64() - t0) / 500.0 * 2 * sc, cell);
        for (float x = r.X + cell - off; x < r.X + r.Width; x += cell) g.DrawLine(&grid, x, r.Y, x, r.Y + r.Height);
        for (float y = r.Y + cell; y < r.Y + r.Height; y += cell) g.DrawLine(&grid, r.X, y, r.X + r.Width, y);
        float mx = 1; for (float v : hist) mx = std::max(mx, v);
        if (hist.size() > 1) {
            std::vector<PointF> pts;
            float step = r.Width / 119.0f;
            for (size_t i = 0; i < hist.size(); i++) pts.push_back(PointF(r.X + r.Width - (hist.size() - 1 - i) * step, r.Y + r.Height - 2 - hist[i] / mx * (r.Height - 6)));
            Pen line(Color(255, 0x00, 0xFF, 0x00), std::max(1.0f, 1.5f * sc));
            g.DrawLines(&line, pts.data(), (INT)pts.size());
        }
        RECT tr{ d.left + (LONG)(4 * sc), d.top + (LONG)(2 * sc), d.right, d.top + (LONG)(16 * sc) };
        Luna::Text(g, mx > 1 ? std::wstring(T(S_CP_SPEEDG)) + L"  (" + T(S_CP_PEAK) + L" " + FmtBytes(mx) + L"/s)" : std::wstring(T(S_CP_SPEEDG)), tr, RGB(0x00, 0xFF, 0x00), Luna::Font((int)std::lround(10 * sc)), DT_LEFT | DT_SINGLELINE);
        Pen bd(Color(255, 0x80, 0x80, 0x80), 1); g.DrawRectangle(&bd, r);
    }
    void AnimFrame() {
        ULONGLONG now = GetTickCount64();
        if (!s.paused && !s.conflict) animT += (now - lastAnim) / 1000.0;
        lastAnim = now;
        if (!hwnd || IsIconic(hwnd) || !IsWindowVisible(hwnd)) return;
        const int ids[] = { (int)ID_ANIM, 12 };
        for (int id : ids) {
            Ctl* c = Get(id); if (!c) continue;
            if (id == 12 && s.progress >= 0) continue;
            RECT d = Dev(c->r); int w = d.right - d.left, h = d.bottom - d.top;
            HDC dc = GetDC(hwnd), mem = CreateCompatibleDC(dc);
            HBITMAP bmp = CreateCompatibleBitmap(dc, w, h); HGDIOBJ old = SelectObject(mem, bmp);
            {
                Graphics g(mem); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetInterpolationMode(InterpolationModeHighQualityBilinear); g.SetPixelOffsetMode(PixelOffsetModeHalf);
                SolidBrush f(Luna::Face); g.FillRectangle(&f, 0, 0, w, h);
                RECT local{ 0, 0, w, h };
                if (id == ID_ANIM) DrawAnim(g, local, this->s_());
                else Luna::ProgressBar(g, RectF(0, 0, (REAL)w, (REAL)h), -1, this->s_(), (GetTickCount64() % 1600) / 1600.0);
            }
            BitBlt(dc, d.left, d.top, w, h, mem, 0, 0, SRCCOPY);
            SelectObject(mem, old); DeleteObject(bmp); DeleteDC(mem); ReleaseDC(hwnd, dc);
        }
    }
    float s_() const { return s_scale(); }
    float s_scale() const { return LunaWindow::s; }
    void OnTimer(UINT_PTR id) override { if (id == 1) AnimFrame(); }
    void OnClick(Ctl* c) override {
        switch (c->id) {
        case ID_CANCEL: Send(native, tile, L"eltCancelButton"); c->enabled = false; Invalidate(); break;
        case ID_PAUSE: Send(native, tile, L"eltPauseButton"); break;
        case ID_DETAILS: {
            Build(!details); Resize(cw, ch);
            g_cfg.copyDetails = details; IniSet(Paths::ConfigIni(), L"Avanzate", L"DettagliCopia", details ? L"1" : L"0");
            break; }
        }
    }
    bool OnCloseRequest() override { Send(native, tile, L"eltCancelButton"); return false; }   // la X annulla, come in XP
    void ShowConflict() {
        if (conflict && conflict->hwnd) return;
        conflict = std::make_unique<ConflictDlg>();
        ConflictDlg& c = *conflict;
        c.native = native; c.tile = tile; c.parent = this;
        c.title = T(S_CF_TITLE); c.icon = L"conflitto"; c.cw = 420; c.ch = 140; c.taskbar = false;
        Ctl* im = c.Add(Ctl::Image, 0, 14, 14, 32, 32); im->img = L"conflitto"; im->imgSize = 32;
        std::wstring txt = (s.conflictText.empty() ? std::wstring(T(S_CF_DEFAULT)) : s.conflictText + L".");
        Ctl* t1 = c.Add(Ctl::Label, 0, 60, 14, 346, 34, txt); t1->bold = true;
        Ctl* t2 = c.Add(Ctl::Label, 0, 60, 52, 346, 44, T(kind == 1 ? S_CF_Q_MOVE : S_CF_Q_COPY));
        t2->color = RGB(0x30, 0x30, 0x30);
        Ctl* b1 = c.Add(Ctl::Button, 1, 14, 104, 92, 23, T(S_CF_REPLACE)); b1->isDefault = true;
        c.Add(Ctl::Button, 2, 112, 104, 92, 23, T(S_CF_SKIP));
        c.Add(Ctl::Button, 3, 210, 104, 112, 23, T(S_CF_EACH));
        c.Add(Ctl::Button, 4, 328, 104, 78, 23, T(S_MB_CANCEL));
        for (int i = 0; i < (int)c.ctls.size(); i++) if (c.ctls[i]->isDefault) c.focus = i;
        RECT wr; GetWindowRect(hwnd, &wr);
        if (c.Create(hwnd)) { c.CenterOn(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST)); c.Show(); SetForegroundWindow(c.hwnd); MessageBeep(MB_ICONQUESTION); }
    }
    void CloseConflict() { if (conflict && conflict->hwnd) DestroyWindow(conflict->hwnd); conflict.reset(); }
    ~CopyDlg() { CloseConflict(); if (tbl) tbl->Release(); }
};
void ConflictDlg::OnClick(Ctl* c) {
    switch (c->id) {
    case 1: Send(native, tile, L"IdTileKeepSource"); break;
    case 2: Send(native, tile, L"IdTileKeepDest"); break;
    case 3: Send(native, tile, L"IdTileDecideForEach"); break;           // la scelta file per file la mostra Windows
    case 4: Send(native, tile, L"", true); break;
    }
    DestroyWindow(hwnd);
}

// ------------------------------------------------------------------ coordinamento sul thread dell'interfaccia
static std::map<std::pair<HWND, std::wstring>, std::unique_ptr<CopyDlg>> g_dlgs;
static std::map<HWND, int> g_unknownStreak, g_okStreak;
static std::map<HWND, ULONGLONG> g_noTilesSince;

static void OnSnapshot(Snapshot* snap) {
    std::set<std::pair<HWND, std::wstring>> seen;
    for (auto& w : snap->wins) {
        if (!w.visible) continue;
        bool unknown = false; for (auto& t : w.tiles) if (t.unknown) unknown = true;
        // finestra di Windows che non riusciamo a leggere (struttura cambiata da un aggiornamento): mostrala
        if (w.tiles.empty()) { ULONGLONG& t0 = g_noTilesSince[w.hwnd]; if (!t0) t0 = GetTickCount64(); if (GetTickCount64() - t0 > 1500) unknown = true; }
        else g_noTilesSince.erase(w.hwnd);
        // richiesta sconosciuta: mostra la finestra vera di Windows finche' non e' risolta
        if (unknown) {
            g_okStreak[w.hwnd] = 0;
            if (++g_unknownStreak[w.hwnd] >= 1 && !g_revealed.count(w.hwnd)) {
                g_revealed.insert(w.hwnd);
                std::wstring what; for (auto& t : w.tiles) if (t.unknown) { what = t.conflictText.empty() ? t.startText : t.conflictText; break; }
                Log(L"copia: richiesta non gestita, mostro la finestra di Windows (%s)", what.c_str());
                Reveal(w.hwnd);
            }
        }
        else { g_unknownStreak[w.hwnd] = 0; if (g_revealed.count(w.hwnd) && ++g_okStreak[w.hwnd] >= 2) { g_revealed.erase(w.hwnd); Conceal(w.hwnd); Log(L"copia: domanda risolta, torna la finestra XP"); } }
        bool revealed = g_revealed.count(w.hwnd) > 0;
        for (auto& t : w.tiles) {
            auto key = std::make_pair(w.hwnd, t.tile);
            seen.insert(key);
            auto& d = g_dlgs[key];
            if (!d) {
                d = std::make_unique<CopyDlg>();
                d->native = w.hwnd; d->tile = t.tile; d->s = t;
                d->Apply(t);
                d->Build(g_cfg.copyDetails);
                RECT nr; GetWindowRect(w.hwnd, &nr);
                POINT c{ (nr.left + nr.right) / 2, (nr.top + nr.bottom) / 2 };
                HMONITOR mon = MonitorFromPoint(c, MONITOR_DEFAULTTONEAREST);
                Log(L"copia: nuova operazione %s '%s' (finestra originale %p)", t.tile.c_str(), t.startText.c_str(), w.hwnd);
                if (d->Create(nullptr, CW_USEDEFAULT, CW_USEDEFAULT, mon)) {
                    // finestre multiple: leggermente sfalsate come in XP
                    int idx = (int)g_dlgs.size() - 1;
                    RECT wr; GetWindowRect(d->hwnd, &wr);
                    SetWindowPos(d->hwnd, nullptr, wr.left + idx * 24, wr.top + idx * 24, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                    if (!revealed) { d->Show(SW_SHOW); SetForegroundWindow(d->hwnd); }
                    SetTimer(d->hwnd, 1, 40, nullptr);
                    RECT wr2; GetWindowRect(d->hwnd, &wr2);
                    Log(L"copia: finestra XP %p visibile=%d rivelata=%d pos %d,%d %dx%d", d->hwnd, IsWindowVisible(d->hwnd), revealed, wr2.left, wr2.top, wr2.right - wr2.left, wr2.bottom - wr2.top);
                } else Log(L"copia: CreateWindow fallita %u", GetLastError());
            } else d->Apply(t);
            if (d->hwnd) {
                bool vis = IsWindowVisible(d->hwnd) != 0;
                if (revealed && vis) ShowWindow(d->hwnd, SW_HIDE);
                else if (!revealed && !vis) ShowWindow(d->hwnd, SW_SHOWNA);
            }
            if (t.conflict && !revealed) d->ShowConflict(); else d->CloseConflict();
        }
    }
    // operazioni concluse: chiudi le finestre XP
    for (auto it = g_dlgs.begin(); it != g_dlgs.end();) {
        if (!seen.count(it->first)) { Log(L"copia: operazione conclusa %s", it->first.second.c_str()); if (it->second->hwnd) { KillTimer(it->second->hwnd, 1); DestroyWindow(it->second->hwnd); } it = g_dlgs.erase(it); }
        else ++it;
    }
    for (auto it = g_revealed.begin(); it != g_revealed.end();) { if (IsWindow(*it) && IsWindowVisible(*it)) ++it; else { Forget(*it); it = g_revealed.erase(it); } }
    delete snap;
}

static LRESULT CALLBACK MsgProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_COPY_SNAPSHOT) { OnSnapshot((Snapshot*)l); return 0; }
    return DefWindowProcW(h, m, w, l);
}

void Start(const Config& c) {
    g_cfg = c;
    if (g_run) return;
    GfxInit();
    WNDCLASSEXW wc{ sizeof wc }; wc.lpfnWndProc = MsgProc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"NyxiaXP.CopyMsg";
    RegisterClassExW(&wc);
    g_msgWnd = CreateWindowExW(0, L"NyxiaXP.CopyMsg", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
    g_run = true;
    g_worker = std::thread(WorkerMain);
}
void Stop() {
    if (!g_run) return;
    g_run = false;
    if (g_worker.joinable()) g_worker.join();
    for (auto& kv : g_dlgs) if (kv.second->hwnd) DestroyWindow(kv.second->hwnd);
    g_dlgs.clear();
    EmergencyRestore();                       // le finestre originali tornano visibili
    // svuota eventuali istantanee rimaste in coda
    MSG m; while (PeekMessageW(&m, g_msgWnd, WM_COPY_SNAPSHOT, WM_COPY_SNAPSHOT, PM_REMOVE)) delete (Snapshot*)m.lParam;
    if (g_msgWnd) { DestroyWindow(g_msgWnd); g_msgWnd = nullptr; }
}
}
