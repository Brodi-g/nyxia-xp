// Nyxia XP - schermata "benvenuto" in stile accesso di Windows XP.
// Copre tutti i monitor (qualsiasi risoluzione/DPI) mentre il tema viene applicato o rimosso,
// nascondendo il riavvio di Esplora risorse. Gira su un thread proprio: il lavoro non la blocca.
#include "luna.h"
#include "i18n.h"
#include <shellscalingapi.h>

namespace Welcome {
using namespace Gdiplus;

static std::thread g_thread;
static std::mutex g_mx;
static std::wstring g_big, g_status;
static bool g_restoring = false;
static std::vector<HWND> g_wnds;
static DWORD g_threadId = 0;
static std::atomic<bool> g_running{ false };
static ULONGLONG g_t0 = 0;
static int g_alpha = 0;
static bool g_fadingOut = false;
static HANDLE g_ready = nullptr;
static bool g_noTop = false;            // l'utente ha cliccato un link: la schermata non resta piu' sopra a tutto

// ====================================================================== annuncio Nyxia (5 lingue)
namespace Ad {
static Bitmap* g_img = nullptr; static RECT g_mail{}, g_cta{}; static bool g_loaded = false;
static void Load() {
    if (g_loaded) return; g_loaded = true;
    std::wstring base = Paths::Ui(std::wstring(L"annuncio_") + LangCode());
    if (!FileExists(base + L".png")) base = Paths::Ui(L"annuncio_en");
    g_img = Luna::ImgFile(base + L".png");
    std::string t = ReadFileA(base + L".txt");
    auto rect = [&](const char* key, RECT& r) {
        size_t p = t.find(key); if (p == std::string::npos) return;
        sscanf_s(t.c_str() + p + strlen(key), "%ld,%ld,%ld,%ld", &r.left, &r.top, &r.right, &r.bottom);
    };
    rect("MAIL=", g_mail); rect("CTA=", g_cta);
}
// disegna la card dell'annuncio (angoli arrotondati, ombra) nel rettangolo r
static void Draw(Graphics& g, RectF r, float s) {
    Load(); if (!g_img) return;
    float rad = 14 * s;
    for (int i = 6; i >= 1; i--) {                          // ombra morbida
        std::unique_ptr<GraphicsPath> sp(Luna::RoundRect(r.X - i * 2.0f * s, r.Y - i * 1.2f * s, r.Width + i * 4.0f * s, r.Height + i * 4.0f * s, rad + i * 2 * s));
        SolidBrush sb(Color(10, 0, 10, 40)); g.FillPath(&sb, sp.get());
    }
    std::unique_ptr<GraphicsPath> p(Luna::RoundRect(r.X, r.Y, r.Width, r.Height, rad));
    Region old; g.GetClip(&old); g.SetClip(p.get(), CombineModeIntersect);
    Bitmap* sc = Luna::ImgFile(Paths::Ui(std::wstring(L"annuncio_") + LangCode() + L".png"), (int)r.Width, (int)r.Height);
    if (!sc) sc = g_img;
    g.DrawImage(sc, r);
    g.SetClip(&old);
    Pen bp(Color(90, 255, 255, 255), std::max(1.0f, s)); g.DrawPath(&bp, p.get());
}
// 0 niente, 1 email, 2 pulsante, 3 annuncio
static int Hit(RectF r, int x, int y) {
    Load();
    if (!r.Contains((REAL)x, (REAL)y)) return 0;
    float kx = r.Width / 1200.0f, ky = r.Height / 628.0f;
    auto in = [&](const RECT& a) { return x >= r.X + a.left * kx - 4 && x <= r.X + a.right * kx + 4 && y >= r.Y + a.top * ky - 4 && y <= r.Y + a.bottom * ky + 4; };
    if (in(g_mail)) return 1;
    if (in(g_cta)) return 2;
    return 3;
}
static void Open(int what) {
    if (what == 1 || what == 2) ShellExecuteW(nullptr, L"open", L"mailto:info@nyxia.it", nullptr, nullptr, SW_SHOWNORMAL);
    else if (what >= 3) ShellExecuteW(nullptr, L"open", L"https://nyxia.it", nullptr, nullptr, SW_SHOWNORMAL);
}
}
static RectF g_adRect, g_madeRect;      // ultime posizioni (finestra principale) per i clic

// Disegno a due livelli: lo sfondo completo (sfumature, testi, annuncio) viene preparato una volta e tenuto da
// parte; a ogni fotogramma si ridisegna solo il piccolo indicatore animato. Consumo minimo anche con piu' monitor 4K.
struct ScreenCache { HBITMAP bmp = nullptr; int W = 0, H = 0; std::wstring sig; RectF box; float bh = 0; };
static std::map<HWND, ScreenCache> g_cache;
static void DrawBlocks(Graphics& g, const RectF& box, float bh) {
    std::unique_ptr<GraphicsPath> p(Luna::RoundRect(box.X, box.Y, box.Width, box.Height, bh * 0.35f));
    float t = (float)((GetTickCount64() - g_t0) % 2200) / 2200.0f;
    float bk = bh * 0.55f, gap = bk * 0.35f, span = box.Width + 3 * (bk + gap);
    Region oldc; g.GetClip(&oldc); g.SetClip(p.get(), CombineModeIntersect);
    for (int i = 0; i < 3; i++) {
        float x = box.X - 3 * (bk + gap) + t * span + i * (bk + gap);
        LinearGradientBrush blk(PointF(0, box.Y), PointF(0, box.Y + box.Height), Color(255, 0x9E, 0xC0, 0xFF), Color(255, 0x1E, 0x52, 0xD6));
        std::unique_ptr<GraphicsPath> bpth(Luna::RoundRect(x, box.Y + bh * 0.2f, bk, bh * 0.6f, bk * 0.2f));
        g.FillPath(&blk, bpth.get());
    }
    g.SetClip(&oldc);
}
static void RenderScreen(HWND h, HDC mem, int W, int H, RectF* boxOut, float* bhOut) {
    bool primary = GetWindowLongPtrW(h, GWLP_USERDATA) == 1;
    float s = DpiScaleFor(h);
    {
        Graphics g(mem);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        float topH = std::max(40.0f, H * 0.125f), botH = std::max(40.0f, H * 0.125f);
        // sfondo centrale con alone luminoso a sinistra
        SolidBrush bg(Color(255, 0x5A, 0x7E, 0xDC)); g.FillRectangle(&bg, 0, 0, W, H);
        {
            GraphicsPath gp; float rw = W * 0.9f, rh = (H - topH - botH) * 1.6f;
            gp.AddEllipse(RectF(-rw * 0.35f, topH - rh * 0.25f, rw, rh));
            PathGradientBrush pb(&gp);
            pb.SetCenterColor(Color(255, 0x8C, 0xA9, 0xEC));
            Color sc(0, 0x5A, 0x7E, 0xDC); int n = 1; pb.SetSurroundColors(&sc, &n);
            pb.SetCenterPoint(PointF(W * 0.12f, topH + (H - topH - botH) * 0.25f));
            g.FillRectangle(&pb, RectF(0, topH, (REAL)W, H - topH - botH));
        }
        SolidBrush top(Color(255, 0x00, 0x30, 0x9C)); g.FillRectangle(&top, RectF(0, 0, (REAL)W, topH));
        LinearGradientBrush botb(PointF(0, H - botH), PointF(0, (REAL)H), Color(255, 0x26, 0x3F, 0xB6), Color(255, 0x00, 0x2A, 0x8E));
        g.FillRectangle(&botb, RectF(0, H - botH, (REAL)W, botH));
        // linea chiara sotto la banda superiore e linea arancio sopra quella inferiore
        float lh = std::max(2.0f, 2.0f * s);
        {
            LinearGradientBrush lb(PointF(0, 0), PointF((REAL)W, 0), Color(255, 0x00, 0x30, 0x9C), Color(255, 0x00, 0x30, 0x9C));
            Color c[] = { Color(255,0x5A,0x7E,0xDC), Color(255,0xC7,0xD6,0xF7), Color(255,0x5A,0x7E,0xDC) }; float p[] = { 0, .35f, 1 };
            lb.SetInterpolationColors(c, p, 3); g.FillRectangle(&lb, RectF(0, topH, (REAL)W, lh));
        }
        {
            LinearGradientBrush lb(PointF(0, 0), PointF((REAL)W, 0), Color(255, 0, 0, 0), Color(255, 0, 0, 0));
            Color c[] = { Color(255,0x26,0x3F,0xB6), Color(255,0xF9,0xA0,0x4E), Color(255,0x26,0x3F,0xB6) }; float p[] = { 0, .35f, 1 };
            lb.SetInterpolationColors(c, p, 3); g.FillRectangle(&lb, RectF(0, H - botH - lh, (REAL)W, lh));
        }
        if (primary) {
            std::wstring big, status; bool restoring;
            { std::lock_guard<std::mutex> lk(g_mx); big = g_big; status = g_status; restoring = g_restoring; }
            float mh = H - topH - botH;
            bool withAd = !restoring;
            float mid = withAd ? topH + mh * 0.20f : topH + mh / 2;
            // scritta grande (corsivo, con ombra), dimensione proporzionale allo schermo
            float fs = std::clamp(std::min(W / 14.0f, H / 9.0f), 28.0f, 140.0f);
            if (withAd) fs = std::clamp(std::min(W / 18.0f, mh / 7.5f), 26.0f, 110.0f);
            FontFamily ff(L"Franklin Gothic Medium");
            const FontFamily* fam = ff.IsAvailable() ? &ff : FontFamily::GenericSansSerif();
            Font big1(fam, fs, FontStyleItalic, UnitPixel);
            StringFormat sf; sf.SetAlignment(StringAlignmentCenter); sf.SetLineAlignment(StringAlignmentCenter);
            RectF br(0, mid - fs * 1.1f, (REAL)W, fs * 1.6f);
            SolidBrush shadow(Color(110, 0x00, 0x1C, 0x6B)), white(Color(255, 255, 255, 255));
            RectF sh = br; sh.Offset(fs * 0.04f, fs * 0.05f);
            g.DrawString(big.c_str(), -1, &big1, sh, &sf, &shadow);
            g.DrawString(big.c_str(), -1, &big1, br, &sf, &white);
            // stato
            Font st(L"Tahoma", std::clamp(fs * 0.17f, 12.0f, 26.0f), FontStyleBold, UnitPixel);
            RectF sr(0, mid + fs * 0.55f, (REAL)W, fs * 0.5f);
            SolidBrush stc(Color(255, 0xE6, 0xEE, 0xFF));
            g.DrawString(status.c_str(), -1, &st, sr, &sf, &stc);
            // indicatore "avvio di Windows XP": tre blocchi blu che scorrono in una cornice
            float bw = std::clamp(W * 0.12f, 120.0f, 260.0f), bh = std::max(14.0f, bw * 0.085f);
            RectF box((W - bw) / 2, mid + fs * 1.15f, bw, bh);
            std::unique_ptr<GraphicsPath> p(Luna::RoundRect(box.X, box.Y, box.Width, box.Height, bh * 0.35f));
            SolidBrush boxBg(Color(255, 0x10, 0x26, 0x7A)); g.FillPath(&boxBg, p.get());
            Pen bp(Color(255, 0xB8, 0xC9, 0xF0), std::max(1.0f, s)); g.DrawPath(&bp, p.get());
            if (boxOut) *boxOut = box;
            if (bhOut) *bhOut = bh;
            if (withAd) {
                float top = mid + fs * 1.15f + bh + 26 * s;
                float ch = std::min(H - botH - top - 22 * s, W * 0.62f * 628.0f / 1200.0f);
                ch = std::max(ch, 120.0f);
                float cw = ch * 1200.0f / 628.0f;
                g_adRect = RectF((W - cw) / 2, top, cw, ch);
                Ad::Draw(g, g_adRect, s);
            } else g_adRect = RectF();
            // crediti nella banda inferiore (cliccabili)
            Font mf(L"Tahoma", std::clamp(H * 0.016f, 12.0f, 22.0f), FontStyleBold, UnitPixel);
            Font ff2(L"Tahoma", std::clamp(H * 0.013f, 10.0f, 18.0f), FontStyleRegular, UnitPixel);
            std::wstring made = T(S_MADEBY);
            RectF mb; g.MeasureString(made.c_str(), -1, &mf, PointF(0, 0), &mb);
            float my = H - botH / 2 - mb.Height / 2;
            g_madeRect = RectF(W - mb.Width - 28 * s, my, mb.Width, mb.Height);
            SolidBrush mc(Color(255, 255, 255, 255)), fc(Color(255, 0xC7, 0xD6, 0xF7));
            g.DrawString(made.c_str(), -1, &mf, PointF(g_madeRect.X, g_madeRect.Y), &mc);
            (void)ff2; (void)fc;
        }
    }
}
static void PaintScreen(HWND h, HDC hdc) {
    RECT rc; GetClientRect(h, &rc);
    int W = rc.right, H = rc.bottom;
    if (W <= 0 || H <= 0) return;
    std::wstring sig;
    { std::lock_guard<std::mutex> lk(g_mx); sig = g_big + L"\x1f" + g_status + (g_restoring ? L"1" : L"0"); }
    ScreenCache& c = g_cache[h];
    HDC cdc = CreateCompatibleDC(hdc);
    if (!c.bmp || c.W != W || c.H != H || c.sig != sig) {
        if (c.bmp) DeleteObject(c.bmp);
        c.bmp = CreateCompatibleBitmap(hdc, W, H); c.W = W; c.H = H; c.sig = sig; c.box = RectF(); c.bh = 0;
        HGDIOBJ o = SelectObject(cdc, c.bmp);
        RenderScreen(h, cdc, W, H, &c.box, &c.bh);
        SelectObject(cdc, o);
    }
    HGDIOBJ o = SelectObject(cdc, c.bmp);
    BitBlt(hdc, 0, 0, W, H, cdc, 0, 0, SRCCOPY);          // limitato da Windows alla sola zona da ridisegnare
    if (c.box.Width > 0) {
        int bx = (int)std::floor(c.box.X) - 2, by = (int)std::floor(c.box.Y) - 2;
        int bw = (int)std::ceil(c.box.Width) + 4, bhh = (int)std::ceil(c.box.Height) + 4;
        HDC tdc = CreateCompatibleDC(hdc); HBITMAP tb = CreateCompatibleBitmap(hdc, bw, bhh); HGDIOBJ to = SelectObject(tdc, tb);
        BitBlt(tdc, 0, 0, bw, bhh, cdc, bx, by, SRCCOPY);
        {
            Graphics g(tdc); g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.TranslateTransform((REAL)-bx, (REAL)-by);
            DrawBlocks(g, c.box, c.bh);
        }
        BitBlt(hdc, bx, by, bw, bhh, tdc, 0, 0, SRCCOPY);
        SelectObject(tdc, to); DeleteObject(tb); DeleteDC(tdc);
    }
    SelectObject(cdc, o); DeleteDC(cdc);
}
static void InvalidateIndicator(HWND x) {
    auto it = g_cache.find(x);
    std::wstring sig;
    { std::lock_guard<std::mutex> lk(g_mx); sig = g_big + L"\x1f" + g_status + (g_restoring ? L"1" : L"0"); }
    if (it == g_cache.end() || it->second.sig != sig || it->second.box.Width <= 0) { InvalidateRect(x, nullptr, FALSE); return; }
    const RectF& b = it->second.box;
    RECT r{ (LONG)b.X - 3, (LONG)b.Y - 3, (LONG)(b.X + b.Width) + 3, (LONG)(b.Y + b.Height) + 3 };
    InvalidateRect(x, &r, FALSE);
}

static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); PaintScreen(h, dc); EndPaint(h, &ps); return 0; }
    case WM_TIMER:
        if (w == 1) {
            if (g_fadingOut) { g_alpha = std::max(0, g_alpha - 40); }
            else if (g_alpha < 255) g_alpha = std::min(255, g_alpha + 30);
            for (HWND x : g_wnds) SetLayeredWindowAttributes(x, 0, (BYTE)g_alpha, LWA_ALPHA);
            if (g_fadingOut && g_alpha == 0) { for (HWND x : g_wnds) DestroyWindow(x); g_wnds.clear(); PostQuitMessage(0); return 0; }
            for (HWND x : g_wnds) if (GetWindowLongPtrW(x, GWLP_USERDATA) == 1) InvalidateIndicator(x);
        } else if (w == 2) {
            if (!g_noTop) for (HWND x : g_wnds) SetWindowPos(x, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            if (GetTickCount64() - g_t0 > 4 * 60 * 1000) g_fadingOut = true;      // sicurezza: mai bloccare lo schermo
        }
        return 0;
    case WM_KEYDOWN: if (w == VK_ESCAPE) g_fadingOut = true; return 0;
    case WM_SETCURSOR: {
        POINT pt; GetCursorPos(&pt); ScreenToClient(h, &pt);
        bool prim = GetWindowLongPtrW(h, GWLP_USERDATA) == 1;
        bool link = prim && (Ad::Hit(g_adRect, pt.x, pt.y) > 0 || g_madeRect.Contains((REAL)pt.x, (REAL)pt.y));
        SetCursor(LoadCursorW(nullptr, link ? IDC_HAND : IDC_APPSTARTING)); return TRUE; }
    case WM_LBUTTONUP: {
        if (GetWindowLongPtrW(h, GWLP_USERDATA) != 1) return 0;
        int x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l);
        int hit = Ad::Hit(g_adRect, x, y);
        if (!hit && g_madeRect.Contains((REAL)x, (REAL)y)) hit = 4;
        if (hit) {
            // il programma di posta / il browser deve comparire davanti: la schermata scende sotto
            g_noTop = true;
            for (HWND x2 : g_wnds) SetWindowPos(x2, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            Ad::Open(hit);
        }
        return 0; }
    case WM_DISPLAYCHANGE: case WM_DPICHANGED: { auto it = g_cache.find(h); if (it != g_cache.end()) it->second.sig.clear(); InvalidateRect(h, nullptr, FALSE); return 0; }
    case WM_DESTROY: { auto it = g_cache.find(h); if (it != g_cache.end()) { if (it->second.bmp) DeleteObject(it->second.bmp); g_cache.erase(it); } break; }
    case WM_CLOSE: return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

static BOOL CALLBACK MonEnum(HMONITOR mon, HDC, LPRECT r, LPARAM) {
    MONITORINFO mi{ sizeof mi }; GetMonitorInfoW(mon, &mi);
    HWND h = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED, L"NyxiaXP.Welcome", L"Nyxia XP", WS_POPUP,
                             mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top,
                             nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!h) return TRUE;
    SetWindowLongPtrW(h, GWLP_USERDATA, (mi.dwFlags & MONITORINFOF_PRIMARY) ? 1 : 0);
    SetLayeredWindowAttributes(h, 0, 0, LWA_ALPHA);
    g_wnds.push_back(h);
    return TRUE;
}

