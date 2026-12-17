// Nyxia XP - "Esplora risorse XP": finestra di Windows XP (barra Luna, X rossa, menu, pulsanti standard,
// barra Indirizzo, riquadro attivita' e "Cartelle") che ospita l'elenco dei file di Windows (IExplorerBrowser).
// I file, il tasto destro, copia/incolla e il trascinamento sono quelli di Windows; l'elenco usa il disegno
// classico (selezione blu XP) perche' vive dentro questo programma: nessun tema di sistema viene toccato.
#include "luna.h"
#include "i18n.h"
#include <shobjidl.h>
#include <shlguid.h>
#include <uxtheme.h>
#include <commoncontrols.h>
#include <mutex>
#include <condition_variable>
#include <deque>
#include <thread>

using namespace Gdiplus;

namespace XpExplorer {

static const int MENU_H = 22, TOOL_H = 40, ADDR_H = 28, STATUS_H = 22, PANE_W = 210;
enum { ID_BACK = 10, ID_FWD, ID_UP, ID_SEARCH, ID_FOLDERS, ID_VIEWS, ID_GO,
       ID_M_FILE = 30, ID_M_EDIT, ID_M_VIEW, ID_M_TOOLS, ID_M_HELP,
       ID_L_NEWFOLDER = 50, ID_L_RENAME, ID_L_COPY, ID_L_DELETE, ID_L_DESKTOP, ID_L_DOCS, ID_L_PC, ID_L_NET,
       ID_STATUS = 70 };
enum { CMD_NEWFOLDER = 1, CMD_CLOSE, CMD_CUT, CMD_COPY, CMD_PASTE, CMD_SELALL, CMD_THUMBS, CMD_TILES, CMD_ICONS, CMD_LIST, CMD_DETAILS,
       CMD_REFRESH, CMD_FOLDEROPTS, CMD_ABOUT };

class Win;

// eventi di navigazione dell'elenco
class Events : public IExplorerBrowserEvents {
public:
    Win* w; LONG ref = 1;
    explicit Events(Win* x) : w(x) {}
    IFACEMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (riid == IID_IUnknown || riid == IID_IExplorerBrowserEvents) { *ppv = static_cast<IExplorerBrowserEvents*>(this); AddRef(); return S_OK; }
        *ppv = nullptr; return E_NOINTERFACE;
    }
    IFACEMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&ref); }
    IFACEMETHODIMP_(ULONG) Release() override { LONG r = InterlockedDecrement(&ref); if (!r) delete this; return r; }
    IFACEMETHODIMP OnNavigationPending(PCIDLIST_ABSOLUTE) override { return S_OK; }
    IFACEMETHODIMP OnViewCreated(IShellView*) override { return S_OK; }
    IFACEMETHODIMP OnNavigationComplete(PCIDLIST_ABSOLUTE pidl) override;
    IFACEMETHODIMP OnNavigationFailed(PCIDLIST_ABSOLUTE) override { return S_OK; }
};
// albero "Cartelle"
class TreeEvents : public INameSpaceTreeControlEvents {
public:
    Win* w; LONG ref = 1;
    explicit TreeEvents(Win* x) : w(x) {}
    IFACEMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (riid == IID_IUnknown || riid == IID_INameSpaceTreeControlEvents) { *ppv = static_cast<INameSpaceTreeControlEvents*>(this); AddRef(); return S_OK; }
        *ppv = nullptr; return E_NOINTERFACE;
    }
    IFACEMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&ref); }
    IFACEMETHODIMP_(ULONG) Release() override { LONG r = InterlockedDecrement(&ref); if (!r) delete this; return r; }
    IFACEMETHODIMP OnItemClick(IShellItem*, NSTCEHITTEST, NSTCECLICKTYPE) override { return S_FALSE; }
    IFACEMETHODIMP OnPropertyItemCommit(IShellItem*) override { return S_FALSE; }
    IFACEMETHODIMP OnItemStateChanging(IShellItem*, NSTCITEMSTATE, NSTCITEMSTATE) override { return S_OK; }
    IFACEMETHODIMP OnItemStateChanged(IShellItem*, NSTCITEMSTATE, NSTCITEMSTATE) override { return S_OK; }
    IFACEMETHODIMP OnSelectionChanged(IShellItemArray* sel) override;
    IFACEMETHODIMP OnKeyboardInput(UINT, WPARAM, LPARAM) override { return S_FALSE; }
    IFACEMETHODIMP OnBeforeExpand(IShellItem*) override { return S_OK; }
    IFACEMETHODIMP OnAfterExpand(IShellItem*) override { return S_OK; }
    IFACEMETHODIMP OnBeginLabelEdit(IShellItem*) override { return S_OK; }
    IFACEMETHODIMP OnEndLabelEdit(IShellItem*) override { return S_OK; }
    IFACEMETHODIMP OnGetToolTip(IShellItem*, LPWSTR, int) override { return E_NOTIMPL; }
    IFACEMETHODIMP OnBeforeItemDelete(IShellItem*) override { return E_NOTIMPL; }
    IFACEMETHODIMP OnItemAdded(IShellItem*, BOOL) override { return E_NOTIMPL; }
    IFACEMETHODIMP OnItemDeleted(IShellItem*, BOOL) override { return E_NOTIMPL; }
    IFACEMETHODIMP OnBeforeContextMenu(IShellItem*, REFIID, void** ppv) override { *ppv = nullptr; return E_NOTIMPL; }
    IFACEMETHODIMP OnAfterContextMenu(IShellItem*, IContextMenu*, REFIID, void** ppv) override { *ppv = nullptr; return E_NOTIMPL; }
    IFACEMETHODIMP OnBeforeStateImageChange(IShellItem*) override { return S_OK; }
    IFACEMETHODIMP OnGetDefaultIconIndex(IShellItem*, int*, int*) override { return E_NOTIMPL; }
};

// la finestra ospita l'elenco: il doppio clic su una cartella la apre qui dentro (non in una finestra nuova)
class Host : public IServiceProvider, public ICommDlgBrowser {
public:
    Win* w; LONG ref = 1;
    explicit Host(Win* x) : w(x) {}
    IFACEMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (riid == IID_IUnknown || riid == IID_IServiceProvider) { *ppv = static_cast<IServiceProvider*>(this); AddRef(); return S_OK; }
        if (riid == IID_ICommDlgBrowser) { *ppv = static_cast<ICommDlgBrowser*>(this); AddRef(); return S_OK; }
        *ppv = nullptr; return E_NOINTERFACE;
    }
    IFACEMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&ref); }
    IFACEMETHODIMP_(ULONG) Release() override { LONG r = InterlockedDecrement(&ref); if (!r) delete this; return r; }
    IFACEMETHODIMP QueryService(REFGUID, REFIID riid, void** ppv) override { if (riid == IID_ICommDlgBrowser) return QueryInterface(riid, ppv); *ppv = nullptr; return E_NOINTERFACE; }
    IFACEMETHODIMP OnDefaultCommand(IShellView* sv) override;
    IFACEMETHODIMP OnStateChange(IShellView*, ULONG) override { return S_OK; }
    IFACEMETHODIMP IncludeObject(IShellView*, PCUITEMID_CHILD) override { return S_OK; }
};

