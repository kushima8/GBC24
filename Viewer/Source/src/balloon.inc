// GBC24 Viewer: 吹き出し (仕様書「吹き出し（通常モード）」「キーごとに隠す」)。main.cpp の settings.inc の後で #include する
//
// キー・十字・スティックの押込・ダイヤルの札をクリックすると、その部分の詳しい情報を出す。
// 通常モード: 本体とは別の小さな窓に出す (本体の窓に入らなくても、はみ出して全部出せる)。
// 配信モード: 本体の中に描く (「吹き出しを配信に映す」がオンなら、ウィンドウキャプチャにも映る)。窓に入らなければ小さくする。

namespace bl {

static bool    open = false;
static bool    viewOnly = false;   // 配信モード: 見るだけ (入力欄と「このキーを隠す」は出さない)
static int     row = -1, col = -1, enc = -1;
static int     layer = 0;          // 開いたときのレイヤー
static RectF   anchor;             // クリックした部分
static bool    expanded = false;   // 「他のレイヤー ▸」を開いているか
static DWORD   openedAt = 0;
static RectF   box;                // 吹き出しの本体 (描いた窓のクライアント座標)
static HWND    pop = nullptr;      // 通常モードの吹き出しの窓
static POINT   popOrg = {0, 0};    // その窓の左上 (画面の座標)
static float   popS = 1;           // その窓で描く大きさ
static bool    below = true;       // とがりが上 (部分の下に出している)
static HWND    edit = nullptr;
static WNDPROC editOld = nullptr;
static HFONT   font = nullptr;
static HBRUSH  brush = nullptr;
static bool    editing = false;
static uint16_t editCode = 0;
static wstring err;
static DWORD   errAt = 0;

struct Hit {
    RectF                 r;
    std::function<void()> fn;
};
static std::vector<Hit> hits;

static bool inPopup() { return open && !viewOnly; } // 別の窓に出しているか
static void layoutPopup();
static void redraw() {
    if (inPopup()) layoutPopup();
    else if (pop && IsWindowVisible(pop)) ShowWindow(pop, SW_HIDE);
    InvalidateRect(g_hwnd, nullptr, FALSE);
}

static void endEdit(bool commit);
static void close() {
    if (editing) endEdit(true);
    open = false;
    redraw();
}

// その部分の、レイヤー l での割り当て (透過はそのまま 0x0001 を返す)
static uint16_t rawCode(const Model &m, int l) {
    if (!m.keymapValid) return 0;
    l = std::min(l, m.layerCount - 1);
    return enc >= 0 ? m.enc[l][enc] : m.keymap[l][row][col];
}
// 実際に効く割り当て (透過なら下のレイヤーへ)
static uint16_t effCode(const Model &m, int l, int *from = nullptr) {
    l = std::min(l, std::max(0, m.layerCount - 1));
    while (l > 0 && rawCode(m, l) == 0x0001) l--;
    if (from) *from = l;
    return rawCode(m, l);
}
static int bitOf() { return enc >= 0 ? 40 + enc : hidBit(row, col); }
static wstring nameOf() { return enc >= 0 ? encPosText(enc) : posText(row, col); }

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
static wstring toEdit(const wstring &s) {
    wstring o;
    for (wchar_t c : s) {
        if (c == L'\n') o += L"\r\n";
        else o += c;
    }
    return o;
}
static void say(const wstring &s) {
    err = s;
    errAt = GetTickCount();
    redraw();
}

static LRESULT CALLBACK editProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_KEYDOWN && wp == VK_RETURN) {
        if (GetKeyState(VK_SHIFT) & 0x8000) { // Shift+Enter で 2 行目へ (改行は 1 つまで)
            if (fromEdit().find(L'\n') == wstring::npos) SendMessageW(h, EM_REPLACESEL, TRUE, (LPARAM)L"\r\n");
            else say(L"2 行までです");
        } else endEdit(true);
        return 0;
    }
    if (m == WM_KEYDOWN && wp == VK_ESCAPE) { endEdit(false); return 0; }
    if (m == WM_CHAR && (wp == L'\r' || wp == L'\n' || wp == 27)) return 0;
    if (m == WM_KILLFOCUS) {
        LRESULT r = CallWindowProcW(editOld, h, m, wp, lp);
        if (editing) SetTimer(pop, 7, 250, nullptr); // 少し待って、フォーカスが戻らなければ決定 (窓が前に出るときに一瞬外れることがある)
        return r;
    }
    return CallWindowProcW(editOld, h, m, wp, lp);
}

