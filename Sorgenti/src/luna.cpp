// Nyxia XP - kit grafico Luna: disegno in stile Windows XP (colori e proporzioni del tema Luna blu)
// e una piccola struttura di finestre/controlli disegnati a mano, consapevole dei DPI per monitor.
#include "luna.h"
#include "i18n.h"
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "msimg32.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "shcore.lib")
#include <shellscalingapi.h>

using namespace Gdiplus;

static ULONG_PTR g_gdipToken = 0;
void GfxInit() {
    if (g_gdipToken) return;
    GdiplusStartupInput in; GdiplusStartup(&g_gdipToken, &in, nullptr);
}
void GfxShutdown() { /* le cache restano fino all'uscita del processo */ }

namespace Luna {
const Color Face(255, 236, 233, 216);

Color Lerp(Color a, Color b, float t) {
    auto L = [&](BYTE x, BYTE y) { return (BYTE)std::lround(x + (y - x) * t); };
    return Color(L(a.GetA(), b.GetA()), L(a.GetR(), b.GetR()), L(a.GetG(), b.GetG()), L(a.GetB(), b.GetB()));
}

static std::map<std::wstring, HFONT> g_fonts;
static std::mutex g_fontMx;
HFONT Font(int px, int weight, const wchar_t* face, bool italic, bool underline) {
    std::lock_guard<std::mutex> lk(g_fontMx);
    std::wstring key = Fmt(L"%s|%d|%d|%d|%d", face, px, weight, italic, underline);
    auto it = g_fonts.find(key);
    if (it != g_fonts.end()) return it->second;
    HFONT f = CreateFontW(-std::max(1, px), 0, 0, 0, weight, italic, underline, 0, DEFAULT_CHARSET, OUT_TT_PRECIS,
                          CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, face);
    g_fonts[key] = f;
    return f;
}

static std::map<std::wstring, Bitmap*> g_imgs;
static std::mutex g_imgMx;
static Bitmap* LoadScaled(const std::wstring& path, int w, int h) {
    if (!FileExists(path)) return nullptr;
    Bitmap src(path.c_str());
    if (src.GetLastStatus() != Ok) return nullptr;
    if (w <= 0) w = src.GetWidth();
    if (h <= 0) h = src.GetHeight();
    Bitmap* dst = new Bitmap(w, h, PixelFormat32bppPARGB);
    Graphics g(dst);
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    g.SetCompositingMode(CompositingModeSourceCopy);
    ImageAttributes ia; ia.SetWrapMode(WrapModeTileFlipXY);
    g.DrawImage(&src, Rect(0, 0, w, h), 0, 0, src.GetWidth(), src.GetHeight(), UnitPixel, &ia);
    return dst;
}
Bitmap* Img(const std::wstring& name, int dev) {
    dev = std::max(8, dev);
    std::lock_guard<std::mutex> lk(g_imgMx);
    std::wstring key = name + L"|" + std::to_wstring(dev);
    auto it = g_imgs.find(key);
    if (it != g_imgs.end()) return it->second;
    static const int sizes[] = { 16, 24, 32, 48, 64, 96 };
    int pick = 96;
    for (int sz : sizes) if (sz >= dev) { pick = sz; break; }
    Bitmap* b = LoadScaled(Paths::Ui(Fmt(L"%s_%d.png", name.c_str(), pick)), dev, dev);
    g_imgs[key] = b;
    return b;
}
Bitmap* ImgFile(const std::wstring& path, int w, int h) {
    std::lock_guard<std::mutex> lk(g_imgMx);
    std::wstring key = path + Fmt(L"|%d|%d", w, h);
    auto it = g_imgs.find(key);
    if (it != g_imgs.end()) return it->second;
    Bitmap* b = LoadScaled(path, w, h);
    g_imgs[key] = b;
    return b;
}
void FlushImages(const std::wstring& prefix) {
    // le bitmap non vengono distrutte: un altro thread potrebbe disegnarle proprio ora (succede solo al cambio del logo)
    static std::vector<Bitmap*> kept;
    std::lock_guard<std::mutex> lk(g_imgMx);
    for (auto it = g_imgs.begin(); it != g_imgs.end();) {
        bool hit = !it->first.compare(0, prefix.size(), prefix) || it->first.find(L"\\" + prefix) != std::wstring::npos;
        if (hit) { if (it->second) kept.push_back(it->second); it = g_imgs.erase(it); } else ++it;
    }
}
void DrawImg(Graphics& g, Bitmap* b, float x, float y, float w, float h, float alpha) {
    if (!b) return;
    if (w < 0) w = (float)b->GetWidth();
    if (h < 0) h = (float)b->GetHeight();
    if (alpha >= 0.999f) { g.DrawImage(b, RectF(x, y, w, h)); return; }
    ColorMatrix cm = { 1,0,0,0,0, 0,1,0,0,0, 0,0,1,0,0, 0,0,0,alpha,0, 0,0,0,0,1 };
    ImageAttributes ia; ia.SetColorMatrix(&cm);
    g.DrawImage(b, RectF(x, y, w, h), 0, 0, (REAL)b->GetWidth(), (REAL)b->GetHeight(), UnitPixel, &ia);
}
void Text(Graphics& g, const std::wstring& t, RECT r, COLORREF c, HFONT f, UINT fmt) {
    HDC dc = g.GetHDC();
    HGDIOBJ old = SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT); SetTextColor(dc, c);
    DrawTextW(dc, t.c_str(), (int)t.size(), &r, fmt | DT_NOPREFIX);
    SelectObject(dc, old);
    g.ReleaseHDC(dc);
}
SIZE Measure(const std::wstring& t, HFONT f, int maxW, UINT fmt) {
    HDC dc = CreateCompatibleDC(nullptr);
    HGDIOBJ old = SelectObject(dc, f);
    RECT r{ 0, 0, maxW > 0 ? maxW : 100000, 0 };
    DrawTextW(dc, t.c_str(), (int)t.size(), &r, DT_CALCRECT | DT_NOPREFIX | (maxW > 0 ? DT_WORDBREAK : DT_SINGLELINE) | fmt);
    SelectObject(dc, old); DeleteDC(dc);
    return SIZE{ r.right - r.left, r.bottom - r.top };
}
GraphicsPath* RoundRect(float x, float y, float w, float h, float r, bool top, bool bottom) {
    GraphicsPath* p = new GraphicsPath();
    float d = r * 2;
    if (r <= 0.01f) { p->AddRectangle(RectF(x, y, w, h)); return p; }
    if (top) { p->AddArc(x, y, d, d, 180, 90); p->AddArc(x + w - d, y, d, d, 270, 90); }
    else { p->AddLine(x, y, x + w, y); }
    if (bottom) { p->AddArc(x + w - d, y + h - d, d, d, 0, 90); p->AddArc(x, y + h - d, d, d, 90, 90); }
    else { p->AddLine(x + w, y + h, x, y + h); }
    p->CloseFigure();
    return p;
}
void Gradient(Graphics& g, RectF r, const Color* cols, const float* pos, int n, bool vertical, GraphicsPath* clip) {
    PointF a(r.X, r.Y), b = vertical ? PointF(r.X, r.Y + r.Height) : PointF(r.X + r.Width, r.Y);
    LinearGradientBrush br(a, b, cols[0], cols[n - 1]);
    br.SetInterpolationColors(cols, pos, n);
    br.SetWrapMode(WrapModeTileFlipXY);
    if (clip) g.FillPath(&br, clip); else g.FillRectangle(&br, r);
}