static void ThreadMain() {
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    g_threadId = GetCurrentThreadId();
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc{ sizeof wc }; wc.lpfnWndProc = WndProc; wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"NyxiaXP.Welcome"; wc.hCursor = LoadCursorW(nullptr, IDC_APPSTARTING);
        RegisterClassExW(&wc); reg = true;
    }
    g_wnds.clear(); g_alpha = 0; g_fadingOut = false; g_noTop = false; g_t0 = GetTickCount64();
    EnumDisplayMonitors(nullptr, nullptr, MonEnum, 0);
    for (HWND h : g_wnds) ShowWindow(h, SW_SHOWNOACTIVATE);
    if (!g_wnds.empty()) { SetTimer(g_wnds[0], 1, 33, nullptr); SetTimer(g_wnds[0], 2, 400, nullptr); }
    SetEvent(g_ready);
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        if (m.message == WM_APP + 1) { g_fadingOut = true; continue; }
        if (m.message == WM_APP + 2) { for (HWND x : g_wnds) ShowWindow(x, SW_HIDE); continue; }
        if (m.message == WM_APP + 3) { for (HWND x : g_wnds) ShowWindow(x, SW_SHOWNOACTIVATE); continue; }
        TranslateMessage(&m); DispatchMessageW(&m);
    }
    for (HWND x : g_wnds) DestroyWindow(x);
    g_wnds.clear();
    g_running = false;
}