// toglie lo stile "Explorer" di Windows 11 all'elenco e all'albero: selezione classica blu, come in XP
// (Windows riapplica il suo stile quando crea o cambia la vista: si ricontrolla e si toglie di nuovo)
static bool g_inDragImage = false;                  // Windows sta preparando l'immagine del trascinamento
static const UINT WM_NYX_THUMB = RegisterWindowMessageW(L"NyxiaXP.Esplora.Anteprima");   // anteprime pronte (dal lavoratore)
static void TakeThumbs(HWND lv);
static LRESULT CALLBACK ClassicProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
    static const UINT dragImage = RegisterWindowMessageW(DI_GETDRAGIMAGE);
    if (m == dragImage) { g_inDragImage = true; LRESULT r = DefSubclassProc(h, m, w, l); g_inDragImage = false; return r; }
    if (m == WM_NYX_THUMB) { TakeThumbs(h); return 0; }
    LRESULT r = DefSubclassProc(h, m, w, l);
    if (m == WM_THEMECHANGED && GetWindowTheme(h)) SetWindowTheme(h, L"", L"");   // Windows ha rimesso il suo stile: si toglie subito
    if (m == WM_NCDESTROY) RemoveWindowSubclass(h, ClassicProc, 7);
    return r;
}
// trascinamento: nel registro quanti elementi, quanto e' durato e dove sono stati lasciati (elenco, albero, altro
// programma), per capire subito un caso che non va. Il trascinamento resta interamente quello di Windows.
static std::wstring DescribeDrop(POINT pt) {
    HWND h = WindowFromPoint(pt); if (!h) return L"fuori dalle finestre";
    wchar_t c[64] = L""; GetClassNameW(h, c, 64);
    std::wstring r = c;
    DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId()) return r + L" (altro programma)";
    if (!wcscmp(c, L"SysListView32")) {
        LVHITTESTINFO hi{}; hi.pt = pt; ScreenToClient(h, &hi.pt);
        int i = (int)SendMessageW(h, LVM_HITTEST, 0, (LPARAM)&hi);
        if (i < 0) return r + L" sullo sfondo (cartella aperta)";
        wchar_t t[260] = L""; LVITEMW it{}; it.pszText = t; it.cchTextMax = 260; SendMessageW(h, LVM_GETITEMTEXTW, i, (LPARAM)&it);
        return r + L" su '" + t + L"'";
    }
    if (!wcscmp(c, L"SysTreeView32")) {
        TVHITTESTINFO hi{}; hi.pt = pt; ScreenToClient(h, &hi.pt);
        HTREEITEM ti = (HTREEITEM)SendMessageW(h, TVM_HITTEST, 0, (LPARAM)&hi);
        if (!ti) return r + L" (nessuna cartella)";
        wchar_t t[260] = L""; TVITEMW it{}; it.mask = TVIF_TEXT; it.hItem = ti; it.pszText = t; it.cchTextMax = 260; SendMessageW(h, TVM_GETITEMW, 0, (LPARAM)&it);
        return r + L" su '" + t + L"'";
    }
    return r;
}
// cartelle come in XP: Windows 11 disegna nell'icona di una cartella un'anteprima di cio' che contiene (foto, documenti).
// Per le cartelle l'elenco non disegna l'immagine di Windows e al suo posto, nello stesso punto, si disegna l'icona della
// cartella (quella XP, o quella personalizzata della cartella) con selezione e simboli sovrapposti come farebbe l'elenco.
// Con l'opzione "cartelle XP" Windows mostra solo icone (come XP: sul desktop una cartella con foto resta una cartella XP);
// qui dentro le immagini, i video e i documenti hanno comunque l'anteprima, preparata da un lavoratore in sottofondo.
static bool g_plainFolders = true;
static bool g_ownThumbs = false;                               // Windows mostra solo icone: le anteprime le disegna questa finestra
static bool g_dragging = false;                                // trascinamento in corso (non riaprire la finestra in quel momento)
static IFolderView2* (*g_viewOf)() = nullptr;                 // vista aperta (impostata dalla finestra)
static std::map<std::tuple<int, int, int>, HIMAGELIST> g_folderIl;
struct ThumbReq { std::wstring key; PIDLIST_ABSOLUTE pidl; int cx, cy; unsigned gen; };
struct ThumbRes { std::wstring key; HBITMAP bmp; int cx, cy; unsigned gen; };
struct ThumbState {                                            // condiviso con il lavoratore: mai distrutto (all'uscita puo' essere ancora dentro Windows)
    std::mutex mx; std::condition_variable cv; std::deque<ThumbReq> q; std::vector<ThumbRes> done;
    bool started = false; HWND notify = nullptr;
};
static ThumbState* g_th = new ThumbState();
static unsigned g_thGen = 1;                                   // cambia a ogni cartella aperta: i risultati vecchi si scartano
static std::map<std::wstring, int> g_thIdx;                    // anteprima -> posto nella lista (-1 nessuna, -2 in preparazione)
static std::map<std::pair<int, int>, HIMAGELIST> g_thIl;
static void ThumbWorker() {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    for (;;) {
        ThumbReq r;
        { std::unique_lock<std::mutex> lk(g_th->mx); g_th->cv.wait(lk, [] { return !g_th->q.empty(); }); r = g_th->q.back(); g_th->q.pop_back(); }   // prima le ultime chieste (quelle in vista)
        HBITMAP bmp = nullptr;
        IShellItemImageFactory* f = nullptr;
        if (SUCCEEDED(SHCreateItemFromIDList(r.pidl, IID_PPV_ARGS(&f))) && f) { if (FAILED(f->GetImage(SIZE{ r.cx, r.cy }, SIIGBF_THUMBNAILONLY, &bmp))) bmp = nullptr; f->Release(); }
        CoTaskMemFree(r.pidl);
        HWND n;
        { std::lock_guard<std::mutex> lk(g_th->mx); g_th->done.push_back({ r.key, bmp, r.cx, r.cy, r.gen }); n = g_th->notify; }
        if (n) PostMessageW(n, WM_NYX_THUMB, 0, 0);
    }
}
static void ResetThumbs() {
    g_thGen++;
    { std::lock_guard<std::mutex> lk(g_th->mx); for (auto& r : g_th->q) CoTaskMemFree(r.pidl); g_th->q.clear(); for (auto& d : g_th->done) if (d.bmp) DeleteObject(d.bmp); g_th->done.clear(); }
    g_thIdx.clear();
    for (auto& kv : g_thIl) ImageList_Destroy(kv.second);
    g_thIl.clear();
}
// immagine qualsiasi al centro di una casella cx x cy a 32 bit (senza trasparenza: opaca, come le foto)
static HBITMAP FitBitmap(HBITMAP src, int cx, int cy) {
    BITMAP b{}; if (!GetObjectW(src, sizeof b, &b) || b.bmWidth <= 0 || !b.bmHeight) return nullptr;
    int w = b.bmWidth, h = std::abs(b.bmHeight);
    std::vector<DWORD> px((size_t)w * h);
    BITMAPINFO bi{}; bi.bmiHeader = { sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB };
    HDC dc = GetDC(nullptr); int ok = GetDIBits(dc, src, 0, h, px.data(), &bi, DIB_RGB_COLORS); ReleaseDC(nullptr, dc);
    if (!ok) return nullptr;
    bool alpha = false; for (DWORD p : px) if (p >> 24) { alpha = true; break; }
    if (!alpha) for (DWORD& p : px) p |= 0xFF000000;
    BITMAPINFO bo{}; bo.bmiHeader = { sizeof(BITMAPINFOHEADER), cx, -cy, 1, 32, BI_RGB };
    void* bits = nullptr; HBITMAP out = CreateDIBSection(nullptr, &bo, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!out || !bits) return out;
    memset(bits, 0, (size_t)cx * cy * 4);
    int ox = (cx - w) / 2, oy = (cy - h) / 2;
    for (int y = 0; y < h; y++) {
        int dy = oy + y; if (dy < 0 || dy >= cy) continue;
        for (int x = 0; x < w; x++) { int dx = ox + x; if (dx >= 0 && dx < cx) ((DWORD*)bits)[(size_t)dy * cx + dx] = px[(size_t)y * w + x]; }
    }
    return out;
}
// anteprime arrivate dal lavoratore: nella lista della loro misura, poi l'elenco si ridisegna
static void TakeThumbs(HWND lv) {
    std::vector<ThumbRes> got;
    { std::lock_guard<std::mutex> lk(g_th->mx); got.swap(g_th->done); }
    bool any = false;
    for (auto& r : got) {
        if (r.gen == g_thGen) {
            int idx = -1;
            if (r.bmp) {
                if (HBITMAP fit = FitBitmap(r.bmp, r.cx, r.cy)) {
                    HIMAGELIST& il = g_thIl[{ r.cx, r.cy }];
                    if (!il) il = ImageList_Create(r.cx, r.cy, ILC_COLOR32, 16, 16);
                    if (il) idx = ImageList_Add(il, fit, nullptr);
                    DeleteObject(fit);
                }
            }
            g_thIdx[r.key] = idx < 0 ? -1 : idx;
            any = any || idx >= 0;
        }
        if (r.bmp) DeleteObject(r.bmp);
    }
    if (any && lv) InvalidateRect(lv, nullptr, FALSE);
}
// anteprima dell'elemento (file, non cartella): true se pronta; se mai chiesta, la chiede al lavoratore
static bool ThumbFor(int item, int cx, int cy, HWND lv, HIMAGELIST& il, int& idx) {
    if (!g_ownThumbs || !g_viewOf || item < 0) return false;
    IFolderView2* fv = g_viewOf(); if (!fv) return false;
    IShellItem* it = nullptr; bool ready = false; SFGAOF a = 0;
    if (SUCCEEDED(fv->GetItem(item, IID_PPV_ARGS(&it))) && it && SUCCEEDED(it->GetAttributes(SFGAO_FOLDER | SFGAO_STREAM | SFGAO_LINK, &a)) &&
        !(a & SFGAO_LINK) && (!(a & SFGAO_FOLDER) || (a & SFGAO_STREAM))) {
        LPWSTR name = nullptr;
        if (SUCCEEDED(it->GetDisplayName(SIGDN_DESKTOPABSOLUTEPARSING, &name)) && name) {
            std::wstring key = std::wstring(name) + L"|" + std::to_wstring(cx) + L"x" + std::to_wstring(cy);
            CoTaskMemFree(name);
            auto f = g_thIdx.find(key);
            if (f == g_thIdx.end()) {
                PIDLIST_ABSOLUTE p = nullptr;
                if (SUCCEEDED(SHGetIDListFromObject(it, &p)) && p) {
                    g_thIdx[key] = -2;
                    std::lock_guard<std::mutex> lk(g_th->mx);
                    g_th->q.push_back({ key, p, cx, cy, g_thGen });
                    g_th->notify = lv;
                    if (!g_th->started) { g_th->started = true; std::thread(ThumbWorker).detach(); }
                    g_th->cv.notify_one();
                }
            } else if (f->second >= 0) {
                auto l = g_thIl.find({ cx, cy });
                if (l != g_thIl.end()) { il = l->second; idx = f->second; ready = true; }
            }
        }
    }
    if (it) it->Release();
    fv->Release();
    return ready;
}
// lista delle immagini dell'elenco e misura delle icone; false se piccole (li' Windows non mette anteprime)
static bool BigImages(HWND lv, HIMAGELIST& il, int& cx, int& cy) {
    DWORD view = (DWORD)SendMessageW(lv, LVM_GETVIEW, 0, 0);
    il = (HIMAGELIST)SendMessageW(lv, LVM_GETIMAGELIST, (view == LV_VIEW_ICON || view == LV_VIEW_TILE) ? LVSIL_NORMAL : LVSIL_SMALL, 0);
    return il && ImageList_GetIconSize(il, &cx, &cy) && cx >= 40 && cy >= 40;
}
// elemento dell'elenco che e' una cartella (non .zip, non collegamento): restituisce l'elemento (da rilasciare)
static IShellItem* FolderAt(int item) {
    if (!g_viewOf || item < 0) return nullptr;
    IFolderView2* fv = g_viewOf(); if (!fv) return nullptr;
    IShellItem* it = nullptr; SFGAOF a = 0;
    if (FAILED(fv->GetItem(item, IID_PPV_ARGS(&it))) || !it || FAILED(it->GetAttributes(SFGAO_FOLDER | SFGAO_STREAM | SFGAO_LINK, &a)) ||
        !(a & SFGAO_FOLDER) || (a & (SFGAO_STREAM | SFGAO_LINK))) { if (it) it->Release(); it = nullptr; }
    fv->Release();
    return it;
}
static HIMAGELIST FolderImage(IShellItem* it, int cx, int cy) {
    PIDLIST_ABSOLUTE pidl = nullptr; int icon = -1;
    if (SUCCEEDED(SHGetIDListFromObject(it, &pidl))) { SHFILEINFOW fi{}; if (SHGetFileInfoW((LPCWSTR)pidl, 0, &fi, sizeof fi, SHGFI_PIDL | SHGFI_SYSICONINDEX)) icon = fi.iIcon; CoTaskMemFree(pidl); }
    if (icon < 0) return nullptr;
    auto key = std::make_tuple(icon, cx, cy);
    auto f = g_folderIl.find(key); if (f != g_folderIl.end()) return f->second;
    IShellItemImageFactory* sf = nullptr; HBITMAP src = nullptr;
    if (SUCCEEDED(it->QueryInterface(IID_PPV_ARGS(&sf)))) { sf->GetImage(SIZE{ cx, cy }, SIIGBF_ICONONLY, &src); sf->Release(); }
    if (!src) return nullptr;
    BITMAP b{}; GetObjectW(src, sizeof b, &b);
    HBITMAP fit = src;
    if (b.bmWidth != cx || std::abs(b.bmHeight) != cy) {
        // misura diversa: al centro di una casella vuota della misura giusta (pixel copiati cosi' come sono, trasparenza compresa)
        BITMAPINFO bi{}; bi.bmiHeader = { sizeof(BITMAPINFOHEADER), cx, -cy, 1, 32, BI_RGB };
        void* bits = nullptr; fit = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (fit) {
            HDC sd = CreateCompatibleDC(nullptr), dd = CreateCompatibleDC(nullptr);
            HGDIOBJ so = SelectObject(sd, src), dobj = SelectObject(dd, fit);
            int w = std::min(cx, (int)b.bmWidth), h = std::min(cy, (int)std::abs(b.bmHeight));
            BitBlt(dd, (cx - w) / 2, (cy - h) / 2, w, h, sd, 0, 0, SRCCOPY);
            SelectObject(sd, so); SelectObject(dd, dobj); DeleteDC(sd); DeleteDC(dd);
        }
    }
    HIMAGELIST il = fit ? ImageList_Create(cx, cy, ILC_COLOR32, 1, 0) : nullptr;
    if (il && ImageList_Add(il, fit, nullptr) < 0) { ImageList_Destroy(il); il = nullptr; }
    if (fit && fit != src) DeleteObject(fit);
    DeleteObject(src);
    if (il) g_folderIl[key] = il;
    return il;
}
static void FreeFolderImages() { for (auto& kv : g_folderIl) ImageList_Destroy(kv.second); g_folderIl.clear(); }
// immagine disegnata da qui per l'elemento: icona XP della cartella oppure anteprima pronta del file
static bool OwnImage(HWND lv, int item, int cx, int cy, HIMAGELIST& il, int& idx) {
    il = nullptr; idx = 0;
    if (IShellItem* it = FolderAt(item)) { if (g_plainFolders) il = FolderImage(it, cx, cy); it->Release(); return il != nullptr; }
    return ThumbFor(item, cx, cy, lv, il, idx);
}
// dopo che l'elenco ha disegnato l'elemento (senza immagine): l'immagine nostra dove sarebbe stata quella di Windows
static void DrawPlainFolder(HWND lv, NMLVCUSTOMDRAW* cd) {
    int item = (int)cd->nmcd.dwItemSpec, cx = 0, cy = 0, idx = 0; HIMAGELIST lvIl = nullptr, il = nullptr;
    if (!BigImages(lv, lvIl, cx, cy)) return;
    if (!OwnImage(lv, item, cx, cy, il, idx)) return;
    RECT ir{}; ir.left = LVIR_ICON;
    if (!SendMessageW(lv, LVM_GETITEMRECT, item, (LPARAM)&ir)) return;
    int x = ir.left + (ir.right - ir.left - cx) / 2, y = ir.top + (ir.bottom - ir.top - cy) / 2;
    UINT st = (UINT)SendMessageW(lv, LVM_GETITEMSTATE, item, LVIS_SELECTED | LVIS_CUT | LVIS_DROPHILITED | LVIS_OVERLAYMASK);
    bool sel = (st & LVIS_DROPHILITED) || ((st & LVIS_SELECTED) && GetFocus() == lv);
    COLORREF fg = (st & LVIS_CUT) && !sel ? GetSysColor(COLOR_WINDOW) : CLR_DEFAULT;
    ImageList_DrawEx(il, idx, cd->nmcd.hdc, x, y, 0, 0, CLR_NONE, fg, ILD_TRANSPARENT | ((sel || (st & LVIS_CUT)) ? ILD_BLEND50 : 0));
    // simboli sovrapposti dell'elenco (sincronizzazione, condivisione...)
    int ov = (int)((st & LVIS_OVERLAYMASK) >> 8);
    if (ov) {
        IImageList* p = nullptr; int idx = -1;
        if (SUCCEEDED(HIMAGELIST_QueryInterface(lvIl, IID_PPV_ARGS(&p))) && p) {
            if (SUCCEEDED(p->GetOverlayImage(ov, &idx)) && idx >= 0) {
                IMAGELISTDRAWPARAMS dp{ sizeof dp }; dp.himl = lvIl; dp.i = idx; dp.hdcDst = cd->nmcd.hdc; dp.x = x; dp.y = y; dp.rgbBk = CLR_NONE; dp.rgbFg = CLR_DEFAULT; dp.fStyle = ILD_TRANSPARENT;
                p->Draw(&dp);
            }
            p->Release();
        }
    }
}
static LRESULT CALLBACK ViewProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
    if (m == WM_NOTIFY && l) {
        NMHDR* nh = (NMHDR*)l;
        if (nh->code == LVN_GETDISPINFOW && (g_plainFolders || g_ownThumbs) && !g_inDragImage) {
            LRESULT r = DefSubclassProc(h, m, w, l);
            auto* di = (NMLVDISPINFOW*)l;
            if ((di->item.mask & LVIF_IMAGE) && di->item.iImage >= 0) {
                HIMAGELIST il = nullptr, own = nullptr; int cx = 0, cy = 0, idx = 0;
                if (BigImages(nh->hwndFrom, il, cx, cy) && OwnImage(nh->hwndFrom, di->item.iItem, cx, cy, own, idx)) di->item.iImage = I_IMAGENONE;
            }
            return r;
        }
        if (nh->code == NM_CUSTOMDRAW && (g_plainFolders || g_ownThumbs)) {
            auto* cd = (NMLVCUSTOMDRAW*)l;
            LRESULT r = DefSubclassProc(h, m, w, l);
            if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) { if (g_ownThumbs) TakeThumbs(nh->hwndFrom); return r | CDRF_NOTIFYITEMDRAW; }
            if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) return r | CDRF_NOTIFYPOSTPAINT;
            if (cd->nmcd.dwDrawStage == CDDS_ITEMPOSTPAINT) DrawPlainFolder(nh->hwndFrom, cd);
            return r;
        }
        if (nh->code == LVN_BEGINDRAG || nh->code == LVN_BEGINRDRAG) {
            int n = (int)SendMessageW(nh->hwndFrom, LVM_GETSELECTEDCOUNT, 0, 0);
            ULONGLONG t0 = GetTickCount64();
            g_dragging = true;
            LRESULT r = DefSubclassProc(h, m, w, l);          // qui dentro Windows esegue il trascinamento
            g_dragging = false;
            POINT pt; GetCursorPos(&pt);
            Log(L"Esplora XP: trascinamento di %d elementi (tasto %s), %llu ms, lasciato in %s", n, nh->code == LVN_BEGINDRAG ? L"sinistro" : L"destro",
                GetTickCount64() - t0, DescribeDrop(pt).c_str());
            return r;
        }
    }
    if (m == WM_NCDESTROY) RemoveWindowSubclass(h, ViewProc, 8);
    return DefSubclassProc(h, m, w, l);
}
// l = carattere da usare (Tahoma come XP, alla scala della finestra: se la finestra e' rimpicciolita, anche il testo)
static BOOL CALLBACK Classic(HWND h, LPARAM l) {
    wchar_t c[64]; GetClassNameW(h, c, 64);
    DWORD_PTR dummy;
    if (!wcscmp(c, L"SHELLDLL_DefView")) { if (!GetWindowSubclass(h, ViewProc, 8, &dummy)) SetWindowSubclass(h, ViewProc, 8, 0); return TRUE; }
    bool lv = !wcscmp(c, L"SysListView32"), tv = !wcscmp(c, L"SysTreeView32");
    if (!lv && !tv) return TRUE;
    if (!GetWindowSubclass(h, ClassicProc, 7, &dummy)) SetWindowSubclass(h, ClassicProc, 7, 0);
    HFONT f = (HFONT)l;
    if (f && (HFONT)SendMessageW(h, WM_GETFONT, 0, 0) != f) SendMessageW(h, WM_SETFONT, (WPARAM)f, TRUE);
    if (tv) {   // albero come XP: linee tratteggiate e caselle +/-
        LONG_PTR st = GetWindowLongPtrW(h, GWL_STYLE), want = st | TVS_HASLINES | TVS_HASBUTTONS | TVS_LINESATROOT;
        if (want != st) SetWindowLongPtrW(h, GWL_STYLE, want);
        SendMessageW(h, TVM_SETEXTENDEDSTYLE, TVS_EX_FADEINOUTEXPANDOS, 0);
    }
    if (GetWindowTheme(h)) { SetWindowTheme(h, L"", L""); InvalidateRect(h, nullptr, TRUE); }
    return TRUE;
}