// ------------------------------------------------------------------ cornice e barra del titolo
void Caption(Graphics& g, RectF r, bool active, float s) {
    static const Color ca[] = { Color(255,0x09,0x97,0xFF), Color(255,0x00,0x53,0xEE), Color(255,0x00,0x50,0xEE), Color(255,0x00,0x66,0xFF), Color(255,0x00,0x66,0xFF), Color(255,0x00,0x5B,0xFF), Color(255,0x00,0x3D,0xD7), Color(255,0x00,0x3D,0xD7) };
    static const float pa[] = { 0.f, .08f, .40f, .88f, .93f, .95f, .96f, 1.f };
    static const Color ci[] = { Color(255,0x76,0x97,0xE7), Color(255,0x7E,0x9E,0xE3), Color(255,0x94,0xAF,0xE8), Color(255,0x97,0xB4,0xE9), Color(255,0x82,0xA5,0xE4), Color(255,0x7C,0x9F,0xE2), Color(255,0x79,0x96,0xDE), Color(255,0x7B,0x99,0xE1), Color(255,0x82,0xA9,0xE9), Color(255,0x80,0xA5,0xE7), Color(255,0x7B,0x96,0xE1), Color(255,0x7A,0x93,0xDF), Color(255,0xAB,0xBA,0xE3) };
    static const float pi[] = { 0.f, .03f, .06f, .08f, .14f, .17f, .25f, .56f, .81f, .89f, .94f, .97f, 1.f };
    std::unique_ptr<GraphicsPath> p(RoundRect(r.X, r.Y, r.Width, r.Height + 2, 8 * s, true, false));
    if (active) Gradient(g, r, ca, pa, 8, true, p.get()); else Gradient(g, r, ci, pi, 13, true, p.get());
    // riflesso a sinistra (come la barra XP originale)
    Region old; g.GetClip(&old);
    g.SetClip(p.get(), CombineModeIntersect);
    RectF hl(r.X, r.Y, 14 * s, r.Height);
    LinearGradientBrush lb(PointF(r.X, 0), PointF(r.X + 14 * s, 0), Color(active ? 70 : 40, 255, 255, 255), Color(0, 255, 255, 255));
    g.FillRectangle(&lb, hl);
    g.SetClip(&old);
}

void CaptionButton(Graphics& g, RectF r, int kind, int state, bool active, float s) {
    Color c0, c1, c2;
    if (kind == 0) { c0 = Color(255, 0xF3, 0xA1, 0x87); c1 = Color(255, 0xE0, 0x52, 0x2D); c2 = Color(255, 0xB7, 0x2C, 0x0F); }
    else { c0 = Color(255, 0x8C, 0xB4, 0xFF); c1 = Color(255, 0x2C, 0x6E, 0xF0); c2 = Color(255, 0x15, 0x46, 0xC8); }
    if (state == 1) { c0 = Lerp(c0, Color(255, 255, 255, 255), .25f); c1 = Lerp(c1, Color(255, 255, 255, 255), .18f); }
    if (state == 2) { c0 = Lerp(c0, Color(255, 0, 0, 0), .25f); c1 = Lerp(c1, Color(255, 0, 0, 0), .25f); c2 = Lerp(c2, Color(255, 0, 0, 0), .2f); }
    BYTE a = active ? 255 : 170;
    std::unique_ptr<GraphicsPath> p(RoundRect(r.X, r.Y, r.Width, r.Height, 3 * s));
    Color cols[] = { Color(a, c0.GetR(), c0.GetG(), c0.GetB()), Color(a, c1.GetR(), c1.GetG(), c1.GetB()), Color(a, c2.GetR(), c2.GetG(), c2.GetB()) };
    float pos[] = { 0, .45f, 1 };
    LinearGradientBrush br(PointF(r.X, r.Y), PointF(r.X + r.Width, r.Y + r.Height), cols[0], cols[2]);
    br.SetInterpolationColors(cols, pos, 3);
    g.FillPath(&br, p.get());
    Pen border(Color(a, 255, 255, 255), std::max(1.0f, 1.0f * s));
    g.DrawPath(&border, p.get());
    Pen gl(Color(active ? 255 : 220, 255, 255, 255), std::max(1.6f, 2.0f * s));
    gl.SetStartCap(LineCapRound); gl.SetEndCap(LineCapRound);
    float m = r.Width * 0.30f;
    if (kind == 0) {
        g.DrawLine(&gl, r.X + m, r.Y + m, r.X + r.Width - m, r.Y + r.Height - m);
        g.DrawLine(&gl, r.X + r.Width - m, r.Y + m, r.X + m, r.Y + r.Height - m);
    } else if (kind == 2 || kind == 3) {
        Pen fp(Color(active ? 255 : 220, 255, 255, 255), std::max(1.0f, 1.0f * s));
        SolidBrush wb(Color(active ? 255 : 220, 255, 255, 255));
        float x0 = r.X + m - 1 * s, y0 = r.Y + m - 1 * s, w = r.Width - 2 * m + 2 * s;
        if (kind == 2) { g.DrawRectangle(&fp, x0, y0, w, w); g.FillRectangle(&wb, x0, y0, w, 2.5f * s); }
        else {
            float w2 = w * 0.72f;
            g.DrawRectangle(&fp, x0 + w - w2, y0, w2, w2); g.FillRectangle(&wb, x0 + w - w2, y0, w2, 2 * s);
            g.DrawRectangle(&fp, x0, y0 + w - w2, w2, w2); g.FillRectangle(&wb, x0, y0 + w - w2, w2, 2 * s);
        }
    } else {
        SolidBrush wb(Color(active ? 255 : 220, 255, 255, 255));
        g.FillRectangle(&wb, RectF(r.X + m - 0.5f * s, r.Y + r.Height - m - 2.5f * s, r.Width * 0.36f, 3.0f * s));
    }
}

