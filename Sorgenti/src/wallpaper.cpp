// Nyxia XP - sfondo animato: Bliss con nuvole che scorrono lentissime dietro la collina.
//
// * Rendering su GPU (Direct3D 11 + Direct2D) presentato con DirectComposition: CPU quasi nulla.
// * Una finestra figlia per ogni monitor, dentro il livello sfondo del desktop (dietro le icone).
// * Ogni monitor ha la sua scena: risoluzione, formato (16:9, 21:9, 32:9, 4:3, verticale) e DPI
//   qualsiasi. Il ritaglio tiene sempre la collina in vista; quantita', dimensione e velocita'
//   delle nuvole si adattano allo spazio di cielo visibile.
// * Prospettiva: le nuvole lontane sono piccole, lente, piu' tenui e passano DIETRO il prato
//   (maschera alfa del primo piano disegnata sopra le nuvole).
// * Pausa automatica quando il monitor e' coperto da una finestra massimizzata/schermo intero,
//   a sessione bloccata o schermo spento. Si ricostruisce da solo se cambiano i monitor o se
//   Esplora risorse viene riavviato.
#include "nyx.h"
#include <d3d11.h>
#include <dxgi1_3.h>
#include <d2d1_1.h>
#include <dcomp.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <random>
#include <wtsapi32.h>
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dcomp.lib")
#pragma comment(lib, "windowscodecs.lib")

using Microsoft::WRL::ComPtr;

namespace LiveWallpaper {

struct Cloud {
    ComPtr<ID2D1Bitmap1> bmp;
    float x = 0, y = 0, w = 0, h = 0, speed = 0, depth = 0, opacity = 1;
    bool active = false;               // false = uscita dallo schermo, in attesa di rientrare
    double wait = 0;                   // secondi prima del rientro (passano prima altre nuvole)
};
struct Screen {
    RECT rc{};                         // rettangolo del monitor (pixel fisici, schermo virtuale)
    HWND hwnd = nullptr;
    ComPtr<IDXGISwapChain1> swap;
    ComPtr<ID2D1Bitmap1> target, bg, ground;
    ComPtr<IDCompositionTarget> dtarget;
    ComPtr<IDCompositionVisual> visual;
    float groundY = 0, horizon = 0, skyTop = 0;
    std::vector<Cloud> clouds;
    std::vector<float> skyRow;         // colore medio del cielo per ogni riga (R,G,B) per intonare le nuvole
    double animTime = 0;               // avanza solo quando l'animazione gira
    bool paused = false, drawnOnce = false;
    int W() const { return rc.right - rc.left; }
    int H() const { return rc.bottom - rc.top; }
};

static std::thread g_thread;
static std::atomic<bool> g_run{ false }, g_userPaused{ false }, g_rebuild{ false };
static bool g_static = false;            // Bliss classico fermo (nessuna nuvola, nessun ridisegno)
static DWORD g_tid = 0;
static Config g_cfg;
static std::mt19937 g_rng(GetTickCount());
static std::vector<std::wstring> g_far, g_near;

// dispositivi
static ComPtr<ID3D11Device> g_d3d;
static ComPtr<IDXGIDevice> g_dxgi;
static ComPtr<IDXGIFactory2> g_dxgiFactory;
static ComPtr<ID2D1Factory1> g_d2dFactory;
static ComPtr<ID2D1Device> g_d2dDevice;
static ComPtr<ID2D1DeviceContext> g_dc;
static ComPtr<IDCompositionDevice> g_dcomp;
static ComPtr<IWICImagingFactory> g_wic;
static std::vector<Screen> g_screens;
static HWND g_parent = nullptr;
static bool g_locked = false, g_displayOff = false;

static float Rnd(float a, float b) { std::uniform_real_distribution<float> d(a, b); return d(g_rng); }

// ------------------------------------------------------------------ livello sfondo del desktop
static HWND FindWallpaperParent() {
    HWND progman = FindWindowW(L"Progman", nullptr);
    if (!progman) return nullptr;
    DWORD_PTR r;
    SendMessageTimeoutW(progman, 0x052C, 0xD, 0x1, SMTO_NORMAL, 1000, &r);     // crea il livello WorkerW
    // Windows 11 24H2+: WorkerW e' figlio di Progman (dietro SHELLDLL_DefView)
    if (HWND w = FindWindowExW(progman, nullptr, L"WorkerW", nullptr)) return w;
    // Windows 10 / 11 precedenti: WorkerW di primo livello successivo a quello con le icone
    HWND found = nullptr;
    EnumWindows([](HWND top, LPARAM lp) -> BOOL {
        if (FindWindowExW(top, nullptr, L"SHELLDLL_DefView", nullptr)) {
            *(HWND*)lp = FindWindowExW(nullptr, top, L"WorkerW", nullptr);
            return FALSE;
        }
        return TRUE; }, (LPARAM)&found);
    return found ? found : progman;
}

static LRESULT CALLBACK ChildProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_NCHITTEST: return HTTRANSPARENT;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: { PAINTSTRUCT ps; BeginPaint(h, &ps); EndPaint(h, &ps); return 0; }
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    }
    return DefWindowProcW(h, m, w, l);
}

