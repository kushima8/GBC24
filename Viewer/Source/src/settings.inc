// GBC24 Viewer: 設定の画面 (仕様書「設定の画面」・デザイン案 E27)。main.cpp の wndProc の前で #include する
//
// 左に縦のタブ (表示 / 色 / レイヤーとキーの名前 / 光・ダイヤル・接続 / この EXE について など)、上にどちらのモードの設定を変えるか。
// 変えたらすぐ本体に反映して保存する (「適用」ボタンはない)。

// ---------------------------------------------------------------- ホットキー

static void toggleClickThru(HWND hwnd, bool fromUi = false); // main.cpp
static void saveMapNow();             // main.cpp
static void showGuide();              // popups.inc
extern const wchar_t *MANUAL_URL;
static unsigned g_hkFail = 0; // 登録できなかったホットキー (ほかのアプリが使っている)

static wstring vkName(UINT vk) {
    if (vk >= VK_F1 && vk <= VK_F24) return L"F" + std::to_wstring(vk - VK_F1 + 1);
    if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) return wstring(1, (wchar_t)vk);
    UINT sc = MapVirtualKeyW(vk, 0 /* MAPVK_VK_TO_VSC */);
    switch (vk) { // 拡張キー (矢印など) は印を付けないとテンキーの名前になる
        case VK_LEFT: case VK_RIGHT: case VK_UP: case VK_DOWN: case VK_PRIOR: case VK_NEXT: case VK_END: case VK_HOME:
        case VK_INSERT: case VK_DELETE: case VK_DIVIDE: case VK_NUMLOCK: sc |= 0x100; break;
    }
    wchar_t b[64] = {};
    if (GetKeyNameTextW((LONG)(sc << 16), b, 64) > 0) return b;
    wchar_t h[16];
    swprintf(h, 16, L"0x%02X", vk);
    return h;
}
static wstring hkText(int i) {
    const Common &c = g_set.c;
    if (!c.hkVk[i]) return L"なし";
    wstring s;
    if (c.hkMods[i] & MOD_CONTROL) s += L"Ctrl+";
    if (c.hkMods[i] & MOD_ALT) s += L"Alt+";
    if (c.hkMods[i] & MOD_SHIFT) s += L"Shift+";
    if (c.hkMods[i] & MOD_WIN) s += L"Win+";
    return s + vkName(c.hkVk[i]);
}
static void unregisterHotkeys(HWND hwnd) {
    for (int i = 0; i < 4; i++) UnregisterHotKey(hwnd, HK_MODE + i);
}
// 設定のホットキーを登録し直す。登録できなかったものを g_hkFail に入れる
static bool registerHotkeys(HWND hwnd) {
    unregisterHotkeys(hwnd);
    g_hkFail = 0;
    for (int i = 0; i < 4; i++) {
        if (!g_set.c.hkVk[i]) continue;
        if (!RegisterHotKey(hwnd, HK_MODE + i, g_set.c.hkMods[i] | 0x4000 /* MOD_NOREPEAT */, g_set.c.hkVk[i])) g_hkFail |= 1u << i;
    }
    return g_hkFail == 0;
}

// ---------------------------------------------------------------- Windows の起動時に起動

static const wchar_t *RUN_KEY = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static wstring autostartCmd() {
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    return L"\"" + wstring(exe) + L"\" --autostart";
}
static bool setAutostart(bool on) {
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, RUN_KEY, 0, nullptr, 0, KEY_SET_VALUE | KEY_QUERY_VALUE, nullptr, &k, nullptr) != ERROR_SUCCESS) return false;
    LONG r;
    if (on) {
        wstring c = autostartCmd();
        r = RegSetValueExW(k, L"GBC24Viewer", 0, REG_SZ, (const BYTE *)c.c_str(), (DWORD)((c.size() + 1) * sizeof(wchar_t)));
    } else {
        r = RegDeleteValueW(k, L"GBC24Viewer");
        if (r == ERROR_FILE_NOT_FOUND) r = ERROR_SUCCESS;
    }
    RegCloseKey(k);
    return r == ERROR_SUCCESS;
}
// EXE を動かしたときは登録の場所も合わせる
static void fixAutostart() {
    if (!g_set.c.autostart) return;
    wchar_t b[MAX_PATH * 2] = {};
    DWORD   n = sizeof(b);
    if (RegGetValueW(HKEY_CURRENT_USER, RUN_KEY, L"GBC24Viewer", RRF_RT_REG_SZ, nullptr, b, &n) != ERROR_SUCCESS || autostartCmd() != b)
        setAutostart(true);
}

static void notifySaveFailed() {
    logError(L"設定を保存できませんでした");
    notify(L"GBC24 Viewer：保存できませんでした", L"設定のフォルダに書き込めません。フォルダの場所と空き容量を確かめてください。", L"save");
}

// ---------------------------------------------------------------- 設定の画面

namespace st {

static HWND    wnd = nullptr, edit = nullptr;
static WNDPROC editOld = nullptr;
static HFONT   editFont = nullptr;
static HBRUSH  editBrush = nullptr;
enum { T_NORMAL, T_STREAM, T_COLOR, T_NAMES, T_MENU, T_MOTION, T_RECS, T_SHEET, T_STATS, T_ABOUT, TABN };
static int     tab = 0;          // タブ (T_*。0 通常モードの表示 / 1 配信モードの表示 / 2 色 …)
static int     em = 0;           // どちらのモードの設定を変えているか
static int     scroll = 0, contentH = 0;
static int     capture = -1;     // ホットキーを取り込み中の番号
static wstring msg;              // 下に出す知らせ (使えない文字など)
static bool    msgWarn = false;
static DWORD   msgAt = 0;
static float   S = 1;            // 画面の拡大率 (96 dpi = 1)
static unsigned lastSeq = 0;

// 色 (デザイン案 E27)
static const Color BG(255, 0x1B, 0x1C, 0x1F), PANEL(255, 0x24, 0x26, 0x2A), LINE(255, 0x3A, 0x3D, 0x42), TX(255, 0xDE, 0xE0, 0xE4),
    DM(255, 0x8D, 0x92, 0x9A), AC(255, 0xFF, 0xB0, 0x00), ON(255, 0x14, 0x14, 0x14), SEL(255, 0x33, 0x36, 0x3B);

// クリックできる所 (描くたびに作り直す)
struct Hit {
    RectF                 r;
    std::function<void()> fn;
    bool                  hand = true;
};
static std::vector<Hit> hits;
// メニューの並びを、つまみを持って上下に動かす
struct Grip { RectF r; int pos; };
static std::vector<Grip> grips;
static int   dragPos = -1, dragTo = -1;   // 持っている項目の元の位置と、今落とす位置
static float dragOff = 0, listTop = 0, listRowH = 1;

// 文字を入れる所
struct Field {
    RectF                               r;
    wstring                             text;
    int                                 kind;    // cleanName の kind
    std::function<void(const wstring &)> commit;
};
static Field   cur;              // 今入力している所
static bool    editing = false;
static wstring editKey;          // 入力している所の名前 (描き直しても同じ所か見分ける)

static void say(const wstring &s, bool warn) {
    msg = s;
    msgWarn = warn;
    msgAt = GetTickCount();
    if (wnd) InvalidateRect(wnd, nullptr, FALSE);
}

// 変えたあと: 保存して本体を描き直す。形が変わる設定なら本体の大きさも
static void changed(bool resize = false) {
    if (resize && em == g_set.mode) applySize(g_hwnd);
    SetTimer(g_hwnd, 7, 1000, nullptr); // 変えてから 1 秒後に ini へ保存 (続けて変えたときにまとめる)
    InvalidateRect(g_hwnd, nullptr, FALSE);
    if (wnd) InvalidateRect(wnd, nullptr, FALSE);
}

static void endEdit(bool commit);

static wstring toEdit(const wstring &s) { // \n → \r\n
    wstring o;
    for (wchar_t c : s) {
        if (c == L'\n') o += L"\r\n";
        else o += c;
    }
    return o;
}
static wstring fromEdit() {
    int     n = GetWindowTextLengthW(edit);
    wstring s(n + 1, 0);
    GetWindowTextW(edit, &s[0], n + 1);
    s.resize(n);
    wstring o;
    for (wchar_t c : s)
        if (c != L'\r') o += c;
    return o;
}

static LRESULT CALLBACK editProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_KEYDOWN && wp == VK_RETURN) {
        if ((GetKeyState(VK_SHIFT) & 0x8000) && cur.kind == 1) { // Shift+Enter で 2 行目へ (改行は 1 つまで)
            if (fromEdit().find(L'\n') == wstring::npos) SendMessageW(h, EM_REPLACESEL, TRUE, (LPARAM)L"\r\n");
            else say(L"2 行までです", true);
        } else endEdit(true);
        return 0;
    }
    if (m == WM_KEYDOWN && wp == VK_ESCAPE) { endEdit(false); return 0; }
    if (m == WM_KEYDOWN && wp == VK_TAB) { endEdit(true); return 0; }
    if (m == WM_CHAR && (wp == L'\r' || wp == L'\n' || wp == 27 || wp == L'\t')) return 0; // Enter と Esc の音を出さない
    if (m == WM_KILLFOCUS) {
        LRESULT r = CallWindowProcW(editOld, h, m, wp, lp);
        if (editing) PostMessageW(wnd, WM_APP + 7, 0, 0); // 外をクリックしたら確定
        return r;
    }
    return CallWindowProcW(editOld, h, m, wp, lp);
}

static void beginEdit(const wstring &key, const Field &f) {
    if (editing) endEdit(true);
    cur = f;
    editKey = key;
    editing = true;
    bool multi = f.kind == 1;
    if (!edit) {
        edit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL | ES_AUTOVSCROLL | ES_MULTILINE | ES_WANTRETURN, 0, 0, 10, 10, wnd, (HMENU)50, GetModuleHandleW(nullptr), nullptr);
        editOld = (WNDPROC)SetWindowLongPtrW(edit, GWLP_WNDPROC, (LONG_PTR)editProc);
    }
    if (editFont) DeleteObject(editFont);
    editFont = CreateFontW(-(int)(15 * S), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Yu Gothic UI");
    SendMessageW(edit, WM_SETFONT, (WPARAM)editFont, TRUE);
    int pad = (int)(6 * S);
    int hgt = multi ? (int)(f.r.Height) : (int)(22 * S);
    MoveWindow(edit, (int)f.r.X + pad, (int)(f.r.Y + (f.r.Height - hgt) / 2), (int)f.r.Width - 2 * pad, hgt, TRUE);
    SetWindowTextW(edit, toEdit(f.text).c_str());
    SendMessageW(edit, EM_SETSEL, 0, -1);
    ShowWindow(edit, SW_SHOW);
    SetFocus(edit);
    if (multi) say(L"Shift+Enter で 2 行目に。Enter で決定、Esc でやめる", false);
    InvalidateRect(wnd, nullptr, FALSE);
}

static void endEdit(bool commit) {
    if (!editing) return;
    editing = false;
    wstring t = fromEdit();
    ShowWindow(edit, SW_HIDE);
    SetFocus(wnd);
    if (commit) {
        wstring err;
        wstring c = cleanName(t, cur.kind, &err);
        if (!err.empty()) say(err, true);
        cur.commit(c);
    }
    InvalidateRect(wnd, nullptr, FALSE);
}

// 入力中: 使えない文字はその場で取り除いて、理由を下に出す
static void onEditChange() {
    if (!editing) return;
    wstring t = fromEdit(), err;
    wstring c = cleanName(t, cur.kind, &err, false);
    if (c != t) {
        SetWindowTextW(edit, toEdit(c).c_str());
        int n = GetWindowTextLengthW(edit);
        SendMessageW(edit, EM_SETSEL, n, n);
        say(err, true);
    }
}

// ---------------------------------------------------------------- 描く部品