void Show(const std::wstring& big, const std::wstring& status, bool restoring) {
    GfxInit();
    { std::lock_guard<std::mutex> lk(g_mx); g_big = big; g_status = status; g_restoring = restoring; }
    if (g_running) { for (HWND h : g_wnds) InvalidateRect(h, nullptr, FALSE); return; }
    if (g_thread.joinable()) g_thread.join();
    g_running = true;
    if (!g_ready) g_ready = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    g_thread = std::thread(ThreadMain);
    WaitForSingleObject(g_ready, 3000);
    Sleep(350);   // dissolvenza in entrata
}
void SetStatus(const std::wstring& s) {
    { std::lock_guard<std::mutex> lk(g_mx); g_status = s; }
    Log(L"stato: %s", s.c_str());
}
// ====================================================================== splash all'apertura del programma
// Annuncio Nyxia con angoli arrotondati e ombra (finestra a trasparenza per pixel), chiusura automatica.
static LRESULT CALLBACK SplashProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_SETCURSOR: {
        POINT pt; GetCursorPos(&pt); ScreenToClient(h, &pt);
        RECT* card = (RECT*)GetWindowLongPtrW(h, GWLP_USERDATA);
        RectF r(card ? (REAL)card->left : 0, card ? (REAL)card->top : 0, card ? (REAL)(card->right - card->left) : 0, card ? (REAL)(card->bottom - card->top) : 0);
        SetCursor(LoadCursorW(nullptr, Ad::Hit(r, pt.x, pt.y) > 0 ? IDC_HAND : IDC_ARROW)); return TRUE; }
    case WM_LBUTTONUP: {
        RECT* card = (RECT*)GetWindowLongPtrW(h, GWLP_USERDATA);
        RectF r((REAL)card->left, (REAL)card->top, (REAL)(card->right - card->left), (REAL)(card->bottom - card->top));
        int hit = Ad::Hit(r, GET_X_LPARAM(l), GET_Y_LPARAM(l));
        // la crocetta in alto a destra chiude, il resto apre email o sito
        float s = DpiScaleFor(h);
        if (GET_X_LPARAM(l) > card->right - 40 * s && GET_Y_LPARAM(l) < card->top + 40 * s) hit = 0;
        if (hit) Ad::Open(hit);
        PostMessageW(h, WM_CLOSE, 0, 0); return 0; }
    case WM_KEYDOWN: if (w == VK_ESCAPE || w == VK_RETURN || w == VK_SPACE) PostMessageW(h, WM_CLOSE, 0, 0); return 0;
    case WM_TIMER: PostMessageW(h, WM_CLOSE, 0, 0); return 0;
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
void ShowSplash() {
    GfxInit();
    Ad::Load(); if (!Ad::g_img) return;
    POINT pt; GetCursorPos(&pt);
    HMONITOR mon = MonitorFromPoint(pt, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{ sizeof mi }; GetMonitorInfoW(mon, &mi);
    UINT dx = 96, dy = 96; GetDpiForMonitor(mon, MDT_EFFECTIVE_DPI, &dx, &dy);
    float s = dx / 96.0f;
    int ww = mi.rcWork.right - mi.rcWork.left, wh = mi.rcWork.bottom - mi.rcWork.top;
    float cw = std::min(ww * 0.55f, 900 * s), ch = cw * 628.0f / 1200.0f;
    if (ch > wh * 0.7f) { ch = wh * 0.7f; cw = ch * 1200.0f / 628.0f; }
    int pad = (int)(24 * s), stripH = (int)(30 * s);
    int W = (int)cw + pad * 2, H = (int)ch + pad * 2 + stripH;
    int X = mi.rcWork.left + (ww - W) / 2, Y = mi.rcWork.top + (wh - H) / 2;
    static RECT card; card = RECT{ pad, pad, pad + (int)cw, pad + (int)ch };
    WNDCLASSEXW wc{ sizeof wc }; wc.lpfnWndProc = SplashProc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"NyxiaXP.Splash";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); RegisterClassExW(&wc);
    HWND h = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"NyxiaXP.Splash", L"Nyxia XP", WS_POPUP, X, Y, W, H, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!h) return;
    SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)&card);
    // disegno in alfa premoltiplicato
    BITMAPINFO bi{}; bi.bmiHeader = { sizeof(BITMAPINFOHEADER), W, -H, 1, 32, BI_RGB };
    void* bits = nullptr; HDC sdc = GetDC(nullptr), mem = CreateCompatibleDC(sdc);
    HBITMAP dib = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0); HGDIOBJ old = SelectObject(mem, dib);
    {
        Bitmap canvas(W, H, W * 4, PixelFormat32bppPARGB, (BYTE*)bits);
        Graphics g(&canvas);
        g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        g.Clear(Color(0, 0, 0, 0));
        RectF r((REAL)card.left, (REAL)card.top, cw, ch);
        Ad::Draw(g, r, s);
        // crocetta di chiusura
        float cx = r.X + r.Width - 20 * s, cy = r.Y + 20 * s, cr = 11 * s;
        SolidBrush cb(Color(150, 0, 0, 0)); g.FillEllipse(&cb, cx - cr, cy - cr, 2 * cr, 2 * cr);
        Pen xp(Color(230, 255, 255, 255), std::max(1.5f, 1.8f * s)); float q = cr * 0.45f;
        g.DrawLine(&xp, cx - q, cy - q, cx + q, cy + q); g.DrawLine(&xp, cx + q, cy - q, cx - q, cy + q);
        // crediti sotto la card
        Font mf(L"Tahoma", 12 * s, FontStyleBold, UnitPixel);
        std::wstring txt = T(S_MADEBY);
        StringFormat sf; sf.SetAlignment(StringAlignmentCenter);
        SolidBrush tb(Color(255, 255, 255, 255)), sb(Color(200, 0, 0, 0));
        RectF tr(0, r.Y + r.Height + 8 * s, (REAL)W, (REAL)stripH);
        RectF ts = tr; ts.Offset(1, 1);
        g.DrawString(txt.c_str(), -1, &mf, ts, &sf, &sb); g.DrawString(txt.c_str(), -1, &mf, tr, &sf, &tb);
    }
    POINT src{ 0, 0 }, dst{ X, Y }; SIZE sz{ W, H };
    BLENDFUNCTION bf{ AC_SRC_OVER, 0, 0, AC_SRC_ALPHA };
    for (int a = 0; a <= 255; a += 51) { bf.SourceConstantAlpha = (BYTE)a; UpdateLayeredWindow(h, sdc, &dst, &sz, mem, &src, 0, &bf, ULW_ALPHA); if (a == 0) ShowWindow(h, SW_SHOWNOACTIVATE); Sleep(16); }
    bf.SourceConstantAlpha = 255; UpdateLayeredWindow(h, sdc, &dst, &sz, mem, &src, 0, &bf, ULW_ALPHA);
    SetForegroundWindow(h);
    SetTimer(h, 1, 4500, nullptr);
    MSG m; while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    SelectObject(mem, old); DeleteObject(dib); DeleteDC(mem); ReleaseDC(nullptr, sdc);
}
void Suspend(bool hidden) { if (g_running && g_threadId) PostThreadMessageW(g_threadId, hidden ? WM_APP + 2 : WM_APP + 3, 0, 0); if (hidden) Sleep(250); }
void Hide() {
    if (!g_running) { if (g_thread.joinable()) g_thread.join(); return; }
    PostThreadMessageW(g_threadId, WM_APP + 1, 0, 0);
    if (g_thread.joinable()) g_thread.join();
}
}