void Button(Graphics& g, RectF r, int state, bool isDefault, bool enabled, float s) {
    std::unique_ptr<GraphicsPath> p(RoundRect(r.X + .5f, r.Y + .5f, r.Width - 1, r.Height - 1, 3 * s));
    if (!enabled) {
        SolidBrush f(Color(255, 0xF5, 0xF4, 0xEA)); g.FillPath(&f, p.get());
        Pen b(Color(255, 0xC9, 0xC7, 0xBA), 1); g.DrawPath(&b, p.get()); return;
    }
    if (state == 2) {
        Color c[] = { Color(255,0xCD,0xCA,0xC3), Color(255,0xE3,0xE3,0xDB), Color(255,0xE5,0xE5,0xDE), Color(255,0xF2,0xF2,0xF1) };
        float ps[] = { 0, .08f, .94f, 1 }; Gradient(g, r, c, ps, 4, true, p.get());
    } else {
        Color c[] = { Color(255,255,255,255), Color(255,0xEC,0xEB,0xE6), Color(255,0xD6,0xD0,0xC5) };
        float ps[] = { 0, .86f, 1 }; Gradient(g, r, c, ps, 3, true, p.get());
    }
    // bagliore interno: arancio (hover) o blu (predefinito / focus)
    if (state == 1 || (isDefault && state == 0)) {
        bool orange = state == 1;
        Color t = orange ? Color(255, 0xFF, 0xF0, 0xCF) : Color(255, 0xCE, 0xE7, 0xFF);
        Color m = orange ? Color(255, 0xFD, 0xD8, 0x89) : Color(255, 0x98, 0xB8, 0xEA);
        Color b = orange ? Color(255, 0xE5, 0xA0, 0x1A) : Color(255, 0x89, 0xAD, 0xE4);
        float w = std::max(1.0f, 2.0f * s);
        std::unique_ptr<GraphicsPath> ip(RoundRect(r.X + 1 + w / 2, r.Y + 1 + w / 2, r.Width - 2 - w, r.Height - 2 - w, 2 * s));
        LinearGradientBrush lb(PointF(0, r.Y), PointF(0, r.Y + r.Height), t, b);
        Color cs[] = { t, m, b }; float ps[] = { 0, .35f, 1 }; lb.SetInterpolationColors(cs, ps, 3);
        Pen pen(&lb, w); g.DrawPath(&pen, ip.get());
    }
    Pen border(Color(255, 0x00, 0x3C, 0x74), std::max(1.0f, s));
    g.DrawPath(&border, p.get());
}

void CheckBox(Graphics& g, RectF r, bool checked, int state, bool enabled, float s) {
    SmoothingMode sm = g.GetSmoothingMode(); g.SetSmoothingMode(SmoothingModeNone);
    if (enabled) {
        LinearGradientBrush f(PointF(r.X, r.Y), PointF(r.X + r.Width, r.Y + r.Height), Color(255, 0xDC, 0xDC, 0xD7), Color(255, 255, 255, 255));
        g.FillRectangle(&f, r);
        if (state >= 1) {
            Pen glow(state == 2 ? Color(255, 0xF8, 0xB3, 0x30) : Color(255, 0xFE, 0xDF, 0x9C), std::max(1.0f, 2 * s));
            g.DrawRectangle(&glow, RectF(r.X + 1.5f * s, r.Y + 1.5f * s, r.Width - 3 * s, r.Height - 3 * s));
        }
    } else { SolidBrush f(Color(255, 255, 255, 255)); g.FillRectangle(&f, r); }
    Pen b(enabled ? Color(255, 0x1C, 0x51, 0x80) : Color(255, 0xCA, 0xC8, 0xBB), std::max(1.0f, s));
    g.DrawRectangle(&b, r);
    g.SetSmoothingMode(sm);
    if (checked) {
        Pen ck(enabled ? Color(255, 0x21, 0xA1, 0x21) : Color(255, 0xCA, 0xC8, 0xBB), std::max(1.5f, 2.1f * s));
        ck.SetLineJoin(LineJoinRound);
        PointF pts[] = { PointF(r.X + r.Width * .25f, r.Y + r.Height * .50f), PointF(r.X + r.Width * .43f, r.Y + r.Height * .70f), PointF(r.X + r.Width * .76f, r.Y + r.Height * .30f) };
        g.DrawLines(&ck, pts, 3);
    }
}

void Radio(Graphics& g, RectF r, bool checked, int state, bool enabled, float s) {
    LinearGradientBrush f(PointF(r.X, r.Y), PointF(r.X + r.Width, r.Y + r.Height), enabled ? Color(255, 0xDC, 0xDC, 0xD7) : Color(255, 255, 255, 255), Color(255, 255, 255, 255));
    g.FillEllipse(&f, r);
    if (state >= 1 && enabled) {
        Pen glow(Color(255, 0xFE, 0xDF, 0x9C), std::max(1.0f, 2 * s));
        g.DrawEllipse(&glow, RectF(r.X + 1.5f * s, r.Y + 1.5f * s, r.Width - 3 * s, r.Height - 3 * s));
    }
    Pen b(enabled ? Color(255, 0x1C, 0x51, 0x80) : Color(255, 0xCA, 0xC8, 0xBB), std::max(1.0f, s));
    g.DrawEllipse(&b, r);
    if (checked) {
        RectF d(r.X + r.Width * .28f, r.Y + r.Height * .28f, r.Width * .44f, r.Height * .44f);
        GraphicsPath gp; gp.AddEllipse(d);
        PathGradientBrush pb(&gp);
        pb.SetCenterColor(enabled ? Color(255, 0x5E, 0xE0, 0x5A) : Color(255, 0xCA, 0xC8, 0xBB));
        Color sc = enabled ? Color(255, 0x19, 0x8E, 0x19) : Color(255, 0xB0, 0xAE, 0xA0); int n = 1;
        pb.SetSurroundColors(&sc, &n);
        pb.SetCenterPoint(PointF(d.X + d.Width * .35f, d.Y + d.Height * .35f));
        g.FillEllipse(&pb, d);
    }
}

