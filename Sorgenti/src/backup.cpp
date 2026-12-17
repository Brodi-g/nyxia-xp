// Nyxia XP - backup e ripristino.
//
// Principio: NESSUNA modifica al sistema avviene senza aver prima salvato il valore originale.
// Ogni voce e' salvata una sola volta (la prima): riapplicare il tema non sovrascrive mai
// il backup di Windows 11 originale. Il file viene riscritto in modo atomico dopo ogni voce,
// cosi' anche un'interruzione a meta' (blackout, crash) resta ripristinabile.
//
// Formato (UTF-8, una voce per riga, campi separati da TAB):
//   A  modulo                                   -> modulo applicato
//   V  modulo radice sottochiave nome esiste tipo hex      -> valore di registro
//   K  modulo radice sottochiave esiste                    -> esistenza chiave
//   T  modulo radice sottochiave esiste hexAlbero          -> albero completo
//   F  modulo percorso esiste copia                        -> file
//   D  modulo percorso esiste                              -> cartella
//   M  modulo nome valore                                  -> dato vario
#include "nyx.h"

static const wchar_t* RootName(HKEY r) {
    if (r == HKEY_CURRENT_USER) return L"HKCU";
    if (r == HKEY_LOCAL_MACHINE) return L"HKLM";
    if (r == HKEY_CLASSES_ROOT) return L"HKCR";
    return L"HKU";
}
static HKEY RootOf(const std::wstring& s) {
    if (s == L"HKCU") return HKEY_CURRENT_USER;
    if (s == L"HKLM") return HKEY_LOCAL_MACHINE;
    if (s == L"HKCR") return HKEY_CLASSES_ROOT;
    return HKEY_USERS;
}

bool RegGetDword(HKEY root, const std::wstring& sub, const std::wstring& name, DWORD& out) {
    DWORD n = sizeof out, t;
    return RegGetValueW(root, sub.c_str(), name.empty() ? nullptr : name.c_str(), RRF_RT_REG_DWORD, &t, &out, &n) == ERROR_SUCCESS;
}
bool RegGetString(HKEY root, const std::wstring& sub, const std::wstring& name, std::wstring& out) {
    DWORD n = 0;
    if (RegGetValueW(root, sub.c_str(), name.empty() ? nullptr : name.c_str(), RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND, nullptr, nullptr, &n) != ERROR_SUCCESS) return false;
    std::wstring s(n / 2 + 1, L'\0');
    if (RegGetValueW(root, sub.c_str(), name.empty() ? nullptr : name.c_str(), RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND, nullptr, &s[0], &n) != ERROR_SUCCESS) return false;
    s.resize(wcslen(s.c_str())); out = s; return true;
}
bool RegGetBinary(HKEY root, const std::wstring& sub, const std::wstring& name, std::vector<BYTE>& out) {
    DWORD n = 0;
    if (RegGetValueW(root, sub.c_str(), name.c_str(), RRF_RT_REG_BINARY, nullptr, nullptr, &n) != ERROR_SUCCESS) return false;
    out.resize(n);
    return RegGetValueW(root, sub.c_str(), name.c_str(), RRF_RT_REG_BINARY, nullptr, out.data(), &n) == ERROR_SUCCESS;
}
bool RegKeyExists(HKEY root, const std::wstring& sub) {
    HKEY k; if (RegOpenKeyExW(root, sub.c_str(), 0, KEY_READ, &k) != ERROR_SUCCESS) return false;
    RegCloseKey(k); return true;
}

