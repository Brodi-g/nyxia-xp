// Nyxia XP - finestra "Cerca" in stile Windows XP (Risultati della ricerca), al posto della ricerca di Windows 11.
// Cerca i programmi installati (anche le app dello Store) e i file nelle posizioni indicizzate da Windows,
// usando la ricerca di Windows (search-ms): nessun indice proprio, nessun servizio aggiuntivo.
#include "luna.h"
#include "i18n.h"
#include <shobjidl.h>
#include <comdef.h>
#import "C:\\Program Files\\Common Files\\System\\ado\\msado15.dll" no_namespace rename("EOF", "EndOfFile")

using namespace Gdiplus;

namespace XpSearch {

struct Result { std::wstring name, folder, path; bool app = false; int icon = -1; };

static std::wstring Encode(const std::wstring& s) {
    std::string u = ToUtf8(s), o;
    for (unsigned char c : u) {
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o += (char)c;
        else { char b[4]; sprintf_s(b, "%%%02X", c); o += b; }
    }
    return FromUtf8(o);
}
static int SysIconPidl(PCIDLIST_ABSOLUTE pidl) {
    SHFILEINFOW sfi{};
    if (SHGetFileInfoW((LPCWSTR)pidl, 0, &sfi, sizeof sfi, SHGFI_PIDL | SHGFI_SYSICONINDEX | SHGFI_SMALLICON)) return sfi.iIcon;
    return -1;
}
static int SysIconOf(IShellItem* it) {
    PIDLIST_ABSOLUTE pidl = nullptr; int r = -1;
    if (SUCCEEDED(SHGetIDListFromObject(it, &pidl))) { r = SysIconPidl(pidl); CoTaskMemFree(pidl); }
    return r;
}


// interrogazione dell'indice di Windows Search (OLE DB "Search.CollatorDSO" tramite ADO). Testo dell'utente
// sempre tra apici e con i caratteri speciali neutralizzati: nessuna iniezione nella query.
static void IndexSearch(const std::wstring& q, const std::function<bool(const std::wstring&)>& onPath) {
    std::wstring t;
    for (wchar_t c : q) { if (c == L'\'') t += L"''"; else if (c == L'%' || c == L'_' || c == L'[') { t += L'['; t += c; t += L']'; } else if (c >= 32) t += c; }
    std::wstring scope = KnownFolder(FOLDERID_Profile); for (auto& c : scope) if (c == L'\\') c = L'/';
    std::wstring sql = L"SELECT TOP 400 System.ItemUrl FROM SystemIndex WHERE System.FileName LIKE '%" + t +
                       L"%' AND SCOPE='file:" + scope + L"' ORDER BY System.Search.Rank DESC";
    try {
        _ConnectionPtr cn; if (FAILED(cn.CreateInstance(__uuidof(Connection)))) return;
        cn->Open(L"Provider=Search.CollatorDSO;Extended Properties='Application=Windows';", L"", L"", adConnectUnspecified);
        _RecordsetPtr rs = cn->Execute(_bstr_t(sql.c_str()), nullptr, adCmdText);
        while (rs && !rs->EndOfFile) {
            _variant_t v = rs->Fields->GetItem(0L)->Value;
            if (v.vt == VT_BSTR && v.bstrVal) {
                // "file:C:/Users/..." -> percorso reale (non quello tradotto "C:\Utenti\...")
                std::wstring u = v.bstrVal;
                if (!_wcsnicmp(u.c_str(), L"file:", 5)) u = u.substr(5);
                for (auto& c : u) if (c == L'/') c = L'\\';
                if (u.size() > 2 && u[1] == L':' && !onPath(u)) break;
            }
            rs->MoveNext();
        }
        if (rs) rs->Close();
        cn->Close();
    } catch (const _com_error& e) {
        Log(L"ricerca: indice di Windows non disponibile (0x%08X)", (unsigned)e.Error());
    } catch (...) {}
}

std::vector<Hit> FindApps(const std::wstring& q, size_t max) {
    std::vector<Hit> apps; std::wstring lq = Lower(q);
    if (lq.empty()) return apps;
    IShellItem* af = nullptr;
    if (SUCCEEDED(SHCreateItemFromParsingName(L"shell:AppsFolder", nullptr, IID_PPV_ARGS(&af)))) {
        IEnumShellItems* en = nullptr;
        if (SUCCEEDED(af->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(&en)))) {
            IShellItem* it = nullptr; ULONG got = 0;
            while (en->Next(1, &it, &got) == S_OK) {
                PWSTR name = nullptr, parse = nullptr;
                if (SUCCEEDED(it->GetDisplayName(SIGDN_NORMALDISPLAY, &name)) && Lower(name).find(lq) != std::wstring::npos &&
                    SUCCEEDED(it->GetDisplayName(SIGDN_PARENTRELATIVEPARSING, &parse))) apps.push_back({ name, parse, true });
                CoTaskMemFree(name); CoTaskMemFree(parse); it->Release();
            }
            en->Release();
        }
        af->Release();
    }
    std::sort(apps.begin(), apps.end(), [&](const Hit& a, const Hit& b) {
        bool pa = Lower(a.name).rfind(lq, 0) == 0, pb = Lower(b.name).rfind(lq, 0) == 0;
        return pa != pb ? pa : _wcsicmp(a.name.c_str(), b.name.c_str()) < 0; });
    if (apps.size() > max) apps.resize(max);
    return apps;
}
std::vector<Hit> FindFiles(const std::wstring& q, size_t max) {
    std::vector<Hit> r;
    if (Trim(q).empty()) return r;
    IndexSearch(Trim(q), [&](const std::wstring& p) { r.push_back({ FileName(p), p, false }); return r.size() < max; });
    return r;
}

