// Nyxia XP - kit grafico "Luna" (stile Windows XP) per le finestre del programma.
#pragma once
#include "nyx.h"
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>

namespace Luna {
    using namespace Gdiplus;
    extern const Color Face;         // #ECE9D8
    HFONT Font(int px, int weight = FW_NORMAL, const wchar_t* face = L"Tahoma", bool italic = false, bool underline = false);
    Bitmap* Img(const std::wstring& name, int devSize);       // Dati\ui\<name>_<n>.png alla dimensione richiesta (cache)
    Bitmap* ImgFile(const std::wstring& path, int w = 0, int h = 0);
    void FlushImages(const std::wstring& prefix);              // dimentica le immagini in cache che iniziano con prefix
    void DrawImg(Graphics& g, Bitmap* b, float x, float y, float w = -1, float h = -1, float alpha = 1.0f);
    void Text(Graphics& g, const std::wstring& t, RECT r, COLORREF c, HFONT f, UINT fmt);
    SIZE Measure(const std::wstring& t, HFONT f, int maxW = 0, UINT fmt = 0);
    GraphicsPath* RoundRect(float x, float y, float w, float h, float r, bool top = true, bool bottom = true);
    void Gradient(Graphics& g, RectF r, const Color* cols, const float* pos, int n, bool vertical = true, GraphicsPath* clip = nullptr);
    void Caption(Graphics& g, RectF r, bool active, float s);
    void CaptionButton(Graphics& g, RectF r, int kind, int state, bool active, float s);   // kind 0 chiudi, 1 riduci; state 0/1 hover/2 premuto
    void Button(Graphics& g, RectF r, int state, bool isDefault, bool enabled, float s);    // state 0 normale 1 hover 2 premuto
    void CheckBox(Graphics& g, RectF r, bool checked, int state, bool enabled, float s);
    void Radio(Graphics& g, RectF r, bool checked, int state, bool enabled, float s);
    void ProgressBar(Graphics& g, RectF r, double frac, float s, double marquee = -1);
    void GroupBox(Graphics& g, RectF r, const std::wstring& label, float s);
    void FocusRect(Graphics& g, RECT r);
    Color Lerp(Color a, Color b, float t);
}

// ------------------------------------------------------------------ controlli
struct Ctl {
    enum Kind { Button, Check, Radio, Label, Link, Custom, Group, Image, Progress } kind = Label;
    int id = 0;
    RECT r{};                     // coordinate LOGICHE (96 dpi) relative all'area client
    std::wstring text, img;
    bool checked = false, enabled = true, visible = true, isDefault = false, bold = false, focusable = false;
    int group = 0, fontPx = 11, imgSize = 16;
    UINT fmt = DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX;
    COLORREF color = RGB(0, 0, 0);
    double value = 0;             // Progress
    std::function<void(Gdiplus::Graphics&, RECT dev, float s)> paint;    // Custom
    std::function<void()> onClick;
};

class LunaWindow {
public:
    HWND hwnd = nullptr;
    float s = 1.0f;
    std::wstring title, icon;     // icona: nome immagine in Dati\ui
    HICON capIcon = nullptr;      // se impostata, icona della barra del titolo presa da Windows (es. la cartella aperta)
    int cw = 400, ch = 200;       // dimensione area client LOGICA
    bool hasMin = false, hasClose = true, active = true, taskbar = true, topmost = false;
    bool resizable = false, hasMax = false;   // finestre ridimensionabili (es. Esplora risorse XP)
    int minCw = 320, minCh = 220;             // sotto questa misura non si taglia: tutto si rimpicciolisce in proporzione
    float dpiS = 1.0f;                        // scala del monitor (s = dpiS, oppure meno se la finestra e' piu' piccola del minimo)
    std::vector<std::unique_ptr<Ctl>> ctls;
    int hover = -1, pressed = -1, focus = -1, capHover = -1, capPressed = -1;
    bool kbdCues = false, modalDone = false;
    int modalResult = 0;
    HWND owner = nullptr;

    static constexpr int CAPTION = 30, BORDER = 4;
    static constexpr float MIN_ZOOM = 0.4f;   // rimpicciolimento massimo del contenuto (40%)
    virtual ~LunaWindow();
    Ctl* Add(Ctl::Kind k, int id, int x, int y, int w, int h, const std::wstring& text = L"");
    Ctl* Get(int id);
    bool Create(HWND owner, int x = CW_USEDEFAULT, int y = CW_USEDEFAULT, HMONITOR mon = nullptr);
    void Resize(int newCw, int newCh);
    int  RunModal();
    void EndModal(int r);
    void Invalidate() { if (hwnd) InvalidateRect(hwnd, nullptr, FALSE); }
    void Show(int cmd = SW_SHOW);
    void CenterOn(HMONITOR mon, POINT* anchor = nullptr);
    void Close();
    int  WidthDev() const { return (int)std::lround((cw + 2 * BORDER) * s); }
    int  HeightDev() const { return (int)std::lround((ch + CAPTION + BORDER) * s); }
    RECT Dev(const RECT& logical) const;     // logico (client) -> pixel finestra

    // estensioni
    virtual void PaintClient(Gdiplus::Graphics& g, float s) {}
    virtual void OnClick(Ctl* c) {}
    virtual void OnTimer(UINT_PTR id) {}
    virtual bool OnCloseRequest() { return true; }
    virtual void OnDestroyed() {}
    virtual LRESULT OnMessage(UINT m, WPARAM w, LPARAM l, bool& handled) { handled = false; return 0; }
    virtual void OnDpiChanged() {}
    virtual void OnResized() {}

protected:
    static LRESULT CALLBACK Proc(HWND, UINT, WPARAM, LPARAM);
    LRESULT Handle(UINT, WPARAM, LPARAM);
    void Paint(HDC hdc);
    int  HitCtl(POINT dev);
    int  HitCaptionBtn(POINT dev);
    Gdiplus::RectF CaptionBtnRect(int kind);
    void UpdateRegion();
    void Refit();
    void MoveFocus(int dir);
    void Activate(Ctl* c);
    HBITMAP buf = nullptr; int bufW = 0, bufH = 0;
};