class Win : public LunaWindow {
public:
    IExplorerBrowser* eb = nullptr; DWORD cookie = 0; Events* ev = nullptr; Host* host = nullptr;
    INameSpaceTreeControl* tree = nullptr; DWORD treeCookie = 0; TreeEvents* tev = nullptr;
    HWND addr = nullptr;
    PIDLIST_ABSOLUTE cur = nullptr;
    HICON icoSmall = nullptr, icoBig = nullptr;   // icona della cartella aperta (barra delle applicazioni, Alt+Tab)
    bool showTree = false, navFromTree = false;
    int navCount = 0, backDepth = 0, fwdDepth = 0, classicTicks = 0;
    std::wstring folderName, details;
    // sorveglianza della cartella aperta: Windows non sempre avvisa l'elenco quando i file cambiano su disco
    // (per esempio sul Desktop): qui ci si accorge da soli e si chiede a Windows di aggiornare la cartella
    std::vector<HANDLE> watch; std::vector<std::wstring> watchPath; std::vector<bool> watchNames;
    ULONGLONG contentSince = 0, notifiedAt = 0;
    int hot = -1, down = -1;            // pulsanti della barra degli strumenti / menu (disegnati qui)
    struct TB { int id; RECT r; };
    std::vector<TB> tbs;