static void beginEdit(RectF r, uint16_t code, const wstring &text) {
    editCode = code;
    editing = true;
    float S = popS;
    if (!edit) {
        edit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL | ES_AUTOVSCROLL | ES_MULTILINE | ES_WANTRETURN, 0, 0, 10, 10, pop, (HMENU)60,
                               GetModuleHandleW(nullptr), nullptr);
        editOld = (WNDPROC)SetWindowLongPtrW(edit, GWLP_WNDPROC, (LONG_PTR)editProc);
    }
    if (font) DeleteObject(font);
    font = CreateFontW(-(int)(14 * S), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Yu Gothic UI");
    SendMessageW(edit, WM_SETFONT, (WPARAM)font, TRUE);
    MoveWindow(edit, (int)(r.X + 6 * S), (int)(r.Y + 3 * S), (int)(r.Width - 12 * S), (int)(r.Height - 6 * S), TRUE);
    SetWindowTextW(edit, toEdit(text).c_str());
    SendMessageW(edit, EM_SETSEL, 0, -1);
    ShowWindow(edit, SW_SHOW);
    SetFocus(edit);
    say(L"Shift+Enter で 2 行目。Enter で決定、Esc でやめる");
}
static void endEdit(bool commit) {
    if (!editing) return;
    editing = false;
    wstring t = fromEdit();
    ShowWindow(edit, SW_HIDE);
    SetFocus(inPopup() && pop ? pop : g_hwnd); // Esc で閉じられるように、吹き出しの窓に戻す
    if (commit) {
        wstring e;
        wstring c = cleanName(t, 1, &e);
        say(e);
        if (c.empty()) g_sets[g_curSet].a.erase(editCode);
        else g_sets[g_curSet].a[editCode] = c;
        saveNames();
        if (st::wnd) InvalidateRect(st::wnd, nullptr, FALSE);
    } else say(L"");
    redraw();
}
static void onEditChange() {
    if (!editing) return;
    wstring t = fromEdit(), e;
    wstring c = cleanName(t, 1, &e, false);
    if (c != t) {
        SetWindowTextW(edit, toEdit(c).c_str());
        int n = GetWindowTextLengthW(edit);
        SendMessageW(edit, EM_SETSEL, n, n);
        say(e);
    }
}

// 1 行の名前 (透過・未設定も言葉で)
static wstring codeWords(uint16_t kc) {
    if (kc == 0x0000) return L"なし（未設定）";
    if (kc == 0x0001) return L"透過";
    return aliasTextHold(kc);
}
// 1 行の名前。タップダンスは割り当ての行と同じ「E（Alt）」の形 (別名称がなければ)
static wstring codeWordsM(const Model &m, uint16_t kc) {
    if (kc >= 0x5700 && kc <= 0x57FF && !aliasOf(kc)) {
        TdDef t = tdOf(m, kc);
        if (t.valid) {
            Lbl     lb = keyLabel(kc, &t);
            wstring s;
            for (auto &x : lb.top) s += x + L"+";
            for (size_t j = 0; j < lb.main.size(); j++) s += (j ? L" " : L"") + lb.main[j];
            if (!lb.sub.empty()) { s += L"（"; for (auto &x : lb.sub) s += x; s += L"）"; }
            return s;
        }
    }
    return codeWords(kc);
}

