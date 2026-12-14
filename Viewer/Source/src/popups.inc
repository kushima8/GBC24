// GBC24 Viewer: 小さな画面 (初回の案内・表示する GBC24 を選ぶ)。main.cpp の settings.inc の後で #include する

namespace pop {

struct Hit {
    RectF                 r;
    std::function<void()> fn;
};
struct Win {
    HWND                                                 h = nullptr;
    float                                                S = 1;
    std::function<void(Graphics &, float, float, Win &)> paint;
    std::function<void()>                                onClose;
    std::vector<Hit>                                     hits;
};
static std::map<HWND, Win *> g_wins;

static const Color BG(255, 0x1B, 0x1C, 0x1F), TX(255, 0xDE, 0xE0, 0xE4), DM(255, 0x8D, 0x92, 0x9A), AC(255, 0xFF, 0xB0, 0x00), ON(255, 0x14, 0x14, 0x14),
    SEL(255, 0x33, 0x36, 0x3B), LINE(255, 0x3A, 0x3D, 0x42);

static float button(Graphics &g, Win &w, float x, float cy, const wstring &t, bool primary, std::function<void()> fn) {
    float S = w.S, fs = 14 * S;
    float bw = tx::em(t, primary) * fs + 32 * S, bh = 32 * S;
    RectF r(x, cy - bh / 2, bw, bh);
    fillRound(g, r, 6 * S, primary ? AC : SEL);
    strokeRound(g, r, 6 * S, primary ? AC : LINE, 1);
    tx::draw(g, t, x + bw / 2, cy, fs, primary ? ON : TX, primary, 1);
    w.hits.push_back({r, fn});
    return bw;
}
static void check(Graphics &g, Win &w, float x, float cy, const wstring &t, bool on, std::function<void()> fn) {
    float S = w.S, b = 18 * S;
    RectF r(x, cy - b / 2, b, b);
    fillRound(g, r, 4 * S, on ? AC : SEL);
    strokeRound(g, r, 4 * S, on ? AC : LINE, 1);
    if (on) {
        lineSeg(g, x + b * 0.22f, cy + b * 0.02f, x + b * 0.43f, cy + b * 0.24f, ON, 2.2f * S);
        lineSeg(g, x + b * 0.43f, cy + b * 0.24f, x + b * 0.8f, cy - b * 0.22f, ON, 2.2f * S);
    }
    tx::draw(g, t, x + b + 8 * S, cy, 13.5f * S, TX, false, 0);
    w.hits.push_back({RectF(x, cy - 14 * S, b + 12 * S + tx::em(t, false) * 13.5f * S, 28 * S), fn});
}

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    auto it = g_wins.find(h);
    Win *w = it == g_wins.end() ? nullptr : it->second;
    switch (m) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC         dc = BeginPaint(h, &ps);
            RECT        rc;
            GetClientRect(h, &rc);
            if (w && rc.right > 0) {
                Bitmap   bmp(rc.right, rc.bottom, PixelFormat32bppPARGB);
                Graphics g(&bmp);
                g.SetSmoothingMode(SmoothingModeAntiAlias);
                g.SetTextRenderingHint(TextRenderingHintAntiAlias);
                g.Clear(BG);
                w->hits.clear();
                w->paint(g, (float)rc.right, (float)rc.bottom, *w);
                Graphics sg(dc);
                sg.DrawImage(&bmp, 0, 0);
            }
            EndPaint(h, &ps);
            return 0;
        }
        case WM_ERASEBKGND: return 1;
        case WM_LBUTTONDOWN:
            if (w)
                for (int i = (int)w->hits.size() - 1; i >= 0; i--)
                    if (w->hits[i].r.Contains((float)(short)LOWORD(lp), (float)(short)HIWORD(lp))) {
                        auto fn = w->hits[i].fn;
                        fn();
                        if (g_wins.count(h)) InvalidateRect(h, nullptr, FALSE);
                        return 0;
                    }
            return 0;
        case WM_SETCURSOR:
            if (w && LOWORD(lp) == HTCLIENT) {
                POINT p;
                GetCursorPos(&p);
                ScreenToClient(h, &p);
                for (auto &ht : w->hits)
                    if (ht.r.Contains((float)p.x, (float)p.y)) { SetCursor(LoadCursor(nullptr, IDC_HAND)); return TRUE; }
                SetCursor(LoadCursor(nullptr, IDC_ARROW));
                return TRUE;
            }
            break;
        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) { DestroyWindow(h); return 0; }
            break;
        case WM_DESTROY:
            if (w) {
                g_wins.erase(h);
                if (w->onClose) w->onClose();
                delete w;
            }
            return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

