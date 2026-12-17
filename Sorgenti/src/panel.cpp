// Nyxia XP - pannello di controllo (stile finestra di Windows XP con riquadro attività).
#include "luna.h"
#include "i18n.h"
#include <commdlg.h>
#pragma comment(lib, "comdlg32.lib")

using namespace Gdiplus;

enum {
    ID_WALL_STATIC = 100, ID_WALL_ANIM, ID_WALL_KEEP,
    ID_R_STATIC = 110, ID_R_ANIM, ID_R_KEEP,          // pulsanti di scelta dello sfondo (id distinti dalle caselle 200+)
    ID_C_BAR = 200, ID_C_START, ID_C_FRAMES, ID_C_COLORS, ID_C_ICONS, ID_C_CURSORS, ID_C_COPY, ID_C_MENU, ID_C_SOUNDS, ID_C_MSSTYLES, ID_C_NOTHUMBS, ID_C_XPSEARCH, ID_C_WIFI, ID_C_XPEXPLORER, ID_C_TILING,
    ID_APPLY = 300, ID_RESTORE, ID_CLOSE, ID_L_APPLY, ID_L_RESTORE, ID_L_FOLDER, ID_L_MADEBY, ID_L_RISKS, ID_L_LOGO, ID_L_SCALE,
    ID_I_LOGO = 400, ID_I_START,
};

// ------------------------------------------------------------------ dimensione elementi
// Una sola scelta ingrandisce o rimpicciolisce tutto insieme (caratteri, barra, icone del desktop, menu Start);
// con "Regola i singoli elementi" ogni parte ha la sua dimensione.
class ScaleDlg : public LunaWindow {
public:
    Config c;
    enum { ID_OPT = 10, ID_CUSTOM = 30, ID_MINUS = 40, ID_VAL = 50, ID_PLUS = 60, ID_OK = 70, ID_CANCEL };
    const int VALS[6] = { 85, 100, 125, 150, 175, 200 };
    int& Val(int i) { return i == 0 ? c.scaleFont : i == 1 ? c.scaleBar : i == 2 ? c.scaleIcons : c.scaleStart; }
    void Build() {
        title = T(S_LINK_SCALE); icon = L"colori"; cw = 420; ch = 404; taskbar = false;
        ctls.clear();
        Add(Ctl::Label, 0, 14, 12, 392, 34, T(S_SC_INTRO));
        Ctl* h = Add(Ctl::Label, 0, 14, 52, 392, 16, T(S_SC_SIZE)); h->bold = true;
        const Str names[6] = { S_SC_N0, S_SC_N1, S_SC_N2, S_SC_N3, S_SC_N4, S_SC_N5 };
        int best = 1; for (int i = 0; i < 6; i++) if (std::abs(VALS[i] - c.uiScale) < std::abs(VALS[best] - c.uiScale)) best = i;
        for (int i = 0; i < 6; i++) {
            Ctl* r = Add(Ctl::Radio, ID_OPT + i, 30, 74 + i * 24, 260, 18, Fmt(L"%s (%d%%)", T(names[i]), VALS[i]));
            r->group = 1; r->checked = i == best;
        }
        Ctl* cu = Add(Ctl::Check, ID_CUSTOM, 14, 226, 392, 18, T(S_SC_CUSTOM)); cu->checked = c.scaleCustom;
        const Str items[4] = { S_SC_FONT, S_SC_BAR, S_SC_ICONS, S_SC_START };
        for (int i = 0; i < 4; i++) {
            int y = 254 + i * 28;
            Add(Ctl::Label, ID_VAL + 10 + i, 34, y + 3, 200, 18, T(items[i]));
            Add(Ctl::Button, ID_MINUS + i, 250, y, 28, 23, L"\x2212");
            Ctl* v = Add(Ctl::Label, ID_VAL + i, 282, y + 3, 58, 18, L""); v->fmt = DT_CENTER | DT_SINGLELINE | DT_VCENTER; v->bold = true;
            Add(Ctl::Button, ID_PLUS + i, 344, y, 28, 23, L"+");
        }
        Ctl* ok = Add(Ctl::Button, ID_OK, cw - 14 - 75 - 6 - 75, ch - 12 - 23, 75, 23, T(S_MB_OK)); ok->isDefault = true;
        Add(Ctl::Button, ID_CANCEL, cw - 14 - 75, ch - 12 - 23, 75, 23, T(S_MB_CANCEL));
        for (int i = 0; i < (int)ctls.size(); i++) if (ctls[i]->id == ID_OK) focus = i;
        Sync();
    }
    void Sync() {
        bool cu = c.scaleCustom;
        for (int i = 0; i < 4; i++) {
            Get(ID_MINUS + i)->enabled = cu; Get(ID_PLUS + i)->enabled = cu;
            Get(ID_VAL + i)->text = Fmt(L"%d%%", cu ? Val(i) : c.uiScale);
            Get(ID_VAL + i)->color = cu ? RGB(0, 0, 0) : RGB(0x90, 0x90, 0x90);
            Get(ID_VAL + 10 + i)->color = cu ? RGB(0, 0, 0) : RGB(0x90, 0x90, 0x90);
        }
        Invalidate();
    }
    void OnClick(Ctl* k) override {
        int id = k->id;
        if (id >= ID_OPT && id < ID_OPT + 6) { c.uiScale = VALS[id - ID_OPT]; if (!c.scaleCustom) for (int i = 0; i < 4; i++) Val(i) = c.uiScale; Sync(); return; }
        if (id == ID_CUSTOM) { c.scaleCustom = k->checked; if (c.scaleCustom) for (int i = 0; i < 4; i++) Val(i) = c.uiScale; Sync(); return; }
        if (id >= ID_MINUS && id < ID_MINUS + 4) { int& v = Val(id - ID_MINUS); v = std::max(75, v - 5); Sync(); return; }
        if (id >= ID_PLUS && id < ID_PLUS + 4) { int& v = Val(id - ID_PLUS); v = std::min(250, v + 5); Sync(); return; }
        if (id == ID_OK) EndModal(1);
        if (id == ID_CANCEL) EndModal(0);
    }
    bool OnCloseRequest() override { EndModal(0); return false; }
};