// ------------------------------------------------------------------ dispositivi grafici
static bool CreateDevices() {
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    D3D_FEATURE_LEVEL fl[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0, D3D_FEATURE_LEVEL_9_3 };
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, fl, _countof(fl), D3D11_SDK_VERSION, &g_d3d, nullptr, nullptr);
    if (FAILED(hr)) hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags, fl, _countof(fl), D3D11_SDK_VERSION, &g_d3d, nullptr, nullptr);
    if (FAILED(hr)) { Log(L"sfondo: D3D11 non disponibile %08X", hr); return false; }
    g_d3d.As(&g_dxgi);
    ComPtr<IDXGIAdapter> ad; g_dxgi->GetAdapter(&ad);
    ad->GetParent(IID_PPV_ARGS(&g_dxgiFactory));
    D2D1_FACTORY_OPTIONS fo{};
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), &fo, (void**)g_d2dFactory.ReleaseAndGetAddressOf()))) return false;
    if (FAILED(g_d2dFactory->CreateDevice(g_dxgi.Get(), &g_d2dDevice))) return false;
    if (FAILED(g_d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &g_dc))) return false;
    if (FAILED(DCompositionCreateDevice(g_dxgi.Get(), IID_PPV_ARGS(&g_dcomp)))) return false;
    if (!g_wic) CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&g_wic));
    return g_wic != nullptr;
}

