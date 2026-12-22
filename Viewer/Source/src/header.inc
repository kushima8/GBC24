// GBC24 Viewer: 右クリックメニューの中身と、それを上に並べるヘッダー。main.cpp の showMenu の前で #include する
//
// ヘッダーと右クリックには同じ物を全部、同じ順で出す。固定の物 (切断・並び・配信モード・最前面・ロック) はヘッダーの左端と右クリックの上、
// 設定・終了はヘッダーの右端と右クリックのいちばん下。ほかの物は設定の一覧の順 (上ほどヘッダーでは左、右クリックでは上)。
// ヘッダーのボタンは絵か 1 文字 (icons.inc。Android 版・ブラウザ版と同じ絵)。オンは橙、押せないときは薄く。マウスを乗せると名前を出す。
// 大きさは拡大率で変えず (Windows のメニューと同じ大きさ)、入りきらない物は右の物から順に点 3 つのボタンへ入れる (固定の物も)。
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
    AppendMenuW(hist, MF_STRING | (link == Link::Ok || link == Link::Demo ? 0 : MF_GRAYED), ID_SAVEMAP, L"今のキー配置を保存");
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

// ---------------------------------------------------------------- 右クリックと点 3 つの一覧に入れる 1 項目

static wstring hkTab(int i) { return g_set.c.hkVk[i] ? L"\t" + hkText(i) : wstring(); }
static void appendMenuItem(HMENU menu, int i, Link link, bool vial) {
    bool stream = streamMode();
    if (!menuItemUsable(i, stream)) return;
    switch (i) {
        case MI_CONN:
            if (vial && link == Link::Locked) AppendMenuW(menu, MF_STRING, ID_UNLOCK, L"Vial のアンロック…"); // アンロックは先頭 (Android 版・ブラウザ版と同じ)
            if (link == Link::Off) AppendMenuW(menu, MF_STRING | (g_demo ? MF_GRAYED : 0), ID_RECONNECT, L"再接続する");
            else AppendMenuW(menu, MF_STRING | (g_demo ? MF_GRAYED : 0), ID_DISCONNECT, L"切断する");
            break;
        case MI_ARR: AppendMenuW(menu, MF_POPUP, (UINT_PTR)makeArrMenu(), L"並び"); break;
        case MI_MODE: AppendMenuW(menu, MF_STRING, ID_MODE, ((stream ? L"通常モードに切り替え" : L"配信モードに切り替え") + hkTab(0)).c_str()); break;
        case MI_HIDEALL: AppendMenuW(menu, MF_STRING | (M().hideAll ? MF_CHECKED : 0), ID_HIDEALL, (L"全部隠す" + hkTab(2)).c_str()); break;
        case MI_TRANSP: AppendMenuW(menu, MF_STRING | (g_set.ms[1].transp ? MF_CHECKED : 0), ID_TRANSP, L"透過"); break;
        case MI_OPACITY: AppendMenuW(menu, MF_POPUP, (UINT_PTR)makeOpacityMenu(), (L"不透明度（" + std::to_wstring(g_set.ms[1].opacity) + L"%）").c_str()); break;
        case MI_CLICK: AppendMenuW(menu, MF_STRING | (g_set.ms[1].clickThru ? MF_CHECKED : 0), ID_CLICKTHRU, (L"クリックを通す" + hkTab(1)).c_str()); break;
        case MI_ALIAS: AppendMenuW(menu, MF_POPUP, (UINT_PTR)makeAliasMenu(), L"別名称のセット"); break;
        case MI_HIST: AppendMenuW(menu, MF_POPUP, (UINT_PTR)makeHistMenu(), L"過去のキー配置"); break;
        case MI_FIND: AppendMenuW(menu, MF_STRING | (g_band == 1 ? MF_CHECKED : 0), ID_FIND, L"キー配置から探す…\tCtrl+F"); break;
        case MI_STATS: AppendMenuW(menu, MF_STRING | (g_band == 2 ? MF_CHECKED : 0), ID_STATS, L"よく押すキーを表示"); break;
        case MI_SHEET: AppendMenuW(menu, MF_STRING, ID_SHEET, L"早見表を書き出す…"); break;
        case MI_EXIT: AppendMenuW(menu, MF_STRING, ID_EXIT, L"終了"); break;
        case MI_ZOOM: AppendMenuW(menu, MF_POPUP, (UINT_PTR)makeZoomMenu(), (L"拡大率（" + zoomLabel() + L"）").c_str()); break;
        case MI_LOCK: AppendMenuW(menu, MF_STRING | (g_set.ms[1].lock ? MF_CHECKED : 0), ID_LOCK, (L"ロック（吹き出し・タブの切り替えを止める）" + hkTab(3)).c_str()); break;
        case MI_TOP: AppendMenuW(menu, MF_STRING | (M().topmost ? MF_CHECKED : 0), ID_TOPMOST, L"最前面（いつも手前に出す）"); break;
        case MI_RELOAD: AppendMenuW(menu, MF_STRING | (link == Link::Ok && !g_demo ? 0 : MF_GRAYED), ID_RELOAD, L"キー配置を読み直す"); break;
    }
}

