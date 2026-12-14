// GBC24 Viewer: 通常モードの帯を描く・開く・閉じる。main.cpp の paintBody の前で #include する

static void bandRedraw() { if (g_hwnd) InvalidateRect(g_hwnd, nullptr, FALSE); }

static LRESULT CALLBACK findProc(HWND h, UINT msg, WPARAM wp, LPARAM lp);

// 帯を開く・閉じる (窓の高さが帯の分だけ変わる)
static void applySize(HWND h);
static void bandOpen(int which) {
    if (g_set.mode != 0) return;
    if (g_band == which) return;
    if (g_band == 1 && g_findEdit) ShowWindow(g_findEdit, SW_HIDE);
    g_band = which;
    if (which != 3) g_recShown = -1;
    applySize(g_hwnd); // 帯の 1 行分だけ高くなる (一覧は本体の外の一覧の窓に出す)
    if (which == 1) {
        float S = dpiOf(g_hwnd) / 96.0f;
        if (!g_findEdit) {
            g_findEdit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 10, 10, g_hwnd, (HMENU)61, GetModuleHandleW(nullptr), nullptr);
            g_findOld = (WNDPROC)SetWindowLongPtrW(g_findEdit, GWLP_WNDPROC, (LONG_PTR)findProc);
            SendMessageW(g_findEdit, EM_LIMITTEXT, 40, 0);
        }
        if (g_findFont) DeleteObject(g_findFont);
        RECT cr;
        GetClientRect(g_hwnd, &cr);
        float U = cr.right / totalWU(0, M().arr);
        g_findFont = CreateFontW(-(int)std::clamp(0.22f * U, 11 * S, 18 * S), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Yu Gothic UI");
        SendMessageW(g_findEdit, WM_SETFONT, (WPARAM)g_findFont, TRUE);
        SetWindowTextW(g_findEdit, g_findQuery.c_str());
        SendMessageW(g_findEdit, EM_SETSEL, 0, -1);
        ShowWindow(g_findEdit, SW_SHOW);
        SetFocus(g_findEdit);
    }
    bandRedraw();
}
static void bandClose() {
    if (!g_band) return;
    if (g_findEdit) ShowWindow(g_findEdit, SW_HIDE);
    g_band = 0;
    g_recShown = -1;
    for (auto &b : g_tabBadge) b = -1;
    SetFocus(g_hwnd);
    applySize(g_hwnd);
    bandRedraw();
}
// 次に見つかったものへ (そのレイヤーのタブに切り替える)
static void findNext() {
    if (g_findHits.empty()) return;
    g_findCur = (g_findCur + 1) % (int)g_findHits.size();
    g_set.follow = false;
    g_set.viewLayer = g_findHits[g_findCur].first;
    bandRedraw();
}
static LRESULT CALLBACK findProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_KEYDOWN && wp == VK_RETURN) { findNext(); return 0; }
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE) { bandClose(); return 0; }
    if (msg == WM_CHAR && (wp == L'\r' || wp == 27)) return 0;
    return CallWindowProcW(g_findOld, h, msg, wp, lp);
}
static void onFindChange() {
    int     n = GetWindowTextLengthW(g_findEdit);
    wstring s(n + 1, 0);
    GetWindowTextW(g_findEdit, &s[0], n + 1);
    s.resize(n);
    g_findQuery = s;
    g_findCur = -1;
    bandRedraw();
}

// 記録を表示する / 今に戻る
static void showRecord(int i) {
    if (i < 0 || i >= (int)g_recs.size()) return;
    if (g_set.mode != 0) return;
    bandOpen(3);
    g_recShown = i;
    bandRedraw();
}