// 小さな画面を開く (w・h は 100% のときの大きさ)
static HWND open(const wchar_t *title, int wDip, int hDip, std::function<void(Graphics &, float, float, Win &)> paint, std::function<void()> onClose = nullptr) {
    static bool reg = false;
    HINSTANCE   inst = GetModuleHandleW(nullptr);
    if (!reg) {
        WNDCLASSW wc = {};
        wc.lpfnWndProc = proc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(IDI_APP));
        wc.lpszClassName = L"GBC24ViewerPopup";
        RegisterClassW(&wc);
        reg = true;
    }
    Win *w = new Win();
    w->S = dpiOf(g_hwnd) / 96.0f;
    w->paint = paint;
    w->onClose = onClose;
    RECT r = {0, 0, (LONG)(wDip * w->S), (LONG)(hDip * w->S)};
    AdjustWindowRectEx(&r, WS_CAPTION | WS_SYSMENU, FALSE, 0);
    int W = r.right - r.left, H = r.bottom - r.top;
    // 本体の真ん中に出す (本体が見えていなければ、本体のある画面の真ん中)。その画面の作業領域に入るようにする
    RECT        wr = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    bool        onMain = g_hwnd && IsWindowVisible(g_hwnd) && !IsIconic(g_hwnd) && GetWindowRect(g_hwnd, &wr);
    HMONITOR    mon = g_hwnd ? MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTOPRIMARY) : MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi = {sizeof(mi)};
    RECT        work = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    if (GetMonitorInfoW(mon, &mi)) work = mi.rcWork;
    if (!onMain) wr = work;
    int x = (wr.left + wr.right - W) / 2, y = (wr.top + wr.bottom - H) / 2;
    x = std::max((int)work.left, std::min(x, (int)work.right - W));
    y = std::max((int)work.top, std::min(y, (int)work.bottom - H));
    HWND h = CreateWindowExW(WS_EX_TOPMOST, L"GBC24ViewerPopup", title, WS_CAPTION | WS_SYSMENU, x, y, W, H, nullptr, nullptr, inst, nullptr);
    if (!h) { delete w; return nullptr; }
    w->h = h;
    g_wins[h] = w;
    if (HMODULE dwm = LoadLibraryW(L"dwmapi.dll")) { // 暗いタイトルバー
        typedef HRESULT(WINAPI * F)(HWND, DWORD, LPCVOID, DWORD);
        if (F f = (F)GetProcAddress(dwm, "DwmSetWindowAttribute")) {
            BOOL dark = TRUE;
            f(h, 20, &dark, sizeof(dark));
        }
    }
    ShowWindow(h, SW_SHOWNORMAL);
    SetForegroundWindow(h);
    return h;
}

} // namespace pop

// ---------------------------------------------------------------- 初回の案内 (仕様書「初回の案内」)

const wchar_t *MANUAL_URL = L"https://github.com/kushima8/GBC24/blob/main/Viewer/Manual/GBC24Viewer_%E8%AA%AC%E6%98%8E%E6%9B%B8.md"; // 説明書 (Viewer/Manual/GBC24Viewer_説明書.md)
static HWND g_guide = nullptr;