// ---------------------------------------------------------------- ヘッダー

static std::vector<BandHit> g_hdrHits;

static bool headerShown() {
    if (g_noHeader) return false;
    if (streamMode()) return g_hdrHover && !(g_set.ms[1].transp && g_set.ms[1].clickThru);
    return true; // 通常モードはいつも出す
}

// ---- マウスを乗せたときの名前 (ツールチップ)
struct HdrTip { RectF r; wstring t; };
static std::vector<HdrTip> g_hdrTips;
static HWND    g_tipWnd = nullptr;
static int     g_tipCur = -1;     // 乗っているボタン
static DWORD   g_tipT0 = 0;       // 乗った時刻
static bool    g_tipOn = false, g_tipBlock = false; // 押した後は、その場所から動くまで出さない
static POINT   g_tipDownPt = {};
static bool    g_inMenu = false;  // 一覧 (メニュー) を出している間は出さない
static wchar_t g_tipBuf[160];
static TOOLINFOW tipInfo() {
    TOOLINFOW ti = {};
    ti.cbSize = offsetof(TOOLINFOW, lpReserved); // 古い comctl32 でも受け取れる大きさ
    ti.uFlags = TTF_TRACK | TTF_ABSOLUTE;
    ti.hwnd = g_hwnd;
    ti.uId = 1;
    ti.lpszText = g_tipBuf;
    return ti;
}
static void tipHide() {
    if (g_tipWnd && g_tipOn) {
        TOOLINFOW ti = tipInfo();
        SendMessageW(g_tipWnd, TTM_TRACKACTIVATE, FALSE, (LPARAM)&ti);
    }
    g_tipOn = false;
}
// タイマーから呼ぶ: 0.45 秒乗っていたら、ボタンの下に名前を出す
static void hdrTipTick(HWND hwnd) {
    int   idx = -1;
    POINT cp;
    GetCursorPos(&cp);
    bool down = ((GetAsyncKeyState(VK_LBUTTON) | GetAsyncKeyState(VK_RBUTTON)) & 0x8000) != 0;
    if (IsWindowVisible(hwnd) && WindowFromPoint(cp) == hwnd) {
        POINT q = cp;
        ScreenToClient(hwnd, &q);
        for (size_t i = 0; i < g_hdrTips.size(); i++)
            if (g_hdrTips[i].r.Contains(PointF((float)q.x, (float)q.y))) idx = (int)i;
    }
    if (g_inMenu) { tipHide(); return; }
    if (idx != g_tipCur) {
        tipHide();
        g_tipCur = idx;
        g_tipT0 = GetTickCount();
        if (abs(cp.x - g_tipDownPt.x) > 4 || abs(cp.y - g_tipDownPt.y) > 4) g_tipBlock = false;
        return;
    }
    if (down) { // 押したら、その場所から動くまで出さない
        tipHide();
        g_tipBlock = true;
        g_tipDownPt = cp;
        return;
    }
    if (g_tipBlock && (abs(cp.x - g_tipDownPt.x) > 4 || abs(cp.y - g_tipDownPt.y) > 4)) { // 押した場所から動いたら、同じボタンの上でもまた出す
        g_tipBlock = false;
        g_tipT0 = GetTickCount();
    }
    if (idx < 0 || g_tipOn || g_tipBlock || GetTickCount() - g_tipT0 < 450) return;
    if (!g_tipWnd) {
        g_tipWnd = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, 0, 0, 0, 0, hwnd, nullptr,
                                   GetModuleHandleW(nullptr), nullptr);
        if (!g_tipWnd) return;
        TOOLINFOW ti = tipInfo();
        SendMessageW(g_tipWnd, TTM_ADDTOOLW, 0, (LPARAM)&ti);
    }
    lstrcpynW(g_tipBuf, g_hdrTips[idx].t.c_str(), 160);
    TOOLINFOW ti = tipInfo();
    SendMessageW(g_tipWnd, TTM_UPDATETIPTEXTW, 0, (LPARAM)&ti);
    RectF r = g_hdrTips[idx].r;
    POINT pt = {(LONG)r.X, (LONG)(r.GetBottom() + 4)};
    ClientToScreen(hwnd, &pt);
    SendMessageW(g_tipWnd, TTM_TRACKPOSITION, 0, MAKELPARAM(pt.x, pt.y));
    SendMessageW(g_tipWnd, TTM_TRACKACTIVATE, TRUE, (LPARAM)&ti);
    SetWindowPos(g_tipWnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    g_tipOn = true;
}
// 一覧を持つボタンを押したとき: ボタンの下に一覧を出し、選んだものを実行する
static void dropMenu(HMENU m, RectF r) {
    POINT pt = {(LONG)r.X, (LONG)r.GetBottom()};
    ClientToScreen(g_hwnd, &pt);
    SetForegroundWindow(g_hwnd);
    tipHide();
    g_inMenu = true;
    int id = TrackPopupMenu(m, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN, pt.x, pt.y, 0, g_hwnd, nullptr);
    g_inMenu = false;
    DestroyMenu(m);
    if (id) PostMessageW(g_hwnd, WM_COMMAND, id, 0);
}