// 帯そのもの (タブの下)
static void paintBand(Graphics &g, const Lay &L, int cw, const Model &m) {
    g_bandHits.clear();
    if (!g_band || g_set.mode != 0) return;
    ChromePal pal; // 帯はいつも暗い下地
    float u = L.U, y0 = hdrPx() + tabsHU(0) * u, h = BANDH * u, cy = y0 + h / 2, fs = 0.2f * u;
    RectF band(L.ox * 0.5f, y0 + 0.04f * u, cw - L.ox, h - 0.08f * u);
    fillRound(g, band, 0.1f * u, Color(255, 0x2A, 0x2D, 0x32));
    strokeRound(g, band, 0.1f * u, C_EDGE, 1);
    float x = band.X + 0.2f * u;
    // 右端の閉じる ×
    {
        RectF xr(band.GetRight() - 0.45f * u, cy - 0.17f * u, 0.34f * u, 0.34f * u);
        Pen   pn(C_DIM, 0.035f * u);
        float q = 0.1f * u, cx = xr.X + xr.Width / 2;
        g.DrawLine(&pn, cx - q, cy - q, cx + q, cy + q);
        g.DrawLine(&pn, cx + q, cy - q, cx - q, cy + q);
        g_bandHits.push_back({xr, [] { bandClose(); }});
    }
    auto chip = [&](float x, const wstring &t, bool on, std::function<void()> fn) -> float {
        float w = tx::em(t, on) * fs + 0.3f * u;
        RectF r(x, cy - 0.17f * u, w, 0.34f * u);
        fillRound(g, r, 0.08f * u, on ? C_ACC : C_KEY);
        strokeRound(g, r, 0.08f * u, on ? C_ACC : C_EDGE, 1);
        tx::draw(g, t, x + w / 2, cy, fs, on ? C_ON : C_TEXT, on, 1);
        if (fn) g_bandHits.push_back({r, fn});
        return w + 0.08f * u;
    };
    if (g_band == 1) {
        tx::draw(g, L"割り当てで探す", x, cy, fs, C_CAP, true, 0);
        x += tx::em(L"割り当てで探す", true) * fs + 0.15f * u;
        RectF fr(x, cy - 0.19f * u, 2.6f * u, 0.38f * u);
        fillRound(g, fr, 0.06f * u, Color(255, 0x14, 0x15, 0x17));
        strokeRound(g, fr, 0.06f * u, C_ACC, 2);
        if (g_findEdit) {
            RECT er;
            GetWindowRect(g_findEdit, &er);
            MapWindowPoints(nullptr, g_hwnd, (POINT *)&er, 2);
            int ex = (int)(fr.X + 0.08f * u), ey = (int)(cy - 0.15f * u), ew = (int)(fr.Width - 0.16f * u), eh = (int)(0.3f * u);
            if (er.left != ex || er.top != ey || er.right - er.left != ew || er.bottom - er.top != eh) {
                MoveWindow(g_findEdit, ex, ey, ew, eh, TRUE);
                // 小さいまま文字を入れたときの横のずれを戻す (頭の文字が隠れないように)。選び方はそのまま
                DWORD s0 = 0, s1 = 0;
                SendMessageW(g_findEdit, EM_GETSEL, (WPARAM)&s0, (LPARAM)&s1);
                SendMessageW(g_findEdit, EM_SETSEL, 0, 0);
                SendMessageW(g_findEdit, EM_SCROLLCARET, 0, 0);
                SendMessageW(g_findEdit, EM_SETSEL, s0, s1);
            }
        }
        x = fr.GetRight() + 0.2f * u;
        wstring res;
        if (g_findQuery.empty()) res = L"別名称・割り当て・キーコードのどれでも探せます";
        else if (g_findHits.empty()) res = L"見つかりません";
        else {
            res = L"全部で " + std::to_wstring(g_findHits.size()) + L" 件（";
            for (int l = 0; l < std::min(4, m.layerCount); l++) res += (l ? L"・" : L"") + std::to_wstring(l) + L"：" + std::to_wstring(g_findCount[l]);
            res += L"）Enter で次へ";
        }
        float maxw = band.GetRight() - 0.7f * u - x; // 右端の × と重ならないように
        float s = std::min(fs * 0.9f, maxw / std::max(tx::em(res, false), 0.1f));
        tx::draw(g, res, x, cy, s, g_findHits.empty() && !g_findQuery.empty() ? C_WARN : C_CAP, false, 0);
    } else if (g_band == 2) {
        tx::draw(g, L"よく押すキー", x, cy, fs, C_CAP, true, 0);
        x += tx::em(L"よく押すキー", true) * fs + 0.15f * u;
        static const wchar_t *P[3] = {L"今日", L"7 日", L"全部"};
        for (int i = 0; i < 3; i++) x += chip(x, P[i], g_statsPeriod == i, [i] { g_statsPeriod = i; bandRedraw(); });
        auto     sum = statsSum(g_statsPeriod);
        uint64_t tot = 0;
        for (auto v : sum) tot += v;
        x += 0.15f * u;
        // 色の見本
        for (int i = 0; i < 5; i++) {
            RectF r(x + i * 0.22f * u, cy - 0.09f * u, 0.2f * u, 0.18f * u);
            fillRound(g, r, 0.03f * u, heatColor(i / 4.0f, C_KEY));
        }
        tx::draw(g, L"少", x - 0.02f * u, cy + 0.2f * u, fs * 0.6f, C_DIM, false, 0);
        tx::draw(g, L"多", x + 1.0f * u, cy + 0.2f * u, fs * 0.6f, C_DIM, false, 2);
        x += 1.2f * u;
        wstring t = L"合計 " + std::to_wstring(tot) + L" 回" + (g_set.c.statsOn ? L"" : L"（集計はオフ）");
        tx::draw(g, t, x, cy, fs * 0.9f, C_TEXT, true, 0);
    } else if (g_band == 3 && g_recShown >= 0 && g_recShown < (int)g_recs.size()) {
        const Record &r = g_recs[g_recShown];
        float w = chip(x, L"記録を表示中", true, nullptr);
        x += w + 0.05f * u;
        wstring t = recWhen(r) + (r.name.empty() ? L"" : L"　" + r.name);
        int     diff = 0;
        if (m.keymapValid) {
            Record cur = recFromModel(m, false);
            diff = recDiff(r, cur);
        }
        wstring d = L"今と違うキー " + std::to_wstring(diff) + L" 個";
        float   bw = tx::em(L"今に戻る", true) * fs + 0.3f * u;
        float   maxw = band.GetRight() - 0.55f * u - bw - 0.2f * u - x - tx::em(d, false) * fs * 0.9f - 0.3f * u;
        float   s = std::min(fs * 0.9f, maxw / std::max(tx::em(t, false), 0.1f));
        tx::draw(g, t, x, cy, s, C_TEXT, false, 0);
        x += tx::em(t, false) * s + 0.3f * u;
        tx::draw(g, d, x, cy, fs * 0.9f, C_ACC2, true, 0);
        chip(band.GetRight() - 0.55f * u - bw, L"今に戻る", false, [] { bandClose(); });
    }
}