// ------------------------------------------------------------------ serializzazione alberi di registro
// albero -> stringa: righe "k\tpercorsoRelativo" e "v\tpercorso\tnome\ttipo\thex", unite da \x1e
static void DumpTree(HKEY k, const std::wstring& rel, std::wstring& out) {
    out += L"k\t" + rel + L"\x1e";
    DWORD nv = 0, maxName = 0, maxData = 0, ns = 0, maxSub = 0;
    RegQueryInfoKeyW(k, nullptr, nullptr, nullptr, &ns, &maxSub, nullptr, &nv, &maxName, &maxData, nullptr, nullptr);
    std::vector<wchar_t> name(maxName + 2); std::vector<BYTE> data(maxData + 2);
    for (DWORD i = 0; i < nv; i++) {
        DWORD nl = (DWORD)name.size(), dl = (DWORD)data.size(), t;
        if (RegEnumValueW(k, i, name.data(), &nl, nullptr, &t, data.data(), &dl) != ERROR_SUCCESS) continue;
        out += L"v\t" + rel + L"\t" + std::wstring(name.data(), nl) + L"\t" + std::to_wstring(t) + L"\t" + Hex(data.data(), dl) + L"\x1e";
    }
    std::vector<wchar_t> sub(maxSub + 2);
    for (DWORD i = 0; i < ns; i++) {
        DWORD sl = (DWORD)sub.size();
        if (RegEnumKeyExW(k, i, sub.data(), &sl, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) continue;
        std::wstring s(sub.data(), sl);
        HKEY c; if (RegOpenKeyExW(k, s.c_str(), 0, KEY_READ, &c) == ERROR_SUCCESS) { DumpTree(c, rel.empty() ? s : rel + L"\\" + s, out); RegCloseKey(c); }
    }
}
static std::vector<std::wstring> Split(const std::wstring& s, wchar_t sep) {
    std::vector<std::wstring> r; size_t a = 0;
    for (;;) { size_t b = s.find(sep, a); r.push_back(s.substr(a, b == std::wstring::npos ? std::wstring::npos : b - a)); if (b == std::wstring::npos) break; a = b + 1; }
    return r;
}
static void LoadTree(HKEY root, const std::wstring& sub, const std::wstring& dump) {
    for (auto& line : Split(dump, L'\x1e')) {
        if (line.empty()) continue;
        auto f = Split(line, L'\t');
        std::wstring path = f.size() > 1 && !f[1].empty() ? sub + L"\\" + f[1] : sub;
        HKEY k;
        if (RegCreateKeyExW(root, path.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &k, nullptr) != ERROR_SUCCESS) continue;
        if (f[0] == L"v" && f.size() >= 5) {
            auto d = Unhex(f[4]);
            RegSetValueExW(k, f[2].empty() ? nullptr : f[2].c_str(), 0, (DWORD)_wtoi(f[3].c_str()), d.empty() ? nullptr : d.data(), (DWORD)d.size());
        }
        RegCloseKey(k);
    }
}

// ------------------------------------------------------------------ archivio
namespace Backup {
struct Entry {
    wchar_t type;                 // A V K T F D M
    std::wstring module, root, sub, name, existed, vtype, data;
};
static std::vector<Entry> g_entries;
static std::wstring g_file;
static std::recursive_mutex g_mx;

std::wstring FilePath() { return g_file.empty() ? Paths::State + L"\\backup.dat" : g_file; }
void SetFilePath(const std::wstring& p) { g_file = p; }

static std::wstring Esc(const std::wstring& s) {
    std::wstring r; for (wchar_t c : s) { if (c == L'\\') r += L"\\\\"; else if (c == L'\t') r += L"\\t"; else if (c == L'\n') r += L"\\n"; else if (c == L'\r') r += L"\\r"; else r += c; } return r;
}
static std::wstring Unesc(const std::wstring& s) {
    std::wstring r; for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == L'\\' && i + 1 < s.size()) { wchar_t c = s[++i]; r += c == L't' ? L'\t' : c == L'n' ? L'\n' : c == L'r' ? L'\r' : c; }
        else r += s[i];
    } return r;
}

bool Load() {
    std::lock_guard<std::recursive_mutex> lk(g_mx);
    g_entries.clear();
    std::string raw = ReadFileA(FilePath());
    if (raw.empty()) return false;
    std::wstring all = FromUtf8(raw);
    for (auto& line : Split(all, L'\n')) {
        std::wstring l = line; if (!l.empty() && l.back() == L'\r') l.pop_back();
        if (l.size() < 3 || l[0] == L'#') continue;
        auto f = Split(l, L'\t');
        Entry e{}; e.type = f[0][0];
        auto at = [&](size_t i) { return i < f.size() ? Unesc(f[i]) : std::wstring(); };
        e.module = at(1);
        switch (e.type) {
        case 'A': break;
        case 'V': e.root = at(2); e.sub = at(3); e.name = at(4); e.existed = at(5); e.vtype = at(6); e.data = at(7); break;
        case 'K': e.root = at(2); e.sub = at(3); e.existed = at(4); break;
        case 'T': e.root = at(2); e.sub = at(3); e.existed = at(4); e.data = at(5); break;
        case 'F': e.sub = at(2); e.existed = at(3); e.data = at(4); break;
        case 'D': e.sub = at(2); e.existed = at(3); break;
        case 'M': e.name = at(2); e.data = at(3); break;
        default: continue;
        }
        g_entries.push_back(e);
    }
    return true;
}