    // programma aggiornato mentre la finestra era aperta: si riapre da sola con la versione nuova, nella stessa cartella,
    // appena e' ferma (cosi' non resta mai una finestra con i difetti gia' corretti)
    FILETIME exeTime{}; int updTicks = 0; bool relaunching = false;
    static bool ExeTime(FILETIME& t) {
        wchar_t p[MAX_PATH] = L""; if (!GetModuleFileNameW(nullptr, p, MAX_PATH)) return false;
        WIN32_FILE_ATTRIBUTE_DATA d{}; if (!GetFileAttributesExW(p, GetFileExInfoStandard, &d)) return false;
        t = d.ftLastWriteTime; return true;
    }
    bool Idle() {
        if (g_dragging || GetAsyncKeyState(VK_LBUTTON) < 0 || GetAsyncKeyState(VK_RBUTTON) < 0) return false;
        GUITHREADINFO gi{ sizeof gi };
        if (GetGUIThreadInfo(GetCurrentThreadId(), &gi) && (gi.flags & (GUI_INMENUMODE | GUI_INMOVESIZE | GUI_POPUPMENUMODE | GUI_SYSTEMMENUMODE))) return false;
        wchar_t fc[32] = L""; if (HWND f = GetFocus()) GetClassNameW(f, fc, 32);
        if (!_wcsicmp(fc, L"Edit")) return false;                              // nome o indirizzo in scrittura
        // altre finestre di questo processo (copia in corso, domande, Proprieta'): si aspetta che finiscano
        struct E { HWND me; bool other; } e{ hwnd, false };
        EnumWindows([](HWND h, LPARAM l) -> BOOL {
            auto* e = (E*)l; DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
            if (pid == GetCurrentProcessId() && h != e->me && IsWindowVisible(h)) { e->other = true; return FALSE; }
            return TRUE; }, (LPARAM)&e);
        return !e.other;
    }
    void CheckUpdated() {
        FILETIME now{};
        if (relaunching || !ExeTime(now) || !CompareFileTime(&now, &exeTime) || !Idle()) return;
        PWSTR p = nullptr; std::wstring target;
        if (cur && SUCCEEDED(SHGetNameFromIDList(cur, SIGDN_DESKTOPABSOLUTEPARSING, &p)) && p) { target = p; CoTaskMemFree(p); }
        wchar_t exe[MAX_PATH] = L""; GetModuleFileNameW(nullptr, exe, MAX_PATH);
        HANDLE h = RunAsync(exe, L"/explore \"" + target + L"\"", false);
        if (!h) { exeTime = now; return; }                                       // non partita: resta questa (e non si riprova)
        CloseHandle(h);
        relaunching = true;
        Log(L"Esplora XP: programma aggiornato, finestra riaperta con la versione nuova (%s)", target.c_str());
        PostMessageW(hwnd, WM_CLOSE, 0, 0);
    }

    LPARAM ListFont() const { return (LPARAM)Luna::Font((int)std::lround(11 * s)); }
    RECT BrowserRect() const { int top = MENU_H + TOOL_H + ADDR_H; return RECT{ PANE_W, top, cw, ch - STATUS_H }; }
    RECT PaneRect() const { int top = MENU_H + TOOL_H + ADDR_H; return RECT{ 0, top, PANE_W, ch - STATUS_H }; }

