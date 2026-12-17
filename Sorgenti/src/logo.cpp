// Nyxia XP - logo del pulsante start.
//
// Predefinito: il logo Nyxia con i colori di Windows XP (incluso nel programma).
// Facoltativo: il logo di Windows XP. E' un marchio Microsoft e non viene distribuito: l'utente sceglie
// un file SVG (oppure PNG/JPG) e qui viene adattato in automatico. Qualsiasi versione del logo, da
// qualsiasi fonte, esce identica: colori XP canonici, sfumatura, riflesso lucido, ombra e proporzioni.
//
// Sicurezza: il file scelto viene solo letto. Nessun riferimento esterno dell'SVG viene seguito
// (niente DTD, entita' esterne, immagini collegate o script), limiti di dimensione su file e pixel,
// e Direct2D/WIC (componenti di Windows) fanno il disegno e la decodifica.
#include "luna.h"
#include "i18n.h"
#include <d2d1_3.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <climits>
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "windowscodecs.lib")

using Microsoft::WRL::ComPtr;

namespace Logo {

static const int SIZES[] = { 16, 24, 32, 48, 64, 96 };
static std::atomic<int> g_pick{ 0 };          // 0 Nyxia, 1 Windows XP, 2 copia attiva "logo"

bool XpAvailable(const std::wstring& data) {
    for (int n : SIZES) if (!FileExists(data + Fmt(L"\\ui\\logo_xp_%d.png", n))) return false;
    return FileExists(data + L"\\retrobar\\start_logo_xp.png");
}
void Use(bool xp) {
    if (xp && XpAvailable(Paths::Data)) g_pick = 1;
    else g_pick = FileExists(Paths::Ui(L"logo_nyxia_32.png")) ? 0 : 2;
}
bool UsingXp() { return g_pick == 1; }
const wchar_t* Name() { static const wchar_t* n[] = { L"logo_nyxia", L"logo_xp", L"logo" }; return n[g_pick]; }
std::wstring StartFile(const std::wstring& data, bool xp) {
    if (xp && FileExists(data + L"\\retrobar\\start_logo_xp.png")) return L"start_logo_xp.png";
    if (FileExists(data + L"\\retrobar\\start_logo_nyxia.png")) return L"start_logo_nyxia.png";
    return L"start_logo.png";
}

// ==================================================================== immagine RGBA (0..1, alfa non premoltiplicato)
struct Img {
    int w = 0, h = 0;
    std::vector<float> p;
    void Reset(int W, int H) { w = W; h = H; p.assign((size_t)W * H * 4, 0.f); }
    float* At(int x, int y) { return &p[((size_t)y * w + x) * 4]; }
    const float* At(int x, int y) const { return &p[((size_t)y * w + x) * 4]; }
    float A(size_t i) const { return p[i * 4 + 3]; }
};

static bool Bounds(const Img& im, float thr, int& x0, int& y0, int& x1, int& y1) {
    x0 = im.w; y0 = im.h; x1 = -1; y1 = -1;
    for (int y = 0; y < im.h; y++) for (int x = 0; x < im.w; x++)
        if (im.At(x, y)[3] > thr) { x0 = std::min(x0, x); y0 = std::min(y0, y); x1 = std::max(x1, x); y1 = std::max(y1, y); }
    return x1 >= 0;
}
static Img Crop(const Img& im, int x0, int y0, int x1, int y1) {
    Img o; o.Reset(x1 - x0 + 1, y1 - y0 + 1);
    for (int y = 0; y < o.h; y++) memcpy(o.At(0, y), im.At(x0, y0 + y), sizeof(float) * 4 * o.w);
    return o;
}
static void FromPremultiplied(const BYTE* src, int w, int h, bool bgr, Img& out) {
    out.Reset(w, h);
    for (size_t i = 0; i < (size_t)w * h; i++) {
        const BYTE* q = src + i * 4; float a = q[3] / 255.f, *d = &out.p[i * 4];
        float r = q[bgr ? 2 : 0] / 255.f, g = q[1] / 255.f, b = q[bgr ? 0 : 2] / 255.f;
        if (a > 0) { r /= a; g /= a; b /= a; }
        d[0] = std::min(1.f, r); d[1] = std::min(1.f, g); d[2] = std::min(1.f, b); d[3] = a;
    }
}

// ==================================================================== lettura: immagini raster (WIC)
static bool LoadRaster(const std::wstring& file, Img& out) {
    ComPtr<IWICImagingFactory> wic;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) return false;
    ComPtr<IWICBitmapDecoder> dec;
    if (FAILED(wic->CreateDecoderFromFilename(file.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec))) return false;
    ComPtr<IWICBitmapFrameDecode> fr;
    if (FAILED(dec->GetFrame(0, &fr))) return false;
    UINT w = 0, h = 0; fr->GetSize(&w, &h);
    if (!w || !h || w > 16384 || h > 16384) return false;
    ComPtr<IWICFormatConverter> pm;
    wic->CreateFormatConverter(&pm);
    if (FAILED(pm->Initialize(fr.Get(), GUID_WICPixelFormat32bppPRGBA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return false;
    ComPtr<IWICBitmapSource> src = pm;
    const UINT M = 1024;
    UINT tw = w, th = h;
    if (std::max(w, h) > M) {
        double k = (double)M / std::max(w, h);
        tw = std::max(1u, (UINT)std::lround(w * k)); th = std::max(1u, (UINT)std::lround(h * k));
        ComPtr<IWICBitmapScaler> sc; wic->CreateBitmapScaler(&sc);
        if (FAILED(sc->Initialize(pm.Get(), tw, th, WICBitmapInterpolationModeFant))) return false;
        src = sc;
    }
    std::vector<BYTE> buf((size_t)tw * th * 4);
    if (FAILED(src->CopyPixels(nullptr, tw * 4, (UINT)buf.size(), buf.data()))) return false;
    FromPremultiplied(buf.data(), tw, th, false, out);
    return true;
}

// ==================================================================== lettura: SVG
// Direct2D legge un sottoinsieme di SVG. I file "da editor" (Illustrator, Inkscape, Figma, Wikimedia...)
// vengono prima riportati a una forma sicura e sempre leggibile.
static const size_t NPOS = std::string::npos;
static std::string LowerA(std::string s) { for (auto& c : s) c = (char)tolower((unsigned char)c); return s; }
static std::string TrimA(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == NPOS ? std::string() : s.substr(a, b - a + 1);
}
static void ReplaceAllA(std::string& s, const std::string& a, const std::string& b) {
    if (a.empty()) return;
    for (size_t p = 0; (p = s.find(a, p)) != NPOS; p += b.size()) s.replace(p, a.size(), b);
}
static bool IsSp(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

typedef std::vector<std::pair<std::string, std::string>> Decls;
struct CssRule { std::string tag, id; std::vector<std::string> cls; Decls decl; };
struct Attr { std::string name, value; char q; };      // valore cosi' com'e' nel file (gia' in forma XML)

static bool IsPresentation(const std::string& p) {
    static const char* P[] = { "fill", "fill-opacity", "fill-rule", "stroke", "stroke-width", "stroke-opacity", "stroke-linecap",
        "stroke-linejoin", "stroke-miterlimit", "stroke-dasharray", "stroke-dashoffset", "opacity", "display", "visibility",
        "stop-color", "stop-opacity", "clip-path", "clip-rule", "color", "overflow" };
    for (auto* x : P) if (p == x) return true;
    return false;
}
static Decls ParseDecl(const std::string& body) {
    Decls r;
    for (size_t i = 0; i < body.size();) {
        size_t e = body.find(';', i); if (e == NPOS) e = body.size();
        std::string d = body.substr(i, e - i); i = e + 1;
        size_t c = d.find(':'); if (c == NPOS) continue;
        std::string k = LowerA(TrimA(d.substr(0, c))), v = TrimA(d.substr(c + 1));
        size_t imp = LowerA(v).find("!important"); if (imp != NPOS) v = TrimA(v.substr(0, imp));
        if (IsPresentation(k) && !v.empty()) r.push_back({ k, v });
    }
    return r;
}
static void ParseCss(std::string css, std::vector<CssRule>& rules) {
    ReplaceAllA(css, "<![CDATA[", ""); ReplaceAllA(css, "]]>", "");
    for (size_t a; (a = css.find("/*")) != NPOS;) { size_t b = css.find("*/", a + 2); css.erase(a, b == NPOS ? NPOS : b + 2 - a); }
    for (size_t i = 0; i < css.size();) {
        size_t ob = css.find('{', i); if (ob == NPOS) break;
        std::string sel = TrimA(css.substr(i, ob - i));
        int depth = 1; size_t j = ob + 1;
        while (j < css.size() && depth) { if (css[j] == '{') depth++; else if (css[j] == '}') depth--; j++; }
        std::string body = css.substr(ob + 1, (depth ? j : j - 1) - (ob + 1));
        i = j;
        if (sel.empty() || sel[0] == '@') continue;                 // @media, @font-face...: ignorati
        Decls decl = ParseDecl(body); if (decl.empty()) continue;
        for (size_t s0 = 0; s0 <= sel.size();) {
            size_t s1 = sel.find(',', s0); if (s1 == NPOS) s1 = sel.size();
            std::string one = TrimA(sel.substr(s0, s1 - s0)); s0 = s1 + 1;
            if (one.empty() || one.find_first_of(" >+~:[*") != NPOS) continue;   // solo selettori semplici
            CssRule r; r.decl = decl;
            size_t k = one.find_first_of(".#"); r.tag = LowerA(one.substr(0, k));
            while (k != NPOS && k < one.size()) {
                size_t n = one.find_first_of(".#", k + 1);
                std::string part = one.substr(k + 1, (n == NPOS ? one.size() : n) - k - 1);
                if (one[k] == '.') r.cls.push_back(part); else r.id = part;
                k = n;
            }
            if (!r.tag.empty() || !r.id.empty() || !r.cls.empty()) rules.push_back(r);
        }
    }
}
// legge un tag di apertura che inizia in s[lt] == '<'
static bool ParseTag(const std::string& s, size_t lt, size_t& gt, std::string& name, std::vector<Attr>& at, bool& selfClose) {
    size_t i = lt + 1;
    while (i < s.size() && !IsSp(s[i]) && s[i] != '>' && s[i] != '/') i++;
    name = s.substr(lt + 1, i - lt - 1);
    while (i < s.size()) {
        while (i < s.size() && IsSp(s[i])) i++;
        if (i >= s.size()) break;
        if (s[i] == '>') { selfClose = false; gt = i; return true; }
        if (s[i] == '/' && i + 1 < s.size() && s[i + 1] == '>') { selfClose = true; gt = i + 1; return true; }
        size_t ns = i;
        while (i < s.size() && !IsSp(s[i]) && s[i] != '=' && s[i] != '>' && s[i] != '/') i++;
        std::string an = s.substr(ns, i - ns);
        if (an.empty()) { i++; continue; }
        while (i < s.size() && IsSp(s[i])) i++;
        if (i < s.size() && s[i] == '=') {
            i++; while (i < s.size() && IsSp(s[i])) i++;
            if (i < s.size() && (s[i] == '"' || s[i] == '\'')) {
                char q = s[i]; size_t e = s.find(q, i + 1); if (e == NPOS) return false;
                at.push_back({ an, s.substr(i + 1, e - i - 1), q }); i = e + 1;
            } else {
                size_t vs = i; while (i < s.size() && !IsSp(s[i]) && s[i] != '>') i++;
                at.push_back({ an, s.substr(vs, i - vs), '"' });
            }
        } else at.push_back({ an, "", 0 });
    }
    return false;
}
static size_t FindElement(const std::string& s, const std::string& tag, size_t from) {
    std::string open = "<" + tag;
    for (size_t p = from; (p = s.find(open, p)) != NPOS; p++) {
        char nx = p + open.size() < s.size() ? s[p + open.size()] : 0;
        if (IsSp(nx) || nx == '>' || nx == '/') return p;
    }
    return NPOS;
}
// toglie un elemento con il suo contenuto (facoltativamente lo passa a onInner)
static void RemoveElements(std::string& s, const std::string& tag, std::function<void(const std::string&)> onInner = nullptr) {
    for (size_t p = 0; (p = FindElement(s, tag, p)) != NPOS;) {
        size_t gt = s.find('>', p); if (gt == NPOS) { s.erase(p); return; }
        if (s[gt - 1] == '/') { s.erase(p, gt + 1 - p); continue; }
        size_t ce = s.find("</" + tag, gt);
        if (ce == NPOS) { s.erase(p); return; }
        if (onInner) onInner(s.substr(gt + 1, ce - gt - 1));
        size_t ce2 = s.find('>', ce);
        s.erase(p, (ce2 == NPOS ? s.size() : ce2 + 1) - p);
    }
}
static std::string CleanVal(std::string v) {
    for (const char* q : { "url(\"", "url('", "url(&quot;" }) ReplaceAllA(v, q, "url(");
    for (const char* q : { "\")", "')", "&quot;)" }) ReplaceAllA(v, q, ")");
    ReplaceAllA(v, "\"", "&quot;");
    return v;
}
static double ToPx(const std::string& v) {
    const char* b = v.c_str(); char* e = nullptr;
    double n = strtod(b, &e); if (e == b) return -1;
    std::string u = LowerA(TrimA(e));
    if (u.empty() || u == "px") return n;
    if (u == "pt") return n * 96 / 72; if (u == "pc") return n * 16; if (u == "in") return n * 96;
    if (u == "mm") return n * 96 / 25.4; if (u == "cm") return n * 96 / 2.54;
    return -1;                                       // %, em...: non utilizzabili
}
// gradienti "ereditati" (xlink:href, tipici di Inkscape): copia le tappe di colore nel gradiente che le usa
static void InheritStops(std::string& s) {
    struct G { size_t gtEnd; bool sc; std::string id, href, inner, tag; };
    std::vector<G> gs;
    for (const char* tn : { "linearGradient", "radialGradient" }) {
        for (size_t p = 0; (p = FindElement(s, tn, p)) != NPOS;) {
            size_t gt; std::string name; std::vector<Attr> at; bool sc = false;
            if (!ParseTag(s, p, gt, name, at, sc)) break;
            G g; g.gtEnd = gt + 1; g.sc = sc; g.tag = tn;
            for (auto& a : at) { std::string an = LowerA(a.name); if (an == "id") g.id = a.value; if (an == "href" || an == "xlink:href") g.href = TrimA(a.value); }
            if (!sc) { size_t ce = s.find(std::string("</") + tn, g.gtEnd); if (ce != NPOS) g.inner = s.substr(g.gtEnd, ce - g.gtEnd); }
            gs.push_back(g); p = gt + 1;
        }
    }
    std::map<std::string, size_t> byId;
    for (size_t k = 0; k < gs.size(); k++) if (!gs[k].id.empty()) byId[gs[k].id] = k;
    struct Edit { size_t pos, len; std::string txt; };
    std::vector<Edit> ed;
    for (size_t k = 0; k < gs.size(); k++) {
        if (gs[k].inner.find("<stop") != NPOS || gs[k].href.size() < 2) continue;
        std::string stops; size_t c = k;
        for (int d = 0; d < 10 && stops.empty(); d++) {
            if (gs[c].href.size() < 2 || gs[c].href[0] != '#') break;
            auto it = byId.find(gs[c].href.substr(1)); if (it == byId.end()) break;
            c = it->second;
            if (gs[c].inner.find("<stop") != NPOS) stops = gs[c].inner;
        }
        if (stops.empty()) continue;
        if (gs[k].sc) ed.push_back({ gs[k].gtEnd - 2, 2, ">" + stops + "</" + gs[k].tag + ">" });
        else ed.push_back({ gs[k].gtEnd, 0, stops });
    }
    std::sort(ed.begin(), ed.end(), [](const Edit& a, const Edit& b) { return a.pos > b.pos; });
    for (auto& e : ed) s.replace(e.pos, e.len, e.txt);
}
static std::string PrepareSvg(std::string s) {
    // codifica: tutto in UTF-8
    if (s.size() >= 2 && (BYTE)s[0] == 0x1F && (BYTE)s[1] == 0x8B) return "";               // .svgz compresso: non gestito
    if (s.size() >= 2 && ((BYTE)s[0] == 0xFF && (BYTE)s[1] == 0xFE || (BYTE)s[0] == 0xFE && (BYTE)s[1] == 0xFF)) {
        bool be = (BYTE)s[0] == 0xFE;
        std::wstring w; w.reserve(s.size() / 2);
        for (size_t i = 2; i + 1 < s.size(); i += 2) w.push_back(be ? (wchar_t)(((BYTE)s[i] << 8) | (BYTE)s[i + 1]) : (wchar_t)(((BYTE)s[i + 1] << 8) | (BYTE)s[i]));
        s = ToUtf8(w);
    } else if (s.size() >= 3 && (BYTE)s[0] == 0xEF && (BYTE)s[1] == 0xBB && (BYTE)s[2] == 0xBF) s.erase(0, 3);

    // DOCTYPE: via. Le sole entita' interne semplici (es. Illustrator: &ns_svg;) vengono sostituite, una volta.
    std::vector<std::pair<std::string, std::string>> ents;
    size_t dt = s.find("<!DOCTYPE");
    if (dt != NPOS) {
        size_t lb = s.find('[', dt), gt = s.find('>', dt), end;
        if (gt == NPOS) return "";
        if (lb != NPOS && lb < gt) {
            size_t rb = s.find("]>", lb); if (rb == NPOS) return "";
            end = rb + 2;
            std::string sub = s.substr(lb + 1, rb - lb - 1);
            for (size_t p = 0; (p = sub.find("<!ENTITY", p)) != NPOS;) {
                size_t e = sub.find('>', p); if (e == NPOS) break;
                std::string t = TrimA(sub.substr(p + 8, e - p - 8)); p = e + 1;
                if (t.empty() || t[0] == '%') continue;
                size_t sp = t.find_first_of(" \t\r\n"); if (sp == NPOS) continue;
                std::string nm = t.substr(0, sp), rest = TrimA(t.substr(sp));
                if (rest.size() < 2 || (rest[0] != '"' && rest[0] != '\'')) continue;          // SYSTEM/PUBLIC: mai seguite
                size_t q = rest.find(rest[0], 1); if (q == NPOS) continue;
                std::string val = rest.substr(1, q - 1);
                if (val.size() <= 1024 && val.find_first_of("&<%") == NPOS) ents.push_back({ "&" + nm + ";", val });
            }
        } else end = gt + 1;
        s.erase(dt, end - dt);
    }
    for (auto& e : ents) {
        size_t n = 0; for (size_t p = 0; (p = s.find(e.first, p)) != NPOS; p += e.first.size()) n++;
        if (s.size() + n * e.second.size() > (32u << 20)) return "";
        ReplaceAllA(s, e.first, e.second);
    }
    // CSS dei blocchi <style>; contenuti non grafici o non sicuri: via
    std::vector<CssRule> rules;
    RemoveElements(s, "style", [&](const std::string& css) { ParseCss(css, rules); });
    for (const char* t : { "script", "foreignObject", "metadata", "sodipodi:namedview" }) RemoveElements(s, t);

    // riscrittura dei tag: CSS -> attributi di presentazione, <switch>/<a> -> <g>, niente immagini esterne
    auto rename = [](const std::string& n) { std::string l = LowerA(n); return (l == "switch" || l == "a") ? std::string("g") : n; };
    std::string out; out.reserve(s.size() + s.size() / 4);
    bool rootDone = false;
    for (size_t i = 0; i < s.size();) {
        size_t lt = s.find('<', i);
        if (lt == NPOS) { out.append(s, i, NPOS); break; }
        out.append(s, i, lt - i);
        if (!s.compare(lt, 4, "<!--")) { size_t e = s.find("-->", lt + 4); i = e == NPOS ? s.size() : e + 3; continue; }
        if (!s.compare(lt, 9, "<![CDATA[")) { size_t e = s.find("]]>", lt); size_t st = e == NPOS ? s.size() : e + 3; out.append(s, lt, st - lt); i = st; continue; }
        if (!s.compare(lt, 2, "<?") || !s.compare(lt, 2, "<!")) { size_t e = s.find('>', lt); i = e == NPOS ? s.size() : e + 1; continue; }
        if (!s.compare(lt, 2, "</")) {
            size_t e = s.find('>', lt); if (e == NPOS) { i = s.size(); continue; }
            out += "</" + rename(TrimA(s.substr(lt + 2, e - lt - 2))) + ">"; i = e + 1; continue;
        }
        size_t gt; std::string name; std::vector<Attr> at; bool sc = false;
        if (!ParseTag(s, lt, gt, name, at, sc)) return "";
        i = gt + 1;
        std::string local = LowerA(name);
        std::string cls, id, style;
        std::vector<Attr> keep;
        for (auto& a : at) {
            std::string an = LowerA(a.name);
            if (!a.q) continue;                                            // attributo senza valore: XML non valido
            if (an == "class") { cls = a.value; continue; }
            if (an == "style") { style = a.value; continue; }
            if (an == "id") id = a.value;
            if ((an == "href" || an == "xlink:href") && local == "image" && LowerA(TrimA(a.value)).rfind("data:", 0) != 0) continue;
            keep.push_back(a);
        }
        auto setp = [&](const std::string& k, std::string v, bool fromCss) {
            if (fromCss) { ReplaceAllA(v, "&", "&amp;"); ReplaceAllA(v, "<", "&lt;"); }
            v = CleanVal(v);
            for (auto& a : keep) if (LowerA(a.name) == k) { a.value = v; a.q = '"'; return; }
            keep.push_back({ k, v, '"' });
        };
        if (!rules.empty()) {
            std::vector<std::string> classes;
            for (size_t a = 0; a < cls.size();) {
                size_t b = cls.find_first_of(" \t\r\n", a); if (b == NPOS) b = cls.size();
                if (b > a) classes.push_back(cls.substr(a, b - a));
                a = b + 1;
            }
            for (auto& r : rules) {
                if (!r.tag.empty() && r.tag != local) continue;
                if (!r.id.empty() && r.id != id) continue;
                bool ok = true;
                for (auto& c : r.cls) if (std::find(classes.begin(), classes.end(), c) == classes.end()) { ok = false; break; }
                if (ok) for (auto& d : r.decl) setp(d.first, d.second, true);
            }
        }
        for (auto& d : ParseDecl(style)) setp(d.first, d.second, false);
        if (local == "svg" && !rootDone) {
            rootDone = true;
            bool hasVb = false; double W = -1, H = -1;
            for (auto& a : keep) { std::string an = LowerA(a.name); if (an == "viewbox") hasVb = true; if (an == "width") W = ToPx(a.value); if (an == "height") H = ToPx(a.value); }
            keep.erase(std::remove_if(keep.begin(), keep.end(), [](const Attr& a) { std::string an = LowerA(a.name); return an == "width" || an == "height"; }), keep.end());
            if (!hasVb && W > 0 && H > 0) { char b[96]; sprintf_s(b, "0 0 %.4f %.4f", W, H); keep.push_back({ "viewBox", b, '"' }); }
        }
        out += "<" + rename(name);
        for (auto& a : keep) { out += ' '; out += a.name; out += '='; out += a.q; out += a.value; out += a.q; }
        out += sc ? "/>" : ">";
    }
    InheritStops(out);
    return out;
}

static bool RenderSvg(const std::string& xml, Img& out) {
    if (xml.empty()) return false;
    const UINT N = 1024;
    ComPtr<IWICImagingFactory> wic;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) return false;
    ComPtr<IWICBitmap> bmp;
    if (FAILED(wic->CreateBitmap(N, N, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bmp))) return false;
    ComPtr<ID2D1Factory1> f;
    D2D1_FACTORY_OPTIONS fo{};
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), &fo, (void**)f.GetAddressOf()))) return false;
    ComPtr<ID2D1RenderTarget> rt;
    D2D1_RENDER_TARGET_PROPERTIES rp = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.f, 96.f);
    if (FAILED(f->CreateWicBitmapRenderTarget(bmp.Get(), rp, &rt))) return false;
    ComPtr<ID2D1DeviceContext5> dc;
    if (FAILED(rt.As(&dc))) return false;
    ComPtr<IStream> st; st.Attach(SHCreateMemStream((const BYTE*)xml.data(), (UINT)xml.size()));
    if (!st) return false;
    ComPtr<ID2D1SvgDocument> doc;
    if (FAILED(dc->CreateSvgDocument(st.Get(), D2D1::SizeF((float)N, (float)N), &doc)) || !doc) return false;
    ComPtr<ID2D1SvgElement> root;
    doc->GetRoot(&root);
    if (!root) return false;
    D2D1_SVG_VIEWBOX vb{ 0, 0, (float)N, (float)N };
    if (!root->IsAttributeSpecified(L"viewBox") ||
        FAILED(root->GetAttributeValue(L"viewBox", D2D1_SVG_ATTRIBUTE_POD_TYPE_VIEWBOX, &vb, sizeof vb)) || vb.width <= 0 || vb.height <= 0)
        vb = D2D1_SVG_VIEWBOX{ 0, 0, (float)N, (float)N };
    D2D1_SVG_LENGTH full{ 100.f, D2D1_SVG_LENGTH_UNITS_PERCENTAGE };
    root->SetAttributeValue(L"width", full);
    root->SetAttributeValue(L"height", full);
    auto pass = [&](const D2D1_SVG_VIEWBOX& v, Img& im, float& sx, float& sy) -> bool {
        root->SetAttributeValue(L"viewBox", D2D1_SVG_ATTRIBUTE_POD_TYPE_VIEWBOX, &v, sizeof v);
        float asp = v.width / v.height;
        UINT vw = asp >= 1 ? N : std::max(1u, (UINT)std::lround(N * asp));
        UINT vh = asp >= 1 ? std::max(1u, (UINT)std::lround(N / asp)) : N;
        doc->SetViewportSize(D2D1::SizeF((float)vw, (float)vh));
        rt->BeginDraw();
        rt->Clear(D2D1::ColorF(0, 0, 0, 0));
        dc->DrawSvgDocument(doc.Get());
        if (FAILED(rt->EndDraw())) return false;
        std::vector<BYTE> buf((size_t)vw * vh * 4);
        WICRect rc{ 0, 0, (INT)vw, (INT)vh };
        if (FAILED(bmp->CopyPixels(&rc, vw * 4, (UINT)buf.size(), buf.data()))) return false;
        FromPremultiplied(buf.data(), vw, vh, true, im);
        sx = vw / v.width; sy = vh / v.height;
        return true;
    };
    // passo 1: ingombro reale del disegno; passo 2: inquadratura stretta (massima risoluzione sul logo)
    Img a; float sx, sy;
    if (!pass(vb, a, sx, sy)) return false;
    int x0, y0, x1, y1;
    if (!Bounds(a, 0.01f, x0, y0, x1, y1)) return false;
    float m = 0.015f * std::max(x1 - x0 + 1, y1 - y0 + 1);
    D2D1_SVG_VIEWBOX v2{ vb.x + (x0 - m) / sx, vb.y + (y0 - m) / sy, (x1 - x0 + 1 + 2 * m) / sx, (y1 - y0 + 1 + 2 * m) / sy };
    if (!pass(v2, out, sx, sy)) out = a;
    return true;
}