bool Save() {
    std::lock_guard<std::recursive_mutex> lk(g_mx);
    std::wstring out = L"# Nyxia XP - backup delle impostazioni originali di Windows. NON MODIFICARE.\n";
    for (auto& e : g_entries) {
        std::wstring l(1, e.type); l += L"\t" + Esc(e.module);
        switch (e.type) {
        case 'V': l += L"\t" + e.root + L"\t" + Esc(e.sub) + L"\t" + Esc(e.name) + L"\t" + e.existed + L"\t" + e.vtype + L"\t" + e.data; break;
        case 'K': l += L"\t" + e.root + L"\t" + Esc(e.sub) + L"\t" + e.existed; break;
        case 'T': l += L"\t" + e.root + L"\t" + Esc(e.sub) + L"\t" + e.existed + L"\t" + Esc(e.data); break;
        case 'F': l += L"\t" + Esc(e.sub) + L"\t" + e.existed + L"\t" + Esc(e.data); break;
        case 'D': l += L"\t" + Esc(e.sub) + L"\t" + e.existed; break;
        case 'M': l += L"\t" + Esc(e.name) + L"\t" + Esc(e.data); break;
        }
        out += l + L"\n";
    }
    EnsureDir(DirName(FilePath()));
    return WriteFileA(FilePath(), ToUtf8(out));
}

bool Any() { std::lock_guard<std::recursive_mutex> lk(g_mx); return !g_entries.empty(); }

static Entry* Find(wchar_t t, const std::wstring& m, const std::wstring& root, const std::wstring& sub, const std::wstring& name) {
    for (auto& e : g_entries)
        if (e.type == t && e.module == m && !_wcsicmp(e.root.c_str(), root.c_str()) && !_wcsicmp(e.sub.c_str(), sub.c_str()) && !_wcsicmp(e.name.c_str(), name.c_str()))
            return &e;
    return nullptr;
}

bool Applied(const wchar_t* m) { std::lock_guard<std::recursive_mutex> lk(g_mx); return Find('A', m, L"", L"", L"") != nullptr; }
void SetApplied(const wchar_t* m, bool on) {
    std::lock_guard<std::recursive_mutex> lk(g_mx);
    if (on) { if (!Applied(m)) { Entry e{}; e.type = 'A'; e.module = m; g_entries.push_back(e); } }
    else g_entries.erase(std::remove_if(g_entries.begin(), g_entries.end(), [&](const Entry& e) { return e.type == 'A' && e.module == m; }), g_entries.end());
    Save();
}
std::vector<std::wstring> AppliedModules() {
    std::lock_guard<std::recursive_mutex> lk(g_mx);
    std::vector<std::wstring> r; for (auto& e : g_entries) if (e.type == 'A') r.push_back(e.module); return r;
}