struct Ctx {
    Graphics &g;
    float     x0, x1, w;     // 見出しの左、部品の左、中身の幅
    float     y;             // 今の行の上
    float     fs;            // 文字の大きさ
};

static void hit(RectF r, std::function<void()> fn) { hits.push_back({r, fn}); }

static void section(Ctx &c, const wstring &t, const wchar_t *note = nullptr) {
    c.y += 14 * S;
    tx::draw(c.g, t, c.x0, c.y + 12 * S, c.fs * 1.05f, AC, true, 0);
    if (note) tx::draw(c.g, note, c.x0 + tx::em(t, true) * c.fs * 1.05f + 12 * S, c.y + 12 * S, c.fs * 0.82f, DM, false, 0);
    c.y += 30 * S;
}
// 行の見出し。common = 両モード共通の設定なら「共通」の印
static void rowLabel(Ctx &c, const wstring &t, bool common, float h = 0) {
    if (!h) h = 36 * S;
    float cy = c.y + h / 2;
    common = common && tab <= T_STREAM; // 「共通」の印は、モードごとの項目と混ざる表示のタブだけに付ける
    float room = c.x1 - (c.x0 + 8 * S) - 12 * S - (common ? 42 * S : 0);
    float fs = std::min(c.fs, room / std::max(tx::em(t, false), 0.1f)); // 長い見出しは部品に重ならないよう縮める
    tx::draw(c.g, t, c.x0 + 8 * S, cy, fs, TX, false, 0);
    if (common) {
        float x = c.x0 + 8 * S + tx::em(t, false) * fs + 10 * S, w = 32 * S, hh = 17 * S;
        RectF r(x, cy - hh / 2, w, hh);
        strokeRound(c.g, r, 4 * S, DM, 1);
        tx::draw(c.g, L"共通", x + w / 2, cy, c.fs * 0.7f, DM, false, 1);
    }
}
// 補足 (幅に入らないときは折り返す)
static void note(Ctx &c, const wstring &t) {
    float size = c.fs * 0.82f, maxw = c.x0 + c.w - c.x1;
    wstring line;
    std::vector<wstring> lines;
    for (wchar_t ch : t) {
        if (!line.empty() && tx::em(line + ch, false) * size > maxw) {
            // 「、」「。」などが行頭に来ないように前の行へ寄せる
            if (wcschr(L"、。）)」", ch)) { line += ch; lines.push_back(line); line.clear(); continue; }
            lines.push_back(line);
            line.clear();
        }
        line += ch;
    }
    if (!line.empty()) lines.push_back(line);
    for (auto &l : lines) {
        tx::draw(c.g, l, c.x1, c.y + 8 * S, size, DM, false, 0);
        c.y += 19 * S;
    }
    c.y += 3 * S;
}
static void toggleAt(Ctx &c, float x, float cy, bool on, std::function<void()> fn) {
    float w = 40 * S, h = 22 * S;
    RectF r(x, cy - h / 2, w, h);
    fillRound(c.g, r, h / 2, on ? AC : SEL);
    strokeRound(c.g, r, h / 2, on ? AC : LINE, 1);
    circle(c.g, on ? x + w - h / 2 : x + h / 2, cy, h / 2 - 3 * S, on ? ON : DM);
    hit(RectF(x - 4 * S, cy - h / 2 - 4 * S, w + 8 * S, h + 8 * S), fn);
}
static void toggle(Ctx &c, const wstring &t, bool common, bool &v, std::function<void()> after = nullptr) {
    rowLabel(c, t, common);
    bool *p = &v;
    toggleAt(c, c.x1, c.y + 18 * S, v, [p, after] { *p = !*p; if (after) after(); changed(); });
    c.y += 36 * S;
}
// 並んだ選択肢 (1 つだけ選ぶ)
static void segAt(Ctx &c, float x, float cy, const std::vector<wstring> &opts, int v, std::function<void(int)> fn, bool enabled = true) {
    float h = 28 * S;
    float tw = 0;
    std::vector<float> ws;
    for (auto &o : opts) { ws.push_back(tx::em(o, false) * c.fs * 0.92f + 26 * S); tw += ws.back(); }
    RectF all(x, cy - h / 2, tw, h);
    fillRound(c.g, all, 6 * S, SEL);
    for (size_t i = 0; i < opts.size(); i++) {
        RectF r(x, cy - h / 2, ws[i], h);
        if ((int)i == v) fillRound(c.g, RectF(r.X + 2 * S, r.Y + 2 * S, r.Width - 4 * S, r.Height - 4 * S), 5 * S, enabled ? AC : LINE);
        tx::draw(c.g, opts[i], x + ws[i] / 2, cy, c.fs * 0.92f, !enabled ? DM : (int)i == v ? ON : TX, (int)i == v, 1);
        int k = (int)i;
        if (enabled) hit(r, [fn, k] { fn(k); });
        x += ws[i];
    }
}
static void seg(Ctx &c, const wstring &t, bool common, const std::vector<wstring> &opts, int &v, std::function<void()> after = nullptr) {
    rowLabel(c, t, common);
    int *p = &v;
    segAt(c, c.x1, c.y + 18 * S, opts, v, [p, after](int k) { *p = k; if (after) after(); changed(); });
    c.y += 36 * S;
}
static float button(Ctx &c, float x, float cy, const wstring &t, std::function<void()> fn, bool enabled = true, bool primary = false) {
    float w = tx::em(t, false) * c.fs * 0.92f + 28 * S, h = 28 * S;
    RectF r(x, cy - h / 2, w, h);
    fillRound(c.g, r, 6 * S, primary ? AC : SEL);
    strokeRound(c.g, r, 6 * S, primary ? AC : LINE, 1);
    tx::draw(c.g, t, x + w / 2, cy, c.fs * 0.92f, enabled ? (primary ? ON : TX) : DM, primary, 1);
    if (enabled) hit(r, fn);
    return w;
}
// [−] 値 [＋]
static void stepper(Ctx &c, const wstring &t, bool common, int &v, int lo, int hi, int step, std::function<wstring(int)> fmt, bool resize = false, bool snap = false) {
    rowLabel(c, t, common);
    float cy = c.y + 18 * S, x = c.x1, b = 28 * S, vw = 86 * S;
    int  *p = &v;
    auto  btn = [&](float bx, bool plus, int d) {
        bool  en = d < 0 ? v > lo : v < hi;
        RectF r(bx, cy - b / 2, b, b);
        fillRound(c.g, r, 6 * S, SEL);
        strokeRound(c.g, r, 6 * S, LINE, 1);
        Pen   pn(en ? TX : DM, 2 * S);
        float mx = bx + b / 2, q = 6 * S;
        c.g.DrawLine(&pn, mx - q, cy, mx + q, cy);
        if (plus) c.g.DrawLine(&pn, mx, cy - q, mx, cy + q);
        if (en) hit(r, [p, d, lo, hi, resize, snap] {
            int nv = *p + d;
            if (snap) nv = d > 0 ? (*p / d + 1) * d : ((*p - d - 1) / -d - 1) * -d; // 刻みの値にそろえる (113 → 120 / 110)
            *p = std::clamp(nv, lo, hi);
            changed(resize);
        });
    };
    btn(x, false, -step);
    tx::draw(c.g, fmt(v), x + b + vw / 2, cy, c.fs, TX, true, 1);
    btn(x + b + vw, true, step);
    c.y += 36 * S;
}
// 拡大率 (ヘッダーの − ＋ と同じ動き。画面に入らないときは「200→157%」と出し、＋ は入る大きさで止まり、− は表示中から下げる)
static void zoomStepper(Ctx &c) {
    rowLabel(c, L"拡大率", true);
    float cy = c.y + 18 * S, x = c.x1, b = 28 * S, vw = 112 * S;
    auto  btn = [&](float bx, bool plus) {
        bool  en = plus ? zoomShown() < zoomTop() : zoomShown() > ZOOM_MIN;
        RectF r(bx, cy - b / 2, b, b);
        fillRound(c.g, r, 6 * S, SEL);
        strokeRound(c.g, r, 6 * S, LINE, 1);
        Pen   pn(en ? TX : DM, 2 * S);
        float mx = bx + b / 2, q = 6 * S;
        c.g.DrawLine(&pn, mx - q, cy, mx + q, cy);
        if (plus) c.g.DrawLine(&pn, mx, cy - q, mx, cy + q);
        if (en) hit(r, [plus] { SendMessageW(g_hwnd, WM_COMMAND, plus ? ID_ZOOMIN : ID_ZOOMOUT, 0); });
    };
    btn(x, false);
    wstring t = zoomLabel();
    float   fs = std::min(c.fs, (vw - 8 * S) / std::max(tx::em(t, true), 0.1f));
    tx::draw(c.g, t, x + b + vw / 2, cy, fs, zoomShrunk() ? AC : TX, true, 1);
    btn(x + b + vw, true);
    c.y += 36 * S;
}
// 文字を入れる所 (クリックすると入力欄が開く)
static void field(Ctx &c, const wstring &key, float x, float y, float w, float h, const wstring &text, const wstring &placeholder, int kind,
                  std::function<void(const wstring &)> commit) {
    RectF r(x, y, w, h);
    bool  act = editing && editKey == key;
    fillRound(c.g, r, 5 * S, act ? Color(255, 0x14, 0x15, 0x17) : SEL);
    strokeRound(c.g, r, 5 * S, act ? AC : LINE, act ? 2 : 1);
    if (act) {
        // 描き直しで位置が変わったら入力欄も動かす
        RECT er;
        GetWindowRect(edit, &er);
        MapWindowPoints(nullptr, wnd, (POINT *)&er, 2);
        if (std::abs(er.top - (int)(y + (kind == 1 ? 0 : (h - 22 * S) / 2))) > 2 || (kind == 1 && std::abs((er.bottom - er.top) - (int)h) > 2)) {
            int pad = (int)(6 * S), hh = kind == 1 ? (int)h : (int)(22 * S);
            MoveWindow(edit, (int)x + pad, (int)(y + (h - hh) / 2), (int)w - 2 * pad, hh, TRUE);
        }
    } else {
        size_t nl = text.find(L'\n');
        if (text.empty()) tx::draw(c.g, placeholder, x + 9 * S, y + h / 2, c.fs * 0.92f, DM, false, 0);
        else if (nl != wstring::npos && h > 40 * S) { // 2 行の別名称は 2 行で見せる
            tx::draw(c.g, text.substr(0, nl), x + 9 * S, y + h * 0.3f, c.fs * 0.92f, TX, false, 0);
            tx::draw(c.g, text.substr(nl + 1), x + 9 * S, y + h * 0.7f, c.fs * 0.92f, TX, false, 0);
        } else {
            wstring shown = text;
            std::replace(shown.begin(), shown.end(), L'\n', L' ');
            tx::draw(c.g, shown, x + 9 * S, y + h / 2, c.fs * 0.92f, TX, false, 0);
        }
    }
    Field f{r, text, kind, commit};
    hit(r, [key, f] { beginEdit(key, f); });
}

// ---------------------------------------------------------------- タブの中身

static const wchar_t *TABS[TABN] = {L"通常モードの表示", L"配信モードの表示", L"色", L"レイヤーとキーの名前", L"メニューとホットキー", L"光・ダイヤル・接続",
                                    L"過去のキー配置", L"早見表", L"よく押すキー", L"この EXE について"};

// 押せないトグル (灰色)
static void toggleOff(Ctx &c, const wstring &t, bool on) {
    rowLabel(c, t, false);
    float x = c.x1, cy = c.y + 18 * S, w = 40 * S, h = 22 * S;
    RectF r(x, cy - h / 2, w, h);
    fillRound(c.g, r, h / 2, Color(255, 0x2A, 0x2C, 0x30));
    strokeRound(c.g, r, h / 2, LINE, 1);
    circle(c.g, on ? x + w - h / 2 : x + h / 2, cy, h / 2 - 3 * S, LINE);
    c.y += 36 * S;
}