void ProgressBar(Graphics& g, RectF r, double frac, float s, double marquee) {
    std::unique_ptr<GraphicsPath> p(RoundRect(r.X + .5f, r.Y + .5f, r.Width - 1, r.Height - 1, 3 * s));
    SolidBrush white(Color(255, 255, 255, 255)); g.FillPath(&white, p.get());
    Pen b(Color(255, 0x68, 0x68, 0x68), std::max(1.0f, s)); g.DrawPath(&b, p.get());
    float pad = std::max(2.0f, 2.0f * s);
    RectF in(r.X + pad, r.Y + pad, r.Width - 2 * pad, r.Height - 2 * pad);
    float bw = std::max(4.0f, std::round(8 * s)), gap = std::max(1.0f, std::round(2 * s));
    static const Color gc[] = { Color(255,0xAC,0xED,0xAD), Color(255,0x7B,0xE4,0x7D), Color(255,0x4C,0xDA,0x50), Color(255,0x2E,0xD3,0x30), Color(255,0x42,0xD8,0x45), Color(255,0x76,0xE2,0x75), Color(255,0x8F,0xE7,0x91), Color(255,0xE6,0xF8,0xE6) };
    static const float gp[] = { 0, .14f, .28f, .42f, .57f, .71f, .85f, 1 };
    LinearGradientBrush br(PointF(0, in.Y), PointF(0, in.Y + in.Height), gc[0], gc[7]);
    br.SetInterpolationColors(gc, gp, 8);
    SmoothingMode sm = g.GetSmoothingMode(); g.SetSmoothingMode(SmoothingModeNone);
    if (marquee >= 0) {        // tre blocchi che scorrono (attesa indeterminata)
        float span = in.Width + 3 * (bw + gap);
        float x0 = in.X - 3 * (bw + gap) + (float)std::fmod(marquee, 1.0) * span;
        for (int i = 0; i < 3; i++) {
            float x = x0 + i * (bw + gap);
            float a = std::max(in.X, x), z = std::min(in.X + in.Width, x + bw);
            if (z > a) g.FillRectangle(&br, RectF(a, in.Y, z - a, in.Height));
        }
    } else {
        float fill = (float)(std::clamp(frac, 0.0, 1.0) * in.Width);
        for (float x = in.X; x < in.X + fill; x += bw + gap)
            g.FillRectangle(&br, RectF(x, in.Y, std::min(bw, in.X + fill - x), in.Height));
    }
    g.SetSmoothingMode(sm);
}

void GroupBox(Graphics& g, RectF r, const std::wstring& label, float s) {
    HFONT f = Font((int)std::lround(11 * s));
    SIZE ts = Measure(label, f);
    float ty = r.Y + ts.cy / 2.0f;
    std::unique_ptr<GraphicsPath> p(RoundRect(r.X + .5f, ty, r.Width - 1, r.Height - (ty - r.Y) - 1, 4 * s));
    Pen pen(Color(255, 0xD0, 0xD0, 0xBF), std::max(1.0f, s));
    g.DrawPath(&pen, p.get());
    if (!label.empty()) {
        SolidBrush bg(Face);
        g.FillRectangle(&bg, RectF(r.X + 7 * s, r.Y, ts.cx + 6 * s, (float)ts.cy + 1));
        RECT tr{ (LONG)(r.X + 10 * s), (LONG)r.Y, (LONG)(r.X + 10 * s + ts.cx + 4), (LONG)(r.Y + ts.cy + 2) };
        Text(g, label, tr, RGB(0x00, 0x46, 0xD5), f, DT_LEFT | DT_TOP | DT_SINGLELINE);
    }
}
void FocusRect(Graphics& g, RECT r) {
    HDC dc = g.GetHDC();
    SetTextColor(dc, RGB(0, 0, 0)); SetBkColor(dc, RGB(255, 255, 255));
    DrawFocusRect(dc, &r);
    g.ReleaseHDC(dc);
}
} // namespace Luna

// ====================================================================== LunaWindow
LunaWindow::~LunaWindow() {
    if (hwnd) { SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0); DestroyWindow(hwnd); }
    if (buf) DeleteObject(buf);
}
Ctl* LunaWindow::Add(Ctl::Kind k, int id, int x, int y, int w, int h, const std::wstring& text) {
    auto c = std::make_unique<Ctl>();
    c->kind = k; c->id = id; c->r = RECT{ x, y, x + w, y + h }; c->text = text;
    c->focusable = (k == Ctl::Button || k == Ctl::Check || k == Ctl::Radio || k == Ctl::Link);
    if (k == Ctl::Link) c->color = RGB(0x00, 0x66, 0xCC);
    ctls.push_back(std::move(c));
    return ctls.back().get();
}
Ctl* LunaWindow::Get(int id) { for (auto& c : ctls) if (c->id == id) return c.get(); return nullptr; }
RECT LunaWindow::Dev(const RECT& l) const {
    float ox = BORDER * s, oy = CAPTION * s;
    return RECT{ (LONG)std::lround(ox + l.left * s), (LONG)std::lround(oy + l.top * s), (LONG)std::lround(ox + l.right * s), (LONG)std::lround(oy + l.bottom * s) };
}

static UINT MonitorDpi(HMONITOR m) { UINT x = 96, y = 96; if (m && SUCCEEDED(GetDpiForMonitor(m, MDT_EFFECTIVE_DPI, &x, &y))) return x; return GetDpiForSystem(); }