void SaveValue(const wchar_t* m, HKEY root, const std::wstring& sub, const std::wstring& name) {
    std::lock_guard<std::recursive_mutex> lk(g_mx);
    if (Find('V', m, RootName(root), sub, name)) return;              // gia' salvato: mai sovrascrivere l'originale
    Entry e{}; e.type = 'V'; e.module = m; e.root = RootName(root); e.sub = sub; e.name = name;
    HKEY k = nullptr; DWORD t = 0, n = 0;
    if (RegOpenKeyExW(root, sub.c_str(), 0, KEY_READ, &k) == ERROR_SUCCESS &&
        RegQueryValueExW(k, name.empty() ? nullptr : name.c_str(), nullptr, &t, nullptr, &n) == ERROR_SUCCESS) {
        std::vector<BYTE> d(n + 2);
        RegQueryValueExW(k, name.empty() ? nullptr : name.c_str(), nullptr, &t, d.data(), &n);
        e.existed = L"1"; e.vtype = std::to_wstring(t); e.data = Hex(d.data(), n);
        RegCloseKey(k);
    } else {
        if (k) RegCloseKey(k);
        e.existed = L"0";
    }
    g_entries.push_back(e); Save();
}
void SaveKey(const wchar_t* m, HKEY root, const std::wstring& sub) {
    std::lock_guard<std::recursive_mutex> lk(g_mx);
    if (Find('K', m, RootName(root), sub, L"")) return;
    Entry e{}; e.type = 'K'; e.module = m; e.root = RootName(root); e.sub = sub; e.existed = RegKeyExists(root, sub) ? L"1" : L"0";
    g_entries.push_back(e); Save();
}
// nome reale (maiuscole/minuscole) di una chiave esistente, componente per componente
static std::wstring ActualPath(HKEY root, const std::wstring& sub) {
    std::wstring out; HKEY cur = root; bool own = false; size_t a = 0;
    while (a <= sub.size()) {
        size_t b = sub.find(L'\\', a); std::wstring part = sub.substr(a, b == std::wstring::npos ? std::wstring::npos : b - a);
        std::wstring real = part;
        DWORD i = 0; wchar_t name[256];
        for (;; i++) { DWORD n = 256; if (RegEnumKeyExW(cur, i, name, &n, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break; if (!_wcsicmp(name, part.c_str())) { real = name; break; } }
        out += (out.empty() ? L"" : L"\\") + real;
        HKEY next; if (RegOpenKeyExW(cur, real.c_str(), 0, KEY_READ, &next) != ERROR_SUCCESS) { out += b == std::wstring::npos ? L"" : sub.substr(b); if (own) RegCloseKey(cur); return out; }
        if (own) RegCloseKey(cur); cur = next; own = true;
        if (b == std::wstring::npos) break; a = b + 1;
    }
    if (own) RegCloseKey(cur);
    return out;
}
void SaveTree(const wchar_t* m, HKEY root, const std::wstring& subIn) {
    std::lock_guard<std::recursive_mutex> lk(g_mx);
    std::wstring sub = RegKeyExists(root, subIn) ? ActualPath(root, subIn) : subIn;
    if (Find('T', m, RootName(root), sub, L"")) return;
    Entry e{}; e.type = 'T'; e.module = m; e.root = RootName(root); e.sub = sub;
    HKEY k;
    if (RegOpenKeyExW(root, sub.c_str(), 0, KEY_READ, &k) == ERROR_SUCCESS) { e.existed = L"1"; DumpTree(k, L"", e.data); RegCloseKey(k); }
    else e.existed = L"0";
    g_entries.push_back(e); Save();
    ExportRegSafety(root, sub);
}
void SaveFile(const wchar_t* m, const std::wstring& path) {
    std::lock_guard<std::recursive_mutex> lk(g_mx);
    for (auto& x : g_entries) if (x.type == 'F' && x.module == m && !_wcsicmp(x.sub.c_str(), path.c_str())) return;
    Entry e{}; e.type = 'F'; e.module = m; e.sub = path; e.existed = FileExists(path) ? L"1" : L"0";
    if (e.existed == L"1") {
        std::wstring dir = DirName(FilePath()) + L"\\file";
        EnsureDir(dir);
        std::wstring copy = dir + L"\\" + std::to_wstring(GetTickCount64()) + L"_" + FileName(path);
        if (CopyFileW(path.c_str(), copy.c_str(), FALSE)) e.data = copy;
    }
    g_entries.push_back(e); Save();
}
void SaveDirExists(const wchar_t* m, const std::wstring& path) {
    std::lock_guard<std::recursive_mutex> lk(g_mx);
    for (auto& x : g_entries) if (x.type == 'D' && x.module == m && !_wcsicmp(x.sub.c_str(), path.c_str())) return;
    Entry e{}; e.type = 'D'; e.module = m; e.sub = path; e.existed = DirExists(path) ? L"1" : L"0";
    g_entries.push_back(e); Save();
}
void SetMisc(const wchar_t* m, const std::wstring& name, const std::wstring& val) {
    std::lock_guard<std::recursive_mutex> lk(g_mx);
    if (Entry* e = Find('M', m, L"", L"", name)) { e->data = val; Save(); return; }
    Entry e{}; e.type = 'M'; e.module = m; e.name = name; e.data = val; g_entries.push_back(e); Save();
}
std::wstring GetMisc(const wchar_t* m, const std::wstring& name, const std::wstring& def) {
    std::lock_guard<std::recursive_mutex> lk(g_mx);
    Entry* e = Find('M', m, L"", L"", name); return e ? e->data : def;
}
bool HasMisc(const wchar_t* m, const std::wstring& name) { std::lock_guard<std::recursive_mutex> lk(g_mx); return Find('M', m, L"", L"", name) != nullptr; }

static bool WriteValue(HKEY root, const std::wstring& sub, const std::wstring& name, DWORD type, const void* p, DWORD n) {
    HKEY k;
    LSTATUS s = RegCreateKeyExW(root, sub.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &k, nullptr);
    if (s != ERROR_SUCCESS) { Log(L"RegCreateKey %s fallita (%d)", sub.c_str(), s); return false; }
    s = RegSetValueExW(k, name.empty() ? nullptr : name.c_str(), 0, type, (const BYTE*)p, n);
    RegCloseKey(k);
    if (s != ERROR_SUCCESS) Log(L"RegSetValue %s\\%s fallita (%d)", sub.c_str(), name.c_str(), s);
    return s == ERROR_SUCCESS;
}
bool SetDword(const wchar_t* m, HKEY root, const std::wstring& sub, const std::wstring& name, DWORD v) {
    SaveValue(m, root, sub, name); return WriteValue(root, sub, name, REG_DWORD, &v, sizeof v);
}
bool SetString(const wchar_t* m, HKEY root, const std::wstring& sub, const std::wstring& name, const std::wstring& v, DWORD type) {
    SaveValue(m, root, sub, name); return WriteValue(root, sub, name, type, v.c_str(), (DWORD)((v.size() + 1) * sizeof(wchar_t)));
}
bool SetBinary(const wchar_t* m, HKEY root, const std::wstring& sub, const std::wstring& name, const void* p, DWORD n) {
    SaveValue(m, root, sub, name); return WriteValue(root, sub, name, REG_BINARY, p, n);
}
bool DeleteValue(const wchar_t* m, HKEY root, const std::wstring& sub, const std::wstring& name) {
    SaveValue(m, root, sub, name);
    HKEY k; if (RegOpenKeyExW(root, sub.c_str(), 0, KEY_SET_VALUE, &k) != ERROR_SUCCESS) return true;
    RegDeleteValueW(k, name.c_str()); RegCloseKey(k); return true;
}

void RestoreModule(const wchar_t* m) {
    std::lock_guard<std::recursive_mutex> lk(g_mx);
    // ordine inverso: l'ultima modifica viene annullata per prima
    for (auto it = g_entries.rbegin(); it != g_entries.rend(); ++it) {
        Entry& e = *it;
        if (e.module != m) continue;
        HKEY root = RootOf(e.root);
        switch (e.type) {
        case 'V':
            if (e.existed == L"1") { auto d = Unhex(e.data); WriteValue(root, e.sub, e.name, (DWORD)_wtoi(e.vtype.c_str()), d.empty() ? nullptr : d.data(), (DWORD)d.size()); }
            else { HKEY k; if (RegOpenKeyExW(root, e.sub.c_str(), 0, KEY_SET_VALUE, &k) == ERROR_SUCCESS) { RegDeleteValueW(k, e.name.empty() ? nullptr : e.name.c_str()); RegCloseKey(k); } }
            break;
        case 'K':
            if (e.existed == L"0") RegDeleteTreeW(root, e.sub.c_str()), RegDeleteKeyW(root, e.sub.c_str());
            break;
        case 'T':
            RegDeleteTreeW(root, e.sub.c_str()); RegDeleteKeyW(root, e.sub.c_str());
            if (e.existed == L"1") LoadTree(root, e.sub, e.data);
            break;
        case 'F':
            if (e.existed == L"1" && !e.data.empty() && FileExists(e.data)) { SetFileAttributesW(e.sub.c_str(), FILE_ATTRIBUTE_NORMAL); CopyFileW(e.data.c_str(), e.sub.c_str(), FALSE); }
            else if (e.existed == L"0") { SetFileAttributesW(e.sub.c_str(), FILE_ATTRIBUTE_NORMAL); DeleteFileW(e.sub.c_str()); }
            break;
        case 'D':
            if (e.existed == L"0" && DirExists(e.sub)) DeleteTree(e.sub);
            break;
        }
    }
}
void ForgetModule(const wchar_t* m) {
    std::lock_guard<std::recursive_mutex> lk(g_mx);
    g_entries.erase(std::remove_if(g_entries.begin(), g_entries.end(), [&](const Entry& e) { return e.module == m; }), g_entries.end());
    Save();
}

void ExportRegSafety(HKEY root, const std::wstring& sub) {
    if (!RegKeyExists(root, sub)) return;
    std::wstring dir = DirName(FilePath()) + L"\\reg_originali";
    EnsureDir(dir);
    std::wstring name = std::wstring(RootName(root)) + L"_" + sub;
    for (auto& c : name) if (c == L'\\' || c == L'/' || c == L':' || c == L' ' || c == L'{' || c == L'}') c = L'_';
    if (name.size() > 120) name = name.substr(0, 120);
    std::wstring file = dir + L"\\" + name + L".reg";
    if (FileExists(file)) return;          // una tantum: e' la fotografia dell'originale
    wchar_t sys[MAX_PATH]; GetSystemDirectoryW(sys, MAX_PATH);
    RunWait(std::wstring(sys) + L"\\reg.exe", L"export \"" + std::wstring(RootName(root)) + L"\\" + sub + L"\" \"" + file + L"\" /y", 15000);
}
}
