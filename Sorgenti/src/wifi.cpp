// Nyxia XP - icona "Connessione rete senza fili" di Windows XP nell'area di notifica, con la finestra
// "Scegliere una rete senza fili" in stile XP. Usa le API Wi-Fi di Windows (wlanapi): le reti a cui ci si
// connette vengono salvate da Windows come sempre. Su un PC senza Wi-Fi l'icona non compare.
#include "luna.h"
#include "i18n.h"
#include <wlanapi.h>
#pragma comment(lib, "wlanapi.lib")

using namespace Gdiplus;

namespace XpWifi {

#define WM_WIFI_TRAY    (WM_APP + 1)
#define WM_WIFI_CHANGED (WM_APP + 2)

static HWND g_wnd = nullptr;
static HANDLE g_wlan = nullptr;
static GUID g_if{};
static NOTIFYICONDATAW g_nid{};
static HICON g_icoOn = nullptr, g_icoOff = nullptr;
static UINT WM_TASKBARCREATED_ = 0;
static bool g_added = false;

struct Net { std::wstring ssid, profile, auth; DOT11_SSID raw{}; int quality = 0; bool secure = false, connected = false, hasProfile = false, psk = false; DOT11_AUTH_ALGORITHM algo{}; DOT11_CIPHER_ALGORITHM cipher{}; };

static std::wstring SsidText(const DOT11_SSID& s) { return FromUtf8(std::string((const char*)s.ucSSID, std::min<ULONG>(s.uSSIDLength, 32))); }
static const wchar_t* Quality(int q) {
    static const Str Q[5] = { S_WF_Q1, S_WF_Q2, S_WF_Q3, S_WF_Q4, S_WF_Q5 };
    return T(Q[std::clamp(q / 20, 0, 4)]);
}
static bool Current(std::wstring& ssid, int& quality) {
    if (!g_wlan) return false;
    DWORD sz = 0; WLAN_CONNECTION_ATTRIBUTES* ca = nullptr; WLAN_OPCODE_VALUE_TYPE vt;
    if (WlanQueryInterface(g_wlan, &g_if, wlan_intf_opcode_current_connection, nullptr, &sz, (PVOID*)&ca, &vt) != ERROR_SUCCESS || !ca) return false;
    bool ok = ca->isState == wlan_interface_state_connected;
    if (ok) { ssid = SsidText(ca->wlanAssociationAttributes.dot11Ssid); quality = (int)ca->wlanAssociationAttributes.wlanSignalQuality; }
    WlanFreeMemory(ca);
    return ok;
}
static std::vector<Net> Networks() {
    std::vector<Net> out;
    WLAN_AVAILABLE_NETWORK_LIST* l = nullptr;
    if (!g_wlan || WlanGetAvailableNetworkList(g_wlan, &g_if, 0, nullptr, &l) != ERROR_SUCCESS || !l) return out;
    for (DWORD i = 0; i < l->dwNumberOfItems; i++) {
        auto& n = l->Network[i];
        if (!n.dot11Ssid.uSSIDLength) continue;
        Net x; x.raw = n.dot11Ssid; x.ssid = SsidText(n.dot11Ssid); x.quality = (int)n.wlanSignalQuality;
        x.secure = n.bSecurityEnabled != 0; x.connected = (n.dwFlags & WLAN_AVAILABLE_NETWORK_CONNECTED) != 0;
        x.hasProfile = (n.dwFlags & WLAN_AVAILABLE_NETWORK_HAS_PROFILE) != 0; x.profile = n.strProfileName;
        x.algo = n.dot11DefaultAuthAlgorithm; x.cipher = n.dot11DefaultCipherAlgorithm;
        switch ((int)n.dot11DefaultAuthAlgorithm) {
        case DOT11_AUTH_ALGO_RSNA_PSK: x.auth = L"WPA2"; x.psk = true; break;
        case DOT11_AUTH_ALGO_WPA_PSK: x.auth = L"WPA"; x.psk = true; break;
        case 9: x.auth = L"WPA3"; x.psk = true; break;                         // DOT11_AUTH_ALGO_WPA3_SAE
        case DOT11_AUTH_ALGO_RSNA: case DOT11_AUTH_ALGO_WPA: x.auth = L"802.1X"; break;
        default: x.auth = x.secure ? L"WEP" : L""; break;
        }
        // la stessa rete puo' comparire due volte (con e senza profilo): si tiene la voce migliore
        bool dup = false;
        for (auto& o : out) if (o.ssid == x.ssid) { dup = true; if (x.connected || (x.hasProfile && !o.hasProfile)) o = x; }
        if (!dup) out.push_back(x);
    }
    WlanFreeMemory(l);
    std::sort(out.begin(), out.end(), [](const Net& a, const Net& b) { return a.connected != b.connected ? a.connected : a.quality > b.quality; });
    return out;
}
static std::wstring XmlEsc(const std::wstring& s) {
    std::wstring o;
    for (wchar_t c : s) switch (c) { case L'&': o += L"&amp;"; break; case L'<': o += L"&lt;"; break; case L'>': o += L"&gt;"; break; case L'"': o += L"&quot;"; break; case L'\'': o += L"&apos;"; break; default: o += c; }
    return o;
}
// profilo per una rete nuova (come fa Windows quando ci si connette la prima volta)
static bool MakeProfile(const Net& n, const std::wstring& key, std::wstring& name) {
    std::wstring hex; for (ULONG i = 0; i < n.raw.uSSIDLength; i++) hex += Fmt(L"%02X", n.raw.ucSSID[i]);
    std::wstring auth, enc;
    if (!n.secure) { auth = L"open"; enc = L"none"; }
    else if (n.auth == L"WPA2") { auth = L"WPA2PSK"; enc = n.cipher == DOT11_CIPHER_ALGO_TKIP ? L"TKIP" : L"AES"; }
    else if (n.auth == L"WPA") { auth = L"WPAPSK"; enc = n.cipher == DOT11_CIPHER_ALGO_CCMP ? L"AES" : L"TKIP"; }
    else if (n.auth == L"WPA3") { auth = L"WPA3SAE"; enc = L"AES"; }
    else return false;
    name = n.ssid;
    std::wstring x = L"<?xml version=\"1.0\"?><WLANProfile xmlns=\"http://www.microsoft.com/networking/WLAN/profile/v1\"><name>" + XmlEsc(name) +
        L"</name><SSIDConfig><SSID><hex>" + hex + L"</hex><name>" + XmlEsc(n.ssid) + L"</name></SSID></SSIDConfig><connectionType>ESS</connectionType>"
        L"<connectionMode>auto</connectionMode><MSM><security><authEncryption><authentication>" + auth + L"</authentication><encryption>" + enc +
        L"</encryption><useOneX>false</useOneX></authEncryption>";
    if (n.secure) x += L"<sharedKey><keyType>passPhrase</keyType><protected>false</protected><keyMaterial>" + XmlEsc(key) + L"</keyMaterial></sharedKey>";
    x += L"</security></MSM></WLANProfile>";
    DWORD reason = 0;
    DWORD r = WlanSetProfile(g_wlan, &g_if, 0, x.c_str(), nullptr, TRUE, nullptr, &reason);
    SecureZeroMemory(&x[0], x.size() * sizeof(wchar_t));
    return r == ERROR_SUCCESS;
}
static bool Connect(const std::wstring& profile) {
    WLAN_CONNECTION_PARAMETERS p{};
    p.wlanConnectionMode = wlan_connection_mode_profile; p.strProfile = profile.c_str(); p.dot11BssType = dot11_BSS_type_any;
    return WlanConnect(g_wlan, &g_if, &p, nullptr) == ERROR_SUCCESS;
}

// ------------------------------------------------------------------ chiave di rete (finestra XP)
class KeyDlg : public LunaWindow {
public:
    HWND edit = nullptr; std::wstring key, prompt;
    void Build() {
        title = T(S_WF_TITLE); icon = L"rete_wifi"; cw = 380; ch = 150; taskbar = false; topmost = true;
        Ctl* p = Add(Ctl::Label, 0, 14, 12, 352, 44, prompt);
        (void)p;
        Ctl* ok = Add(Ctl::Button, 1, cw - 14 - 75 - 6 - 75, ch - 12 - 23, 75, 23, T(S_WF_CONNECT)); ok->isDefault = true;
        Add(Ctl::Button, 2, cw - 14 - 75, ch - 12 - 23, 75, 23, T(S_MB_CANCEL));
    }
    void Place() {
        RECT r = Dev(RECT{ 16, 66, cw - 16, 88 });
        SetWindowPos(edit, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER);
        SendMessageW(edit, WM_SETFONT, (WPARAM)Luna::Font((int)std::lround(12 * s)), TRUE);
    }
    void PaintClient(Graphics& g, float s) override {
        RECT e = Dev(RECT{ 14, 64, cw - 14, 90 });
        SolidBrush wb(Color(255, 255, 255, 255)); g.FillRectangle(&wb, (REAL)e.left, (REAL)e.top, (REAL)(e.right - e.left), (REAL)(e.bottom - e.top));
        Pen ep(Color(255, 0x7F, 0x9D, 0xB9), std::max(1.f, s)); g.DrawRectangle(&ep, (REAL)e.left, (REAL)e.top, (REAL)(e.right - e.left - 1), (REAL)(e.bottom - e.top - 1));
    }
    void OnDpiChanged() override { Place(); }
    static LRESULT CALLBACK EditProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR ref) {
        KeyDlg* d = (KeyDlg*)ref;
        if (m == WM_KEYDOWN && w == VK_RETURN) { d->Done(1); return 0; }
        if (m == WM_KEYDOWN && w == VK_ESCAPE) { d->Done(0); return 0; }
        if (m == WM_CHAR && (w == VK_RETURN || w == VK_ESCAPE)) return 0;
        return DefSubclassProc(h, m, w, l);
    }
    void Done(int r) {
        if (r == 1) {
            int n = GetWindowTextLengthW(edit); std::wstring t(n + 1, 0); GetWindowTextW(edit, &t[0], n + 1); t.resize(n); key = t;
            SecureZeroMemory(&t[0], t.size() * sizeof(wchar_t));
        }
        SetWindowTextW(edit, L"");
        EndModal(r);
    }
    void OnClick(Ctl* c) override { Done(c->id == 1 ? 1 : 0); }
    bool OnCloseRequest() override { Done(0); return false; }
};
static bool AskKey(HWND owner, const std::wstring& ssid, std::wstring& key) {
    KeyDlg d; d.prompt = Fmt(T(S_WF_PASS), ssid.c_str());
    d.Build();
    if (!d.Create(owner)) return false;
    d.edit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | ES_PASSWORD, 0, 0, 10, 10, d.hwnd, (HMENU)100, GetModuleHandleW(nullptr), nullptr);
    SetWindowSubclass(d.edit, KeyDlg::EditProc, 1, (DWORD_PTR)&d);
    d.Place(); SetFocus(d.edit);
    int r = d.RunModal();
    key = d.key; SecureZeroMemory(&d.key[0], d.key.size() * sizeof(wchar_t));
    return r == 1 && !key.empty();
}