// 集計の回数の札の文字と幅 (U)
static wstring bandCountText(uint32_t n) { return n >= 10000 ? std::to_wstring(n / 1000) + L"k" : std::to_wstring(n); }
static float   bandCountWU(uint32_t n) { return tx::em(bandCountText(n), true) * 0.15f + 0.08f; }
// 本体の上の印 (探す: 水色の枠と暗く、集計: 回数、過去のマッピング: 水色の点線)。部分の位置は g_parts
static void paintBandMarks(Graphics &g, const Lay &L, const Model &cur, int view) {
    for (auto &b : g_tabBadge) b = -1;
    if (!g_band || g_set.mode != 0) return;
    float u = L.U;
    auto bitOfPart = [](const Part &p) { return p.enc >= 0 ? 40 + p.enc : p.row * 8 + p.col; };
    if (g_band == 1) {
        for (int l = 0; l < 4; l++) g_tabBadge[l] = g_findQuery.empty() || g_findHits.empty() ? -1 : g_findCount[l];
        if (g_findHits.empty()) return; // 見つからないときは暗くしない
        for (auto &p : g_parts) {
            int  bit = bitOfPart(p);
            bool hit = false, now = false;
            for (size_t i = 0; i < g_findHits.size(); i++)
                if (g_findHits[i].first == view && g_findHits[i].second == bit) { hit = true; now = (int)i == g_findCur; }
            if (hit) strokeRound(g, RectF(p.r.X + 0.02f * u, p.r.Y + 0.02f * u, p.r.Width - 0.04f * u, p.r.Height - 0.04f * u), 0.12f * u, C_ACC2, (now ? 0.11f : 0.06f) * u);
            else fillRound(g, p.r, 0.12f * u, Color(150, 0x16, 0x18, 0x1B));
        }
    } else if (g_band == 2) {
        auto     sum = statsSum(g_statsPeriod);
        uint32_t mx = 1;
        for (auto v : sum) mx = std::max(mx, v);
        for (auto &p : g_parts) {
            int      bit = bitOfPart(p);
            uint32_t n = sum[bit];
            if (p.enc < 0 && !(p.row == 4 && p.col >= 2)) continue; // キーは drawKey で色を付けている
            if (n) fillRound(g, p.r, 0.12f * u, withA(heatColor((float)n / mx, C_KEY), 0.55f));
        }
        for (auto &p : g_parts) { // 回数 (右上)
            uint32_t n = sum[bitOfPart(p)];
            if (!n) continue;
            wstring t = bandCountText(n);
            float   s = 0.15f * u, w = bandCountWU(n) * u;
            RectF   r(p.r.GetRight() - w + 0.04f * u, p.r.Y - 0.08f * u, w, 0.2f * u); // 右上の角に重ねる (下の小さい文字と重ならないように)
            fillRound(g, r, 0.05f * u, Color(220, 0x14, 0x14, 0x14));
            tx::draw(g, t, r.X + w / 2, r.Y + r.Height / 2, s, Color(255, 0xFF, 0xC0, 0x60), true, 1);
        }
    } else if (g_band == 3 && g_recShown >= 0) {
        const Record &r = g_recs[g_recShown];
        Record        now = recFromModel(cur, false);
        for (int l = 0; l < 4; l++) {
            int n = 0;
            for (int bit : allBits()) n += (l < r.layers ? r.km[l][bit] : 0) != (l < now.layers ? now.km[l][bit] : 0);
            g_tabBadge[l] = cur.keymapValid ? n : -1;
        }
        if (!cur.keymapValid) return;
        for (auto &p : g_parts) {
            int bit = bitOfPart(p);
            if ((view < r.layers ? r.km[view][bit] : 0) != (view < now.layers ? now.km[view][bit] : 0))
                strokeRound(g, RectF(p.r.X - 0.02f * u, p.r.Y - 0.02f * u, p.r.Width + 0.04f * u, p.r.Height + 0.04f * u), 0.14f * u, C_ACC2, 0.05f * u, true);
        }
    }
}

// 集計の回数の札の幅 (U)。回数がないとき・集計を出していないときは 0
static float bandCountWAt(int bit) {
    if (g_band != 2 || g_set.mode != 0) return 0;
    uint32_t n = statsSum(g_statsPeriod)[bit];
    return n ? bandCountWU(n) : 0;
}
// キーの面の色 (集計のとき)。色を付けないときは -1
static float bandHeat(int bit) {
    if (g_band != 2 || g_set.mode != 0) return -1;
    auto     sum = statsSum(g_statsPeriod);
    uint32_t mx = 1;
    for (auto v : sum) mx = std::max(mx, v);
    return sum[bit] ? (float)sum[bit] / mx : -1;
}