static void showGuide() {
    if (g_guide) { SetForegroundWindow(g_guide); return; }
    static bool dontShow;
    dontShow = g_set.guideHidden;
    g_guide = pop::open(L"GBC24 Viewer へようこそ", 520, 400, [](Graphics &g, float W, float H, pop::Win &w) {
        float S = w.S, x = 28 * S, y = 34 * S;
        tx::draw(g, L"GBC24 Viewer へようこそ", x, y, 20 * S, pop::TX, true, 0);
        y += 44 * S;
        wstring hk = g_set.c.hkVk[0] ? L"（" + hkText(0) + L"）" : L"";
        const wstring items[4] = {L"GBC24 を USB でつなぐ", L"設定はヘッダーの「設定」か右クリックから", L"配信するときは配信モードへ" + hk, L"Remap・Vial で割り当てを変えるときは「切断する」"};
        const wstring notes[4] = {L"つなぐと自動で割り当てを読み、押したキーが光ります", L"並び・色・レイヤーとキーの名前・ホットキーなどを変えられます",
                                  L"背景を緑にしてクロマキーで抜くか、透過や OBS のブラウザソースで取り込みます",
                                  L"ヘッダーの左端にあります。変え終わったら Remap・Vial を閉じて「再接続する」"};
        for (int i = 0; i < 4; i++) {
            circle(g, x + 13 * S, y + 10 * S, 13 * S, pop::AC);
            tx::draw(g, std::to_wstring(i + 1), x + 13 * S, y + 10 * S, 14 * S, pop::ON, true, 1);
            float ts = std::min(15 * S, (W - x - 44 * S - 20 * S) / std::max(tx::em(items[i], true), 0.1f));
            tx::draw(g, items[i], x + 38 * S, y + 4 * S, ts, pop::TX, true, 0);
            float ns = std::min(12 * S, (W - x - 44 * S - 20 * S) / std::max(tx::em(notes[i], false), 0.1f));
            tx::draw(g, notes[i], x + 38 * S, y + 26 * S, ns, pop::DM, false, 0);
            y += 60 * S;
        }
        float by = H - 34 * S;
        pop::check(g, w, x, by, L"次から表示しない", dontShow, [] { dontShow = !dontShow; });
        float cw = tx::em(L"閉じる", true) * 14 * S + 32 * S;
        pop::button(g, w, W - x - cw, by, L"閉じる", true, [&w] { DestroyWindow(w.h); });
        float mw = tx::em(L"説明書を開く", false) * 14 * S + 32 * S;
        pop::button(g, w, W - x - cw - 10 * S - mw, by, L"説明書を開く", false, [] { ShellExecuteW(nullptr, L"open", MANUAL_URL, nullptr, nullptr, SW_SHOWNORMAL); });
    }, [] {
        g_guide = nullptr;
        g_set.guideHidden = dontShow;
        saveSettings(g_hwnd);
    });
}

// ---------------------------------------------------------------- 表示する GBC24 を選ぶ (仕様書「複数台」)

static HWND g_chooser = nullptr;