// 「通常モードの表示」「配信モードの表示」タブ (em がどちらのモードか)
static void tabView(Ctx &c) {
    ModeSet &m = g_set.ms[em];
    Common  &k = g_set.c;
    section(c, L"本体");
    zoomStepper(c);
    g_set.ms[1 - em].zoom = m.zoom; // 拡大率は両モード共通
    note(c, L"縦・横・実際の配置と、通常モード・配信モードで共通 (並びやモードを変えてもキーの大きさは同じ)。100% は実際の配置の幅 600px。窓の縁をドラッグすると半端な値 (例 113%) になります");
    rowLabel(c, L"並び", true);
    segAt(c, c.x1, c.y + 18 * S, {L"実際の配置", L"縦", L"横"}, 2 - m.arr, [](int v) { // 並びは 実際・縦・横 の順
        g_set.ms[0].arr = g_set.ms[1].arr = 2 - v; // 並びは両モード共通
        applySize(g_hwnd);
        changed();
    });
    c.y += 36 * S;
    toggle(c, L"最前面", false, m.topmost, [] {
        if (em == g_set.mode) SetWindowPos(g_hwnd, M().topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    });
    toggle(c, L"全部隠す", true, m.hideAll, [] { g_set.ms[1 - em].hideAll = g_set.ms[em].hideAll; });
    if (em == 1) { // ロックは配信モードだけ
        toggle(c, L"ロック", false, m.lock, [] { if (g_set.mode == 1 && g_set.ms[1].lock) closeBalloonHook(); });
        note(c, L"ロックすると、本体をクリックしても吹き出しを出さず、タブを押してもレイヤーを切り替えません");
    }

    if (em == 1) { // 状態アイコンは配信モードだけ
        section(c, L"状態アイコン", L"レイヤーのタブの右端のアイコン");
        toggle(c, L"アイコンを出す", false, k.iconShow, [] { applySize(g_hwnd); });
        note(c, L"上の段に 最前面・ロック、下の段に 全部隠す・クリックを通す（透明のときだけ）を出します。ヘッダーのボタンと同じ絵で、オンのものは橙になります。ヘッダーが出ていないときも、本体を見れば分かります。アイコンは押しても切り替わりません（ヘッダー・右クリック・ホットキーで切り替えます）。OBS のブラウザソースの映像には出しません");
    }

    if (em == 1) {
        section(c, L"背景", L"既定は透明。OBS のクロマキーで抜くときはグリーンバック");
        int bgSel = m.transp ? 0 : 1;
        rowLabel(c, L"配信モードの背景", false);
        segAt(c, c.x1, c.y + 18 * S, {L"透明", L"グリーンバック"}, bgSel, [](int v) {
            g_set.ms[1].transp = v == 0;
            if (!g_set.ms[1].transp) g_set.ms[1].clickThru = false;
            if (g_set.mode == 1) applyMode(g_hwnd);
            changed();
        });
        c.y += 36 * S;
        if (m.transp) {
            stepper(c, L"本体の不透明度", false, m.opacity, 20, 100, 5, [](int v) { return std::to_wstring(v) + L" %"; });
            rowLabel(c, L"クリックを通す", false);
            toggleAt(c, c.x1, c.y + 18 * S, m.clickThru, [] {
                if (g_set.mode != 1) { // 今が通常モードなら設定だけ変える
                    g_set.ms[1].clickThru = !g_set.ms[1].clickThru;
                    changed();
                } else toggleClickThru(g_hwnd, true);
                InvalidateRect(wnd, nullptr, FALSE);
            });
            c.y += 36 * S;
            toggle(c, L"オンにしたとき注意を出す", true, g_set.c.clickWarn);
            note(c, L"大きさは本体の縁をドラッグして変えられます。クリックを通すと本体をクリックできないので、戻すときはホットキーかトレイのアイコンの右クリックから");
        } else {
            note(c, L"グリーンバックの色は「色」タブで変えられます。大きさは本体の縁をドラッグして変えられます");
        }
    }

    section(c, L"情報欄");
    toggle(c, L"情報欄を出す", false, m.infoOn, [] { if (em == g_set.mode) applySize(g_hwnd); });
    if (m.infoOn) {
        rowLabel(c, L"出す項目", false, 36 * S);
        static const wchar_t *NAMES[INF_N] = {L"レイヤー", L"修飾キー", L"スティック／CPI", L"マウス速度／スクロール", L"デッドゾーン／自動マウス", L"キャリブ／設定の保存", L"斜め入力"};
        float x = c.x1, y = c.y + 18 * S, maxx = c.x0 + c.w;
        // 情報欄の並びと同じ順 (レイヤーと修飾キーは出さない)。スティックとトラックボールで順が違うので、つないでいる (最後につないだ) 版に合わせる。
        // 斜め入力はスティックの版だけ (トラックボールの版では出さない)
        static const int ORDER_J[] = {INF_STICK, INF_DZ, INF_DIAG, INF_CAL, INF_SPEED}, ORDER_T[] = {INF_STICK, INF_SPEED, INF_DZ, INF_CAL};
        bool tb = g_model.info.valid && g_model.info.pointing == Pointing::Trackball;
        std::vector<int> order = tb ? std::vector<int>(std::begin(ORDER_T), std::end(ORDER_T)) : std::vector<int>(std::begin(ORDER_J), std::end(ORDER_J));
        for (int i : order) {
            bool  on = (m.infoMask >> i) & 1;
            float w = tx::em(NAMES[i], false) * c.fs * 0.88f + 24 * S, h = 28 * S;
            if (x + w > maxx) { x = c.x1; y += 36 * S; c.y += 36 * S; }
            RectF r(x, y - h / 2, w, h);
            fillRound(c.g, r, 14 * S, on ? AC : SEL);
            strokeRound(c.g, r, 14 * S, on ? AC : LINE, 1);
            tx::draw(c.g, NAMES[i], x + w / 2, y, c.fs * 0.88f, on ? ON : TX, on, 1);
            unsigned *mk = &m.infoMask;
            hit(r, [mk, i] { *mk ^= 1u << i; changed(true); });
            x += w + 8 * S;
        }
        c.y += 36 * S;
        note(c, L"「／」の左はスティック、右はトラックボールの版で出る項目です。レイヤーは上のタブで分かります");
        int td = tdFw();
        if (td == 1) {
            toggle(c, L"タップダンスの行", false, m.tdRow, [] { if (em == g_set.mode) applySize(g_hwnd); });
            note(c, L"Vial 版のときだけ有効です");
        } else {
            toggleOff(c, L"タップダンスの行", false);
            note(c, td == 0 ? L"Vial 版のときだけ有効です（QMK 版はタップダンス機能が有効ではないため出せません）" : td < 0 ? L"Vial 版をつないでいるときだけ有効です（つないでいないときは出しません）" : L"Vial 版のときだけ有効です（このファームはタップダンスが無効なので出せません）");
        }
    }

    if (em == 0) {
        section(c, L"隠したキー");
        toggle(c, L"通常モードでは薄く出す", false, g_set.c.showHiddenNormal);
        note(c, L"隠したキーの名前を、通常モードでは薄く出して「隠」の印を付けます (配信モードでは出しません)");
        int n = 0;
        for (auto h : g_set.c.hid) n += __builtin_popcountll(h);
        rowLabel(c, L"キーごとに隠したもの", false);
        float cy = c.y + 18 * S;
        tx::draw(c.g, std::to_wstring(n) + L" 個", c.x1, cy, c.fs, TX, true, 0);
        button(c, c.x1 + 60 * S, cy, L"すべて戻す…", [] {
            if (mbox(wnd, L"キーごとに隠したものを、すべてのレイヤーで戻します。", L"GBC24 Viewer", MB_OKCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2) != IDOK) return;
            for (auto &h : g_set.c.hid) h = 0;
            changed();
        }, n > 0);
        c.y += 36 * S;
        note(c, L"キーを隠すには、本体のキーをクリックして、吹き出しの「このキーを隠す」");
        return;
    }

    section(c, L"入力の履歴");
    toggle(c, L"入力の履歴を出す", false, m.history, [] { if (g_set.mode == 1) applySize(g_hwnd); });
    if (m.history) {
        stepper(c, L"出す数", false, m.histCount, 3, 15, 1, [](int v) { return std::to_wstring(v) + L" 個"; });
        stepper(c, L"消えるまで", false, m.histSec, 1, 30, 1, [](int v) { return std::to_wstring(v) + L" 秒"; });
    }

    section(c, L"切断中");

    int off = k.offNothing ? 1 : 0;
    rowLabel(c, L"切断中の表示", false);
    segAt(c, c.x1, c.y + 18 * S, {L"本体を出す", L"何も出さない"}, off, [](int v) { g_set.c.offNothing = v == 1; changed(); });
    c.y += 36 * S;

    section(c, L"OBS ブラウザソース", L"背景を抜かずに透明で取り込むとき");
    toggle(c, L"OBS ブラウザソースを使う", false, k.obsOn, [] {
        if (g_set.c.obsOn) {
            if (!obs::start(g_set.c.obsPort)) say(L"待ち受けを始められませんでした。番号を変えてください", true);
        } else obs::stop();
    });
    rowLabel(c, L"番号 (ポート)", false);
    field(c, L"obsport", c.x1, c.y + 4 * S, 110 * S, 28 * S, std::to_wstring(k.obsPort), L"52424", 0, [](const wstring &v) {
        int n = _wtoi(v.c_str());
        if (n < 1024 || n > 65535 || v.find_first_not_of(L"0123456789") != wstring::npos) { say(L"番号は 1024〜65535 の数字です", true); return; }
        g_set.c.obsPort = n;
        if (g_set.c.obsOn) obs::start(n);
        changed();
    });
    c.y += 36 * S;
    if (k.obsOn) {
        rowLabel(c, L"アドレス", false);
        wstring addr = obs::address();
        tx::draw(c.g, obs::running ? addr : L"待ち受けていません", c.x1, c.y + 18 * S, c.fs * 0.95f, obs::running ? AC : C_WARN, true, 0);
        if (obs::running)
            button(c, c.x1 + tx::em(addr, true) * c.fs * 0.95f + 12 * S, c.y + 18 * S, L"コピー", [] {
                wstring a = obs::address();
                if (OpenClipboard(wnd)) {
                    EmptyClipboard();
                    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (a.size() + 1) * sizeof(wchar_t));
                    if (h) { memcpy(GlobalLock(h), a.c_str(), (a.size() + 1) * sizeof(wchar_t)); GlobalUnlock(h); SetClipboardData(CF_UNICODETEXT, h); }
                    CloseClipboard();
                }
                say(L"アドレスをコピーしました。OBS の「ブラウザ」ソースの URL に貼ってください", false);
            });
        c.y += 36 * S;
        SIZE sz = obs::streamSize();
        note(c, L"OBS では幅 " + std::to_wstring(sz.cx) + L"・高さ " + std::to_wstring(sz.cy) + L" がちょうど (配信モードの見た目。背景は透明)");
        if (obs::running && obs::port != k.obsPort) note(c, std::to_wstring(k.obsPort) + L" は使われていたので " + std::to_wstring(obs::port) + L" で待ち受けています");
    }
}