// 吹き出しを組み立てる。area: 入れる範囲、anc: クリックした部分 (どちらも g の座標)。
// at があればその位置 (左上) に置く (とがりの向きは below のまま)。draw = false なら測るだけ。out に置いた本体の位置
static float render(Graphics &g, float S, RectF area, RectF anc, const PointF *at, bool draw, RectF &out) {
    ChromePal pal; // 吹き出しはいつも暗い下地
    Model m;
    EnterCriticalSection(&g_lock);
    m = g_model;
    LeaveCriticalSection(&g_lock);
    if (!m.keymapValid) return 0;
    float   W = std::min(330 * S, area.Width - 16.0f), pad = 12 * S, fs = 13 * S;
    int     from = layer;
    uint16_t raw = rawCode(m, layer), code = effCode(m, layer, &from);
    bool    hid = isHid(layer, bitOf());
    const wstring *al = aliasOf(code);
    TdDef   td = tdOf(m, code);
    Lbl     lb = keyLabel(code, &td);
    wstring orig;
    for (auto &t : lb.top) orig += t + L"+";
    for (size_t j = 0; j < lb.main.size(); j++) orig += (j ? L" " : L"") + lb.main[j];
    if (!lb.sub.empty()) { orig += L"（"; for (auto &t : lb.sub) orig += t; orig += L"）"; }
    if (code == 0) orig = L"なし（未設定）";

    // ---- 行を並べる (1 回目は高さを測るだけ)
    struct Row { float h; std::function<void(float y)> draw; };
    std::vector<Row> rows;
    float x0 = 0; // 描くときに決まる
    auto  text = [&](float x, float cy, const wstring &t, float size, Color c, bool bold, float maxw) {
        float s = std::min(size, maxw / std::max(tx::em(t, bold), 0.1f));
        tx::draw(g, t, x, cy, s, c, bold, 0);
    };
    // 見出し: 位置の名前とレイヤー、閉じる ×
    rows.push_back({30 * S, [&](float y) {
                        text(x0 + pad, y + 15 * S, nameOf(), fs * 1.15f, C_TEXT, true, W - 120 * S);
                        wstring lt = layerTitle(layer);
                        float   lw = std::min(tx::em(lt, false) * fs * 0.8f, 90 * S);
                        text(x0 + W - pad - 22 * S - lw, y + 15 * S, lt, fs * 0.8f, C_DIM, false, 90 * S);
                        RectF xr(x0 + W - pad - 18 * S, y + 6 * S, 18 * S, 18 * S);
                        Pen   pn(C_DIM, 1.6f * S);
                        g.DrawLine(&pn, xr.X + 4 * S, xr.Y + 4 * S, xr.GetRight() - 4 * S, xr.GetBottom() - 4 * S);
                        g.DrawLine(&pn, xr.GetRight() - 4 * S, xr.Y + 4 * S, xr.X + 4 * S, xr.GetBottom() - 4 * S);
                        hits.push_back({xr, [] { close(); }});
                    }});
    // 割り当て
    rows.push_back({24 * S, [&](float y) {
                        text(x0 + pad, y + 12 * S, L"割り当て", fs * 0.8f, C_DIM, false, 70 * S);
                        wstring v = hid && viewOnly ? L"（隠しています）" : orig;
                        text(x0 + pad + 72 * S, y + 12 * S, v, fs * 1.05f, C_TEXT, true, W - pad * 2 - 72 * S);
                    }});
    if (raw == 0x0001 && !(hid && viewOnly))
        rows.push_back({20 * S, [&](float y) {
                            text(x0 + pad + 72 * S, y + 10 * S, L"透過（" + layerTitle(from) + L" の割り当てが効きます）", fs * 0.78f, C_DIM, false, W - pad * 2 - 72 * S);
                        }});
    if (al && !(hid && viewOnly)) {
        wstring a1 = *al;
        std::replace(a1.begin(), a1.end(), L'\n', L' ');
        rows.push_back({22 * S, [&, a1](float y) {
                            text(x0 + pad, y + 11 * S, L"別名称", fs * 0.8f, C_DIM, false, 70 * S);
                            text(x0 + pad + 72 * S, y + 11 * S, a1, fs, C_ACC2, true, W - pad * 2 - 72 * S);
                        }});
    }
    if (!(hid && viewOnly)) {
        wchar_t hx[16];
        swprintf(hx, 16, L"0x%04X", code);
        wstring q = qmkName(code);
        wstring kcText = wstring(hx) + (q.empty() ? L"" : L"・" + q);
        // 入らないときは小さくせずに折り返す (「0x3F04」の次の行から名前。名前は「, 」「| 」の後で切る)
        float avail = W - pad * 2 - 72 * S, kfs = fs * 0.85f;
        std::vector<wstring> kl;
        if (tx::em(kcText, false) * kfs <= avail) kl.push_back(kcText);
        else {
            kl.push_back(wstring(hx) + L"・");
            wstring cur;
            size_t i = 0;
            while (i < q.size()) { // 切れ目ごとのかたまりを足していく
                size_t j = i;
                while (j < q.size() && !(q[j] == L' ' && j > 0 && (q[j - 1] == L',' || q[j - 1] == L'|'))) j++;
                wstring piece = q.substr(i, j < q.size() ? j - i + 1 : j - i);
                if (!cur.empty() && tx::em(cur + piece, false) * kfs > avail) { kl.push_back(cur); cur.clear(); }
                cur += piece;
                i = j < q.size() ? j + 1 : j;
            }
            if (!cur.empty()) kl.push_back(cur);
        }
        rows.push_back({(22 + 16 * (float)(kl.size() - 1)) * S, [&, kl, kfs, avail](float y) {
                            text(x0 + pad, y + 11 * S, L"キーコード", fs * 0.8f, C_DIM, false, 70 * S);
                            for (size_t k = 0; k < kl.size(); k++) text(x0 + pad + 72 * S, y + (11 + 16 * (float)k) * S, kl[k], kfs, C_CAP, false, avail);
                        }});
    }
    // 長押し (Mod-Tap・Layer-Tap): 押したときと長押しを分けて出す (タップダンスと同じ形)
    if (!(hid && viewOnly) && code >= 0x2000 && code <= 0x4FFF && (code & 0xFF)) {
        wstring tap = codeWords(code & 0xFF);
        wstring hold = code < 0x4000 ? modWords((code >> 8) & 0x1F, L"+") : L"レイヤー" + std::to_wstring((code >> 8) & 0xF) + L"（押している間）";
        for (int i = 0; i < 2; i++) {
            wstring hd = i ? L"長押し" : L"押したとき", v = i ? hold : tap;
            rows.push_back({19 * S, [&, hd, v](float y) {
                                text(x0 + pad + 14 * S, y + 9.5f * S, hd, fs * 0.78f, C_DIM, false, 80 * S);
                                text(x0 + pad + 96 * S, y + 9.5f * S, v, fs * 0.85f, C_TEXT, false, W - pad * 2 - 96 * S);
                            }});
        }
    }
    // タップダンス: 4 つの動作。マクロ: 番号
    if (!(hid && viewOnly) && code >= 0x5700 && code <= 0x57FF) {
        int n = code & 0xFF;
        for (int i = 0; i < 4; i++) {
            wstring v = n < m.tdCount ? codeWords(m.td[n][i]) : L"—";
            rows.push_back({19 * S, [&, i, v](float y) {
                                text(x0 + pad + 14 * S, y + 9.5f * S, TD_NAMES[i], fs * 0.78f, C_DIM, false, 80 * S);
                                text(x0 + pad + 96 * S, y + 9.5f * S, v, fs * 0.85f, C_TEXT, false, W - pad * 2 - 96 * S);
                            }});
        }
        if (n < m.tdCount)
            rows.push_back({19 * S, [&, n](float y) {
                                text(x0 + pad + 14 * S, y + 9.5f * S, L"判定の時間 " + std::to_wstring(m.td[n][4]) + L" ms", fs * 0.78f, C_DIM, false, W);
                            }});
    }
    if (!(hid && viewOnly) && code >= 0x7700 && code <= 0x77FF) { // マクロの中身 (動作の一覧)
        std::vector<wstring> steps = macroWords(m, code & 0xFF);
        if (steps.empty()) steps.push_back((code & 0xFF) < m.macroCount ? L"（空のマクロです）" : L"（このファームからは中身を読めません）");
        for (size_t i = 0; i < steps.size() && i < 12; i++) {
            wstring t = (i == 11 && steps.size() > 12) ? L"ほか " + std::to_wstring(steps.size() - 11) + L" 個" : steps[i];
            rows.push_back({19 * S, [&, t](float y) { text(x0 + pad + 14 * S, y + 9.5f * S, t, fs * 0.82f, C_TEXT, false, W - pad * 2 - 14 * S); }});
        }
    }
    // 他のレイヤー ▸ (毎回たたんだ状態から)
    if (!(hid && viewOnly)) {
        rows.push_back({26 * S, [&](float y) {
                            RectF r(x0 + pad - 4 * S, y + 2 * S, W - 2 * pad + 8 * S, 22 * S);
                            text(x0 + pad, y + 13 * S, L"他のレイヤー", fs * 0.85f, C_CAP, true, W);
                            { // 開閉の三角 (フォントに ▸ がないので描く)
                                float tx0 = x0 + pad + tx::em(L"他のレイヤー", true) * fs * 0.85f + 8 * S, cy = y + 13 * S, t = 4 * S;
                                PointF tri[3];
                                if (expanded) { tri[0] = PointF(tx0, cy - t * 0.6f); tri[1] = PointF(tx0 + 2 * t, cy - t * 0.6f); tri[2] = PointF(tx0 + t, cy + t * 0.8f); }
                                else { tri[0] = PointF(tx0, cy - t); tri[1] = PointF(tx0, cy + t); tri[2] = PointF(tx0 + t * 1.5f, cy); }
                                SolidBrush b(C_CAP);
                                g.FillPolygon(&b, tri, 3);
                            }
                            hits.push_back({r, [] { expanded = !expanded; openedAt = GetTickCount(); redraw(); }});
                        }});
        if (expanded)
            for (int l = 0; l < std::min(4, m.layerCount); l++) {
                bool    lh = isHid(l, bitOf()) && viewOnly;
                wstring v = lh ? L"（隠しています）" : codeWordsM(m, rawCode(m, l));
                rows.push_back({19 * S, [&, l, v](float y) {
                                    text(x0 + pad + 14 * S, y + 9.5f * S, layerTitle(l), fs * 0.78f, l == layer ? C_ACC : C_DIM, l == layer, 96 * S);
                                    text(x0 + pad + 116 * S, y + 9.5f * S, v, fs * 0.85f, C_TEXT, false, W - pad * 2 - 116 * S);
                                }});
            }
    }
    // 別名称の入力と「このキーを隠す」(通常モードだけ)
    if (!viewOnly) {
        bool canAlias = code > 1;
        bool two = (al && al->find(L'\n') != wstring::npos) || editing;
        rows.push_back({(two ? 50 : 36) * S, [&, canAlias, two, code](float y) {
                            text(x0 + pad, y + (two ? 25 : 18) * S, L"別名称", fs * 0.8f, C_DIM, false, 70 * S);
                            RectF fr(x0 + pad + 72 * S, y + 4 * S, W - pad * 2 - 72 * S, (two ? 44 : 28) * S);
                            fillRound(g, fr, 5 * S, editing ? Color(255, 0x14, 0x15, 0x17) : C_KEY);
                            strokeRound(g, fr, 5 * S, editing ? C_ACC : C_EDGE, editing ? 2 : 1);
                            if (editing) {
                                RECT er;
                                GetWindowRect(edit, &er);
                                MapWindowPoints(nullptr, pop, (POINT *)&er, 2);
                                if (std::abs(er.top - (int)(fr.Y + 3 * S)) > 2 || std::abs((er.bottom - er.top) - (int)(fr.Height - 6 * S)) > 2)
                                    MoveWindow(edit, (int)(fr.X + 6 * S), (int)(fr.Y + 3 * S), (int)(fr.Width - 12 * S), (int)(fr.Height - 6 * S), TRUE);
                            } else if (!canAlias) {
                                text(fr.X + 8 * S, fr.Y + fr.Height / 2, L"未設定・透過には付けられません", fs * 0.78f, C_DIM, false, fr.Width - 16 * S);
                            } else {
                                const wstring *a = aliasOf(code);
                                if (!a) text(fr.X + 8 * S, fr.Y + fr.Height / 2, L"別名称なし（8 文字・2 行まで）", fs * 0.8f, C_DIM, false, fr.Width - 16 * S);
                                else {
                                    size_t nl = a->find(L'\n');
                                    if (nl == wstring::npos) text(fr.X + 8 * S, fr.Y + fr.Height / 2, *a, fs * 0.95f, C_TEXT, false, fr.Width - 16 * S);
                                    else {
                                        text(fr.X + 8 * S, fr.Y + fr.Height * 0.3f, a->substr(0, nl), fs * 0.95f, C_TEXT, false, fr.Width - 16 * S);
                                        text(fr.X + 8 * S, fr.Y + fr.Height * 0.7f, a->substr(nl + 1), fs * 0.95f, C_TEXT, false, fr.Width - 16 * S);
                                    }
                                }
                                hits.push_back({fr, [fr, code] {
                                                    const wstring *a = aliasOf(code);
                                                    beginEdit(fr, code, a ? *a : L"");
                                                    redraw();
                                                }});
                            }
                        }});
        rows.push_back({34 * S, [&, hid](float y) {
                            text(x0 + pad, y + 17 * S, L"このキーを隠す（" + layerTitle(layer) + L"）", fs * 0.9f, C_TEXT, false, W - pad * 2 - 56 * S);
                            float tw = 40 * S, th = 22 * S, tx0 = x0 + W - pad - tw, cy = y + 17 * S;
                            RectF r(tx0, cy - th / 2, tw, th);
                            fillRound(g, r, th / 2, hid ? C_ACC : C_KEY);
                            strokeRound(g, r, th / 2, hid ? C_ACC : C_EDGE, 1);
                            circle(g, hid ? tx0 + tw - th / 2 : tx0 + th / 2, cy, th / 2 - 3 * S, hid ? C_ON : C_DIM);
                            hits.push_back({RectF(x0, y, W, 34 * S), [] {
                                                g_set.c.hid[layer] ^= 1ull << bitOf();
                                                saveSettings(g_hwnd);
                                                redraw();
                                            }});
                        }});
        if (!err.empty() && GetTickCount() - errAt < 6000)
            rows.push_back({20 * S, [&](float y) {
                                text(x0 + pad, y + 10 * S, err, fs * 0.78f, err.find(L"Shift+Enter") != wstring::npos ? C_DIM : C_WARN, false, W - pad * 2);
                            }});
    } else {
        rows.push_back({8 * S, [](float) {}});
    }

    // ---- 置き場所: 部分の下 (入らなければ上。どちらも入らなければ範囲の下の端にそろえる)
    float H = pad * 0.6f;
    for (auto &r : rows) H += r.h;
    H += pad * 0.4f;
    float x, y;
    if (at) { x = at->X; y = at->Y; }
    else {
        x = std::clamp(anc.X + anc.Width / 2 - W / 2, area.X + 8.0f, std::max(area.X + 8.0f, area.GetRight() - W - 8));
        y = anc.GetBottom() + 8 * S;
        below = true;
        if (y + H > area.GetBottom() - 4) {
            y = anc.Y - 8 * S - H;
            below = false;
            if (y < area.Y + 4) y = std::max(area.Y + 4.0f, area.GetBottom() - H - 4);
        }
    }
    out = RectF(x, y, W, H);
    if (!draw) return H;
    x0 = x;
    // 影・本体・とがり
    fillRound(g, RectF(x + 2 * S, y + 4 * S, W, H), 10 * S, Color(110, 0, 0, 0));
    fillRound(g, box, 10 * S, Color(250, 0x2A, 0x2D, 0x32));
    strokeRound(g, box, 10 * S, C_EDGE, 1.2f);
    // とがり (部分が吹き出しの上か下にあるときだけ)
    if ((below && anc.GetBottom() <= y + 1) || (!below && anc.Y >= y + H - 1)) {
        float ax = std::clamp(anc.X + anc.Width / 2, x + 18 * S, x + W - 18 * S), t = 7 * S;
        PointF pts[3];
        if (below) { pts[0] = PointF(ax - t, y + 1); pts[1] = PointF(ax + t, y + 1); pts[2] = PointF(ax, y - t + 1); }
        else { pts[0] = PointF(ax - t, y + H - 1); pts[1] = PointF(ax + t, y + H - 1); pts[2] = PointF(ax, y + H + t - 1); }
        SolidBrush b(Color(250, 0x2A, 0x2D, 0x32));
        g.FillPolygon(&b, pts, 3);
    }
    float yy = y + pad * 0.6f;
    for (auto &r : rows) {
        r.draw(yy);
        yy += r.h;
    }
    return H;
}

