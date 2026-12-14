// GBC24 Viewer: 一覧の窓 (仕様書「一覧の窓」)。よく押すキーの上位 5 つと、過去のマッピングの今と違うキーを、
// 本体の外の小さな窓に出す (本体の窓は帯の 1 行分しか高くならない)。main.cpp の bandsdraw.inc の後で #include する
//
// 中身は本体を描くとき (paintBody) に listCollect で集め、変わったら窓の大きさと位置を直して描き直す

namespace lw {
struct Row {
    wstring name, pos, cnt; // よく押すキー: 名前・位置 (薄く)・回数。今と違うキー: name に 1 行
};
static HWND             wnd = nullptr;
static int              kind = 0;      // 0 出さない / 2 よく押すキー / 3 今と違うキー
static wstring          title, empty;  // 見出しと、何もないときの文
static std::vector<Row> rows;
static wstring          sig;           // 前に出した中身 (変わったときだけ直す)
static float            ui = 20;       // 文字の大きさの元 (本体の情報欄と同じ)
static int              shownRows = 0; // 窓に入る行数 (今と違うキー)

// 窓の幅の上限 (U。本体の拡大率から決まる)。本体と並べて画面に入るかは、この幅で計算する (calcZoomFit)
constexpr float RES2 = 6.4f, RES3 = 7.6f;
static float pad() { return 0.3f * ui; }
static float fs() { return INF_FS * 0.9f * ui; }
static float lh() { return INF_LH * ui; }

// 窓の大きさ (中身から決める)。今と違うキーは画面に入る行数まで
static SIZE sizeFor(const RECT &work) {
    float f = fs(), w = tx::em(title, true) * f, h;
    if (kind == 2) {
        for (auto &r : rows) {
            float rw = tx::em(r.name, true) * f + 0.2f * ui + tx::em(r.pos, false) * f * 0.72f + 0.5f * ui + tx::em(r.cnt, true) * f;
            w = std::max(w, rw);
        }
        if (rows.empty()) w = std::max(w, tx::em(empty, false) * f);
        w = std::min(w, RES2 * ui - 2 * pad());
        h = lh() * (1 + std::max<size_t>(rows.size(), 1)) + 0.15f * ui;
        shownRows = (int)rows.size();
    } else {
        int maxRows = std::max(2, (int)((work.bottom - work.top - 2 * pad() - lh() * 1.2f) / lh()) - 1);
        shownRows = std::min((int)std::max<size_t>(rows.size(), 1), maxRows);
        for (auto &r : rows) w = std::max(w, tx::em(r.name, false) * f * 0.95f);
        if (rows.empty()) w = std::max(w, tx::em(empty, false) * f);
        w = std::min(w, RES3 * ui - 2 * pad());
        h = lh() * (1 + shownRows) + 0.15f * ui;
    }
    return {(LONG)lroundf(w + 2 * pad()), (LONG)lroundf(h + 2 * pad())};
}

static void paint(Graphics &g, int cw, int ch) {
    ChromePal pal; // いつも暗い下地 (帯と同じ)
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    g.Clear(Color(255, 0x2A, 0x2D, 0x32));
    Pen edge(Color(255, 0x5C, 0x61, 0x69), 1);
    g.DrawRectangle(&edge, 0.5f, 0.5f, cw - 1.0f, ch - 1.0f);
    float f = fs(), x0 = pad(), x1 = cw - pad(), y = pad() + lh() / 2;
    auto  fit = [&](const wstring &t, bool bold, float w) { float tw = tx::em(t, bold) * f; return tw > w + 0.5f ? f * w * 0.96f / tw : f; }; // 入らない文は小さくする (縮めるときは少し余らせる)
    tx::draw(g, title, x0, y, fit(title, true, x1 - x0), C_CAP, true, 0);
    if (rows.empty()) {
        tx::draw(g, empty, x0, y + lh(), fit(empty, false, x1 - x0), C_DIM, false, 0);
        return;
    }
    if (kind == 2) {
        for (size_t i = 0; i < rows.size(); i++) {
            float yy = y + lh() * (i + 1);
            const Row &r = rows[i];
            float ns = fit(r.name, true, x1 - x0 - tx::em(r.cnt, true) * f - 0.3f * ui);
            tx::draw(g, r.name, x0, yy, ns, C_TEXT, true, 0);
            float nx = x0 + tx::em(r.name, true) * ns + 0.2f * ui;
            float room = x1 - tx::em(r.cnt, true) * f - 0.3f * ui - nx;
            float ps = std::min(f * 0.72f, room / std::max(tx::em(r.pos, false), 0.1f));
            if (ps > 2) tx::draw(g, r.pos, nx, yy, ps, C_DIM, false, 0);
            tx::draw(g, r.cnt, x1, yy, f, C_ACC, true, 2);
        }
        return;
    }
    int n = (int)rows.size();
    for (int i = 0; i < shownRows && i < n; i++) {
        wstring t = (i == shownRows - 1 && n > shownRows) ? L"ほか " + std::to_wstring(n - i) + L" 個" : rows[i].name;
        float   s = f * 0.95f, tw = tx::em(t, false) * s;
        if (tw > (x1 - x0) + 0.5f) s *= (x1 - x0) * 0.96f / tw; // 入らない文は小さくする。縮めるときは少し余らせる (小さい字は測った幅より少し広く出るため)
        tx::draw(g, t, x0, y + lh() * (i + 1), s, C_TEXT, false, 0);
    }
}

static LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_MOUSEACTIVATE: return MA_NOACTIVATE; // 押してもフォーカスを取らない
        case WM_ERASEBKGND: return 1;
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
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static void hide() {
    if (wnd && IsWindowVisible(wnd)) ShowWindow(wnd, SW_HIDE);
}

// 本体の横に置く (右。画面の右端に入らないときは左)。上は帯の上にそろえる
static void place() {
    if (!kind || !g_hwnd || g_set.mode != 0 || !IsWindowVisible(g_hwnd) || IsIconic(g_hwnd)) { hide(); return; }
    if (!wnd) {
        WNDCLASSW wc = {};
        wc.lpfnWndProc = proc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.lpszClassName = L"GBC24ViewerList";
        RegisterClassW(&wc);
        wnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, L"GBC24 Viewer 一覧", WS_POPUP, 0, 0, 10, 10, g_hwnd, nullptr,
                              wc.hInstance, nullptr);
        if (!wnd) return;
    }
    RECT wr, cr;
    GetWindowRect(g_hwnd, &wr);
    GetClientRect(g_hwnd, &cr);
    POINT co = {0, 0};
    ClientToScreen(g_hwnd, &co);
    float U = cr.right / totalWU(0, M().arr);
    ui = std::max(U, 36.0f * dpiOf(g_hwnd) / 96); // どの並びでも同じ大きさ。拡大率が小さくても読める大きさより小さくしない
    HMONITOR    mon = MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = {sizeof(mi)};
    RECT        work = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    if (mon && GetMonitorInfoW(mon, &mi)) work = mi.rcWork;
    SIZE s = sizeFor(work);
    int  gap = MulDiv(6, dpiOf(g_hwnd), 96);
    int  x = wr.right + gap;
    if (x + s.cx > work.right) x = wr.left - gap - s.cx; // 右に入らないときは左
    if (x < work.left) { // どちらにも入らない: 本体を左へ寄せて右に並べる (本体は一覧の分も入る大きさにしてある)
        int nx = std::max((int)work.left, (int)work.right - (int)s.cx - gap - (int)(wr.right - wr.left));
        if (!g_inSizeMove && nx != wr.left) {
            SetWindowPos(g_hwnd, nullptr, nx, wr.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE); // WM_MOVE で置き直す
            return;
        }
        x = std::min((int)work.right - (int)s.cx, (int)wr.right + gap);
    }
    int y = co.y + (int)lroundf(hdrPx() + tabsHU(0) * U);
    y = std::max((int)work.top, std::min(y, (int)work.bottom - (int)s.cy));
    SetWindowPos(wnd, M().topmost ? HWND_TOPMOST : HWND_NOTOPMOST, x, y, s.cx, s.cy, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(wnd, nullptr, FALSE);
}
} // namespace lw