// carica (ritaglio + scala) un'immagine nel formato richiesto
static bool LoadPixels(const std::wstring& path, WICRect crop, UINT w, UINT h, REFWICPixelFormatGUID fmt, UINT bpp, std::vector<BYTE>& out) {
    ComPtr<IWICBitmapDecoder> dec;
    if (FAILED(g_wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec))) return false;
    ComPtr<IWICBitmapFrameDecode> fr; dec->GetFrame(0, &fr);
    ComPtr<IWICBitmapClipper> cl; g_wic->CreateBitmapClipper(&cl);
    if (FAILED(cl->Initialize(fr.Get(), &crop))) return false;
    ComPtr<IWICBitmapScaler> sc; g_wic->CreateBitmapScaler(&sc);
    sc->Initialize(cl.Get(), w, h, WICBitmapInterpolationModeHighQualityCubic);
    ComPtr<IWICFormatConverter> cv; g_wic->CreateFormatConverter(&cv);
    if (FAILED(cv->Initialize(sc.Get(), fmt, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return false;
    out.resize((size_t)w * h * bpp);
    return SUCCEEDED(cv->CopyPixels(nullptr, w * bpp, (UINT)out.size(), out.data()));
}
static ComPtr<ID2D1Bitmap1> MakeBitmap(const void* px, UINT w, UINT h, UINT stride) {
    D2D1_BITMAP_PROPERTIES1 bp = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    ComPtr<ID2D1Bitmap1> b;
    g_dc->CreateBitmap(D2D1::SizeU(w, h), px, stride, bp, &b);
    return b;
}

// ------------------------------------------------------------------ scena per monitor
static void ListClouds() {
    g_far.clear(); g_near.clear();
    std::wstring dir = Paths::Data + L"\\nuvole\\";
    WIN32_FIND_DATAW fd; HANDLE f = FindFirstFileW((dir + L"*.png").c_str(), &fd);
    if (f == INVALID_HANDLE_VALUE) return;
    do { std::wstring n = fd.cFileName; (n.rfind(L"lontana", 0) == 0 ? g_far : g_near).push_back(dir + n); } while (FindNextFileW(f, &fd));
    FindClose(f);
}

// sorteggio "a sacchetto": ogni forma ricompare solo dopo che sono passate tutte le altre
static std::vector<std::wstring> g_bagFar, g_bagNear;
static std::wstring DrawFromBag(bool isFar) {
    auto& pool = isFar ? g_far : g_near; auto& bag = isFar ? g_bagFar : g_bagNear;
    if (pool.empty()) return L"";
    if (bag.empty()) { bag = pool; std::shuffle(bag.begin(), bag.end(), g_rng); }
    std::wstring f = bag.back(); bag.pop_back(); return f;
}
// attesa casuale prima di rientrare: tra un'uscita e il rientro passano altre nuvole
static double RandomWait(const Screen& s) {
    double cross = 600.0 * 100.0 / std::max(10, g_cfg.cloudSpeed);
    return Rnd(0.06f, 0.30f) * cross;          // ~35 s .. ~3 min con le impostazioni standard
}
static void SpawnCloud(Screen& s, Cloud& c, bool initial) {
    c.active = false; c.wait = 10; c.bmp.Reset();               // se il caricamento fallisce riprova piu' tardi
    float W = (float)s.W(), skyH = std::max(80.0f, s.horizon - s.skyTop);
    float d = std::pow(Rnd(0, 1), 0.85f);                       // 0 lontana (orizzonte) .. 1 vicina (in alto)
    std::wstring file = DrawFromBag(d < 0.38f && !g_far.empty());
    if (file.empty()) return;
    // dimensione nativa dell'immagine
    ComPtr<IWICBitmapDecoder> dec; ComPtr<IWICBitmapFrameDecode> fr;
    if (FAILED(g_wic->CreateDecoderFromFilename(file.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec))) return;
    dec->GetFrame(0, &fr); UINT iw = 1, ih = 1; fr->GetSize(&iw, &ih);
    float targetW = skyH * (0.20f + 0.62f * d) * Rnd(0.85f, 1.15f);
    targetW = std::min(targetW, W * 0.45f);
    float k = targetW / iw;
    UINT tw = std::max(8u, (UINT)(iw * k)), th = std::max(8u, (UINT)(ih * k));
    std::vector<BYTE> px;
    WICRect all{ 0, 0, (INT)iw, (INT)ih };
    if (!LoadPixels(file, all, tw, th, GUID_WICPixelFormat32bppPBGRA, 4, px)) return;
    c.w = (float)tw; c.h = (float)th; c.depth = d;
    // base della nuvola: le lontane affondano un po' dietro la collina (si vede la maschera del prato)
    float bottom = s.horizon - skyH * (0.04f + 0.70f * d) + skyH * Rnd(-0.06f, 0.08f) + (d < 0.25f ? th * Rnd(0.10f, 0.45f) : 0);
    c.y = std::max(s.skyTop - th * 0.25f, bottom - th);
    // intonazione: le ombre riflettono l'azzurro del cielo a quell'altezza, le lontane hanno foschia.
    // Le nuvole si muovono solo in orizzontale, quindi l'intonazione calcolata ora resta esatta.
    if (!s.skyRow.empty()) {
        float haze = 0.30f * (1.0f - d);                       // foschia atmosferica sulle lontane
        float shadeTint = 0.42f;                               // quanto cielo entra nelle ombre
        int rows = (int)s.skyRow.size() / 3;
        for (UINT y = 0; y < th; y++) {
            int sy = std::clamp((int)(c.y + y), 0, rows - 1);
            float sr = s.skyRow[sy * 3 + 0], sg = s.skyRow[sy * 3 + 1], sb = s.skyRow[sy * 3 + 2];
            BYTE* p = &px[(size_t)y * tw * 4];
            for (UINT x = 0; x < tw; x++, p += 4) {
                float a = p[3] / 255.0f;
                if (a <= 0.003f) continue;
                float b = p[0] / a, g = p[1] / a, r = p[2] / a;                         // de-premoltiplica
                float lum = (0.299f * r + 0.587f * g + 0.114f * b) / 255.0f;
                float k = shadeTint * (1.0f - lum) * (1.0f - lum) * 1.6f;               // solo le zone d'ombra
                k = std::min(k, 0.6f);
                r = r + (sr - r) * k; g = g + (sg - g) * k; b = b + (sb - b) * k;
                r = r + (sr - r) * haze; g = g + (sg - g) * haze; b = b + (sb - b) * haze;
                float aa = a * (1.0f - 0.25f * haze);                                   // bordi piu' morbidi in lontananza
                p[0] = (BYTE)std::clamp(b * aa, 0.0f, 255.0f); p[1] = (BYTE)std::clamp(g * aa, 0.0f, 255.0f);
                p[2] = (BYTE)std::clamp(r * aa, 0.0f, 255.0f); p[3] = (BYTE)std::clamp(aa * 255.0f, 0.0f, 255.0f);
            }
        }
    }
    c.bmp = MakeBitmap(px.data(), tw, th, tw * 4);
    // velocita': attraversa il monitor in ~10 minuti (lontane) .. ~4 minuti (vicine)
    float crossSec = 600.0f - 360.0f * d;
    c.speed = W / crossSec * (g_cfg.cloudSpeed / 100.0f) * Rnd(0.85f, 1.15f);
    c.opacity = 0.86f + 0.14f * d;
    c.x = initial ? Rnd(-c.w * 0.5f, W - c.w * 0.5f) : -c.w - 2.0f;   // rientra da fuori schermo, a sinistra
    c.active = true;
}
static void SortClouds(Screen& s) {
    std::stable_sort(s.clouds.begin(), s.clouds.end(), [](const Cloud& a, const Cloud& b) {
        if (a.active != b.active) return a.active > b.active; return a.depth < b.depth; });
}

static void ReleaseScreen(Screen& s) {
    s.clouds.clear(); s.target.Reset(); s.bg.Reset(); s.ground.Reset(); s.visual.Reset(); s.dtarget.Reset(); s.swap.Reset();
    if (s.hwnd) { DestroyWindow(s.hwnd); s.hwnd = nullptr; }
}

static bool BuildScreen(Screen& s) {
    int W = s.W(), H = s.H();
    if (W < 16 || H < 16) return false;
    // finestra figlia nel livello sfondo
    POINT org{ s.rc.left, s.rc.top }; MapWindowPoints(nullptr, g_parent, &org, 1);
    s.hwnd = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_NOACTIVATE, L"NyxiaXP.Wallpaper", L"Nyxia XP Sfondo",
                             WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, org.x, org.y, W, H, g_parent, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!s.hwnd) { Log(L"sfondo: CreateWindow fallita %u", GetLastError()); return false; }
    SetWindowPos(s.hwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    // catena di presentazione
    DXGI_SWAP_CHAIN_DESC1 sd{};
    sd.Width = W; sd.Height = H; sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM; sd.SampleDesc.Count = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 2; sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    sd.AlphaMode = DXGI_ALPHA_MODE_IGNORE; sd.Scaling = DXGI_SCALING_STRETCH;
    HRESULT hr = g_dxgiFactory->CreateSwapChainForComposition(g_d3d.Get(), &sd, nullptr, &s.swap);
    if (FAILED(hr)) { Log(L"sfondo: swapchain %08X", hr); return false; }
    ComPtr<IDXGISurface> surf; s.swap->GetBuffer(0, IID_PPV_ARGS(&surf));
    D2D1_BITMAP_PROPERTIES1 tp = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
                                                         D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE));
    g_dc->CreateBitmapFromDxgiSurface(surf.Get(), tp, &s.target);
    g_dcomp->CreateTargetForHwnd(s.hwnd, TRUE, &s.dtarget);
    g_dcomp->CreateVisual(&s.visual);
    s.visual->SetContent(s.swap.Get());
    s.dtarget->SetRoot(s.visual.Get());

    // ritaglio "riempi" intelligente: la collina resta sempre in vista su qualsiasi formato
    std::wstring bgPath = Paths::Data + (g_static ? L"\\sfondi\\bliss.jpg" : L"\\sfondi\\bliss_sereno.jpg"), maskPath = Paths::Data + L"\\sfondi\\prato_maschera.png";
    ComPtr<IWICBitmapDecoder> dec; ComPtr<IWICBitmapFrameDecode> fr;
    if (FAILED(g_wic->CreateDecoderFromFilename(bgPath.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec))) { Log(L"sfondo: immagine mancante"); return false; }
    dec->GetFrame(0, &fr); UINT IW, IH; fr->GetSize(&IW, &IH);
    const float horizonImg = 0.555f * IH;                         // linea media della collina nell'immagine
    WICRect crop;
    if ((float)W / H > (float)IW / IH) {                          // monitor piu' largo: taglia in altezza
        int ch = (int)std::lround((double)IW * H / W);
        int top = (int)std::lround(horizonImg - 0.58f * ch);
        top = std::clamp(top, 0, (int)IH - ch);
        crop = { 0, top, (INT)IW, ch };
    } else {                                                      // monitor piu' stretto/verticale: taglia in larghezza
        int cw = (int)std::lround((double)IH * W / H);
        int left = (int)std::lround(0.40f * IW - cw / 2.0f);
        left = std::clamp(left, 0, (int)IW - cw);
        crop = { left, 0, cw, (INT)IH };
    }
    float scale = (float)W / crop.Width;
    std::vector<BYTE> col, msk;
    if (!LoadPixels(bgPath, crop, W, H, GUID_WICPixelFormat32bppPBGRA, 4, col)) return false;
    s.bg = MakeBitmap(col.data(), W, H, W * 4);
    if (g_static) { s.horizon = (horizonImg - crop.Y) * scale; Log(L"sfondo: Bliss classico fisso %dx%d", W, H); return true; }
    if (LoadPixels(maskPath, crop, W, H, GUID_WICPixelFormat8bppGray, 1, msk)) {
        int y0 = H;
        for (int y = 0; y < H && y0 == H; y++) for (int x = 0; x < W; x += 4) if (msk[(size_t)y * W + x] > 2) { y0 = y; break; }
        y0 = std::max(0, y0 - 2);
        int gh = H - y0;
        if (gh > 0) {
            std::vector<BYTE> gp((size_t)W * gh * 4);
            for (int y = 0; y < gh; y++) {
                const BYTE* src = &col[(size_t)(y + y0) * W * 4]; const BYTE* m = &msk[(size_t)(y + y0) * W]; BYTE* dst = &gp[(size_t)y * W * 4];
                for (int x = 0; x < W; x++) {
                    unsigned a = m[x];
                    dst[x * 4 + 0] = (BYTE)(src[x * 4 + 0] * a / 255); dst[x * 4 + 1] = (BYTE)(src[x * 4 + 1] * a / 255);
                    dst[x * 4 + 2] = (BYTE)(src[x * 4 + 2] * a / 255); dst[x * 4 + 3] = (BYTE)a;
                }
            }
            s.ground = MakeBitmap(gp.data(), W, gh, W * 4);
            s.groundY = (float)y0;
        }
    }
    s.horizon = (horizonImg - crop.Y) * scale;
    s.skyTop = 0;
    // colore medio del cielo riga per riga (solo pixel di cielo, fuori dalla maschera del prato)
    s.skyRow.assign((size_t)H * 3, 0.0f);
    {
        float lr = 90, lg = 140, lb = 240;
        for (int y = 0; y < H; y++) {
            double r = 0, g = 0, b = 0; int n = 0;
            for (int x = 0; x < W; x += 8) {
                if (!msk.empty() && msk[(size_t)y * W + x] > 8) continue;
                const BYTE* p = &col[((size_t)y * W + x) * 4]; b += p[0]; g += p[1]; r += p[2]; n++;
            }
            if (n > 4) { lr = (float)(r / n); lg = (float)(g / n); lb = (float)(b / n); }
            s.skyRow[(size_t)y * 3 + 0] = lr; s.skyRow[(size_t)y * 3 + 1] = lg; s.skyRow[(size_t)y * 3 + 2] = lb;
        }
    }
    // quantita' di nuvole proporzionale al cielo visibile
    float skyArea = W * std::max(80.0f, s.horizon - s.skyTop);
    int n = (int)std::lround(skyArea / 200000.0f * (g_cfg.cloudCount / 100.0f));
    n = std::clamp(n, g_cfg.cloudCount > 0 ? 4 : 0, 40);
    // ~70% delle nuvole in cielo all'avvio, le altre entrano a intervalli casuali
    int slots = (int)std::lround(n * 1.35f);
    s.clouds.resize(slots);
    for (int i = 0; i < slots; i++) {
        Cloud& c = s.clouds[i];
        if (i < n * 0.75f) SpawnCloud(s, c, true);
        else { c.active = false; c.wait = Rnd(0.0f, 1.0f) * RandomWait(s); }
    }
    SortClouds(s);
    Log(L"sfondo: monitor %dx%d ritaglio %d,%d %dx%d nuvole %d", W, H, crop.X, crop.Y, crop.Width, crop.Height, n);
    return true;
}