// 本体の窓の中に描く (配信モード。OBS の出力にも同じものを描く)。窓に入らないときは小さくする
static void paint(Graphics &g, int cw, int ch) {
    if (!open || !viewOnly) return;
    hits.clear();
    float S = dpiOf(g_hwnd) / 96.0f;
    RectF area(0, 0, (float)cw, (float)ch), o;
    float H = render(g, S, area, anchor, nullptr, false, o);
    if (H <= 0) { open = false; return; }
    if (H > ch - 8) S *= std::max(0.3f, (ch - 8) / H);
    render(g, S, area, anchor, nullptr, true, box);
}

// ---- 通常モード: 別の窓
constexpr int POP_MARGIN = 10; // 本体のまわりの余白 (とがりの分。96 dpi のとき)
static LRESULT CALLBACK popProc(HWND h, UINT msg, WPARAM wp, LPARAM lp);

// 窓の位置と大きさを中身に合わせる (部分の下。画面の作業領域に入るように)
static void layoutPopup() {
    if (!inPopup()) { if (pop && IsWindowVisible(pop)) ShowWindow(pop, SW_HIDE); return; }
    if (!pop) {
        WNDCLASSW wc = {};
        wc.lpfnWndProc = popProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.lpszClassName = L"GBC24ViewerBalloon";
        RegisterClassW(&wc);
        pop = CreateWindowExW(WS_EX_TOOLWINDOW, wc.lpszClassName, L"GBC24 Viewer 吹き出し", WS_POPUP, 0, 0, 10, 10, g_hwnd, nullptr, wc.hInstance, nullptr);
        if (!pop) return;
    }
    POINT o = {0, 0};
    ClientToScreen(g_hwnd, &o);
    RectF       anc(anchor.X + o.x, anchor.Y + o.y, anchor.Width, anchor.Height);
    HMONITOR    mon = MonitorFromPoint({(LONG)(anc.X + anc.Width / 2), (LONG)(anc.Y + anc.Height / 2)}, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = {sizeof(mi)};
    RECT        work = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    if (mon && GetMonitorInfoW(mon, &mi)) work = mi.rcWork;
    RectF    area((float)work.left, (float)work.top, (float)(work.right - work.left), (float)(work.bottom - work.top)), b;
    Bitmap   one(1, 1, PixelFormat32bppPARGB);
    Graphics mg(&one);
    float    S = dpiOf(g_hwnd) / 96.0f;
    float    H = render(mg, S, area, anc, nullptr, false, b);
    if (H <= 0) { open = false; ShowWindow(pop, SW_HIDE); return; }
    if (H > area.Height - 8) { // 画面の高さにも入らないときだけ小さくする
        S *= std::max(0.3f, (area.Height - 8) / H);
        render(mg, S, area, anc, nullptr, false, b);
    }
    popS = S;
    int M = (int)ceilf(POP_MARGIN * S);
    int x = (int)floorf(b.X) - M, y = (int)floorf(b.Y) - M, w = (int)ceilf(b.Width) + 2 * M, h = (int)ceilf(b.Height) + 2 * M;
    popOrg = {x, y};
    // 形: 角の丸い本体と、とがり
    RectF bb(b.X - x, b.Y - y, b.Width, b.Height);
    int   r = (int)(20 * S);
    HRGN  rg = CreateRoundRectRgn((int)bb.X, (int)bb.Y, (int)bb.GetRight() + 1, (int)bb.GetBottom() + 1, r, r);
    RectF ac(anc.X - x, anc.Y - y, anc.Width, anc.Height);
    if ((below && ac.GetBottom() <= bb.Y + 1) || (!below && ac.Y >= bb.GetBottom() - 1)) {
        float ax = std::clamp(ac.X + ac.Width / 2, bb.X + 18 * S, bb.GetRight() - 18 * S), t = 7 * S + 1;
        POINT pt[3];
        if (below) pt[0] = {(LONG)(ax - t), (LONG)(bb.Y + 2)}, pt[1] = {(LONG)(ax + t), (LONG)(bb.Y + 2)}, pt[2] = {(LONG)ax, (LONG)(bb.Y - t)};
        else pt[0] = {(LONG)(ax - t), (LONG)(bb.GetBottom() - 2)}, pt[1] = {(LONG)(ax + t), (LONG)(bb.GetBottom() - 2)}, pt[2] = {(LONG)ax, (LONG)(bb.GetBottom() + t)};
        HRGN tr = CreatePolygonRgn(pt, 3, WINDING);
        CombineRgn(rg, rg, tr, RGN_OR);
        DeleteObject(tr);
    }
    SetWindowRgn(pop, rg, FALSE); // rg は窓のものになる
    SetWindowPos(pop, HWND_TOP, x, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(pop, nullptr, FALSE);
}

// 画面の座標で、吹き出しの本体がある所 (チェック用)
[[maybe_unused]] static RECT screenBox() {
    POINT o = {0, 0};
    if (inPopup()) o = popOrg;
    else ClientToScreen(g_hwnd, &o);
    return {(LONG)(box.X + o.x), (LONG)(box.Y + o.y), (LONG)(box.GetRight() + o.x), (LONG)(box.GetBottom() + o.y)};
}

static bool click(PointF p);
static LRESULT CALLBACK popProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC         dc = BeginPaint(h, &ps);
            RECT        rc;
            GetClientRect(h, &rc);
            if (rc.right > 0 && rc.bottom > 0 && inPopup()) {
                Bitmap   bmp(rc.right, rc.bottom, PixelFormat32bppPARGB);
                Graphics mg(&bmp);
                mg.SetSmoothingMode(SmoothingModeAntiAlias);
                mg.SetTextRenderingHint(TextRenderingHintAntiAlias);
                mg.SetPixelOffsetMode(PixelOffsetModeHalf);
                mg.Clear(Color(255, 0x2A, 0x2D, 0x32));
                int    M = (int)ceilf(POP_MARGIN * popS);
                POINT  o = {0, 0};
                ClientToScreen(g_hwnd, &o);
                RectF  anc(anchor.X + o.x - popOrg.x, anchor.Y + o.y - popOrg.y, anchor.Width, anchor.Height);
                PointF at((float)M, (float)M);
                hits.clear();
                float H = render(mg, popS, RectF(0, 0, (float)rc.right, (float)rc.bottom), anc, &at, true, box);
                Graphics sg(dc);
                sg.DrawImage(&bmp, 0, 0);
                if (std::fabs(H + 2 * M - rc.bottom) > 1.5f) PostMessageW(h, WM_APP + 1, 0, 0); // 中身の高さが変わった (知らせの文が消えたなど)
            }
            EndPaint(h, &ps);
            return 0;
        }
        case WM_APP + 1: layoutPopup(); return 0;
        case WM_TIMER:
            if (wp == 7) {
                KillTimer(h, 7);
                if (editing && GetFocus() != edit) {
                    HWND fg = GetForegroundWindow();
                    if (fg == h) SetFocus(edit); // 吹き出しの窓に戻っているなら入力を続ける
                    else if (!fg || fg == GetDesktopWindow()) { SetForegroundWindow(h); SetFocus(edit); } // どの窓も前にない (一瞬外れただけ)
                    else endEdit(true);
                }
                return 0;
            }
            break;
        case WM_SETFOCUS: // 入力中に窓が前に出たら、入力欄にフォーカスを戻す
            if (editing && edit) { SetFocus(edit); return 0; }
            break;
        case WM_LBUTTONDOWN:
            if (GetForegroundWindow() != h) { SetForegroundWindow(h); SetFocus(h); } // 先に前に出す (入力欄のフォーカスを、あとから前に出たときに取られないように)
            click(PointF((float)(short)LOWORD(lp), (float)(short)HIWORD(lp))); return 0;
        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) { close(); return 0; }
            break;
        case WM_CTLCOLOREDIT:
            SetTextColor((HDC)wp, RGB(0xDE, 0xE0, 0xE4));
            SetBkColor((HDC)wp, RGB(0x14, 0x15, 0x17));
            if (!brush) brush = CreateSolidBrush(RGB(0x14, 0x15, 0x17));
            return (LRESULT)brush;
        case WM_COMMAND:
            if (LOWORD(wp) == 60 && HIWORD(wp) == EN_CHANGE) onEditChange();
            return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