static void tabColor(Ctx &c) {
    ModeSet &m = g_set.ms[0]; // 色は両モード共通
    static const wchar_t *NAMES[COL_N] = {L"背景（通常モード）", L"本体の下地", L"キー", L"キーの縁", L"文字", L"見出しの文字", L"押したとき", L"押したときの文字", L"回したとき", L"押し込んだとき"};
    section(c, L"色", L"通常モードと配信モードで共通");
    for (int i = 0; i < COL_N; i++) {
        if (i == 1) {
        { // 配信モードをグリーンバックにしたときの背景
            rowLabel(c, L"グリーンバックの色", false);
            float    cy = c.y + 18 * S;
            COLORREF v = g_set.c.chroma;
            RectF    sw(c.x1, cy - 12 * S, 48 * S, 24 * S);
            fillRound(c.g, sw, 5 * S, toColor(v));
            strokeRound(c.g, sw, 5 * S, LINE, 1);
            wchar_t hx[16];
            swprintf(hx, 16, L"#%02X%02X%02X", GetRValue(v), GetGValue(v), GetBValue(v));
            tx::draw(c.g, hx, c.x1 + 60 * S, cy, c.fs * 0.9f, TX, false, 0);
            hit(sw, [] {
                static COLORREF custom[16];
                CHOOSECOLORW cc = {sizeof(cc)};
                cc.hwndOwner = wnd;
                cc.rgbResult = g_set.c.chroma;
                cc.lpCustColors = custom;
                cc.Flags = CC_FULLOPEN | CC_RGBINIT;
                if (centerNextDialog(cc.hwndOwner), ChooseColorW(&cc)) { g_set.c.chroma = cc.rgbResult; changed(); }
            });
            if (v != RGB(0, 255, 0)) button(c, c.x1 + 150 * S, cy, L"既定に戻す", [] { g_set.c.chroma = RGB(0, 255, 0); changed(); });
            c.y += 36 * S;
        }
        }
        rowLabel(c, NAMES[i], false);
        float    cy = c.y + 18 * S;
        COLORREF v = m.col[i];
        RectF    sw(c.x1, cy - 12 * S, 48 * S, 24 * S);
        fillRound(c.g, sw, 5 * S, toColor(v));
        strokeRound(c.g, sw, 5 * S, LINE, 1);
        wchar_t hx[16];
        swprintf(hx, 16, L"#%02X%02X%02X", GetRValue(v), GetGValue(v), GetBValue(v));
        tx::draw(c.g, hx, c.x1 + 60 * S, cy, c.fs * 0.9f, TX, false, 0);
        COLORREF *p = &m.col[i];
        hit(sw, [p] {
            static COLORREF custom[16];
            CHOOSECOLORW cc = {sizeof(cc)};
            cc.hwndOwner = wnd;
            cc.rgbResult = *p;
            cc.lpCustColors = custom;
            cc.Flags = CC_FULLOPEN | CC_RGBINIT;
            if (centerNextDialog(cc.hwndOwner), ChooseColorW(&cc)) { *p = cc.rgbResult; memcpy(g_set.ms[1].col, g_set.ms[0].col, sizeof(g_set.ms[0].col)); changed(); }
        });
        COLORREF def = COL_DEF[i];
        if (v != def) button(c, c.x1 + 150 * S, cy, L"既定に戻す", [p, def] { *p = def; memcpy(g_set.ms[1].col, g_set.ms[0].col, sizeof(g_set.ms[0].col)); changed(); });
        c.y += 36 * S;
    }
    note(c, L"色の四角をクリックすると色を選べます");
    // プレビュー (背景・下地・キー・押したとき・回したとき・押し込んだとき)
    {
        float px = c.x0 + 8 * S, py = c.y + 6 * S, pw = std::min(c.w - 16 * S, 460 * S), ph = 150 * S;
        auto  C = [&](int i) { return toColor(m.col[i]); };
        fillRound(c.g, RectF(px, py, pw, ph), 8 * S, C(COL_BG));
        RectF pl(px + 14 * S, py + 30 * S, pw - 28 * S, ph - 44 * S);
        fillRound(c.g, pl, 8 * S, C(COL_PLATE));
        bool light = GetRValue(m.col[COL_BG]) + GetGValue(m.col[COL_BG]) + GetBValue(m.col[COL_BG]) > 380;
        tx::draw(c.g, L"プレビュー", px + 14 * S, py + 15 * S, c.fs * 0.8f, light ? ON : DM, false, 0);
        float k = std::min(64 * S, pl.Height - 24 * S), ky = pl.Y + (pl.Height - k) / 2, kx = pl.X + 16 * S;
        auto  key = [&](float x, const wchar_t *t, bool lit) {
            RectF r(x, ky, k, k);
            fillRound(c.g, r, 6 * S, lit ? C(COL_PRESS) : C(COL_KEY));
            strokeRound(c.g, r, 6 * S, lit ? C(COL_PRESS) : C(COL_EDGE), 1.5f * S);
            tx::draw(c.g, L"Ctrl", x + k / 2, ky + k * 0.3f, k * 0.2f, lit ? C(COL_PRESS_TEXT) : C(COL_CAP), true, 1);
            tx::draw(c.g, t, x + k / 2, ky + k * 0.62f, k * 0.36f, lit ? C(COL_PRESS_TEXT) : C(COL_TEXT), true, 1);
        };
        key(kx, L"Z", false);
        key(kx + k + 10 * S, L"C", true);
        float dr = k * 0.55f, dx = kx + 2 * k + 30 * S + dr, dy = ky + k / 2;
        circle(c.g, dx, dy, dr, C(COL_KEY));
        SolidBrush arc(C(COL_TURN));
        c.g.FillPie(&arc, dx - dr, dy - dr, 2 * dr, 2 * dr, -90, 60);
        circle(c.g, dx, dy, dr * 0.8f, C(COL_KEY));
        tx::draw(c.g, L"回した", dx, dy, k * 0.18f, C(COL_CAP), true, 1);
        float qx = dx + dr + 20 * S + k * 0.45f;
        circle(c.g, qx, dy, k * 0.45f, C(COL_PUSH));
        tx::draw(c.g, L"押込", qx, dy, k * 0.2f, C(COL_PRESS_TEXT), true, 1);
        c.y += ph + 16 * S;
    }
}

static std::vector<uint16_t> keysInMap() {
    std::vector<uint16_t> v;
    EnterCriticalSection(&g_lock);
    if (g_model.keymapValid)
        for (int l = 0; l < g_model.layerCount && l < 4; l++)
            for (int r = 0; r < ROWS; r++)
                for (int k = 0; k < COLS; k++) {
                    uint16_t kc = g_model.keymap[l][r][k];
                    if (kc > 1 && std::find(v.begin(), v.end(), kc) == v.end()) v.push_back(kc);
                }
    LeaveCriticalSection(&g_lock);
    for (auto &kv : g_sets[g_curSet].a) // 今のキーマップにないが別名称を付けてあるもの
        if (std::find(v.begin(), v.end(), kv.first) == v.end()) v.push_back(kv.first);
    return v;
}

static void tabAlias(Ctx &c) {
    Common &k = g_set.c;
    section(c, L"別名称", L"配信の場面ごとに別名称の組 (セット) を切り替えられます");
    {
        float x = c.x1, y = c.y + 18 * S, maxx = c.x0 + c.w;
        rowLabel(c, L"使うセット", true);
        for (size_t i = 0; i < g_sets.size(); i++) {
            bool  on = (int)i == g_curSet;
            float w = tx::em(g_sets[i].name, false) * c.fs * 0.88f + 24 * S, h = 28 * S;
            if (x + w > maxx) { x = c.x1; y += 36 * S; c.y += 36 * S; }
            RectF r(x, y - h / 2, w, h);
            fillRound(c.g, r, 14 * S, on ? AC : SEL);
            strokeRound(c.g, r, 14 * S, on ? AC : LINE, 1);
            tx::draw(c.g, g_sets[i].name, x + w / 2, y, c.fs * 0.88f, on ? ON : TX, on, 1);
            hit(r, [i] { g_curSet = (int)i; saveNames(); changed(); });
            x += w + 8 * S;
        }
        c.y += 36 * S;
    }
    rowLabel(c, L"セットの名前", true);
    field(c, L"setname", c.x1, c.y + 4 * S, 220 * S, 28 * S, g_sets[g_curSet].name, L"", 2, [](const wstring &v) {
        if (v.empty()) { say(L"セットの名前を入れてください", true); return; }
        if (setNameTaken(v, g_curSet)) { say(L"同じ名前のセットがあります", true); return; }
        g_sets[g_curSet].name = v;
        saveNames();
        changed();
    });
    c.y += 36 * S;
    {
        float x = c.x1, cy = c.y + 18 * S;
        x += button(c, x, cy, L"新しく作る", [] {
                 AliasSet s;
                 s.name = setNameTaken(L"新しいセット", -1) ? copyName(L"新しいセット") : L"新しいセット";
                 g_sets.push_back(s);
                 g_curSet = (int)g_sets.size() - 1;
                 saveNames();
                 changed();
             }) + 8 * S;
        x += button(c, x, cy, L"複製", [] {
                 AliasSet s = g_sets[g_curSet];
                 s.name = copyName(s.name);
                 g_sets.push_back(s);
                 g_curSet = (int)g_sets.size() - 1;
                 saveNames();
                 changed();
             }) + 8 * S;
        button(c, x, cy, L"消す…", [] {
            wstring q = L"セット「" + g_sets[g_curSet].name + L"」を消します。\nこのセットの別名称もすべて消えます。";
            if (mbox(wnd, q.c_str(), L"GBC24 Viewer", MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) != IDOK) return;
            g_sets.erase(g_sets.begin() + g_curSet);
            g_curSet = std::min(g_curSet, (int)g_sets.size() - 1);
            saveNames();
            changed();
        }, g_sets.size() > 1);
        c.y += 36 * S;
        if (g_sets.size() <= 1) note(c, L"最後の 1 つは消せません");
    }
    toggle(c, L"元の名前も小さく出す", true, k.showOrig);

    section(c, L"このセットの別名称", L"8 文字・2 行まで (Shift+Enter で 2 行目)。空にすると別名称を外します");
    std::vector<uint16_t> keys = keysInMap();
    if (keys.empty()) note(c, L"GBC24 をつなぐと、キー配置にあるキーがここに並びます");
    float colW = (c.w - 8 * S) / 2;
    bool  rowTwo = false;
    for (size_t i = 0; i < keys.size(); i++) {
        uint16_t kc = keys[i];
        int      col = (int)(i % 2);
        float    x = c.x0 + 8 * S + col * colW, cy = c.y + 18 * S;
        TdDef    td = {};
        Lbl      l = keyLabel(kc, &td);
        wstring  orig;
        for (auto &t : l.top) orig += t + L"+";
        orig += lineText(l);
        if (!l.sub.empty()) { orig += L" ("; for (auto &t : l.sub) orig += t; orig += L")"; }
        if (orig.empty()) orig = L"—";
        float nw = colW * 0.48f;
        float ts = std::min(c.fs * 0.88f, (nw - 8 * S) / std::max(tx::em(orig, false), 0.1f));
        tx::draw(c.g, orig, x, cy, ts, TX, false, 0);
        const wstring *a = aliasOf(kc);
        wchar_t key[16];
        swprintf(key, 16, L"al%04X", kc);
        bool two = (a && a->find(L'\n') != wstring::npos) || (editing && editKey == key); // 入力中は 2 行分の高さ
        if (two) rowTwo = true;
        field(c, key, x + nw, c.y + 3 * S, colW - nw - 14 * S, two ? 48 * S : 30 * S, a ? *a : L"", L"別名称なし", 1,
              [kc](const wstring &v) {
                  if (v.empty()) g_sets[g_curSet].a.erase(kc);
                  else g_sets[g_curSet].a[kc] = v;
                  saveNames();
                  changed();
              });
        if (col == 1 || i + 1 == keys.size()) { c.y += (rowTwo ? 54 : 38) * S; rowTwo = false; }
    }
}