// ------------------------------------------------------------------ scelta del logo del pulsante start
// Nyxia (predefinito, incluso) oppure Windows XP: il logo di Windows non e' incluso (marchio Microsoft),
// l'utente sceglie un SVG/PNG/JPG e Logo::Import lo adatta con i colori e lo stile di XP.
class LogoDlg : public LunaWindow {
public:
    bool xp = false;
    enum { ID_T_NYX = 1, ID_T_XP, ID_R_NYX, ID_R_XP, ID_PICK, ID_STATUS, ID_OK, ID_CANCEL };
    void Build() {
        title = T(S_LINK_LOGO); icon = L"nyxia"; cw = 440; ch = 352; taskbar = false;
        Add(Ctl::Label, 0, 14, 12, 412, 30, T(S_LOGO_INTRO));
        Ctl* t1 = Add(Ctl::Custom, ID_T_NYX, 40, 48, 150, 112);
        t1->paint = [this](Graphics& g, RECT d, float s) { Tile(g, d, s, L"logo_nyxia", !xp); };
        t1->onClick = [this] { Choose(false); };
        Ctl* t2 = Add(Ctl::Custom, ID_T_XP, 250, 48, 150, 112);
        t2->paint = [this](Graphics& g, RECT d, float s) { Tile(g, d, s, L"logo_xp", xp); };
        t2->onClick = [this] { Choose(true); };
        Ctl* r1 = Add(Ctl::Radio, ID_R_NYX, 40, 170, 180, 18, T(S_LOGO_NYXIA));
        Ctl* r2 = Add(Ctl::Radio, ID_R_XP, 250, 170, 180, 18, T(S_LOGO_XP));
        r1->group = r2->group = 1;
        Ctl* st = Add(Ctl::Label, ID_STATUS, 250, 192, 176, 28);
        st->fontPx = 10; st->color = RGB(0x5A, 0x5A, 0x5A);
        Add(Ctl::Button, ID_PICK, 250, 222, 150, 23, T(S_LOGO_PICK));
        Ctl* note = Add(Ctl::Label, 0, 14, 256, 412, 50, T(S_LOGO_NOTE));
        note->fontPx = 10; note->color = RGB(0x5A, 0x5A, 0x5A);
        Ctl* ok = Add(Ctl::Button, ID_OK, cw - 14 - 75 - 6 - 75, ch - 12 - 23, 75, 23, T(S_MB_OK)); ok->isDefault = true;
        Add(Ctl::Button, ID_CANCEL, cw - 14 - 75, ch - 12 - 23, 75, 23, T(S_MB_CANCEL));
        for (int i = 0; i < (int)ctls.size(); i++) if (ctls[i]->id == ID_OK) focus = i;
        Sync();
    }
    void Sync() {
        bool have = Logo::XpAvailable(Paths::Data);
        if (!have) xp = false;
        Get(ID_R_NYX)->checked = !xp; Get(ID_R_XP)->checked = xp;
        Get(ID_STATUS)->text = have ? T(S_LOGO_READY) : T(S_LOGO_MISSING);
        Invalidate();
    }
    void Tile(Graphics& g, RECT d, float s, const wchar_t* img, bool sel) {
        float x = (float)d.left, y = (float)d.top, w = (float)(d.right - d.left), h = (float)(d.bottom - d.top);
        std::unique_ptr<GraphicsPath> p(Luna::RoundRect(x, y, w, h, 4 * s));
        SolidBrush bg(sel ? Color(255, 0xE8, 0xF0, 0xFC) : Color(255, 255, 255, 255)); g.FillPath(&bg, p.get());
        Pen pn(sel ? Color(255, 0x31, 0x6A, 0xC5) : Color(255, 0xB0, 0xBE, 0xD8), sel ? std::max(2.f, 2 * s) : std::max(1.f, s));
        g.DrawPath(&pn, p.get());
        int ls = (int)std::lround(80 * s);
        Bitmap* b = Luna::Img(img, ls);
        if (b) { Luna::DrawImg(g, b, x + (w - ls) / 2, y + (h - ls) / 2, (REAL)ls, (REAL)ls); return; }
        // logo XP non ancora preparato: riquadro tratteggiato con "?"
        float q = 56 * s; RectF r(x + (w - q) / 2, y + (h - q) / 2, q, q);
        Pen dp(Color(255, 0x9A, 0xA8, 0xC8), std::max(1.f, 1.5f * s)); dp.SetDashStyle(DashStyleDash); g.DrawRectangle(&dp, r);
        RECT tr{ (LONG)r.X, (LONG)r.Y, (LONG)(r.X + r.Width), (LONG)(r.Y + r.Height) };
        Luna::Text(g, L"?", tr, RGB(0x9A, 0xA8, 0xC8), Luna::Font((int)std::lround(30 * s), FW_BOLD), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    void Choose(bool wantXp) {
        if (wantXp && !Logo::XpAvailable(Paths::Data)) { PickFile(); return; }
        xp = wantXp; Sync();
    }
    void PickFile() {
        wchar_t file[MAX_PATH * 4] = L"";
        std::wstring filter = std::wstring(T(S_LOGO_FILTER)) + L" (SVG, PNG, JPG)";
        filter.push_back(0); filter += L"*.svg;*.png;*.jpg;*.jpeg;*.bmp;*.gif"; filter.push_back(0);
        filter += L"SVG"; filter.push_back(0); filter += L"*.svg"; filter.push_back(0);
        OPENFILENAMEW of{ sizeof of };
        of.hwndOwner = hwnd; of.lpstrFilter = filter.c_str(); of.lpstrFile = file; of.nMaxFile = (DWORD)std::size(file);
        of.lpstrTitle = T(S_LOGO_PICK);
        of.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_DONTADDTORECENT | OFN_HIDEREADONLY;
        if (!GetOpenFileNameW(&of)) { Sync(); return; }
        HCURSOR old = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
        std::wstring err;
        bool ok = Logo::Import(file, err);
        SetCursor(old);
        if (!ok) { XpMessageBox(hwnd, T(S_LINK_LOGO), std::wstring(T(S_LOGO_FAIL)) + err, 3, 0); Sync(); return; }
        xp = true; Sync();
    }
    void OnClick(Ctl* c) override {
        switch (c->id) {
        case ID_R_NYX: Choose(false); break;
        case ID_R_XP: Choose(true); break;
        case ID_PICK: PickFile(); break;
        case ID_OK: EndModal(1); break;
        case ID_CANCEL: EndModal(0); break;
        }
    }
    bool OnCloseRequest() override { EndModal(0); return false; }
};

class PanelWin : public LunaWindow {
public:
    Config cfg;
    std::vector<std::wstring> conflicts;
    bool active = false;
    std::wstring state;
    ULONGLONG t0 = GetTickCount64();
    // anteprima animata
    struct MiniCloud { int img; float x, y, speed, scale; };
    std::vector<MiniCloud> minis;
    RECT animThumb{};       // rettangolo logico dell'anteprima animata

    void Build() {
        title = T(S_APP_TITLE);
        icon = L"nyxia"; hasMin = true; cw = 680; ch = 572;
        ctls.clear();
        int X = 206;
        // --- riquadro attività (link)
        Ctl* l1 = Add(Ctl::Link, ID_L_APPLY, 36, 50, 150, 16, T(S_LINK_APPLY)); l1->fmt = DT_LEFT | DT_SINGLELINE | DT_VCENTER;
        Ctl* l2 = Add(Ctl::Link, ID_L_RESTORE, 36, 72, 150, 16, T(S_LINK_RESTORE)); l2->fmt = DT_LEFT | DT_SINGLELINE | DT_VCENTER;
        Ctl* l3 = Add(Ctl::Link, ID_L_FOLDER, 36, 94, 150, 16, T(S_LINK_DATA)); l3->fmt = DT_LEFT | DT_SINGLELINE | DT_VCENTER;
        Ctl* l4 = Add(Ctl::Link, ID_L_LOGO, 36, 116, 150, 16, T(S_LINK_LOGO)); l4->fmt = DT_LEFT | DT_SINGLELINE | DT_VCENTER;
        for (Ctl* l : { l1, l2, l3, l4 }) l->color = RGB(0x21, 0x5D, 0xC6);
        Ctl* i1 = Add(Ctl::Image, 0, 14, 49, 16, 16); i1->img = L"applica";
        Ctl* i2 = Add(Ctl::Image, 0, 14, 71, 16, 16); i2->img = L"ripristina";
        Ctl* i3 = Add(Ctl::Image, 0, 14, 93, 16, 16); i3->img = L"cartella_aperta";
        Ctl* i4 = Add(Ctl::Image, ID_I_LOGO, 14, 115, 16, 16); i4->img = Logo::Name();
        Ctl* l5 = Add(Ctl::Link, ID_L_SCALE, 36, 138, 150, 16, T(S_LINK_SCALE)); l5->fmt = DT_LEFT | DT_SINGLELINE | DT_VCENTER; l5->color = RGB(0x21, 0x5D, 0xC6);
        Ctl* i5 = Add(Ctl::Image, 0, 14, 137, 16, 16); i5->img = L"colori";
        // "made by nyxia.it" in fondo al riquadro attivita' (cliccabile)
        Ctl* mb = Add(Ctl::Link, ID_L_MADEBY, 8, ch - 24, 180, 16, T(S_MADEBY));
        mb->fmt = DT_CENTER | DT_SINGLELINE | DT_VCENTER; mb->color = RGB(255, 255, 255); mb->bold = true;

        // --- intestazione
        Ctl* h1 = Add(Ctl::Label, 0, X, 10, 460, 24, T(S_HEAD));
        h1->fontPx = 18; h1->bold = true; h1->color = RGB(0x00, 0x46, 0xD5); h1->fmt = DT_LEFT | DT_SINGLELINE;
        Ctl* h2 = Add(Ctl::Label, 0, X, 34, 460, 30, T(S_SUBHEAD));
        h2->color = RGB(0x40, 0x40, 0x40);

        // --- sfondo
        Add(Ctl::Group, 0, X, 70, 462, 182, T(S_GRP_WALL));
        Ctl* t1 = Add(Ctl::Custom, ID_WALL_STATIC, X + 14, 92, 150, 113);
        t1->paint = [this](Graphics& g, RECT d, float s) { Thumb(g, d, s, false, Get(ID_R_STATIC)->checked); };
        t1->onClick = [this] { Activate2(ID_R_STATIC); };
        Ctl* t2 = Add(Ctl::Custom, ID_WALL_ANIM, X + 178, 92, 150, 113);
        t2->paint = [this](Graphics& g, RECT d, float s) { Thumb(g, d, s, true, Get(ID_R_ANIM)->checked); };
        t2->onClick = [this] { Activate2(ID_R_ANIM); };
        animThumb = t2->r;
        Ctl* r1 = Add(Ctl::Radio, ID_R_STATIC, X + 14, 212, 150, 30, T(S_WALL_CLASSIC));
        Ctl* r2 = Add(Ctl::Radio, ID_R_ANIM, X + 178, 212, 160, 30, T(S_WALL_ANIM));
        Ctl* r3 = Add(Ctl::Radio, ID_R_KEEP, X + 344, 100, 110, 44, T(S_WALL_KEEP));
        for (Ctl* r : { r1, r2, r3 }) r->group = 1;
        r1->checked = cfg.wallpaper == 0; r2->checked = cfg.wallpaper == 1; r3->checked = cfg.wallpaper == 2;
        Ctl* note = Add(Ctl::Label, 0, X + 344, 150, 112, 100, T(S_WALL_NOTE));
        note->color = RGB(0x5A, 0x5A, 0x5A); note->fontPx = 10;

        // --- componenti
        Add(Ctl::Group, 0, X, 262, 462, 264, T(S_GRP_ITEMS));
        struct Item { int id; Str text; const wchar_t* img; bool* v; };
        Item items[] = {
            { ID_C_BAR, S_C_BAR, L"barra", &cfg.taskbar },
            { ID_C_START, S_C_START, Logo::Name(), &cfg.startmenu },
            { ID_C_FRAMES, S_C_FRAMES, L"finestre", &cfg.frames },
            { ID_C_COLORS, S_C_COLORS, L"colori", &cfg.colors },
            { ID_C_ICONS, S_C_ICONS, L"icone", &cfg.icons },
            { ID_C_CURSORS, S_C_CURSORS, L"puntatori", &cfg.cursors },
            { ID_C_COPY, S_C_COPY, L"copia", &cfg.copydlg },
            { ID_C_XPEXPLORER, S_C_XPEXPLORER, L"cartella_aperta", &cfg.xpExplorer },
            { ID_C_MENU, S_C_MENU, L"menu", &cfg.ctxmenu },
            { ID_C_SOUNDS, S_C_SOUNDS, L"suoni", &cfg.sounds },
            { ID_C_XPSEARCH, S_C_XPSEARCH, L"sm_cerca", &cfg.xpSearch },
            { ID_C_WIFI, S_C_WIFI, L"rete_wifi", &cfg.wifiIcon },
            { ID_C_NOTHUMBS, S_C_NOTHUMBS, L"cartelle", &cfg.noThumbs },
            { ID_C_MSSTYLES, S_C_MSSTYLES, L"scudo", &cfg.msstyles },
            { ID_C_TILING, S_C_TILING, L"finestre", &cfg.tiling },
        };
        for (int i = 0; i < 15; i++) {
            int col = i < 8 ? 0 : 1, row = i < 8 ? i : (i == 14 ? 7 : i - 8);
            int x = X + 14 + col * 228, y = 284 + row * 30;
            Ctl* im = Add(Ctl::Image, items[i].id == ID_C_START ? ID_I_START : 0, x, y - 2, 20, 20); im->img = items[i].img; im->imgSize = 20;
            Ctl* c = Add(Ctl::Check, items[i].id, x + 26, y + 2, 198, (i == 12 || i == 13 || i == 14) ? 30 : 18, T(items[i].text));
            c->checked = *items[i].v;
        }
        Ctl* rk = Add(Ctl::Link, ID_L_RISKS, X + 14 + 228 + 26, 284 + 5 * 30 + 32, 190, 14, T(S_MSSTYLES_INFO));
        rk->fontPx = 10; rk->fmt = DT_LEFT | DT_SINGLELINE;
        if (!Theme::MsstylesSupported()) { Get(ID_C_MSSTYLES)->enabled = false; Get(ID_C_MSSTYLES)->checked = false; }
        bool snd = Theme::SoundsAvailable();
        if (!snd) { Get(ID_C_SOUNDS)->enabled = false; Get(ID_C_SOUNDS)->checked = false; }

        // --- pulsanti
        Ctl* b1 = Add(Ctl::Button, ID_APPLY, X + 96, 538, 140, 25, T(S_BTN_APPLY)); b1->isDefault = true;
        Add(Ctl::Button, ID_RESTORE, X + 244, 538, 140, 25, T(S_BTN_RESTORE));
        Add(Ctl::Button, ID_CLOSE, X + 392, 538, 70, 25, T(S_BTN_CLOSE));
        for (int i = 0; i < (int)ctls.size(); i++) if (ctls[i]->id == ID_APPLY) focus = i;
        Refresh();
    }
    void Activate2(int id) { Ctl* c = Get(id); if (c) { for (auto& o : ctls) if (o->kind == Ctl::Radio && o->group == c->group) o->checked = false; c->checked = true; Invalidate(); } }
    void Refresh() {
        active = Theme::IsActive();
        state = Theme::DescribeState();
        Get(ID_RESTORE)->enabled = active;
        Get(ID_L_RESTORE)->enabled = active;
        Get(ID_APPLY)->text = active ? T(S_BTN_UPDATE) : T(S_BTN_APPLY);
        Get(ID_L_APPLY)->text = active ? T(S_LINK_UPDATE) : T(S_LINK_APPLY);
        Invalidate();
    }
    void Collect() {
        cfg.wallpaper = Get(ID_R_STATIC)->checked ? 0 : Get(ID_R_ANIM)->checked ? 1 : 2;
        cfg.taskbar = Get(ID_C_BAR)->checked; cfg.startmenu = Get(ID_C_START)->checked; cfg.frames = Get(ID_C_FRAMES)->checked;
        cfg.colors = Get(ID_C_COLORS)->checked; cfg.icons = Get(ID_C_ICONS)->checked; cfg.cursors = Get(ID_C_CURSORS)->checked;
        cfg.copydlg = Get(ID_C_COPY)->checked; cfg.ctxmenu = Get(ID_C_MENU)->checked; cfg.sounds = Get(ID_C_SOUNDS)->checked;
        cfg.msstyles = Get(ID_C_MSSTYLES)->checked; cfg.noThumbs = Get(ID_C_NOTHUMBS)->checked;
        cfg.xpSearch = Get(ID_C_XPSEARCH)->checked; cfg.wifiIcon = Get(ID_C_WIFI)->checked; cfg.xpExplorer = Get(ID_C_XPEXPLORER)->checked; cfg.tiling = Get(ID_C_TILING)->checked;
    }

    // -------------------------------------------------------------- disegno
    void TaskGroup(Graphics& g, float s, float y, float h, const std::wstring& title) {
        float x = 10 * s, w = 176 * s, hh = 25 * s;
        std::unique_ptr<GraphicsPath> hp(Luna::RoundRect(x, y, w, hh, 5 * s, true, false));
        LinearGradientBrush hb(PointF(x, 0), PointF(x + w, 0), Color(255, 255, 255, 255), Color(255, 0xC6, 0xD3, 0xF7));
        g.FillPath(&hb, hp.get());
        RECT tr{ (LONG)(x + 10 * s), (LONG)y, (LONG)(x + w - 8 * s), (LONG)(y + hh) };
        Luna::Text(g, title, tr, RGB(0x21, 0x5D, 0xC6), Luna::Font((int)std::lround(11 * s), FW_BOLD), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        // freccia "comprimi" (decorativa)
        float cx = x + w - 16 * s, cy = y + hh / 2, r = 7.5f * s;
        SolidBrush cb(Color(255, 255, 255, 255)); g.FillEllipse(&cb, cx - r, cy - r, 2 * r, 2 * r);
        Pen cp(Color(255, 0xB0, 0xBE, 0xE8), std::max(1.0f, s)); g.DrawEllipse(&cp, cx - r, cy - r, 2 * r, 2 * r);
        Pen ap(Color(255, 0x21, 0x5D, 0xC6), std::max(1.2f, 1.6f * s));
        for (int k = 0; k < 2; k++) { float yy = cy - 1.5f * s + k * 3.5f * s; PointF pts[] = { PointF(cx - 3 * s, yy + 2 * s), PointF(cx, yy - 1 * s), PointF(cx + 3 * s, yy + 2 * s) }; g.DrawLines(&ap, pts, 3); }
        SolidBrush body(Color(255, 0xD6, 0xDF, 0xF7)); g.FillRectangle(&body, RectF(x, y + hh, w, h));
        Pen bp(Color(255, 255, 255, 255), std::max(1.0f, s)); g.DrawRectangle(&bp, RectF(x, y + hh, w, h));
    }
    void PaintClient(Graphics& g, float s) override {
        RECT pane = Dev(RECT{ 0, 0, 196, ch });
        Color pc[] = { Color(255, 0x7B, 0xA2, 0xE7), Color(255, 0x63, 0x75, 0xD6) }; float pp[] = { 0, 1 };
        Luna::Gradient(g, RectF((REAL)pane.left, (REAL)pane.top, (REAL)(pane.right - pane.left), (REAL)(pane.bottom - pane.top)), pc, pp, 2);
        float oy = (float)pane.top;
        TaskGroup(g, s, oy + 12 * s, 136 * s, T(S_TASKS));
        float y2 = oy + 186 * s;
        HFONT f = Luna::Font((int)std::lround(11 * s)), fb = Luna::Font((int)std::lround(11 * s), FW_BOLD);
        std::wstring det = state + L"\n\n" + WinVerString();
        int mons = GetSystemMetrics(SM_CMONITORS);
        det += L"\n" + (mons == 1 ? std::wstring(T(S_MONITORS_1)) : Fmt(T(S_MONITORS_N), mons));
        SIZE ds = Luna::Measure(det, f, (int)(156 * s));
        TaskGroup(g, s, y2, ds.cy + 20 * s, T(S_DETAILS));
        RECT dr{ (LONG)(pane.left + 20 * s), (LONG)(y2 + 33 * s), (LONG)(pane.left + 178 * s), (LONG)(y2 + 33 * s + ds.cy + 4) };
        Luna::Text(g, det, dr, RGB(0, 0, 0), f, DT_LEFT | DT_WORDBREAK);
        float y3 = y2 + 25 * s + ds.cy + 20 * s + 16 * s;
        if (!conflicts.empty()) {
            std::wstring all; for (auto& c : conflicts) all += L"\x2022 " + c + L"\n";
            SIZE cs = Luna::Measure(all, Luna::Font((int)std::lround(10 * s)), (int)(156 * s));
            TaskGroup(g, s, y3, cs.cy + 18 * s, T(S_OTHER_APPS));
            RECT cr{ (LONG)(pane.left + 20 * s), (LONG)(y3 + 32 * s), (LONG)(pane.left + 178 * s), (LONG)(y3 + 32 * s + cs.cy + 4) };
            Luna::Text(g, all, cr, RGB(0x40, 0x30, 0x00), Luna::Font((int)std::lround(10 * s)), DT_LEFT | DT_WORDBREAK);
        }
        // logo (Nyxia o Windows XP) in basso a sinistra
        int ls = (int)std::lround(56 * s);
        Luna::DrawImg(g, Luna::Img(Logo::Name(), ls), pane.left + 70 * s, pane.bottom - ls - 50 * s, (REAL)ls, (REAL)ls, 0.9f);
        (void)fb;
    }
    void Thumb(Graphics& g, RECT d, float s, bool anim, bool sel) {
        int w = d.right - d.left, h = d.bottom - d.top;
        // cornice "monitor"
        SolidBrush fr(Color(255, 0x3A, 0x3A, 0x3A)); g.FillRectangle(&fr, Rect(d.left - (int)(3 * s), d.top - (int)(3 * s), w + (int)(6 * s), h + (int)(6 * s)));
        if (sel) { Pen sp(Color(255, 0x31, 0x6A, 0xC5), std::max(2.0f, 2 * s)); g.DrawRectangle(&sp, RectF(d.left - 5 * s, d.top - 5 * s, w + 10 * s, h + 10 * s)); }
        if (!anim) { Luna::DrawImg(g, Luna::ImgFile(Paths::Ui(L"mini_bliss.png"), w, h), (REAL)d.left, (REAL)d.top); return; }
        DrawAnim(g, d.left, d.top, w, h);
    }
    void DrawAnim(Graphics& g, int x0, int y0, int w, int h) {
        Luna::DrawImg(g, Luna::ImgFile(Paths::Ui(L"mini_sereno.png"), w, h), (REAL)x0, (REAL)y0);
        if (minis.empty()) {
            for (int i = 0; i < 6; i++) minis.push_back({ i, (float)(i * 0.19 - 0.1), 0.05f + 0.06f * (i % 3), 0.010f + 0.006f * (i % 3), 0.55f + 0.18f * (i % 3) });
        }
        float t = (GetTickCount64() - t0) / 1000.0f;
        Region old; g.GetClip(&old); g.SetClip(Rect(x0, y0, w, h), CombineModeIntersect);
        for (auto& m : minis) {
            Bitmap* src = Luna::ImgFile(Paths::Ui(Fmt(L"mini_nuvola_%d.png", m.img)));
            if (!src) continue;
            float cwf = src->GetWidth() * m.scale * w / 200.0f, chf = src->GetHeight() * m.scale * w / 200.0f;
            float x = std::fmod(m.x + t * m.speed, 1.3f) - 0.2f;
            Bitmap* sc = Luna::ImgFile(Paths::Ui(Fmt(L"mini_nuvola_%d.png", m.img)), (int)cwf, (int)chf);
            Luna::DrawImg(g, sc, x0 + x * w, y0 + m.y * h + 0.18f * h * (m.img % 2));
        }
        Luna::DrawImg(g, Luna::ImgFile(Paths::Ui(L"mini_prato.png"), w, h), (REAL)x0, (REAL)y0);
        g.SetClip(&old);
    }
    // ridisegna solo l'anteprima animata (leggerissimo)
    void AnimFrame() {
        if (!hwnd || IsIconic(hwnd) || !IsWindowVisible(hwnd)) return;
        RECT d = Dev(animThumb);
        int w = d.right - d.left, h = d.bottom - d.top;
        HDC dc = GetDC(hwnd), mem = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateCompatibleBitmap(dc, w, h); HGDIOBJ old = SelectObject(mem, bmp);
        { Graphics g(mem); g.SetPixelOffsetMode(PixelOffsetModeHalf); g.SetInterpolationMode(InterpolationModeBilinear); DrawAnim(g, 0, 0, w, h); }
        BitBlt(dc, d.left, d.top, w, h, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old); DeleteObject(bmp); DeleteDC(mem); ReleaseDC(hwnd, dc);
    }
    void OnTimer(UINT_PTR id) override { if (id == 1) AnimFrame(); }

    // -------------------------------------------------------------- azioni
    template <class F> bool RunWork(F fn) {
        std::atomic<bool> done{ false }; bool ok = false;
        std::thread th([&] { CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); ok = fn(); CoUninitialize(); done = true; });
        while (!done) { MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); } MsgWaitForMultipleObjects(0, nullptr, FALSE, 50, QS_ALLINPUT); }
        th.join();
        return ok;
    }
    void DoApply() {
        Collect();
        std::wstring msg = T(S_CONFIRM_APPLY);
        if (cfg.icons && !active) msg += T(S_CONFIRM_APPLY_UAC);
        if (cfg.msstyles) msg += T(S_CONFIRM_MSSTYLES);
        msg += T(S_CONTINUE);
        if (XpMessageBox(hwnd, T(S_BTN_APPLY), msg, cfg.msstyles ? 2 : 4, 2) != XPMB_YES) return;
        if (cfg.msstyles && Theme::MsstylesSupported() && !Theme::MsstylesReady()) {
            // sblocco mancante: si offre di avviarne l'installazione (installatore firmato accanto al programma, se c'e')
            if (XpMessageBox(hwnd, T(S_C_MSSTYLES), std::wstring(T(S_MSSTYLES_MISSING)) + L"\n\n" + T(S_MSSTYLES_OPEN), 2, 2) == XPMB_YES) {
                std::wstring local = DirName(Paths::Source) + L"\\Utilita\\windhawk_setup.exe";
                if (FileExists(local)) ShellExecuteW(hwnd, L"open", local.c_str(), nullptr, DirName(local).c_str(), SW_SHOWNORMAL);
                else ShellExecuteW(hwnd, L"open", L"https://windhawk.net", nullptr, nullptr, SW_SHOWNORMAL);
                ShellExecuteW(hwnd, L"open", L"https://windhawk.net/mods/uxtheme-hook", nullptr, nullptr, SW_SHOWNORMAL);
            }
        }
        ShowWindow(hwnd, SW_HIDE);
        Welcome::Show(T(S_WELCOME), T(S_W_APPLYING), false);
        std::wstring err; bool declined = false;
        Progress pr; pr.status = [](const std::wstring& s) { Welcome::SetStatus(s); };
        Config c = cfg;
        bool ok = RunWork([&] { return Theme::Apply(c, pr, err, declined); });
        Welcome::Hide();
        ShowWindow(hwnd, SW_SHOW); SetForegroundWindow(hwnd);
        Refresh();
        if (!ok) { XpMessageBox(hwnd, L"Nyxia XP", std::wstring(T(S_APPLY_FAIL)) + err, 3, 0); return; }
        std::wstring done = T(S_APPLIED_OK);
        if (declined) done += T(S_APPLIED_UACNOTE);
        done += L"\n\n" + std::wstring(T(S_MADEBY));
        XpMessageBox(hwnd, L"Nyxia XP", done, 5, 0);
    }
    void DoRestore(bool confirm = true) {
        if (confirm && XpMessageBox(hwnd, T(S_BTN_RESTORE), T(S_CONFIRM_RESTORE), 4, 2) != XPMB_YES) return;
        if (hwnd) ShowWindow(hwnd, SW_HIDE);
        Welcome::Show(T(S_GOODBYE), T(S_W_RESTORING), true);
        std::wstring err;
        Progress pr; pr.status = [](const std::wstring& s) { Welcome::SetStatus(s); };
        bool ok = RunWork([&] { return Theme::Restore(pr, err); });
        Welcome::Hide();
        if (hwnd) { ShowWindow(hwnd, SW_SHOW); SetForegroundWindow(hwnd); }
        Refresh();
        if (!ok) XpMessageBox(hwnd, L"Nyxia XP", err, 2, 0);
        else XpMessageBox(hwnd, L"Nyxia XP", T(S_RESTORED_OK), 5, 0);
    }
    void OnClick(Ctl* c) override {
        switch (c->id) {
        case ID_APPLY: case ID_L_APPLY: DoApply(); break;
        case ID_RESTORE: case ID_L_RESTORE: if (active) DoRestore(); break;
        case ID_L_FOLDER: ShellExecuteW(hwnd, L"open", Paths::Data.c_str(), nullptr, nullptr, SW_SHOWNORMAL); break;
        case ID_CLOSE: Close(); break;
        case ID_L_MADEBY: ShellExecuteW(hwnd, L"open", L"https://nyxia.it", nullptr, nullptr, SW_SHOWNORMAL); break;
        case ID_L_RISKS: XpMessageBox(hwnd, T(S_C_MSSTYLES), Theme::MsstylesSupported() ? T(S_MSSTYLES_RISKS) : T(S_MSSTYLES_BLOCKED), 2, 0); break;
        case ID_L_SCALE: {
            ScaleDlg d; d.c = cfg;
            d.Build();
            if (!d.Create(hwnd)) break;
            if (d.RunModal() == 1) {
                cfg.uiScale = d.c.uiScale; cfg.scaleCustom = d.c.scaleCustom;
                cfg.scaleFont = d.c.scaleFont; cfg.scaleBar = d.c.scaleBar; cfg.scaleIcons = d.c.scaleIcons; cfg.scaleStart = d.c.scaleStart;
                Collect();
                Theme::ApplyScaleNow(cfg);          // tema attivo: subito; altrimenti al prossimo "Applica"
            }
            break;
        }
        case ID_L_LOGO: {
            LogoDlg d; d.xp = cfg.logoXp;
            d.Build();
            if (!d.Create(hwnd)) break;
            if (d.RunModal() == 1) { cfg.logoXp = d.xp; Theme::SetLogo(cfg.logoXp); }
            else Logo::Use(cfg.logoXp);
            Get(ID_I_LOGO)->img = Logo::Name(); Get(ID_I_START)->img = Logo::Name();
            Invalidate();
            break;
        }
        case ID_C_XPSEARCH: if (c->checked) XpMessageBox(hwnd, T(S_C_XPSEARCH), T(S_XPSEARCH_INFO), 1, 0); break;
        case ID_C_TILING: if (c->checked) XpMessageBox(hwnd, T(S_C_TILING), T(S_TILING_INFO), 1, 0); break;
        case ID_C_XPEXPLORER: if (c->checked) XpMessageBox(hwnd, T(S_C_XPEXPLORER), T(S_XPEXPLORER_INFO), 1, 0); break;
        case ID_C_WIFI: if (c->checked) XpMessageBox(hwnd, T(S_C_WIFI), T(S_WIFI_INFO), 1, 0); break;
        case ID_C_NOTHUMBS: if (c->checked) XpMessageBox(hwnd, T(S_C_NOTHUMBS), T(S_NOTHUMBS_INFO), 1, 0); break;
        case ID_C_MSSTYLES: if (c->checked) XpMessageBox(hwnd, T(S_C_MSSTYLES), T(S_MSSTYLES_RISKS), 2, 0); break;
        }
    }
    void OnDestroyed() override { PostQuitMessage(0); }
};