// ==================================================================== adattamento
// sfondo pieno (JPG, SVG con un rettangolo di fondo): diventa trasparente partendo dai bordi
static void RemoveFlatBackground(Img& im) {
    int W = im.w, H = im.h;
    // si guarda il contorno del disegno (non il bordo dell'immagine): un rettangolo di fondo puo' essere
    // circondato da un margine trasparente
    int X0, Y0, X1, Y1;
    if (!Bounds(im, 0.5f, X0, Y0, X1, Y1)) return;
    if (X1 - X0 > 8 && Y1 - Y0 > 8) { X0 += 2; Y0 += 2; X1 -= 2; Y1 -= 2; }     // oltre il bordo sfumato (antialias)
    std::vector<int> border;
    for (int x = X0; x <= X1; x++) { border.push_back(Y0 * W + x); if (Y1 > Y0) border.push_back(Y1 * W + x); }
    for (int y = Y0 + 1; y < Y1; y++) { border.push_back(y * W + X0); if (X1 > X0) border.push_back(y * W + X1); }
    double m[3] = { 0, 0, 0 }; int opaque = 0;
    for (int i : border) { const float* q = &im.p[(size_t)i * 4]; if (q[3] > 0.9f) { opaque++; for (int c = 0; c < 3; c++) m[c] += q[c]; } }
    if (opaque < (int)border.size() * 0.6) return;                    // lo sfondo e' gia' trasparente
    for (double& c : m) c /= opaque;
    auto dist = [&](const float* q) { double d = 0; for (int c = 0; c < 3; c++) d += (q[c] - m[c]) * (q[c] - m[c]); return std::sqrt(d); };
    int similar = 0;
    for (int i : border) if (im.p[(size_t)i * 4 + 3] > 0.9f && dist(&im.p[(size_t)i * 4]) < 0.1) similar++;
    if (similar < (int)border.size() * 0.6) return;                    // bordo non uniforme: nessuno sfondo da togliere
    std::vector<uint8_t> bg((size_t)W * H, 0);
    std::vector<int> st;
    auto take = [&](int j) { const float* q = &im.p[(size_t)j * 4]; return q[3] < 0.1f || dist(q) < 0.16; };
    for (int i : border) if (!bg[i] && take(i)) { bg[i] = 1; st.push_back(i); }
    while (!st.empty()) {
        int i = st.back(); st.pop_back();
        int x = i % W, y = i / W;
        const int nb[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
        for (auto& d : nb) {
            int nx = x + d[0], ny = y + d[1];
            if (nx < 0 || ny < 0 || nx >= W || ny >= H) continue;
            int j = ny * W + nx;
            if (!bg[j] && take(j)) { bg[j] = 1; st.push_back(j); }
        }
    }
    // se il "fondo" si porta via quasi tutto, era il logo stesso (es. quattro quadrati dello stesso colore): non toccare
    size_t opaqueAll = 0, opaqueBg = 0;
    for (size_t i = 0; i < bg.size(); i++) if (im.A(i) > 0.5f) { opaqueAll++; if (bg[i]) opaqueBg++; }
    if (opaqueAll - opaqueBg < opaqueAll * 0.03) return;
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        size_t i = (size_t)y * W + x;
        if (bg[i]) { im.p[i * 4 + 3] = 0; continue; }
        bool edge = (x > 0 && bg[i - 1]) || (x + 1 < W && bg[i + 1]) || (y > 0 && bg[i - W]) || (y + 1 < H && bg[i + W]);
        if (edge) { double d = dist(&im.p[i * 4]); if (d < 0.4) im.p[i * 4 + 3] *= (float)std::clamp((d - 0.16) / 0.24, 0.0, 1.0); }
    }
}

