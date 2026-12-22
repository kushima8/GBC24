// GBC24 Viewer: 別名称 (セットごと) と名前の入力の決まり。main.cpp から #include する
//
// 保存先: GBC24Viewer_data/names.json (ini と同じ場所の下)
// {"app":"GBC24 Viewer","version":"1.0.0","current":"別名称なし","sets":[{"name":"別名称なし","aliases":{"0x011D":"戻る"}}]}

struct AliasSet {
    wstring                      name;
    std::map<uint16_t, wstring>  a; // キーコード → 別名称 (改行は \n)
};
static std::vector<AliasSet> g_sets;
static int                   g_curSet = 0;
static wchar_t               g_dataDir[MAX_PATH];

static void dataDirInit() {
    wcscpy(g_dataDir, g_ini);
    if (wchar_t *s = wcsrchr(g_dataDir, L'\\')) *s = 0;
    wcscat(g_dataDir, L"\\GBC24Viewer_data");
    CreateDirectoryW(g_dataDir, nullptr);
}

// ---- UTF-8 と JSON (自分で書いた形を読むだけの小さなもの)
static std::string toUtf8(const wstring &w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}
static wstring fromUtf8(const std::string &s) {
    if (s.empty()) return {};
    int     n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}
static std::string jsonStr(const wstring &w) { // 記号はすべて書き方を変えて (エスケープして) 書く
    std::string out = "\"";
    for (size_t i = 0; i < w.size(); i++) {
        wchar_t c = w[i];
        if (c == L'"') out += "\\\"";
        else if (c == L'\\') out += "\\\\";
        else if (c == L'\n') out += "\\n";
        else if (c < 0x20 || c == L'<' || c == L'>' || c == L'&') {
            char b[8];
            snprintf(b, 8, "\\u%04X", (unsigned)c);
            out += b;
        } else if (c >= 0xD800 && c <= 0xDBFF && i + 1 < w.size() && w[i + 1] >= 0xDC00 && w[i + 1] <= 0xDFFF) {
            out += toUtf8(w.substr(i, 2)); // 「𠮷」など 2 つで 1 文字のもの: 分けると化けるので一緒に直す
            i++;
        } else out += toUtf8(wstring(1, c));
    }
    return out + "\"";
}

struct JVal {
    enum T { Null, Str, Num, Obj, Arr } t = Null;
    wstring                                  s;
    double                                   n = 0;
    std::vector<std::pair<wstring, JVal>>    o;
    std::vector<JVal>                        a;
    const JVal *get(const wchar_t *k) const {
        for (auto &p : o)
            if (p.first == k) return &p.second;
        return nullptr;
    }
};
struct JParse {
    const wchar_t *p, *e;
    bool           ok = true;
    void ws() { while (p < e && (*p == L' ' || *p == L'\n' || *p == L'\r' || *p == L'\t')) p++; }
    wstring str() {
        wstring r;
        if (p >= e || *p != L'"') { ok = false; return r; }
        p++;
        while (p < e && *p != L'"') {
            if (*p == L'\\' && p + 1 < e) {
                p++;
                wchar_t c = *p++;
                if (c == L'n') r += L'\n';
                else if (c == L't') r += L'\t';
                else if (c == L'u' && p + 4 <= e) { r += (wchar_t)wcstol(wstring(p, 4).c_str(), nullptr, 16); p += 4; }
                else r += c;
            } else r += *p++;
        }
        if (p < e) p++;
        else ok = false;
        return r;
    }
    JVal val(int depth = 0) {
        JVal v;
        ws();
        if (p >= e || depth > 20) { ok = false; return v; }
        if (*p == L'"') { v.t = JVal::Str; v.s = str(); }
        else if (*p == L'{') {
            v.t = JVal::Obj;
            p++;
            ws();
            while (ok && p < e && *p != L'}') {
                wstring k = str();
                ws();
                if (p < e && *p == L':') p++;
                else { ok = false; break; }
                v.o.push_back({k, val(depth + 1)});
                ws();
                if (p < e && *p == L',') { p++; ws(); }
            }
            if (p < e) p++;
        } else if (*p == L'[') {
            v.t = JVal::Arr;
            p++;
            ws();
            while (ok && p < e && *p != L']') {
                v.a.push_back(val(depth + 1));
                ws();
                if (p < e && *p == L',') { p++; ws(); }
            }
            if (p < e) p++;
        } else if ((*p >= L'0' && *p <= L'9') || *p == L'-') {
            wchar_t *end;
            v.t = JVal::Num;
            v.n = wcstod(p, &end);
            if (end == p) ok = false; // 「-」だけなど数として読めない: 進まずに同じ所を読み続けないように止める
            else p = end;
        } else if (wcsncmp(p, L"true", 4) == 0) { v.t = JVal::Num; v.n = 1; p += 4; }
        else if (wcsncmp(p, L"false", 5) == 0) { v.t = JVal::Num; v.n = 0; p += 5; }
        else if (wcsncmp(p, L"null", 4) == 0) p += 4;
        else ok = false;
        return v;
    }
};