bool LunaWindow::Create(HWND own, int x, int y, HMONITOR mon) {
    owner = own;
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc{ sizeof wc };
        wc.style = CS_DBLCLKS; wc.lpfnWndProc = Proc; wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.lpszClassName = L"NyxiaXP.Luna";
        wc.hIcon = LoadIconW(wc.hInstance, MAKEINTRESOURCEW(1)); wc.hIconSm = wc.hIcon;
        RegisterClassExW(&wc); reg = true;
    }
    if (!mon) {
        if (owner) mon = MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST);
        else { POINT pt; GetCursorPos(&pt); mon = MonitorFromPoint(pt, MONITOR_DEFAULTTOPRIMARY); }
    }
    s = dpiS = MonitorDpi(mon) / 96.0f;
    DWORD style = WS_POPUP | WS_SYSMENU | WS_CLIPCHILDREN | (hasMin ? WS_MINIMIZEBOX : 0) | (resizable ? WS_THICKFRAME : 0) | (hasMax ? WS_MAXIMIZEBOX : 0);
    DWORD ex = (taskbar ? WS_EX_APPWINDOW : WS_EX_TOOLWINDOW) | (topmost ? WS_EX_TOPMOST : 0);
    MONITORINFO mi{ sizeof mi }; GetMonitorInfoW(mon, &mi);
    if (resizable) {
        int maxW = (int)((mi.rcWork.right - mi.rcWork.left) / s) - 2 * BORDER - 16, maxH = (int)((mi.rcWork.bottom - mi.rcWork.top) / s) - CAPTION - BORDER - 16;
        cw = std::max(minCw, std::min(cw, maxW)); ch = std::max(minCh, std::min(ch, maxH));
    }
    if (x == CW_USEDEFAULT) {
        x = (mi.rcWork.left + mi.rcWork.right - WidthDev()) / 2;
        y = (mi.rcWork.top + mi.rcWork.bottom - HeightDev()) / 2;
    }
    x = std::clamp(x, (int)mi.rcWork.left, std::max((int)mi.rcWork.left, (int)mi.rcWork.right - WidthDev()));
    y = std::clamp(y, (int)mi.rcWork.top, std::max((int)mi.rcWork.top, (int)mi.rcWork.bottom - HeightDev()));
    hwnd = CreateWindowExW(ex, L"NyxiaXP.Luna", title.c_str(), style, x, y, WidthDev(), HeightDev(), owner, nullptr, GetModuleHandleW(nullptr), this);
    if (!hwnd) return false;
    float real = DpiScaleFor(hwnd);
    if (std::fabs(real - s) > 0.01f) { s = dpiS = real; SetWindowPos(hwnd, nullptr, 0, 0, WidthDev(), HeightDev(), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE); }
    DWORD corner = 1; DwmSetWindowAttribute(hwnd, 33 /*DWMWA_WINDOW_CORNER_PREFERENCE*/, &corner, sizeof corner);
    UpdateRegion();
    return true;
}
void LunaWindow::CenterOn(HMONITOR mon, POINT* anchor) {
    if (!hwnd) return;
    MONITORINFO mi{ sizeof mi }; GetMonitorInfoW(mon, &mi);
    int x, y;
    if (anchor) { x = anchor->x - WidthDev() / 2; y = anchor->y - HeightDev() / 2; }
    else { x = (mi.rcWork.left + mi.rcWork.right - WidthDev()) / 2; y = (mi.rcWork.top + mi.rcWork.bottom - HeightDev()) / 2; }
    x = std::clamp(x, (int)mi.rcWork.left, std::max((int)mi.rcWork.left, (int)mi.rcWork.right - WidthDev()));
    y = std::clamp(y, (int)mi.rcWork.top, std::max((int)mi.rcWork.top, (int)mi.rcWork.bottom - HeightDev()));
    SetWindowPos(hwnd, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}
void LunaWindow::Resize(int ncw, int nch) {
    cw = ncw; ch = nch;
    if (!hwnd) return;
    // mantiene la finestra dentro l'area di lavoro del monitor
    RECT wr; GetWindowRect(hwnd, &wr);
    MONITORINFO mi{ sizeof mi }; GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi);
    int x = wr.left, y = wr.top;
    if (y + HeightDev() > mi.rcWork.bottom) y = std::max((int)mi.rcWork.top, (int)mi.rcWork.bottom - HeightDev());
    if (x + WidthDev() > mi.rcWork.right) x = std::max((int)mi.rcWork.left, (int)mi.rcWork.right - WidthDev());
    SetWindowPos(hwnd, nullptr, x, y, WidthDev(), HeightDev(), SWP_NOZORDER | SWP_NOACTIVATE);
    UpdateRegion(); Invalidate();
}
void LunaWindow::UpdateRegion() {
    int w = WidthDev(), h = HeightDev(), r = (int)std::lround(8 * s);
    HRGN a = CreateRoundRectRgn(0, 0, w + 1, h + 1, r * 2, r * 2);
    HRGN b = CreateRectRgn(0, r, w, h);
    CombineRgn(a, a, b, RGN_OR); DeleteObject(b);
    SetWindowRgn(hwnd, a, TRUE);
}
// finestra ridimensionabile: misura logica dalla misura reale. Se e' piu' piccola del minimo non si taglia
// niente e non sborda: barre, testi, icone e pulsanti si rimpiccioliscono insieme, in proporzione.
void LunaWindow::Refit() {
    if (!hwnd) return;
    RECT rc; GetClientRect(hwnd, &rc);
    if (rc.right <= 0 || rc.bottom <= 0) return;
    float z = std::min(rc.right / (dpiS * (minCw + 2 * BORDER)), rc.bottom / (dpiS * (minCh + CAPTION + BORDER)));
    z = std::clamp(z, MIN_ZOOM, 1.0f);
    float old = s; s = dpiS * z;
    cw = std::max(1, (int)std::lround(rc.right / s) - 2 * BORDER);
    ch = std::max(1, (int)std::lround(rc.bottom / s) - CAPTION - BORDER);
    UpdateRegion();
    if (std::fabs(old - s) > 0.001f) OnDpiChanged();
    OnResized(); Invalidate();
}
void LunaWindow::Show(int cmd) { if (hwnd) { ShowWindow(hwnd, cmd); UpdateWindow(hwnd); } }
void LunaWindow::Close() { if (hwnd) PostMessageW(hwnd, WM_CLOSE, 0, 0); }
void LunaWindow::EndModal(int r) { modalResult = r; modalDone = true; if (hwnd) { if (owner) EnableWindow(owner, TRUE); DestroyWindow(hwnd); } }
int LunaWindow::RunModal() {
    if (!hwnd) return 0;
    if (owner) EnableWindow(owner, FALSE);
    Show(SW_SHOW); SetForegroundWindow(hwnd);
    MSG m;
    while (!modalDone && GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    if (owner) { EnableWindow(owner, TRUE); SetForegroundWindow(owner); }
    return modalResult;
}

RectF LunaWindow::CaptionBtnRect(int kind) {
    if (hasMax || kind == 2) {                      // da destra: chiudi, ingrandisci, riduci
        float bs = 21 * s, right = WidthDev() - 6 * s, top = (CAPTION * s - bs) / 2 + 1 * s, step = bs + 2 * s;
        int slot = kind == 0 ? 0 : kind == 2 ? 1 : 2;
        if (!hasClose) slot--;
        return RectF(right - bs - slot * step, top, bs, bs);
    }
    float bs = 21 * s, right = WidthDev() - 6 * s, top = (CAPTION * s - bs) / 2 + 1 * s;
    if (kind == 0) return RectF(right - bs, top, bs, bs);
    return RectF(right - bs - (hasClose ? bs + 2 * s : 0), top, bs, bs);
}
int LunaWindow::HitCaptionBtn(POINT p) {
    if (hasClose) { RectF r = CaptionBtnRect(0); if (r.Contains((REAL)p.x, (REAL)p.y)) return 0; }
    if (hasMin) { RectF r = CaptionBtnRect(1); if (r.Contains((REAL)p.x, (REAL)p.y)) return 1; }
    if (hasMax) { RectF r = CaptionBtnRect(2); if (r.Contains((REAL)p.x, (REAL)p.y)) return 2; }
    return -1;
}
int LunaWindow::HitCtl(POINT p) {
    for (int i = (int)ctls.size() - 1; i >= 0; i--) {
        Ctl* c = ctls[i].get();
        if (!c->visible || !c->enabled) continue;
        if (c->kind == Ctl::Label || c->kind == Ctl::Group || c->kind == Ctl::Image || c->kind == Ctl::Progress) continue;
        if (c->kind == Ctl::Custom && !c->onClick) continue;
        RECT d = Dev(c->r);
        if (PtInRect(&d, p)) return i;
    }
    return -1;
}
void LunaWindow::MoveFocus(int dir) {
    int n = (int)ctls.size(); if (!n) return;
    int i = focus;
    for (int k = 0; k < n; k++) {
        i = (i + dir + n) % n;
        Ctl* c = ctls[i].get();
        if (c->focusable && c->visible && c->enabled) {
            if (c->kind == Ctl::Radio && !c->checked) { bool other = false; for (auto& o : ctls) if (o->kind == Ctl::Radio && o->group == c->group && o->checked) other = true; if (other) continue; }
            focus = i; break;
        }
    }
    Invalidate();
}
void LunaWindow::Activate(Ctl* c) {
    if (!c || !c->enabled) return;
    if (c->kind == Ctl::Check) c->checked = !c->checked;
    if (c->kind == Ctl::Radio) { for (auto& o : ctls) if (o->kind == Ctl::Radio && o->group == c->group) o->checked = false; c->checked = true; }
    Invalidate();
    if (c->onClick) c->onClick(); else OnClick(c);
}

void LunaWindow::Paint(HDC hdc) {
    int w = WidthDev(), h = HeightDev();
    HDC mem = CreateCompatibleDC(hdc);
    if (!buf || bufW != w || bufH != h) {
        if (buf) DeleteObject(buf);
        BITMAPINFO bi{}; bi.bmiHeader = { sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB };
        void* bits; buf = CreateDIBSection(hdc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0); bufW = w; bufH = h;
    }
    HGDIOBJ old = SelectObject(mem, buf);
    {
        Graphics g(mem);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        SolidBrush face(Luna::Face);
        g.FillRectangle(&face, 0, 0, w, h);
        // cornice laterale/inferiore (3 bande come XP)
        float bw = BORDER * s, ch2 = CAPTION * s;
        Color L[3] = { active ? Color(255,0x08,0x31,0xD9) : Color(255,0x7A,0x93,0xDF), active ? Color(255,0x16,0x6A,0xEE) : Color(255,0x94,0xAF,0xE8), active ? Color(255,0x08,0x55,0xDD) : Color(255,0x84,0x9F,0xE2) };
        Color R[3] = { active ? Color(255,0x00,0x13,0x8C) : Color(255,0x5D,0x73,0xC4), active ? Color(255,0x00,0x1E,0xA0) : Color(255,0x6E,0x86,0xD2), active ? Color(255,0x00,0x3B,0xDA) : Color(255,0x7A,0x93,0xDF) };
        float t = bw / 3;
        g.SetSmoothingMode(SmoothingModeNone);
        for (int i = 0; i < 3; i++) {
            SolidBrush lb(L[i]), rb(R[i]);
            g.FillRectangle(&lb, RectF(i * t, ch2, t + 0.5f, h - ch2));
            g.FillRectangle(&rb, RectF(w - (i + 1) * t, ch2, t + 0.5f, h - ch2));
            g.FillRectangle(&rb, RectF(0, h - (i + 1) * t, (REAL)w, t + 0.5f));
        }
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        Luna::Caption(g, RectF(0, 0, (REAL)w, ch2), active, s);
        // icona e titolo
        float tx = 7 * s;
        if (capIcon || !icon.empty()) {
            int is = (int)std::lround(16 * s);
            float iy = (ch2 - is) / 2 + 1 * s;
            if (capIcon) { HDC dc = g.GetHDC(); DrawIconEx(dc, (int)std::lround(tx), (int)std::lround(iy), capIcon, is, is, 0, nullptr, DI_NORMAL); g.ReleaseHDC(dc); }
            else Luna::DrawImg(g, Luna::Img(icon, is), tx, iy, (REAL)is, (REAL)is);
            tx += is + 5 * s;
        }
        HFONT tf = Luna::Font((int)std::lround(13 * s), FW_BOLD, L"Trebuchet MS");
        float btnSpace = (hasClose ? 23 * s : 0) + (hasMin ? 23 * s : 0) + (hasMax ? 23 * s : 0) + 8 * s;
        RECT tr{ (LONG)tx, 0, (LONG)(w - btnSpace), (LONG)ch2 + (LONG)(1 * s) };
        if (active) { RECT sh = tr; OffsetRect(&sh, (int)std::max(1.0f, s), (int)std::max(1.0f, s)); Luna::Text(g, title, sh, RGB(0x0A, 0x18, 0x83), tf, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS); }
        Luna::Text(g, title, tr, active ? RGB(255, 255, 255) : RGB(0xD8, 0xE4, 0xF8), tf, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        if (hasClose) Luna::CaptionButton(g, CaptionBtnRect(0), 0, capPressed == 0 ? 2 : capHover == 0 ? 1 : 0, active, s);
        if (hasMin) Luna::CaptionButton(g, CaptionBtnRect(1), 1, capPressed == 1 ? 2 : capHover == 1 ? 1 : 0, active, s);
        if (hasMax) Luna::CaptionButton(g, CaptionBtnRect(2), IsZoomed(hwnd) ? 3 : 2, capPressed == 2 ? 2 : capHover == 2 ? 1 : 0, active, s);

        PaintClient(g, s);

        HFONT f = Luna::Font((int)std::lround(11 * s));
        for (int i = 0; i < (int)ctls.size(); i++) {
            Ctl* c = ctls[i].get();
            if (!c->visible) continue;
            RECT d = Dev(c->r);
            RectF rf((REAL)d.left, (REAL)d.top, (REAL)(d.right - d.left), (REAL)(d.bottom - d.top));
            int st = (pressed == i && hover == i) ? 2 : (hover == i || pressed == i) ? 1 : 0;
            HFONT cf = Luna::Font((int)std::lround(c->fontPx * s), c->bold ? FW_BOLD : FW_NORMAL);
            switch (c->kind) {
            case Ctl::Button: {
                Luna::Button(g, rf, st, c->isDefault || focus == i, c->enabled, s);
                RECT t = d; if (st == 2) OffsetRect(&t, 1, 1);
                Luna::Text(g, c->text, t, c->enabled ? RGB(0, 0, 0) : RGB(0xA1, 0x9F, 0x94), f, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                if (focus == i && kbdCues) { RECT fr = d; InflateRect(&fr, -(int)std::lround(4 * s), -(int)std::lround(4 * s)); Luna::FocusRect(g, fr); }
                break; }
            case Ctl::Check: case Ctl::Radio: {
                float bs = 13 * s;
                int lineH = Luna::Measure(L"Ag", cf).cy;
                RectF box((REAL)d.left, d.top + std::max(0.0f, (lineH - bs) / 2), bs, bs);
                if (c->kind == Ctl::Check) Luna::CheckBox(g, box, c->checked, st, c->enabled, s);
                else Luna::Radio(g, box, c->checked, st, c->enabled, s);
                RECT t = d; t.left += (LONG)std::lround(19 * s);
                Luna::Text(g, c->text, t, c->enabled ? c->color : RGB(0xA1, 0x9F, 0x94), cf, DT_LEFT | DT_TOP | DT_WORDBREAK);
                if (focus == i && kbdCues) { SIZE ts = Luna::Measure(c->text, cf, t.right - t.left); RECT fr{ t.left - 2, t.top - 1, t.left + ts.cx + 2, t.top + ts.cy + 1 }; Luna::FocusRect(g, fr); }
                break; }
            case Ctl::Label:
                Luna::Text(g, c->text, d, c->color, cf, c->fmt);
                break;
            case Ctl::Link: {
                HFONT lf = Luna::Font((int)std::lround(c->fontPx * s), c->bold ? FW_BOLD : FW_NORMAL, L"Tahoma", false, hover == i);
                Luna::Text(g, c->text, d, hover == i ? RGB(0x42, 0x8E, 0xFF) : c->color, lf, c->fmt);
                break; }
            case Ctl::Image: {
                int is = (int)std::lround(c->imgSize * s);
                Luna::DrawImg(g, Luna::Img(c->img, is), (REAL)d.left, (REAL)d.top, (REAL)is, (REAL)is, c->enabled ? 1.f : .45f);
                break; }
            case Ctl::Group:
                Luna::GroupBox(g, rf, c->text, s);
                break;
            case Ctl::Progress:
                Luna::ProgressBar(g, rf, c->value, s);
                break;
            case Ctl::Custom:
                if (c->paint) c->paint(g, d, s);
                break;
            }
        }
    }
    BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old); DeleteDC(mem);
}

LRESULT CALLBACK LunaWindow::Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    LunaWindow* self;
    if (m == WM_NCCREATE) { self = (LunaWindow*)((CREATESTRUCTW*)l)->lpCreateParams; self->hwnd = h; SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)self); }
    else self = (LunaWindow*)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (!self) return DefWindowProcW(h, m, w, l);
    return self->Handle(m, w, l);
}