static void DestroyAll() {
    for (auto& s : g_screens) ReleaseScreen(s);
    g_screens.clear();
    if (g_dcomp) g_dcomp->Commit();
}

static bool BuildAll() {
    DestroyAll();
    g_parent = FindWallpaperParent();
    if (!g_parent) return false;
    if (!g_d3d && !CreateDevices()) return false;
    ListClouds();
    std::vector<RECT> mons;
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR m, HDC, LPRECT r, LPARAM lp) -> BOOL { ((std::vector<RECT>*)lp)->push_back(*r); return TRUE; }, (LPARAM)&mons);
    for (auto& r : mons) { Screen s; s.rc = r; if (BuildScreen(s)) g_screens.push_back(std::move(s)); else ReleaseScreen(s); }
    g_dcomp->Commit();
    return !g_screens.empty();
}

// ------------------------------------------------------------------ pausa intelligente
struct CoverCtx { std::vector<Screen>* scr; std::vector<bool>* covered; };
static BOOL CALLBACK CoverEnum(HWND h, LPARAM lp) {
    auto* c = (CoverCtx*)lp;
    if (!IsWindowVisible(h) || IsIconic(h)) return TRUE;
    BOOL cloaked = FALSE; DwmGetWindowAttribute(h, DWMWA_CLOAKED, &cloaked, sizeof cloaked);
    if (cloaked) return TRUE;
    LONG ex = GetWindowLongW(h, GWL_EXSTYLE);
    if (ex & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT)) return TRUE;
    wchar_t cls[64]; GetClassNameW(h, cls, 64);
    if (!wcscmp(cls, L"Progman") || !wcscmp(cls, L"WorkerW") || !wcscmp(cls, L"Shell_TrayWnd") || !wcscmp(cls, L"Shell_SecondaryTrayWnd")) return TRUE;
    RECT r; if (FAILED(DwmGetWindowAttribute(h, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r))) GetWindowRect(h, &r);
    bool zoom = IsZoomed(h) != 0;
    for (size_t i = 0; i < c->scr->size(); i++) {
        const RECT& m = (*c->scr)[i].rc;
        RECT in; if (!IntersectRect(&in, &r, &m)) continue;
        MONITORINFO mi{ sizeof mi }; GetMonitorInfoW(MonitorFromRect(&m, MONITOR_DEFAULTTONEAREST), &mi);
        bool full = r.left <= m.left && r.top <= m.top && r.right >= m.right && r.bottom >= m.bottom;
        bool work = r.left <= mi.rcWork.left + 2 && r.top <= mi.rcWork.top + 2 && r.right >= mi.rcWork.right - 2 && r.bottom >= mi.rcWork.bottom - 2;
        if (full || (zoom && work) || work) (*c->covered)[i] = true;
    }
    return TRUE;
}
static void UpdatePause() {
    std::vector<bool> covered(g_screens.size(), false);
    if (g_cfg.pauseOnFull) { CoverCtx ctx{ &g_screens, &covered }; EnumWindows(CoverEnum, (LPARAM)&ctx); }
    for (size_t i = 0; i < g_screens.size(); i++)
        g_screens[i].paused = g_userPaused || g_locked || g_displayOff || covered[i];
}