static bool readFileText(const wchar_t *path, wstring &out) {
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD       n = GetFileSize(h, nullptr), got = 0;
    std::string s(n, 0);
    bool        ok = n == 0 || ReadFile(h, &s[0], n, &got, nullptr);
    CloseHandle(h);
    if (!ok) return false;
    if (s.size() >= 3 && (uint8_t)s[0] == 0xEF) s = s.substr(3);
    out = fromUtf8(s);
    return true;
}
// 別名のファイルに書いてから入れ替える (途中で失敗しても前のファイルは壊れない)
static bool writeFileAtomic(const wchar_t *path, const std::string &data) {
    wstring tmp = wstring(path) + L".tmp";
    HANDLE  h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD w = 0;
    bool  ok = WriteFile(h, data.data(), (DWORD)data.size(), &w, nullptr) && w == data.size();
    ok = FlushFileBuffers(h) && ok;
    CloseHandle(h);
    if (!ok) { DeleteFileW(tmp.c_str()); return false; }
    return MoveFileExW(tmp.c_str(), path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}

static void notifySaveFailed(); // 保存できなかったときの知らせ (ウィンドウの所で作る)

static void saveNames() {
    std::string j = "{\n  \"app\": \"GBC24 Viewer\",\n  \"version\": \"1.0.0\",\n  \"current\": " + jsonStr(g_sets[g_curSet].name) + ",\n  \"sets\": [";
    for (size_t i = 0; i < g_sets.size(); i++) {
        j += (i ? ",\n" : "\n") + std::string("    {\"name\": ") + jsonStr(g_sets[i].name) + ", \"aliases\": {";
        bool first = true;
        for (auto &kv : g_sets[i].a) {
            char k[16];
            snprintf(k, 16, "0x%04X", kv.first);
            j += (first ? "" : ", ") + std::string("\"") + k + "\": " + jsonStr(kv.second);
            first = false;
        }
        j += "}}";
    }
    j += "\n  ]\n}\n";
    wchar_t path[MAX_PATH];
    swprintf(path, MAX_PATH, L"%ls\\names.json", g_dataDir);
    if (!writeFileAtomic(path, j)) notifySaveFailed();
}

static wstring cleanName(const wstring &s, int kind, wstring *err, bool trim = true); // 下で定義

static int g_cleaned = 0; // 読み込みで使えない文字を取り除いた別名称の数 (ログに件数だけ書く)
void        logError(const wchar_t *what);
static void loadNames() {
    g_sets.clear();
    g_cleaned = 0;
    wchar_t path[MAX_PATH];
    swprintf(path, MAX_PATH, L"%ls\\names.json", g_dataDir);
    wstring text;
    if (readFileText(path, text)) {
        JParse jp{text.c_str(), text.c_str() + text.size()};
        JVal   root = jp.val();
        const JVal *sets = root.get(L"sets");
        if (jp.ok && sets && sets->t == JVal::Arr) {
            for (auto &sv : sets->a) {
                AliasSet as;
                if (const JVal *n = sv.get(L"name")) as.name = cleanName(n->s, 2, nullptr);
                if (as.name.empty()) continue;
                if (const JVal *al = sv.get(L"aliases"))
                    for (auto &kv : al->o) {
                        uint16_t code = (uint16_t)wcstoul(kv.first.c_str(), nullptr, 16);
                        wstring  v = cleanName(kv.second.s, 1, nullptr); // 使えない文字は取り除いて読む
                        if (v != kv.second.s) g_cleaned++;
                        if (!v.empty()) as.a[code] = v;
                    }
                g_sets.push_back(as);
            }
            if (const JVal *cur = root.get(L"current"))
                for (size_t i = 0; i < g_sets.size(); i++)
                    if (g_sets[i].name == cur->s) g_curSet = (int)i;
        } else if (!text.empty()) {
            // 壊れていて読めない: 元のファイルは .bak を付けて残し、初めからにする
            wstring bak = wstring(path) + L".bak";
            MoveFileExW(path, bak.c_str(), MOVEFILE_REPLACE_EXISTING);
            logError(L"names.json が壊れていて読めないので、names.json.bak として残して初めからにしました");
            g_brokenFiles.push_back(L"names.json");
        }
    }
    if (g_cleaned) logError((L"names.json の別名称 " + std::to_wstring(g_cleaned) + L" 件から使えない文字を取り除きました").c_str());
    if (g_sets.empty()) {
        g_sets.push_back({L"別名称なし", {}}); // 最初からあるのは空のセット 1 つ
        g_curSet = 0;
    }
    g_curSet = std::clamp(g_curSet, 0, (int)g_sets.size() - 1);
}

static const wstring *aliasOf(uint16_t kc) {
    if (g_sets.empty()) return nullptr;
    auto it = g_sets[g_curSet].a.find(kc);
    return it == g_sets[g_curSet].a.end() ? nullptr : &it->second;
}

// ---- 名前に入れられない文字 (仕様書「使えない文字」)
// kind: 1 別名称 (改行 1 つまで) / 0 レイヤー名 / 2 セット名 / 3 記録の名前 / 4 メモ
static int nameLimit(int kind) { return kind == 2 ? 16 : (kind == 3 ? 20 : (kind == 4 ? 100 : 8)); }

static bool isEmojiCp(uint32_t cp) {
    return (cp >= 0x1F000 && cp <= 0x1FAFF) || cp == 0xFE0F || cp == 0x200D || cp == 0x20E3 || (cp >= 0x1F1E6 && cp <= 0x1F1FF);
}
// 1 文字ごとに、使えない理由を返す (使えるときは nullptr)
static const wchar_t *badChar(uint32_t cp, int kind) {
    if (cp >= 0xD800 && cp <= 0xDFFF) return L"使えない文字です（壊れた文字）"; // 対になっていないサロゲート
    if (isEmojiCp(cp)) return L"絵文字は使えません";
    if (cp == L'\n' && kind == 1) return nullptr;
    if (cp < 0x20 || (cp >= 0x7F && cp <= 0x9F)) return L"使えない文字です（制御文字）";
    if ((cp >= 0x200B && cp <= 0x200F) || (cp >= 0x2060 && cp <= 0x2064) || cp == 0xFEFF || cp == 0x00AD || cp == 0x180E || cp == 0x034F)
        return L"使えない文字です（見えない文字）";
    if ((cp >= 0x202A && cp <= 0x202E) || (cp >= 0x2066 && cp <= 0x2069) || cp == 0x061C) return L"使えない文字です（向きを変える文字）";
    if ((cp >= 0x0300 && cp <= 0x036F) || (cp >= 0x1AB0 && cp <= 0x1AFF) || (cp >= 0x1DC0 && cp <= 0x1DFF) || (cp >= 0x20D0 && cp <= 0x20FF) ||
        (cp >= 0xFE20 && cp <= 0xFE2F) || cp == 0x3099 || cp == 0x309A)
        return L"使えない文字です（重ねて書く印）";
    if ((cp >= 0xE000 && cp <= 0xF8FF) || cp >= 0xF0000) return L"使えない文字です（外字）";
    if (kind == 2 && wcschr(L"\\/:*?\"<>|", (wchar_t)cp)) return L"セット名には使えない文字です（早見表のファイル名に入るため）";
    return nullptr;
}

// 使えない文字を取り除き、先頭と末尾の空白を消す。err には最初に見つけた理由
static wstring cleanName(const wstring &s, int kind, wstring *err, bool trim) {
    wstring out;
    int     newlines = 0;
    for (size_t i = 0; i < s.size(); i++) {
        uint32_t cp = s[i];
        size_t   len = 1;
        if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < s.size() && s[i + 1] >= 0xDC00 && s[i + 1] <= 0xDFFF) { cp = 0x10000 + ((cp - 0xD800) << 10) + (s[i + 1] - 0xDC00); len = 2; }
        if (cp == L'\r') continue;
        const wchar_t *why = badChar(cp, kind);
        if (cp == L'\n' && kind == 1 && ++newlines > 1) why = L"2 行までです";
        if (why) {
            if (err && err->empty()) *err = why;
        } else out += s.substr(i, len);
        i += len - 1;
    }
    // 先頭と末尾の空白 (行ごと) を消す。セット名は末尾の「.」も
    auto trimS = [](wstring t) {
        size_t a = t.find_first_not_of(L" 　\t"), b = t.find_last_not_of(L" 　\t");
        return a == wstring::npos ? wstring() : t.substr(a, b - a + 1);
    };
    size_t nl = out.find(L'\n');
    if (!trim) {
    } else if (nl != wstring::npos) {
        wstring a = trimS(out.substr(0, nl)), b = trimS(out.substr(nl + 1));
        out = b.empty() ? a : (a.empty() ? b : a + L"\n" + b);
    } else out = trimS(out);
    if (kind == 2 && trim)
        while (!out.empty() && out.back() == L'.') out.pop_back();
    // 文字数 (全角も半角も 1 文字。改行は数えない)
    int n = 0;
    wstring cut;
    for (size_t i = 0; i < out.size(); i++) {
        if (out[i] != L'\n') {
            if (n == nameLimit(kind)) {
                if (err && err->empty()) *err = std::to_wstring(nameLimit(kind)) + L" 文字までです";
                break;
            }
            if (out[i] >= 0xD800 && out[i] <= 0xDBFF) { cut += out[i++]; }
            n++;
        }
        cut += out[i];
    }
    return cut;
}
static int nameLen(const wstring &s) {
    int n = 0;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == L'\n') continue;
        if (s[i] >= 0xD800 && s[i] <= 0xDBFF) i++;
        n++;
    }
    return n;
}
static wstring lowerOf(wstring s) {
    CharLowerBuffW(&s[0], (DWORD)s.size());
    return s;
}
// セット名がほかのセットと同じか (大文字と小文字だけの違いも同じとみなす)
static bool setNameTaken(const wstring &name, int except) {
    for (size_t i = 0; i < g_sets.size(); i++)
        if ((int)i != except && lowerOf(g_sets[i].name) == lowerOf(name)) return true;
    return false;
}
// 複製したときの名前: 「クリスタ用2」(あれば 3、4…。16 文字を超えるときは末尾を削る)
static wstring copyName(const wstring &base) {
    for (int n = 2; n < 1000; n++) {
        wstring num = std::to_wstring(n), b = base;
        while (nameLen(b) + (int)num.size() > 16 && !b.empty()) b.pop_back();
        wstring t = b + num;
        if (!setNameTaken(t, -1)) return t;
    }
    return base;
}