int RunPanel(int mode) {
    bool startRestore = mode == 1;
    GfxInit();
    // automazione (/apply, /restore-now): non dipende dal pannello aperto, ma due operazioni non si sovrappongono mai
    bool automation = mode == 2 || mode == 3;
    HANDLE mx = CreateMutexW(nullptr, FALSE, automation ? L"NyxiaXP.Work" : L"NyxiaXP.Panel");
    if (automation) { if (mx) WaitForSingleObject(mx, 10 * 60 * 1000); }
    else if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND w = FindWindowW(L"NyxiaXP.Luna", T(S_APP_TITLE));
        if (w) { ShowWindow(w, SW_RESTORE); SetForegroundWindow(w); }
        return 0;
    }
    PanelWin p;
    p.cfg.Load(Paths::ConfigIni());
    Logo::Use(p.cfg.logoXp);
    bool active = Theme::IsActive();
    p.conflicts = Theme::DetectConflicts(p.cfg, !active);
    if (mode == 2 || mode == 3) {                     // automazione: nessuna conferma, esito nel registro e nel codice di uscita
        std::wstring err; bool declined = false; bool ok;
        Progress pr; pr.status = [](const std::wstring& s) { Welcome::SetStatus(s); };
        Welcome::Show(mode == 2 ? T(S_WELCOME) : T(S_GOODBYE), mode == 2 ? T(S_W_APPLYING) : T(S_W_RESTORING), mode == 3);
        ok = p.RunWork([&] { return mode == 2 ? Theme::Apply(p.cfg, pr, err, declined) : Theme::Restore(pr, err); });
        Welcome::Hide();
        Log(L"automazione %s: %s %s%s", mode == 2 ? L"applica" : L"ripristina", ok ? L"OK" : L"ERRORE", err.c_str(), declined ? L" (amministratore annullato)" : L"");
        return ok ? (declined ? 2 : 0) : 1;
    }
    if (startRestore) {
        if (!active) { XpMessageBox(nullptr, L"Nyxia XP", T(S_NOT_ACTIVE), 1, 0); return 0; }
        if (XpMessageBox(nullptr, T(S_BTN_RESTORE), T(S_CONFIRM_RESTORE), 4, 2) != XPMB_YES) return 0;
        p.DoRestore(false);
        return 0;
    }
    p.Build();
    if (!p.Create(nullptr)) return 1;
    p.Show(SW_SHOW);
    // annuncio Nyxia + crediti nello stesso momento in cui compare la finestra (thread a parte: il pannello resta usabile)
    std::thread([] { Welcome::ShowSplash(); }).detach();
    SetTimer(p.hwnd, 1, 50, nullptr);
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    CloseHandle(mx);
    return 0;
}