LRESULT LunaWindow::Handle(UINT m, WPARAM w, LPARAM l) {
    bool handled = false;
    LRESULT r = OnMessage(m, w, l, handled);
    if (handled) return r;
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(hwnd, &ps); Paint(dc); EndPaint(hwnd, &ps); return 0; }
    case WM_NCCALCSIZE: if (w) return 0; break;
    case WM_NCHITTEST: {
        POINT p{ GET_X_LPARAM(l), GET_Y_LPARAM(l) }; ScreenToClient(hwnd, &p);
        if (resizable && !IsZoomed(hwnd)) {
            RECT rc; GetClientRect(hwnd, &rc); int e = (int)std::lround(6 * s);
            bool L = p.x < e, R = p.x >= rc.right - e, T = p.y < e, B = p.y >= rc.bottom - e;
            if (T && L) return HTTOPLEFT; if (T && R) return HTTOPRIGHT; if (B && L) return HTBOTTOMLEFT; if (B && R) return HTBOTTOMRIGHT;
            if (L) return HTLEFT; if (R) return HTRIGHT; if (T) return HTTOP; if (B) return HTBOTTOM;
        }
        if (p.y < CAPTION * s && HitCaptionBtn(p) < 0) return HTCAPTION;
        return HTCLIENT; }
    case WM_SIZE:
        if (resizable && w != SIZE_MINIMIZED) Refit();
        break;
    case WM_NCACTIVATE: active = w != 0; Invalidate(); return TRUE;
    case WM_ACTIVATE: active = LOWORD(w) != WA_INACTIVE; Invalidate(); return 0;
    case WM_MOUSEMOVE: {
        POINT p{ GET_X_LPARAM(l), GET_Y_LPARAM(l) };
        int hv = HitCtl(p), ch2 = HitCaptionBtn(p);
        if (hv != hover || ch2 != capHover) { hover = hv; capHover = ch2; Invalidate(); }
        TRACKMOUSEEVENT t{ sizeof t, TME_LEAVE, hwnd, 0 }; TrackMouseEvent(&t);
        return 0; }
    case WM_MOUSELEAVE: if (hover != -1 || capHover != -1) { hover = capHover = -1; Invalidate(); } return 0;
    case WM_SETCURSOR:
        if (LOWORD(l) == HTCLIENT && hover >= 0 && ctls[hover]->kind == Ctl::Link) { SetCursor(LoadCursorW(nullptr, IDC_HAND)); return TRUE; }
        break;
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: {
        POINT p{ GET_X_LPARAM(l), GET_Y_LPARAM(l) };
        capPressed = HitCaptionBtn(p);
        pressed = capPressed >= 0 ? -1 : HitCtl(p);
        if (pressed >= 0 && ctls[pressed]->focusable) focus = pressed;
        SetCapture(hwnd); Invalidate(); return 0; }
    case WM_LBUTTONUP: {
        POINT p{ GET_X_LPARAM(l), GET_Y_LPARAM(l) };
        int cp = capPressed, pr = pressed; capPressed = -1; pressed = -1; ReleaseCapture(); Invalidate();
        if (cp >= 0 && HitCaptionBtn(p) == cp) { if (cp == 0) PostMessageW(hwnd, WM_CLOSE, 0, 0); else if (cp == 2) ShowWindow(hwnd, IsZoomed(hwnd) ? SW_RESTORE : SW_MAXIMIZE); else ShowWindow(hwnd, SW_MINIMIZE); }
        else if (pr >= 0 && HitCtl(p) == pr) Activate(ctls[pr].get());
        return 0; }
    case WM_KEYDOWN:
        switch (w) {
        case VK_TAB: kbdCues = true; MoveFocus(GetKeyState(VK_SHIFT) < 0 ? -1 : 1); return 0;
        case VK_SPACE: if (focus >= 0) { kbdCues = true; Activate(ctls[focus].get()); } return 0;
        case VK_RETURN: {
            Ctl* t = (focus >= 0 && ctls[focus]->kind == Ctl::Button) ? ctls[focus].get() : nullptr;
            if (!t) for (auto& c : ctls) if (c->isDefault && c->visible && c->enabled) t = c.get();
            if (t) Activate(t); return 0; }
        case VK_ESCAPE: PostMessageW(hwnd, WM_CLOSE, 0, 0); return 0;
        case VK_LEFT: case VK_UP: case VK_RIGHT: case VK_DOWN:
            if (focus >= 0 && ctls[focus]->kind == Ctl::Radio) {
                int grp = ctls[focus]->group, dir = (w == VK_LEFT || w == VK_UP) ? -1 : 1, n = (int)ctls.size();
                for (int i = (focus + dir + n) % n; i != focus; i = (i + dir + n) % n)
                    if (ctls[i]->kind == Ctl::Radio && ctls[i]->group == grp && ctls[i]->enabled && ctls[i]->visible) { focus = i; kbdCues = true; Activate(ctls[i].get()); break; }
            }
            return 0;
        }
        break;
    case WM_SYSKEYDOWN: if (w == VK_MENU) { kbdCues = true; Invalidate(); } break;
    case WM_TIMER: OnTimer(w); return 0;
    case WM_DPICHANGED: {
        dpiS = HIWORD(w) / 96.0f;
        RECT* sug = (RECT*)l;
        if (resizable) {
            SetWindowPos(hwnd, nullptr, sug->left, sug->top, sug->right - sug->left, sug->bottom - sug->top, SWP_NOZORDER | SWP_NOACTIVATE);
            Refit();                          // scala ricalcolata anche se Windows non cambia la misura
            OnDpiChanged(); return 0;
        }
        s = dpiS;
        SetWindowPos(hwnd, nullptr, sug->left, sug->top, WidthDev(), HeightDev(), SWP_NOZORDER | SWP_NOACTIVATE);
        UpdateRegion(); OnDpiChanged(); Invalidate(); return 0; }
    case WM_GETMINMAXINFO: {
        if (!resizable) return 0;
        MINMAXINFO* mm = (MINMAXINFO*)l;
        MONITORINFO mi{ sizeof mi }; GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi);
        mm->ptMaxPosition = POINT{ mi.rcWork.left - mi.rcMonitor.left, mi.rcWork.top - mi.rcMonitor.top };
        mm->ptMaxSize = POINT{ mi.rcWork.right - mi.rcWork.left, mi.rcWork.bottom - mi.rcWork.top };
        // si lascia stringere ben oltre il minimo: da li' in giu' il contenuto si rimpicciolisce in proporzione (Refit)
        mm->ptMinTrackSize = POINT{ (LONG)((minCw + 2 * BORDER) * dpiS * MIN_ZOOM), (LONG)((minCh + CAPTION + BORDER) * dpiS * MIN_ZOOM) };
        return 0; }
    case WM_CLOSE: if (OnCloseRequest()) { if (owner) EnableWindow(owner, TRUE); DestroyWindow(hwnd); } return 0;
    case WM_DESTROY: modalDone = true; OnDestroyed(); return 0;
    case WM_NCDESTROY: hwnd = nullptr; return 0;
    }
    return DefWindowProcW(hwnd, m, w, l);
}