enum { K_RED = 0, K_GREEN = 1, K_BLUE = 2, K_YELLOW = 3 };
static void Hsv(const float* q, float& h, float& s, float& v) {
    float r = q[0], g = q[1], b = q[2], mx = std::max({ r, g, b }), mn = std::min({ r, g, b }), d = mx - mn;
    v = mx; s = mx > 0 ? d / mx : 0; h = 0;
    if (d > 1e-6f) {
        if (mx == r) h = 60 * std::fmod((g - b) / d, 6.f);
        else if (mx == g) h = 60 * ((b - r) / d + 2);
        else h = 60 * ((r - g) / d + 4);
        if (h < 0) h += 360;
    }
}
static int NearestPane(float h) {
    static const float HUE[4] = { 10, 100, 210, 50 };             // rosso, verde, blu, giallo (tinte del logo XP)
    int best = 0; float bd = 1e9f;
    for (int k = 0; k < 4; k++) { float d = std::fabs(h - HUE[k]); d = std::min(d, 360 - d); if (d < bd) { bd = d; best = k; } }
    return best;
}
// logo a colori: ogni pixel va al riquadro della tinta piu' vicina
static bool ClassifyByHue(const Img& im, std::vector<int8_t>& lab) {
    size_t n = (size_t)im.w * im.h; int opaque = 0, chroma = 0, cnt[4] = {};
    for (size_t i = 0; i < n; i++) {
        if (im.A(i) < 0.5f) continue;
        opaque++;
        float h, s, v; Hsv(&im.p[i * 4], h, s, v);
        if (s > 0.22f && v > 0.18f) { int k = NearestPane(h); lab[i] = (int8_t)k; cnt[k]++; chroma++; }
    }
    int classes = 0; for (int k = 0; k < 4; k++) if (cnt[k] > chroma * 0.04) classes++;
    return opaque > 0 && classes >= 3 && chroma >= opaque * 0.25;
}
// logo monocromatico (bianco, nero, blu...): i quattro riquadri si riconoscono dalla posizione
static void ClassifySpatial(const Img& im, std::vector<int8_t>& lab) {
    int W = im.w, H = im.h; size_t n = (size_t)W * H;
    std::vector<int> comp(n, -1);
    struct C { long long sx = 0, sy = 0; int size = 0; };
    std::vector<C> cs; int total = 0;
    std::vector<int> st;
    for (size_t s0 = 0; s0 < n; s0++) {
        if (comp[s0] >= 0 || im.A(s0) < 0.5f) continue;
        int id = (int)cs.size(); cs.push_back({});
        comp[s0] = id; st.push_back((int)s0);
        while (!st.empty()) {
            int i = st.back(); st.pop_back();
            int x = i % W, y = i / W;
            cs[id].sx += x; cs[id].sy += y; cs[id].size++; total++;
            const int nb[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
            for (auto& d : nb) {
                int nx = x + d[0], ny = y + d[1];
                if (nx < 0 || ny < 0 || nx >= W || ny >= H) continue;
                int j = ny * W + nx;
                if (comp[j] < 0 && im.A(j) >= 0.5f) { comp[j] = id; st.push_back(j); }
            }
        }
    }
    if (!total) return;
    std::vector<int> big;
    for (int k = 0; k < (int)cs.size(); k++) if (cs[k].size >= total * 0.015) big.push_back(k);
    std::sort(big.begin(), big.end(), [&](int a, int b) { return cs[a].size > cs[b].size; });
    static const int8_t QUAD[4] = { K_RED, K_GREEN, K_BLUE, K_YELLOW };   // in alto a sx, in alto a dx, in basso a sx, in basso a dx
    double gx = 0, gy = 0;
    std::map<int, int8_t> compPane;
    if (big.size() >= 4) {
        for (int k = 0; k < 4; k++) { gx += (double)cs[big[k]].sx / cs[big[k]].size / 4; gy += (double)cs[big[k]].sy / cs[big[k]].size / 4; }
        int used = 0;
        for (int k = 0; k < 4; k++) {
            double cx = (double)cs[big[k]].sx / cs[big[k]].size, cy = (double)cs[big[k]].sy / cs[big[k]].size;
            int q = (cy >= gy ? 2 : 0) + (cx >= gx ? 1 : 0);
            used |= 1 << q; compPane[big[k]] = QUAD[q];
        }
        if (used != 15) compPane.clear();                          // disposizione non a 2x2: si divide per quadranti
    } else {
        long long sx = 0, sy = 0; for (auto& c : cs) { sx += c.sx; sy += c.sy; }
        gx = (double)sx / total; gy = (double)sy / total;
    }
    for (size_t i = 0; i < n; i++) {
        if (comp[i] < 0) continue;
        auto it = compPane.find(comp[i]);
        if (it != compPane.end()) { lab[i] = it->second; continue; }
        int x = (int)(i % W), y = (int)(i / W);
        lab[i] = QUAD[(y >= gy ? 2 : 0) + (x >= gx ? 1 : 0)];
    }
}
// pulizia: maggioranza locale (sfumature di passaggio tra due tinte), buchi interni (riflessi bianchi), bordi sfumati
static void ModeFilter(std::vector<int8_t>& lab, int W, int H) {
    std::vector<int8_t> o = lab;
    for (int y = 1; y < H - 1; y++) for (int x = 1; x < W - 1; x++) {
        size_t i = (size_t)y * W + x; if (lab[i] < 0) continue;
        int c[4] = {};
        for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) { int8_t l = lab[i + dy * W + dx]; if (l >= 0) c[l]++; }
        int b = 0; for (int k = 1; k < 4; k++) if (c[k] > c[b]) b = k;
        if (c[b] >= 5) o[i] = (int8_t)b;
    }
    lab.swap(o);
}
static void FillHoles(std::vector<int8_t>& lab, const Img& im) {
    int W = im.w, H = im.h; size_t n = (size_t)W * H;
    std::vector<uint8_t> seen(n, 0);
    std::vector<int> st, pix;
    for (size_t s0 = 0; s0 < n; s0++) {
        if (seen[s0] || lab[s0] >= 0 || im.A(s0) < 0.25f) continue;
        bool outside = false; int hist[4] = {};
        pix.clear(); seen[s0] = 1; st.push_back((int)s0);
        while (!st.empty()) {
            int i = st.back(); st.pop_back(); pix.push_back(i);
            int x = i % W, y = i / W;
            const int nb[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
            for (auto& d : nb) {
                int nx = x + d[0], ny = y + d[1];
                if (nx < 0 || ny < 0 || nx >= W || ny >= H) { outside = true; continue; }
                int j = ny * W + nx;
                if (im.A(j) < 0.25f) { outside = true; continue; }
                if (lab[j] >= 0) { hist[lab[j]]++; continue; }
                if (!seen[j]) { seen[j] = 1; st.push_back(j); }
            }
        }
        if (outside) continue;                                      // fessure tra i riquadri, contorni: restano vuoti
        int b = 0; for (int k = 1; k < 4; k++) if (hist[k] > hist[b]) b = k;
        if (hist[b]) for (int i : pix) lab[i] = (int8_t)b;
    }
}
static void Fringe(std::vector<int8_t>& lab, const Img& im) {
    int W = im.w, H = im.h; std::vector<int8_t> o = lab;
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        size_t i = (size_t)y * W + x;
        if (lab[i] >= 0 || im.A(i) <= 0.02f || im.A(i) >= 0.5f) continue;
        for (int dy = -1; dy <= 1 && o[i] < 0; dy++) for (int dx = -1; dx <= 1; dx++) {
            int nx = x + dx, ny = y + dy;
            if (nx < 0 || ny < 0 || nx >= W || ny >= H) continue;
            int8_t l = lab[(size_t)ny * W + nx]; if (l >= 0) { o[i] = l; break; }
        }
    }
    lab.swap(o);
}
// colori XP canonici (gli stessi del logo Nyxia): chiaro in alto a sinistra -> scuro in basso a destra
static const float GRAD[4][3][3] = {
    { { 0xFF, 0x8A, 0x55 }, { 0xE8, 0x47, 0x1D }, { 0xB5, 0x30, 0x0C } },   // rosso
    { { 0xB7, 0xE6, 0x4A }, { 0x74, 0xBE, 0x24 }, { 0x3F, 0x8E, 0x14 } },   // verde
    { { 0x6C, 0xCB, 0xFF }, { 0x1C, 0x8D, 0xEB }, { 0x0A, 0x58, 0xB8 } },   // blu
    { { 0xFF, 0xE5, 0x7A }, { 0xFF, 0xBB, 0x1C }, { 0xE0, 0x91, 0x00 } },   // giallo
};
static bool Adapt(const Img& im, Img& out) {
    int W = im.w, H = im.h; size_t n = (size_t)W * H;
    std::vector<int8_t> lab(n, -1);
    if (ClassifyByHue(im, lab)) { ModeFilter(lab, W, H); ModeFilter(lab, W, H); FillHoles(lab, im); }
    else { std::fill(lab.begin(), lab.end(), (int8_t)-1); ClassifySpatial(im, lab); }
    Fringe(lab, im);
    size_t count = 0; int bx0[4], by0[4], bx1[4], by1[4];
    for (int k = 0; k < 4; k++) { bx0[k] = by0[k] = INT_MAX; bx1[k] = by1[k] = -1; }
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        int8_t l = lab[(size_t)y * W + x]; if (l < 0) continue;
        count++; bx0[l] = std::min(bx0[l], x); by0[l] = std::min(by0[l], y); bx1[l] = std::max(bx1[l], x); by1[l] = std::max(by1[l], y);
    }
    if (count < 200 || count < n / 500) return false;
    out.Reset(W, H);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        size_t i = (size_t)y * W + x; int8_t l = lab[i]; if (l < 0) continue;
        float u = (x + 0.5f - bx0[l]) / (bx1[l] - bx0[l] + 1), v = (y + 0.5f - by0[l]) / (by1[l] - by0[l] + 1);
        float t = std::clamp((u + v) / 2, 0.f, 1.f);
        const float* c0 = GRAD[l][t < 0.5f ? 0 : 1]; const float* c1 = GRAD[l][t < 0.5f ? 1 : 2];
        float f = t < 0.5f ? t * 2 : (t - 0.5f) * 2;
        float gl = v < 0.45f ? 0.55f + (0.12f - 0.55f) * (v / 0.45f) : v < 0.55f ? 0.12f * (1 - (v - 0.45f) / 0.1f) : 0.f;   // riflesso lucido
        float* d = out.At(x, y);
        for (int c = 0; c < 3; c++) { float col = (c0[c] + (c1[c] - c0[c]) * f) / 255.f; d[c] = col * (1 - gl) + gl; }
        d[3] = im.A(i);
    }
    return true;
}
// ombra morbida (come il logo Nyxia): blu scuro, 35%, spostata in basso a destra
static void BoxBlur(std::vector<float>& a, int W, int H, int r) {
    std::vector<float> t(a.size());
    for (int pass = 0; pass < 3; pass++) {
        for (int y = 0; y < H; y++) {
            const float* s = &a[(size_t)y * W]; float* d = &t[(size_t)y * W]; double acc = 0;
            for (int x = -r; x <= r; x++) acc += s[std::clamp(x, 0, W - 1)];
            for (int x = 0; x < W; x++) { d[x] = (float)(acc / (2 * r + 1)); acc += s[std::min(x + r + 1, W - 1)] - s[std::max(x - r, 0)]; }
        }
        for (int x = 0; x < W; x++) {
            double acc = 0;
            for (int y = -r; y <= r; y++) acc += t[(size_t)std::clamp(y, 0, H - 1) * W + x];
            for (int y = 0; y < H; y++) { a[(size_t)y * W + x] = (float)(acc / (2 * r + 1)); acc += t[(size_t)std::min(y + r + 1, H - 1) * W + x] - t[(size_t)std::max(y - r, 0) * W + x]; }
        }
    }
}
static Img WithShadow(const Img& logo) {
    int x0, y0, x1, y1;
    Bounds(logo, 0.004f, x0, y0, x1, y1);
    Img c = Crop(logo, x0, y0, x1, y1);
    float L = (float)std::max(c.w, c.h);
    int dx = (int)std::lround(0.016f * L), dy = (int)std::lround(0.027f * L), sig = std::max(1, (int)std::lround(0.021f * L));
    int pad = 3 * sig + std::max(dx, dy) + 2;
    int W = c.w + 2 * pad, H = c.h + 2 * pad;
    std::vector<float> sa((size_t)W * H, 0.f);
    for (int y = 0; y < c.h; y++) for (int x = 0; x < c.w; x++) sa[(size_t)(y + pad + dy) * W + x + pad + dx] = c.At(x, y)[3];
    BoxBlur(sa, W, H, sig);
    Img o; o.Reset(W, H);
    const float SC[3] = { 0x00 / 255.f, 0x1A / 255.f, 0x40 / 255.f };
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        float s = sa[(size_t)y * W + x] * 0.35f, la = 0; const float* lc = nullptr;
        int lx = x - pad, ly = y - pad;
        if (lx >= 0 && ly >= 0 && lx < c.w && ly < c.h) { lc = c.At(lx, ly); la = lc[3]; }
        float a = la + s * (1 - la); float* d = o.At(x, y);
        if (a <= 0) continue;
        for (int k = 0; k < 3; k++) d[k] = ((lc ? lc[k] * la : 0) + SC[k] * s * (1 - la)) / a;
        d[3] = a;
    }
    return o;
}