// 「レイヤーとキーの名前」タブ: 記号キーの刻印・レイヤーの名前・別名称
static void tabNames(Ctx &c) {
    Common &k = g_set.c;
    section(c, L"記号キーの刻印");
    seg(c, L"記号キーの刻印", true, {L"自動", L"JIS", L"US"}, k.symLayout);
    note(c, L"自動は Windows のキーボードの設定に合わせます (JIS なら「@」「[」「:」など)");
    section(c, L"レイヤーの名前");
    for (int i = 0; i < 4; i++) {
        rowLabel(c, L"レイヤー " + std::to_wstring(i) + L" の名前", true);
        wstring key = L"layer" + std::to_wstring(i);
        field(c, key, c.x1, c.y + 4 * S, 200 * S, 28 * S, k.layerName[i], L"レイヤー" + std::to_wstring(i), 0, [i](const wstring &v) {
            g_set.c.layerName[i] = v;
            changed();
        });
        c.y += 36 * S;
    }
    note(c, L"8 文字まで。空にすると「レイヤーN」に戻ります");
    tabAlias(c);
}

static void tabMotion(Ctx &c) {
    Common  &k = g_set.c;
    auto     sec = [](int ms) { wchar_t b[16]; swprintf(b, 16, L"%.2f 秒", ms / 1000.0); return wstring(b); };
    section(c, L"光が消えるまで", L"このタブの設定は通常モードと配信モードで共通です");
    stepper(c, L"キーの光が消えるまで", true, k.keyFadeMs, 50, 3000, 50, sec);
    stepper(c, L"ダイヤルの色が消えるまで", true, k.dialFadeMs, 50, 3000, 50, sec);
    note(c, L"キーを離してから光が消えるまでと、ダイヤルを止めてから回した色が消えるまで (どちらも既定 0.10 秒)。長くしても、押し直すと一瞬消えてから光り直します");
    section(c, L"ダイヤル");
    toggle(c, L"針を出す", true, k.showNeedle);
    toggle(c, L"続けて回した回数を出す", true, k.showCount);
    toggle(c, L"回す向きを反対に見せる", true, k.invertDial);
    section(c, L"接続");
    seg(c, L"読み取りの頻度", true, {L"高 (4ms)", L"中 (8ms)", L"低 (16ms)"}, k.readRate, [] { g_readRate = g_set.c.readRate; });
    note(c, L"重いときは下げてください (速い連打を取りこぼすことがあります)");
    toggle(c, L"ほかのアプリの通信を見つけたら一時停止", true, k.pauseOnOther, [] { g_pauseOnOther = g_set.c.pauseOnOther; });
    note(c, L"Remap・Vial などが GBC24 と通信を始めたら止めて、通知で知らせます。再開は「再接続する」");
    toggle(c, L"Windows の起動時に起動", true, k.autostart, [] {
        if (!setAutostart(g_set.c.autostart)) {
            g_set.c.autostart = !g_set.c.autostart;
            say(L"Windows の起動の設定を書き換えられませんでした", true);
        }
    });
    {
        Link l;
        EnterCriticalSection(&g_lock);
        l = g_model.link;
        LeaveCriticalSection(&g_lock);
        rowLabel(c, L"キー配置", true);
        button(c, c.x1, c.y + 18 * S, L"キー配置を読み直す", [] { g_reqReload = true; say(L"キー配置を読み直しています…", false); }, l == Link::Ok && !g_demo);
        c.y += 36 * S;
    }
    section(c, L"表示する GBC24", L"2 台以上つないでいるとき");
    {
        std::wstring cur;
        std::vector<DevInfo> devs;
        EnterCriticalSection(&g_lock);
        cur = g_devCurrent;
        devs = g_devs;
        LeaveCriticalSection(&g_lock);
        wstring label = L"—";
        for (auto &d : devs)
            if (d.id == cur) label = d.label;
        rowLabel(c, L"今表示している GBC24", true);
        tx::draw(c.g, g_demo ? L"デモ表示" : label, c.x1, c.y + 18 * S, c.fs * 0.9f, TX, false, 0);
        c.y += 36 * S;
        toggle(c, L"次からも同じ 1 台を選ぶ", true, k.devFixed, [] {
            EnterCriticalSection(&g_lock);
            g_set.c.devId = g_set.c.devFixed ? g_devCurrent : L"";
            LeaveCriticalSection(&g_lock);
        });
        {
            float x = c.x1, cy = c.y + 18 * S;
            button(c, x, cy, L"選び直す…", [] { g_reqChoose = true; g_chooseWait = false; say(L"つながっている GBC24 を調べています…", false); }, !g_demo);
            c.y += 36 * S;
        }
    }

}

// 「メニューとホットキー」タブ
static void tabMenu(Ctx &c) {
    section(c, L"ボタンの並びと出す物", L"並びはヘッダーと右クリックで同じです");
    note(c, L"左のつまみを持って上下に動かすと並びが変わります。上にある物ほど、ヘッダーでは左、右クリックでは上に出ます。右のチェックを外すと、その物をヘッダー／右クリックに出しません（両方外した物は、ホットキーがあればホットキーで使えます）。");
    note(c, L"切断する・並び・配信モード・最前面・ロック（配信モードだけ）はヘッダーの左端と右クリックの上、設定・終了はヘッダーの右端と右クリックのいちばん下に、いつも出ます。ヘッダーに入りきらない物は、右の物から順に、右端の点 3 つのボタンに入ります（窓を広げると増えます）。");
    {
        auto  order = menuOrderNow();
        int   n = (int)order.size();
        // 持っている間は、落とす位置に入れた並びで描く
        std::vector<int> shown = order;
        if (dragPos >= 0 && dragPos < n && dragTo >= 0) {
            int v = shown[dragPos];
            shown.erase(shown.begin() + dragPos);
            shown.insert(shown.begin() + std::clamp(dragTo, 0, n - 1), v);
        }
        float rh = 34 * S, top = c.y + 4 * S + 20 * S;
        // チェックの列 (ヘッダー・右クリック) の見出し
        float colH = c.x0 + c.w - 112 * S, colC = c.x0 + c.w - 44 * S;
        tx::draw(c.g, L"ヘッダー", colH, top - 16 * S, c.fs * 0.8f, DM, false, 1);
        tx::draw(c.g, L"右クリック", colC, top - 16 * S, c.fs * 0.8f, DM, false, 1);
        listTop = top;
        listRowH = rh;
        grips.clear();
        RectF box(c.x0, top - 4 * S, c.w, n * rh + 8 * S);
        strokeRound(c.g, box, 8 * S, LINE, 1);
        for (int r = 0; r < n; r++) {
            int   i = shown[r];
            float y = top + r * rh, cy = y + rh / 2;
            bool  held = dragPos >= 0 && i == order[dragPos];
            if (held) {
                fillRound(c.g, RectF(c.x0 + 4 * S, y + 1, c.w - 8 * S, rh - 2), 6 * S, Color(255, 0x2B, 0x44, 0x58));
                strokeRound(c.g, RectF(c.x0 + 4 * S, y + 1, c.w - 8 * S, rh - 2), 6 * S, C_ACC2, 1.5f * S);
            } else if (r > 0) {
                Pen pl(Color(20, 255, 255, 255), 1);
                c.g.DrawLine(&pl, c.x0 + 8 * S, y, c.x0 + c.w - 8 * S, y);
            }
            // つまみ (点 6 つ)
            float gx = c.x0 + 16 * S;
            for (int dy = -1; dy <= 1; dy++)
                for (int dx = 0; dx < 2; dx++) circle(c.g, gx + dx * 6 * S, cy + dy * 5 * S, 1.6f * S, DM);
            tx::draw(c.g, std::to_wstring(r + 1), c.x0 + 48 * S, cy, c.fs * 0.8f, DM, false, 2);
            float room = (colH - 22 * S) - (c.x0 + 58 * S);
            float f = std::min(c.fs * 0.95f, room / std::max(tx::em(MI_NAMES[i], false), 0.1f));
            bool  any = menuShown(i, true) || menuShown(i, false);
            tx::draw(c.g, MI_NAMES[i], c.x0 + 58 * S, cy, f, any ? TX : DM, false, 0); // 両方外した物は薄く
            // チェック 2 つ (ヘッダー・右クリック)。押す所はつまみより先に受ける (hits)
            for (int k = 0; k < 2; k++) {
                bool  hdr = k == 0, on = menuShown(i, hdr);
                float bx = hdr ? colH : colC, bs = 9 * S;
                RectF br(bx - bs, cy - bs, bs * 2, bs * 2);
                if (on) {
                    fillRound(c.g, br, 4 * S, AC);
                    Pen pc(ON, 2 * S);
                    pc.SetStartCap(LineCapRound); pc.SetEndCap(LineCapRound); pc.SetLineJoin(LineJoinRound);
                    PointF pts[3] = {PointF(bx - 5 * S, cy), PointF(bx - 1.5f * S, cy + 4 * S), PointF(bx + 5 * S, cy - 4 * S)};
                    c.g.DrawLines(&pc, pts, 3);
                } else {
                    fillRound(c.g, br, 4 * S, SEL);
                    strokeRound(c.g, br, 4 * S, LINE, 1);
                }
                if (dragPos < 0)
                    hit(RectF(bx - 22 * S, y, 44 * S, rh), [i, hdr] {
                        unsigned &m = hdr ? g_set.c.menuHideHdr : g_set.c.menuHideCtx;
                        m ^= 1u << i;
                        changed();
                    });
            }
            if (dragPos < 0) grips.push_back({RectF(c.x0 + 4 * S, y, c.x1 - c.x0 - 12 * S, rh), r});
        }
        c.y = top + n * rh + 10 * S;
        button(c, c.x0 + 8 * S, c.y + 14 * S, L"初めの並びに戻す（全部出す）", [] {
            g_set.c.menuOrder.clear();
            g_set.c.menuHideHdr = g_set.c.menuHideCtx = 0;
            changed();
        }, !menuOrderIsDefault() || !menuShownAll());
        c.y += 38 * S;
    }
    note(c, L"ヘッダーのボタンは絵と 1 文字で出します。マウスを乗せると名前（ホットキーがあればそれも）が出ます。オンのボタンは橙、今は押せないボタンは薄く出ます。配信モードでは、本体の上にヘッダーの分の黒い段をいつも取り、マウスを乗せている間だけそこにヘッダーを出します (OBS ブラウザソースには段もヘッダーも出ません)");

    section(c, L"ホットキー", L"どのアプリを使っていても効きます");
    static const wchar_t *HK[4] = {L"モードの切り替え", L"クリックを通す", L"全部隠す", L"ロック"};
    for (int i = 0; i < 4; i++) {
        rowLabel(c, HK[i], true);
        float cy = c.y + 18 * S;
        RectF r(c.x1, cy - 14 * S, 170 * S, 28 * S);
        bool  cap = capture == i;
        fillRound(c.g, r, 5 * S, cap ? Color(255, 0x14, 0x15, 0x17) : SEL);
        strokeRound(c.g, r, 5 * S, cap ? AC : LINE, cap ? 2 : 1);
        tx::draw(c.g, cap ? L"キーを押してください" : hkText(i), r.X + r.Width / 2, cy, c.fs * 0.9f, cap ? AC : (g_set.c.hkVk[i] ? TX : DM), !cap, 1);
        hit(r, [i] {
            capture = i;
            unregisterHotkeys(g_hwnd); // 取り込み中は今の組み合わせも押せるように外す
            SetFocus(wnd);
            say(L"Ctrl か Alt を含めて押してください。Esc でやめる、BackSpace で「なし」", false);
        });
        float x = c.x1 + 180 * S;
        if (g_set.c.hkVk[i] && !cap) button(c, x, cy, L"なしにする", [i] { g_set.c.hkVk[i] = 0; registerHotkeys(g_hwnd); changed(); });
        c.y += 36 * S;
        if (g_hkFail & (1u << i)) { // 登録できなかったときは欄の下に
            tx::draw(c.g, L"⚠ ほかのアプリが同じ組み合わせを使っています。別の組み合わせにしてください", c.x1, c.y + 6 * S, c.fs * 0.8f, C_WARN, false, 0);
            c.y += 22 * S;
        }
    }
}