class SearchWin : public LunaWindow {
public:
    HWND edit = nullptr;
    std::vector<Result> results;
    std::mutex mx;
    std::atomic<unsigned> gen{ 0 };
    bool busy = false, searched = false;
    int scroll = 0, sel = -1;
    HIMAGELIST il = nullptr;
    enum { ID_GO = 10, ID_LIST, ID_STATUS };
    static constexpr int PANE = 214, ROWH = 22, HEADH = 22, STATUSH = 22;

    RECT ListRect() const { return RECT{ PANE + 1, 0, cw, ch - STATUSH }; }
    void Build() {
        title = T(S_SR_TITLE); icon = L"sm_cerca"; hasMin = true; cw = 800; ch = 520;
        ctls.clear();
        Ctl* h = Add(Ctl::Label, 0, 20, 52, 180, 34, T(S_SR_WHAT)); h->bold = true;
        Add(Ctl::Label, 0, 20, 96, 180, 16, T(S_SR_NAME));
        Ctl* go = Add(Ctl::Button, ID_GO, 108, 150, 88, 23, T(S_SR_GO)); go->isDefault = true;
        Ctl* list = Add(Ctl::Custom, ID_LIST, PANE + 1, 0, cw - PANE - 1, ch - STATUSH);
        list->paint = [this](Graphics& g, RECT d, float s) { PaintList(g, d, s); };
        Ctl* st = Add(Ctl::Label, ID_STATUS, PANE + 8, ch - STATUSH + 3, cw - PANE - 16, 16, T(S_SR_HINT));
        st->fmt = DT_LEFT | DT_SINGLELINE | DT_VCENTER;
        SHFILEINFOW sfi{}; il = (HIMAGELIST)SHGetFileInfoW(L".txt", FILE_ATTRIBUTE_NORMAL, &sfi, sizeof sfi, SHGFI_USEFILEATTRIBUTES | SHGFI_SYSICONINDEX | SHGFI_SMALLICON);
    }
    void PlaceEdit() {
        if (!edit) return;
        RECT r = Dev(RECT{ 22, 116, 196, 138 });
        SetWindowPos(edit, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
        SendMessageW(edit, WM_SETFONT, (WPARAM)Luna::Font((int)std::lround(12 * s)), TRUE);
    }
    void CreateEdit() {
        edit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 10, 10, hwnd, (HMENU)100, GetModuleHandleW(nullptr), nullptr);
        SetWindowSubclass(edit, EditProc, 1, (DWORD_PTR)this);
        PlaceEdit();
    }
    static LRESULT CALLBACK EditProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR ref) {
        SearchWin* self = (SearchWin*)ref;
        if (m == WM_KEYDOWN && w == VK_RETURN) { self->Run(); return 0; }
        if (m == WM_KEYDOWN && (w == VK_DOWN || w == VK_UP)) { self->MoveSel(w == VK_DOWN ? 1 : -1); return 0; }
        if (m == WM_KEYDOWN && w == VK_ESCAPE) { self->Close(); return 0; }
        if (m == WM_CHAR && (w == VK_RETURN || w == VK_ESCAPE)) return 0;
        return DefSubclassProc(h, m, w, l);
    }
    void OnDpiChanged() override { PlaceEdit(); }
    void SetText(const std::wstring& t) {
        if (!edit) return;
        SetWindowTextW(edit, t.c_str());
        SendMessageW(edit, EM_SETSEL, t.size(), t.size());
    }
    void Status(const std::wstring& t) { Get(ID_STATUS)->text = t; Invalidate(); }

    // ------------------------------------------------------------------ ricerca (in un thread a parte)
    void Run() {
        wchar_t buf[512] = L""; GetWindowTextW(edit, buf, 512);
        std::wstring q = Trim(buf);
        unsigned my = ++gen;
        { std::lock_guard<std::mutex> lk(mx); results.clear(); }
        sel = -1; scroll = 0; searched = !q.empty();
        if (q.empty()) { busy = false; Status(T(S_SR_HINT)); return; }
        busy = true; Status(T(S_SR_BUSY));
        HWND hw = hwnd;
        std::thread([this, q, my, hw] {
            CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
            std::wstring lq = Lower(q);
            // programmi (menu Start + app dello Store)
            {
                std::vector<Result> apps;
                IShellItem* af = nullptr;
                if (SUCCEEDED(SHCreateItemFromParsingName(L"shell:AppsFolder", nullptr, IID_PPV_ARGS(&af)))) {
                    IEnumShellItems* en = nullptr;
                    if (SUCCEEDED(af->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(&en)))) {
                        IShellItem* it = nullptr; ULONG got = 0;
                        while (gen == my && apps.size() < 40 && en->Next(1, &it, &got) == S_OK) {
                            PWSTR name = nullptr, parse = nullptr;
                            if (SUCCEEDED(it->GetDisplayName(SIGDN_NORMALDISPLAY, &name)) && Lower(name).find(lq) != std::wstring::npos &&
                                SUCCEEDED(it->GetDisplayName(SIGDN_PARENTRELATIVEPARSING, &parse))) {
                                Result r; r.name = name; r.path = parse; r.app = true; r.folder = T(S_SR_APP); r.icon = SysIconOf(it);
                                apps.push_back(r);
                            }
                            CoTaskMemFree(name); CoTaskMemFree(parse); it->Release();
                        }
                        en->Release();
                    }
                    af->Release();
                }
                std::sort(apps.begin(), apps.end(), [&](const Result& a, const Result& b) {
                    bool pa = Lower(a.name).rfind(lq, 0) == 0, pb = Lower(b.name).rfind(lq, 0) == 0;
                    return pa != pb ? pa : _wcsicmp(a.name.c_str(), b.name.c_str()) < 0; });
                Push(my, apps, hw);
            }
            // file e cartelle: indice di ricerca di Windows (lo stesso di Esplora file), solo nella cartella dell'utente
            if (gen == my) {
                std::vector<Result> batch;
                IndexSearch(q, [&](const std::wstring& path) {
                    if (gen != my) return false;
                    Result r; r.path = path; r.name = FileName(path); r.folder = DirName(path);
                    SHFILEINFOW sfi{}; if (SHGetFileInfoW(path.c_str(), 0, &sfi, sizeof sfi, SHGFI_SYSICONINDEX | SHGFI_SMALLICON)) r.icon = sfi.iIcon;
                    batch.push_back(r);
                    if (batch.size() >= 25) { Push(my, batch, hw); batch.clear(); }
                    return true;
                });
                Push(my, batch, hw);
            }
            if (gen == my) PostMessageW(hw, WM_APP + 51, my, 0);
            CoUninitialize();
        }).detach();
    }
    void Push(unsigned my, std::vector<Result>& v, HWND hw) {
        if (v.empty() || gen != my) return;
        { std::lock_guard<std::mutex> lk(mx); if (gen != my) return; results.insert(results.end(), v.begin(), v.end()); }
        PostMessageW(hw, WM_APP + 50, my, 0);
    }
    size_t Count() { std::lock_guard<std::mutex> lk(mx); return results.size(); }
    void MoveSel(int d) {
        int n = (int)Count(); if (!n) return;
        sel = std::clamp(sel + d, 0, n - 1);
        int vis = VisibleRows();
        if (sel < scroll) scroll = sel; else if (sel >= scroll + vis) scroll = sel - vis + 1;
        Invalidate();
    }
    int VisibleRows() const { return std::max(1, (ch - STATUSH - HEADH) / ROWH); }
    void OpenSel(bool folder) {
        Result r;
        { std::lock_guard<std::mutex> lk(mx); if (sel < 0 || sel >= (int)results.size()) return; r = results[sel]; }
        if (r.app) { HANDLE h = RunAsync(ExpandEnv(L"%WINDIR%\\explorer.exe"), L"\"shell:AppsFolder\\" + r.path + L"\"", false); if (h) CloseHandle(h); }   // r.path = id dell'app
        else if (folder) { HANDLE h = RunAsync(ExpandEnv(L"%WINDIR%\\explorer.exe"), L"/select,\"" + r.path + L"\"", false); if (h) CloseHandle(h); }
        else ShellExecuteW(hwnd, nullptr, r.path.c_str(), nullptr, r.folder.c_str(), SW_SHOWNORMAL);
    }

    // ------------------------------------------------------------------ disegno
    void PaintClient(Graphics& g, float s) override {
        // riquadro sinistro come l'Assistente ricerca di XP
        RECT pane = Dev(RECT{ 0, 0, PANE, ch });
        Color pc[] = { Color(255, 0x7B, 0xA2, 0xE7), Color(255, 0x63, 0x75, 0xD6) }; float pp[] = { 0, 1 };
        Luna::Gradient(g, RectF((REAL)pane.left, (REAL)pane.top, (REAL)(pane.right - pane.left), (REAL)(pane.bottom - pane.top)), pc, pp, 2);
        RectF box(pane.left + 10 * s, pane.top + 12 * s, (PANE - 20) * s, 176 * s);
        std::unique_ptr<GraphicsPath> bp(Luna::RoundRect(box.X, box.Y, box.Width, box.Height, 5 * s));
        SolidBrush bb(Color(255, 0xF2, 0xF5, 0xFC)); g.FillPath(&bb, bp.get());
        Pen bpn(Color(255, 0xFF, 0xFF, 0xFF), std::max(1.f, s)); g.DrawPath(&bpn, bp.get());
        int is = (int)std::lround(24 * s);
        Luna::DrawImg(g, Luna::Img(L"sm_cerca", is), box.X + 8 * s, box.Y + 8 * s, (REAL)is, (REAL)is);
        // cornice della casella di testo (stile XP: bordo blu-grigio)
        RECT e = Dev(RECT{ 20, 114, 198, 140 });
        SolidBrush wb(Color(255, 255, 255, 255)); g.FillRectangle(&wb, (REAL)e.left, (REAL)e.top, (REAL)(e.right - e.left), (REAL)(e.bottom - e.top));
        Pen ep(Color(255, 0x7F, 0x9D, 0xB9), std::max(1.f, s)); g.DrawRectangle(&ep, (REAL)e.left, (REAL)e.top, (REAL)(e.right - e.left - 1), (REAL)(e.bottom - e.top - 1));
        // barra di stato
        RECT sb = Dev(RECT{ PANE, ch - STATUSH, cw, ch });
        Color sc[] = { Color(255, 0xF1, 0xEF, 0xE2), Color(255, 0xE3, 0xDF, 0xCB) };
        Luna::Gradient(g, RectF((REAL)sb.left, (REAL)sb.top, (REAL)(sb.right - sb.left), (REAL)(sb.bottom - sb.top)), sc, pp, 2);
    }
    void PaintList(Graphics& g, RECT d, float s) {
        float W = (float)(d.right - d.left);
        SolidBrush white(Color(255, 255, 255, 255)); g.FillRectangle(&white, (REAL)d.left, (REAL)d.top, W, (REAL)(d.bottom - d.top));
        float hh = HEADH * s, rh = ROWH * s, colName = std::max(240.f * s, W * 0.42f);
        Color hc[] = { Color(255, 0xFF, 0xFF, 0xFF), Color(255, 0xEB, 0xEA, 0xDB) }; float hp[] = { 0, 1 };
        Luna::Gradient(g, RectF((REAL)d.left, (REAL)d.top, W, hh), hc, hp, 2);
        Pen hl(Color(255, 0xD6, 0xD2, 0xC2), std::max(1.f, s));
        g.DrawLine(&hl, (REAL)d.left, d.top + hh - 1, (REAL)d.right, d.top + hh - 1);
        g.DrawLine(&hl, d.left + colName, d.top + 3 * s, d.left + colName, d.top + hh - 4 * s);
        HFONT f = Luna::Font((int)std::lround(11 * s));
        RECT h1{ (LONG)(d.left + 8 * s), d.top, (LONG)(d.left + colName - 4 * s), (LONG)(d.top + hh) };
        RECT h2{ (LONG)(d.left + colName + 8 * s), d.top, d.right - 4, (LONG)(d.top + hh) };
        Luna::Text(g, T(S_SR_COL_NAME), h1, RGB(0, 0, 0), f, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        Luna::Text(g, T(S_SR_COL_FOLDER), h2, RGB(0, 0, 0), f, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        std::vector<Result> rows;
        { std::lock_guard<std::mutex> lk(mx); int vis = VisibleRows() + 1;
          for (int i = scroll; i < (int)results.size() && i < scroll + vis; i++) rows.push_back(results[i]); }
        Region old; g.GetClip(&old); g.SetClip(RectF((REAL)d.left, d.top + hh, W, (REAL)(d.bottom - d.top) - hh), CombineModeIntersect);
        int isz = 16, isz2 = 16; if (il) ImageList_GetIconSize(il, &isz, &isz2);
        for (int k = 0; k < (int)rows.size(); k++) {
            int i = scroll + k; float y = d.top + hh + k * rh;
            bool on = i == sel;
            if (on) { SolidBrush sbr(Color(255, 0x31, 0x6A, 0xC5)); g.FillRectangle(&sbr, (REAL)d.left + 2 * s, y, colName - 4 * s, rh); }
            if (il && rows[k].icon >= 0) {
                HDC dc = g.GetHDC();
                ImageList_Draw(il, rows[k].icon, dc, (int)(d.left + 6 * s), (int)(y + (rh - isz) / 2), ILD_TRANSPARENT);
                g.ReleaseHDC(dc);
            }
            RECT tn{ (LONG)(d.left + 10 * s + isz), (LONG)y, (LONG)(d.left + colName - 4 * s), (LONG)(y + rh) };
            RECT tf{ (LONG)(d.left + colName + 8 * s), (LONG)y, d.right - 4, (LONG)(y + rh) };
            Luna::Text(g, rows[k].name, tn, on ? RGB(255, 255, 255) : RGB(0, 0, 0), f, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            Luna::Text(g, rows[k].folder, tf, RGB(0x50, 0x50, 0x50), f, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_PATH_ELLIPSIS | DT_NOPREFIX);
        }
        if (rows.empty() && searched && !busy) {
            RECT tr{ (LONG)(d.left + 12 * s), (LONG)(d.top + hh + 10 * s), d.right - 12, (LONG)(d.top + hh + 60 * s) };
            Luna::Text(g, T(S_SR_NONE), tr, RGB(0, 0, 0), f, DT_LEFT | DT_WORDBREAK);
        }
        g.SetClip(&old);
    }
    int RowAt(int yDev) {
        RECT l = Dev(ListRect());
        float y = yDev - l.top - HEADH * s; if (y < 0) return -1;
        int i = scroll + (int)(y / (ROWH * s));
        return i < (int)Count() ? i : -1;
    }
    LRESULT OnMessage(UINT m, WPARAM w, LPARAM l, bool& handled) override {
        switch (m) {
        case WM_APP + 50: case WM_APP + 51:
            if ((unsigned)w != gen) { handled = true; return 0; }
            if (m == WM_APP + 51) busy = false;
            { size_t n = Count(); Status(busy ? std::wstring(T(S_SR_BUSY)) : n ? Fmt(T(S_SR_FOUND), (int)n) : std::wstring(T(S_SR_DONE))); }
            handled = true; return 0;
        case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: case WM_RBUTTONUP: {
            POINT p{ GET_X_LPARAM(l), GET_Y_LPARAM(l) }; RECT lr = Dev(ListRect());
            if (!PtInRect(&lr, p)) break;
            int i = RowAt(p.y); sel = i; Invalidate();
            if (i >= 0 && m == WM_LBUTTONDBLCLK) OpenSel(false);
            if (i >= 0 && m == WM_RBUTTONUP) OpenSel(true);           // clic destro: apre la cartella che lo contiene
            handled = true; return 0; }
        case WM_MOUSEWHEEL: {
            int n = (int)Count(), vis = VisibleRows();
            scroll = std::clamp(scroll - GET_WHEEL_DELTA_WPARAM(w) / WHEEL_DELTA * 3, 0, std::max(0, n - vis));
            Invalidate(); handled = true; return 0; }
        case WM_KEYDOWN:
            if (w == VK_RETURN && sel >= 0) { OpenSel(false); handled = true; return 0; }
            if (w == VK_DOWN || w == VK_UP) { MoveSel(w == VK_DOWN ? 1 : -1); handled = true; return 0; }
            break;
        case WM_CTLCOLOREDIT: SetBkColor((HDC)w, RGB(255, 255, 255)); handled = true; return (LRESULT)GetStockObject(WHITE_BRUSH);
        case WM_SETFOCUS: if (edit) SetFocus(edit); break;
        }
        return 0;
    }
    void OnClick(Ctl* c) override { if (c->id == ID_GO) Run(); }
    bool OnCloseRequest() override { ++gen; return true; }
    void OnDestroyed() override { edit = nullptr; hwnd = nullptr; }
};

static SearchWin* g_win = nullptr;      // unico, mai distrutto (i thread di ricerca possono ancora riferirsi a lui)

void Open(const std::wstring& initial) {
    GfxInit();
    if (!g_win) g_win = new SearchWin();
    if (g_win->hwnd && IsWindow(g_win->hwnd)) {
        ShowWindow(g_win->hwnd, SW_RESTORE); SetForegroundWindow(g_win->hwnd);
        if (!initial.empty()) { g_win->SetText(initial); g_win->Run(); }
        SetFocus(g_win->edit);
        return;
    }
    g_win->hwnd = nullptr;
    ++g_win->gen;                                      // una ricerca ancora in corso non aggiunge piu' risultati
    { std::lock_guard<std::mutex> lk(g_win->mx); g_win->results.clear(); }
    g_win->sel = -1; g_win->scroll = 0; g_win->searched = false; g_win->busy = false;
    g_win->Build();
    POINT pt; GetCursorPos(&pt);
    if (!g_win->Create(nullptr, CW_USEDEFAULT, CW_USEDEFAULT, MonitorFromPoint(pt, MONITOR_DEFAULTTOPRIMARY))) return;
    g_win->CreateEdit();
    g_win->Show(SW_SHOW);
    SetForegroundWindow(g_win->hwnd);
    SetFocus(g_win->edit);
    if (!initial.empty()) { g_win->SetText(initial); g_win->Run(); }
}

}   // namespace XpSearch