static void listWndPlace() { lw::place(); }

// 本体を描くたびに、一覧の中身を集める。変わったら窓を直す
static void listCollect(const Model &cur, int view) {
    int kind = 0;
    if (g_set.mode == 0 && g_band == 2) kind = 2;
    if (g_set.mode == 0 && g_band == 3 && g_recShown >= 0 && g_recShown < (int)g_recs.size()) kind = 3;
    std::vector<lw::Row> rows;
    wstring title, empty;
    if (kind == 2) {
        auto             sum = statsSum(g_statsPeriod);
        std::vector<int> bits = allBits();
        std::stable_sort(bits.begin(), bits.end(), [&](int x, int y) { return sum[x] > sum[y]; });
        title = L"よく押す順（上位 5 つ）";
        for (int i = 0; i < 5 && sum[bits[i]]; i++) {
            int      bit = bits[i];
            wstring  pos = bit >= 40 ? encPosText(bit - 40) : posText(bit / 8, bit % 8);
            uint16_t kc = codeAtBit(cur, view, bit);
            rows.push_back({std::to_wstring(i + 1) + L"．" + (kc > 1 ? aliasText(kc) : pos), kc > 1 ? pos : L"", std::to_wstring(sum[bit]) + L" 回"});
        }
        empty = g_set.c.statsOn ? L"まだ集計がありません" : L"集計はオフです（設定の「よく押すキー」）";
    } else if (kind == 3) {
        const Record &r = g_recs[g_recShown];
        Record        now = recFromModel(cur, false);
        title = layerTitle(view) + L" で今と違うキー（その時 → 今）";
        if (cur.keymapValid)
            for (int bit : allBits()) {
                uint16_t a1 = view < r.layers ? r.km[view][bit] : 0, b1 = view < now.layers ? now.km[view][bit] : 0;
                if (a1 == b1) continue;
                auto w = [](uint16_t k) { return k == 0 ? wstring(L"なし") : k == 1 ? wstring(L"透過") : aliasTextHold(k); };
                rows.push_back({(bit >= 40 ? encPosText(bit - 40) : posText(bit / 8, bit % 8)) + L"：" + w(a1) + L" → " + w(b1), L"", L""});
            }
        empty = cur.keymapValid ? L"このレイヤーは今と同じです" : L"つなぐと今の割り当てと比べます";
    }
    wstring sig = std::to_wstring(kind) + L"|" + title + L"|" + empty;
    for (auto &r : rows) sig += L"|" + r.name + L"/" + r.pos + L"/" + r.cnt;
    if (sig == lw::sig && (kind == 0) == !(lw::wnd && IsWindowVisible(lw::wnd))) return;
    lw::sig = sig;
    lw::kind = kind;
    lw::title = title;
    lw::empty = empty;
    lw::rows = rows;
    if (g_hwnd) PostMessageW(g_hwnd, WM_APP + 31, 0, 0); // 描いている途中なので、窓を動かすのは後で
}
