// GBC24 Viewer: 右クリックメニューの中身と、それを上に並べるヘッダー。main.cpp の showMenu の前で #include する
//
// メニューの出し方は 3 つ: 全部ヘッダー / 全部右クリック / 項目ごと (設定の「表示」タブ)。
// 固定の物 (切断・並び・配信モード) はヘッダーの左端にいつも出し、右クリックにも出す。設定・終了はヘッダーの右端と右クリックのいちばん下。
// ほかの物は設定の一覧の順 (上ほどヘッダーでは左、右クリックでは上)。ヘッダーの文字は拡大率で変えず (Windows のメニューと同じ大きさ)、
// 入りきらない物は右の物から順に「その他」へ入れる (固定の物も)。窓を広げると入る物が増える。
// 通常モードはヘッダーの段を窓の上に足す。配信モードはヘッダーが出る所 (黒い板) をいつも取り、マウスを本体に乗せている間だけそこに出す
// (OBS ブラウザソースには段もヘッダーも出さない)。

static Link curLink(bool *vial = nullptr) {
    Link l;
    EnterCriticalSection(&g_lock);
    l = g_model.link;
    if (vial) *vial = g_model.isVial;
    LeaveCriticalSection(&g_lock);
    return l;
}

// ---- 中に一覧があるもの (右クリックとヘッダーで同じものを使う)
static HMENU makeArrMenu() {
    HMENU arr = CreatePopupMenu();
    AppendMenuW(arr, MF_STRING | (M().arr == 2 ? MF_CHECKED : 0), ID_ARR2, L"実際の配置"); // 並びは 実際・縦・横 の順
    AppendMenuW(arr, MF_STRING | (M().arr == 1 ? MF_CHECKED : 0), ID_ARR1, L"縦");
    AppendMenuW(arr, MF_STRING | (M().arr == 0 ? MF_CHECKED : 0), ID_ARR0, L"横");
    return arr;
}
static HMENU makeAliasMenu() {
    HMENU sets = CreatePopupMenu();
    for (size_t i = 0; i < g_sets.size() && i < 500; i++) {
        wstring n = g_sets[i].name;
        for (size_t p = 0; (p = n.find(L'&', p)) != wstring::npos; p += 2) n.insert(p, L"&"); // & を下線の印にしない
        AppendMenuW(sets, MF_STRING | ((int)i == g_curSet ? MF_CHECKED : 0), ID_SET0 + i, n.c_str());
    }
    AppendMenuW(sets, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(sets, MF_STRING, ID_ALIAS_EDIT, L"別名称を編集…");
    return sets;
}
static HMENU makeHistMenu() {
    Link  link = curLink();
    HMENU hist = CreatePopupMenu();
    AppendMenuW(hist, MF_STRING | (link == Link::Ok || link == Link::Demo ? 0 : MF_GRAYED), ID_SAVEMAP, L"今の割り当てを保存");
    if (!streamMode()) {
        if (!g_recs.empty()) AppendMenuW(hist, MF_SEPARATOR, 0, nullptr);
        for (size_t i = 0; i < g_recs.size() && i < 15; i++) {
            wstring t = recTitle(g_recs[i]) + (g_recs[i].name.empty() ? L"" : L"（" + recWhen(g_recs[i]) + L"）");
            for (size_t p = 0; (p = t.find(L'&', p)) != wstring::npos; p += 2) t.insert(p, L"&");
            AppendMenuW(hist, MF_STRING | ((int)i == g_recShown ? MF_CHECKED : 0), ID_REC0 + i, t.c_str());
        }
        AppendMenuW(hist, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(hist, MF_STRING, ID_RECLIST, L"記録の一覧…");
    }
    return hist;
}
// 拡大率の一覧 (今の値が一覧にないとき (例 113%) は、その値も入れて印を付ける)。
// 画面に入らない値は灰色。縮めて表示しているときは、設定の値に「（今は 157% で表示中）」を付ける
static HMENU makeZoomMenu() {
    static const int Z[] = {50, 75, 100, 125, 150, 200, 250, 300};
    HMENU m = CreatePopupMenu();
    int   cur = M().zoom, top = zoomTop();
    auto  add = [&](int z) {
        bool    me = z == cur;
        wstring t = std::to_wstring(z) + L"%";
        if (me && zoomShrunk()) t += L"（今は " + std::to_wstring(zoomShown()) + L"% で表示中）";
        AppendMenuW(m, MF_STRING | (me ? MF_CHECKED : 0) | (z > top && !me ? MF_GRAYED : 0), ID_ZOOM0 + z, t.c_str());
    };
    bool in = std::find(std::begin(Z), std::end(Z), cur) != std::end(Z);
    for (int z : Z) {
        if (!in && cur < z) { add(cur); in = true; }
        add(z);
    }
    if (!in) add(cur);
    return m;
}
static HMENU makeOpacityMenu() {
    HMENU m = CreatePopupMenu();
    for (int p = 100; p >= 20; p -= 10)
        AppendMenuW(m, MF_STRING | (g_set.ms[1].opacity == p ? MF_CHECKED : 0), ID_OPA0 + p, (std::to_wstring(p) + L"%").c_str());
    return m;
}

// ---------------------------------------------------------------- 右クリックと「その他」に入れる 1 項目

static wstring hkTab(int i) { return g_set.c.hkVk[i] ? L"\t" + hkText(i) : wstring(); }
static void appendMenuItem(HMENU menu, int i, Link link, bool vial) {
    bool stream = streamMode();
    if (!menuItemUsable(i, stream)) return;
    switch (i) {
        case MI_CONN:
            if (link == Link::Off) AppendMenuW(menu, MF_STRING | (g_demo ? MF_GRAYED : 0), ID_RECONNECT, L"再接続する");
            else AppendMenuW(menu, MF_STRING | (g_demo ? MF_GRAYED : 0), ID_DISCONNECT, L"切断する");
            if (vial && link == Link::Locked) AppendMenuW(menu, MF_STRING, ID_UNLOCK, L"Vial のアンロック…");
            break;
        case MI_ARR: AppendMenuW(menu, MF_POPUP, (UINT_PTR)makeArrMenu(), L"並び"); break;
        case MI_MODE: AppendMenuW(menu, MF_STRING, ID_MODE, ((stream ? L"通常モードに切り替え" : L"配信モードに切り替え") + hkTab(0)).c_str()); break;
        case MI_HIDEALL: AppendMenuW(menu, MF_STRING | (M().hideAll ? MF_CHECKED : 0), ID_HIDEALL, (L"全部隠す" + hkTab(2)).c_str()); break;
        case MI_TRANSP: AppendMenuW(menu, MF_STRING | (g_set.ms[1].transp ? MF_CHECKED : 0), ID_TRANSP, L"透過"); break;
        case MI_OPACITY: AppendMenuW(menu, MF_POPUP, (UINT_PTR)makeOpacityMenu(), (L"不透明度（" + std::to_wstring(g_set.ms[1].opacity) + L"%）").c_str()); break;
        case MI_CLICK: AppendMenuW(menu, MF_STRING | (g_set.ms[1].clickThru ? MF_CHECKED : 0), ID_CLICKTHRU, (L"クリックを通す" + hkTab(1)).c_str()); break;
        case MI_ALIAS: AppendMenuW(menu, MF_POPUP, (UINT_PTR)makeAliasMenu(), L"別名称のセット"); break;
        case MI_HIST: AppendMenuW(menu, MF_POPUP, (UINT_PTR)makeHistMenu(), L"過去のマッピング"); break;
        case MI_FIND: AppendMenuW(menu, MF_STRING | (g_band == 1 ? MF_CHECKED : 0), ID_FIND, L"割り当てで探す…\tCtrl+F"); break;
        case MI_STATS: AppendMenuW(menu, MF_STRING | (g_band == 2 ? MF_CHECKED : 0), ID_STATS, L"よく押すキーを表示"); break;
        case MI_SHEET: AppendMenuW(menu, MF_STRING, ID_SHEET, L"早見表を書き出す…"); break;
        case MI_EXIT: AppendMenuW(menu, MF_STRING, ID_EXIT, L"終了"); break;
        case MI_ZOOM: AppendMenuW(menu, MF_POPUP, (UINT_PTR)makeZoomMenu(), (L"拡大率（" + zoomLabel() + L"）").c_str()); break;
        case MI_LOCK: AppendMenuW(menu, MF_STRING | (g_set.ms[1].lock ? MF_CHECKED : 0), ID_LOCK, (L"ロック（吹き出し・タブの切り替えを止める）" + hkTab(3)).c_str()); break;
        case MI_TOP: AppendMenuW(menu, MF_STRING | (M().topmost ? MF_CHECKED : 0), ID_TOPMOST, L"最前面（いつも手前に出す）"); break;
        case MI_RELOAD: AppendMenuW(menu, MF_STRING | (link == Link::Ok && !g_demo ? 0 : MF_GRAYED), ID_RELOAD, L"割り当てを読み直す"); break;
    }
}

// ---------------------------------------------------------------- ヘッダー

static std::vector<BandHit> g_hdrHits;

static bool headerShown() {
    if (g_noHeader) return false;
    if (streamMode()) return g_hdrHover && !(g_set.ms[1].transp && g_set.ms[1].clickThru);
    return true; // 通常モードはいつも出す
}

// 一覧を持つボタンを押したとき: ボタンの下に一覧を出し、選んだものを実行する
static void dropMenu(HMENU m, RectF r) {
    POINT pt = {(LONG)r.X, (LONG)r.GetBottom()};
    ClientToScreen(g_hwnd, &pt);
    SetForegroundWindow(g_hwnd);
    int id = TrackPopupMenu(m, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN, pt.x, pt.y, 0, g_hwnd, nullptr);
    DestroyMenu(m);
    if (id) PostMessageW(g_hwnd, WM_COMMAND, id, 0);
}

// メニューの出し方を変える (設定から)
static void setMenuMode(int m);

static void paintHeader(Graphics &g, int cw, float) {
    ChromePal pal; // ヘッダーはいつも暗い下地
    g_hdrHits.clear();
    if (!headerShown()) return;
    bool  stream = streamMode(), vial = false;
    Link  link = curLink(&vial);
    float H = hdrPx(), u = H / 0.52f, fs = 0.2f * u, cy = H / 2; // 文字は拡大率で変えない (96dpi で 12px)
    // 配信モードは本体の板の中に収める (板より外にはみ出さない)
    float hx0 = 0, hx1 = (float)cw;
    if (stream) {
        float by1;
        Lay   Lh = layoutFor(cw);
        bandX(Lh, hx0, hx1, by1);
        Region old; // 上の角だけ丸める (下はタブの「既定」の印に重ねない)
        g.GetClip(&old);
        g.SetClip(RectF(hx0, 0, hx1 - hx0, H));
        fillRound(g, RectF(hx0, 0, hx1 - hx0, H + 0.5f * Lh.U), 0.25f * Lh.U, Color(255, 0x1E, 0x20, 0x24));
        g.SetClip(&old);
        lineSeg(g, hx0 + 0.12f * Lh.U, H - 0.5f, hx1 - 0.12f * Lh.U, H - 0.5f, C_EDGE, 1);
    } else {
        fillRound(g, RectF(0, 0, (float)cw, H), 0, Color(255, 0x26, 0x28, 0x2D));
        lineSeg(g, 0, H - 0.5f, (float)cw, H - 0.5f, C_EDGE, 1);
    }
    float cwL = hx1 - hx0; // ヘッダーに使える幅
    struct Ctl {
        int     kind; // 0 ボタン / 1 トグル / 2 ラジオ / 3 一覧ボタン / 4 小さい四角のボタン (− ＋)
        wstring label;
        bool    on, enabled;
        std::function<void(RectF)> fn;
        bool    warn = false; // 拡大率を縮めて表示している (橙の枠と文字)
    };
    struct Unit { int item; std::vector<Ctl> cs; float w; }; // 1 項目ぶん (並びのラジオは 3 つで 1 つ)
    std::vector<Unit> units;
    auto cmd = [](int id) { return [id](RectF) { PostMessageW(g_hwnd, WM_COMMAND, id, 0); }; };
    std::vector<int> items(std::begin(MI_FIXED), std::end(MI_FIXED));
    for (int i : menuOrderNow()) items.push_back(i);
    for (int i : items) {
        if (!hdrInMenu(i) || !menuItemUsable(i, stream)) continue;
        Unit un{i, {}, 0};
        auto &cs = un.cs;
        switch (i) {
            case MI_CONN:
                if (link == Link::Off) cs.push_back({0, L"再接続する", false, !g_demo, cmd(ID_RECONNECT)});
                else cs.push_back({0, L"切断する", false, !g_demo, cmd(ID_DISCONNECT)});
                if (vial && link == Link::Locked) cs.push_back({0, L"アンロック…", false, true, cmd(ID_UNLOCK)});
                break;
            case MI_ARR: { // 実際・縦・横 の順
                static const wchar_t *A[3] = {L"実際", L"縦", L"横"};
                for (int k = 0; k < 3; k++) cs.push_back({2, A[k], M().arr == 2 - k, true, cmd(ID_ARR0 + 2 - k)});
                break;
            }
            case MI_MODE: cs.push_back({1, L"配信モード", stream, true, cmd(ID_MODE)}); break;
            case MI_HIDEALL: cs.push_back({0, L"全部隠す", M().hideAll, true, cmd(ID_HIDEALL)}); break;
            case MI_ZOOM:
                cs.push_back({4, L"−", false, zoomShown() > ZOOM_MIN, cmd(ID_ZOOMOUT)});
                cs.push_back({4, L"＋", false, zoomShown() < zoomTop(), cmd(ID_ZOOMIN)}); // 画面に入る大きさで止まる
                cs.push_back({3, zoomLabel(), false, true, [](RectF r) { dropMenu(makeZoomMenu(), r); }, zoomShrunk()});
                break;
            case MI_TRANSP: cs.push_back({1, L"透過", g_set.ms[1].transp, true, cmd(ID_TRANSP)}); break;
            case MI_OPACITY:
                cs.push_back({3, L"不透明度 " + std::to_wstring(g_set.ms[1].opacity) + L"%", false, true, [](RectF r) { dropMenu(makeOpacityMenu(), r); }});
                break;
            case MI_CLICK: cs.push_back({1, L"クリックを通す", g_set.ms[1].clickThru, true, cmd(ID_CLICKTHRU)}); break;
            case MI_ALIAS: cs.push_back({3, L"別名称", false, true, [](RectF r) { dropMenu(makeAliasMenu(), r); }}); break;
            case MI_HIST: cs.push_back({3, L"過去のマッピング", g_recShown >= 0, true, [](RectF r) { dropMenu(makeHistMenu(), r); }}); break;
            case MI_FIND: cs.push_back({0, L"探す", g_band == 1, true, cmd(ID_FIND)}); break;
            case MI_STATS: cs.push_back({0, L"集計", g_band == 2, true, cmd(ID_STATS)}); break;
            case MI_SHEET: cs.push_back({0, L"早見表", false, true, cmd(ID_SHEET)}); break;
            case MI_LOCK: cs.push_back({1, L"ロック", g_set.ms[1].lock, true, cmd(ID_LOCK)}); break;
            case MI_TOP: cs.push_back({1, L"最前面", M().topmost, true, cmd(ID_TOPMOST)}); break;
            case MI_RELOAD: cs.push_back({0, L"読み直す", false, link == Link::Ok && !g_demo, cmd(ID_RELOAD)}); break; // つながっていないときは灰色
        }
        if (!cs.empty()) units.push_back(un);
    }
    float gap = 0.1f * u, pad = 0.15f * u, ch = 0.36f * u;
    auto  width = [&](const Ctl &c) {
        float t = tx::em(c.label, (c.on && c.kind != 0) || c.warn) * fs;
        return c.kind == 4 ? ch : c.kind == 0 ? t + 0.3f * u : c.kind == 3 ? t + 0.48f * u : c.kind == 1 ? t + 0.5f * u : t + 0.3f * u;
    };
    auto  small = [](const Ctl &c) { return c.kind == 2 || c.kind == 4; }; // 間を詰める部品
    float lblW = 0; // 「並び」の文字は出さない
    for (auto &un : units) {
        float w = un.item == MI_ARR ? lblW : 0;
        for (auto &c : un.cs) w += width(c) + gap * (small(c) ? 0.6f : 1);
        un.w = w - gap * 0.6f;
    }
    Ctl   setBtn{0, L"設定", false, true, cmd(ID_SETTINGS)}, endBtn{0, L"終了", false, true, cmd(ID_EXIT)};
    Ctl   moreBtn{3, L"その他", false, true, nullptr};
    float avail = cwL - 2 * pad - width(setBtn) - width(endBtn) - 2 * gap;
    float total = 0;
    for (auto &un : units) total += un.w + 2 * gap;
    size_t fit = units.size();
    if (total > avail) { // 入りきらない: 右の物から「その他」へ (固定の物も)
        float a2 = avail - width(moreBtn) - gap, sum = 0;
        fit = 0;
        while (fit < units.size() && sum + units[fit].w + 2 * gap <= a2) sum += units[fit++].w + 2 * gap;
    }
    auto drawCtl = [&](const Ctl &c, float x) {
        float w = width(c);
        RectF r(x, cy - ch / 2, w, ch);
        Color tc = c.enabled ? C_TEXT : C_DIM;
        if (c.kind == 0 || c.kind == 3 || c.kind == 4) {
            fillRound(g, r, 0.06f * u, c.on ? withA(C_ACC2, 0.35f) : C_KEY);
            strokeRound(g, r, 0.06f * u, c.on ? C_ACC2 : c.warn ? C_ACC : C_EDGE, c.warn ? 2.0f : 1.0f);
            if (c.kind == 3) {
                tx::draw(g, c.label, r.X + 0.13f * u, cy, fs, c.warn ? C_ACC : tc, c.warn, 0);
                float t = 0.05f * u, ax = r.GetRight() - 0.17f * u;
                fillPoly(g, {PointF(ax - t, cy - t * 0.5f), PointF(ax + t, cy - t * 0.5f), PointF(ax, cy + t * 0.7f)}, c.warn ? C_ACC : C_CAP);
            } else if (c.kind == 4) { // − と ＋ は線で描く
                float L = 0.09f * u, mx = r.X + w / 2;
                lineSeg(g, mx - L, cy, mx + L, cy, tc, 0.025f * u);
                if (c.label == L"＋") lineSeg(g, mx, cy - L, mx, cy + L, tc, 0.025f * u);
            } else tx::draw(g, c.label, r.X + w / 2, cy, fs, tc, false, 1);
        } else if (c.kind == 1) {
            float sw = 0.38f * u, sh = 0.2f * u;
            RectF s(x, cy - sh / 2, sw, sh);
            fillRound(g, s, sh / 2, c.on ? C_ACC : C_KEY);
            strokeRound(g, s, sh / 2, c.on ? C_ACC : C_EDGE, 1);
            circle(g, c.on ? x + sw - sh / 2 : x + sh / 2, cy, sh / 2 - 2, c.on ? C_ON : C_DIM);
            tx::draw(g, c.label, x + sw + 0.07f * u, cy, fs, tc, c.on, 0);
        } else {
            float rr = 0.085f * u;
            ring(g, x + rr + 1, cy, rr, c.on ? C_ACC : C_DIM, 0.03f * u);
            if (c.on) circle(g, x + rr + 1, cy, rr * 0.5f, C_ACC);
            tx::draw(g, c.label, x + 2 * rr + 0.07f * u, cy, fs, c.on ? C_TEXT : C_CAP, c.on, 0);
        }
        if (c.enabled && c.fn) {
            auto fn = c.fn;
            g_hdrHits.push_back({r, [fn, r] { fn(r); }});
        }
        return w;
    };
    float x = hx0 + pad;
    for (size_t k = 0; k < fit; k++) {
        auto &un = units[k];
        if (k > 0) lineSeg(g, x - gap, cy - 0.12f * u, x - gap, cy + 0.12f * u, C_EDGE, 1);
        for (auto &c : un.cs) x += drawCtl(c, x) + gap * (small(c) ? 0.6f : 1);
        x += 2 * gap - gap * (small(un.cs.back()) ? 0.6f : 1);
    }
    // 右端: 「その他」「設定」「終了」
    float xe = hx1 - pad - width(endBtn), xs = xe - gap - width(setBtn);
    drawCtl(endBtn, xe);
    drawCtl(setBtn, xs);
    if (fit < units.size()) {
        std::vector<int> rest;
        for (size_t k = fit; k < units.size(); k++) rest.push_back(units[k].item);
        moreBtn.on = true;
        moreBtn.fn = [rest, link, vial](RectF r) {
            HMENU m = CreatePopupMenu();
            for (int i : rest) appendMenuItem(m, i, link, vial);
            dropMenu(m, r);
        };
        drawCtl(moreBtn, xs - gap - width(moreBtn));
    }
}

// ヘッダーを押したとき。受け取ったら true
static bool headerClick(PointF p) {
    for (int i = (int)g_hdrHits.size() - 1; i >= 0; i--)
        if (g_hdrHits[i].r.Contains(p)) {
            auto fn = g_hdrHits[i].fn;
            fn();
            return true;
        }
    return false;
}
static bool inHeader(PointF p, float) { return headerShown() && p.Y < hdrPx(); }