// ------------------------------------------------------------------ disegno
static bool RenderScreen(Screen& s, double dt) {
    s.animTime += dt;
    float W = (float)s.W();
    bool resort = false;
    for (auto& c : s.clouds) {
        if (c.active) {
            c.x += (float)(c.speed * dt);
            if (c.x > W + 2) { c.active = false; c.bmp.Reset(); c.wait = RandomWait(s); resort = true; }   // uscita: libera la memoria
        } else {
            c.wait -= dt;
            if (c.wait <= 0) { SpawnCloud(s, c, false); resort = true; }
        }
    }
    if (resort) SortClouds(s);
    g_dc->SetTarget(s.target.Get());
    g_dc->BeginDraw();
    g_dc->SetTransform(D2D1::Matrix3x2F::Identity());
    if (s.bg) g_dc->DrawBitmap(s.bg.Get(), D2D1::RectF(0, 0, W, (float)s.H()), 1.0f, D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
    for (auto& c : s.clouds) {
        if (!c.active || !c.bmp || c.x > W || c.x + c.w < 0) continue;
        g_dc->DrawBitmap(c.bmp.Get(), D2D1::RectF(c.x, c.y, c.x + c.w, c.y + c.h), c.opacity, D2D1_INTERPOLATION_MODE_LINEAR);
    }
    if (s.ground) {
        D2D1_SIZE_F gs = s.ground->GetSize();
        g_dc->DrawBitmap(s.ground.Get(), D2D1::RectF(0, s.groundY, gs.width, s.groundY + gs.height), 1.0f, D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
    }
    HRESULT hr = g_dc->EndDraw();
    if (FAILED(hr)) return false;
    hr = s.swap->Present(1, 0);
    if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) return false;
    s.drawnOnce = true;
    return true;
}

static LRESULT CALLBACK MsgProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_DISPLAYCHANGE: case WM_DPICHANGED: case WM_SETTINGCHANGE:
        if (m != WM_SETTINGCHANGE || (l && !wcscmp((const wchar_t*)l, L"WorkArea"))) SetTimer(h, 7, 1200, nullptr);
        return 0;
    case WM_TIMER: if (w == 7) { KillTimer(h, 7); g_rebuild = true; } return 0;
    case WM_WTSSESSION_CHANGE:
        if (w == WTS_SESSION_LOCK) g_locked = true; else if (w == WTS_SESSION_UNLOCK) g_locked = false;
        return 0;
    case WM_POWERBROADCAST:
        if (w == PBT_POWERSETTINGCHANGE) {
            auto* ps = (POWERBROADCAST_SETTING*)l;
            if (ps->PowerSetting == GUID_CONSOLE_DISPLAY_STATE) g_displayOff = (*(DWORD*)ps->Data == 0);
        }
        return TRUE;
    }
    return DefWindowProcW(h, m, w, l);
}