// 「よく押すキー」タブ
static void tabStats(Ctx &c) {
    Common &k = g_set.c;
    section(c, L"よく押すキー", L"日ごとにキーの位置ごとの回数だけを数えます (打った文章は残りません)");
    toggle(c, L"集計する", true, k.statsOn);
    {
        rowLabel(c, L"これまでの集計", true);
        wstring since = g_statsSince.empty() ? L"まだありません" : fromUtf8(g_statsSince) + L" から";
        tx::draw(c.g, since, c.x1, c.y + 18 * S, c.fs * 0.9f, TX, false, 0);
        button(c, c.x1 + 150 * S, c.y + 18 * S, L"集計を消す…", [] {
            wstring q = L"これまでの集計（" + (g_statsSince.empty() ? wstring(L"—") : fromUtf8(g_statsSince)) + L" から）をすべて消します。元に戻せません。";
            if (mbox(wnd, q.c_str(), L"GBC24 Viewer", MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) != IDOK) return;
            g_stats.clear();
            g_statsSince.clear();
            g_statsDirty = true;
            statsSave();
            InvalidateRect(g_hwnd, nullptr, FALSE);
            InvalidateRect(wnd, nullptr, FALSE);
        }, !g_stats.empty());
        c.y += 36 * S;
    }
}

static void tabAbout(Ctx &c) {
    section(c, L"GBC24 Viewer");
    auto line = [&](const wstring &a, const wstring &b) {
        tx::draw(c.g, a, c.x0 + 8 * S, c.y + 14 * S, c.fs * 0.9f, DM, false, 0);
        tx::draw(c.g, b, c.x0 + 150 * S, c.y + 14 * S, c.fs * 0.9f, TX, false, 0);
        c.y += 28 * S;
    };
    line(L"版", L"1.4.0");
    {
        Model m;
        EnterCriticalSection(&g_lock);
        m.link = g_model.link; m.info = g_model.info; m.isVial = g_model.isVial;
        LeaveCriticalSection(&g_lock);
        wstring fw = L"つながっていません";
        if (g_demo) fw = L"デモ表示";
        else if (m.info.valid) {
            wchar_t d[32];
            swprintf(d, 32, L"20%02d-%02d-%02d", m.info.year, m.info.month, m.info.day);
            fw = wstring(m.isVial ? L"Vial" : L"QMK") + L"・" + (m.info.mcu == 0 ? L"ATmega32U4" : (m.info.mcu == 1 ? L"RP2040" : L"?")) + L"・" + d;
        }
        line(L"接続中のファーム", fw);
    }
    line(L"何をするもの", L"GBC24 の入力を画面に映します (QMK / Vial のファーム)");
    line(L"ライセンス", L"CC BY-NC-SA 4.0 (GBC24 のリポジトリと同じ。同梱の LICENSE を参照)");
    line(L"フォント", L"Noto Sans JP (SIL Open Font License 1.1。同梱の OFL.txt を参照)");
    line(L"ランタイム", L"mingw-w64・GCC のランタイム (同梱の THIRD-PARTY-NOTICES.txt を参照)");
    wchar_t dir[MAX_PATH];
    wcscpy(dir, g_ini);
    if (wchar_t *s = wcsrchr(dir, L'\\')) *s = 0;
    line(L"設定の場所", dir);
    c.y += 10 * S;
    float x = c.x0 + 8 * S, cy = c.y + 18 * S;
    x += button(c, x, cy, L"新しい版を見る (GitHub)", [] { ShellExecuteW(wnd, L"open", L"https://github.com/kushima8/GBC24/releases", nullptr, nullptr, SW_SHOWNORMAL); }) + 8 * S;
    button(c, x, cy, L"設定のフォルダを開く", [] {
        wchar_t d[MAX_PATH];
        wcscpy(d, g_ini);
        if (wchar_t *s = wcsrchr(d, L'\\')) *s = 0;
        ShellExecuteW(wnd, L"open", d, nullptr, nullptr, SW_SHOWNORMAL);
    });
    c.y += 40 * S;

    static bool withData = false;
    section(c, L"設定の書き出し・読み込み", L"別の PC へ設定・別名称・隠すキーを移せます");
    toggle(c, L"過去のキー配置と集計も含める", false, withData);
    {
        float x2 = c.x0 + 8 * S, cy2 = c.y + 18 * S;
        x2 += button(c, x2, cy2, L"設定を書き出す…", [] { exportSettings(wnd, withData); }) + 8 * S;
        x2 += button(c, x2, cy2, L"設定を読み込む…", [] { importSettings(wnd); InvalidateRect(wnd, nullptr, FALSE); }) + 8 * S;
        button(c, x2, cy2, L"読み込む前に戻す…", [] { restoreBackup(wnd); InvalidateRect(wnd, nullptr, FALSE); }, hasBackup());
        c.y += 40 * S;
    }
    section(c, L"困ったとき");
    {
        float x2 = c.x0 + 8 * S, cy2 = c.y + 18 * S;
        x2 += button(c, x2, cy2, L"説明書を開く", [] { ShellExecuteW(nullptr, L"open", MANUAL_URL, nullptr, nullptr, SW_SHOWNORMAL); }) + 8 * S;
        button(c, x2, cy2, L"初回の案内をもう一度見る", [] { showGuide(); });
        c.y += 40 * S;
    }
    {
        float x2 = c.x0 + 8 * S, cy2 = c.y + 18 * S;
        x2 += button(c, x2, cy2, L"診断情報をコピー", [] { copyDiagnostics(wnd); say(L"診断情報をコピーしました。問い合わせに貼ってください（ログファイルも添えてください）", false); }) + 8 * S;
        button(c, x2, cy2, L"ログフォルダを開く", [] { openFolder(logDir()); });
        c.y += 40 * S;
    }
}

// 過去のキー配置: 記録の一覧 (日時・名前とメモ・ファーム・今と違うキーの数)
static void tabRecords(Ctx &c) {
    Model m;
    EnterCriticalSection(&g_lock);
    m = g_model;
    LeaveCriticalSection(&g_lock);
    section(c, L"記録の一覧", L"見るだけの記録です。キー配置の変更は Remap／Vial で");
    {
        float x = c.x0 + 8 * S, cy = c.y + 18 * S;
        x += button(c, x, cy, L"今のキー配置を保存", [] { saveMapNow(); }, m.keymapValid, true) + 10 * S;
        tx::draw(c.g, L"自動の記録は新しい 50 件まで。手動で保存した記録は消えません", x, cy, c.fs * 0.8f, DM, false, 0);
        c.y += 44 * S;
    }
    if (g_recs.empty()) { note(c, L"まだ記録がありません。つないでキー配置が変わると自動で記録します"); return; }
    Record now = m.keymapValid ? recFromModel(m, false) : Record();
    for (size_t i = 0; i < g_recs.size(); i++) {
        Record &r = g_recs[i];
        float   y = c.y, x = c.x0 + 8 * S;
        RectF   card(c.x0, y, c.w, 104 * S);
        fillRound(c.g, card, 8 * S, (int)i == g_recShown ? Color(255, 0x33, 0x30, 0x24) : PANEL);
        strokeRound(c.g, card, 8 * S, (int)i == g_recShown ? AC : LINE, 1);
        tx::draw(c.g, recWhen(r), x + 6 * S, y + 16 * S, c.fs * 0.95f, TX, true, 0);
        wstring kind = wstring(r.manual ? L"手動" : L"自動") + L"・" + (r.pointing == (int)Pointing::Trackball ? L"トラックボール" : L"ジョイスティック") +
                       L"・" + (r.mcu == 1 ? L"RP2040" : L"ATmega32U4") + L"・" + (r.vial ? L"Vial" : L"QMK");
        tx::draw(c.g, kind, x + 150 * S, y + 16 * S, c.fs * 0.78f, DM, false, 0);
        wstring diff = !m.keymapValid ? L"今と比べられません" : !sameKind(r, now) ? L"今と違う種類の本体" : L"今と違うキー " + std::to_wstring(recDiff(r, now)) + L" 個";
        tx::draw(c.g, diff, c.x0 + c.w - 12 * S, y + 16 * S, c.fs * 0.8f, AC, true, 2);
        // 名前 (20 文字) とメモ (100 文字)
        wchar_t key[32];
        swprintf(key, 32, L"rn%ls", r.file.c_str());
        tx::draw(c.g, L"名前", x + 6 * S, y + 46 * S, c.fs * 0.8f, DM, false, 0);
        field(c, key, x + 44 * S, y + 32 * S, 210 * S, 28 * S, r.name, recWhen(r), 3, [i](const wstring &v) {
            if (i >= g_recs.size()) return;
            g_recs[i].name = v;
            recWrite(g_recs[i]);
            InvalidateRect(g_hwnd, nullptr, FALSE);
        });
        tx::draw(c.g, std::to_wstring(nameLen(r.name)) + L" / 20", x + 260 * S, y + 46 * S, c.fs * 0.72f, DM, false, 0);
        swprintf(key, 32, L"rm%ls", r.file.c_str());
        tx::draw(c.g, L"メモ", x + 6 * S, y + 80 * S, c.fs * 0.8f, DM, false, 0);
        float mw = c.w - 44 * S - 220 * S;
        field(c, key, x + 44 * S, y + 66 * S, mw, 28 * S, r.memo, L"メモなし", 4, [i](const wstring &v) {
            if (i >= g_recs.size()) return;
            g_recs[i].memo = v;
            recWrite(g_recs[i]);
        });
        tx::draw(c.g, std::to_wstring(nameLen(r.memo)) + L" / 100", x + 50 * S + mw, y + 80 * S, c.fs * 0.72f, DM, false, 0);
        float bx = c.x0 + c.w - 12 * S;
        float dw = tx::em(L"削除…", false) * c.fs * 0.92f + 28 * S;
        button(c, bx - dw, y + 80 * S, L"削除…", [i] {
            if (i >= g_recs.size()) return;
            Record &r = g_recs[i];
            wstring q = L"「" + recTitle(r) + L"」を削除しますか？\n" + recWhen(r) + L" の記録を消します。元に戻せません。";
            if (mbox(wnd, q.c_str(), L"GBC24 Viewer", MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) != IDOK) return;
            DeleteFileW((histDir() + L"\\" + r.file).c_str());
            if (g_recShown == (int)i) bandClose();
            else if (g_recShown > (int)i) g_recShown--;
            g_recs.erase(g_recs.begin() + i);
            InvalidateRect(wnd, nullptr, FALSE);
        });
        float sw = tx::em(L"表示", false) * c.fs * 0.92f + 28 * S;
        button(c, bx - dw - 8 * S - sw, y + 80 * S, L"表示", [i] {
            if (g_set.mode != 0) { say(L"記録の表示は通常モードでできます", true); return; }
            showRecord((int)i);
            InvalidateRect(wnd, nullptr, FALSE);
        });
        c.y += 112 * S;
    }
}