static void showChooser() {
    if (g_chooser) { SetForegroundWindow(g_chooser); return; }
    static std::vector<DevInfo> devs;
    static int                  sel;
    static bool                 remember, missing;
    EnterCriticalSection(&g_lock);
    devs = g_devs;
    missing = !g_devWanted.empty();
    LeaveCriticalSection(&g_lock);
    if (devs.empty()) return;
    sel = 0;
    remember = g_set.c.devFixed;
    int h = 200 + (int)devs.size() * 46;
    g_chooser = pop::open(L"表示する GBC24 を選ぶ", 520, std::min(h, 600), [](Graphics &g, float W, float H, pop::Win &w) {
        float S = w.S, x = 28 * S, y = 34 * S;
        tx::draw(g, L"表示する GBC24 を選ぶ", x, y, 19 * S, pop::TX, true, 0);
        y += 30 * S;
        tx::draw(g, missing ? L"前に選んだ GBC24 が見つかりません。ほかの GBC24 がつながっています" : L"GBC24 が 2 台以上つながっています", x, y, 12.5f * S, pop::DM, false, 0);
        y += 26 * S;
        for (size_t i = 0; i < devs.size(); i++) {
            RectF r(x, y, W - 2 * x, 38 * S);
            bool  on = (int)i == sel;
            fillRound(g, r, 6 * S, on ? Color(255, 0x3A, 0x33, 0x1E) : pop::SEL);
            strokeRound(g, r, 6 * S, on ? pop::AC : pop::LINE, on ? 2.0f : 1.0f);
            ring(g, x + 20 * S, y + 19 * S, 7 * S, on ? pop::AC : pop::DM, 2 * S);
            if (on) circle(g, x + 20 * S, y + 19 * S, 3.5f * S, pop::AC);
            wstring t = L"GBC24・" + devs[i].label;
            float   ts = std::min(14 * S, (r.Width - 50 * S) / std::max(tx::em(t, false), 0.1f));
            tx::draw(g, t, x + 38 * S, y + 19 * S, ts, pop::TX, on, 0);
            w.hits.push_back({r, [i] { sel = (int)i; }});
            y += 46 * S;
        }
        float by = H - 34 * S;
        pop::check(g, w, x, by - 40 * S, L"次からも同じ 1 台を選ぶ", remember, [] { remember = !remember; });
        float cw = tx::em(L"表示する", true) * 14 * S + 32 * S;
        pop::button(g, w, W - x - cw, by, L"表示する", true, [&w] {
            EnterCriticalSection(&g_lock);
            g_devWanted = devs[sel].id;
            LeaveCriticalSection(&g_lock);
            g_set.c.devFixed = remember;
            g_set.c.devId = remember ? devs[sel].id : L"";
            g_chooseWait = false;
            saveSettings(g_hwnd);
            DestroyWindow(w.h);
        });
        if (missing) {
            float mw = tx::em(L"待つ", false) * 14 * S + 32 * S;
            pop::button(g, w, W - x - cw - 10 * S - mw, by, L"待つ", false, [&w] {
                g_chooseWait = true; // 前に選んだ 1 台が戻るまで 1 秒ごとに探す
                DestroyWindow(w.h);
            });
        }
    }, [] {
        g_chooser = nullptr;
        // 選ばずに閉じたときは「待つ」と同じ (何度も出さない)
        EnterCriticalSection(&g_lock);
        bool none = g_devWanted.empty();
        LeaveCriticalSection(&g_lock);
        if (none) g_chooseWait = true;
    });
}

// ---------------------------------------------------------------- クリックを通すをオンにしたときの注意

static HWND g_clickWarn = nullptr;

static void showClickWarn() {
    if (g_clickWarn) { SetForegroundWindow(g_clickWarn); return; }
    static bool dontShow;
    dontShow = false;
    g_clickWarn = pop::open(L"クリックを通す：オン", 470, 250, [](Graphics &g, float W, float H, pop::Win &w) {
        float S = w.S, x = 28 * S, y = 34 * S;
        tx::draw(g, L"クリックを通すをオンにしました", x, y, 18 * S, pop::AC, true, 0);
        y += 40 * S;
        auto line = [&](const wstring &t, bool bold, Color c) {
            float ts = std::min(14 * S, (W - 2 * x) / std::max(tx::em(t, bold), 0.1f));
            tx::draw(g, t, x, y, ts, c, bold, 0);
            y += 24 * S;
        };
        line(L"本体をクリックしても反応しません（クリックは後ろのアプリに届きます）。", false, pop::TX);
        line(L"アイコン・ヘッダー・右クリックからは戻せません。", false, pop::TX);
        y += 8 * S;
        line(L"戻すときは", true, pop::TX);
        if (g_set.c.hkVk[1]) line(L"・ホットキー " + hkText(1), false, pop::TX);
        line(L"・トレイのアイコンを右クリック →「クリックを通す」", false, pop::TX);
        float by = H - 30 * S;
        pop::check(g, w, x, by, L"次から表示しない", dontShow, [] { dontShow = !dontShow; });
        float cw = tx::em(L"OK", true) * 14 * S + 48 * S;
        pop::button(g, w, W - x - cw, by, L"OK", true, [&w] { DestroyWindow(w.h); });
    }, [] {
        g_clickWarn = nullptr;
        if (dontShow) { g_set.c.clickWarn = false; saveSettings(g_hwnd); }
        if (st::wnd) InvalidateRect(st::wnd, nullptr, FALSE);
    });
}