// ====================================================================== finestra di messaggio XP
class MsgWin : public LunaWindow {
public:
    int icon = 0;
    void OnClick(Ctl* c) override { if (c->kind == Ctl::Button) EndModal(c->id); }
    bool OnCloseRequest() override { EndModal(Get(XPMB_CANCEL) ? XPMB_CANCEL : Get(XPMB_NO) ? XPMB_NO : XPMB_OK); return false; }
};

int XpMessageBox(HWND owner, const std::wstring& title, const std::wstring& text, int icon, int buttons, int defButton) {
    GfxInit();
    MsgWin w;
    w.title = title; w.taskbar = owner == nullptr; w.topmost = owner == nullptr;
    w.icon = icon;
    static const wchar_t* icons[] = { L"", L"msg_info", L"msg_avviso", L"msg_errore", L"msg_domanda", L"successo" };
    w.icon = icon;
    // misura del testo a 96 dpi logici
    HFONT f = Luna::Font(11);
    SIZE ts = Luna::Measure(text, f, 380, DT_WORDBREAK);
    int iconW = icon ? 32 + 14 : 0;
    int textW = std::max((int)ts.cx, 120);
    int bn = buttons == 0 ? 1 : 2;
    int btnRow = bn * 75 + (bn - 1) * 6;
    int cw = std::max(iconW + textW + 24, btnRow + 24);
    cw = std::max(cw, 210);
    int textH = std::max((int)ts.cy, icon ? 32 : 14);
    int ch = 12 + textH + 16 + 23 + 12;
    w.cw = cw; w.ch = ch;
    if (icon) { Ctl* im = w.Add(Ctl::Image, 0, 11, 11, 32, 32); im->img = icons[std::clamp(icon, 0, 5)]; im->imgSize = 32; }
    int ty = 12 + (icon && ts.cy < 32 ? (32 - ts.cy) / 2 : 0);
    Ctl* lb = w.Add(Ctl::Label, 0, 12 + iconW, ty, textW + 6, ts.cy + 4, text);
    lb->fmt = DT_LEFT | DT_TOP | DT_WORDBREAK;
    int bx = (cw - btnRow) / 2, by = ch - 12 - 23;
    if (buttons == 0) { Ctl* b = w.Add(Ctl::Button, XPMB_OK, bx, by, 75, 23, T(S_MB_OK)); b->isDefault = true; }
    else if (buttons == 1) {
        Ctl* a = w.Add(Ctl::Button, XPMB_OK, bx, by, 75, 23, T(S_MB_OK)); Ctl* b = w.Add(Ctl::Button, XPMB_CANCEL, bx + 81, by, 75, 23, T(S_MB_CANCEL));
        (defButton == 1 ? b : a)->isDefault = true;
    } else {
        Ctl* a = w.Add(Ctl::Button, XPMB_YES, bx, by, 75, 23, T(S_MB_YES)); Ctl* b = w.Add(Ctl::Button, XPMB_NO, bx + 81, by, 75, 23, T(S_MB_NO));
        (defButton == 1 ? b : a)->isDefault = true;
    }
    for (int i = 0; i < (int)w.ctls.size(); i++) if (w.ctls[i]->isDefault) w.focus = i;
    if (!w.Create(owner)) return 0;
    MessageBeep(icon == 3 ? MB_ICONHAND : icon == 2 ? MB_ICONEXCLAMATION : icon == 4 ? MB_ICONQUESTION : MB_ICONASTERISK);
    return w.RunModal();
}