// 早見表: 入れるレイヤー・下地・形式を選んで書き出す
static void tabSheet(Ctx &c) {
    section(c, L"早見表", L"4 レイヤー分のキー配置と別名称を 1 枚に並べます");
    rowLabel(c, L"入れるレイヤー", false);
    {
        float x = c.x1, cy = c.y + 18 * S;
        for (int l = 0; l < 4; l++) {
            bool    on = (g_sheet.layers >> l) & 1;
            wstring t = layerTitle(l);
            float   w = tx::em(t, false) * c.fs * 0.88f + 24 * S, h = 28 * S;
            if (x + w > c.x0 + c.w && x > c.x1) { x = c.x1; cy += 36 * S; c.y += 36 * S; } // 入りきらなければ次の行へ
            RectF   r(x, cy - h / 2, w, h);
            fillRound(c.g, r, 14 * S, on ? AC : SEL);
            strokeRound(c.g, r, 14 * S, on ? AC : LINE, 1);
            tx::draw(c.g, t, x + w / 2, cy, c.fs * 0.88f, on ? ON : TX, on, 1);
            hit(r, [l] {
                unsigned v = g_sheet.layers ^ (1u << l);
                if (v) g_sheet.layers = v; // 1 つは残す
                InvalidateRect(wnd, nullptr, FALSE);
            });
            x += w + 8 * S;
        }
        c.y += 36 * S;
    }
    int bgSel = g_sheet.white ? 1 : 0, fmt = g_sheet.pdf ? 0 : 1;
    rowLabel(c, L"並び", false);
    segAt(c, c.x1, c.y + 18 * S, {L"実際の配置", L"縦", L"横"}, 2 - sheetArr(), [](int v) { g_sheet.arr = 2 - v; InvalidateRect(wnd, nullptr, FALSE); });
    c.y += 36 * S;
    rowLabel(c, L"下地", false);
    segAt(c, c.x1, c.y + 18 * S, {L"今の色", L"白"}, bgSel, [](int v) { g_sheet.white = v == 1; InvalidateRect(wnd, nullptr, FALSE); });
    c.y += 36 * S;
    rowLabel(c, L"形式", false);
    segAt(c, c.x1, c.y + 18 * S, {L"PDF", L"PNG"}, fmt, [](int v) { g_sheet.pdf = v == 0; InvalidateRect(wnd, nullptr, FALSE); });
    c.y += 36 * S;
    note(c, g_sheet.pdf ? L"PDF は文字も図形のまま書くので、拡大してもぼやけません" : L"PNG は A4 を 300dpi 相当の大きさで書き出します");
    if (g_recShown >= 0) note(c, L"今は過去のキー配置を表示していますが、今のキー配置で書き出します");
    note(c, wstring(sheetArr() == 0 ? L"横は A4 横" : L"縦・実際の配置は A4 縦") + L"で書きます。初めの並びは今の本体の並びです");
    {
        float x = c.x0 + 8 * S, cy = c.y + 20 * S;
        button(c, x, cy, L"書き出す…", [] { exportSheet(wnd); }, true, true);
        c.y += 46 * S;
    }
    // プレビュー
    SIZE  pg = sheetPage();
    float pw = std::min(c.w - 16 * S, 520 * S), ph = 300 * S;
    float sc = std::min(pw / pg.cx, ph / pg.cy);
    float px = c.x0 + 8 * S, py = c.y;
    GraphicsState gs = c.g.Save();
    c.g.TranslateTransform(px, py);
    c.g.ScaleTransform(sc, sc);
    drawSheet(c.g, g_sheet);
    c.g.Restore(gs);
    strokeRound(c.g, RectF(px, py, pg.cx * sc, pg.cy * sc), 2 * S, LINE, 1);
    c.y += pg.cy * sc + 16 * S;
}

// 「初期設定に戻す」: 今のタブの項目だけを、変えているモードの既定に戻す
static void resetTab() {
    wstring what = tab == T_NORMAL ? L"通常モードの表示の項目を" : tab == T_STREAM ? L"配信モードの表示の項目を" : wstring(L"「") + TABS[tab] + L"」の項目を";
    wstring q = what + L"初期設定に戻します" + (tab == T_NAMES ? L"\n（別名称そのものは消えません）" : L"") + (tab == T_NORMAL ? L"\n（キーごとに隠したものはそのままです）" : L"") + L"。";
    if (mbox(wnd, q.c_str(), L"GBC24 Viewer", MB_OKCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2) != IDOK) return;
    ModeSet d;
    if (em == 1) { d.transp = true; d.infoMask = 0; d.topmost = true; } // 配信モードの初めは最前面
    ModeSet &m = g_set.ms[em];
    Common   dc;
    Common  &c = g_set.c;
    if (tab == T_NORMAL || tab == T_STREAM) {
        g_set.ms[0].arr = g_set.ms[1].arr = d.arr; // 並び・拡大率・全部隠すは両モード共通なので、両方を戻す
        g_set.ms[0].zoom = g_set.ms[1].zoom = d.zoom;
        g_set.ms[0].hideAll = g_set.ms[1].hideAll = d.hideAll;
        m.topmost = d.topmost; m.infoOn = d.infoOn; m.infoMask = d.infoMask;
        m.tdRow = d.tdRow; m.history = d.history; m.histCount = d.histCount; m.histSec = d.histSec;
        if (em == 0) c.showHiddenNormal = dc.showHiddenNormal;
        if (em == 1) c.iconShow = dc.iconShow; // 状態アイコン (配信モードだけ)
        if (em == 1) {
            m.transp = d.transp; m.opacity = d.opacity; m.clickThru = false;
            m.lock = true; // 配信モードの初めはロック
            c.streamTabs = dc.streamTabs; c.balloonStream = dc.balloonStream; c.offNothing = dc.offNothing; c.clickWarn = dc.clickWarn;
            if (c.obsOn) { c.obsOn = false; obs::stop(); }
            c.obsPort = dc.obsPort;
        }
        if (em == g_set.mode) applyMode(g_hwnd);
        else applySize(g_hwnd);
    } else if (tab == T_COLOR) {
        memcpy(g_set.ms[0].col, COL_DEF, sizeof(g_set.ms[0].col));
        memcpy(g_set.ms[1].col, COL_DEF, sizeof(g_set.ms[1].col));
        c.chroma = RGB(0, 255, 0);
    } else if (tab == T_NAMES) {
        c.symLayout = dc.symLayout;
        for (int i = 0; i < 4; i++) c.layerName[i].clear();
        c.showOrig = dc.showOrig;
    } else if (tab == T_MENU) {
        c.menuOrder = dc.menuOrder;
        c.menuHideHdr = c.menuHideCtx = 0;
        memcpy(c.hkMods, dc.hkMods, sizeof(c.hkMods));
        memcpy(c.hkVk, dc.hkVk, sizeof(c.hkVk));
        registerHotkeys(g_hwnd);
        if (g_set.mode == 0) applySize(g_hwnd);
    } else if (tab == T_MOTION) {
        c.keyFadeMs = dc.keyFadeMs; c.dialFadeMs = dc.dialFadeMs;
        c.showNeedle = dc.showNeedle; c.showCount = dc.showCount; c.invertDial = dc.invertDial;
        c.readRate = dc.readRate; g_readRate = 0;
        c.pauseOnOther = dc.pauseOnOther; g_pauseOnOther = c.pauseOnOther;
        if (c.autostart) { c.autostart = false; setAutostart(false); }
    } else if (tab == T_STATS) c.statsOn = dc.statsOn;
    changed(true);
}

// もう一方のモードへ写す (表示・色・動きの項目。窓の位置と大きさ、配信モードだけの項目は写さない)
static void copyToOther() {
    int     o = 1 - em;
    wstring q = wstring(L"今の") + (em ? L"配信" : L"通常") + L"モードの表示の設定を、" + (o ? L"配信" : L"通常") +
                L"モードに写します。\n" + (o ? L"配信" : L"通常") + L"モードの今の設定は上書きされます（窓の位置と大きさはそのまま）。";
    if (mbox(wnd, q.c_str(), L"GBC24 Viewer", MB_OKCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2) != IDOK) return;
    ModeSet &a = g_set.ms[em], &b = g_set.ms[o];
    b.arr = a.arr; b.hideAll = a.hideAll; b.topmost = a.topmost; b.infoOn = a.infoOn; b.infoMask = a.infoMask; b.tdRow = a.tdRow;
    if (o == g_set.mode) applyMode(g_hwnd);
    changed();
    say(wstring(o ? L"配信" : L"通常") + L"モードに写しました", false);
}

static void paint(Graphics &g, int W, int H) {
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAlias);
    g.Clear(BG);
    hits.clear();
    grips.clear();
    float fs = 14.5f * S, tabW = 196 * S, top = 58 * S, foot = 56 * S;
    // 上: どちらのモードの設定か
    if (tab == T_NORMAL) em = 0; // モードごとに持つのは表示のタブの項目だけ (ほかのタブは両モード共通)
    if (tab == T_STREAM) em = 1;
    tx::draw(g, L"設定", 20 * S, top / 2, fs * 1.3f, TX, true, 0);
    Ctx hc{g, 0, 0, 0, 0, fs};
    if (tab <= T_STREAM) { // 表示のタブだけ: もう一方のモードへ写す
        const wchar_t *t = em ? L"通常モードへ写す…" : L"配信モードへ写す…";
        float bx = W - 20 * S - (tx::em(t, false) * fs * 0.92f + 28 * S);
        button(hc, bx, top / 2, t, copyToOther);
    }
    Pen ln(LINE, 1);
    g.DrawLine(&ln, 0.0f, top, (float)W, top);
    // 左のタブ
    fillRound(g, RectF(0, top, tabW, H - top - foot), 0, PANEL);
    for (int i = 0; i < TABN; i++) {
        float gap = (i >= T_RECS ? 12 * S : 0) + (i >= T_ABOUT ? 12 * S : 0); // 設定 / 道具 / この EXE について で分ける
        RectF r(10 * S, top + 10 * S + i * 38 * S + gap, tabW - 20 * S, 34 * S);
        if (i == tab) fillRound(g, r, 6 * S, SEL);
        if (i == tab) fillRound(g, RectF(r.X, r.Y + 8 * S, 3 * S, r.Height - 16 * S), 1.5f * S, AC);
        float room = r.Width - 30 * S, tf = std::min(fs, room / std::max(tx::em(TABS[i], i == tab), 0.1f));
        tx::draw(g, TABS[i], r.X + 16 * S, r.Y + r.Height / 2, tf, i == tab ? TX : DM, i == tab, 0);
        if (i == g_set.mode) circle(g, r.GetRight() - 10 * S, r.Y + r.Height / 2, 3.5f * S, C_ACC); // 今の本体のモードのタブに橙の点
        hit(r, [i] {
            endEdit(true);
            tab = i;
            scroll = 0;
            InvalidateRect(wnd, nullptr, FALSE);
        });
    }
    // 中身 (スクロールする)
    RectF area(tabW, top, W - tabW, H - top - foot);
    GraphicsState gs = g.Save();
    g.SetClip(area);
    Ctx c{g, tabW + 28 * S, tabW + 28 * S + 250 * S, W - tabW - 56 * S, top + 4 * S - scroll, fs};
    size_t h0 = hits.size();
    if (tab <= T_STREAM) tabView(c);
    else if (tab == T_COLOR) tabColor(c);
    else if (tab == T_NAMES) tabNames(c);
    else if (tab == T_MENU) tabMenu(c);
    else if (tab == T_MOTION) tabMotion(c);
    else if (tab == T_RECS) tabRecords(c);
    else if (tab == T_SHEET) tabSheet(c);
    else if (tab == T_STATS) tabStats(c);
    else tabAbout(c);
    contentH = (int)(c.y + scroll - top + 20 * S);
    // 見えていない所はクリックできないように
    for (size_t i = h0; i < hits.size(); i++)
        if (hits[i].r.GetBottom() < area.Y || hits[i].r.Y > area.GetBottom()) hits[i].fn = nullptr;
    grips.erase(std::remove_if(grips.begin(), grips.end(), [&](const Grip &gp) { return gp.r.GetBottom() < area.Y || gp.r.Y > area.GetBottom(); }), grips.end());
    g.Restore(gs);
    int maxS = std::max(0, contentH - (int)area.Height);
    if (maxS > 0) { // スクロールバー
        float th = area.Height * area.Height / contentH, ty = area.Y + (area.Height - th) * scroll / maxS;
        fillRound(g, RectF(W - 8 * S, ty + 2, 4 * S, th - 4), 2 * S, LINE);
    }
    // 下: 知らせ、初期設定に戻す、閉じる
    g.DrawLine(&ln, 0.0f, H - foot, (float)W, H - foot);
    Ctx fc{g, 0, 0, 0, 0, fs};
    button(fc, 20 * S, H - foot / 2, L"初期設定に戻す…", resetTab, tab <= T_MOTION || tab == T_STATS);
    float cw = tx::em(L"閉じる", true) * fs * 0.92f + 28 * S;
    button(fc, W - 20 * S - cw, H - foot / 2, L"閉じる", [] { DestroyWindow(wnd); }, true, true);
    if (!msg.empty() && GetTickCount() - msgAt < 6000) {
        float mx = 20 * S + tx::em(L"初期設定に戻す…", false) * fs * 0.92f + 48 * S;
        tx::draw(g, (msgWarn ? L"⚠ " : L"") + msg, mx, H - foot / 2, fs * 0.85f, msgWarn ? C_WARN : DM, false, 0);
    }
}