    void Build() {
        title = T(S_EX_TITLE); icon = L"cartella_aperta"; hasMin = true; hasMax = true; resizable = true;
        cw = 900; ch = 600; minCw = 560; minCh = 360;
        ctls.clear();
        Layout();
    }
    void Layout() {
        // pulsanti della barra degli strumenti e voci di menu (posizioni logiche)
        tbs.clear();
        int x = 4;
        const struct { int id; Str t; } menus[] = { { ID_M_FILE, S_EX_FILE }, { ID_M_EDIT, S_EX_EDIT }, { ID_M_VIEW, S_EX_VIEW }, { ID_M_TOOLS, S_EX_TOOLS }, { ID_M_HELP, S_EX_HELP } };
        HFONT f = Luna::Font(11);
        for (auto& m : menus) { int w = (int)Luna::Measure(T(m.t), f).cx + 16; tbs.push_back({ m.id, RECT{ x, 1, x + w, MENU_H - 1 } }); x += w; }
        int y0 = MENU_H + 2, y1 = MENU_H + TOOL_H - 3;
        tbs.push_back({ ID_BACK, RECT{ 4, y0, 4 + 92, y1 } });
        tbs.push_back({ ID_FWD, RECT{ 98, y0, 98 + 40, y1 } });
        tbs.push_back({ ID_UP, RECT{ 140, y0, 140 + 40, y1 } });
        tbs.push_back({ ID_SEARCH, RECT{ 188, y0, 188 + 78, y1 } });
        tbs.push_back({ ID_FOLDERS, RECT{ 268, y0, 268 + 88, y1 } });
        tbs.push_back({ ID_VIEWS, RECT{ 364, y0, 364 + 48, y1 } });
        int ay = MENU_H + TOOL_H;
        tbs.push_back({ ID_GO, RECT{ cw - 54, ay + 3, cw - 4, ay + ADDR_H - 3 } });
        // collegamenti del riquadro attivita'
        ctls.clear(); hover = pressed = focus = -1;
        if (!showTree) {
            int py = PaneRect().top + 12;
            auto link = [&](int id, Str t, const wchar_t* img, int y) {
                Ctl* l = Add(Ctl::Link, id, 38, y, PANE_W - 50, 16, T(t)); l->fmt = DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS; l->color = RGB(0x21, 0x5D, 0xC6);
                Ctl* i = Add(Ctl::Image, 0, 16, y, 16, 16); i->img = img;
            };
            link(ID_L_NEWFOLDER, S_EX_NEWFOLDER, L"cartella_chiusa", py + 34);
            link(ID_L_RENAME, S_EX_RENAME, L"documento", py + 56);
            link(ID_L_COPY, S_EX_COPYITEM, L"copia", py + 78);
            link(ID_L_DELETE, S_EX_DELETE, L"elimina", py + 100);
            int oy = py + 152;
            link(ID_L_DESKTOP, S_EX_DESKTOP, L"sfondo", oy + 34);
            link(ID_L_DOCS, S_SM_DOCS, L"sm_documenti", oy + 56);
            link(ID_L_PC, S_SM_PC, L"sm_computer", oy + 78);
            link(ID_L_NET, S_SM_NET, L"sm_rete", oy + 100);
        }
        Ctl* st = Add(Ctl::Label, ID_STATUS, 8, ch - STATUS_H + 4, cw - 16, 16, L"");
        st->fmt = DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS;
    }
    // ------------------------------------------------------------------ creazione
    inline static Win* self = nullptr;                // una finestra per processo
    bool Start(const std::wstring& target) {
        {
            Config c; c.Load(Paths::ConfigIni()); g_plainFolders = c.noThumbs;
            SHELLSTATEW ss{}; SHGetSetSettings(&ss, SSF_ICONSONLY, FALSE);
            g_ownThumbs = c.noThumbs && ss.fIconsOnly;      // solo icone per via dell'opzione "cartelle XP": qui le foto hanno l'anteprima
        }
        ExeTime(exeTime);
        self = this; g_viewOf = []() -> IFolderView2* { return self ? self->View() : nullptr; };
        Build();
        POINT pt; GetCursorPos(&pt);
        if (!Create(nullptr, CW_USEDEFAULT, CW_USEDEFAULT, MonitorFromPoint(pt, MONITOR_DEFAULTTOPRIMARY))) return false;
        addr = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 10, 10, hwnd, (HMENU)200, GetModuleHandleW(nullptr), nullptr);
        SetWindowSubclass(addr, AddrProc, 1, (DWORD_PTR)this);
        if (FAILED(CoCreateInstance(CLSID_ExplorerBrowser, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&eb)))) return false;
        IFolderViewOptions* fvo = nullptr;
        if (SUCCEEDED(eb->QueryInterface(IID_PPV_ARGS(&fvo)))) { fvo->SetFolderViewOptions(FVO_VISTALAYOUT, FVO_VISTALAYOUT); fvo->Release(); }   // elenco classico (SysListView32)
        eb->SetOptions(EBO_NOBORDER);
        host = new Host(this); IUnknown_SetSite(eb, static_cast<IServiceProvider*>(host));
        FOLDERSETTINGS fs{ FVM_ICON, FWF_NOHEADERINALLVIEWS | FWF_AUTOARRANGE | FWF_SNAPTOGRID };   // come XP: intestazioni solo nella vista Dettagli
        RECT br = Dev(BrowserRect());
        if (FAILED(eb->Initialize(hwnd, &br, &fs))) return false;
        ev = new Events(this); eb->Advise(ev, &cookie);
        if (SUCCEEDED(CoCreateInstance(CLSID_NamespaceTreeControl, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&tree)))) {
            RECT pr = Dev(PaneRect());
            if (SUCCEEDED(tree->Initialize(hwnd, &pr, NSTCS_HASLINES | NSTCS_SINGLECLICKEXPAND | NSTCS_SHOWSELECTIONALWAYS | NSTCS_NOINFOTIP))) {
                IShellItem* desk = nullptr;
                if (SUCCEEDED(SHGetKnownFolderItem(FOLDERID_Desktop, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(&desk)))) { tree->AppendRoot(desk, SHCONTF_FOLDERS, NSTCRS_EXPANDED, nullptr); desk->Release(); }
                tev = new TreeEvents(this); tree->TreeAdvise(tev, &treeCookie);
                ShowTree(IniGet(Paths::ConfigIni(), L"Esplora", L"Cartelle", L"0") == L"1");
            } else { tree->Release(); tree = nullptr; }
        }
        Place();
        Show(SW_SHOW);
        if (!Navigate(target)) Navigate(L"::{20D04FE0-3AEA-1069-A2D8-08002B30309D}");     // Risorse del computer
        SetTimer(hwnd, 1, 700, nullptr);
        return true;
    }
    void ShowTree(bool on, bool remember = false) {
        showTree = on;
        if (remember) IniSet(Paths::ConfigIni(), L"Esplora", L"Cartelle", on ? L"1" : L"0");
        if (tree) { IOleWindow* ow = nullptr; if (SUCCEEDED(tree->QueryInterface(IID_PPV_ARGS(&ow)))) { HWND t = nullptr; ow->GetWindow(&t); if (t) { ShowWindow(t, on ? SW_SHOW : SW_HIDE); EnumChildWindows(t, Classic, ListFont()); } ow->Release(); } }
        Layout(); Invalidate();
    }
    void Place() {
        if (eb) { RECT br = Dev(BrowserRect()); eb->SetRect(nullptr, br); }
        if (tree) { IOleWindow* ow = nullptr; if (SUCCEEDED(tree->QueryInterface(IID_PPV_ARGS(&ow)))) { HWND t = nullptr; ow->GetWindow(&t); RECT pr = Dev(PaneRect()); if (t) SetWindowPos(t, nullptr, pr.left, pr.top, pr.right - pr.left, pr.bottom - pr.top, SWP_NOZORDER | SWP_NOACTIVATE); ow->Release(); } }
        if (addr) {
            int ay = MENU_H + TOOL_H;
            RECT r = Dev(RECT{ 90, ay + 6, cw - 62, ay + ADDR_H - 6 });
            SetWindowPos(addr, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
            SendMessageW(addr, WM_SETFONT, (WPARAM)Luna::Font((int)std::lround(11 * s)), TRUE);
        }
    }
    void OnResized() override { Layout(); Place(); }
    void OnDpiChanged() override { Place(); EnumChildWindows(hwnd, Classic, ListFont()); }

    // ------------------------------------------------------------------ navigazione
    bool Navigate(const std::wstring& target) {
        if (!eb) return false;
        std::wstring t = Trim(target);
        if (t.size() >= 2 && t.front() == L'"' && t.back() == L'"') t = t.substr(1, t.size() - 2);
        if (t.empty()) t = L"::{20D04FE0-3AEA-1069-A2D8-08002B30309D}";
        PIDLIST_ABSOLUTE p = nullptr;
        if (FAILED(SHParseDisplayName(ExpandEnv(t).c_str(), nullptr, &p, 0, nullptr)) || !p) return false;
        HRESULT hr = eb->BrowseToIDList(p, SBSP_ABSOLUTE);
        CoTaskMemFree(p);
        return SUCCEEDED(hr);
    }
    void NavigatePidl(PCIDLIST_ABSOLUTE p) { if (eb && p) eb->BrowseToIDList(p, SBSP_ABSOLUTE); }
    void Known(REFKNOWNFOLDERID id) { PIDLIST_ABSOLUTE p = nullptr; if (SUCCEEDED(SHGetKnownFolderIDList(id, 0, nullptr, &p))) { NavigatePidl(p); CoTaskMemFree(p); } }
    void OnNavigated(PCIDLIST_ABSOLUTE pidl) {
        ResetThumbs();
        if (cur) CoTaskMemFree(cur);
        cur = ILCloneFull(pidl);
        PWSTR name = nullptr, edit = nullptr;
        SHGetNameFromIDList(pidl, SIGDN_NORMALDISPLAY, &name);
        if (FAILED(SHGetNameFromIDList(pidl, SIGDN_DESKTOPABSOLUTEEDITING, &edit))) edit = nullptr;
        folderName = name ? name : L"";
        title = folderName.empty() ? T(S_EX_TITLE) : folderName;
        SetWindowTextW(hwnd, title.c_str());
        if (addr) SetWindowTextW(addr, edit ? edit : folderName.c_str());
        CoTaskMemFree(name); CoTaskMemFree(edit);
        SetFolderIcon(pidl);
        Grid();
        Rewatch(pidl);
        navCount++;
        // l'elenco classico appena creato: selezione XP (ricontrollo rapido per qualche istante)
        EnumChildWindows(hwnd, Classic, ListFont());
        classicTicks = 20; SetTimer(hwnd, 2, 25, nullptr);
        // l'albero segue la cartella aperta
        if (tree && showTree && !navFromTree) { IShellItem* it = nullptr; if (SUCCEEDED(SHCreateItemFromIDList(pidl, IID_PPV_ARGS(&it)))) { tree->SetItemState(it, NSTCIS_SELECTED, NSTCIS_SELECTED); tree->EnsureItemVisible(it); it->Release(); } }
        navFromTree = false;
        UpdateStatus();
        Invalidate();
    }
    void Unwatch() { for (HANDLE h : watch) FindCloseChangeNotification(h); watch.clear(); watchPath.clear(); watchNames.clear(); }
    void WatchPath(const std::wstring& p) {
        // solo dischi interni: chiavette e cartelle di rete restano libere da scollegare
        if (p.size() < 3 || p[1] != L':' || GetDriveTypeW(p.substr(0, 3).c_str()) != DRIVE_FIXED || watch.size() >= 8) return;
        for (int k = 0; k < 2; k++) {
            HANDLE h = FindFirstChangeNotificationW(p.c_str(), FALSE, k == 0 ? (FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME)
                                                                            : (FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_ATTRIBUTES));
            if (h != INVALID_HANDLE_VALUE) { watch.push_back(h); watchPath.push_back(p); watchNames.push_back(k == 0); }
        }
    }
    void Rewatch(PCIDLIST_ABSOLUTE pidl) {
        Unwatch(); KillTimer(hwnd, 3); KillTimer(hwnd, 4); contentSince = 0;
        PWSTR path = nullptr;
        if (SUCCEEDED(SHGetNameFromIDList(pidl, SIGDN_FILESYSPATH, &path)) && path) WatchPath(path);
        CoTaskMemFree(path);
        if (ILIsEmpty(pidl)) {          // Desktop: mostra anche i file del Desktop pubblico
            PWSTR pub = nullptr;
            if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_PublicDesktop, 0, nullptr, &pub)) && pub) WatchPath(pub);
            CoTaskMemFree(pub);
        }
    }
    void OnWatch(size_t i) {
        if (i >= watch.size()) return;
        FindNextChangeNotification(watch[i]);
        ULONGLONG now = GetTickCount64();
        if (watchNames[i]) { SetTimer(hwnd, 3, 400, nullptr); return; }              // file nuovi, eliminati o rinominati: subito
        if (now - notifiedAt < 1500) return;                                          // effetto dell'aggiornamento appena chiesto
        if (!contentSince) contentSince = now;
        if (now - contentSince < 8000) SetTimer(hwnd, 4, 2000, nullptr);              // contenuto: a scrittura finita (download: ogni 8 s circa)
    }
    void NotifyChanged() {
        KillTimer(hwnd, 3); KillTimer(hwnd, 4); contentSince = 0; notifiedAt = GetTickCount64();
        for (size_t i = 0; i < watchPath.size(); i++)
            if (i == 0 || watchPath[i] != watchPath[i - 1]) SHChangeNotify(SHCNE_UPDATEDIR, SHCNF_PATHW | SHCNF_FLUSHNOWAIT, watchPath[i].c_str(), nullptr);
    }
    // come in XP: sulla barra e in Alt+Tab l'icona della cartella mostrata (aperta), non quella del programma
    void SetFolderIcon(PCIDLIST_ABSOLUTE pidl) {
        SHFILEINFOW a{}, b{};
        UINT f = SHGFI_PIDL | SHGFI_ICON | SHGFI_OPENICON;
        if (SHGetFileInfoW((LPCWSTR)pidl, 0, &a, sizeof a, f | SHGFI_SMALLICON) && a.hIcon) {
            SendMessageW(hwnd, WM_SETICON, ICON_SMALL, (LPARAM)a.hIcon);
            if (icoSmall) DestroyIcon(icoSmall);
            icoSmall = a.hIcon;
            capIcon = icoSmall;
        }
        if (SHGetFileInfoW((LPCWSTR)pidl, 0, &b, sizeof b, f | SHGFI_LARGEICON) && b.hIcon) {
            SendMessageW(hwnd, WM_SETICON, ICON_BIG, (LPARAM)b.hIcon);
            if (icoBig) DestroyIcon(icoBig);
            icoBig = b.hIcon;
        }
    }
    // griglia ordinata e nomi sempre visibili (la Galleria di Windows 11 li nasconde: in XP i nomi c'erano sempre)
    void Grid() { IFolderView2* fv = View(); if (fv) { fv->SetCurrentFolderFlags(FWF_AUTOARRANGE | FWF_SNAPTOGRID | FWF_HIDEFILENAMES, FWF_AUTOARRANGE | FWF_SNAPTOGRID); fv->Release(); } }
    // apertura "dentro": cartelle, cartelle compresse aperte con Windows e collegamenti a cartelle
    HRESULT OpenInPlace(IShellView* sv) {
        IFolderView2* fv = nullptr; HRESULT res = S_FALSE;
        if (!sv || FAILED(sv->QueryInterface(IID_PPV_ARGS(&fv)))) return S_FALSE;
        IShellItemArray* sel = nullptr; DWORD n = 0;
        if (SUCCEEDED(fv->GetSelection(FALSE, &sel)) && sel && SUCCEEDED(sel->GetCount(&n)) && n == 1) {
            IShellItem* it = nullptr;
            if (SUCCEEDED(sel->GetItemAt(0, &it))) {
                SFGAOF a = 0; it->GetAttributes(SFGAO_FOLDER | SFGAO_STREAM | SFGAO_LINK, &a);
                IShellItem* target = nullptr;
                if (a & SFGAO_LINK) { if (SUCCEEDED(it->BindToHandler(nullptr, BHID_LinkTargetItem, IID_PPV_ARGS(&target))) && target) { SFGAOF ta = 0; target->GetAttributes(SFGAO_FOLDER | SFGAO_STREAM, &ta); if (!(ta & SFGAO_FOLDER) || (ta & SFGAO_STREAM)) { target->Release(); target = nullptr; } } }
                else if (a & SFGAO_FOLDER) {
                    bool inPlace = true;
                    if (a & SFGAO_STREAM) {           // file .zip ecc.: dentro solo se si aprono con Windows
                        PWSTR nm = nullptr; it->GetDisplayName(SIGDN_PARENTRELATIVEPARSING, &nm);
                        std::wstring ext = nm ? Lower(std::wstring(nm)) : L""; CoTaskMemFree(nm);
                        size_t dot = ext.find_last_of(L'.'); ext = dot == std::wstring::npos ? L"" : ext.substr(dot);
                        std::wstring uc; RegGetString(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\FileExts\\" + ext + L"\\UserChoice", L"ProgId", uc);
                        inPlace = uc.empty() || !_wcsicmp(uc.c_str(), L"CompressedFolder");
                    }
                    if (inPlace) { target = it; target->AddRef(); }
                }
                if (target) {
                    PIDLIST_ABSOLUTE p = nullptr;
                    if (SUCCEEDED(SHGetIDListFromObject(target, &p))) { eb->BrowseToIDList(p, SBSP_ABSOLUTE); CoTaskMemFree(p); res = S_OK; }
                    target->Release();
                }
                it->Release();
            }
        }
        if (sel) sel->Release();
        fv->Release();
        return res;
    }
    IFolderView2* View() { IFolderView2* fv = nullptr; if (eb) eb->GetCurrentView(IID_PPV_ARGS(&fv)); return fv; }
    void UpdateStatus() {
        IFolderView2* fv = View(); int n = 0, sel = 0;
        if (fv) { fv->ItemCount(SVGIO_ALLVIEW, &n); fv->ItemCount(SVGIO_SELECTION, &sel); fv->Release(); }
        std::wstring st = sel > 0 ? Fmt(T(S_EX_SELECTED), sel) : Fmt(T(S_EX_OBJECTS), n);
        if (Ctl* c = Get(ID_STATUS)) if (c->text != st) { c->text = st; Invalidate(); }
        std::wstring d = folderName + L"\n" + Fmt(T(S_EX_OBJECTS), n);
        if (d != details) { details = d; Invalidate(); }
    }
    void SetMode(FOLDERVIEWMODE m) { IFolderView2* fv = View(); if (fv) { fv->SetCurrentViewMode(m); fv->Release(); } Grid(); EnumChildWindows(hwnd, Classic, ListFont()); classicTicks = 20; SetTimer(hwnd, 2, 25, nullptr); }
    void InvokeOnSelection(const char* verb) {
        IFolderView2* fv = View(); if (!fv) return;
        IShellItemArray* sel = nullptr;
        if (SUCCEEDED(fv->GetSelection(FALSE, &sel)) && sel) {
            IContextMenu* cm = nullptr;
            if (SUCCEEDED(sel->BindToHandler(nullptr, BHID_SFUIObject, IID_PPV_ARGS(&cm)))) {
                HMENU m = CreatePopupMenu();
                if (SUCCEEDED(cm->QueryContextMenu(m, 0, 1, 0x7FFF, CMF_NORMAL))) {
                    CMINVOKECOMMANDINFO ci{ sizeof ci }; ci.hwnd = hwnd; ci.lpVerb = verb; ci.nShow = SW_SHOWNORMAL;
                    cm->InvokeCommand(&ci);
                }
                DestroyMenu(m); cm->Release();
            }
            sel->Release();
        }
        fv->Release();
    }
    // Incolla nella cartella aperta: e' il comando "Incolla" del tasto destro sullo sfondo, come Esplora risorse
    void PasteHere() {
        IShellView* sv = nullptr; if (!eb || FAILED(eb->GetCurrentView(IID_PPV_ARGS(&sv)))) return;
        IContextMenu* cm = nullptr;
        if (SUCCEEDED(sv->GetItemObject(SVGIO_BACKGROUND, IID_PPV_ARGS(&cm)))) {
            HMENU m = CreatePopupMenu();
            if (SUCCEEDED(cm->QueryContextMenu(m, 0, 1, 0x7FFF, CMF_NORMAL))) {
                CMINVOKECOMMANDINFOEX ci{ sizeof ci }; ci.fMask = CMIC_MASK_UNICODE; ci.hwnd = hwnd; ci.lpVerb = "paste"; ci.lpVerbW = L"paste"; ci.nShow = SW_SHOWNORMAL;
                cm->InvokeCommand(reinterpret_cast<CMINVOKECOMMANDINFO*>(&ci));
            }
            DestroyMenu(m); cm->Release();
        }
        sv->Release();
    }
    HWND ViewWnd() { HWND v = nullptr; IShellView* sv = nullptr; if (eb && SUCCEEDED(eb->GetCurrentView(IID_PPV_ARGS(&sv)))) { sv->GetWindow(&v); sv->Release(); } return v; }
    void SelectAll() { HWND v = ViewWnd(); HWND lv = v ? FindWindowExW(v, nullptr, L"SysListView32", nullptr) : nullptr; if (lv) { LVITEMW it{}; it.stateMask = it.state = LVIS_SELECTED; SendMessageW(lv, LVM_SETITEMSTATE, (WPARAM)-1, (LPARAM)&it); SetFocus(lv); } }
    // la tastiera va all'elenco dei file quando si torna sulla finestra (dalla barra, dal titolo, da Alt+Tab), come in XP
    void FocusView() { HWND f = GetFocus(); if (f && f != hwnd) return; HWND v = ViewWnd(); if (v && IsWindowVisible(v)) SetFocus(v); }
    void SendKeysToView(std::initializer_list<WORD> keys) {
        IShellView* sv = nullptr; if (eb && SUCCEEDED(eb->GetCurrentView(IID_PPV_ARGS(&sv)))) { HWND v = nullptr; sv->GetWindow(&v); if (v) SetFocus(v); sv->Release(); }
        std::vector<INPUT> in;
        for (WORD k : keys) { INPUT i{}; i.type = INPUT_KEYBOARD; i.ki.wVk = k; in.push_back(i); }
        for (auto it = keys.end(); it != keys.begin();) { --it; INPUT i{}; i.type = INPUT_KEYBOARD; i.ki.wVk = *it; i.ki.dwFlags = KEYEVENTF_KEYUP; in.push_back(i); }
        SendInput((UINT)in.size(), in.data(), sizeof(INPUT));
    }
    void NewFolder() {
        PWSTR path = nullptr;
        if (!cur || FAILED(SHGetNameFromIDList(cur, SIGDN_FILESYSPATH, &path))) return;
        std::wstring base = std::wstring(path) + L"\\" + T(S_EX_NEWFOLDERNAME), p = base;
        CoTaskMemFree(path);
        for (int i = 2; DirExists(p) || FileExists(p); i++) p = base + Fmt(L" (%d)", i);
        if (CreateDirectoryW(p.c_str(), nullptr)) {
            SHChangeNotify(SHCNE_MKDIR, SHCNF_PATH, p.c_str(), nullptr);
            IFolderView2* fv = View();
            if (fv) {
                PIDLIST_ABSOLUTE np = nullptr;
                if (SUCCEEDED(SHParseDisplayName(p.c_str(), nullptr, &np, 0, nullptr))) {
                    Sleep(150);
                    IShellView* sv = nullptr;
                    if (SUCCEEDED(fv->QueryInterface(IID_PPV_ARGS(&sv)))) { sv->SelectItem(ILFindLastID(np), SVSI_EDIT | SVSI_SELECT | SVSI_DESELECTOTHERS | SVSI_ENSUREVISIBLE | SVSI_FOCUSED); sv->Release(); }
                    CoTaskMemFree(np);
                }
                fv->Release();
            }
        }
    }
    void Command(int c) {
        switch (c) {
        case CMD_NEWFOLDER: NewFolder(); break;
        case CMD_CLOSE: Close(); break;
        case CMD_CUT: InvokeOnSelection("cut"); break;
        case CMD_COPY: InvokeOnSelection("copy"); break;
        case CMD_PASTE: PasteHere(); break;
        case CMD_SELALL: SelectAll(); break;
        case CMD_THUMBS: SetMode(FVM_THUMBNAIL); break;
        case CMD_TILES: SetMode(FVM_TILE); break;
        case CMD_ICONS: SetMode(FVM_ICON); break;
        case CMD_LIST: SetMode(FVM_LIST); break;
        case CMD_DETAILS: SetMode(FVM_DETAILS); break;
        case CMD_REFRESH: ResetThumbs(); if (cur) NavigatePidl(cur); break;
        case CMD_FOLDEROPTS: ShellExecuteW(hwnd, L"open", L"rundll32.exe", L"shell32.dll,Options_RunDLL 0", nullptr, SW_SHOWNORMAL); break;
        case CMD_ABOUT: XpMessageBox(hwnd, T(S_EX_TITLE), std::wstring(T(S_APP_TITLE)) + L"\n\n" + T(S_MADEBY), 1, 0); break;
        }
    }
    void MenuFor(int id, RECT r) {
        HMENU m = CreatePopupMenu();
        switch (id) {
        case ID_M_FILE: AppendMenuW(m, MF_STRING, CMD_NEWFOLDER, T(S_EX_NEWFOLDER)); AppendMenuW(m, MF_SEPARATOR, 0, nullptr); AppendMenuW(m, MF_STRING, CMD_CLOSE, T(S_EX_CLOSE)); break;
        case ID_M_EDIT: AppendMenuW(m, MF_STRING, CMD_CUT, T(S_EX_CUT)); AppendMenuW(m, MF_STRING, CMD_COPY, T(S_EX_COPY)); AppendMenuW(m, MF_STRING, CMD_PASTE, T(S_EX_PASTE));
                        AppendMenuW(m, MF_SEPARATOR, 0, nullptr); AppendMenuW(m, MF_STRING, CMD_SELALL, T(S_EX_SELALL)); break;
        case ID_M_VIEW: case ID_VIEWS:
            AppendMenuW(m, MF_STRING, CMD_THUMBS, T(S_EX_THUMBS)); AppendMenuW(m, MF_STRING, CMD_TILES, T(S_EX_TILES)); AppendMenuW(m, MF_STRING, CMD_ICONS, T(S_EX_ICONS));
            AppendMenuW(m, MF_STRING, CMD_LIST, T(S_EX_LIST)); AppendMenuW(m, MF_STRING, CMD_DETAILS, T(S_EX_DETAILS));
            if (id == ID_M_VIEW) { AppendMenuW(m, MF_SEPARATOR, 0, nullptr); AppendMenuW(m, MF_STRING, CMD_REFRESH, T(S_EX_REFRESH)); }
            break;
        case ID_M_TOOLS: AppendMenuW(m, MF_STRING, CMD_FOLDEROPTS, T(S_EX_FOLDEROPTS)); break;
        case ID_M_HELP: AppendMenuW(m, MF_STRING, CMD_ABOUT, T(S_EX_ABOUT)); break;
        }
        RECT d = Dev(r); POINT p{ d.left, d.bottom }; ClientToScreen(hwnd, &p);
        int c = TrackPopupMenu(m, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN, p.x, p.y, 0, hwnd, nullptr);
        DestroyMenu(m);
        down = -1; Invalidate();
        if (c) Command(c);
    }
    void ToolClick(int id) {
        switch (id) {
        case ID_BACK: if (eb) eb->BrowseToIDList(nullptr, SBSP_NAVIGATEBACK); break;
        case ID_FWD: if (eb) eb->BrowseToIDList(nullptr, SBSP_NAVIGATEFORWARD); break;
        case ID_UP: if (eb) eb->BrowseToIDList(nullptr, SBSP_PARENT); break;
        case ID_SEARCH: XpSearch::Open(); break;
        case ID_FOLDERS: ShowTree(!showTree, true); Place(); break;
        case ID_GO: GoAddress(); break;
        default: if ((id >= ID_M_FILE && id <= ID_M_HELP) || id == ID_VIEWS) { for (auto& t : tbs) if (t.id == id) { down = id; Invalidate(); UpdateWindow(hwnd); MenuFor(id, t.r); } } break;
        }
    }
    void GoAddress() {
        wchar_t buf[2048] = L""; GetWindowTextW(addr, buf, 2048);
        if (!Navigate(buf)) XpMessageBox(hwnd, T(S_EX_TITLE), Fmt(T(S_EX_NOTFOUND), buf), 3, 0);
    }
    static LRESULT CALLBACK AddrProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR ref) {
        if (m == WM_KEYDOWN && w == VK_RETURN) { ((Win*)ref)->GoAddress(); return 0; }
        if (m == WM_CHAR && w == VK_RETURN) return 0;
        return DefSubclassProc(h, m, w, l);
    }

    // ------------------------------------------------------------------ disegno
    void GreenArrow(Graphics& g, float cx, float cy, float r, bool left, bool enabled) {
        GraphicsPath c; c.AddEllipse(cx - r, cy - r, 2 * r, 2 * r);
        LinearGradientBrush b(PointF(cx, cy - r), PointF(cx, cy + r), enabled ? Color(255, 0x8C, 0xD9, 0x6A) : Color(255, 0xD8, 0xD8, 0xD0), enabled ? Color(255, 0x21, 0x8A, 0x12) : Color(255, 0xA8, 0xA8, 0xA0));
        g.FillPath(&b, &c);
        Pen bp(enabled ? Color(255, 0x1D, 0x6B, 0x10) : Color(255, 0x98, 0x98, 0x90), std::max(1.f, s * 0.9f)); g.DrawPath(&bp, &c);
        SolidBrush wb(Color(255, 255, 255, 255)); float k = r * 0.5f, d = left ? -1.f : 1.f;
        PointF a[] = { PointF(cx + d * k, cy), PointF(cx - d * k * 0.15f, cy - k), PointF(cx - d * k * 0.15f, cy - k * 0.42f), PointF(cx - d * k, cy - k * 0.42f),
                       PointF(cx - d * k, cy + k * 0.42f), PointF(cx - d * k * 0.15f, cy + k * 0.42f), PointF(cx - d * k * 0.15f, cy + k) };
        g.FillPolygon(&wb, a, 7);
    }
    void PaintClient(Graphics& g, float s) override {
        RECT all = Dev(RECT{ 0, 0, cw, ch });
        SolidBrush face(Color(255, 0xEC, 0xE9, 0xD8)); g.FillRectangle(&face, (REAL)all.left, (REAL)all.top, (REAL)(all.right - all.left), (REAL)(all.bottom - all.top));
        HFONT f = Luna::Font((int)std::lround(11 * s));
        // menu
        RECT mb = Dev(RECT{ 0, 0, cw, MENU_H });
        Pen ln(Color(255, 0xD8, 0xD2, 0xBD), 1); g.DrawLine(&ln, (REAL)mb.left, (REAL)mb.bottom - 1, (REAL)mb.right, (REAL)mb.bottom - 1);
        // barra degli strumenti (sfumatura chiara XP)
        RECT tb = Dev(RECT{ 0, MENU_H, cw, MENU_H + TOOL_H });
        Color tc[] = { Color(255, 0xFA, 0xF9, 0xF5), Color(255, 0xEB, 0xE8, 0xD9) }; float tp[] = { 0, 1 };
        Luna::Gradient(g, RectF((REAL)tb.left, (REAL)tb.top, (REAL)(tb.right - tb.left), (REAL)(tb.bottom - tb.top)), tc, tp, 2);
        g.DrawLine(&ln, (REAL)tb.left, (REAL)tb.bottom - 1, (REAL)tb.right, (REAL)tb.bottom - 1);
        for (auto& t : tbs) {
            RECT r = Dev(t.r);
            bool isMenu = t.id >= ID_M_FILE && t.id <= ID_M_HELP;
            bool on = hot == t.id || down == t.id;
            if (on) {
                if (isMenu) { SolidBrush hb(Color(255, 0x31, 0x6A, 0xC5)); g.FillRectangle(&hb, (REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top)); }
                else {
                    std::unique_ptr<GraphicsPath> p(Luna::RoundRect((REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top), 3 * s));
                    SolidBrush hb(down == t.id ? Color(255, 0xE3, 0xE0, 0xD0) : Color(255, 0xFF, 0xFF, 0xFF)); g.FillPath(&hb, p.get());
                    Pen hp(Color(255, 0xC5, 0xC2, 0xB2), 1); g.DrawPath(&hp, p.get());
                }
            }
            float cy = (r.top + r.bottom) / 2.0f;
            int is = (int)std::lround(24 * s);
            auto label = [&](float x, Str txt) { RECT tr{ (LONG)x, r.top, r.right, r.bottom }; Luna::Text(g, T(txt), tr, RGB(0, 0, 0), f, DT_LEFT | DT_VCENTER | DT_SINGLELINE); };
            switch (t.id) {
            case ID_BACK: GreenArrow(g, r.left + 18 * s, cy, 12 * s, true, navCount > 1); label(r.left + 36 * s, S_EX_BACK); break;
            case ID_FWD: GreenArrow(g, r.left + 18 * s, cy, 12 * s, false, true); break;
            case ID_UP: {
                Luna::DrawImg(g, Luna::Img(L"cartella_chiusa", is), r.left + 8 * s, cy - is / 2.0f, (REAL)is, (REAL)is);
                SolidBrush gb(Color(255, 0x21, 0x8A, 0x12)); float ax = r.left + 26 * s, ay = cy - 2 * s;
                PointF a[] = { PointF(ax, ay - 7 * s), PointF(ax + 6 * s, ay), PointF(ax + 2.5f * s, ay), PointF(ax + 2.5f * s, ay + 6 * s), PointF(ax - 2.5f * s, ay + 6 * s), PointF(ax - 2.5f * s, ay), PointF(ax - 6 * s, ay) };
                g.FillPolygon(&gb, a, 7); break; }
            case ID_SEARCH: Luna::DrawImg(g, Luna::Img(L"sm_cerca", is), r.left + 6 * s, cy - is / 2.0f, (REAL)is, (REAL)is); label(r.left + 34 * s, S_EX_SEARCH); break;
            case ID_FOLDERS: Luna::DrawImg(g, Luna::Img(L"cartelle", is), r.left + 6 * s, cy - is / 2.0f, (REAL)is, (REAL)is); label(r.left + 34 * s, S_EX_FOLDERS); break;
            case ID_VIEWS: {
                SolidBrush vb(Color(255, 0x2C, 0x6E, 0xD8)); float x0 = r.left + 8 * s, y0 = cy - 9 * s, q = 7.5f * s;
                for (int i = 0; i < 4; i++) g.FillRectangle(&vb, x0 + (i % 2) * (q + 2 * s), y0 + (i / 2) * (q + 2 * s), q, q);
                SolidBrush ab(Color(255, 0, 0, 0)); PointF tri[] = { PointF(r.right - 13 * s, cy - 1.5f * s), PointF(r.right - 5 * s, cy - 1.5f * s), PointF(r.right - 9 * s, cy + 2.5f * s) }; g.FillPolygon(&ab, tri, 3);
                break; }
            case ID_GO: GreenArrow(g, r.left + 12 * s, cy, 9 * s, false, true); label(r.left + 25 * s, S_EX_GO); break;
            default: if (isMenu) { RECT tr = r; Luna::Text(g, T((Str)(S_EX_FILE + (t.id - ID_M_FILE))), tr, on ? RGB(255, 255, 255) : RGB(0, 0, 0), f, DT_CENTER | DT_VCENTER | DT_SINGLELINE); } break;
            }
        }
        // separatori della barra
        Pen sp(Color(255, 0xC5, 0xC2, 0xB2), 1);
        for (int x : { 184, 360 }) { RECT r = Dev(RECT{ x, MENU_H + 6, x + 1, MENU_H + TOOL_H - 6 }); g.DrawLine(&sp, (REAL)r.left, (REAL)r.top, (REAL)r.left, (REAL)r.bottom); }
        // barra Indirizzo
        int ay = MENU_H + TOOL_H;
        RECT al = Dev(RECT{ 8, ay, 86, ay + ADDR_H });
        Luna::Text(g, T(S_EX_ADDRESS), al, RGB(0x50, 0x50, 0x50), f, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        RECT ab = Dev(RECT{ 62, ay + 3, cw - 58, ay + ADDR_H - 3 });
        SolidBrush wb(Color(255, 255, 255, 255)); g.FillRectangle(&wb, (REAL)ab.left, (REAL)ab.top, (REAL)(ab.right - ab.left), (REAL)(ab.bottom - ab.top));
        Pen abp(Color(255, 0x7F, 0x9D, 0xB9), 1); g.DrawRectangle(&abp, (REAL)ab.left, (REAL)ab.top, (REAL)(ab.right - ab.left - 1), (REAL)(ab.bottom - ab.top - 1));
        int fi = (int)std::lround(16 * s);
        if (icoSmall) {                 // icona vera della cartella mostrata (Galleria, Risorse del computer, ...), come in XP
            HDC dc = g.GetHDC(); DrawIconEx(dc, ab.left + (int)std::lround(5 * s), (ab.top + ab.bottom - fi) / 2, icoSmall, fi, fi, 0, nullptr, DI_NORMAL); g.ReleaseHDC(dc);
        } else Luna::DrawImg(g, Luna::Img(L"cartella_aperta", fi), ab.left + 5 * s, (ab.top + ab.bottom - fi) / 2.0f, (REAL)fi, (REAL)fi);
        RECT abl = Dev(RECT{ 0, ay + ADDR_H - 1, cw, ay + ADDR_H }); g.DrawLine(&ln, (REAL)abl.left, (REAL)abl.top, (REAL)abl.right, (REAL)abl.top);
        // riquadro attivita' (blu XP) o albero
        if (!showTree) {
            RECT pane = Dev(PaneRect());
            Color pc[] = { Color(255, 0x7B, 0xA2, 0xE7), Color(255, 0x63, 0x75, 0xD6) };
            Luna::Gradient(g, RectF((REAL)pane.left, (REAL)pane.top, (REAL)(pane.right - pane.left), (REAL)(pane.bottom - pane.top)), pc, tp, 2);
            int py = PaneRect().top + 12;
            Group(g, py, 128, T(S_EX_TASKS));
            Group(g, py + 152, 128, T(S_EX_OTHER));
            int dy = py + 304; int dh = std::max(40, std::min(90, ch - STATUS_H - dy - 30));
            if (dy + 40 < ch - STATUS_H) {
                Group(g, dy, dh, T(S_EX_DETAILS));
                RECT dr = Dev(RECT{ 18, dy + 32, PANE_W - 18, dy + 25 + dh });
                Luna::Text(g, details, dr, RGB(0, 0, 0), f, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS | DT_NOPREFIX);
            }
        }
        // barra di stato
        RECT sb = Dev(RECT{ 0, ch - STATUS_H, cw, ch });
        SolidBrush sbb(Color(255, 0xEC, 0xE9, 0xD8)); g.FillRectangle(&sbb, (REAL)sb.left, (REAL)sb.top, (REAL)(sb.right - sb.left), (REAL)(sb.bottom - sb.top));
        Pen sl(Color(255, 0xC5, 0xC2, 0xB2), 1); g.DrawLine(&sl, (REAL)sb.left, (REAL)sb.top, (REAL)sb.right, (REAL)sb.top);
    }
    void Group(Graphics& g, int y, int h, const wchar_t* title) {
        RECT r = Dev(RECT{ 10, y, PANE_W - 10, y + 25 });
        float x = (float)r.left, yy = (float)r.top, w = (float)(r.right - r.left), hh = (float)(r.bottom - r.top);
        std::unique_ptr<GraphicsPath> hp(Luna::RoundRect(x, yy, w, hh, 5 * s, true, false));
        LinearGradientBrush hb(PointF(x, 0), PointF(x + w, 0), Color(255, 255, 255, 255), Color(255, 0xC6, 0xD3, 0xF7)); g.FillPath(&hb, hp.get());
        RECT tr{ (LONG)(x + 10 * s), (LONG)yy, (LONG)(x + w - 8 * s), (LONG)(yy + hh) };
        Luna::Text(g, title, tr, RGB(0x21, 0x5D, 0xC6), Luna::Font((int)std::lround(11 * s), FW_BOLD), DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        SolidBrush body(Color(255, 0xD6, 0xDF, 0xF7)); g.FillRectangle(&body, RectF(x, yy + hh, w, h * s - hh));
    }
    int HitTb(POINT p) { for (auto& t : tbs) { RECT r = Dev(t.r); if (PtInRect(&r, p)) return t.id; } return -1; }
    LRESULT OnMessage(UINT m, WPARAM w, LPARAM l, bool& handled) override {
        switch (m) {
        case WM_MOUSEMOVE: { POINT p{ GET_X_LPARAM(l), GET_Y_LPARAM(l) }; int h = HitTb(p); if (h != hot) { hot = h; Invalidate(); } break; }
        case WM_MOUSELEAVE: if (hot != -1) { hot = -1; Invalidate(); } break;
        case WM_LBUTTONDOWN: { POINT p{ GET_X_LPARAM(l), GET_Y_LPARAM(l) }; int h = HitTb(p); if (h >= 0) { down = h; Invalidate(); if ((h >= ID_M_FILE && h <= ID_M_HELP) || h == ID_VIEWS) { ToolClick(h); } handled = true; return 0; } break; }
        case WM_LBUTTONUP: { POINT p{ GET_X_LPARAM(l), GET_Y_LPARAM(l) }; int h = HitTb(p); if (down >= 0 && h == down && !((h >= ID_M_FILE && h <= ID_M_HELP) || h == ID_VIEWS)) { down = -1; Invalidate(); ToolClick(h); handled = true; return 0; } if (down >= 0) { down = -1; Invalidate(); } break; }
        case WM_XBUTTONUP: if (eb) eb->BrowseToIDList(nullptr, GET_XBUTTON_WPARAM(w) == XBUTTON1 ? SBSP_NAVIGATEBACK : SBSP_NAVIGATEFORWARD); handled = true; return TRUE;
        case WM_TIMER:
            if (w == 1) { UpdateStatus(); EnumChildWindows(hwnd, Classic, ListFont()); if (++updTicks >= 14) { updTicks = 0; CheckUpdated(); } handled = true; return 0; }
            if (w == 2) { EnumChildWindows(hwnd, Classic, ListFont()); if (--classicTicks <= 0) KillTimer(hwnd, 2); handled = true; return 0; }
            if (w == 3 || w == 4) { NotifyChanged(); handled = true; return 0; }
            break;
        case WM_ACTIVATE: if (LOWORD(w) != WA_INACTIVE) PostMessageW(hwnd, WM_APP + 7, 0, 0); break;
        case WM_SETFOCUS: PostMessageW(hwnd, WM_APP + 7, 0, 0); break;
        case WM_APP + 7: if (GetActiveWindow() == hwnd) FocusView(); handled = true; return 0;
        case WM_COMMAND: if (!l && LOWORD(w) >= CMD_NEWFOLDER && LOWORD(w) <= CMD_ABOUT) { Command(LOWORD(w)); handled = true; return 0; } break;
        case WM_CTLCOLOREDIT: SetBkColor((HDC)w, RGB(255, 255, 255)); handled = true; return (LRESULT)GetStockObject(WHITE_BRUSH);
        case WM_KEYDOWN:
            if (w == VK_BACK && eb) { eb->BrowseToIDList(nullptr, SBSP_PARENT); handled = true; return 0; }
            if (w == VK_ESCAPE) { handled = true; return 0; }                 // Esc non chiude la finestra (come Esplora risorse)
            break;
        }
        return 0;
    }
    void OnClick(Ctl* c) override {
        switch (c->id) {
        case ID_L_NEWFOLDER: NewFolder(); break;
        case ID_L_RENAME: SendKeysToView({ VK_F2 }); break;
        case ID_L_COPY: InvokeOnSelection("copy"); break;
        case ID_L_DELETE: InvokeOnSelection("delete"); break;
        case ID_L_DESKTOP: Known(FOLDERID_Desktop); break;
        case ID_L_DOCS: Known(FOLDERID_Documents); break;
        case ID_L_PC: Known(FOLDERID_ComputerFolder); break;
        case ID_L_NET: Known(FOLDERID_NetworkFolder); break;
        }
    }
    void OnDestroyed() override {
        KillTimer(hwnd, 1); KillTimer(hwnd, 3); KillTimer(hwnd, 4); Unwatch();
        if (tree) { tree->TreeUnadvise(treeCookie); tree->Release(); tree = nullptr; }
        if (tev) { tev->w = nullptr; tev->Release(); tev = nullptr; }
        if (eb) { IUnknown_SetSite(eb, nullptr); eb->Unadvise(cookie); eb->Destroy(); eb->Release(); eb = nullptr; }
        if (host) { host->w = nullptr; host->Release(); host = nullptr; }
        if (ev) { ev->w = nullptr; ev->Release(); ev = nullptr; }
        if (cur) { CoTaskMemFree(cur); cur = nullptr; }
        if (icoSmall) { DestroyIcon(icoSmall); icoSmall = nullptr; }
        if (icoBig) { DestroyIcon(icoBig); icoBig = nullptr; }
        g_viewOf = nullptr; self = nullptr; FreeFolderImages(); ResetThumbs();
        PostQuitMessage(0);
    }
    bool PreTranslate(MSG* msg) {
        // tasti dell'elenco (F2, Canc, Ctrl+C...) come in Esplora risorse
        if (!eb || msg->message < WM_KEYFIRST || msg->message > WM_KEYLAST || msg->hwnd == addr) return false;
        wchar_t fc[32] = L""; HWND f = GetFocus(); if (f) GetClassNameW(f, fc, 32);
        if (!_wcsicmp(fc, L"Edit")) return false;            // rinomina o casella di testo: Ctrl+C/Ctrl+V copiano il testo
        if (!f || f == hwnd) { FocusView(); f = GetFocus(); }
        HWND v = ViewWnd();
        bool inView = v && f && (f == v || IsChild(v, f));
        if ((msg->message == WM_KEYDOWN || msg->message == WM_SYSKEYDOWN) && (inView || f == hwnd) && GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_MENU) >= 0 && GetKeyState(VK_SHIFT) >= 0) {
            switch (msg->wParam) {                           // copia, taglia, incolla: direttamente, senza dipendere da dove sta il fuoco
            case 'C': InvokeOnSelection("copy"); return true;
            case 'X': InvokeOnSelection("cut"); return true;
            case 'V': PasteHere(); return true;
            case 'A': if (!inView) { SelectAll(); return true; } break;
            }
        }
        IShellView* sv = nullptr; bool done = false;
        if (SUCCEEDED(eb->GetCurrentView(IID_PPV_ARGS(&sv)))) { done = sv->TranslateAccelerator(msg) == S_OK; sv->Release(); }
        return done;
    }
};