static wstring withHk(const wchar_t *name, int hk) { return g_set.c.hkVk[hk] ? wstring(name) + L"（" + hkText(hk) + L"）" : wstring(name); }

// 続けて並べる物 (間に区切りの線を引かない)
static int hdrGroup(int i) {
    switch (i) {
        case MI_MODE: case MI_TOP: case MI_LOCK: return 1;
        case MI_TRANSP: case MI_OPACITY: return 2;
        case MI_FIND: case MI_STATS: case MI_SHEET: case MI_RELOAD: return 3;
        default: return 100 + i;
    }
}

static void paintHeader(Graphics &g, int cw, float) {
    ChromePal pal; // ヘッダーはいつも暗い下地
    g_hdrHits.clear();
    g_hdrTips.clear();
    if (!headerShown()) return;
    bool  stream = streamMode(), vial = false;
    Link  link = curLink(&vial);
    float H = hdrPx(), u = H / 0.52f, fs = 0.23f * u, cy = H / 2; // 文字は拡大率で変えない (96dpi で 15px)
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
    // 部品: 0 絵か 1 文字の四角いボタン / 1 一覧を出すボタン (絵か文字 + ▾) / 2 並びの 1 区切り (実・縦・横)
    struct Ctl {
        int     kind;
        int     icon;  // 絵 (ICN_*)。-1 は文字 (label)
        wstring label;
        bool    on, enabled;
        std::function<void(RectF)> fn;
        wstring tip;
        bool    warn = false; // 拡大率を縮めて表示している (橙の枠と文字)
    };
    struct Unit { int item; std::vector<Ctl> cs; float w; int part = 0; }; // part: 拡大率は −・＋ (1) と一覧 (2) を別々に入りきるか決める
    std::vector<Unit> units;
    auto cmd = [](int id) { return [id](RectF) { PostMessageW(g_hwnd, WM_COMMAND, id, 0); }; };
    std::vector<int> items(std::begin(MI_FIXED), std::end(MI_FIXED));
    for (int i : menuOrderNow())
        if (menuShown(i, true)) items.push_back(i); // 設定でヘッダーに出さない物は除く (点 3 つにも入れない)
    for (int i : items) {
        if (!menuItemUsable(i, stream)) continue;
        Unit un{i, {}, 0};
        auto &cs = un.cs;
        switch (i) {
            case MI_CONN:
                if (vial && link == Link::Locked) cs.push_back({0, ICN_UNLOCK, L"", false, true, cmd(ID_UNLOCK), L"Vial のアンロック…"}); // いちばん左 (Android 版・ブラウザ版と同じ)
                if (link == Link::Off) cs.push_back({0, ICN_PLUG_OFF, L"", false, !g_demo, cmd(ID_RECONNECT), L"再接続する（今は切断中）"});
                else cs.push_back({0, ICN_PLUG, L"", false, !g_demo, cmd(ID_DISCONNECT), L"切断する（Remap を使う前に）"});
                break;
            case MI_ARR: { // 実・縦・横 の順
                static const wchar_t *A[3] = {L"実", L"縦", L"横"}, *T[3] = {L"並び：実際の配置", L"並び：縦", L"並び：横"};
                for (int k = 0; k < 3; k++) cs.push_back({2, -1, A[k], M().arr == 2 - k, true, cmd(ID_ARR0 + 2 - k), T[k]});
                break;
            }
            case MI_MODE: cs.push_back({0, ICN_PIP, L"", stream, true, cmd(ID_MODE), withHk(L"配信モード", 0)}); break;
            case MI_TOP: cs.push_back({0, ICN_SQUARES, L"", M().topmost, true, cmd(ID_TOPMOST), L"最前面（いつも手前に出す）"}); break;
            case MI_LOCK: cs.push_back({0, ICN_LOCK, L"", g_set.ms[1].lock, true, cmd(ID_LOCK), withHk(L"ロック（吹き出し・タブの切り替えを止める）", 3)}); break;
            case MI_HIDEALL: cs.push_back({0, ICN_HIDE, L"", M().hideAll, true, cmd(ID_HIDEALL), withHk(L"全部隠す", 2)}); break;
            case MI_ZOOM:
                cs.push_back({0, ICN_MINUS, L"", false, zoomShown() > ZOOM_MIN, cmd(ID_ZOOMOUT), L"小さくする"});
                cs.push_back({0, ICN_PLUS, L"", false, zoomShown() < zoomTop(), cmd(ID_ZOOMIN), L"大きくする"}); // 画面に入る大きさで止まる
                un.part = 1; // −・＋ と一覧は、入りきるかを別々に決める (入りきらないときは一覧から点 3 つへ)
                units.push_back(un);
                un = Unit{i, {}, 0, 2};
                cs.push_back({1, -1, zoomLabel(), false, true, [](RectF r) { dropMenu(makeZoomMenu(), r); }, L"拡大率", zoomShrunk()});
                break;
            case MI_TRANSP: cs.push_back({0, ICN_TRANSP, L"", g_set.ms[1].transp, true, cmd(ID_TRANSP), L"透過"}); break;
            case MI_OPACITY:
                cs.push_back({1, -1, std::to_wstring(g_set.ms[1].opacity) + L"%", false, true, [](RectF r) { dropMenu(makeOpacityMenu(), r); }, L"不透明度"});
                break;
            case MI_CLICK: cs.push_back({0, ICN_POINTER, L"", g_set.ms[1].clickThru, true, cmd(ID_CLICKTHRU), withHk(L"クリックを通す", 1)}); break;
            case MI_ALIAS: cs.push_back({1, ICN_ALIAS, L"", false, true, [](RectF r) { dropMenu(makeAliasMenu(), r); }, L"別名称のセット"}); break;
            case MI_HIST: cs.push_back({1, ICN_REC, L"", g_recShown >= 0, true, [](RectF r) { dropMenu(makeHistMenu(), r); }, L"過去のキー配置"}); break;
            case MI_FIND: cs.push_back({0, ICN_FIND, L"", g_band == 1, true, cmd(ID_FIND), L"キー配置から探す（Ctrl+F）"}); break;
            case MI_STATS: cs.push_back({0, ICN_STATS, L"", g_band == 2, true, cmd(ID_STATS), L"よく押すキー"}); break;
            case MI_SHEET: cs.push_back({0, ICN_SHEET, L"", false, true, cmd(ID_SHEET), L"早見表を書き出す"}); break;
            case MI_RELOAD: cs.push_back({0, ICN_REFRESH, L"", false, link == Link::Ok && !g_demo, cmd(ID_RELOAD), L"キー配置を読み直す"}); break; // つながっていないときは薄く
        }
        if (!cs.empty()) units.push_back(un);
    }
    float gap = 0.1f * u, pad = 0.15f * u, ch = 0.38f * u, gapIn = 0.06f * u, sepW = 0.22f * u;
    auto  width = [&](const Ctl &c) {
        if (c.kind == 0) return ch;
        if (c.kind == 2) return ch * 0.92f;
        float body = c.icon >= 0 ? ch * 1.0f : tx::em(c.label, c.warn) * fs + 0.2f * u;
        return body + 0.2f * u; // ▾ の分
    };
    for (auto &un : units) {
        float w = 0;
        for (size_t k = 0; k < un.cs.size(); k++) w += width(un.cs[k]) + (k ? (un.cs[k].kind == 2 ? 0 : gapIn) : 0);
        un.w = w;
    }
    Ctl   setBtn{0, ICN_GEAR, L"", false, true, cmd(ID_SETTINGS), L"設定"}, endBtn{0, ICN_X, L"", false, true, cmd(ID_EXIT), L"終了"};
    Ctl   moreBtn{0, ICN_MENU, L"", false, true, nullptr, L"ほかのボタン（入りきらない物）"};
    float avail = cwL - 2 * pad - width(setBtn) - width(endBtn) - 2 * gap;
    auto  space = [&](size_t k) { return k == 0 ? 0.0f : (hdrGroup(units[k].item) == hdrGroup(units[k - 1].item) ? gapIn : sepW); };
    float total = 0;
    for (size_t k = 0; k < units.size(); k++) total += space(k) + units[k].w;
    size_t fit = units.size();
    if (total > avail) { // 入りきらない: 右の物から点 3 つのボタンへ (固定の物も)
        float a2 = avail - width(moreBtn) - sepW, sum = 0;
        fit = 0;
        while (fit < units.size() && sum + space(fit) + units[fit].w <= a2) {
            sum += space(fit) + units[fit].w;
            fit++;
        }
    }
    auto drawCtl = [&](const Ctl &c, float x, int segPos = -1) {
        float w = width(c);
        RectF r(x, cy - ch / 2, w, ch);
        float rad = ch * 0.16f;
        if (c.kind == 2) { // 並び: 3 つで 1 つの枠。今の物を橙に
            if (c.on) {
                Region old;
                g.GetClip(&old);
                g.SetClip(r);
                RectF big(segPos == 0 ? r.X : r.X - rad * 2, r.Y, w + (segPos == 1 ? rad * 4 : rad * 2), ch);
                fillRound(g, big, rad, C_ACC);
                g.SetClip(&old);
            }
            tx::drawCentered(g, c.label, r.X + w / 2, cy, fs * 1.05f, c.on ? C_ON : C_TEXT, c.on);
        } else if (c.kind == 0) {
            paintIconBox(g, r, c.icon, c.on, c.enabled);
        } else {
            fillRound(g, r, rad, c.on ? C_ACC : C_KEY);
            strokeRound(g, r, rad, c.on ? C_ACC : c.warn ? C_ACC : C_EDGE, c.warn ? 2.0f : 1.0f);
            Color tc = c.on ? C_ON : c.warn ? C_ACC : C_TEXT;
            float bodyW = w - 0.2f * u;
            if (c.icon >= 0) paintIcon(g, c.icon, r.X + 0.02f * u + bodyW / 2, cy, ch * 1.08f, tc); // 絵はほかのボタンと同じ 1.08 倍
            else tx::draw(g, c.label, r.X + 0.1f * u, cy, fs, tc, c.warn, 0);
            float t = 0.045f * u, ax = r.GetRight() - 0.12f * u;
            fillPoly(g, {PointF(ax - t, cy - t * 0.5f), PointF(ax + t, cy - t * 0.5f), PointF(ax, cy + t * 0.7f)}, c.on ? C_ON : (c.warn ? C_ACC : C_CAP));
        }
        if (c.enabled && c.fn) {
            auto fn = c.fn;
            g_hdrHits.push_back({r, [fn, r] { fn(r); }});
        }
        g_hdrTips.push_back({r, c.tip});
        return w;
    };
    float x = hx0 + pad;
    for (size_t k = 0; k < fit; k++) {
        auto &un = units[k];
        float sp = space(k);
        if (sp == sepW) lineSeg(g, x + sp / 2, cy - 0.12f * u, x + sp / 2, cy + 0.12f * u, C_EDGE, 1);
        x += sp;
        if (un.item == MI_ARR) { // 並びは 1 つの枠に入れる
            RectF box(x, cy - ch / 2, un.w, ch);
            fillRound(g, box, ch * 0.16f, C_KEY);
            int pos = 0;
            for (auto &c : un.cs) { drawCtl(c, x, pos); x += width(c); pos++; }
            strokeRound(g, box, ch * 0.16f, C_EDGE, 1);
            continue;
        }
        for (size_t j = 0; j < un.cs.size(); j++) {
            if (j) x += gapIn;
            x += drawCtl(un.cs[j], x);
        }
    }
    // 右端: 点 3 つ・設定・終了
    float xe = hx1 - pad - width(endBtn), xs = xe - gapIn - width(setBtn);
    drawCtl(endBtn, xe);
    drawCtl(setBtn, xs);
    if (fit < units.size()) {
        std::vector<std::pair<int, int>> rest; // (項目, part)
        for (size_t k = fit; k < units.size(); k++) rest.push_back({units[k].item, units[k].part});
        moreBtn.fn = [rest, link, vial](RectF r) {
            HMENU m = CreatePopupMenu();
            for (auto [i, part] : rest) {
                if (i == MI_ZOOM && part == 1) { // −・＋ は 1 つずつ入れる (一覧は下の「拡大率」)
                    AppendMenuW(m, MF_STRING | (zoomShown() > ZOOM_MIN ? 0 : MF_GRAYED), ID_ZOOMOUT, L"小さくする");
                    AppendMenuW(m, MF_STRING | (zoomShown() < zoomTop() ? 0 : MF_GRAYED), ID_ZOOMIN, L"大きくする");
                } else appendMenuItem(m, i, link, vial);
            }
            dropMenu(m, r);
        };
        float xm = xs - sepW - width(moreBtn);
        lineSeg(g, xs - sepW / 2, cy - 0.12f * u, xs - sepW / 2, cy + 0.12f * u, C_EDGE, 1);
        drawCtl(moreBtn, xm);
    }
}

// ヘッダーを押したとき。受け取ったら true
static bool headerClick(PointF p) {
    for (int i = (int)g_hdrHits.size() - 1; i >= 0; i--)
        if (g_hdrHits[i].r.Contains(p)) {
            tipHide();
            g_tipBlock = true;
            GetCursorPos(&g_tipDownPt);
            auto fn = g_hdrHits[i].fn;
            fn();
            return true;
        }
    return false;
}
static bool inHeader(PointF p, float) { return headerShown() && p.Y < hdrPx(); }