// 部分をクリックしたとき。view = 今見ているレイヤー
static void openAt(const Part &p, int view, bool vOnly) {
    if (open && p.row == row && p.col == col && p.enc == enc) { close(); return; }
    if (editing) endEdit(true);
    open = true;
    viewOnly = vOnly;
    row = p.row;
    col = p.col;
    enc = p.enc;
    anchor = p.r;
    layer = view;
    expanded = false;
    openedAt = GetTickCount();
    err.clear();
    redraw();
}

// クリック (配信モードは本体の窓の座標、通常モードは吹き出しの窓の座標)。吹き出しが受け取ったら true
static bool click(PointF p) {
    if (!open) return false;
    if (box.Contains(p)) {
        for (int i = (int)hits.size() - 1; i >= 0; i--)
            if (hits[i].r.Contains(p)) {
                auto fn = hits[i].fn;
                fn();
                return true;
            }
        if (editing) endEdit(true);
        return true;
    }
    close(); // 外をクリックしたら閉じる
    return true;
}
// 本体の窓のクリック。通常モードで吹き出しを出しているときは、本体のどこを押しても閉じる
static bool clickMain(PointF p) {
    if (!open) return false;
    if (inPopup()) { close(); return true; }
    return click(p);
}

} // namespace bl


// クリックした所に部分があれば吹き出しを出す
static bool openBalloonAt(PointF p, bool viewOnly) {
    for (auto &pt : g_parts)
        if (pt.r.Contains(p)) {
            bl::openAt(pt, g_viewShown, viewOnly);
            return true;
        }
    return false;
}