// ------------------------------------------------------------------ "Scegliere una rete senza fili"
class NetWin : public LunaWindow {
public:
    std::vector<Net> nets; int sel = -1, scroll = 0;
    enum { ID_LIST = 10, ID_CONNECT, ID_REFRESH, ID_NETCONN };
    static constexpr int PANE = 190, ROWH = 64;
    RECT ListRect() const { return RECT{ PANE + 16, 74, cw - 16, ch - 46 }; }
    void Build() {
        title = T(S_WF_TITLE); icon = L"rete_wifi"; hasMin = true; cw = 700; ch = 480;
        ctls.clear();
        Ctl* l1 = Add(Ctl::Link, ID_REFRESH, 36, 50, 148, 16, T(S_WF_REFRESH)); l1->fmt = DT_LEFT | DT_SINGLELINE | DT_VCENTER;
        Ctl* l2 = Add(Ctl::Link, ID_NETCONN, 36, 72, 148, 16, T(S_WF_NETCONN)); l2->fmt = DT_LEFT | DT_SINGLELINE | DT_VCENTER;
        for (Ctl* l : { l1, l2 }) l->color = RGB(0x21, 0x5D, 0xC6);
        Ctl* i1 = Add(Ctl::Image, 0, 14, 49, 16, 16); i1->img = L"ripristina";
        Ctl* i2 = Add(Ctl::Image, 0, 14, 71, 16, 16); i2->img = L"rete_wifi";
        Ctl* h1 = Add(Ctl::Label, 0, PANE + 16, 10, cw - PANE - 32, 26, T(S_WF_CHOOSE)); h1->fontPx = 18; h1->bold = true; h1->color = RGB(0x00, 0x46, 0xD5); h1->fmt = DT_LEFT | DT_SINGLELINE;
        Add(Ctl::Label, 0, PANE + 16, 38, cw - PANE - 32, 30, T(S_WF_SUB));
        Ctl* list = Add(Ctl::Custom, ID_LIST, ListRect().left, ListRect().top, ListRect().right - ListRect().left, ListRect().bottom - ListRect().top);
        list->paint = [this](Graphics& g, RECT d, float s) { PaintList(g, d, s); };
        Ctl* b = Add(Ctl::Button, ID_CONNECT, cw - 16 - 100, ch - 36, 100, 25, T(S_WF_CONNECT)); b->isDefault = true;
        Reload(false);
    }
    void Reload(bool scan) {
        if (scan && g_wlan) WlanScan(g_wlan, &g_if, nullptr, nullptr, nullptr);
        std::wstring cur = sel >= 0 && sel < (int)nets.size() ? nets[sel].ssid : L"";
        nets = Networks(); sel = -1;
        for (int i = 0; i < (int)nets.size(); i++) if (nets[i].ssid == cur) sel = i;
        if (sel < 0 && !nets.empty()) sel = 0;
        UpdateButton(); Invalidate();
    }
    void UpdateButton() {
        Ctl* b = Get(ID_CONNECT); if (!b) return;
        b->enabled = sel >= 0;
        b->text = sel >= 0 && nets[sel].connected ? T(S_WF_DISCONNECT) : T(S_WF_CONNECT);
    }
    void PaintClient(Graphics& g, float s) override {
        RECT pane = Dev(RECT{ 0, 0, PANE, ch });
        Color pc[] = { Color(255, 0x7B, 0xA2, 0xE7), Color(255, 0x63, 0x75, 0xD6) }; float pp[] = { 0, 1 };
        Luna::Gradient(g, RectF((REAL)pane.left, (REAL)pane.top, (REAL)(pane.right - pane.left), (REAL)(pane.bottom - pane.top)), pc, pp, 2);
        float x = pane.left + 10 * s, y = pane.top + 12 * s, w = (PANE - 20) * s, hh = 25 * s;
        std::unique_ptr<GraphicsPath> hp(Luna::RoundRect(x, y, w, hh, 5 * s, true, false));
        LinearGradientBrush hb(PointF(x, 0), PointF(x + w, 0), Color(255, 255, 255, 255), Color(255, 0xC6, 0xD3, 0xF7)); g.FillPath(&hb, hp.get());
        RECT tr{ (LONG)(x + 10 * s), (LONG)y, (LONG)(x + w), (LONG)(y + hh) };
        Luna::Text(g, T(S_WF_TASKS), tr, RGB(0x21, 0x5D, 0xC6), Luna::Font((int)std::lround(11 * s), FW_BOLD), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        SolidBrush body(Color(255, 0xD6, 0xDF, 0xF7)); g.FillRectangle(&body, RectF(x, y + hh, w, 62 * s));
    }
    void Bars(Graphics& g, float x, float y, float s, int q) {
        int on = q >= 80 ? 5 : q >= 60 ? 4 : q >= 40 ? 3 : q >= 20 ? 2 : q > 0 ? 1 : 0;
        for (int i = 0; i < 5; i++) {
            float bw = 4 * s, bh = (4 + i * 3.5f) * s, bx = x + i * 6 * s, by = y + 18 * s - bh;
            SolidBrush br(i < on ? Color(255, 0x3C, 0xB3, 0x2E) : Color(255, 0xD4, 0xD0, 0xC8));
            g.FillRectangle(&br, bx, by, bw, bh);
            Pen pn(i < on ? Color(255, 0x1F, 0x7A, 0x17) : Color(255, 0xA0, 0xA0, 0xA0), 1); g.DrawRectangle(&pn, bx, by, bw, bh);
        }
    }
    void PaintList(Graphics& g, RECT d, float s) {
        float W = (float)(d.right - d.left), H = (float)(d.bottom - d.top);
        SolidBrush white(Color(255, 255, 255, 255)); g.FillRectangle(&white, (REAL)d.left, (REAL)d.top, W, H);
        Pen frame(Color(255, 0x7F, 0x9D, 0xB9), std::max(1.f, s)); g.DrawRectangle(&frame, (REAL)d.left, (REAL)d.top, W - 1, H - 1);
        HFONT fb = Luna::Font((int)std::lround(12 * s), FW_BOLD), f = Luna::Font((int)std::lround(11 * s));
        if (nets.empty()) {
            RECT tr{ (LONG)(d.left + 14 * s), (LONG)(d.top + 14 * s), d.right - 14, d.bottom - 14 };
            Luna::Text(g, T(S_WF_NONE), tr, RGB(0, 0, 0), f, DT_LEFT | DT_WORDBREAK); return;
        }
        Region old; g.GetClip(&old); g.SetClip(RectF((REAL)d.left + 1, (REAL)d.top + 1, W - 2, H - 2), CombineModeIntersect);
        float rh = ROWH * s; int is = (int)std::lround(40 * s);
        for (int i = scroll; i < (int)nets.size(); i++) {
            float y = d.top + 2 * s + (i - scroll) * rh; if (y > d.bottom) break;
            const Net& n = nets[i];
            if (i == sel) { SolidBrush sb(Color(255, 0xC1, 0xD2, 0xEE)); g.FillRectangle(&sb, d.left + 3 * s, y, W - 6 * s, rh - 2 * s); Pen sp(Color(255, 0x31, 0x6A, 0xC5), 1); g.DrawRectangle(&sp, d.left + 3 * s, y, W - 7 * s, rh - 3 * s); }
            Luna::DrawImg(g, Luna::Img(L"rete_wifi", is), d.left + 12 * s, y + (rh - is) / 2, (REAL)is, (REAL)is);
            RECT t1{ (LONG)(d.left + 64 * s), (LONG)(y + 8 * s), (LONG)(d.right - 120 * s), (LONG)(y + 28 * s) };
            Luna::Text(g, n.ssid, t1, RGB(0, 0, 0), fb, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            std::wstring sub = n.secure ? Fmt(T(S_WF_SECURE), n.auth.c_str()) : std::wstring(T(S_WF_OPEN));
            RECT t2{ (LONG)(d.left + 64 * s), (LONG)(y + 30 * s), (LONG)(d.right - 120 * s), (LONG)(y + 48 * s) };
            Luna::Text(g, sub, t2, RGB(0x40, 0x40, 0x40), f, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
            if (n.connected) {
                RECT t3{ (LONG)(d.right - 118 * s), (LONG)(y + 8 * s), (LONG)(d.right - 10 * s), (LONG)(y + 26 * s) };
                Luna::Text(g, std::wstring(L"\x2605 ") + T(S_WF_CONNECTED), t3, RGB(0x00, 0x46, 0xD5), fb, DT_RIGHT | DT_SINGLELINE);
            }
            Bars(g, d.right - 46 * s, y + 30 * s, s, n.quality);
            Pen sep(Color(255, 0xE6, 0xE6, 0xE6), 1); g.DrawLine(&sep, d.left + 8 * s, y + rh - 1, (REAL)d.right - 8 * s, y + rh - 1);
        }
        g.SetClip(&old);
    }
    void DoConnect() {
        if (sel < 0 || sel >= (int)nets.size()) return;
        Net n = nets[sel];
        if (n.connected) { WlanDisconnect(g_wlan, &g_if, nullptr); Sleep(400); Reload(false); return; }
        std::wstring profile = n.profile;
        if (!n.hasProfile || profile.empty()) {
            std::wstring key;
            bool ok = false;
            if (!n.secure) ok = MakeProfile(n, L"", profile);
            else if (n.psk && AskKey(hwnd, n.ssid, key)) { ok = MakeProfile(n, key, profile); SecureZeroMemory(&key[0], key.size() * sizeof(wchar_t)); }
            else if (!n.psk) { ShellExecuteW(hwnd, L"open", L"ms-availablenetworks:", nullptr, nullptr, SW_SHOWNORMAL); return; }   // reti aziendali (802.1X)
            else return;
            if (!ok) { XpMessageBox(hwnd, T(S_WF_TITLE), T(S_WF_FAIL), 3, 0); return; }
        }
        if (!Connect(profile)) XpMessageBox(hwnd, T(S_WF_TITLE), T(S_WF_FAIL), 3, 0);
        SetTimer(hwnd, 7, 2500, nullptr);
    }
    void OnTimer(UINT_PTR id) override { if (id == 7) { KillTimer(hwnd, 7); Reload(false); } }
    int RowAt(int yDev) { RECT l = Dev(ListRect()); float y = yDev - l.top - 2 * s; if (y < 0) return -1; int i = scroll + (int)(y / (ROWH * s)); return i < (int)nets.size() ? i : -1; }
    LRESULT OnMessage(UINT m, WPARAM w, LPARAM l, bool& handled) override {
        switch (m) {
        case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: {
            POINT p{ GET_X_LPARAM(l), GET_Y_LPARAM(l) }; RECT lr = Dev(ListRect());
            if (!PtInRect(&lr, p)) break;
            int i = RowAt(p.y); if (i >= 0) { sel = i; UpdateButton(); Invalidate(); if (m == WM_LBUTTONDBLCLK) DoConnect(); }
            handled = true; return 0; }
        case WM_MOUSEWHEEL: {
            int vis = std::max(1, (int)((ListRect().bottom - ListRect().top) / ROWH));
            scroll = std::clamp(scroll - GET_WHEEL_DELTA_WPARAM(w) / WHEEL_DELTA, 0, std::max(0, (int)nets.size() - vis));
            Invalidate(); handled = true; return 0; }
        }
        return 0;
    }
    void OnClick(Ctl* c) override {
        switch (c->id) {
        case ID_CONNECT: DoConnect(); break;
        case ID_REFRESH: Reload(true); SetTimer(hwnd, 7, 3000, nullptr); break;
        case ID_NETCONN: ShellExecuteW(hwnd, L"open", L"ncpa.cpl", nullptr, nullptr, SW_SHOWNORMAL); break;
        }
    }
    void OnDestroyed() override { hwnd = nullptr; }
};
static NetWin* g_netWin = nullptr;
static void ShowNetworks() {
    if (!g_netWin) g_netWin = new NetWin();
    if (g_netWin->hwnd && IsWindow(g_netWin->hwnd)) { g_netWin->Reload(true); ShowWindow(g_netWin->hwnd, SW_RESTORE); SetForegroundWindow(g_netWin->hwnd); return; }
    g_netWin->sel = -1; g_netWin->scroll = 0;
    g_netWin->Build();
    POINT pt; GetCursorPos(&pt);
    if (!g_netWin->Create(nullptr, CW_USEDEFAULT, CW_USEDEFAULT, MonitorFromPoint(pt, MONITOR_DEFAULTTOPRIMARY))) return;
    g_netWin->Show(SW_SHOW); SetForegroundWindow(g_netWin->hwnd);
    if (g_wlan) WlanScan(g_wlan, &g_if, nullptr, nullptr, nullptr);
    SetTimer(g_netWin->hwnd, 7, 3000, nullptr);
}

// ------------------------------------------------------------------ icona nell'area di notifica
static HICON MakeIcon(bool connected) {
    int sz = GetSystemMetrics(SM_CXSMICON);
    Bitmap bmp(sz, sz, PixelFormat32bppARGB);
    {
        Graphics g(&bmp); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.Clear(Color(0, 0, 0, 0));
        Luna::DrawImg(g, Luna::Img(L"rete_wifi", sz), 0, 0, (REAL)sz, (REAL)sz);
        if (!connected) {                                      // come in XP: piccola X rossa in basso a destra
            float r = sz * 0.42f, cx = sz - r / 2 - 0.5f, cy = sz - r / 2 - 0.5f;
            SolidBrush rb(Color(255, 0xD8, 0x2B, 0x1E)); g.FillEllipse(&rb, cx - r / 2, cy - r / 2, r, r);
            Pen wp(Color(255, 255, 255, 255), std::max(1.2f, sz / 12.f)); float q = r * 0.22f;
            g.DrawLine(&wp, cx - q, cy - q, cx + q, cy + q); g.DrawLine(&wp, cx + q, cy - q, cx - q, cy + q);
        }
    }
    HICON h = nullptr; bmp.GetHICON(&h); return h;
}
static void UpdateTray() {
    if (!g_wnd) return;
    std::wstring ssid; int q = 0;
    bool on = Current(ssid, q);
    g_nid.hIcon = on ? g_icoOn : g_icoOff;
    std::wstring tip = std::wstring(T(S_WF_TITLE)) + L"\n" + (on ? ssid + L"\n" + Fmt(T(S_WF_SIGNAL), Quality(q)) : std::wstring(T(S_WF_NOTCONN)));
    wcsncpy_s(g_nid.szTip, tip.c_str(), _TRUNCATE);
    Shell_NotifyIconW(g_added ? NIM_MODIFY : NIM_ADD, &g_nid);
    if (!g_added) { g_nid.uVersion = NOTIFYICON_VERSION_4; Shell_NotifyIconW(NIM_SETVERSION, &g_nid); g_added = true; }
}
static VOID WINAPI OnWlan(PWLAN_NOTIFICATION_DATA d, PVOID) {
    if (g_wnd && d) PostMessageW(g_wnd, WM_WIFI_CHANGED, 0, 0);
}
static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_TASKBARCREATED_ && WM_TASKBARCREATED_) { g_added = false; UpdateTray(); return 0; }
    switch (m) {
    case WM_WIFI_CHANGED: UpdateTray(); if (g_netWin && g_netWin->hwnd) SetTimer(g_netWin->hwnd, 7, 600, nullptr); return 0;
    case WM_TIMER: UpdateTray(); return 0;
    case WM_WIFI_TRAY: {
        UINT ev = LOWORD(l);
        if (ev == WM_LBUTTONUP || ev == NIN_SELECT || ev == NIN_KEYSELECT) ShowNetworks();
        else if (ev == WM_CONTEXTMENU || ev == WM_RBUTTONUP) {
            HMENU mn = CreatePopupMenu();
            AppendMenuW(mn, MF_STRING, 1, T(S_WF_VIEW)); AppendMenuW(mn, MF_STRING, 2, T(S_WF_NETCONN));
            SetMenuDefaultItem(mn, 1, FALSE);
            POINT p; GetCursorPos(&p); SetForegroundWindow(h);
            int c = TrackPopupMenu(mn, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, p.x, p.y, 0, h, nullptr);
            DestroyMenu(mn);
            if (c == 1) ShowNetworks(); else if (c == 2) ShellExecuteW(nullptr, L"open", L"ncpa.cpl", nullptr, nullptr, SW_SHOWNORMAL);
        }
        return 0; }
    }
    return DefWindowProcW(h, m, w, l);
}

void Start() {
    if (g_wnd) return;
    DWORD ver = 0;
    if (WlanOpenHandle(2, nullptr, &ver, &g_wlan) != ERROR_SUCCESS) { g_wlan = nullptr; return; }
    WLAN_INTERFACE_INFO_LIST* il = nullptr;
    bool have = WlanEnumInterfaces(g_wlan, nullptr, &il) == ERROR_SUCCESS && il && il->dwNumberOfItems > 0;
    if (have) g_if = il->InterfaceInfo[0].InterfaceGuid;
    if (il) WlanFreeMemory(il);
    if (!have) { WlanCloseHandle(g_wlan, nullptr); g_wlan = nullptr; Log(L"rete senza fili: nessuna scheda Wi-Fi, icona non mostrata"); return; }
    GfxInit();
    WM_TASKBARCREATED_ = RegisterWindowMessageW(L"TaskbarCreated");
    WNDCLASSEXW wc{ sizeof wc }; wc.lpfnWndProc = Proc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"NyxiaXP.Wifi";
    RegisterClassExW(&wc);
    g_wnd = CreateWindowExW(WS_EX_TOOLWINDOW, L"NyxiaXP.Wifi", L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    ChangeWindowMessageFilterEx(g_wnd, WM_TASKBARCREATED_, MSGFLT_ALLOW, nullptr);
    g_icoOn = MakeIcon(true); g_icoOff = MakeIcon(false);
    g_nid = NOTIFYICONDATAW{ sizeof g_nid };
    g_nid.hWnd = g_wnd; g_nid.uID = 2; g_nid.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE | NIF_SHOWTIP; g_nid.uCallbackMessage = WM_WIFI_TRAY;
    g_added = false;
    UpdateTray();
    WlanRegisterNotification(g_wlan, WLAN_NOTIFICATION_SOURCE_ACM | WLAN_NOTIFICATION_SOURCE_MSM, TRUE, OnWlan, nullptr, nullptr, nullptr);
    SetTimer(g_wnd, 1, 15000, nullptr);
    Log(L"rete senza fili XP: icona attiva");
}
void Stop() {
    if (g_wlan) { WlanRegisterNotification(g_wlan, WLAN_NOTIFICATION_SOURCE_NONE, TRUE, nullptr, nullptr, nullptr, nullptr); }
    if (g_netWin && g_netWin->hwnd) DestroyWindow(g_netWin->hwnd);
    if (g_added) { Shell_NotifyIconW(NIM_DELETE, &g_nid); g_added = false; }
    if (g_wnd) { DestroyWindow(g_wnd); g_wnd = nullptr; }
    if (g_icoOn) { DestroyIcon(g_icoOn); g_icoOn = nullptr; }
    if (g_icoOff) { DestroyIcon(g_icoOff); g_icoOff = nullptr; }
    if (g_wlan) { WlanCloseHandle(g_wlan, nullptr); g_wlan = nullptr; }
}

}   // namespace XpWifi