static void endCapture() {
    capture = -1;
    registerHotkeys(g_hwnd);
    InvalidateRect(wnd, nullptr, FALSE);
}

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC         dc = BeginPaint(h, &ps);
            RECT        rc;
            GetClientRect(h, &rc);
            if (rc.right > 0 && rc.bottom > 0) {
                Bitmap   bmp(rc.right, rc.bottom, PixelFormat32bppPARGB);
                Graphics mg(&bmp);
                paint(mg, rc.right, rc.bottom);
                Graphics sg(dc);
                sg.DrawImage(&bmp, 0, 0);
            }
            EndPaint(h, &ps);
            return 0;
        }
        case WM_ERASEBKGND: return 1;
        case WM_LBUTTONDOWN: {
            float x = (float)(short)LOWORD(lp), y = (float)(short)HIWORD(lp);
            if (capture >= 0) endCapture();
            for (auto &gp : grips) // メニューの並びのつまみ (右クリック／ヘッダーの切り替えは hits で受ける)
                if (gp.r.Contains(x, y)) {
                    bool onHit = false;
                    for (auto &ht : hits)
                        if (ht.fn && ht.r.Contains(x, y)) onHit = true;
                    if (onHit) break;
                    if (editing) endEdit(true);
                    dragPos = dragTo = gp.pos;
                    dragOff = y - gp.r.Y;
                    SetCapture(h);
                    InvalidateRect(h, nullptr, FALSE);
                    return 0;
                }
            for (int i = (int)hits.size() - 1; i >= 0; i--)
                if (hits[i].fn && hits[i].r.Contains(x, y)) {
                    auto fn = hits[i].fn;
                    fn();
                    return 0;
                }
            if (editing) endEdit(true);
            return 0;
        }
        case WM_MOUSEMOVE:
            if (dragPos >= 0) {
                float y = (float)(short)HIWORD(lp);
                int   n = (int)menuOrderNow().size();
                int   to = std::clamp((int)floorf((y - dragOff - listTop) / listRowH + 0.5f), 0, n - 1);
                if (to != dragTo) { dragTo = to; InvalidateRect(h, nullptr, FALSE); }
                return 0;
            }
            break;
        case WM_LBUTTONUP:
            if (dragPos >= 0) {
                auto o = menuOrderNow();
                int  from = dragPos, to = dragTo;
                dragPos = dragTo = -1;
                ReleaseCapture();
                if (from != to && from >= 0 && from < (int)o.size()) {
                    int v = o[from];
                    o.erase(o.begin() + from);
                    o.insert(o.begin() + std::clamp(to, 0, (int)o.size()), v);
                    g_set.c.menuOrder = o;
                    changed();
                }
                InvalidateRect(h, nullptr, FALSE);
                return 0;
            }
            break;
        case WM_CAPTURECHANGED:
            if (dragPos >= 0) { dragPos = dragTo = -1; InvalidateRect(h, nullptr, FALSE); }
            break;
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT) {
                POINT p;
                GetCursorPos(&p);
                ScreenToClient(h, &p);
                if (dragPos >= 0) { SetCursor(LoadCursor(nullptr, IDC_SIZENS)); return TRUE; }
                {
                    bool onHit = false;
                    for (auto &ht : hits)
                        if (ht.fn && ht.r.Contains((float)p.x, (float)p.y)) onHit = true;
                    if (!onHit)
                        for (auto &gp : grips)
                            if (gp.r.Contains((float)p.x, (float)p.y)) { SetCursor(LoadCursor(nullptr, IDC_SIZEALL)); return TRUE; }
                }
                for (auto &ht : hits)
                    if (ht.fn && ht.r.Contains((float)p.x, (float)p.y)) { SetCursor(LoadCursor(nullptr, IDC_HAND)); return TRUE; }
                SetCursor(LoadCursor(nullptr, IDC_ARROW));
                return TRUE;
            }
            break;
        case WM_MOUSEWHEEL: {
            RECT rc;
            GetClientRect(h, &rc);
            int maxS = std::max(0, contentH - (int)(rc.bottom - 114 * S));
            int ns = std::clamp(scroll - GET_WHEEL_DELTA_WPARAM(wp) * (int)(60 * S) / WHEEL_DELTA, 0, maxS);
            if (ns != scroll) {
                if (editing) endEdit(true);
                scroll = ns;
                InvalidateRect(h, nullptr, FALSE);
            }
            return 0;
        }
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            if (capture >= 0) {
                UINT vk = (UINT)wp;
                if (vk == VK_CONTROL || vk == VK_MENU || vk == VK_SHIFT || vk == VK_LWIN || vk == VK_RWIN) return 0;
                UINT mods = 0;
                if (GetKeyState(VK_CONTROL) & 0x8000) mods |= MOD_CONTROL;
                if (GetKeyState(VK_MENU) & 0x8000) mods |= MOD_ALT;
                if (GetKeyState(VK_SHIFT) & 0x8000) mods |= MOD_SHIFT;
                if ((GetKeyState(VK_LWIN) | GetKeyState(VK_RWIN)) & 0x8000) mods |= MOD_WIN;
                if (vk == VK_ESCAPE && !mods) { say(L"", false); endCapture(); return 0; }
                if ((vk == VK_BACK || vk == VK_DELETE) && !mods) {
                    g_set.c.hkVk[capture] = 0;
                    say(L"", false);
                    endCapture();
                    changed();
                    return 0;
                }
                if (!(mods & (MOD_CONTROL | MOD_ALT | MOD_WIN))) { say(L"Ctrl か Alt を含めてください（文字の入力とぶつかるため）", true); return 0; }
                for (int i = 0; i < 4; i++)
                    if (i != capture && g_set.c.hkVk[i] == vk && g_set.c.hkMods[i] == mods) { say(L"ほかのホットキーと同じ組み合わせです", true); return 0; }
                int idx = capture;
                g_set.c.hkMods[idx] = mods;
                g_set.c.hkVk[idx] = vk;
                endCapture();
                say(g_hkFail & (1u << idx) ? L"その組み合わせはほかのアプリが使っています" : L"", g_hkFail & (1u << idx));
                changed();
                return 0;
            }
            if (wp == VK_ESCAPE) { DestroyWindow(h); return 0; }
            break;
        case WM_SYSCHAR:
        case WM_CHAR:
            if (capture >= 0) return 0;
            break;
        case WM_COMMAND:
            if (LOWORD(wp) == 50 && HIWORD(wp) == EN_CHANGE) onEditChange();
            return 0;
        case WM_APP + 7:
            if (editing && GetFocus() != edit) endEdit(true);
            return 0;
        case WM_CTLCOLOREDIT:
            SetTextColor((HDC)wp, RGB(0xDE, 0xE0, 0xE4));
            SetBkColor((HDC)wp, RGB(0x14, 0x15, 0x17));
            if (!editBrush) editBrush = CreateSolidBrush(RGB(0x14, 0x15, 0x17));
            return (LRESULT)editBrush;
        case WM_TIMER: { // キー配置が変わったら別名称の一覧を描き直す・知らせを消す
            unsigned seq;
            EnterCriticalSection(&g_lock);
            seq = g_model.seq;
            LeaveCriticalSection(&g_lock);
            if ((tab == T_NAMES && seq != lastSeq && !editing) || (!msg.empty() && GetTickCount() - msgAt > 6000)) {
                if (GetTickCount() - msgAt > 6000) msg.clear();
                InvalidateRect(h, nullptr, FALSE);
            }
            lastSeq = seq;
            return 0;
        }
        case WM_DPICHANGED: {
            S = HIWORD(wp) / 96.0f;
            RECT *r = (RECT *)lp;
            SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        case WM_GETMINMAXINFO: {
            MINMAXINFO *mi = (MINMAXINFO *)lp;
            mi->ptMinTrackSize = {(LONG)(720 * S), (LONG)(480 * S)};
            return 0;
        }
        case WM_SIZE:
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case WM_DESTROY:
            if (capture >= 0) { capture = -1; registerHotkeys(g_hwnd); }
            editing = false;
            edit = nullptr;
            wnd = nullptr;
            return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

} // namespace st

// 設定の画面を開く (開いていれば前に出す)。tab: 最初に開くタブ
static void openSettings(int tab = -1) {
    if (tab >= 0) st::tab = tab;
    if (st::wnd) {
        ShowWindow(st::wnd, SW_SHOWNORMAL);
        SetForegroundWindow(st::wnd);
        InvalidateRect(st::wnd, nullptr, FALSE);
        return;
    }
    static bool reg = false;
    HINSTANCE   inst = GetModuleHandleW(nullptr);
    if (!reg) {
        WNDCLASSW wc = {};
        wc.lpfnWndProc = st::proc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(IDI_APP));
        wc.lpszClassName = L"GBC24ViewerSettings";
        RegisterClassW(&wc);
        reg = true;
    }
    if (tab < 0 && st::tab <= 1) st::tab = g_set.mode; // 表示のタブは今のモードのものから
    st::em = st::tab == 1 ? 1 : 0;
    st::scroll = 0;
    st::S = dpiOf(g_hwnd) / 96.0f;
    int w = (int)(860 * st::S), h = (int)(640 * st::S);
    // 本体を持ち主にする (本体が「いつも手前」でも設定の窓が下に隠れないように)。タスクバーには別に出す
    st::wnd = CreateWindowExW(WS_EX_APPWINDOW, L"GBC24ViewerSettings", L"GBC24 Viewer の設定", WS_OVERLAPPEDWINDOW & ~WS_MAXIMIZEBOX, CW_USEDEFAULT, CW_USEDEFAULT, w, h,
                              g_hwnd, nullptr, inst, nullptr);
    if (!st::wnd) return;
    // タイトルバーを暗く (Windows 10 20H1 以降)
    if (HMODULE dwm = LoadLibraryW(L"dwmapi.dll")) {
        typedef HRESULT(WINAPI * F)(HWND, DWORD, LPCVOID, DWORD);
        if (F f = (F)GetProcAddress(dwm, "DwmSetWindowAttribute")) {
            BOOL dark = TRUE;
            f(st::wnd, 20, &dark, sizeof(dark));
        }
    }
    { // 本体の窓を基準に出す: 本体の右に入れば右、だめなら左、どちらも入らなければ空きの広いほうの画面の端。上は本体の上にそろえる
        RECT work, mr = mainBox(work), wr;
        GetWindowRect(st::wnd, &wr);
        int  W = wr.right - wr.left, H = wr.bottom - wr.top, gap = (int)(8 * st::S), x;
        bool hasMain = mr.right > mr.left;
        if (hasMain && mr.right + gap + W <= work.right) x = mr.right + gap;
        else if (hasMain && mr.left - gap - W >= work.left) x = mr.left - gap - W;
        else if (hasMain) x = work.right - mr.right >= mr.left - work.left ? work.right - W : work.left; // 横に置けないときは、空きの広いほうの画面の端に寄せる (本体がなるべく見えるように)
        else x = (mr.left + mr.right - W) / 2;
        int y = hasMain ? mr.top : (mr.top + mr.bottom - H) / 2;
        x = std::max((int)work.left, std::min(x, (int)work.right - W));
        y = std::max((int)work.top, std::min(y, (int)work.bottom - H));
        SetWindowPos(st::wnd, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    SetTimer(st::wnd, 1, 300, nullptr);
    ShowWindow(st::wnd, SW_SHOWNORMAL);
    SetForegroundWindow(st::wnd);
}