static void ThreadMain() {
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    g_tid = GetCurrentThreadId();
    WNDCLASSEXW wc{ sizeof wc }; wc.lpfnWndProc = ChildProc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"NyxiaXP.Wallpaper";
    RegisterClassExW(&wc);
    WNDCLASSEXW mc{ sizeof mc }; mc.lpfnWndProc = MsgProc; mc.hInstance = GetModuleHandleW(nullptr); mc.lpszClassName = L"NyxiaXP.WallpaperMsg";
    RegisterClassExW(&mc);
    HWND msg = CreateWindowExW(0, L"NyxiaXP.WallpaperMsg", L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    WTSRegisterSessionNotification(msg, NOTIFY_FOR_THIS_SESSION);
    HPOWERNOTIFY pn = RegisterPowerSettingNotification(msg, &GUID_CONSOLE_DISPLAY_STATE, DEVICE_NOTIFY_WINDOW_HANDLE);

    HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (!timer) timer = CreateWaitableTimerW(nullptr, FALSE, nullptr);
    int fps = std::clamp(g_cfg.fps, 5, 144);
    LARGE_INTEGER due; due.QuadPart = -10000LL * (1000 / fps);
    SetWaitableTimer(timer, &due, 1000 / fps, nullptr, nullptr, FALSE);

    bool ok = BuildAll();
    int failures = 0;
    LARGE_INTEGER qf, last; QueryPerformanceFrequency(&qf); QueryPerformanceCounter(&last);
    ULONGLONG lastCheck = 0, lastParentCheck = GetTickCount64();
    while (g_run) {
        DWORD r = MsgWaitForMultipleObjects(1, &timer, FALSE, 500, QS_ALLINPUT);
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
        if (!g_run) break;
        ULONGLONG now = GetTickCount64();
        // il livello sfondo puo' sparire (riavvio di Esplora risorse): ricostruisci
        if (now - lastParentCheck > 1000) {
            lastParentCheck = now;
            if (!g_parent || !IsWindow(g_parent) || (ok && g_screens.empty())) g_rebuild = true;
            for (auto& s : g_screens) if (!IsWindow(s.hwnd)) g_rebuild = true;
        }
        if (g_rebuild) {
            g_rebuild = false;
            if (FindWindowW(L"Progman", nullptr)) { ok = BuildAll(); failures = ok ? 0 : failures + 1; }
            QueryPerformanceCounter(&last);
            if (!ok && failures > 20) Sleep(2000);
        }
        if (now - lastCheck > 750) { lastCheck = now; UpdatePause(); }
        if (r != WAIT_OBJECT_0) continue;
        LARGE_INTEGER t; QueryPerformanceCounter(&t);
        double dt = (double)(t.QuadPart - last.QuadPart) / qf.QuadPart; last = t;
        dt = std::min(dt, 0.25);                                    // dopo una pausa nessun salto
        bool any = false;
        for (auto& s : g_screens) {
            if ((s.paused || g_static) && s.drawnOnce) continue;
            any = true;
            if (!RenderScreen(s, dt)) { Log(L"sfondo: dispositivo perso, ricostruzione"); g_d3d.Reset(); g_rebuild = true; break; }
        }
        (void)any;
    }
    DestroyAll();
    g_dc.Reset(); g_d2dDevice.Reset(); g_d2dFactory.Reset(); g_dcomp.Reset(); g_dxgiFactory.Reset(); g_dxgi.Reset(); g_d3d.Reset(); g_wic.Reset();
    if (pn) UnregisterPowerSettingNotification(pn);
    WTSUnRegisterSessionNotification(msg);
    DestroyWindow(msg);
    CloseHandle(timer);
    CoUninitialize();
}

bool Running() { return g_run; }
bool Start(const Config& c, bool staticBliss) {
    if (g_run) return true;
    g_cfg = c; g_static = staticBliss;
    g_run = true;
    g_thread = std::thread(ThreadMain);
    return true;
}
void Stop() {
    if (!g_run) return;
    g_run = false;
    if (g_tid) PostThreadMessageW(g_tid, WM_NULL, 0, 0);
    if (g_thread.joinable()) g_thread.join();
    g_tid = 0;
}
void SetPaused(bool p) { g_userPaused = p; }
bool Paused() { return g_userPaused; }
void OnExplorerRestart() { g_rebuild = true; }
void OnDisplayChange() { g_rebuild = true; }

int RunTest(int seconds) {
    Config c; c.Load(Paths::ConfigIni());
    Start(c);
    Sleep(seconds * 1000);
    Stop();
    return 0;
}
}