// ==================================================================== uscite (ridimensionamento di qualita' + PNG)
struct Tap { int i0; std::vector<float> w; };
static std::vector<Tap> Taps(int sn, int dn) {
    std::vector<Tap> t(dn);
    double sc = (double)sn / dn;
    for (int d = 0; d < dn; d++) {
        Tap& tp = t[d];
        if (sc >= 1) {                                            // riduzione: media per area
            double a = d * sc, b = (d + 1) * sc;
            int i0 = (int)std::floor(a), i1 = std::min(sn - 1, (int)std::ceil(b) - 1);
            tp.i0 = i0;
            for (int i = i0; i <= i1; i++) tp.w.push_back((float)std::max(0.0, std::min(b, i + 1.0) - std::max(a, (double)i)));
        } else {                                                  // ingrandimento: bilineare
            double c = (d + 0.5) * sc - 0.5; int i0 = (int)std::floor(c); float f = (float)(c - i0);
            if (i0 < 0) { tp.i0 = 0; tp.w = { 1 }; }
            else if (i0 >= sn - 1) { tp.i0 = sn - 1; tp.w = { 1 }; }
            else { tp.i0 = i0; tp.w = { 1 - f, f }; }
        }
        float sum = 0; for (float x : tp.w) sum += x;
        if (sum > 0) for (float& x : tp.w) x /= sum;
    }
    return t;
}
static Img Resample(const Img& s, int dw, int dh) {
    std::vector<float> pm(s.p.size());
    for (size_t i = 0; i < pm.size(); i += 4) { float a = s.p[i + 3]; pm[i] = s.p[i] * a; pm[i + 1] = s.p[i + 1] * a; pm[i + 2] = s.p[i + 2] * a; pm[i + 3] = a; }
    auto tx = Taps(s.w, dw), ty = Taps(s.h, dh);
    std::vector<float> mid((size_t)dw * s.h * 4, 0.f);
    for (int y = 0; y < s.h; y++) for (int x = 0; x < dw; x++) {
        float* d = &mid[((size_t)y * dw + x) * 4];
        for (size_t k = 0; k < tx[x].w.size(); k++) { const float* q = &pm[((size_t)y * s.w + tx[x].i0 + k) * 4]; for (int c = 0; c < 4; c++) d[c] += q[c] * tx[x].w[k]; }
    }
    Img o; o.Reset(dw, dh);
    for (int y = 0; y < dh; y++) for (int x = 0; x < dw; x++) {
        float acc[4] = {};
        for (size_t k = 0; k < ty[y].w.size(); k++) { const float* q = &mid[((size_t)(ty[y].i0 + k) * dw + x) * 4]; for (int c = 0; c < 4; c++) acc[c] += q[c] * ty[y].w[k]; }
        float* d = o.At(x, y);
        d[3] = std::min(1.f, acc[3]);
        if (acc[3] > 1e-6f) for (int c = 0; c < 3; c++) d[c] = std::min(1.f, acc[c] / acc[3]);
    }
    return o;
}
static Img Fit(const Img& im, int W, int H, float pad) {
    int x0, y0, x1, y1;
    Img o; o.Reset(W, H);
    if (!Bounds(im, 1 / 255.f, x0, y0, x1, y1)) return o;
    Img c = Crop(im, x0, y0, x1, y1);
    float k = std::min(W * (1 - 2 * pad) / c.w, H * (1 - 2 * pad) / c.h);
    int nw = std::max(1, (int)std::lround(c.w * k)), nh = std::max(1, (int)std::lround(c.h * k));
    Img r = Resample(c, nw, nh);
    int ox = (W - nw) / 2, oy = (H - nh) / 2;
    for (int y = 0; y < nh; y++) memcpy(o.At(ox, oy + y), r.At(0, y), sizeof(float) * 4 * nw);
    return o;
}
static bool SavePng(const std::wstring& path, const Img& im) {
    std::vector<BYTE> px((size_t)im.w * im.h * 4);
    for (size_t i = 0; i < (size_t)im.w * im.h; i++) {
        const float* q = &im.p[i * 4];
        px[i * 4 + 0] = (BYTE)std::lround(std::clamp(q[2], 0.f, 1.f) * 255);
        px[i * 4 + 1] = (BYTE)std::lround(std::clamp(q[1], 0.f, 1.f) * 255);
        px[i * 4 + 2] = (BYTE)std::lround(std::clamp(q[0], 0.f, 1.f) * 255);
        px[i * 4 + 3] = (BYTE)std::lround(std::clamp(q[3], 0.f, 1.f) * 255);
    }
    std::wstring tmp = path + L".tmp";
    bool ok = false;
    {
        ComPtr<IWICImagingFactory> wic;
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) return false;
        ComPtr<IWICStream> st; ComPtr<IWICBitmapEncoder> enc; ComPtr<IWICBitmapFrameEncode> fr; ComPtr<IPropertyBag2> props;
        WICPixelFormatGUID pf = GUID_WICPixelFormat32bppBGRA;
        ok = SUCCEEDED(wic->CreateStream(&st)) && SUCCEEDED(st->InitializeFromFilename(tmp.c_str(), GENERIC_WRITE)) &&
             SUCCEEDED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc)) && SUCCEEDED(enc->Initialize(st.Get(), WICBitmapEncoderNoCache)) &&
             SUCCEEDED(enc->CreateNewFrame(&fr, &props)) && SUCCEEDED(fr->Initialize(props.Get())) &&
             SUCCEEDED(fr->SetSize(im.w, im.h)) && SUCCEEDED(fr->SetPixelFormat(&pf)) && IsEqualGUID(pf, GUID_WICPixelFormat32bppBGRA) &&
             SUCCEEDED(fr->WritePixels(im.h, im.w * 4, (UINT)px.size(), px.data())) && SUCCEEDED(fr->Commit()) && SUCCEEDED(enc->Commit());
    }
    if (ok) ok = MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    if (!ok) DeleteFileW(tmp.c_str());
    return ok;
}