IFACEMETHODIMP Events::OnNavigationComplete(PCIDLIST_ABSOLUTE pidl) { if (w) w->OnNavigated(pidl); return S_OK; }
IFACEMETHODIMP Host::OnDefaultCommand(IShellView* sv) { return w ? w->OpenInPlace(sv) : S_FALSE; }
IFACEMETHODIMP TreeEvents::OnSelectionChanged(IShellItemArray* sel) {
    if (!w || !w->showTree || !sel) return S_OK;
    IShellItem* it = nullptr;
    if (SUCCEEDED(sel->GetItemAt(0, &it))) {
        PIDLIST_ABSOLUTE p = nullptr;
        if (SUCCEEDED(SHGetIDListFromObject(it, &p))) { if (!w->cur || !ILIsEqual(p, w->cur)) { w->navFromTree = true; w->NavigatePidl(p); } CoTaskMemFree(p); }
        it->Release();
    }
    return S_OK;
}

// finestra in un processo a se' (come le finestre di Esplora risorse): ritorna alla chiusura
int Run(const std::wstring& target) {
    GfxInit();
    OleInitialize(nullptr);                                // trascinamento dei file
    Win* w = new Win();
    if (!w->Start(target)) {
        // qualsiasi problema: apre la cartella con Esplora risorse di Windows, mai lasciare senza finestra
        Log(L"Esplora risorse XP: apertura non riuscita, uso Esplora risorse di Windows (%s)", target.c_str());
        HANDLE h = RunAsync(ExpandEnv(L"%WINDIR%\\explorer.exe"), target.empty() ? std::wstring() : L"\"" + target + L"\"", false); if (h) CloseHandle(h);
        OleUninitialize(); return 1;
    }
    // messaggi della finestra + avvisi di modifica della cartella aperta
    MSG m; bool quit = false;
    while (!quit) {
        HANDLE hs[MAXIMUM_WAIT_OBJECTS - 1]; DWORD n = (DWORD)std::min<size_t>(w->watch.size(), MAXIMUM_WAIT_OBJECTS - 1);
        for (DWORD i = 0; i < n; i++) hs[i] = w->watch[i];
        DWORD r = MsgWaitForMultipleObjectsEx(n, hs, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        if (r < WAIT_OBJECT_0 + n) { w->OnWatch(r - WAIT_OBJECT_0); continue; }
        if (r == WAIT_FAILED) { Sleep(50); }
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
            if (m.message == WM_QUIT) { quit = true; break; }
            if (w->PreTranslate(&m)) continue;
            TranslateMessage(&m); DispatchMessageW(&m);
        }
    }
    w->Unwatch();
    delete w;
    OleUninitialize();
    return 0;
}

}   // namespace XpExplorer