// cartelle dei dati da aggiornare: quella in uso, l'installazione e la cartella del programma scaricato
static std::vector<std::wstring> DataDirs() {
    std::vector<std::wstring> d;
    auto add = [&](const std::wstring& x) {
        if (x.size() < 4 || !DirExists(x + L"\\ui")) return;
        for (auto& e : d) if (!_wcsicmp(e.c_str(), x.c_str())) return;
        d.push_back(x);
    };
    add(Paths::Data);
    add(Paths::Source + L"\\Dati");
    add(Paths::Install + L"\\Dati");
    std::wstring orig = IniGet(Paths::ConfigIni(), L"Percorsi", L"Origine");
    if (!orig.empty()) add(orig + L"\\Dati");
    return d;
}

bool Import(const std::wstring& file, std::wstring& err, const std::wstring& onlyDir) {
    try {
        WIN32_FILE_ATTRIBUTE_DATA fa{};
        if (!GetFileAttributesExW(file.c_str(), GetFileExInfoStandard, &fa) || (fa.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
            fa.nFileSizeHigh || fa.nFileSizeLow > 32u * 1024 * 1024) { err = T(S_LOGO_E_READ); return false; }
        std::wstring ext = Lower(file.substr(file.find_last_of(L'.') == std::wstring::npos ? file.size() : file.find_last_of(L'.')));
        Img src;
        bool read = ext == L".svg" ? RenderSvg(PrepareSvg(ReadFileA(file)), src) : LoadRaster(file, src);
        if (!read || src.w < 8 || src.h < 8) { err = T(S_LOGO_E_READ); return false; }
        RemoveFlatBackground(src);
        Img logo;
        if (!Adapt(src, logo)) { err = T(S_LOGO_E_EMPTY); return false; }
        Img fin = WithShadow(logo);
        std::vector<std::pair<int, Img>> ui;
        for (int n : SIZES) ui.push_back({ n, Fit(fin, n, n, 0.04f) });
        Img start = Fit(fin, 75, 60, 0.02f);
        bool any = false;
        std::vector<std::wstring> dirs = DataDirs();
        if (!onlyDir.empty()) { EnsureDir(onlyDir + L"\\ui"); dirs = { onlyDir }; }      // prove: solo la cartella indicata
        for (auto& d : dirs) {
            bool ok = true;
            for (auto& u : ui) ok = SavePng(d + Fmt(L"\\ui\\logo_xp_%d.png", u.first), u.second) && ok;
            EnsureDir(d + L"\\retrobar");
            ok = SavePng(d + L"\\retrobar\\start_logo_xp.png", start) && ok;
            Log(L"logo: logo XP adattato in %s (%s)", d.c_str(), ok ? L"ok" : L"errore");
            any = any || ok;
        }
        Luna::FlushImages(L"logo_xp");
        if (!any) { err = T(S_LOGO_E_SAVE); return false; }
        return true;
    } catch (...) {
        err = T(S_LOGO_E_READ);
        return false;
    }
}

}   // namespace Logo
