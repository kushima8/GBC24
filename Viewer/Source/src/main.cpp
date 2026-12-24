// GBC24 Viewer (作り直し版): 本体の表示と接続
//
// 仕様は「GBC24 Viewer 仕様書」(Claude Docs)。見た目はキャンバス「GBC24 Viewer デザイン案」に合わせる。
// 第 1 段階: 通常モードの本体 (横・縦・実際の配置)、レイヤーのタブ、情報欄、タップダンスの行、
//            接続・切断・再接続・Vial のアンロック、右クリックメニュー、ini の保存。
// 第 2 段階: 配信モード (背景・情報欄 1 行・フォーカスを取らない・どこでもドラッグ・枠なし・入力の履歴)、
//            全部隠す、タスクトレイ、ホットキー、Windows の通知、✕ でトレイに入れる。
// 第 3〜7 段階: 設定の画面・別名称・吹き出し・隠す・透過・探す・集計・過去のキー配置・早見表・
//            設定の書き出しと読み込み・ログ・OBS ブラウザソース・初回の案内・複数台・ほかのアプリの検知・二重起動の防止。
#include <winsock2.h>
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <mmsystem.h>
#include <commctrl.h>
#include <cstddef>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include <array>
#include "comm.h"
#include "text.h"
#include "geom.h"
#include "resource.h"

using namespace Gdiplus;
using std::wstring;

// ============================================================ 色 (仕様書「色」・デザイン案と同じ)

static Color C_WIN(255, 0x20, 0x21, 0x24), C_DIM(255, 0x8D, 0x92, 0x9A), C_WARN(255, 0xFF, 0x6E, 0x5A),
    C_KNOB(255, 0x96, 0x9B, 0xA3), C_MCU(255, 0x1D, 0x1F, 0x23), C_NONE(255, 0x22, 0x24, 0x28);
// 色タブで変えられる色 (描くたびに今のモードの設定から入れ直す)
static Color C_PLATE(255, 0x16, 0x18, 0x1B), C_KEY(255, 0x2C, 0x2F, 0x34), C_EDGE(255, 0x5C, 0x61, 0x69), C_TEXT(255, 0xDE, 0xE0, 0xE4),
    C_CAP(255, 0xAE, 0xB3, 0xBC), C_ACC(255, 0xFF, 0xB0, 0x00), C_ON(255, 0x14, 0x14, 0x14), C_ACC2(255, 0x50, 0xBE, 0xFF),
    C_PUSH(255, 0xFF, 0xB0, 0x00);

static Color mixC(Color a, Color b, float t) { // a と b を t の割合で混ぜる (不透明)
    auto m = [t](int x, int y) { return (BYTE)(x + (y - x) * t + 0.5f); };
    return Color(255, m(a.GetR(), b.GetR()), m(a.GetG(), b.GetG()), m(a.GetB(), b.GetB()));
}
static Color withA(Color c, float a) { return Color((BYTE)std::clamp(c.GetA() * a, 0.0f, 255.0f), c.GetR(), c.GetG(), c.GetB()); }

// ============================================================ 設定 (ini)

// モードごとに持つ設定 (仕様書「モードごとに持つ設定」)
// 色タブの 10 色 (背景・下地・キー・縁・文字・見出し・押下時・押下時の文字・回転時・押込時)
enum { COL_BG, COL_PLATE, COL_KEY, COL_EDGE, COL_TEXT, COL_CAP, COL_PRESS, COL_PRESS_TEXT, COL_TURN, COL_PUSH, COL_N };
static const COLORREF COL_DEF[COL_N] = {RGB(0x20, 0x21, 0x24), RGB(0x16, 0x18, 0x1B), RGB(0x2C, 0x2F, 0x34), RGB(0x5C, 0x61, 0x69), RGB(0xDE, 0xE0, 0xE4),
                                        RGB(0xAE, 0xB3, 0xBC), RGB(0xFF, 0xB0, 0x00), RGB(0x14, 0x14, 0x14), RGB(0x50, 0xBE, 0xFF), RGB(0xFF, 0xB0, 0x00)};
static const wchar_t *const COL_KEYS[COL_N] = {L"Background", L"Plate", L"Key", L"Edge", L"Text", L"Caption", L"Press", L"PressText", L"Turn", L"Push"};
// 情報欄の項目 (表示タブで 1 つずつ切り替える)
enum { INF_LAYER, INF_MODS, INF_STICK, INF_SPEED, INF_DZ, INF_CAL, INF_DIAG, INF_N }; // INF_DIAG (斜め入力) は前の「ファーム」と同じ印 (ini の InfoItems をそのまま使う)

struct ModeSet {
    int      arr = 2;                      // 0 横 / 1 縦 / 2 実際の配置 (初めて起動したときは実際の配置)
    int      width[3] = {1000, 560, 600};  // 前の版の本体の横幅 (拡大率へ移すときだけ使う)
    int      zoom = 100;                   // 拡大率 (%)。100% は実際の配置の幅 600px のキーの大きさ。縦・横・実際で共通
    int      x = CW_USEDEFAULT, y = CW_USEDEFAULT;
    bool     hideAll = false;              // 全部隠す
    bool     lock = false;                 // ロック: 吹き出しを出さず、タブを押してもレイヤーを切り替えない (配信モードの初めはオン)
    bool     topmost = false;              // 常に最前面
    bool     history = false;              // 入力の履歴 (配信モードだけ)
    int      histCount = 7, histSec = 5;
    COLORREF col[COL_N];                   // 色タブ
    unsigned infoMask = 0x7F;              // 情報欄に出す項目 (INF_*)。配信モードの既定はレイヤーと修飾キー
    bool     infoOn = true;                // 情報欄をまるごと消すときは false
    bool     tdRow = true;                 // タップダンスの行
    bool     transp = false;               // デスクトップ上の透過 (配信モードだけ)
    int      opacity = 85;                 // 透過のときの本体の不透明度 (%)
    bool     clickThru = false;            // クリックを通す (透過のときだけ)
    ModeSet() { memcpy(col, COL_DEF, sizeof(col)); }
};
// 両モード共通の設定
struct Common {
    wstring layerName[4];                  // レイヤー名 (8 文字まで)
    int     symLayout = 0;                 // 記号キーの表示 0 自動 / 1 JIS / 2 US
    bool    showOrig = true;               // 別名称の「元の名前も小さく出す」
    bool    showHiddenNormal = true;       // 通常モードでは隠したキーにも名前を出す
    bool    balloonStream = false;         // 吹き出しを配信に映す
    bool    offNothing = false;            // 切断中の表示: 何も出さない (配信モードだけ)
    int     readRate = 0;                  // 読み取りの頻度 0 高 4ms / 1 中 8ms / 2 低 16ms
    bool    autostart = false;
    bool    invertDial = false;            // 回転方向を反転
    bool    showCount = true, showNeedle = true;
    UINT    hkMods[4] = {MOD_CONTROL | MOD_ALT, MOD_CONTROL | MOD_ALT, MOD_CONTROL | MOD_ALT, MOD_CONTROL | MOD_ALT};
    UINT    hkVk[4] = {VK_F9, VK_F10, VK_F11, VK_F12}; // 0 = なし (モード・クリックを通す・全部隠す・ロック)
    bool    statsOn = true;                // よく押すキーの集計
    bool    pauseOnOther = true;           // ほかのアプリの通信を検知したら一時停止
    int     keyFadeMs = 100;               // キーの光が消えるまで (両モード共通。0.05〜3.00 秒)
    int     dialFadeMs = 100;              // ダイヤルの色が消えるまで (両モード共通。0.05〜3.00 秒)
    COLORREF chroma = RGB(0x00, 0xFF, 0x00); // 配信モードをグリーンバックにしたときの背景
    bool    streamTabs = false;            // 配信モードでもレイヤーのタブを出す
    bool    iconShow = true;               // 状態アイコンを出す (配信モードだけ。レイヤーのタブの右端に 2 行で。押しても何もしない)
    bool    clickWarn = true;              // クリックを通すをオンにしたとき注意の窓を出す
    std::vector<int> menuOrder;            // ヘッダーと右クリックの並び (MI_*。上ほど先 (ヘッダーは左) に出す。固定の物・設定・終了は入れない)
    unsigned menuHideHdr = 0, menuHideCtx = 0; // ヘッダー／右クリックに出さない物 (MI_* のビット。並べ替えられる物だけ。0 = 全部出す)
    int     posCx = INT_MIN, posCy = INT_MIN; // 窓の真ん中 (両モードで 1 つ。切り替えても真ん中を動かさない)
    bool    obsOn = false;                 // OBS ブラウザソース
    int     obsPort = 52424;
    bool    devFixed = false;              // 次からも同じ 1 台を選ぶ
    wstring devId;                         // そのときの 1 台
    uint64_t hid[4] = {};                  // キーごとに隠す (レイヤーごと。bit = 段*8+列、40 左回転、41 右回転)
};
struct Settings {
    int     mode = 0;                      // 0 通常 / 1 配信
    ModeSet ms[2];
    bool    follow = true;                 // 今のレイヤーに合わせる
    int     viewLayer = 0;
    bool    trayNoticeShown = false;       // ✕ でトレイに入れたことを一度だけ知らせる
    bool    hiddenToTray = false;          // 前回トレイに入れたまま終了したか
    bool    guideHidden = false;           // 初回の案内の「次から表示しない」
    Common  c;
};
static Settings g_set;
static int      g_lastFw = 1; // 最後につないだ版 0 QMK / 1 Vial / 2 タップダンスが無効の Vial (タップダンスの行に使う)
static float bodyWU(int arr);
constexpr int ZOOM_MIN = 50, ZOOM_MAX = 300;         // 拡大率の範囲 (%)
#define U100 (600.0f / bodyWU(2))                      // 拡大率 100% のときのキー 1 つ分 (96dpi の px。実際の配置の幅 600px)
static std::vector<int> menuOrderNow(); // メニューの並び (下で決める)
static bool menuShown(int i, bool header); // その物をヘッダー／右クリックに出すか (下で決める)
static HWND     g_hwnd;

// ---- 出す位置: 新しく開く窓は本体の窓を基準に出す (開いたあとは本体を動かしても付いていかない)
// 本体のある画面の作業領域 (本体が見えていなければ out は作業領域の真ん中の 0 幅の箱)
static RECT mainBox(RECT &work) {
    HMONITOR    mon = g_hwnd ? MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTOPRIMARY) : MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi = {sizeof(mi)};
    work = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    if (GetMonitorInfoW(mon, &mi)) work = mi.rcWork;
    RECT wr;
    if (g_hwnd && IsWindowVisible(g_hwnd) && !IsIconic(g_hwnd) && GetWindowRect(g_hwnd, &wr)) return wr;
    LONG cx = (work.left + work.right) / 2, cy = (work.top + work.bottom) / 2;
    return {cx, cy, cx, cy};
}
// 窓 h を、基準の窓 ref (なければ本体) の真ん中に出す。作業領域からはみ出さないようにする
static void centerOn(HWND h, HWND ref) {
    RECT work, rr = mainBox(work), hr;
    if (ref && ref != g_hwnd && IsWindowVisible(ref)) GetWindowRect(ref, &rr);
    GetWindowRect(h, &hr);
    int W = hr.right - hr.left, H = hr.bottom - hr.top;
    int x = (rr.left + rr.right - W) / 2, y = (rr.top + rr.bottom - H) / 2;
    x = std::max((int)work.left, std::min(x, (int)work.right - W));
    y = std::max((int)work.top, std::min(y, (int)work.bottom - H));
    SetWindowPos(h, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}
// 次に開くダイアログ (メッセージボックス・色・ファイルの窓) を持ち主の真ん中に出す。Windows は画面の真ん中などに出すため
static HHOOK g_cbtHook = nullptr;
static HWND  g_cbtOwner = nullptr;
static LRESULT CALLBACK cbtProc(int code, WPARAM wp, LPARAM lp) {
    if (code == HCBT_ACTIVATE) {
        wchar_t cls[16] = {};
        GetClassNameW((HWND)wp, cls, 16);
        if (!wcscmp(cls, L"#32770")) centerOn((HWND)wp, g_cbtOwner);
        UnhookWindowsHookEx(g_cbtHook);
        g_cbtHook = nullptr;
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}
static void centerNextDialog(HWND owner) {
    if (g_cbtHook) UnhookWindowsHookEx(g_cbtHook);
    g_cbtOwner = owner;
    g_cbtHook = SetWindowsHookExW(WH_CBT, cbtProc, nullptr, GetCurrentThreadId());
}
static void endCenterDialog() {
    if (g_cbtHook) { UnhookWindowsHookEx(g_cbtHook); g_cbtHook = nullptr; }
}
static int mbox(HWND owner, const wchar_t *text, const wchar_t *cap, UINT flags) {
    centerNextDialog(owner);
    int r = MessageBoxW(owner, text, cap, flags);
    endCenterDialog();
    return r;
}
static UINT     dpiOf(HWND h);
static wchar_t  g_ini[MAX_PATH];
static ModeSet &M() { return g_set.ms[g_set.mode]; }
static bool     streamMode() { return g_set.mode == 1; }

static bool dirWritable(const wchar_t *dir) {
    wchar_t p[MAX_PATH];
    swprintf(p, MAX_PATH, L"%ls\\~gbc24_write_test.tmp", dir);
    HANDLE h = CreateFileW(p, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    CloseHandle(h);
    return true;
}

static void iniPath() {
    wchar_t dir[MAX_PATH];
    GetModuleFileNameW(nullptr, dir, MAX_PATH);
    if (wchar_t *s = wcsrchr(dir, L'\\')) *s = 0;
    if (!dirWritable(dir)) { // EXE を置いたフォルダに書き込めないときは %APPDATA%\GBC24Viewer
        wchar_t app[MAX_PATH];
        if (GetEnvironmentVariableW(L"APPDATA", app, MAX_PATH)) {
            swprintf(dir, MAX_PATH, L"%ls\\GBC24Viewer", app);
            CreateDirectoryW(dir, nullptr);
        }
    }
    swprintf(g_ini, MAX_PATH, L"%ls\\GBC24Viewer.ini", dir);
    // 初めてのときは UTF-16 の印 (BOM) だけのファイルを作る。こうしないと Windows は ini を ANSI で書き、
    // 日本語以外の Windows でレイヤー名などの日本語が化ける
    if (GetFileAttributesW(g_ini) == INVALID_FILE_ATTRIBUTES) {
        HANDLE h = CreateFileW(g_ini, GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            DWORD w;
            WriteFile(h, "\xFF\xFE", 2, &w, nullptr);
            CloseHandle(h);
        }
    }
}

// 数でない値 (手で書き換えて壊れたなど) は既定の値にする
static int getInt(const wchar_t *sec, const wchar_t *key, int def) {
    wchar_t b[32];
    GetPrivateProfileStringW(sec, key, L"", b, 32, g_ini);
    wchar_t *e = nullptr;
    long     v = wcstol(b, &e, 10);
    if (e == b) return def;
    while (*e == L' ' || *e == L'\t') e++;
    return *e ? def : (int)std::clamp<long>(v, INT_MIN, INT_MAX);
}
static void putInt(const wchar_t *sec, const wchar_t *key, int v) {
    wchar_t b[32];
    swprintf(b, 32, L"%d", v);
    WritePrivateProfileStringW(sec, key, b, g_ini);
}
static COLORREF getColor(const wchar_t *sec, const wchar_t *key, COLORREF def) {
    wchar_t b[32];
    GetPrivateProfileStringW(sec, key, L"", b, 32, g_ini);
    unsigned v;
    if (swscanf(b, L"#%6x", &v) == 1) return RGB((v >> 16) & 255, (v >> 8) & 255, v & 255);
    return def;
}
static void putColor(const wchar_t *sec, const wchar_t *key, COLORREF c) {
    wchar_t b[16];
    swprintf(b, 16, L"#%02X%02X%02X", GetRValue(c), GetGValue(c), GetBValue(c));
    WritePrivateProfileStringW(sec, key, b, g_ini);
}

static const wchar_t *const SEC[2] = {L"Normal", L"Stream"};

static wstring cleanName(const wstring &s, int kind, wstring *err, bool trim); // names.inc
static void loadSettings() {
    iniPath();
    // 配信モードの既定: 背景は透明 (設定でグリーンバック)、情報欄はレイヤーと修飾キーの 1 行 (タップダンスの行は Vial 版なら両モードとも出す)
    g_set.ms[1].infoMask = 0; // 配信モードの情報欄は初め何も出さない (タップダンスの行だけ)
    g_set.mode = std::clamp(getInt(L"View", L"Mode", 0), 0, 1);
    for (int md = 0; md < 2; md++) {
        ModeSet &m = g_set.ms[md];
        const wchar_t *sec = SEC[md];
        m.arr = std::clamp(getInt(sec, L"Arrangement", 2), 0, 2);
        for (int i = 0; i < 3; i++) {
            wchar_t k[16];
            swprintf(k, 16, L"Width%d", i);
            m.width[i] = std::clamp(getInt(sec, k, m.width[i]), 400, 4000);
        }
        m.zoom = getInt(sec, L"Zoom", -1);
        if (m.zoom < 0) m.zoom = (int)lroundf(m.width[m.arr] / bodyWU(m.arr) / U100 * 100); // 前の版: 今の並びの横幅から換算
        m.zoom = std::clamp(m.zoom, ZOOM_MIN, ZOOM_MAX);
        m.x = getInt(sec, L"X", CW_USEDEFAULT);
        m.y = getInt(sec, L"Y", CW_USEDEFAULT);
        m.hideAll = getInt(sec, L"HideAll", 0) != 0;
        m.lock = md == 1 && getInt(sec, L"Lock", !getInt(L"View", L"BalloonOnStream", 0)) != 0; // 前の版の「吹き出しを配信に映す」オフは配信モードのロック
        m.topmost = getInt(sec, L"TopMost", md == 1) != 0; // 配信モードは初めから最前面 (絵を描きながら自分でも見られるように)
        m.history = md == 1 && getInt(sec, L"History", 0) != 0;
        m.histCount = std::clamp(getInt(sec, L"HistoryCount", 7), 3, 15);
        m.histSec = std::clamp(getInt(sec, L"HistorySeconds", 5), 1, 30);
        for (int i = 0; i < COL_N; i++) m.col[i] = getColor(sec, COL_KEYS[i], m.col[i]);
        m.infoMask = (unsigned)getInt(sec, L"InfoItems", (int)m.infoMask) & 0x7F;
        m.infoOn = getInt(sec, L"Info", 1) != 0;
        m.tdRow = getInt(sec, L"TapDanceRow", m.tdRow) != 0;
        if (md == 1 && getInt(L"App", L"SettingsVer", 1) < 4) m.tdRow = true; // 前の版の配信モードは既定で出さなかった。Vial 版は両モードで出す
        if (md == 1) {
            // 配信モードの既定は透過。前の版の設定 (透過オフが既定だったころ) も透過にする
            m.transp = getInt(L"App", L"SettingsVer", 1) < 3 ? true : getInt(sec, L"Transparent", 1) != 0;
            m.opacity = std::clamp(getInt(sec, L"Opacity", 85) / 5 * 5, 20, 100);
            m.clickThru = m.transp && getInt(sec, L"ClickThrough", 0) != 0;
        }
    }
    // 両モード共通にしたもの: 並び (今のモードのもの)・色 (通常モードの色)
    {
        int a = g_set.ms[g_set.mode].arr;
        g_set.ms[0].arr = g_set.ms[1].arr = a;
        g_set.ms[1 - g_set.mode].zoom = g_set.ms[g_set.mode].zoom;       // 拡大率と全部隠すは両モード共通
        g_set.ms[1 - g_set.mode].hideAll = g_set.ms[g_set.mode].hideAll;
        memcpy(g_set.ms[1].col, g_set.ms[0].col, sizeof(g_set.ms[0].col));
    }
    Common &c = g_set.c;
    {
        int old = getInt(L"Motion", L"FadeMs", 100); // 前の版は 1 つだった。両方に引き継ぐ
        c.keyFadeMs = std::clamp(getInt(L"Motion", L"KeyFadeMs", old), 50, 3000) / 50 * 50;
        c.dialFadeMs = std::clamp(getInt(L"Motion", L"DialFadeMs", old), 50, 3000) / 50 * 50;
    }
    c.chroma = getColor(L"Colors", L"ChromaKey", RGB(0x00, 0xFF, 0x00));
    c.streamTabs = getInt(L"View", L"LayerTabsInStream", 0) != 0;
    c.iconShow = getInt(L"View", L"StateIcons", 1) != 0;
    c.clickWarn = getInt(L"Notice", L"ClickThroughWarn", 1) != 0;
    g_lastFw = std::clamp(getInt(L"Connection", L"LastFirmware", 1), 0, 2);
    {
        c.posCx = getInt(L"View", L"CenterX", INT_MIN);
        c.posCy = getInt(L"View", L"CenterY", INT_MIN);
        wchar_t b[128];
        GetPrivateProfileStringW(L"View", L"MenuOrder", L"", b, 128, g_ini);
        c.menuOrder.clear();
        for (wchar_t *q = b; *q;) {
            wchar_t *e;
            long     v = wcstol(q, &e, 10);
            if (e == q) break;
            c.menuOrder.push_back((int)v);
            q = *e == L',' ? e + 1 : e;
        }
        // 出さない物 (MI_* の番号をコンマで。無ければ全部出す)
        auto hideList = [&](const wchar_t *key) {
            unsigned m = 0;
            GetPrivateProfileStringW(L"View", key, L"", b, 128, g_ini);
            for (wchar_t *q = b; *q;) {
                wchar_t *e;
                long     v = wcstol(q, &e, 10);
                if (e == q) break;
                if (v >= 0 && v < 32) m |= 1u << v;
                q = *e == L',' ? e + 1 : e;
            }
            return m;
        };
        c.menuHideHdr = hideList(L"MenuHideHeader");
        c.menuHideCtx = hideList(L"MenuHideRightClick");
    }
    for (int i = 0; i < 4; i++) {
        wchar_t k[16], b[64];
        swprintf(k, 16, L"Name%d", i);
        GetPrivateProfileStringW(L"Layers", k, L"", b, 64, g_ini);
        c.layerName[i] = cleanName(b, 0, nullptr, true); // ini を手で書き換えたときや読み込んだ設定も、8 文字・使える文字だけにする
    }
    c.symLayout = std::clamp(getInt(L"View", L"SymbolKeys", 0), 0, 2);
    c.showOrig = getInt(L"View", L"ShowOriginal", 1) != 0;
    c.showHiddenNormal = getInt(L"View", L"ShowHiddenInNormal", 1) != 0;
    c.balloonStream = getInt(L"View", L"BalloonOnStream", 0) != 0;
    c.offNothing = getInt(L"Connection", L"OffShowsNothing", 0) != 0;
    c.readRate = std::clamp(getInt(L"Connection", L"ReadRate", 0), 0, 2);
    c.autostart = getInt(L"Connection", L"Autostart", 0) != 0;
    c.statsOn = getInt(L"Connection", L"Stats", 1) != 0;
    c.obsOn = getInt(L"OBS", L"Enabled", 0) != 0;
    c.pauseOnOther = getInt(L"Connection", L"PauseOnOtherApp", 1) != 0;
    c.obsPort = std::clamp(getInt(L"OBS", L"Port", 52424), 1024, 65535);
    c.devFixed = getInt(L"Connection", L"FixedDevice", 0) != 0;
    {
        wchar_t b[512];
        GetPrivateProfileStringW(L"Connection", L"DeviceId", L"", b, 512, g_ini);
        c.devId = b;
    }
    g_set.guideHidden = getInt(L"Notice", L"GuideHidden", 0) != 0;
    c.invertDial = getInt(L"Dial", L"Invert", 0) != 0;
    c.showCount = getInt(L"Dial", L"ShowCount", 1) != 0;
    c.showNeedle = getInt(L"Dial", L"ShowNeedle", 1) != 0;
    for (int i = 0; i < 4; i++) {
        wchar_t k[16];
        swprintf(k, 16, L"Hotkey%dMods", i);
        c.hkMods[i] = (UINT)getInt(L"Hotkeys", k, (int)c.hkMods[i]);
        swprintf(k, 16, L"Hotkey%dKey", i);
        c.hkVk[i] = (UINT)getInt(L"Hotkeys", k, (int)c.hkVk[i]);
    }
    for (int i = 0; i < 4; i++) {
        wchar_t k[16], b[32];
        swprintf(k, 16, L"Layer%d", i);
        GetPrivateProfileStringW(L"Hidden", k, L"0", b, 32, g_ini);
        c.hid[i] = wcstoull(b, nullptr, 16) & ((1ull << 42) - 1);
    }
    g_set.follow = getInt(L"View", L"FollowLayer", 1) != 0;
    g_set.viewLayer = std::clamp(getInt(L"View", L"ViewLayer", 0), 0, 7);
    g_set.trayNoticeShown = getInt(L"Notice", L"TrayShown", 0) != 0;
    g_set.hiddenToTray = getInt(L"View", L"InTray", 0) != 0;
}

static void saveSettings(HWND hwnd) {
    g_set.ms[1 - g_set.mode].zoom = g_set.ms[g_set.mode].zoom; // 拡大率と全部隠すは両モード共通
    g_set.ms[1 - g_set.mode].hideAll = g_set.ms[g_set.mode].hideAll;
    WritePrivateProfileStringW(L"File", L"Version", L"1.0.0", g_ini);
    // 窓の位置は今のモードの分だけ取り直す
    RECT r;
    if (hwnd && IsWindowVisible(hwnd) && !IsIconic(hwnd) && GetWindowRect(hwnd, &r)) {
        M().x = r.left;
        M().y = r.top;
        g_set.c.posCx = (r.left + r.right) / 2; // 両モードで 1 つ (真ん中)
        g_set.c.posCy = (r.top + r.bottom) / 2;
    }
    putInt(L"View", L"Mode", g_set.mode);
    for (int md = 0; md < 2; md++) {
        ModeSet &m = g_set.ms[md];
        const wchar_t *sec = SEC[md];
        putInt(sec, L"Arrangement", m.arr);
        for (int i = 0; i < 3; i++) {
            wchar_t k[16];
            swprintf(k, 16, L"Width%d", i);
            putInt(sec, k, m.width[i]);
        }
        putInt(sec, L"Zoom", m.zoom);
        putInt(sec, L"X", m.x);
        putInt(sec, L"Y", m.y);
        putInt(sec, L"HideAll", m.hideAll);
        putInt(sec, L"Lock", m.lock);
        putInt(sec, L"TopMost", m.topmost);
        putInt(sec, L"InfoItems", (int)m.infoMask);
        putInt(sec, L"Info", m.infoOn);
        putInt(sec, L"TapDanceRow", m.tdRow);
        putInt(L"App", L"SettingsVer", 4);
        for (int i = 0; i < COL_N; i++) putColor(sec, COL_KEYS[i], g_set.ms[0].col[i]); // 色は両モード共通
        if (md == 1) {
            putInt(sec, L"Transparent", m.transp);
            putInt(sec, L"Opacity", m.opacity);
            putInt(sec, L"ClickThrough", m.clickThru);
            putInt(sec, L"History", m.history);
            putInt(sec, L"HistoryCount", m.histCount);
            putInt(sec, L"HistorySeconds", m.histSec);
        }
    }
    putInt(L"View", L"FollowLayer", g_set.follow);
    putInt(L"View", L"ViewLayer", g_set.viewLayer);
    putInt(L"View", L"InTray", g_set.hiddenToTray);
    putInt(L"Notice", L"TrayShown", g_set.trayNoticeShown);
    const Common &c = g_set.c;
    for (int i = 0; i < 4; i++) {
        wchar_t k[16];
        swprintf(k, 16, L"Name%d", i);
        WritePrivateProfileStringW(L"Layers", k, c.layerName[i].c_str(), g_ini);
    }
    for (int i = 0; i < 4; i++) {
        wchar_t k[16], b[32];
        swprintf(k, 16, L"Layer%d", i);
        swprintf(b, 32, L"%llX", (unsigned long long)c.hid[i]);
        WritePrivateProfileStringW(L"Hidden", k, b, g_ini);
    }
    putInt(L"View", L"SymbolKeys", c.symLayout);
    putInt(L"View", L"ShowOriginal", c.showOrig);
    putInt(L"View", L"ShowHiddenInNormal", c.showHiddenNormal);
    putInt(L"View", L"BalloonOnStream", c.balloonStream);
    putInt(L"Connection", L"OffShowsNothing", c.offNothing);
    putInt(L"Connection", L"ReadRate", c.readRate);
    putInt(L"Connection", L"Autostart", c.autostart);
    putInt(L"Connection", L"Stats", c.statsOn);
    putInt(L"Motion", L"KeyFadeMs", c.keyFadeMs);
    putInt(L"Motion", L"DialFadeMs", c.dialFadeMs);
    putColor(L"Colors", L"ChromaKey", c.chroma);
    putInt(L"View", L"LayerTabsInStream", c.streamTabs);
    putInt(L"View", L"StateIcons", c.iconShow);
    putInt(L"Notice", L"ClickThroughWarn", c.clickWarn);
    putInt(L"View", L"MenuVer", 4);
    if (c.posCx != INT_MIN) { putInt(L"View", L"CenterX", c.posCx); putInt(L"View", L"CenterY", c.posCy); }
    {
        wstring o;
        for (int v : menuOrderNow()) o += (o.empty() ? L"" : L",") + std::to_wstring(v);
        WritePrivateProfileStringW(L"View", L"MenuOrder", o.c_str(), g_ini);
        for (int k = 0; k < 2; k++) {
            wstring s;
            for (int v : menuOrderNow())
                if (!menuShown(v, k == 0)) s += (s.empty() ? L"" : L",") + std::to_wstring(v);
            WritePrivateProfileStringW(L"View", k == 0 ? L"MenuHideHeader" : L"MenuHideRightClick", s.c_str(), g_ini);
        }
    }
    putInt(L"OBS", L"Enabled", c.obsOn);
    putInt(L"Connection", L"PauseOnOtherApp", c.pauseOnOther);
    putInt(L"OBS", L"Port", c.obsPort);
    putInt(L"Connection", L"FixedDevice", c.devFixed);
    WritePrivateProfileStringW(L"Connection", L"DeviceId", c.devId.c_str(), g_ini);
    putInt(L"Notice", L"GuideHidden", g_set.guideHidden);
    putInt(L"Dial", L"Invert", c.invertDial);
    putInt(L"Dial", L"ShowCount", c.showCount);
    putInt(L"Dial", L"ShowNeedle", c.showNeedle);
    for (int i = 0; i < 4; i++) {
        wchar_t k[16];
        swprintf(k, 16, L"Hotkey%dMods", i);
        putInt(L"Hotkeys", k, (int)c.hkMods[i]);
        swprintf(k, 16, L"Hotkey%dKey", i);
        putInt(L"Hotkeys", k, (int)c.hkVk[i]);
    }
}

static std::vector<std::wstring> g_brokenFiles; // 壊れていて読めず、.bak を付けて残したファイル (起動したときに知らせる)
static bool g_brokenNotice = false;         // その知らせを出した (クリックでフォルダを開く)
#include "names.inc"
#include "log.inc"

// キーごとに隠す
static int  hidBit(int r, int c) { return r * 8 + c; }
static bool isHid(int layer, int bit) { return layer >= 0 && layer < 4 && ((g_set.c.hid[layer] >> bit) & 1); }

// レイヤーの名前「1：ブラシ」(名前がないときは「1：レイヤー1」)
static wstring layerTitle(int l) {
    wstring n = l >= 0 && l < 4 ? g_set.c.layerName[l] : wstring();
    return std::to_wstring(l) + L"：" + (n.empty() ? L"レイヤー" + std::to_wstring(l) : n);
}

// 色タブの色を描く色に入れる
static Color toColor(COLORREF c) { return Color(255, GetRValue(c), GetGValue(c), GetBValue(c)); }
static void applyPalette() {
    const ModeSet &m = g_set.ms[0]; // 色は両モード共通
    int sym = g_set.c.symLayout; // 記号キーの刻印。自動は Windows のキーボードの種類 (7 = 日本語) で決める
    g_labelsJis = sym == 1 || (sym == 0 && GetKeyboardType(0) == 7);
    C_PLATE = toColor(m.col[COL_PLATE]); C_KEY = toColor(m.col[COL_KEY]); C_EDGE = toColor(m.col[COL_EDGE]);
    C_TEXT = toColor(m.col[COL_TEXT]); C_CAP = toColor(m.col[COL_CAP]); C_ACC = toColor(m.col[COL_PRESS]);
    C_ON = toColor(m.col[COL_PRESS_TEXT]); C_ACC2 = toColor(m.col[COL_TURN]); C_PUSH = toColor(m.col[COL_PUSH]);
}

// ヘッダー・帯・知らせの枠・吹き出しは、色タブに関係なくいつも暗い下地に描く。
// その間だけ文字やボタンの色も初めの暗い配色に戻す (明るい配色にしたとき、暗い下地に暗い文字で読めなくなるため)
struct ChromePal {
    Color k[8];
    ChromePal() {
        k[0] = C_KEY; k[1] = C_EDGE; k[2] = C_TEXT; k[3] = C_CAP; k[4] = C_ACC; k[5] = C_ON; k[6] = C_ACC2; k[7] = C_PUSH;
        C_KEY = Color(255, 0x2C, 0x2F, 0x34); C_EDGE = Color(255, 0x5C, 0x61, 0x69); C_TEXT = Color(255, 0xDE, 0xE0, 0xE4); C_CAP = Color(255, 0xAE, 0xB3, 0xBC);
        C_ACC = Color(255, 0xFF, 0xB0, 0x00); C_ON = Color(255, 0x14, 0x14, 0x14); C_ACC2 = Color(255, 0x50, 0xBE, 0xFF); C_PUSH = Color(255, 0xFF, 0xB0, 0x00);
    }
    ~ChromePal() { C_KEY = k[0]; C_EDGE = k[1]; C_TEXT = k[2]; C_CAP = k[3]; C_ACC = k[4]; C_ON = k[5]; C_ACC2 = k[6]; C_PUSH = k[7]; }
};

// ============================================================ 画面側の動きの状態

#define HOLD_MS ((DWORD)g_set.c.keyFadeMs)  // キーの光が消えるまで (既定は離してから 0.1 秒)
#define DIAL_FADE ((DWORD)g_set.c.dialFadeMs) // 手を止めてから弧と色が消え始めるまで (既定 0.1 秒)
constexpr DWORD DIAL_FADE_LEN = 400;

struct Anim {
    DWORD keyLit[ROWS][COLS] = {};
    DWORD keyGap[ROWS][COLS] = {};  // 光っている間に押し直したら、この時刻まで一瞬消す
    uint8_t prevRaw[ROWS] = {};
    DWORD dirLit[5] = {};
    struct FlickMem { bool held = false, weak = false, done = false, tap = false; int dir = 0; };
    FlickMem flick[ROWS][COLS];   // フリック入力: 行キーごとの、最後の見え方 (held = 押していた / weak = 枠だけだった / dir = 選んでいた文字の方向 / tap = トグル入力で選んでいた / done = 倒してから中心に戻した)
    // ダイヤル
    bool  init = false;
    int   lastCw = 0, lastCcw = 0;
    float needle = 0, shown = 0;  // 針の角度 (12 時 = 0、右回りが +)。shown は描くときの角度 (なめらかに追う)
    float runStart = 0;           // 今回回し始めたときの角度
    DWORD lastTurn = 0;
    int   count = 0, side = 0;    // 続けて回した回数、向き (1 右 / -1 左)
    // トラックボール
    int   lastTbX = 0, lastTbY = 0;
    float flowX = 0, flowY = 0;
    DWORD lastRoll = 0;
    // 入力の履歴の材料
    uint8_t prevDown[ROWS] = {};
    uint8_t prevDir = 0;
    bool    stickOut = false, rolling = false, prevTdActive = false;
    DWORD   rollStart = 0;
};

// 入力の履歴 (配信モード。新しいものが先頭)
struct Hist { wstring text, sub; int n; DWORD t; };
static std::vector<Hist> g_hist;
static void pushHist(const wstring &text, const wstring &sub, DWORD now);
static void pushPos(const wstring &pos, DWORD now) { // 位置「2 段目・左から 6 番目」は 2 行 (大きく「2 段目」、下に小さく「左から 6 番目」) に分けて出す
    size_t k = pos.find(L'・');
    if (k != wstring::npos) pushHist(pos.substr(0, k), pos.substr(k + 1), now);
    else pushHist(pos, L"", now);
}
static void pushHist(const wstring &text, const wstring &sub, DWORD now) {
    if (!g_hist.empty() && g_hist[0].text == text && g_hist[0].sub == sub && now - g_hist[0].t < (DWORD)M().histSec * 1000) {
        g_hist[0].n++;
        g_hist[0].t = now;
        return;
    }
    g_hist.insert(g_hist.begin(), Hist{text, sub, 1, now});
    if (g_hist.size() > 15) g_hist.pop_back();
}
static Anim     g_anim;
static unsigned g_lastSeq = ~0u;

// ============================================================ 配置

constexpr float TABH = 0.62f;     // レイヤーのタブの段 (U)
constexpr float STAB_K = 1.45f;   // 配信モードのタブの大きさ (通常モードの何倍か)
constexpr float HISTW = 2.1f;     // 入力の履歴の列 (U。配信モードでオンのとき)
constexpr float GAP = 0.05f, KPAD = 0.03f, KMAX = 0.36f;

struct Lay {
    const geo::Arr *a;
    float           U, ox, oy, lh; // lh = 本体の高さ (情報欄まで。U)
    float X(float u) const { return ox + u * U; }
    float Y(float u) const { return oy + u * U; }
};

// 本体の高さ (U)。配信モードは情報欄の行数が少ない
// 情報欄の行数 (表示タブの項目の選び方で変わる)。oneRow = レイヤーと修飾キーだけなので 1 行にまとめる
static int infoRows(int mode, int arr, bool &oneRow) {
    const geo::Arr &a = geo::ARR[arr];
    const ModeSet  &m = g_set.ms[mode];
    oneRow = false;
    (void)a;
    // レイヤーと修飾キーは情報欄に出さない (レイヤーは上のタブ、修飾キーはキーが光るので分かる)
    unsigned mk = m.infoMask & ~((1u << INF_LAYER) | (1u << INF_MODS));
    if (!m.infoOn || !mk) return 0;
    // どの並びも 2 列。スティック: [スティック デッドゾーン 斜め入力] [キャリブ (2 行) マウス速度]
    // トラックボール: [CPI スクロール 自動マウス] [設定の保存]
    bool tb = g_model.info.pointing == Pointing::Trackball;
    static const int GJ[2][3] = {{INF_STICK, INF_DZ, INF_DIAG}, {INF_CAL, INF_SPEED, -1}}, GT[2][3] = {{INF_STICK, INF_SPEED, INF_DZ}, {INF_CAL, -1, -1}};
    int rows = 0;
    for (auto &gr : tb ? GT : GJ) { int n = 0; for (int i : gr) if (i >= 0 && (mk & (1u << i))) n += (i == INF_CAL && g_model.info.pointing != Pointing::Trackball) ? 2 : 1; rows = std::max(rows, n); } // ジョイスティックのキャリブは 2 行
    return rows;
}
// 本体の高さ (U)。情報欄の行数とタップダンスの行で変わる
// 情報欄の文字の大きさと行の高さ (U。情報欄の拡大率を掛ける)
constexpr float INF_FS = 0.33f, INF_LH = 0.5f, INF_HEAD = 0.3f;

// タップダンスの行: QMK 版はタップダンス機能が有効ではないため出さない (設定の値は Vial 版のときのために残す)。
// つながっていないときは最後につないだ版に合わせる。デモは Vial 版として扱う
// 今つないでいる版: 0 QMK / 1 Vial / 2 タップダンスが無効の Vial。分からないときは -1
static int fwKnown() {
    EnterCriticalSection(&g_lock);
    Link l = g_model.link;
    bool vial = g_model.isVial || l == Link::Locked || l == Link::Unlocking;
    bool km = g_model.keymapValid;
    int  td = g_model.tdCount;
    LeaveCriticalSection(&g_lock);
    if (!(l == Link::Ok || l == Link::Locked || l == Link::Unlocking)) return -1;
    if (!vial) return 0;
    if (km && td == 0) return 2; // 割り当てを読んで、タップダンスが 1 つもないとき
    return 1;
}
// タップダンスの行を出せるか (fwKnown と同じ値。デモは QMK 版。つないでいないときは -1 で出さない: Vial 版をつないでいるときだけ出す)
static int  tdFw() {
    if (g_demo) return g_demoVial ? 1 : 0; // デモは QMK 版の形 (テストのときだけ Vial にできる)
    return fwKnown();
}
static bool tdRowOn(int mode) { return g_set.ms[mode].tdRow && tdFw() == 1; }
static int   g_bandOpen(); // 帯を開いているか (bands.inc)
static bool g_unlockShown = false; // アンロックの案内を出している (情報欄の場所を開く)
static float bodyLH(int mode, int arr) {
    const geo::Arr &a = geo::ARR[arr];
    const ModeSet  &m = g_set.ms[mode];
    bool one;
    int  rows = infoRows(mode, arr, one);
    if (m.infoOn && tdRowOn(mode)) rows += 2; // タップダンスの行は 2 段分 (横・縦・実際とも)
    if (g_unlockShown) rows = std::max(rows, 3); // アンロック中: 案内と棒を出す分だけ情報欄の場所を開く (情報欄を消していても)
    if (rows == 0) return a.infoY - 0.3f; // 情報欄をまるごと消したときは、その分だけ縮める
    return a.infoY + rows * INF_LH * a.infoScale + 0.2f;
}
static bool  histOn(int mode) { return mode == 1 && g_set.ms[mode].history; }
static float bodyWU(int arr) { const geo::Arr &a = geo::ARR[arr]; return a.lw + 2 * a.pad; }
static float totalWU(int mode, int arr) { return bodyWU(arr) + (histOn(mode) ? HISTW : 0); }
// ヘッダーと右クリックに出す物 (同じ物を同じ順で出す。仕様書「ヘッダー」「右クリックのメニュー」)
enum { MI_CONN, MI_ARR, MI_MODE, MI_HIDEALL, MI_TRANSP, MI_OPACITY, MI_CLICK, MI_ALIAS, MI_HIST, MI_FIND, MI_STATS, MI_SHEET, MI_SETTINGS, MI_EXIT, MI_ZOOM, MI_RELOAD, MI_LOCK, MI_TOP, MI_N };
static const wchar_t *const MI_NAMES[MI_N] = {L"切断する／再接続する", L"並び", L"モードの切り替え", L"全部隠す", L"透過（配信モード）", L"不透明度（配信モード）",
                                             L"クリックを通す（配信モード）", L"別名称のセット", L"過去のキー配置", L"キー配置から探す（通常モード）",
                                             L"よく押すキー（通常モード）", L"早見表（通常モード）", L"設定", L"終了", L"拡大率", L"キー配置を読み直す", L"ロック（配信モード）", L"最前面"};
static bool     g_hdrHover = false; // 配信モード: マウスが本体の上にある (ヘッダーはこの間だけ出す)
static bool     g_noHeader = false; // OBS ブラウザソースを描いている間はヘッダー (と配信モードの上の段) を出さない
// 固定の物: 切断・並び・配信モードはヘッダーの左端にいつも出し、右クリックにも出す。設定・終了はヘッダーの右端と右クリックのいちばん下
static const int MI_FIXED[5] = {MI_CONN, MI_ARR, MI_MODE, MI_TOP, MI_LOCK}; // ロックは配信モードだけ
static bool      menuFixed(int i) { return i == MI_CONN || i == MI_ARR || i == MI_MODE || i == MI_LOCK || i == MI_TOP; }
static bool      menuEnd(int i) { return i == MI_SETTINGS || i == MI_EXIT; }
// 並べ替えられる物の初めの並び (上ほどヘッダーでは左、右クリックでは上)
static const int MI_DEFORDER[] = {MI_HIDEALL, MI_ZOOM, MI_TRANSP, MI_OPACITY, MI_CLICK, MI_ALIAS, MI_HIST, MI_FIND, MI_STATS, MI_SHEET, MI_RELOAD};
constexpr int    MI_NORDER = sizeof(MI_DEFORDER) / sizeof(MI_DEFORDER[0]);
// 保存されていた並びを直す (重なり・抜け・固定の物を除き、足りないものは初めの並びの順で後ろに足す)
static std::vector<int> menuOrderNow() {
    std::vector<int> o;
    bool seen[MI_N] = {};
    for (int i = 0; i < MI_N; i++) if (menuFixed(i) || menuEnd(i)) seen[i] = true;
    for (int v : g_set.c.menuOrder)
        if (v >= 0 && v < MI_N && !seen[v]) { seen[v] = true; o.push_back(v); }
    for (int v : MI_DEFORDER)
        if (!seen[v]) { seen[v] = true; o.push_back(v); }
    return o;
}
static bool menuOrderIsDefault() {
    auto o = menuOrderNow();
    return o.size() == (size_t)MI_NORDER && std::equal(o.begin(), o.end(), MI_DEFORDER);
}
// その物をヘッダー (header) ／右クリックに出すか。固定の物・設定・終了はいつも出す (消すと設定に戻れなくなるため)
static bool menuShown(int i, bool header) {
    if (i < 0 || i >= MI_N || menuFixed(i) || menuEnd(i)) return true;
    return !(((header ? g_set.c.menuHideHdr : g_set.c.menuHideCtx) >> i) & 1u);
}
static bool menuShownAll() {
    for (int v : MI_DEFORDER)
        if (!menuShown(v, true) || !menuShown(v, false)) return false;
    return true;
}
// その項目が今のモードで使えるか (配信モードだけ・通常モードだけのものがある)
static bool menuItemUsable(int i, bool stream) {
    bool tr = g_set.ms[1].transp;
    if ((i == MI_TRANSP || i == MI_LOCK) && !stream) return false; // ロックは配信モードだけ
    if ((i == MI_OPACITY || i == MI_CLICK) && !(stream && tr)) return false;
    if ((i == MI_FIND || i == MI_STATS || i == MI_SHEET) && stream) return false;
    return true;
}
// ヘッダーの段の高さ (px)。文字は拡大率で変えず Windows のメニューより少し大きい決まった大きさ (96dpi で 15px) なので、段も px で決める。
// 通常モードはヘッダーの段、配信モードはヘッダーが出る所 (黒い板) で、どちらもいつも取る。OBS の絵には入れない
static UINT  dpiOf(HWND h);
static float hdrPxFor(UINT dpi) { return g_noHeader ? 0.0f : 34.1f * dpi / 96; } // 96dpi で 34px (Windows のメニューより少し大きく)
static float hdrPx() { return hdrPxFor(g_hwnd ? dpiOf(g_hwnd) : 96); }
static float tabsHU(int mode) { (void)mode; return TABH + 0.44f * (STAB_K - 1); } // タブの段 (状態アイコンはタブの右端に入れるので段を足さない)。両モード同じ大きさ
static float topHU(int mode) { return tabsHU(mode) + (mode == 0 && g_bandOpen() ? 0.62f : 0); }
static float totalHU(int mode, int arr) { return bodyLH(mode, arr) + 2 * geo::ARR[arr].pad + topHU(mode); }
static float aspectOf(int mode, int arr) { return totalHU(mode, arr) / totalWU(mode, arr); }

static Lay layoutFor(int cw) {
    Lay L;
    int arr = M().arr;
    L.a = &geo::ARR[arr];
    L.U = cw / totalWU(g_set.mode, arr);
    L.ox = L.a->pad * L.U;
    L.oy = (L.a->pad + topHU(g_set.mode)) * L.U + hdrPx();
    L.lh = bodyLH(g_set.mode, arr);
    return L;
}

// ============================================================ 描画の部品

static void roundRect(GraphicsPath &p, RectF r, float rad) {
    rad = std::min(rad, std::min(r.Width, r.Height) / 2);
    float d = rad * 2;
    if (d <= 0.5f) { p.AddRectangle(r); return; }
    p.AddArc(r.X, r.Y, d, d, 180, 90);
    p.AddArc(r.GetRight() - d, r.Y, d, d, 270, 90);
    p.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0, 90);
    p.AddArc(r.X, r.GetBottom() - d, d, d, 90, 90);
    p.CloseFigure();
}
static void fillRound(Graphics &g, RectF r, float rad, Color fill) {
    GraphicsPath p;
    roundRect(p, r, rad);
    if (tx::g_sink) { tx::g_sink->fill(p, fill); return; }
    SolidBrush b(fill);
    g.FillPath(&b, &p);
}
// 倒している方向の印: キーの中央から、倒した側の辺へ開く明るい三角 (角はキーの丸みに合わせる)
static void flickMark(Graphics &g, RectF r, float rad, int dir, float a) {
    bool  ud = dir & 1; // 1 上 / 2 右 / 3 下 / 4 左
    float cx = r.X + r.Width / 2, cy = r.Y + r.Height / 2;
    float hw = (ud ? r.Width : r.Height) / 2 - rad, hd = (ud ? r.Height : r.Width) / 2 - rad;
    PointF pt[11];
    pt[0] = PointF(cx, cy);
    for (int i = 0; i < 10; i++) {
        float t = (i < 5 ? 45 + i * 11.25f : 90 - (i - 5) * 11.25f) * 3.14159265f / 180;
        float s = (hw + rad * cosf(t)) * (i < 5 ? -1 : 1), n = hd + rad * sinf(t);
        pt[i + 1] = dir == 1 ? PointF(cx + s, cy - n) : dir == 2 ? PointF(cx + n, cy + s) : dir == 3 ? PointF(cx - s, cy + n) : PointF(cx - n, cy - s);
    }
    GraphicsPath p;
    p.AddPolygon(pt, 11);
    Color fill((BYTE)(158 * a), 255, 255, 255);
    if (tx::g_sink) { tx::g_sink->fill(p, fill); return; }
    SolidBrush b(fill);
    g.FillPath(&b, &p);
}
static void strokeRound(Graphics &g, RectF r, float rad, Color col, float w, bool dash = false) {
    GraphicsPath p;
    roundRect(p, r, rad);
    if (tx::g_sink) { tx::g_sink->stroke(p, col, w, dash); return; }
    Pen pen(col, w);
    if (dash) pen.SetDashStyle(DashStyleDash);
    g.DrawPath(&pen, &p);
}
static void circle(Graphics &g, float cx, float cy, float r, Color fill) {
    if (tx::g_sink) {
        GraphicsPath p;
        p.AddEllipse(cx - r, cy - r, r * 2, r * 2);
        tx::g_sink->fill(p, fill);
        return;
    }
    SolidBrush b(fill);
    g.FillEllipse(&b, cx - r, cy - r, r * 2, r * 2);
}
// 線 1 本 (早見表の PDF でも使えるように)
static void lineSeg(Graphics &g, float x1, float y1, float x2, float y2, Color col, float w) {
    if (tx::g_sink) {
        GraphicsPath p;
        p.AddLine(x1, y1, x2, y2);
        tx::g_sink->stroke(p, col, w, false);
        return;
    }
    Pen pen(col, w);
    g.DrawLine(&pen, x1, y1, x2, y2);
}
// 塗った多角形
static void fillPoly(Graphics &g, const std::vector<PointF> &pts, Color col) {
    GraphicsPath p;
    p.AddPolygon(pts.data(), (INT)pts.size());
    if (tx::g_sink) { tx::g_sink->fill(p, col); return; }
    SolidBrush b(col);
    g.FillPath(&b, &p);
}
static void ring(Graphics &g, float cx, float cy, float r, Color col, float w, bool dash = false) {
    if (tx::g_sink) {
        GraphicsPath p;
        p.AddEllipse(cx - r, cy - r, r * 2, r * 2);
        tx::g_sink->stroke(p, col, w, dash);
        return;
    }
    Pen p(col, w);
    if (dash) p.SetDashStyle(DashStyleDash);
    g.DrawEllipse(&p, cx - r, cy - r, r * 2, r * 2);
}

// キー 1 つ。x, y, w, h は U。文字の大きさは 1U のキーと同じ計算 (横長は実際の幅、縦長は 1U の高さ)
// 集計の色: 回数の多さ (0〜1) を、キーの色から濃いオレンジへ
static Color heatColor(float h, Color base) {
    h = std::clamp(h, 0.0f, 1.0f);
    float k = 0.15f + 0.85f * h;
    auto  mix = [&](int a, int b) { return (BYTE)(a + (b - a) * k); };
    return Color(255, mix(base.GetR(), 0xE8), mix(base.GetG(), 0x6A), mix(base.GetB(), 0x00));
}

struct KeyLook {
    bool lit = false, dim = false, blink = false, hide = false; // hide = 全部隠す (文字を消す)
    bool weak = false;    // 押しているが、もうフリックの対象ではないフリック入力の行キー (面は光らせず、枠だけ)
    bool faint = false;   // 隠したキー (通常モードで割り当てを薄く出し、隅に「隠」の印)
    float heat = -1;      // よく押すキーの集計 (0〜1。多いほど濃いオレンジ)
    float cntW = 0;       // 集計の回数の札の幅 (U。右上の角に重ねる)。0 は札なし
    float alpha = 1.0f;
};
static bool g_transpNow = false; // 透過で描いている (キーとダイヤルに薄い影を付ける)
static bool g_backdropNow = false; // デスクトップの透過の窓を、マウスを乗せている間に描いている (薄い下地を敷く)

// クリックできる部分 (吹き出しを出す所)。描くたびに作り直す
struct Part {
    RectF r;
    int   row, col;   // マトリクスの位置。ダイヤルの回転は row = -1
    int   enc;        // -1 でなければダイヤルの回転 (0 左 / 1 右)
};
static std::vector<Part> g_parts;
static int g_viewShown = 0; // 今見ているレイヤー (描いたときのもの)
static void paintScene(Graphics &g, int cw, int ch); // 本体＋吹き出し (balloon.inc)

// 「隠」の印 (キーの右上の隅)
static void hidMark(Graphics &g, float x, float y, float size) {
    RectF b(x - size, y, size, size);
    fillRound(g, b, size * 0.2f, C_DIM);
    tx::draw(g, L"隠", b.X + size / 2, b.Y + size / 2, size * 0.72f, C_ON, true, 1);
}
static void drawKey(Graphics &g, const Lay &L, float x, float y, float w, float h, const Lbl &l, const Lbl *under, KeyLook k) {
    float u = L.U, gp = GAP * u;
    RectF r(L.X(x) + gp, L.Y(y) + gp, w * u - 2 * gp, h * u - 2 * gp);
    float rad = 0.12f * u, bw = 0.03f * u;
    float a = k.alpha;
    if (k.weak) k.lit = false;
    if (g_transpNow) fillRound(g, RectF(r.X + 0.025f * u, r.Y + 0.045f * u, r.Width, r.Height), rad, Color((BYTE)(90 * a), 0, 0, 0)); // 薄い影
    if (l.kind == Lbl::None && !k.lit) {
        fillRound(g, r, rad, withA(C_NONE, a));
        strokeRound(g, r, rad, withA(C_EDGE, a), bw, true);
    } else {
        Color face = k.heat >= 0 ? heatColor(k.heat, C_KEY) : C_KEY;
        fillRound(g, r, rad, withA(k.lit ? C_ACC : face, a));
        // 全部隠すのときは透過も普通の面にする (実際に効くため)
        strokeRound(g, r, rad, withA(k.lit ? C_ACC : C_EDGE, a), bw, l.kind == Lbl::Trans && !k.lit && !k.hide);
    }
    if (k.weak) strokeRound(g, r, rad, withA(C_ACC, a), 0.045f * u);
    if (k.blink) strokeRound(g, r, rad, C_ACC2, 0.07f * u);
    if (k.hide) return; // 押したことだけ光らせ、文字と TD の印は出さない
    if (l.flickDir > 0) flickMark(g, r, rad, l.flickDir, a);
    float fw = w * u - 2 * gp - 2 * KPAD * u, fh = std::min(h, 1.0f) * u - 2 * gp - 2 * KPAD * u;
    float fx = r.X + (r.Width - fw) / 2, fy = r.Y + (r.Height - fh) / 2;
    if (l.td || l.alias) { // 上の縁の札 (TD・別名) に文字が重ならないよう、札の下から書く
        float top = L.Y(y) + 0.16f * u;
        if (fy < top) { fh -= top - fy; fy = top; }
    }
    Color tc = k.lit ? C_ON : (k.dim ? C_DIM : C_TEXT);
    if (k.faint) a *= 0.45f;
    if (!l.flick.empty()) {
        // フリック入力の行キー: 中央に「倒さない」の文字、左・上・右・下の端に、その方向へ倒したときの文字。
        // 押している間は、選んでいる文字を大きく濃く、ほかを薄くする (文字の場所は変えない)
        float  off = 0.15f * u, cx = r.X + r.Width / 2, cy = r.Y + r.Height / 2;
        int    s = l.flickSel;
        PointF at[5] = {PointF(cx, cy), PointF(r.X + off, cy), PointF(cx, r.Y + off), PointF(r.GetRight() - off, cy), PointF(cx, r.GetBottom() - off)};
        Color  sub = s < 0 ? withA(k.lit ? C_ON : C_DIM, a) : withA(k.lit ? C_ON : C_TEXT, a * 0.55f);
        for (int i = 0; i < 5; i++) {
            bool  on = i == (s < 0 ? 0 : s);
            float size = s < 0 ? (i ? 0.20f : 0.28f) : on ? (i ? 0.27f : 0.32f) : (i ? 0.20f : 0.24f);
            tx::draw(g, l.flick[i], at[i].X, at[i].Y, size * u, on ? withA(tc, a) : sub, true, 1);
        }
    } else if (l.kind == Lbl::Trans) {
        if (under) tx::label(g, *under, fx, fy, fw, fh, KMAX * u, withA(k.lit ? C_ON : C_DIM, a * (k.lit ? 1.0f : 0.7f)));
    } else if (l.kind == Lbl::None) {
        tx::label(g, l, fx, fy, fw, fh, KMAX * u * 0.8f, withA(k.lit ? C_ON : C_DIM, a));
    } else {
        tx::label(g, l, fx, fy, fw, fh, KMAX * u, withA(tc, a));
    }
    if (l.alias) { // 別名称の印: キーの上の縁の右寄りに重ねる小さな札 (TD の印と同じ作りで灰色)
        // TD の印と並ぶときは、TD の印の右に間を空けて置く (重ねない)
        RectF t = l.td ? RectF(L.X(x) + 0.50f * u, L.Y(y) - 0.02f * u, 0.38f * u, 0.16f * u) : RectF(L.X(x) + w * u - 0.56f * u, L.Y(y) - 0.02f * u, 0.42f * u, 0.16f * u);
        // 集計で回数の札が付くキーは、位置はそのままで薄くする (回数の札が上に重なる。隠の印と同じ)
        float ba = a;
        if (k.cntW > 0) ba = a * 0.35f;
        fillRound(g, t, 0.05f * u, withA(C_CAP, ba));
        tx::draw(g, L"別名", t.X + t.Width / 2, t.Y + t.Height / 2, 0.11f * u, withA(C_ON, ba), true, 1);
    }
    if (l.td) { // タップダンスの印: キーの上の縁に重ねる小さな札
        RectF t(L.X(x) + 0.14f * u, L.Y(y) - 0.02f * u, 0.32f * u, 0.16f * u);
        float ba = a; // 集計で回数の札が付くキーは薄くする (別名の札と同じ)
        if (k.cntW > 0) ba = a * 0.35f;
        fillRound(g, t, 0.05f * u, withA(C_ACC2, ba));
        tx::draw(g, L"TD", t.X + t.Width / 2, t.Y + t.Height / 2, 0.11f * u, withA(C_ON, ba), true, 1);
    }
    if (k.faint) hidMark(g, r.GetRight() - 0.03f * u, r.Y + 0.03f * u, 0.25f * u);
}

// ============================================================ 割り当ての取り出し

// 別名称があれば、別名称を大きく、元の名前を小さく下に (キーの上の縁に「別名」の札)
static Lbl withAlias(uint16_t kc, Lbl l) {
    const wstring *a = aliasOf(kc);
    if (!a || l.kind != Lbl::Normal) return l;
    wstring orig;
    for (size_t i = 0; i < l.top.size(); i++) orig += l.top[i];
    if (!orig.empty()) orig += L"+";
    orig += lineText(l);
    // 長押し (Mod-Tap・Layer-Tap) とタップダンスは、長押しの方も消さずに「A／長押し Shift」「E／Alt」と出す
    bool hold = (kc >= 0x2000 && kc <= 0x4FFF) || l.td;
    if (hold && !l.sub.empty()) { orig += L"／"; for (auto &t : l.sub) orig += t; }
    Lbl r;
    r.kind = Lbl::Normal;
    r.td = l.td;
    r.alias = true;
    size_t nl = a->find(L'\n');
    r.main = nl == wstring::npos ? std::vector<wstring>{*a} : std::vector<wstring>{a->substr(0, nl), a->substr(nl + 1)};
    if (g_set.c.showOrig) r.sub = {orig};
    return r;
}

// 1 行の名前 (履歴・タップダンスの行など)。別名称があればそちら (2 行の別名称は空白でつなぐ)
static wstring aliasText(uint16_t kc) {
    if (const wstring *a = aliasOf(kc)) {
        wstring t = *a;
        std::replace(t.begin(), t.end(), L'\n', L' ');
        return t;
    }
    return keyText(kc);
}
// フリック入力の行キー (Remap は User 0〜11、Vial 版は Flick Tog の後ろの 12 個。トグル入力がない前のファームは Flick Aa の後ろの 12 個) なら何番目か。対応していないファームや、ほかのキーなら -1
static int flickIndex(const Model &m, uint16_t kc) {
    if (!m.info.valid || !m.info.flick) return -1;
    int i = kc - (kc >= FLICK_FIRST ? FLICK_FIRST : m.info.flickTog ? FLICK_FIRST_VIAL : FLICK_FIRST_VIAL_OLD);
    return i >= 0 && i < FLICK_COUNT ? i : -1;
}
// 履歴に積む 1 行の名前。フリック入力の行キーは、別名称がなければ行の名前 (今が かな か英字かで変わる)
static wstring aliasText(const Model &m, uint16_t kc) {
    int f = flickIndex(m, kc);
    if (f >= 0 && !aliasOf(kc)) return flickRowName(f, m.st.flickAlpha);
    return aliasText(kc);
}
// aliasText に、長押しのキー (Mod-Tap・Layer-Tap) は長押しの方も付けた 1 行 (例「A（長押し Shift）」「X（長押し L2）」)。別名称があればそのまま
static wstring aliasTextHold(uint16_t kc) {
    wstring t = aliasText(kc);
    if (aliasOf(kc) || kc < 0x2000 || kc > 0x4FFF || !(kc & 0xFF)) return t;
    return t + L"（長押し " + (kc < 0x4000 ? modWords((kc >> 8) & 0x1F, L"+") : L"L" + std::to_wstring((kc >> 8) & 0xF)) + L"）";
}

static TdDef tdOf(const Model &m, uint16_t kc) {
    TdDef d = {};
    if (kc < 0x5700 || kc > 0x57FF) return d;
    int n = kc & 0xFF;
    if (n >= m.tdCount) return d;
    for (int i = 0; i < 4; i++) d.act[i] = m.td[n][i];
    d.valid = true;
    return d;
}

// 押している行キー f で、いま選んでいる文字の方向と、トグル入力で選んでいるか。
// トラックボール構成は、押した時点で出した文字がそのまま入っている。ジョイスティック構成のトグル入力は離したときに文字を出すので、
// 同じ行キーを続けて押している間は「直前に出した文字の次」
struct FlickPick { int dir; bool tap; };
static FlickPick flickPick(const State &st, int f) {
    if (st.flickTap || st.flickDir || st.flickKey != f + 1 || (st.flickTog & 0x0F) != f + 1) return {st.flickDir, st.flickTap};
    return {flickPosDir((uint8_t)flickNextPos(f, st.flickAlpha, (st.flickTog >> 4) & 0x07)), true};
}

// キーコードから、キーの上に書く形を作る (別名称・フリック入力の行キーを含む)
static Lbl labelOfCode(const Model &m, uint16_t kc) {
    int f = flickIndex(m, kc);
    if (f >= 0) {
        // 押している間は、別名称があっても 5 文字を出し、いま選んでいる文字を強調する (゛゜小 は倒さないので名前のまま)
        const State &st = m.st;
        bool held = st.flickKey == f + 1 && f != FLICK_MARK;
        FlickPick p = flickPick(st, f);
        Lbl  l = flickLabel(f, st.flickAlpha, held ? p.dir : -1, p.tap);
        return held ? l : withAlias(kc, l);
    }
    TdDef td = tdOf(m, kc);
    return withAlias(kc, keyLabel(kc, &td));
}

// 光っている行キーの見え方を決める (down = 今も押している)。フリックの対象は、最後に押した行キー 1 つだけ (st.flickKey)。
// 押したままでも、もうフリックの対象ではない行キーは枠だけにする (k.weak)。
// 離したあと光が残っている間は、離す直前の見え方のまま (枠だけだった行キーは枠だけ、光っていた行キーは最後に選んでいた文字)。
// 倒してから中心に戻すと、その時点で文字が入力され、離しても何も入力されない。この間 (done) は FLICK_NOSEL (どれも大きくしない)
static void flickLook(const Model &m, uint16_t kc, Lbl &l, KeyLook &k, bool down, int r, int c) {
    int f = flickIndex(m, kc);
    if (f < 0 || f == FLICK_MARK) return;
    Anim::FlickMem &mem = g_anim.flick[r][c];
    if (!k.lit || (down && !mem.held)) mem = Anim::FlickMem();
    if (down) {
        mem.weak = m.st.flickKey != f + 1;
        if (!mem.weak) {
            FlickPick p = flickPick(m.st, f);
            mem.done = !p.tap && !p.dir && (mem.done || (mem.dir > 0 && !mem.tap));
            mem.dir = p.dir; mem.tap = p.tap;
        }
    }
    mem.held = down;
    if (m.st.flickKey == f + 1) {
        if (!down && !k.lit) { l = withAlias(kc, flickLabel(f, m.st.flickAlpha, -1)); return; } // 同じ行キーをほかにも置いているとき、押した方だけ
    } else {
        if (!k.lit) return;
        if (mem.weak) { k.weak = !k.hide; return; }
        if (l.flick.empty()) return;
        l = flickLabel(f, m.st.flickAlpha, mem.dir, mem.tap);
    }
    if (mem.done && !l.flick.empty()) l.flickSel = FLICK_NOSEL;
}

// 表示するレイヤーでのラベル。透過なら下のレイヤーで実際に効く割り当てを under に入れる
static void labelAt(const Model &m, int layer, int r, int c, Lbl &out, Lbl &under, bool &hasUnder) {
    hasUnder = false;
    if (!m.keymapValid) { out = Lbl(); return; }
    uint16_t kc = m.keymap[std::min(layer, m.layerCount - 1)][r][c];
    out = labelOfCode(m, kc);
    if (out.kind == Lbl::Trans) {
        for (int l = std::min(layer, m.layerCount - 1) - 1; l >= 0; l--) {
            uint16_t k2 = m.keymap[l][r][c];
            if (k2 == 0x0001) continue;
            under = labelOfCode(m, k2);
            hasUnder = true;
            break;
        }
    }
}

// タップダンスの途中の候補 (仕様書「タップダンス」)
struct TdNow { bool active = false; int idx = 0; int act = 0; int count = 0; wstring status; uint16_t acts[4] = {}; };
// 判定の考え方: 確定するまでは「タップ側」(1 回目なら 1 回、2 回目なら 2 回) を候補にし、
// 押したまま確定したら (タッピングタームを過ぎた・ほかのキーで割り込まれた) 長押し側 (長押し・1 回＋長押し) にする。
// ファームは確定して離すとすぐに状態を消すので、最後に見た候補をしばらく残して光らせる
static TdNow g_tdLast;
static DWORD g_tdLastAt = 0;
static TdNow tdNow(const Model &m, bool live) {
    TdNow t;
    const State &s = m.st;
    if (!live) { g_tdLast = TdNow(); return t; }
    DWORD now = GetTickCount();
    if (!s.tdIndex) { // 終わった: 最後の候補を確定として少しの間出す
        if (g_tdLast.active && now - g_tdLastAt < std::max<DWORD>(500, HOLD_MS)) {
            t = g_tdLast;
            t.status = L"確定";
            return t;
        }
        return t;
    }
    t.active = true;
    t.idx = s.tdIndex - 1;
    t.count = s.tdCount;
    if (t.idx < m.tdCount)
        for (int i = 0; i < 4; i++) t.acts[i] = m.td[t.idx][i];
    bool held = s.tdFinished && s.tdPressed; // 押したまま確定した
    if (s.tdCount >= 3) { t.act = 0; t.status = L"×" + std::to_wstring(s.tdCount); }
    else if (s.tdCount == 1) { t.act = held ? 1 : 0; t.status = held ? L"確定" : L"判定中"; }
    else { t.act = held ? 3 : 2; t.status = held ? L"確定" : L"判定中"; }
    g_tdLast = t;
    g_tdLastAt = now;
    return t;
}
// 未設定の動作は Vial と同じ代用先
static uint16_t tdAct(const TdNow &t, int i) {
    if (t.acts[i]) return t.acts[i];
    if (i == 3 && t.acts[1]) return t.acts[1];
    return t.acts[0];
}
static const wchar_t *const TD_NAMES[4] = {L"1 回", L"長押し", L"2 回", L"1 回＋長押し"};

// ============================================================ 本体の描画

static int highest(const State &s) { return highestLayer(s.layerState, s.defaultLayerState); }

struct TabHit { RectF r; int layer; };
static std::vector<TabHit> g_tabHits;
static RectF               g_followHit, g_linkHit;

static bool g_inSizeMove = false, g_userSized = false; // ドラッグで動かしている・縁で大きさを変えた
#include "bands.inc"
static int g_bandOpen() { return g_band; }

static void bandX(const Lay &L, float &x0, float &x1, float &y1) {
    const geo::Arr &a = *L.a;
    float u = L.U;
    if (a.caseN) { // 実際の配置: 外装の形の上の辺 (縁取りの分 0.14U 外へ)
        float mn = 1e9f, mx = -1e9f, top = 1e9f;
        for (int i = 0; i < a.caseN; i++) top = std::min(top, a.casePts[i][1]);
        for (int i = 0; i < a.caseN; i++)
            if (a.casePts[i][1] <= top + 0.01f) { mn = std::min(mn, a.casePts[i][0]); mx = std::max(mx, a.casePts[i][0]); }
        x0 = L.X(mn - 0.14f); x1 = L.X(mx + 0.14f); y1 = L.Y(top) + 0.3f * u;
    } else {
        x0 = L.X(-0.24f); x1 = L.X(a.lw + 0.24f); y1 = L.oy + 0.3f * u;
    }
}
#include "icons.inc"
// 状態アイコン 1 つ。kind 0 鍵 (ロック) / 1 矢印と点線 (クリックを通す) / 2 重ねた四角 (最前面) / 3 「隠」(全部隠す)。
// ヘッダーのボタンと同じ見た目 (オンは橙)。押しても何もしない
static void paintStateIcon(Graphics &g, int kind, RectF r, bool on) {
    static const int IC[4] = {ICN_LOCK, ICN_POINTER, ICN_SQUARES, ICN_HIDE};
    ChromePal pal; // ヘッダーと同じ決まった色で描く (色タブの色にはしない。オンは橙)
    paintIconBox(g, r, IC[kind], on);
}
static void paintTabs(Graphics &g, const Lay &L, int cw, const Model &m, bool live, int view) {
    g_tabHits.clear();
    g_followHit = RectF();
    bool  stream = streamMode();
    float k = STAB_K; // タブの大きさは両モードで同じ
    float u = L.U, y = hdrPx() + 0.16f * u, h = 0.44f * u * k, x = L.ox;
    int   cur = live ? highest(m.st) : -1;
    int   def = live ? highestLayer(0, m.st.defaultLayerState) : 0;
    int   n = m.keymapValid ? std::min(m.layerCount, 4) : 4;
    // 見出しは付けない (配信モードとそろえる)
    float right = cw - L.ox;
    if (stream) { // 配信モード: 板の中 (実際の配置は外装の形の中) に収まるときだけ全部の名前を出す。透明でもグリーンバックでも同じ所で決める
        float bx0, bx1, by1;
        bandX(L, bx0, bx1, by1);
        x = std::max(x, bx0 + 0.12f * u);
        right = std::min(right, bx1 - 0.12f * u);
    }
    // 状態アイコン (配信モードだけ。タブの右端に 2 行で。並びはヘッダーと同じ: 上 最前面・ロック / 下 全部隠す・クリックを通す)
    // クリックを通すは透明のときだけ。ヘッダーが出ていないときも本体を見て分かるように。押しても何もしない
    if (stream && g_set.c.iconShow && !g_noHeader) { // OBS のブラウザソースには出さない (見る人には要らないので)
        float gp = 0.04f * u * k, cs = (h - gp) / 2, gw = 2 * cs + gp;
        float ix = right - gw;
        struct Ic { int kind; bool on; };
        std::vector<Ic> all = {{2, M().topmost}, {0, g_set.ms[1].lock}, {3, M().hideAll}};
        if (g_set.ms[1].transp) all.push_back({1, g_set.ms[1].clickThru});
        for (size_t i = 0; i < all.size(); i++) {
            RectF r(ix + (i % 2) * (cs + gp), y + (i / 2) * (cs + gp), cs, cs);
            paintStateIcon(g, all[i].kind, r, all[i].on);
        }
        right = ix - 0.12f * u; // タブはアイコンの左まで
    }
    // タブ: 「1：レイヤー1」。入りきらないときは今のタブだけ名前まで出し、ほかは番号だけ
    float avail = right - x;
    float ts = 0.21f * u * k, pad = 0.16f * u * k, gapw = 0.08f * u * k;
    auto name = [&](int l) { return layerTitle(l); };
    float full = 0;
    for (int l = 0; l < n; l++) full += tx::em(name(l), true) * ts + 2 * pad + gapw;
    bool narrow = full > avail;
    for (int l = 0; l < n; l++) {
        wstring t = (!narrow || l == view) ? name(l) : std::to_wstring(l);
        if (M().hideAll) t = std::to_wstring(l); // 全部隠す: レイヤーの名前も隠して番号だけ
        float   w = std::max(tx::em(t, true) * ts + 2 * pad, 0.44f * u * k);
        RectF   r(x, y, w, h);
        bool    on = (l == view);
        // 表示中のタブは白い枠 (文字の色)。橙で塗るのは押したキーだけにして、見分けやすくする
        fillRound(g, r, 0.08f * u, on ? mixC(C_PLATE, C_TEXT, 0.16f) : C_PLATE);
        strokeRound(g, r, 0.08f * u, on ? C_TEXT : (l == cur ? C_ACC2 : C_EDGE), (on ? 0.045f : l == cur ? 0.035f : 0.02f) * u);
        tx::draw(g, t, r.X + w / 2, y + h / 2, ts, on ? C_TEXT : mixC(C_PLATE, C_TEXT, 0.7f), true, 1);
        if (live && l == def) { // 既定レイヤー (0 でも付ける)
            float bs = 0.13f * u * k, bw = tx::em(L"既定", true) * bs + 0.12f * u * k, bh = 0.2f * u * k;
            RectF br(r.X + 0.06f * u, y - bh * 0.55f, bw, bh);
            fillRound(g, br, bh / 2, C_ACC2);
            tx::draw(g, L"既定", br.X + bw / 2, br.Y + bh / 2, bs, C_ON, true, 1);
        }
        if (tabBadge(l) > 0) { // 帯の数 (探す: 見つかった数、過去のキー配置: 違う数)
            wstring bt = std::to_wstring(tabBadge(l));
            float   bs = 0.15f * u, bw = std::max(0.24f * u, tx::em(bt, true) * bs + 0.1f * u);
            RectF   br(r.GetRight() - bw * 0.7f, y - 0.1f * u, bw, 0.22f * u);
            fillRound(g, br, 0.11f * u, C_ACC2);
            tx::draw(g, bt, br.X + bw / 2, br.Y + br.Height / 2, bs, C_ON, true, 1);
        }
        if (!(stream && g_set.ms[1].lock)) g_tabHits.push_back({r, l}); // ロック中 (配信モードだけ) は押しても切り替えない
        x += w + gapw;
    }
}

// タブを押したとき: そのレイヤーを見る。有効なレイヤーのタブなら連動に戻す
// 配信モードの上の段 (ヘッダーとタブ) の左右の端と、板の中まで伸ばした下の端 (px)。本体の板とそろえる
static bool tabClick(PointF p) {
    for (auto &t : g_tabHits)
        if (t.r.Contains(p)) {
            Model m;
            EnterCriticalSection(&g_lock);
            int cur = g_model.link == Link::Ok || g_demo ? highest(g_model.st) : -1;
            LeaveCriticalSection(&g_lock);
            (void)m;
            g_set.viewLayer = t.layer;
            g_set.follow = t.layer == cur;
            saveSettings(g_hwnd);
            InvalidateRect(g_hwnd, nullptr, FALSE);
            return true;
        }
    return false;
}

static void paintPlate(Graphics &g, const Lay &L) {
    const geo::Arr &a = *L.a;
    float u = L.U;
    if (a.caseN) {
        // 実際の配置: 外装の形 (簡略) とマイコンのカバー
        GraphicsPath p;
        std::vector<PointF> pts;
        for (int i = 0; i < a.caseN; i++) pts.push_back(PointF(L.X(a.casePts[i][0]), L.Y(a.casePts[i][1])));
        p.AddPolygon(pts.data(), (INT)pts.size());
        SolidBrush b(C_PLATE);
        g.FillPath(&b, &p);
        Pen pen(C_PLATE, 0.28f * u);
        pen.SetLineJoin(LineJoinRound);
        g.DrawPath(&pen, &p);
        // 情報欄の下地 (外装の形の下に、情報欄の高さの分)
        if (L.lh > a.infoY - 0.3f) fillRound(g, RectF(L.X(-0.24f), L.Y(a.infoY - 0.45f), (a.lw + 0.48f) * u, (L.lh - a.infoY + 0.45f + 0.24f) * u), 0.25f * u, C_PLATE);
        RectF mc(L.X(a.mcu[0]), L.Y(a.mcu[1]), a.mcu[2] * u, a.mcu[3] * u);
        fillRound(g, mc, 0.1f * u, C_MCU);
        strokeRound(g, mc, 0.1f * u, Color(13, 255, 255, 255), 1);
    } else {
        RectF r(L.X(-0.24f), L.Y(-0.24f), (a.lw + 0.48f) * u, (L.lh + 0.48f) * u);
        fillRound(g, r, 0.25f * u, C_PLATE); // 配信モードのグリーンバックでは、窓いっぱいの板を paintBody の初めに敷いてある
    }
}

// ダイヤル (仕様書「ダイヤル」、デザイン案 dial2)
static void paintDial(Graphics &g, const Lay &L, const Model &m, int layer, bool live, DWORD now, bool push, bool hidden) {
    const geo::Arr &a = *L.a;
    float cx = L.X(a.dialX), cy = L.Y(a.dialY), R = a.dialR * L.U, k = R / 84;
    // キーごとに隠した札 (左回転・右回転・押込)。配信モードは消し、通常モードは薄く出して「隠」の印
    bool stream = g_set.mode == 1;
    bool hb[3] = {isHid(layer, 40), isHid(layer, 41), isHid(layer, hidBit(4, 2))};
    bool gone[3], faint[3];
    for (int i = 0; i < 3; i++) {
        gone[i] = hb[i] && (stream || !g_set.c.showHiddenNormal);
        faint[i] = hb[i] && !gone[i];
    }
    if (g_transpNow) circle(g, cx + 0.025f * L.U, cy + 0.045f * L.U, R, Color(90, 0, 0, 0));
    // 外周と目盛り (15° ごと)
    circle(g, cx, cy, R, C_KEY);
    {
        Pen tick(C_DIM, std::max(1.0f, R * 6.2832f * 1.4f / 360));
        for (int i = 0; i < 24; i++) {
            float an = (i * 15.0f - 90) * 3.14159265f / 180;
            g.DrawLine(&tick, cx + cosf(an) * R * 0.845f, cy + sinf(an) * R * 0.845f, cx + cosf(an) * R * 0.99f, cy + sinf(an) * R * 0.99f);
        }
    }
    // 今回回した分の弧 (水色)。手を止めて約 1 秒で、ゆっくり消える
    float fade = 0;
    if (live && g_anim.count > 0) {
        DWORD dt = now - g_anim.lastTurn;
        fade = dt < DIAL_FADE ? 1.0f : std::max(0.0f, 1.0f - (float)(dt - DIAL_FADE) / DIAL_FADE_LEN);
    }
    if (fade > 0) {
        float a0 = std::min(g_anim.runStart, g_anim.shown), a1 = std::max(g_anim.runStart, g_anim.shown);
        if (a1 - a0 > 0.5f) {
            SolidBrush arc(withA(C_ACC2, fade));
            g.FillPie(&arc, cx - R + 2, cy - R + 2, 2 * R - 4, 2 * R - 4, a0 - 90, a1 - a0);
        }
    }
    Pen edge(push ? C_PUSH : C_EDGE, 2);
    g.DrawEllipse(&edge, cx - R + 1, cy - R + 1, 2 * R - 2, 2 * R - 2);
    circle(g, cx, cy, R * 0.845f, C_KEY);
    // 針 (オレンジ。長さは半径の 0.23 倍)。設定で消せる
    if (g_set.c.showNeedle) {
        GraphicsState st = g.Save();
        g.TranslateTransform(cx, cy);
        g.RotateTransform(g_anim.shown);
        float nw = std::max(3.0f, R * 0.054f);
        fillRound(g, RectF(-nw / 2, -R + 2, nw, R * 0.23f), nw / 2, C_ACC);
        g.Restore(st);
    }
    // 続けて回した回数
    if (fade > 0 && g_anim.count > 1 && g_set.c.showCount)
        tx::draw(g, L"×" + std::to_wstring(g_anim.count), cx, cy - 51.5f * k, 9 * k, withA(C_ACC2, fade), true, 1);
    // 札: 左回転・右回転・押込
    float cap = 0.20f * L.U, ch = 10 * k * 1.25f, off = 25 * k, lw = 44 * k, lh = 31 * k, G = 4 * k;
    float cyCap = cy - 44 * k, ly = cyCap + ch + G;
    Lbl   lb[3];
    if (!hidden && m.keymapValid) {
        int l = std::min(layer, m.layerCount - 1);
        // 透過なら下のレイヤーへ
        for (int d = 0; d < 2; d++) {
            int ll = l;
            while (ll > 0 && m.enc[ll][d] == 0x0001) ll--;
            lb[d] = labelOfCode(m, m.enc[ll][d]);
        }
        int ll = l;
        while (ll > 0 && m.keymap[ll][4][2] == 0x0001) ll--;
        lb[2] = labelOfCode(m, m.keymap[ll][4][2]);
    }
    for (int i = 0; i < 3; i++)
        if (gone[i]) lb[i] = Lbl();
    // 吹き出しを出す所 (見出しと札をまとめて)
    g_parts.push_back({RectF(cx - off - lw / 2, cyCap, lw, ch + G + lh), -1, -1, 0});
    g_parts.push_back({RectF(cx + off - lw / 2, cyCap, lw, ch + G + lh), -1, -1, 1});
    g_parts.push_back({RectF(cx - lw / 2, ly + lh + 5 * k, lw, ch + G + lh), 4, 2, -1});
    float mx = 24 * k;
    for (auto &x : lb)
        if (!x.main.empty()) mx = std::min(mx, tx::labelMax(x, lw, lh));
    if (hidden) {
        // 全部隠す: 「左回転」「右回転」「押込」の見出しを、光る枠の中に入れる
        for (int i = 0; i < 2; i++) {
            float x0 = i == 0 ? cx - off : cx + off;
            bool  on = fade > 0 && ((i == 1) == (g_anim.side > 0));
            RectF bx(x0 - lw / 2, ly - ch * 0.4f, lw, lh * 0.8f);
            if (on) fillRound(g, bx, 8, withA(C_ACC2, fade));
            else strokeRound(g, bx, 8, C_EDGE, 1.5f);
            tx::draw(g, i == 0 ? L"左回転" : L"右回転", x0, bx.Y + bx.Height / 2, 0.24f * L.U, on && fade >= 1 ? C_ON : (on ? C_TEXT : C_CAP), true, 1);
        }
        RectF bp(cx - lw / 2, ly + lh + 5 * k, lw, lh * 0.8f);
        if (push) fillRound(g, bp, 8, C_ACC);
        else strokeRound(g, bp, 8, C_EDGE, 1.5f);
        tx::draw(g, L"押込", cx, bp.Y + bp.Height / 2, 0.24f * L.U, push ? C_ON : C_CAP, true, 1);
        return;
    }
    for (int i = 0; i < 2; i++) {
        float x0 = i == 0 ? cx - off : cx + off;
        bool  on = fade > 0 && ((i == 1) == (g_anim.side > 0));
        tx::draw(g, i == 0 ? L"左回転" : L"右回転", x0, cyCap + ch / 2, cap, on ? withA(C_ACC2, fade) : C_CAP, true, 1);
        Color col = C_TEXT;
        if (on) {
            fillRound(g, RectF(x0 - lw / 2 - 2, ly - 2, lw + 4, lh + 4), 8, withA(C_ACC2, fade));
            col = fade >= 1 ? C_ON : C_TEXT;
        }
        tx::label(g, lb[i], x0 - lw / 2, ly, lw, lh, mx, withA(col, faint[i] ? 0.45f : 1.0f));
        if (faint[i]) hidMark(g, x0 + lw / 2, ly - 2, 9 * k);
    }
    float pyCap = ly + lh + 5 * k;
    tx::draw(g, L"押込", cx, pyCap + ch / 2, cap, push ? C_PUSH : C_CAP, true, 1);
    float pt = pyCap + ch + G;
    if (push) fillRound(g, RectF(cx - lw / 2 - 2, pt - 2, lw + 4, lh + 4), 8, C_ACC);
    tx::label(g, lb[2], cx - lw / 2, pt, lw, lh, mx, withA(push ? C_ON : C_TEXT, faint[2] ? 0.45f : 1.0f));
    if (faint[2]) hidMark(g, cx + lw / 2, pt - 2, 9 * k);
}

// 情報欄 (仕様書「本体の画面の構成」「情報欄を隠す」、デザイン案 info)
struct InfoItem { wstring head; std::function<void(Graphics &, float x, float cy, float w)> body; int rows = 1; }; // rows: 使う行数 (キャリブは 2 行)

static void paintInfo(Graphics &g, const Lay &L, int cw, const Model &m, bool live, Pointing pointing, int view) {
    const geo::Arr &a = *L.a;
    float u = L.U, s = a.infoScale, ui = u * s;
    float fs = INF_FS * ui, lh = INF_LH * ui;
    bool  shortForm = a.infoCols == 2;
    float y0 = L.Y(a.infoY);
    // 区切りの線
    {
        Pen p(C_EDGE, 1);
        if (!a.caseN) g.DrawLine(&p, L.X(0), L.Y(a.infoY - 0.2f), L.X(a.lw), L.Y(a.infoY - 0.2f)); // 実際の配置は情報欄が別の板なので線を引かない
    }
    const State &st = m.st;
    const Config &c = m.cfg;
    float chipK = 1; // 札が欄に入りきらないときの縮め方
    auto chip = [&](float x, float cy, const wstring &t, int state) -> float { // state: 0 消灯 / 2 点灯
        float h = lh - 6, w = std::max(0.3f * ui, tx::em(t, true) * fs * 0.9f + 0.22f * ui) * chipK;
        RectF r(x, cy - h / 2, w, h);
        fillRound(g, r, 6, state == 2 ? C_ACC : C_KEY);
        strokeRound(g, r, 6, state == 2 ? C_ACC : C_EDGE, 2);
        tx::draw(g, t, x + w / 2, cy, fs * 0.9f * chipK, state == 2 ? C_ON : C_DIM, true, 1);
        return w + 5;
    };
    float colRight = 0; // 今描いている列の右端。文字はここを越えないよう縮める
    auto  text = [&](float x, float cy, const wstring &t, Color col, float k = 1.0f) -> float {
        float w = tx::em(t, true) * fs * k * 1.08f, room = colRight - x - 4; // 測った幅より少し広く見て、はみ出さないように
        if (w > room && room > 0) k *= std::max(0.45f, room / w);
        tx::draw(g, t, x, cy, fs * k, col, true, 0);
        return tx::em(t, true) * fs * k;
    };
    // after: バーの右に書く数値。列が狭いときは、数値が縮まないようにバーを短くする (縦の並び)
    auto bar = [&](float x, float cy, float pct, bool on, Color col, const wstring &after = L"") -> float {
        float w = (shortForm ? 1.15f : 1.5f) * ui, h = 0.13f * ui;
        if (!after.empty()) w = std::clamp(colRight - x - 4 - 8 - tx::em(after, true) * fs * 0.85f * 1.08f, 0.45f * ui, w);
        RectF r(x, cy - h / 2, w, h);
        fillRound(g, r, 3, C_KEY);
        strokeRound(g, r, 3, C_EDGE, 1);
        if (pct > 0) fillRound(g, RectF(x, cy - h / 2, w * std::clamp(pct, 0.0f, 1.0f), h), 3, on ? col : C_DIM);
        return w + 8;
    };
    std::vector<InfoItem> items;
    // 0 レイヤー: 番号の札と、その右に今のレイヤー「1：レイヤー1」
    items.push_back({L"レイヤー", [&, view](Graphics &, float x, float cy, float) {
                         int cur = live ? highest(st) : -1;
                         int n = m.keymapValid ? std::min(m.layerCount, 4) : 4;
                         int def = live ? highestLayer(0, st.defaultLayerState) : 0;
                         for (int l = 0; l < n; l++) {
                             float w = chip(x, cy, std::to_wstring(l), l == cur ? 2 : 0);
                             if (live && l == def && def != 0) tx::draw(g, L"既定", x + w / 2 - 2.5f, cy + lh * 0.48f, fs * 0.45f, C_CAP, true, 1);
                             x += w;
                         }
                         (void)view;
                     }});
    // 1 修飾キー (左右は分けない)
    items.push_back({L"修飾キー", [&](Graphics &, float x, float cy, float avail) {
                         uint8_t md = live ? st.mods : 0;
                         const wchar_t *N[4] = {L"Ctrl", L"Shift", L"Alt", L"GUI"};
                         float need = 0;
                         for (auto t : N) need += std::max(0.3f * ui, tx::em(t, true) * fs * 0.9f + 0.22f * ui) + 5;
                         chipK = std::clamp((avail - 4) / need, 0.6f, 1.0f);
                         for (int i = 0; i < 4; i++) x += chip(x, cy, N[i], (md & (0x11 << i)) ? 2 : 0);
                         chipK = 1;
                     }});
    items.push_back({L"", nullptr}); // 2 (タップダンスは一番下の専用の行)
    if (pointing == Pointing::Trackball) {
        items.push_back({L"CPI", [&](Graphics &, float x, float cy, float) {
                             if (!c.valid) { text(x, cy, L"—", C_DIM); return; }
                             float mx = std::max(1, (int)m.info.cpiMax);
                             x += bar(x, cy, c.cpi / mx, true, C_ACC2);
                             text(x, cy, std::to_wstring(c.cpi * 100) + L" / " + std::to_wstring(m.info.cpiMax * 100), C_TEXT, 0.85f);
                         }});
        items.push_back({L"スクロール", [&](Graphics &, float x, float cy, float) {
                             if (!c.valid) { text(x, cy, L"—", C_DIM); return; }
                             bool on = live && st.tbScroll;
                             static const wchar_t *const SNAP[3] = {L"縦", L"横", L"なし"};
                             x += text(x, cy, on ? L"ON" : L"OFF", on ? C_ACC2 : C_TEXT) + 10;
                             text(x, cy, L"速さ 1/" + std::to_wstring(1 << std::max(0, c.scrollDiv - 1)) + L"　スナップ " + SNAP[std::min<int>(c.scrollSnap, 2)], on ? C_ACC2 : C_TEXT, 0.85f);
                         }});
        items.push_back({L"自動マウス", [&](Graphics &, float x, float cy, float) {
                             if (!c.valid) { text(x, cy, L"—", C_DIM); return; }
                             text(x, cy, c.amlEnabled ? L"ON　レイヤー " + std::to_wstring(c.amlLayer) + L"　" + std::to_wstring(c.amlTimeout) + L" ms" : L"OFF", c.amlEnabled ? C_TEXT : C_DIM);
                         }});
        items.push_back({L"設定の保存", [&](Graphics &, float x, float cy, float) {
                             if (!c.valid) { text(x, cy, L"—", C_DIM); return; }
                             text(x, cy, c.tbSaved ? L"保存済み" : L"未保存", c.tbSaved ? C_TEXT : C_WARN);
                         }});
    } else {
        items.push_back({L"スティック", [&](Graphics &, float x, float cy, float) {
                             if (!c.valid) { text(x, cy, L"—", C_DIM); return; }
                             static const wchar_t *const LONGN[3] = {L"デジタル（4 方向キー）", L"マウス", L"アナログ"};
                             int md = std::min<int>(c.joyMode, 2);
                             text(x, cy, LONGN[md], md ? C_ACC2 : C_TEXT); // どの並びも「デジタル（4 方向キー）」
                         }});
        items.push_back({L"マウス速度", [&](Graphics &, float x, float cy, float) {
                             if (!c.valid) { text(x, cy, L"—", C_DIM); return; }
                             bool on = c.joyMode == 1;
                             float mx = std::max(1, (int)m.info.speedMax);
                             wstring v = std::to_wstring(c.joySpeed) + L" / " + std::to_wstring(m.info.speedMax);
                             x += bar(x, cy, c.joySpeed / mx, on, C_ACC2, v);
                             text(x, cy, v, on ? C_TEXT : C_DIM, 0.85f);
                         }});
        items.push_back({L"デッドゾーン", [&](Graphics &, float x, float cy, float) {
                             if (!c.valid) { text(x, cy, L"—", C_DIM); return; }
                             int dz[3] = {c.dzDigital, c.dzMouse, c.dzAnalog};
                             int md = std::min<int>(c.joyMode, 2);
                             x += bar(x, cy, dz[md] / 100.0f, true, C_ACC, std::to_wstring(dz[md]) + L"%");
                             text(x, cy, std::to_wstring(dz[md]) + L"%", C_TEXT, 0.85f); // 今のモードの値だけ (ほかのモードの値は出さない)
                         }});
        items.push_back({L"キャリブ", [&](Graphics &, float x, float cy, float) {
                             if (!c.valid) { text(x, cy + INF_LH * ui / 2, L"—", C_DIM); return; } // 2 行の真ん中 (見出しとそろえる)
                             // 2 行: 1 行目に状態、2 行目にくわしく (どの並びも同じ文言)
                             static const wchar_t *const CAL1[7] = {L"", L"計測中", L"計測中", L"保存しました", L"保存しました", L"失敗", L"既定値に戻しました"};
                             static const wchar_t *const CAL2[7] = {L"", L"触らずに待つ", L"端に当てて回す", L"中心と可動域", L"中心のみ", L"保存していません", L""};
                             float lh2 = INF_LH * ui;
                             if (live && st.joyCal >= 1 && st.joyCal <= 6) {
                                 Color cc = st.joyCal == 5 ? C_WARN : C_ACC2;
                                 text(x, cy, CAL1[st.joyCal], cc);
                                 if (*CAL2[st.joyCal]) text(x, cy + lh2, CAL2[st.joyCal], cc);
                             } else {
                                 text(x, cy, c.calSaved ? L"保存済み" : L"未保存", c.calSaved ? C_TEXT : C_DIM);
                                 text(x, cy + lh2, c.calSaved ? (c.calSpanSaved ? L"中心と可動域" : L"中心のみ") : L"既定値", c.calSaved ? C_TEXT : C_DIM); // 1 行目と同じ色・大きさ
                             }
                         }});
        items.back().rows = 2;
    }
    // 斜め入力 (スティックの版だけ): オフ (白) / オン 角度 (青) / オン 軸別 (青、斜めしきい値のバーと %)。
    // マウス・アナログのときは行を薄く出す。版 1 のファームは「—」
    items.push_back({L"斜め入力", [&](Graphics &, float x, float cy, float) {
                         if (!c.valid || c.version < 2) { text(x, cy, L"—", C_DIM); return; }
                         static const wchar_t *const DG[3] = {L"オフ", L"オン 角度", L"オン 軸別"};
                         int  dg = std::min<int>(c.diag, 2);
                         bool on = c.joyMode == 0; // デジタル (4 方向キー) のときだけ効く
                         x += text(x, cy, DG[dg], on ? (dg ? C_ACC2 : C_TEXT) : C_DIM) + 10;
                         if (dg == 2) {
                             float lo = m.info.diagThMin, hi = std::max(lo + 1.0f, (float)m.info.diagThMax);
                             x += bar(x, cy, (c.diagTh - lo) / (hi - lo), on, C_ACC, std::to_wstring(c.diagTh) + L"%");
                             text(x, cy, std::to_wstring(c.diagTh) + L"%", on ? C_TEXT : C_DIM, 0.85f);
                         }
                     }});
    // 並べ方: どの並びも 2 列。区切りは横は真ん中、縦・実際は左 56：右 44
    std::vector<std::vector<int>> all = pointing == Pointing::Trackball ? std::vector<std::vector<int>>{{3, 4, 5}, {6}}     // トラックボール: CPI → スクロール → 自動マウス ／ 設定の保存
                                                                        : std::vector<std::vector<int>>{{3, 5, 7}, {6, 4}};  // スティック: スティック → デッドゾーン → 斜め入力 ／ キャリブ → マウス速度
    static const int ITEM_BIT[8] = {INF_LAYER, INF_MODS, -1, INF_STICK, INF_SPEED, INF_DZ, INF_CAL, INF_DIAG};
    std::vector<std::vector<int>> groups;
    for (auto &gr : all) {
        std::vector<int> v;
        for (int i : gr)
            if (ITEM_BIT[i] >= 0 && (M().infoMask & (1u << ITEM_BIT[i]))) v.push_back(i);
        if (!v.empty()) groups.push_back(v);
    }
    std::vector<float> fr0 = shortForm ? std::vector<float>{0.56f, 0.44f} : std::vector<float>{0.5f, 0.5f}; // 縦・実際は左 56：右 44 (「デジタル（4 方向キー）」と右の「マウス速度」が入るように)。横は真ん中
    float totalW = a.lw * u, gapw = (shortForm ? 0.2f : 0.3f) * ui;
    std::vector<float> frac;
    {   // 残った列で幅を分け直す
        float sum = 0;
        for (size_t gi = 0, k = 0; gi < all.size(); gi++) {
            bool has = false;
            for (int i : all[gi]) if (ITEM_BIT[i] >= 0 && (M().infoMask & (1u << ITEM_BIT[i]))) has = true;
            if (has) { frac.push_back(fr0[gi]); sum += fr0[gi]; k++; }
        }
        for (auto &f : frac) f /= sum;
    }
    float x = L.X(0), labW = (shortForm ? 1.3f : 1.5f) * ui;
    // 文字が欄の幅を越えないよう、描く範囲を列ごとに切る
    auto rowsOf = [&](const std::vector<int> &gr) { size_t n = 0; for (int i : gr) n += items[i].rows; return n; }; // 列の行数 (キャリブは 2 行)
    for (size_t gi = 0; gi < groups.size(); gi++) {
        float colW = totalW * frac[gi] - (groups.size() > 1 ? gapw / 2 : 0);
        if (gi) {
            Pen p(C_EDGE, 1);
            size_t nr = std::max(rowsOf(groups[0]), rowsOf(groups[gi]));
            g.DrawLine(&p, x + gapw / 2, y0, x + gapw / 2, y0 + nr * lh); // 真ん中の区切り
            x += gapw;
        }
        Region old;
        g.GetClip(&old);
        g.SetClip(RectF(x, y0 - 2, colW, rowsOf(groups[gi]) * lh + 4));
        colRight = x + colW;
        size_t row = 0;
        for (size_t ri = 0; ri < groups[gi].size(); ri++) {
            InfoItem &it = items[groups[gi][ri]];
            float     cy = y0 + (row + 0.5f) * lh;
            row += it.rows;
            tx::draw(g, it.head, x, cy + (it.rows - 1) * lh / 2, INF_HEAD * ui, C_DIM, false, 0); // 2 行の項目は見出しを 2 行の真ん中に
            // 見出しの幅は最小値。長い見出しはその分だけ中身を右へずらす
            float lw2 = std::max(labW, tx::em(it.head, false) * INF_HEAD * ui + 0.12f * ui);
            if (it.body) it.body(g, x + lw2, cy, colW - lw2);
        }
        g.SetClip(&old);
        x += colW;
    }
    (void)cw;
}

// タップダンスの行 (一番下の専用の行。横は 1 行、縦・実際の配置は 2 段)
// rowsAbove = 情報欄でこの行より上にある行の数。hide = 全部隠す (札の見出しだけを光らせる)
static void paintTdRow(Graphics &g, const Lay &L, const Model &m, bool live, int rowsAbove, bool hide) {
    const geo::Arr &a = *L.a;
    if (m.info.valid && !m.info.tapDance) return; // タップダンスのないファームでは行ごと出さない
    float ui = L.U * a.infoScale, fs = INF_FS * ui, lh = INF_LH * ui;
    bool  two = true; // 横・縦・実際とも: 2 段分の高さを札に使い、札の中で見出しを上、割り当てを下に書く。見出し「タップダンス」も 2 行
    float y = L.Y(a.infoY) + rowsAbove * lh;
    float x = L.X(0), W = a.lw * L.U, labW;
    if (two) { // 見出し「タップダンス」は 2 行に折る
        tx::draw(g, L"タップ", x, y + lh * 0.72f, INF_HEAD * ui, C_DIM, false, 0);
        tx::draw(g, L"ダンス", x, y + lh * 1.28f, INF_HEAD * ui, C_DIM, false, 0);
        labW = tx::em(L"タップ", false) * INF_HEAD * ui + 0.15f * ui;
    } else {
        tx::draw(g, L"タップダンス", x, y + lh / 2, INF_HEAD * ui, C_DIM, false, 0);
        labW = std::max(1.5f * ui, tx::em(L"タップダンス", false) * INF_HEAD * ui + 0.15f * ui);
    }
    // 回数と状態は出さない。光っている札が今の候補。何もないときは枠と見出しだけ (割り当ての所は空欄)
    TdNow t = tdNow(m, live);
    float cx0 = x + labW, avail = W - labW - 6 * 3, cwid = avail / 4;
    for (int i = 0; i < 4; i++) {
        RectF r = two ? RectF(cx0 + i * (cwid + 6), y + lh * 0.1f, cwid, lh * 1.8f) : RectF(cx0 + i * (cwid + 6), y + lh * 0.09f, cwid, lh * 0.82f);
        bool  on = t.active && i == t.act;
        fillRound(g, r, 6, on ? C_ACC : C_KEY);
        strokeRound(g, r, 6, on ? C_ACC : C_EDGE, 2);
        wstring head = TD_NAMES[i];
        if (on && t.count >= 3 && i == 0) head += L" ×" + std::to_wstring(t.count); // 3 回以上は「1 回」の札に回数を添える
        if (hide || !t.active) { // 全部隠すのときと何もないときは見出しだけ
            float hs = hide && t.active ? fs * 0.75f : fs * 0.62f;
            if (two && !(hide && t.active)) tx::draw(g, head, r.X + r.Width / 2, r.Y + lh * 0.42f, hs, on ? C_ON : C_DIM, true, 1);
            else if (two) tx::draw(g, head, r.X + r.Width / 2, r.Y + r.Height / 2, hs, on ? C_ON : C_DIM, true, 1);
            else tx::draw(g, head, hide && t.active ? r.X + r.Width / 2 : r.X + 0.11f * ui, r.Y + r.Height / 2, hs, on ? C_ON : C_DIM, true, hide && t.active ? 1 : 0);
            continue;
        }
        wstring k = t.idx < m.tdCount ? aliasText(tdAct(t, i)) : L"?";
        float   aw = two ? 0 : tx::em(head, true) * fs * 0.62f;
        float   inner = two ? r.Width - 0.2f * ui : r.Width - 0.22f * ui - aw - 4;
        float   kmax = two ? fs * 1.05f : fs * 0.9f;
        float   ks = std::min(kmax, std::max(fs * 0.5f, inner / std::max(tx::em(k, true) * 1.08f, 0.1f)));
        if (tx::em(k, true) * 1.08f * ks > inner) { // 長い修飾キーは頭文字にまとめ、それでも入らなければ末尾を「…」に
            size_t p = k.rfind(L'+');
            if (p != wstring::npos) {
                wstring ab;
                size_t  s0 = 0, q;
                while ((q = k.find(L'+', s0)) != wstring::npos && q <= p) {
                    wstring one = k.substr(s0, q - s0);
                    if (one == L"右Ctrl" || one == L"右Shift" || one == L"右Alt" || one == L"右GUI") { // 右側の修飾キーは「右CSAG」(「右」は初めの 1 回だけ)
                        if (ab.empty()) ab = L"右";
                        s0++;
                    }
                    ab += k[s0];
                    s0 = q + 1;
                }
                k = ab + L"+" + k.substr(p + 1);
            }
            if (tx::em(k, true) * 1.08f * ks > inner) {
                while (k.size() > 1 && tx::em(k + L"…", true) * 1.08f * ks > inner) {
                    bool low = k.back() >= 0xDC00 && k.back() <= 0xDFFF; // 2 つで 1 文字のものは一緒に消す
                    k.pop_back();
                    if (low && k.size() > 1) k.pop_back();
                }
                k += L"…";
            }
        }
        Region old;
        g.GetClip(&old);
        g.SetClip(r);
        if (two) {
            float hs = std::min(fs * 0.62f, (r.Width - 0.2f * ui) / std::max(tx::em(head, true) * 1.08f, 0.1f));
            tx::draw(g, head, r.X + r.Width / 2, r.Y + lh * 0.42f, hs, on ? C_ON : C_DIM, true, 1);
            tx::draw(g, k, r.X + r.Width / 2, r.Y + lh * 1.2f, ks, on ? C_ON : C_TEXT, true, 1);
        } else {
            tx::draw(g, head, r.X + 0.11f * ui, r.Y + r.Height / 2, fs * 0.62f, on ? C_ON : C_DIM, true, 0);
            tx::draw(g, k, r.X + 0.11f * ui + aw + 4, r.Y + r.Height / 2, ks, on ? C_ON : C_DIM, true, 0);
        }
        g.SetClip(&old);
    }
}

// 配信モードの情報欄: レイヤーと修飾キーを 1 行に (仕様書「モードの表」情報欄)
static void paintInfoStream(Graphics &g, const Lay &L, const Model &m, bool live) {
    const geo::Arr &a = *L.a;
    float ui = L.U * a.infoScale, fs = INF_FS * ui, lh = INF_LH * ui;
    { // 1 行に入りきらないときは、入る大きさまで縮める
        int   n0 = m.keymapValid ? std::min(m.layerCount, 4) : 4;
        auto  chipW = [&](const wchar_t *t) { return std::max(0.3f, tx::em(t, true) * INF_FS * 0.9f + 0.22f) + 5 / ui; };
        float need = std::max(1.08f, tx::em(L"レイヤー", false) * INF_HEAD + 0.12f) + n0 * chipW(L"0") + 0.35f + tx::em(L"修飾キー", false) * INF_HEAD + 0.15f +
                     chipW(L"Ctrl") + chipW(L"Shift") + chipW(L"Alt") + chipW(L"GUI");
        float k = std::min(1.0f, a.lw * L.U / (need * ui));
        ui *= k;
        fs = INF_FS * ui;
        lh = INF_LH * ui / std::max(k, 0.01f); // 行の高さは変えない
    }
    {
        Pen p(C_EDGE, 1);
        if (!a.caseN) g.DrawLine(&p, L.X(0), L.Y(a.infoY - 0.2f), L.X(a.lw), L.Y(a.infoY - 0.2f)); // 実際の配置は情報欄が別の板なので線を引かない
    }
    float cy = L.Y(a.infoY) + lh / 2, x = L.X(0);
    auto chip = [&](float x, const wstring &t, bool on) -> float {
        float h = lh - 6, w = std::max(0.3f * ui, tx::em(t, true) * fs * 0.9f + 0.22f * ui);
        RectF r(x, cy - h / 2, w, h);
        fillRound(g, r, 6, on ? C_ACC : C_KEY);
        strokeRound(g, r, 6, on ? C_ACC : C_EDGE, 2);
        tx::draw(g, t, x + w / 2, cy, fs * 0.9f, on ? C_ON : C_DIM, true, 1);
        return w + 5;
    };
    const State &st = m.st;
    int cur = live ? highest(st) : -1;
    tx::draw(g, L"レイヤー", x, cy, INF_HEAD * ui, C_DIM, false, 0);
    x += std::max(1.08f * ui, tx::em(L"レイヤー", false) * INF_HEAD * ui + 0.12f * ui);
    int n = m.keymapValid ? std::min(m.layerCount, 4) : 4;
    for (int l = 0; l < n; l++) x += chip(x, std::to_wstring(l), l == cur);
    x += 0.35f * ui;
    tx::draw(g, L"修飾キー", x, cy, INF_HEAD * ui, C_DIM, false, 0);
    x += tx::em(L"修飾キー", false) * INF_HEAD * ui + 0.15f * ui;
    uint8_t md = live ? st.mods : 0;
    const wchar_t *N[4] = {L"Ctrl", L"Shift", L"Alt", L"GUI"};
    for (int i = 0; i < 4; i++) x += chip(x, N[i], (md & (0x11 << i)) != 0);
}

// 入力の履歴の列 (本体の右に縦 1 列。新しいものが上、古いものほど文字を薄く)
static void paintHistory(Graphics &g, const Lay &L, DWORD now) {
    const ModeSet &ms = M();
    float u = L.U;
    float x = L.X(L.a->lw + L.a->pad) + 0.05f * u, w = (HISTW - 0.35f) * u;
    float h = 0.62f * u, gap = 0.1f * u;
    float top = L.Y(0), bottom = L.Y(L.lh);
    // 消える時間を過ぎたものを外す
    while (!g_hist.empty() && now - g_hist.back().t > (DWORD)ms.histSec * 1000) g_hist.pop_back();
    int shown = 0;
    for (size_t i = 0; i < g_hist.size() && shown < ms.histCount; i++) {
        float y = top + shown * (h + gap);
        if (y + h > bottom) break; // 本体の高さに入りきらない分は出さない
        const Hist &e = g_hist[i];
        float fadeA = 1.0f - 0.6f * shown / std::max(1, ms.histCount - 1); // 古いものほど文字を薄く (札は透かさない)。いちばん古いものも 4 割は残す (出す数を多くしても空の札にならないように)
        DWORD age = now - e.t, life = (DWORD)ms.histSec * 1000;
        if (age > life - 400) fadeA *= std::max(0.0f, (float)(life - age) / 400);
        bool  newest = shown == 0;
        RectF r(x, y, w, h);
        fillRound(g, r, 0.1f * u, C_KEY);
        strokeRound(g, r, 0.1f * u, newest ? C_ACC : C_EDGE, 0.03f * u);
        Color tc(BYTE(255 * std::clamp(fadeA, 0.0f, 1.0f)), C_TEXT.GetR(), C_TEXT.GetG(), C_TEXT.GetB());
        wstring t = e.text + (e.n > 1 ? L" ×" + std::to_wstring(e.n) : L"");
        float   room = w - 0.2f * u;
        if (e.sub.empty()) {
            float fs = std::min(0.26f * u, room / std::max(tx::em(t, true), 0.1f));
            tx::draw(g, t, x + w / 2, y + h / 2, fs, tc, true, 1);
        } else {
            float fs = std::min(0.24f * u, room / std::max(tx::em(t, true), 0.1f));
            float ss = std::min(0.15f * u, room / std::max(tx::em(e.sub, true), 0.1f));
            tx::draw(g, t, x + w / 2, y + h * 0.4f, fs, tc, true, 1);
            tx::draw(g, e.sub, x + w / 2, y + h * 0.78f, ss, withA(tc, 0.7f), true, 1);
        }
        shown++;
    }
}

// 全部隠すのときに履歴へ出すキーの位置
// 位置の名前 (仕様書「吹き出し」: 「1 段目・左から 3 番目」「親指 Del」「スティック ↑」「ダイヤル 右回転」)
// 段と番目は「横」の並びの見た目で数える (並びを変えても同じ名前になるように)
static wstring posText(int r, int c) {
    if (r == 4 && c == 0) return L"親指 Del";
    if (r == 4 && c == 1) return L"親指 F";
    if (r == 4 && c == 2) return L"ダイヤル 押込";
    if (r == 4 && c == 3) return L"スティック 押込";
    static const wchar_t *DIRS[4] = {L"スティック ↑", L"スティック →", L"スティック ↓", L"スティック ←"};
    const geo::Arr &a = geo::ARR[0];
    for (int i = 0; i < 4; i++)
        if (a.cross[i].r == r && a.cross[i].c == c) return DIRS[i];
    std::vector<float> ys;
    float myY = -1, myX = 0;
    for (const geo::K &k : a.keys) {
        if (k.r >= 4) continue;
        if (std::find_if(ys.begin(), ys.end(), [&](float y) { return fabsf(y - k.y) < 0.3f; }) == ys.end()) ys.push_back(k.y);
        if (k.r == r && k.c == c) { myY = k.y; myX = k.x; }
    }
    if (myY < 0) return std::to_wstring(r + 1) + L" 段目・" + std::to_wstring(c + 1) + L" 番目";
    std::sort(ys.begin(), ys.end());
    int row = 1, col = 1;
    for (float y : ys)
        if (y < myY - 0.3f) row++;
    for (const geo::K &k : a.keys)
        if (k.r < 4 && fabsf(k.y - myY) < 0.3f && k.x < myX - 0.01f) col++;
    return std::to_wstring(row) + L" 段目・左から " + std::to_wstring(col) + L" 番目";
}
static wstring encPosText(int side) { return side ? L"ダイヤル 右回転" : L"ダイヤル 左回転"; }


// 履歴に積む (配信モードで履歴がオンのとき)
static void collectHistory(const Model &m, bool live, DWORD now, int layer, bool hide, int newDir) {
    const State &st = m.st;
    if (!live) {
        memset(g_anim.prevDown, 0, sizeof(g_anim.prevDown));
        return;
    }
    auto codeAt = [&](int r, int c) -> uint16_t {
        if (!m.keymapValid) return 0;
        int l = std::min(layer, m.layerCount - 1);
        while (l > 0 && m.keymap[l][r][c] == 0x0001) l--;
        return m.keymap[l][r][c];
    };
    bool rec = histOn(1); // 配信モードの履歴を出すとき: 通常モードで表示中も積む (OBS ブラウザソースには配信モードの絵を出すため)
    for (int r = 0; r < ROWS; r++) {
        uint8_t down = st.matrix[r] | m.latch[r];
        uint8_t fresh = down & ~g_anim.prevDown[r];
        g_anim.prevDown[r] = st.matrix[r];
        for (int c = 0; c < COLS && rec; c++) {
            if (!(fresh & (1 << c))) continue;
            // 十字の 4 方向はデジタルのときだけキーとして積む
            bool isDir = (r == 1 && c == 7) || (r == 2 && c == 6) || (r == 3 && c == 4) || (r == 2 && c == 5);
            if (isDir && st.pointing == Pointing::Joystick) continue; // スティックの向きは下で joyDir から積む (マトリクスには来ないことがある)
            uint16_t kc = codeAt(r, c);
            if (kc >= 0x5700 && kc <= 0x57FF && !hide && !isHid(layer, hidBit(r, c))) continue; // タップダンスは確定したときに積む
            if (hide || isHid(layer, hidBit(r, c))) pushPos(posText(r, c), now);
            else pushHist(aliasText(m, kc), L"", now);
        }
    }
    if (!rec) return;
    // デジタルのスティック: 新しく倒した向きを、その向きのキーとして 1 回ずつ積む
    if (st.pointing == Pointing::Joystick && st.joyMode == 0)
        for (int d = 1; d <= 4; d++) {
            if (!(newDir & (1 << d))) continue;
            const geo::Arr &a0 = geo::ARR[0];
            int r = a0.cross[d - 1].r, c = a0.cross[d - 1].c; // 1 ↑ 2 → 3 ↓ 4 ←
            if (hide || isHid(layer, hidBit(r, c))) pushPos(posText(r, c), now);
            else pushHist(aliasText(m, codeAt(r, c)), L"", now);
        }
    // タップダンス: 終わったとき (ファームが状態を消したとき) に、最後の候補で 1 件
    bool act = st.tdIndex != 0;
    if (!act && g_anim.prevTdActive && g_tdLast.active) {
        const TdNow &t = g_tdLast;
        if (hide) pushHist(L"タップダンス", TD_NAMES[t.act], now);
        else pushHist(t.idx < m.tdCount ? aliasText(tdAct(t, t.act)) : L"TD " + std::to_wstring(t.idx), TD_NAMES[t.act], now);
    }
    g_anim.prevTdActive = act;
    // マウス・アナログのスティック: 倒してから戻すまでを 1 件
    if (st.pointing == Pointing::Joystick && st.joyMode != 0 && m.cfg.valid) {
        double nx = joyNorm(st.joyRawX, m.cfg.centerX, m.cfg.spanXn, m.cfg.spanXp);
        double ny = joyNorm(st.joyRawY, m.cfg.centerY, m.cfg.spanYn, m.cfg.spanYp);
        int    dz = st.joyMode == 1 ? m.cfg.dzMouse : m.cfg.dzAnalog;
        bool   out = sqrt(nx * nx + ny * ny) > dz / 100.0;
        if (out && !g_anim.stickOut) pushHist(L"スティック", st.joyMode == 1 ? L"マウス" : L"アナログ", now);
        g_anim.stickOut = out;
    }
    // トラックボール: 転がし始めてから 0.5 秒止まるまでを 1 件 (スクロール中は「スクロール」)
    if (st.pointing == Pointing::Trackball) {
        bool moving = now - g_anim.lastRoll < 500;
        if (moving && !g_anim.rolling) pushHist(st.tbScroll ? L"スクロール" : L"トラックボール", L"", now);
        g_anim.rolling = moving;
    }
}

#include "bandsdraw.inc"
#include "listwnd.inc"

static void paintBody(Graphics &g, int cw, int ch) {
    Model m;
    EnterCriticalSection(&g_lock);
    m = g_model;
    memset(g_model.latch, 0, sizeof(g_model.latch));
    g_model.dirLatch = 0;
    LeaveCriticalSection(&g_lock);
    Model cur = m; // 今のキー配置 (過去のキー配置を表示中は m が記録のキー配置になる)
    if (g_band == 3 && g_recShown >= 0 && g_recShown < (int)g_recs.size() && !streamMode()) {
        const Record &r = g_recs[g_recShown];
        m.keymapValid = true;
        m.layerCount = r.layers;
        for (int l = 0; l < r.layers; l++)
            for (int bit = 0; bit < 42; bit++) {
                if (bit == 40) m.enc[l][0] = r.km[l][bit];
                else if (bit == 41) m.enc[l][1] = r.km[l][bit];
                else m.keymap[l][bit / 8][bit % 8] = r.km[l][bit];
            }
    }
    DWORD        now = GetTickCount();
    const State &st = m.st;
    bool         live = (m.link == Link::Ok || m.link == Link::Demo);
    bool         stream = streamMode();
    bool         hide = M().hideAll && !(g_band && !stream); // 帯を開いている間は割り当てを出す
    if (g_band == 1 && !stream) findRecompute(m);

    applyPalette();
    COLORREF bgc = streamMode() ? g_set.c.chroma : g_set.ms[0].col[COL_BG]; // 配信モードのグリーンバック
    if (g_transpNow) {
        g.Clear(Color(0, 0, 0, 0)); // 透過: 背景は描かない
        if (g_backdropNow) { // デスクトップの透過で、マウスを乗せている間: 窓の大きさが分かるように薄い下地を敷く (掴む所が分かるように)
            float r = 10.0f * dpiOf(g_hwnd) / 96;
            fillRound(g, RectF(0, 0, (float)cw, (float)ch), r, Color(80, 0x2A, 0x2D, 0x33));
            strokeRound(g, RectF(0.5f, 0.5f, cw - 1.0f, ch - 1.0f), r, Color(150, 0x8A, 0x90, 0x9A), 1.0f);
        }
    }
    else g.Clear(Color(255, GetRValue(bgc), GetGValue(bgc), GetBValue(bgc)));
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);

    Lay L = layoutFor(cw);
    const geo::Arr &a = *L.a;
    float u = L.U;
    if (stream && g_set.c.offNothing && !live && m.link != Link::Unlocking) return; // 切断中の表示「何も出さない」
    if (stream && !g_transpNow && !a.caseN) { // 配信モードのグリーンバック (横・縦): 板を窓いっぱいにして、外に緑の縁を出さない (入力の履歴の所は緑のまま)
        RectF cl;
        g.GetVisibleClipBounds(&cl);
        float x1 = histOn(1) ? L.X(a.lw + 0.24f) : cl.GetRight();
        SolidBrush b(C_PLATE);
        g.FillRectangle(&b, RectF(cl.X, cl.Y, x1 - cl.X, cl.Height));
    }
    if (stream) { // 配信モード: ヘッダーとタブの所まで本体の板を上に広げる (指していないときは黒い空き。OBS の絵はヘッダーの段がないので、タブの所まで)
        float bx0, bx1, by1;
        bandX(L, bx0, bx1, by1);
        fillRound(g, RectF(bx0, 0, bx1 - bx0, by1), 0.25f * u, C_PLATE); // 板と同じ幅で、板の中まで伸ばしてつなぎ目をなくす
    }

    // ---- 動きの更新
    uint8_t newPress[ROWS] = {}; // 今回新しく押されたキー
    for (int r = 0; r < ROWS; r++) {
        uint8_t down = st.matrix[r] | m.latch[r], edge = down & ~g_anim.prevRaw[r];
        if (live) newPress[r] = edge;
        g_anim.prevRaw[r] = st.matrix[r];
        for (int c = 0; c < COLS; c++) {
            if (!live || !(down & (1 << c))) continue;
            // 光を長くしているとき、光っている間に押し直したら一瞬 (0.05 秒) 消してから光り直す
            if ((edge & (1 << c)) && HOLD_MS > 150 && g_anim.keyLit[r][c] && now - g_anim.keyLit[r][c] < HOLD_MS && !(st.matrix[r] & (1 << c) && g_anim.keyGap[r][c] > now))
                g_anim.keyGap[r][c] = now + 50;
            g_anim.keyLit[r][c] = now;
        }
    }
    int newDir = 0; // 今回新しく倒した十字の向き (デジタル)
    {
        static int prevDirs = 0;
        int dirs = 0;
        for (int d = 1; d <= 4; d++)
            if (live && ((dirMask(st.version, st.joyDir) & (1 << (d - 1))) || (m.dirLatch & (1 << d)))) { g_anim.dirLit[d] = now; dirs |= 1 << d; } // 斜めは 2 方向とも光らせる
        newDir = dirs & ~prevDirs;
        prevDirs = dirs;
    }
    if (!g_anim.init || !live) { g_anim.lastCw = m.encCwTotal; g_anim.lastCcw = m.encCcwTotal; g_anim.init = live; }
    int dCw = m.encCwTotal - g_anim.lastCw, dCcw = m.encCcwTotal - g_anim.lastCcw;
    if (g_set.c.invertDial) std::swap(dCw, dCcw); // 回転方向を反転
    g_anim.lastCw = m.encCwTotal;
    g_anim.lastCcw = m.encCcwTotal;
    int d = dCw - dCcw;
    int curLayer = live ? highest(st) : 0;
    // タブで別のレイヤーを見ている間に GBC24 を操作したら、有効なレイヤーに戻す (マウスの動きとマウスのボタンのキーは数えない)
    if (live && !g_set.follow) {
        bool back = dCw || dCcw;
        for (int r = 0; r < ROWS && !back; r++)
            for (int c = 0; c < COLS && !back; c++)
                if (newPress[r] & (1 << c)) { // 今押されたキー
                    uint16_t kc = 0;
                    if (m.keymapValid) {
                        int l = std::min(curLayer, m.layerCount - 1);
                        kc = m.keymap[l][r][c];
                        while (kc == 0x0001 && l > 0) kc = m.keymap[--l][r][c];
                    }
                    if (!(kc >= 0x00D1 && kc <= 0x00D8)) back = true;
                }
        if (newDir) back = true;
        if (back) { g_set.follow = true; PostMessageW(g_hwnd, WM_APP + 21, 0, 0); }
    }
    int view = g_set.follow ? curLayer : std::clamp(g_set.viewLayer, 0, std::max(0, std::min(m.layerCount, 4) - 1)); // 前につないだ版よりレイヤーが少ないときは範囲に入れる
    if (m.keymapValid) view = std::min(view, m.layerCount - 1);
    g_viewShown = view;
    if (dCw || dCcw) {
        int side = d > 0 ? 1 : (d < 0 ? -1 : g_anim.side);
        bool fresh = g_anim.count == 0 || now - g_anim.lastTurn > DIAL_FADE + DIAL_FADE_LEN || side != g_anim.side;
        if (fresh) { g_anim.runStart = g_anim.needle; g_anim.count = 0; }
        g_anim.needle += d * 15.0f;
        g_anim.count += dCw + dCcw;
        g_anim.side = side;
        g_anim.lastTurn = now;
        if (histOn(g_set.mode) && live) { // ダイヤル: 同じ向きに続けて回したら「×4」にまとめる
            wstring sub = side > 0 ? L"右回転" : L"左回転";
            wstring t = sub;
            if (!hide && m.keymapValid && !isHid(view, side > 0 ? 41 : 40)) {
                int l = view;
                while (l > 0 && m.enc[l][side > 0 ? 1 : 0] == 0x0001) l--;
                t = aliasText(m.enc[l][side > 0 ? 1 : 0]);
            }
            for (int i = 0; i < dCw + dCcw; i++) pushHist(t, hide ? L"" : sub, now);
        }
    }
    if (g_anim.count && now - g_anim.lastTurn > DIAL_FADE + DIAL_FADE_LEN) g_anim.count = 0;
    g_anim.shown += (g_anim.needle - g_anim.shown) * 0.45f;
    if (fabsf(g_anim.needle - g_anim.shown) < 0.2f) g_anim.shown = g_anim.needle;
    {
        int dx = m.tbX - g_anim.lastTbX, dy = m.tbY - g_anim.lastTbY;
        g_anim.lastTbX = m.tbX;
        g_anim.lastTbY = m.tbY;
        if (dx || dy) { g_anim.flowX = g_anim.flowX * 0.6f + dx * 0.4f; g_anim.flowY = g_anim.flowY * 0.6f + dy * 0.4f; g_anim.lastRoll = now; }
    }
    collectHistory(m, live, now, view, hide, newDir);

    auto lit = [&](int r, int c) { return live && now - g_anim.keyLit[r][c] < HOLD_MS && !(g_anim.keyGap[r][c] > now); };
    auto unlockKey = [&](int r, int c) {
        if (m.link != Link::Unlocking) return false;
        for (int i = 0; i < m.unlockKeyCount; i++)
            if (m.unlockKeys[i][0] == r && m.unlockKeys[i][1] == c) return (now / 300) % 2 == 0;
        return false;
    };
    TdNow td = tdNow(m, live);

    g_parts.clear();
    paintTabs(g, L, cw, m, live, view);
    paintPlate(g, L);

    // ---- キー (メイン 22 キーと Del・F)
    for (const geo::K &k : a.keys) {
        Lbl  l, under;
        bool hu;
        labelAt(m, view, k.r, k.c, l, under, hu);
        // タップダンスの途中: キーの文字が「今確定しそうな動作」に変わる
        if (!hide && !(stream && isHid(view, hidBit(k.r, k.c))) && td.active && m.keymapValid && m.keymap[view][k.r][k.c] == 0x5700 + td.idx && td.idx < m.tdCount) {
            uint16_t ac = tdAct(td, td.act);
            l.main = aliasOf(ac) ? std::vector<wstring>{aliasText(ac)} : nameLines(ac);
            l.top.clear();
            l.sub = {TD_NAMES[td.act]};
        }
        KeyLook kl;
        kl.lit = lit(k.r, k.c);
        kl.blink = unlockKey(k.r, k.c);
        bool kh = isHid(view, hidBit(k.r, k.c));
        kl.hide = hide || (kh && (stream || !g_set.c.showHiddenNormal));
        kl.faint = !kl.hide && kh;
        kl.heat = bandHeat(hidBit(k.r, k.c));
        kl.cntW = bandCountWAt(hidBit(k.r, k.c));
        if (m.keymapValid) flickLook(m, m.keymap[std::min(view, m.layerCount - 1)][k.r][k.c], l, kl, live && (st.matrix[k.r] & (1 << k.c)), k.r, k.c);
        drawKey(g, L, k.x, k.y, k.w, k.h, l, hu ? &under : nullptr, kl);
        g_parts.push_back({RectF(L.X(k.x), L.Y(k.y), k.w * u, k.h * u), k.r, k.c, -1});
    }

    Pointing pointing = live ? st.pointing : (m.info.valid ? m.info.pointing : Pointing::Joystick);
    if (pointing != Pointing::Trackball) {
        // ---- 十字 (スティックの 4 方向)。デジタル以外は使われないので薄く
        bool digital = !live || st.joyMode == 0;
        for (int i = 0; i < 4; i++) {
            const geo::K &k = a.cross[i];
            Lbl           l, under;
            bool          hu;
            labelAt(m, view, k.r, k.c, l, under, hu);
            KeyLook kl;
            kl.lit = live && digital && now - g_anim.dirLit[i + 1] < HOLD_MS;
            kl.dim = !digital;
            kl.alpha = digital ? 1.0f : 0.35f;
            bool kh = isHid(view, hidBit(k.r, k.c));
            kl.hide = hide || (kh && (stream || !g_set.c.showHiddenNormal));
            kl.faint = !kl.hide && kh;
            kl.heat = bandHeat(hidBit(k.r, k.c));
            kl.cntW = bandCountWAt(hidBit(k.r, k.c));
            drawKey(g, L, k.x, k.y, k.w, k.h, l, hu ? &under : nullptr, kl);
            g_parts.push_back({RectF(L.X(k.x), L.Y(k.y), k.w * u, k.h * u), k.r, k.c, -1});
        }
        // 真ん中の丸とスティックの頭
        float cx = L.X(a.stickX), cy = L.Y(a.stickY), R = 0.46f * u, travel = 0.24f * u, kr = 0.22f * u;
        circle(g, cx, cy, R, C_KEY);
        ring(g, cx, cy, R, C_EDGE, 0.03f * u);
        double nx = 0, ny = 0;
        int    dz = 54;
        if (m.cfg.valid) {
            dz = st.joyMode == 0 ? m.cfg.dzDigital : (st.joyMode == 1 ? m.cfg.dzMouse : m.cfg.dzAnalog);
            if (live) {
                nx = joyNorm(st.joyRawX, m.cfg.centerX, m.cfg.spanXn, m.cfg.spanXp);
                ny = joyNorm(st.joyRawY, m.cfg.centerY, m.cfg.spanYn, m.cfg.spanYp);
                double mag = sqrt(nx * nx + ny * ny);
                if (mag > 1.0) { nx /= mag; ny /= mag; }
            }
        }
        float dr = travel * dz / 100.0f;
        ring(g, cx, cy, dr, Color(187, 255, 255, 255), 1.5f, true);
        float kx = cx + (float)nx * travel, ky = cy - (float)ny * travel;
        bool  moving = !digital && sqrt(nx * nx + ny * ny) > dz / 100.0;
        if (moving) { Pen p(C_ACC2, 4); p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound); g.DrawLine(&p, cx, cy, kx, ky); }
        circle(g, kx, ky, kr, moving ? C_ACC2 : C_KNOB);
        ring(g, kx, ky, kr, moving ? C_ACC2 : C_TEXT, 0.025f * u);
        // 押込の丸 (直径 1.1U。見出し「押込」は丸の上。全部隠すのときは丸の中に「押込」)
        bool  push = lit(4, 3);
        float pd = 1.1f * u, px = L.X(a.pushX), py = L.Y(a.pushY);
        bool  ph = isHid(view, hidBit(4, 3));
        bool  phide = hide || (ph && (stream || !g_set.c.showHiddenNormal));
        g_parts.push_back({RectF(px - pd / 2, py - pd / 2, pd, pd), 4, 3, -1});
        if (g_transpNow) circle(g, px + 0.025f * u, py + 0.045f * u, pd / 2, Color(90, 0, 0, 0));
        if (!phide) tx::draw(g, L"押込", px, py - pd / 2 - 0.18f * u, 0.2f * u, push ? C_PUSH : C_CAP, true, 1);
        circle(g, px, py, pd / 2, push ? C_PUSH : C_KEY);
        ring(g, px, py, pd / 2, push ? C_PUSH : C_EDGE, 0.03f * u);
        if (unlockKey(4, 3)) ring(g, px, py, pd / 2, C_ACC2, 0.07f * u);
        if (phide) tx::draw(g, L"押込", px, py, 0.24f * u, push ? C_ON : C_CAP, true, 1);
        else {
            Lbl  pl, pu;
            bool phu;
            labelAt(m, view, 4, 3, pl, pu, phu);
            float fw = u - 2 * GAP * u - 2 * KPAD * u;
            tx::label(g, phu ? pu : pl, px - fw / 2, py - fw / 2, fw, fw, KMAX * u, withA(push ? C_ON : C_TEXT, ph ? 0.45f : 1.0f));
            if (ph) hidMark(g, px + pd * 0.42f, py - pd * 0.5f, 0.2f * u);
        }
    } else {
        // ---- トラックボール: 十字と押込の場所に大きな丸。転がすと中の点が流れる
        float cx = L.X(a.stickX + 0.05f), cy = L.Y(a.stickY - 0.25f), R = 1.2f * u, sp = 0.3f * u;
        bool  scroll = live && st.tbScroll;
        circle(g, cx, cy, R, C_KEY);
        {
            GraphicsPath clip;
            clip.AddEllipse(cx - R, cy - R, R * 2, R * 2);
            Region old;
            g.GetClip(&old);
            g.SetClip(&clip);
            float k = u * 0.004f;
            float ox = fmodf(-m.tbX * k, sp), oy = fmodf(-m.tbY * k, sp); // 縦も横と同じ向きに (縦が逆だった)
            SolidBrush dot(scroll ? C_ACC2 : C_KNOB);
            for (float yy = -R - sp; yy <= R + sp; yy += sp)
                for (float xx = -R - sp; xx <= R + sp; xx += sp) {
                    float px = xx + ox, py = yy + oy;
                    float d2 = (px * px + py * py) / (R * R);
                    if (d2 >= 1) continue;
                    float dr = 0.055f * u * (0.25f + 0.75f * sqrtf(1 - d2)); // 外縁に向かって小さく
                    g.FillEllipse(&dot, cx + px - dr, cy + py - dr, dr * 2, dr * 2);
                }
            PathGradientBrush pg(&clip);
            Color             cols[1] = {Color(0, 255, 255, 255)};
            INT               cnt = 1;
            pg.SetCenterColor(Color(18, 255, 255, 255));
            pg.SetSurroundColors(cols, &cnt);
            pg.SetCenterPoint(PointF(cx - R * 0.24f, cy - R * 0.36f));
            g.FillEllipse(&pg, cx - R, cy - R, R * 2, R * 2);
            g.SetClip(&old);
        }
        ring(g, cx, cy, R, scroll ? C_ACC2 : C_EDGE, 0.045f * u);
        if (scroll) tx::draw(g, L"スクロール", cx, cy + R + 0.19f * u, 0.2f * u, C_ACC2, true, 1);
        else if (live && now - g_anim.lastRoll < 200 && (fabsf(g_anim.flowX) + fabsf(g_anim.flowY)) > 0.5f) {
            float ang = atan2f(g_anim.flowY, -g_anim.flowX); // カーソルと同じ向き (縦が逆だったので直した)
            Pen   p(C_ACC2, 0.06f * u);
            p.SetEndCap(LineCapArrowAnchor);
            g.DrawLine(&p, cx - cosf(ang) * 0.35f * u, cy - sinf(ang) * 0.35f * u, cx + cosf(ang) * 0.35f * u, cy + sinf(ang) * 0.35f * u);
            circle(g, cx, cy, 0.1f * u, C_ACC2);
        }
        if (live && !st.tbHaveBall) tx::draw(g, L"センサー未検出", cx, cy, 0.24f * u, C_WARN, true, 1);
    }

    paintDial(g, L, m, view, live, now, lit(4, 2), hide);
    paintBandMarks(g, L, cur, view);
    paintBand(g, L, cw, cur);
    if (unlockKey(4, 2)) ring(g, L.X(a.dialX), L.Y(a.dialY), a.dialR * u, C_ACC2, 0.07f * u);

    listCollect(cur, view); // よく押すキー・今と違うキーの一覧は、本体の外の一覧の窓に出す

    // ---- 情報欄。アンロック中は案内と進み具合をその場所に出す (配信モードでも同じ)
    if (m.link == Link::Unlocking) {
        float ui = u * a.infoScale;
        Pen   p(C_EDGE, 1);
        if (!a.caseN) g.DrawLine(&p, L.X(0), L.Y(a.infoY - 0.2f), L.X(a.lw), L.Y(a.infoY - 0.2f)); // 実際の配置は情報欄が別の板なので線を引かない
        float frac = std::clamp((float)(m.unlockMax - m.unlockCounter) / std::max(1, m.unlockMax), 0.0f, 1.0f);
        float y0 = L.Y(a.infoY), W = a.lw * u;
        wstring msg = L"水色の枠のキーを、棒がいっぱいになるまで押し続けてください";
        float   by;
        if (L.Y(L.lh) - y0 >= 1.15f * ui) { // 3 段: 見出し・説明・棒
            tx::draw(g, L"Vial のアンロック中", L.X(0), y0 + 0.2f * ui, 0.26f * ui, C_ACC2, true, 0);
            float ms = std::min(0.21f * ui, W / std::max(tx::em(msg, false), 0.1f));
            tx::draw(g, msg, L.X(0), y0 + 0.55f * ui, ms, C_TEXT, false, 0);
            by = y0 + 0.82f * ui;
        } else { // 高さがない (配信モードの横など): 見出しと説明を 1 行にまとめる
            float hw = tx::em(L"Vial のアンロック中", true), mw = tx::em(L"　" + msg, false);
            float ms = std::min(0.21f * ui, W / std::max(hw + mw, 0.1f));
            tx::draw(g, L"Vial のアンロック中", L.X(0), y0 + 0.2f * ui, ms, C_ACC2, true, 0);
            tx::draw(g, L"　" + msg, L.X(0) + hw * ms, y0 + 0.2f * ui, ms, C_TEXT, false, 0);
            by = y0 + 0.38f * ui;
        }
        // 進み具合の棒 (離すと Vial が初めに戻すので、棒も戻る)
        float bh = 0.22f * ui, pw = tx::em(L"100%", true) * 0.22f * ui + 0.15f * ui;
        RectF bar(L.X(0), by, W - pw, bh);
        fillRound(g, bar, bh / 2, C_KEY);
        strokeRound(g, bar, bh / 2, C_EDGE, 1);
        if (frac > 0) fillRound(g, RectF(bar.X, bar.Y, std::max(bh, bar.Width * frac), bh), bh / 2, C_ACC2);
        tx::draw(g, std::to_wstring((int)(frac * 100 + 0.5f)) + L"%", L.X(0) + W, by + bh / 2, 0.22f * ui, C_ACC2, true, 2);
    } else if (M().infoOn) {
        bool one;
        int  rows = infoRows(g_set.mode, M().arr, one);
        if (one) paintInfoStream(g, L, m, live);
        else if (rows) paintInfo(g, L, cw, m, live, pointing, view);
        else if (tdRowOn(g_set.mode)) { // 出す項目がなくタップダンスの行だけのとき。行もないときは線を引かない (下に何もないのに線だけ残る)
            Pen p(C_EDGE, 1);
            if (!a.caseN) g.DrawLine(&p, L.X(0), L.Y(a.infoY - 0.2f), L.X(a.lw), L.Y(a.infoY - 0.2f)); // 実際の配置は情報欄が別の板なので線を引かない
        }
        if (tdRowOn(g_set.mode)) paintTdRow(g, L, m, live, rows, hide);
    }

    if (histOn(g_set.mode)) paintHistory(g, L, now);

    // ---- 状態の知らせ
    g_linkHit = RectF();
    if (stream) {
        // 配信モード: 本体は「一時停止中」で薄く残す (知らせは Windows の通知で出す)
        if (!live && m.link != Link::Unlocking) {
            // 本体の上だけを暗い色で薄くする (背景の緑を混ぜると、クロマキーで半分抜けてしまうため)
            Region rg;
            rg.MakeEmpty();
            {
                GraphicsPath pp;
                if (a.caseN) {
                    std::vector<PointF> pts;
                    for (int i = 0; i < a.caseN; i++) pts.push_back(PointF(L.X(a.casePts[i][0]), L.Y(a.casePts[i][1])));
                    pp.AddPolygon(pts.data(), (INT)pts.size());
                } else roundRect(pp, RectF(L.X(-0.24f), L.Y(-0.24f), (a.lw + 0.48f) * u, (L.lh + 0.48f) * u), 0.25f * u);
                rg.Union(&pp);
                GraphicsPath dp;
                dp.AddEllipse(L.X(a.dialX - a.dialR), L.Y(a.dialY - a.dialR), 2 * a.dialR * u, 2 * a.dialR * u);
                rg.Union(&dp);
                // 情報欄と履歴の列は背景の上にあるので覆わない (覆うと緑の上に暗い四角が出てしまう)
            }
            SolidBrush veil(Color(150, 0x20, 0x21, 0x24));
            g.FillRegion(&veil, &rg);
            ChromePal pal;
            float fs = 0.26f * u, w = tx::em(L"一時停止中", true) * fs + 0.6f * u;
            RectF r((cw - w) / 2, L.oy + 0.3f * u, w, 0.55f * u);
            fillRound(g, r, 0.12f * u, Color(235, 0x2A, 0x2D, 0x32));
            tx::draw(g, L"一時停止中", cw / 2.0f, r.Y + r.Height / 2, fs, C_CAP, true, 1);
        }
        return;
    }
    const wchar_t *msg = nullptr, *msg2 = nullptr;
    switch (m.link) {
        case Link::Disconnected: msg = L"GBC24 が見つかりません（USB でつないでください）"; break;
        case Link::Connecting: msg = L"読み取り中…"; break;
        case Link::Locked: msg = L"Vial がロック中（「アンロック…」から外せます）"; break;
        case Link::Unsupported: msg = L"このファームは入力表示に対応していません"; msg2 = L"ファームウェアを入れ直す（Remap のページを開く）"; break;
        case Link::TooNew: msg = L"ファームがこの EXE より新しい版です。EXE を新しくしてください"; msg2 = L"GitHub の Releases を開く"; break;
        case Link::Off: msg = L"切断中（「再接続する」で戻ります）"; break;
        default: break;
    }
    if (msg) {
        ChromePal pal;
        SolidBrush veil(Color(140, 0x20, 0x21, 0x24));
        g.FillRectangle(&veil, 0.0f, topHU(0) * u + hdrPx(), (float)cw, (float)ch);
        float emMax = std::max(tx::em(msg, true), msg2 ? tx::em(msg2, true) * 0.8f : 0.0f);
        float fs = std::min(0.26f * u, (cw * 0.96f - 0.8f * u) / std::max(emMax, 0.1f)); // 縦など幅の狭い窓でも、知らせの枠が窓からはみ出さないように文字を小さくする
        float w = emMax * fs + 0.8f * u;
        float h = (msg2 ? 1.05f : 0.7f) * u;
        RectF r((cw - w) / 2, L.oy + 0.4f * u, w, h);
        fillRound(g, r, 0.14f * u, Color(245, 0x2A, 0x2D, 0x32));
        strokeRound(g, r, 0.14f * u, m.link == Link::Off || m.link == Link::Connecting ? C_EDGE : C_WARN, 2);
        tx::draw(g, msg, cw / 2.0f, r.Y + 0.35f * u, fs, C_TEXT, true, 1);
        if (msg2) {
            tx::draw(g, msg2, cw / 2.0f, r.Y + 0.76f * u, fs * 0.8f, C_ACC2, true, 1);
            float lw2 = tx::em(msg2, true) * fs * 0.8f;
            g_linkHit = RectF((cw - lw2) / 2, r.Y + 0.6f * u, lw2, 0.35f * u);
        }
    }
}

// 何かが動いている間だけ描き直す (入力がないときは CPU を使い続けない)
static bool animating(DWORD now) {
    for (auto &row : g_anim.keyLit)
        for (DWORD t : row)
            if (t && now - t < HOLD_MS + 30) return true;
    for (DWORD t : g_anim.dirLit)
        if (t && now - t < HOLD_MS + 30) return true;
    if (g_anim.count && now - g_anim.lastTurn < DIAL_FADE + DIAL_FADE_LEN + 50) return true;
    if (g_anim.shown != g_anim.needle) return true;
    if (now - g_anim.lastRoll < 600) return true;
    if (!g_hist.empty()) return true; // 履歴が薄くなって消えるまで
    return false;
}

// ============================================================ ウィンドウ

enum {
    ID_DISCONNECT = 100, ID_RECONNECT, ID_UNLOCK, ID_RELOAD, ID_ARR0, ID_ARR1, ID_ARR2,
    ID_MODE, ID_HIDEALL, ID_SHOW, ID_EXIT, ID_SETTINGS, ID_ALIAS_EDIT, ID_CLICKTHRU, ID_TRANSP, ID_RESIZE, ID_FIND, ID_STATS, ID_SAVEMAP, ID_RECLIST, ID_SHEET, ID_LOCK, ID_TOPMOST,
    ID_REC0 = 4000, // 過去のキー配置の記録 (ID_REC0 + 番号)
    ID_OPA0 = 5000, // 不透明度 (ID_OPA0 + %)
    ID_ZOOM0 = 6000, // 拡大率 (ID_ZOOM0 + %)
    ID_ZOOMIN = 6400, ID_ZOOMOUT,
    ID_SET0 = 3000, // 別名称のセット (ID_SET0 + 番号)
};
enum { HK_MODE = 1, HK_CLICKTHRU, HK_HIDEALL, HK_LOCK };
constexpr UINT WM_TRAY = WM_APP + 1;
static POINT    g_downPt;
static bool     g_dragArm = false; // 配信モード: 押したがまだ動かしていない
static UINT     g_taskbarCreated;
static NOTIFYICONDATAW g_nid;
static Link     g_shownLink = Link::Connecting;

static UINT dpiOf(HWND h) {
    typedef UINT(WINAPI * F)(HWND);
    static F f = (F)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow");
    if (f && h) return f(h);
    HDC  dc = GetDC(nullptr);
    UINT d = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(nullptr, dc);
    return d;
}

// ---- Windows の通知 (タスクトレイから出す。同じ知らせは直るまで 1 回だけ)
static std::vector<wstring> g_noticeOnce;
static void notify(const wstring &title, const wstring &text, const wchar_t *onceKey = nullptr) {
    if (onceKey) {
        for (auto &k : g_noticeOnce)
            if (k == onceKey) return;
        g_noticeOnce.push_back(onceKey);
    }
    NOTIFYICONDATAW n = g_nid;
    n.uFlags = NIF_INFO;
    wcsncpy(n.szInfoTitle, title.c_str(), 63);
    wcsncpy(n.szInfo, text.c_str(), 255);
    n.dwInfoFlags = NIIF_INFO;
    Shell_NotifyIconW(NIM_MODIFY, &n);
}
static void clearOnce(const wchar_t *onceKey) {
    g_noticeOnce.erase(std::remove(g_noticeOnce.begin(), g_noticeOnce.end(), wstring(onceKey)), g_noticeOnce.end());
}

static const wchar_t *linkWord(Link l) {
    switch (l) {
        case Link::Disconnected: return L"未接続";
        case Link::Connecting: return L"読み取り中";
        case Link::Ok: return L"接続中";
        case Link::Locked: return L"Vial がロック中";
        case Link::Unlocking: return L"アンロック中";
        case Link::Unsupported: return L"対応していないファーム";
        case Link::TooNew: return L"ファームが新しすぎます";
        case Link::Off: return L"切断中";
        case Link::Demo: return L"デモ";
    }
    return L"";
}

static void trayAdd(HWND hwnd, HINSTANCE inst) {
    memset(&g_nid, 0, sizeof(g_nid));
    g_nid.cbSize = sizeof(g_nid);
    g_nid.hWnd = hwnd;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAY;
    g_nid.hIcon = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    wcscpy(g_nid.szTip, L"GBC24 Viewer 1.4.2");
    Shell_NotifyIconW(NIM_ADD, &g_nid);
}
static void trayTip(Link l) {
    swprintf(g_nid.szTip, 128, L"GBC24 Viewer 1.4.2 — %ls", linkWord(l));
    NOTIFYICONDATAW n = g_nid;
    n.uFlags = NIF_TIP;
    Shell_NotifyIconW(NIM_MODIFY, &n);
}

// ---- 窓の形 (モードごと)
static DWORD styleFor(int mode) {
    if (mode == 1) return WS_POPUP | WS_CLIPCHILDREN; // 配信モードはいつも枠なし (透過のオン・オフによらない)
    return (WS_OVERLAPPEDWINDOW & ~WS_MAXIMIZEBOX) | WS_CLIPCHILDREN; // 最大化は出さない (縦横比が決まっているため)
}
static DWORD exStyleFor(int mode) {
    // 配信モードの本体はクリックしてもフォーカスを取らない。タスクバーにはどちらも出す
    DWORD ex = WS_EX_APPWINDOW | (mode == 1 ? WS_EX_NOACTIVATE : 0);
    if (mode == 1 && g_set.ms[1].transp) ex |= WS_EX_LAYERED | (g_set.ms[1].clickThru ? WS_EX_TRANSPARENT : 0);
    return ex;
}

// デスクトップ上の透過: 背景を透明にして、本体を決めた不透明度で重ねる
static bool layeredNow() { return g_set.mode == 1 && g_set.ms[1].transp; }
static void renderLayered(HWND h) {
    RECT wr;
    GetWindowRect(h, &wr);
    int w = wr.right - wr.left, hh = wr.bottom - wr.top;
    if (w <= 0 || hh <= 0) return;
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -hh;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void   *bits = nullptr;
    HDC     sdc = GetDC(nullptr), mdc = CreateCompatibleDC(sdc);
    HBITMAP dib = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (dib) {
        HGDIOBJ old = SelectObject(mdc, dib);
        {
            Bitmap   bmp(w, hh, w * 4, PixelFormat32bppPARGB, (BYTE *)bits);
            Graphics g(&bmp);
            g_transpNow = true;
            g_backdropNow = g_hdrHover && !g_set.ms[1].clickThru;
            paintScene(g, w, hh);
            g_backdropNow = false;
            { // 縁 (6px) を見えないほど薄く塗る (描いたあとに重ねる。先に塗ると本体を描くときの Clear で消える): 透明の所は掴めないので、実際の配置でも縁をドラッグして大きさを変えられるように
                SolidBrush eb(Color(6, 0, 0, 0));
                int e = MulDiv(6, dpiOf(h), 96);
                g.FillRectangle(&eb, 0, 0, w, e);
                g.FillRectangle(&eb, 0, hh - e, w, e);
                g.FillRectangle(&eb, 0, e, e, hh - 2 * e);
                g.FillRectangle(&eb, w - e, e, e, hh - 2 * e);
            }
            g_transpNow = false;
        }
        POINT         src = {0, 0}, dst = {wr.left, wr.top};
        SIZE          sz = {w, hh};
        BLENDFUNCTION bf = {AC_SRC_OVER, 0, (BYTE)(g_set.ms[1].opacity * 255 / 100), AC_SRC_ALPHA};
        UpdateLayeredWindow(h, sdc, &dst, &sz, mdc, &src, 0, &bf, ULW_ALPHA);
        SelectObject(mdc, old);
        DeleteObject(dib);
    }
    DeleteDC(mdc);
    ReleaseDC(nullptr, sdc);
}

// 拡大率と並びから、窓全体の大きさを決める (キーの大きさは並びで変えない。ヘッダーの段は px で足す)
static float uFor(int zoom, UINT dpi) { return U100 * zoom / 100 * dpi / 96; }

// 画面に入らないときは自動で小さくする (仕様書「画面に入らないとき」)。設定の拡大率 (M().zoom) はそのまま残し、
// 表示だけを画面 (作業領域) に入る大きさにする。g_zoomFit はその画面に入るいちばん大きい拡大率
static int  g_zoomFit = ZOOM_MAX;
static HMONITOR g_lastMon = nullptr;
static void listWndPlace(); // 一覧の窓を本体の横に置き直す (listwnd.inc)
static int  zoomShown() { return std::max(ZOOM_MIN, std::min(M().zoom, g_zoomFit)); } // 表示中の拡大率
static bool zoomShrunk() { return M().zoom > zoomShown(); }                              // 縮めて表示している
static int  zoomTop() { return std::clamp(g_zoomFit, ZOOM_MIN, ZOOM_MAX); }               // 選べるいちばん大きい拡大率
static wstring zoomLabel() { // ヘッダー・右クリックの表示 (縮めているときは「200→157%」)
    return zoomShrunk() ? std::to_wstring(M().zoom) + L"→" + std::to_wstring(zoomShown()) + L"%" : std::to_wstring(M().zoom) + L"%";
}
static void calcZoomFit(HWND h, HMONITOR mon) {
    MONITORINFO mi = {sizeof(mi)};
    if (!mon) mon = MonitorFromWindow(h, MONITOR_DEFAULTTOPRIMARY);
    if (!mon || !GetMonitorInfoW(mon, &mi)) { g_zoomFit = ZOOM_MAX; return; }
    UINT dpi = dpiOf(h);
    int  arr = M().arr;
    RECT r = {0, 0, 1000, 1000};
    AdjustWindowRectEx(&r, styleFor(g_set.mode), FALSE, exStyleFor(g_set.mode));
    float ncw = (float)(r.right - r.left - 1000), nch = (float)(r.bottom - r.top - 1000);
    float ww = (float)(mi.rcWork.right - mi.rcWork.left), wh = (float)(mi.rcWork.bottom - mi.rcWork.top);
    // よく押すキー・今と違うキーの一覧の窓を出すときは、本体の横に並べて入る大きさにする (一覧の窓の幅は U で決まる)
    float listU = g_set.mode == 0 && (g_band == 2 || g_band == 3) ? (g_band == 2 ? lw::RES2 : lw::RES3) : 0.0f, gapPx = listU > 0 ? 6.0f * dpi / 96 : 0.0f;
    float U = std::min((ww - ncw - gapPx) / (totalWU(g_set.mode, arr) + listU), (wh - nch - hdrPxFor(dpi)) / totalHU(g_set.mode, arr));
    g_zoomFit = std::min(ZOOM_MAX, (int)floorf(U / uFor(100, dpi) * 100 + 0.001f));
}
static float g_sizedHU = -1; // 窓の大きさを決めたときの本体の高さ (U)
static SIZE windowSizeFor(HWND h, HMONITOR mon = nullptr) {
    UINT dpi = dpiOf(h);
    int  arr = M().arr;
    g_sizedHU = totalHU(g_set.mode, arr);
    calcZoomFit(h, mon ? mon : MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST));
    float U = uFor(zoomShown(), dpi);
    int  cw = (int)lroundf(U * totalWU(g_set.mode, arr));
    int  ch = (int)lroundf(U * totalHU(g_set.mode, arr) + hdrPxFor(dpi));
    RECT r = {0, 0, cw, ch};
    AdjustWindowRectEx(&r, styleFor(g_set.mode), FALSE, exStyleFor(g_set.mode));
    return {r.right - r.left, r.bottom - r.top};
}

// 窓が画面 (作業領域) からはみ出すときは中に寄せる。画面より大きいときは左上 (ヘッダー) が見えるようにする
static void keepInWork(int &x, int &y, int w, int hgt) {
    RECT        r = {x, y, x + w, y + hgt};
    HMONITOR    mon = MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = {sizeof(mi)};
    if (!mon || !GetMonitorInfoW(mon, &mi)) return;
    const RECT &wk = mi.rcWork;
    x = std::max((int)wk.left, std::min(x, (int)wk.right - w));
    y = std::max((int)wk.top, std::min(y, (int)wk.bottom - hgt));
}
static void applySize(HWND h) {
    SIZE s = windowSizeFor(h);
    RECT wr;
    if (IsWindowVisible(h) && !IsIconic(h) && GetWindowRect(h, &wr)) { // 大きくして画面からはみ出すときは中に寄せる
        int x = wr.left, y = wr.top;
        keepInWork(x, y, s.cx, s.cy);
        SetWindowPos(h, nullptr, x, y, s.cx, s.cy, SWP_NOZORDER | SWP_NOACTIVATE);
        listWndPlace();
        return;
    }
    SetWindowPos(h, nullptr, 0, 0, s.cx, s.cy, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

// その位置がどの画面にも入らないとき (モニターを外したときなど) は主画面の中央に戻す
static void fixPosition(int &x, int &y, int w, int h) {
    if (x != CW_USEDEFAULT) {
        RECT r = {x, y, x + w, y + h};
        if (MonitorFromRect(&r, MONITOR_DEFAULTTONULL)) return;
    }
    x = (GetSystemMetrics(SM_CXSCREEN) - w) / 2;
    y = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;
    keepInWork(x, y, w, h); // 画面より大きいときもヘッダーが画面の外に出ないように
}

// 今のモードの形・大きさ・位置・最前面を窓に当てる
static void applyMode(HWND h) {
    SetWindowLongW(h, GWL_STYLE, styleFor(g_set.mode) | (IsWindowVisible(h) ? WS_VISIBLE : 0));
    SetWindowLongW(h, GWL_EXSTYLE, exStyleFor(g_set.mode));
    RECT wr0;
    if (IsWindowVisible(h) && !IsIconic(h) && GetWindowRect(h, &wr0)) { // 今の窓の真ん中
        g_set.c.posCx = (wr0.left + wr0.right) / 2;
        g_set.c.posCy = (wr0.top + wr0.bottom) / 2;
    }
    HMONITOR mon0 = nullptr; // 窓を出す画面 (入る大きさはその画面で決める)
    if (g_set.c.posCx != INT_MIN) mon0 = MonitorFromPoint(POINT{g_set.c.posCx, g_set.c.posCy}, MONITOR_DEFAULTTOPRIMARY);
    else if (M().x != CW_USEDEFAULT) mon0 = MonitorFromPoint(POINT{M().x, M().y}, MONITOR_DEFAULTTOPRIMARY);
    else mon0 = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    SIZE s = windowSizeFor(h, mon0);
    int  x = M().x, y = M().y;
    if (g_set.c.posCx != INT_MIN) { // 窓の真ん中は両モードで 1 つ。大きさが変わっても真ん中を動かさない
        x = g_set.c.posCx - s.cx / 2;
        y = g_set.c.posCy - s.cy / 2;
        POINT       c = {g_set.c.posCx, g_set.c.posCy};
        HMONITOR    mon = MonitorFromPoint(c, MONITOR_DEFAULTTONULL);
        MONITORINFO mi = {sizeof(mi)};
        if (mon && GetMonitorInfoW(mon, &mi)) { // 画面からはみ出すときは画面の中に寄せる
            const RECT &w = mi.rcWork;
            x = std::max((int)w.left, std::min(x, (int)w.right - (int)s.cx)); // 大きいときは左上をそろえる (max が後)
            y = std::max((int)w.top, std::min(y, (int)w.bottom - (int)s.cy));
        } else x = CW_USEDEFAULT;
    }
    fixPosition(x, y, s.cx, s.cy);
    SetWindowPos(h, M().topmost ? HWND_TOPMOST : HWND_NOTOPMOST, x, y, s.cx, s.cy, SWP_FRAMECHANGED | SWP_NOACTIVATE);
    SetWindowTextW(h, L"GBC24 Viewer");
    g_hist.clear();
    InvalidateRect(h, nullptr, FALSE);
    if (layeredNow()) renderLayered(h);
    else RedrawWindow(h, nullptr, nullptr, RDW_INVALIDATE | RDW_FRAME | RDW_ALLCHILDREN);
}

static void switchMode(HWND h) {
    saveSettings(h); // 今の窓の真ん中を覚えてから切り替える (切り替えても真ん中を動かさない)
    int  arr = M().arr, zoom = M().zoom;
    bool hide = M().hideAll;
    g_set.mode = 1 - g_set.mode;
    M().arr = arr;      // 並びは切り替える前のものを引き継ぐ (縦で配信モードにしたら縦)
    M().zoom = zoom;    // 拡大率と全部隠すも引き継ぐ
    M().hideAll = hide;
    applyMode(h);
    saveSettings(h);
}

// 通常モードだけタイトルに接続の状態を出す。配信モードは「GBC24 Viewer」から変えない
// (OBS のウィンドウキャプチャはタイトルで相手を探すので、変わると取り込みが外れることがある)
static void updateTitle(HWND h, Link l) {
    wstring s = L"GBC24 Viewer";
    if (!streamMode() && l != Link::Ok) s += wstring(L" — ") + linkWord(l);
    if (!streamMode() && M().hideAll) s += L" — 全部隠す中";
    wchar_t cur[128];
    GetWindowTextW(h, cur, 128);
    if (s != cur) SetWindowTextW(h, s.c_str());
}

// 接続の状態が変わったとき: トレイのツールチップと、配信モードなら Windows の通知
static void onLinkChange(Link l) {
    trayTip(l);
    if (l == Link::Off && g_pausedByOther) { // ほかのアプリの通信を見つけて一時停止した (どちらのモードでも知らせる)
        notify(L"GBC24 Viewer：一時停止しました", L"Remap・Vial などが GBC24 と通信を始めました。終わったら、ここをクリックするかヘッダーの「再接続する」で再開します。", L"other");
        return;
    }
    if (l == Link::Ok || l == Link::Demo) {
        clearOnce(L"disc");
        clearOnce(L"lock");
        clearOnce(L"unsup");
        return;
    }
    if (!streamMode()) return; // 通常モードは本体に札を出す
    if (l == Link::Disconnected) notify(L"GBC24 Viewer：切断しました", L"つなぎ直すと自動で再接続します。", L"disc");
    else if (l == Link::Locked) notify(L"GBC24 Viewer：Vial がロック中です", L"入力を表示するには、ヘッダーか右クリックの「アンロック…」から。", L"lock");
    else if (l == Link::Unsupported || l == Link::TooNew) notify(L"GBC24 Viewer：入力を表示できません", l == Link::TooNew ? L"ファームがこの EXE より新しい版です。" : L"このファームは入力表示に対応していません。", L"unsup");
}

#include "exportimport.inc"
#include "sheet.inc"
#include "obs.inc"
static void closeBalloonHook(); // 吹き出しを閉じる (balloon.inc の後で定義)
#include "settings.inc"
#include "balloon.inc"
#include "popups.inc"
static void closeBalloonHook() { bl::close(); }
static void obsBalloon(Graphics &g, int w, int h) { if (bl::open && bl::viewOnly && !g_set.ms[1].lock) bl::paint(g, w, h); }

static void showWindowFront(HWND hwnd) {
    g_set.hiddenToTray = false;
    ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    if (IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE);
    if (!streamMode()) SetForegroundWindow(hwnd);
    SetWindowPos(hwnd, M().topmost ? HWND_TOPMOST : HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

// クリックを通す (透過のときだけ)。オンの間は本体をクリックできないので、戻すのはトレイとホットキー
static void toggleClickThru(HWND hwnd, bool fromUi) { // fromUi: メニュー・ヘッダー・アイコン・設定から (注意の窓を出す)。ホットキーは知らせだけ
    if (!(streamMode() && g_set.ms[1].transp)) {
        notify(L"GBC24 Viewer", L"クリックを通すのは、配信モードで「透過」をオンにしているときだけです（設定の「表示」）。");
        return;
    }
    ModeSet &m = g_set.ms[1];
    m.clickThru = !m.clickThru;
    SetWindowLongW(hwnd, GWL_EXSTYLE, exStyleFor(1));
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    renderLayered(hwnd);
    saveSettings(hwnd);
    if (m.clickThru) {
        bl::close();
        if (fromUi && g_set.c.clickWarn) showClickWarn();
        else {
            wstring how = g_set.c.hkVk[1] ? hkText(1) + L" か、" : L"";
            notify(L"クリックを通す：オン", L"本体の下のアプリを操作できます。戻すときは " + how + L"トレイのアイコンを右クリックして「クリックを通す」。");
        }
    }
    if (st::wnd) InvalidateRect(st::wnd, nullptr, FALSE);
}

// 今のキー配置を記録する (手動)。通常モードでは記録の一覧を開いて名前を付けられるようにする
static void saveMapNow() {
    Model m;
    EnterCriticalSection(&g_lock);
    m = g_model;
    LeaveCriticalSection(&g_lock);
    if (!m.keymapValid) return;
    Record r = recFromModel(m, true);
    if (!recWrite(r)) return;
    g_recs.insert(g_recs.begin(), r);
    if (g_recShown >= 0) g_recShown++;
    if (streamMode()) notify(L"GBC24 Viewer", L"今のキー配置を保存しました（" + recWhen(r) + L"）。");
    else openSettings(6);
}

#include "header.inc"

// 本体を描いて、その上にヘッダーと吹き出し
static void paintScene(Graphics &g, int cw, int ch) {
    paintBody(g, cw, ch);
    paintHeader(g, cw, layoutFor(cw).U);
    bl::paint(g, cw, ch);
}

// 右クリックメニュー。ヘッダーと同じ物を同じ順で全部入れる (固定の物が上、並べ替えられる物が設定の一覧の順)。
// 「設定…」「終了」はいつも下に入れる
static bool g_menuFromTray = false;
static void showMenu(HWND hwnd, POINT pt) {
    bool vial = false;
    Link link = curLink(&vial);
    HMENU menu = CreatePopupMenu();
    auto  sep = [&] {
        int n = GetMenuItemCount(menu);
        if (n > 0) {
            MENUITEMINFOW mi = {sizeof(mi), MIIM_FTYPE};
            GetMenuItemInfoW(menu, n - 1, TRUE, &mi);
            if (!(mi.fType & MFT_SEPARATOR)) AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        }
    };
    if (!IsWindowVisible(hwnd)) {
        AppendMenuW(menu, MF_STRING, ID_SHOW, L"本体を表示");
        sep();
    }
    for (int i : MI_FIXED) appendMenuItem(menu, i, link, vial);
    sep();
    for (int i : menuOrderNow())
        if (menuShown(i, false)) appendMenuItem(menu, i, link, vial); // 設定で右クリックに出さない物は除く
    sep();
    AppendMenuW(menu, MF_STRING, ID_SETTINGS, L"設定…"); // 設定・終了はいちばん下
    AppendMenuW(menu, MF_STRING, ID_EXIT, L"終了");
    SetForegroundWindow(hwnd); // メニューの外をクリックしたら閉じるように
    tipHide();
    g_inMenu = true;
    TrackPopupMenu(menu, TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, nullptr);
    g_inMenu = false;
    PostMessageW(hwnd, WM_NULL, 0, 0);
    DestroyMenu(menu);
}

static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == g_taskbarCreated && g_taskbarCreated) { // エクスプローラーが再起動したらトレイに入れ直す
        Shell_NotifyIconW(NIM_ADD, &g_nid);
        return 0;
    }
    if (msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN || msg == WM_NCLBUTTONDOWN || msg == WM_NCRBUTTONDOWN) { // 押したらボタンの名前を消す (離れるまで出さない)
        tipHide();
        g_tipBlock = true;
        GetCursorPos(&g_tipDownPt);
    }
    switch (msg) {
        case WM_CREATE:
            SetTimer(hwnd, 1, 15, nullptr);
            SetTimer(hwnd, 8, 3 * 60 * 1000, nullptr);
            return 0;
        case WM_TIMER: {
            if (wp == 7) { // 設定を変えてから 1 秒後に保存
                KillTimer(hwnd, 7);
                saveSettings(hwnd);
                return 0;
            }
            if (wp == 8) { statsSave(); return 0; } // 集計は数分ごとに書く
            statsPump();
            {
                Model mm;
                bool  fresh;
                EnterCriticalSection(&g_lock);
                fresh = g_model.keymapGen != g_recGenSeen && g_model.keymapValid && g_model.link == Link::Ok;
                if (fresh) mm = g_model;
                LeaveCriticalSection(&g_lock);
                if (fresh) recAuto(mm);
            }
            if (g_band == 2) { static DWORD t2; if (GetTickCount() - t2 > 500) { t2 = GetTickCount(); InvalidateRect(hwnd, nullptr, FALSE); } }
            unsigned seq;
            Link     link;
            EnterCriticalSection(&g_lock);
            seq = g_model.seq;
            link = g_model.link;
            LeaveCriticalSection(&g_lock);
            if (link != g_shownLink) {
                g_shownLink = link;
                onLinkChange(link);
            }
            if (!g_demo) { // つないだ版を覚える (つながっていないときのタップダンスの行に使う)
                int k = fwKnown();
                if (k >= 0 && k != g_lastFw) {
                    g_lastFw = k;
                    putInt(L"Connection", L"LastFirmware", g_lastFw);
                }
            }
            if ((link == Link::Unlocking) != g_unlockShown) { // アンロックの始まりと終わりで窓の高さを変える
                g_unlockShown = link == Link::Unlocking;
                applySize(hwnd);
            }
            // 本体の高さが窓を合わせたときと変わったら窓の高さを合わせる (タップダンスの行の有無、つないだ機器がジョイスティックかトラックボールかで情報欄の行数が変わるときなど)
            if (g_sizedHU >= 0 && fabsf(totalHU(g_set.mode, M().arr) - g_sizedHU) > 1e-4f) applySize(hwnd);
            updateTitle(hwnd, link);
            { // 別の窓の吹き出しも、割り当てや別名称が変わったら描き直す (高さが変われば窓も直す)
                static DWORD popAt = 0;
                DWORD t = GetTickCount();
                if (bl::inPopup() && t - popAt > 500) { popAt = t; InvalidateRect(bl::pop, nullptr, FALSE); }
            }
            DWORD now = GetTickCount();
            if (g_chooseNeeded) { g_chooseNeeded = false; showChooser(); } // 2 台以上つながっている
            hdrTipTick(hwnd); // ヘッダーのボタンに乗せたときの名前
            if (streamMode()) { // 配信モード: マウスを本体に乗せている間だけ、メニューのラジオとヘッダーを出す
                POINT cp;
                RECT  wr;
                GetCursorPos(&cp);
                GetWindowRect(hwnd, &wr);
                bool hv = PtInRect(&wr, cp) && IsWindowVisible(hwnd);
                if (hv != g_hdrHover) {
                    g_hdrHover = hv;
                    if (layeredNow()) renderLayered(hwnd);
                    else InvalidateRect(hwnd, nullptr, FALSE);
                }
            }
            if (obs::running) { // OBS ブラウザソース: 変わったときだけ描く (頼まれている間だけ)
                static unsigned obsSeq = ~0u;
                if (seq != obsSeq || animating(now)) { obsSeq = seq; obs::render(); }
            }
            // 配信モードの吹き出しは 5 秒で閉じる
            if (bl::open && bl::viewOnly && now - bl::openedAt > 5000) bl::close();
            bool dirty = GetUpdateRect(hwnd, nullptr, FALSE) != 0; // ほかの所から描き直しを頼まれている
            if (seq != g_lastSeq || animating(now) || link == Link::Unlocking || dirty) {
                g_lastSeq = seq;
                if (IsWindowVisible(hwnd)) {
                    if (layeredNow()) { ValidateRect(hwnd, nullptr); renderLayered(hwnd); }
                    else InvalidateRect(hwnd, nullptr, FALSE);
                }
            }
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC         dc = BeginPaint(hwnd, &ps);
            if (layeredNow()) { // 透過は UpdateLayeredWindow で描く
                EndPaint(hwnd, &ps);
                renderLayered(hwnd);
                return 0;
            }
            RECT        rc;
            GetClientRect(hwnd, &rc);
            int w = rc.right, h = rc.bottom;
            if (w > 0 && h > 0) {
                Bitmap   bmp(w, h, PixelFormat32bppPARGB);
                Graphics mg(&bmp);
                paintScene(mg, w, h);
                Graphics sg(dc);
                sg.DrawImage(&bmp, 0, 0);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_MOUSEACTIVATE: // 配信モード: クリックしてもフォーカスを取らない
            if (streamMode()) return MA_NOACTIVATE;
            break;
        case WM_NCHITTEST: { // 配信モード: 本体のどこをドラッグしても動かせる
            LRESULT hit = DefWindowProcW(hwnd, msg, wp, lp);
            if (streamMode() && hit == HTCLIENT) {
                POINT p = {(short)LOWORD(lp), (short)HIWORD(lp)};
                ScreenToClient(hwnd, &p);
                RECT  rc;
                GetClientRect(hwnd, &rc);
                // 配信モード (いつも枠なし) は縁 (6px) をドラッグして大きさを変えられる
                {
                    int  e = MulDiv(6, dpiOf(hwnd), 96);
                    bool L0 = p.x < e, R0 = p.x >= rc.right - e, T0 = p.y < e, B0 = p.y >= rc.bottom - e;
                    if (T0 && L0) return HTTOPLEFT;
                    if (T0 && R0) return HTTOPRIGHT;
                    if (B0 && L0) return HTBOTTOMLEFT;
                    if (B0 && R0) return HTBOTTOMRIGHT;
                    if (L0) return HTLEFT;
                    if (R0) return HTRIGHT;
                    if (T0) return HTTOP;
                    if (B0) return HTBOTTOM;
                }
                // ヘッダーの上は押せるように
                if (inHeader(PointF((float)p.x, (float)p.y), layoutFor(rc.right).U)) return HTCLIENT;
            }
            // 吹き出しを配信に映すときはクリックも受け取る (ドラッグは WM_MOUSEMOVE で見分けて動かす)
            if (streamMode() && hit == HTCLIENT && g_set.ms[1].lock) return HTCAPTION; // ロック中はどこをドラッグしても動かすだけ
            return hit;
        }
        case WM_NCLBUTTONDBLCLK:
            if (streamMode()) return 0;
            break;
        case WM_NCRBUTTONUP: // 配信モードは本体が HTCAPTION なので、右クリックはここに来る
            if (streamMode() && wp == HTCAPTION) {
                POINT pt = {(short)LOWORD(lp), (short)HIWORD(lp)};
                showMenu(hwnd, pt);
                return 0;
            }
            break;
        case WM_SIZING: { // 縁をドラッグしたときは、縦横比を保ったまま大きさだけ変える
            RECT *r = (RECT *)lp;
            RECT  wr, cr;
            GetWindowRect(hwnd, &wr);
            GetClientRect(hwnd, &cr);
            int   ncw = (wr.right - wr.left) - cr.right, nch = (wr.bottom - wr.top) - cr.bottom;
            int   arr = M().arr;
            float asp = aspectOf(g_set.mode, arr), hp = hdrPxFor(dpiOf(hwnd));
            int   minw = (int)lroundf(uFor(ZOOM_MIN, dpiOf(hwnd)) * totalWU(g_set.mode, arr));
            int   maxw = (int)lroundf(uFor(std::max(ZOOM_MIN, zoomTop()), dpiOf(hwnd)) * totalWU(g_set.mode, arr)); // 画面より大きくはしない
            g_userSized = true;
            int   cw, ch;
            if (wp == WMSZ_TOP || wp == WMSZ_BOTTOM) {
                ch = (r->bottom - r->top) - nch;
                cw = std::clamp((int)lroundf((ch - hp) / asp), minw, maxw);
            } else cw = std::clamp((int)((r->right - r->left) - ncw), minw, maxw);
            ch = (int)lroundf(cw * asp + hp);
            if (wp == WMSZ_LEFT || wp == WMSZ_TOPLEFT || wp == WMSZ_BOTTOMLEFT) r->left = r->right - cw - ncw;
            else r->right = r->left + cw + ncw;
            if (wp == WMSZ_TOP || wp == WMSZ_TOPLEFT || wp == WMSZ_TOPRIGHT) r->top = r->bottom - ch - nch;
            else r->bottom = r->top + ch + nch;
            return TRUE;
        }
        case WM_SIZE: // 縁をドラッグしている間も、すぐに描き直す
            if (bl::inPopup()) bl::close(); // 部分の位置が変わるので、別の窓の吹き出しは閉じる
            if (wp == SIZE_MINIMIZED) lw::hide();
            else listWndPlace();
            if (g_hwnd && wp != SIZE_MINIMIZED) {
                if (layeredNow()) renderLayered(hwnd);
                else { InvalidateRect(hwnd, nullptr, FALSE); UpdateWindow(hwnd); }
            }
            return 0;
        case WM_ENTERSIZEMOVE:
            g_inSizeMove = true;
            g_userSized = false;
            return 0;
        case WM_MOVE: // ドラッグ以外 (Win+Shift+矢印など) で別の画面へ動いたときも、入る大きさを計算し直す
            if (!g_inSizeMove && g_hwnd && IsWindowVisible(hwnd) && !IsIconic(hwnd)) {
                HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
                if (g_lastMon && mon != g_lastMon) PostMessageW(hwnd, WM_APP + 30, 0, 0);
                g_lastMon = mon;
            }
            listWndPlace();
            if (bl::inPopup()) bl::layoutPopup(); // 別の窓の吹き出しも本体について動く
            return 0;
        case WM_DISPLAYCHANGE: // 解像度を変えた・モニターをつないだ・外した
            PostMessageW(hwnd, WM_APP + 30, 0, 0);
            break;
        case WM_SETTINGCHANGE: // タスクバーの大きさなど、作業領域が変わった
            if (wp == SPI_SETWORKAREA) PostMessageW(hwnd, WM_APP + 30, 0, 0);
            break;
        case WM_APP + 31: // 一覧の中身が変わった
            lw::place();
            return 0;
        case WM_SHOWWINDOW: // 本体を隠したら一覧の窓も隠す (出したら戻す)
            if (!wp) { lw::hide(); if (bl::inPopup()) bl::close(); }
            else PostMessageW(hwnd, WM_APP + 31, 0, 0);
            break;
        case WM_APP + 30:
            if (!IsIconic(hwnd)) applySize(hwnd);
            g_lastMon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
            return 0;
        case WM_EXITSIZEMOVE: {
            g_inSizeMove = false;
            g_lastMon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
            if (!g_userSized) { // 動かしただけ: 設定の拡大率はそのまま。別の画面へ動いたら、その画面に入る大きさにする (大きい画面なら設定に戻す)
                applySize(hwnd);
                saveSettings(hwnd);
                return 0;
            }
            g_userSized = false;
            RECT cr;
            GetClientRect(hwnd, &cr);
            int   arr = M().arr;
            float U = cr.right / totalWU(g_set.mode, arr); // 縁をドラッグしたあと: 拡大率は半端な値 (例 113%) のまま
            M().zoom = std::clamp((int)lroundf(U / uFor(100, dpiOf(hwnd)) * 100), ZOOM_MIN, ZOOM_MAX);
            saveSettings(hwnd);
            return 0;
        }
        case 0x02E0: { // WM_DPICHANGED: 画面の拡大率に合わせて大きさを直す
            RECT *r = (RECT *)lp;
            SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
            applySize(hwnd);
            return 0;
        }
        case WM_LBUTTONDOWN: {
            PointF p((float)(short)LOWORD(lp), (float)(short)HIWORD(lp));
            if (headerClick(p)) return 0; // ヘッダー
            if (streamMode()) { // 吹き出しを配信に映すとき: 4px 動いたらドラッグ、動かなければクリック
                g_downPt = {(short)LOWORD(lp), (short)HIWORD(lp)};
                g_dragArm = true;
                SetCapture(hwnd);
                return 0;
            }
            if (bl::clickMain(p)) return 0;
            for (int i = (int)g_bandHits.size() - 1; i >= 0; i--)
                if (g_bandHits[i].r.Contains(p)) {
                    auto fn = g_bandHits[i].fn;
                    fn();
                    return 0;
                }
            if (tabClick(p)) return 0;
            if (g_linkHit.Width > 0 && g_linkHit.Contains(p)) {
                Link l;
                EnterCriticalSection(&g_lock);
                l = g_model.link;
                LeaveCriticalSection(&g_lock);
                ShellExecuteW(hwnd, L"open",
                              l == Link::TooNew ? L"https://github.com/kushima8/GBC24/releases" : L"https://remap-keys.app/catalog/Gust9lhafjXiuqe4IZtn/firmware",
                              nullptr, nullptr, SW_SHOWNORMAL);
                return 0;
            }
            openBalloonAt(p, false);
            return 0;
        }
        case WM_MOUSEMOVE:
            if (g_dragArm && (GetCapture() == hwnd)) {
                POINT q = {(short)LOWORD(lp), (short)HIWORD(lp)};
                if (abs(q.x - g_downPt.x) > 4 || abs(q.y - g_downPt.y) > 4) {
                    g_dragArm = false;
                    ReleaseCapture();
                    SendMessageW(hwnd, WM_SYSCOMMAND, SC_MOVE | HTCAPTION, 0); // ここから窓を動かす
                }
            }
            return 0;
        case WM_LBUTTONUP:
            if (g_dragArm) {
                g_dragArm = false;
                ReleaseCapture();
                PointF p((float)(short)LOWORD(lp), (float)(short)HIWORD(lp));
                if (!tabClick(p) && !bl::clickMain(p) && !g_set.ms[1].lock) openBalloonAt(p, true);
            }
            return 0;
        case WM_KEYDOWN:
            if (wp == VK_ESCAPE && bl::open && !streamMode()) { bl::close(); return 0; }
            if (wp == VK_ESCAPE && g_band) { bandClose(); return 0; }
            if (wp == 'F' && (GetKeyState(VK_CONTROL) & 0x8000) && !streamMode()) { bandOpen(1); if (g_findEdit) SetFocus(g_findEdit); return 0; }
            break;
        case WM_CTLCOLOREDIT:
            SetTextColor((HDC)wp, RGB(0xDE, 0xE0, 0xE4));
            SetBkColor((HDC)wp, RGB(0x14, 0x15, 0x17));
            if (!bl::brush) bl::brush = CreateSolidBrush(RGB(0x14, 0x15, 0x17));
            return (LRESULT)bl::brush;
        case WM_APP + 9:
            if (bl::editing && GetFocus() != bl::edit) bl::endEdit(true);
            return 0;
        case WM_CONTEXTMENU: {
            POINT pt = {(short)LOWORD(lp), (short)HIWORD(lp)};
            if (pt.x == -1 && pt.y == -1) { pt.x = pt.y = 40; ClientToScreen(hwnd, &pt); }
            showMenu(hwnd, pt);
            return 0;
        }
        case WM_TRAY: // タスクトレイ: 左クリックで本体を前に、右クリックで本体と同じメニュー
            if (LOWORD(lp) == WM_LBUTTONUP) showWindowFront(hwnd);
            else if (LOWORD(lp) == NIN_BALLOONUSERCLICK && g_brokenNotice && !g_pausedByOther) { g_brokenNotice = false; openFolder(g_dataDir); }
            else if (LOWORD(lp) == NIN_BALLOONUSERCLICK && g_pausedByOther) { g_pausedByOther = false; g_manualOff = false; g_reqReload = true; clearOnce(L"other"); }
            else if (LOWORD(lp) == WM_RBUTTONUP || LOWORD(lp) == WM_CONTEXTMENU) {
                POINT pt;
                GetCursorPos(&pt);
                g_menuFromTray = true; // トレイからは全部の項目を出す
                showMenu(hwnd, pt);
                g_menuFromTray = false;
            }
            return 0;
        case WM_HOTKEY:
            if (wp == HK_MODE) { bl::close(); bandClose(); switchMode(hwnd); }
            else if (wp == HK_CLICKTHRU) toggleClickThru(hwnd, false);
            else if (wp == HK_HIDEALL) {
                M().hideAll = !M().hideAll;
                saveSettings(hwnd);
                InvalidateRect(hwnd, nullptr, FALSE);
            } else if (wp == HK_LOCK) {
                g_set.ms[1].lock = !g_set.ms[1].lock; // ロックは配信モードだけ
                if (g_set.ms[1].lock && streamMode()) bl::close();
                saveSettings(hwnd);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            if (st::wnd) InvalidateRect(st::wnd, nullptr, FALSE);
            return 0;
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (lp && id == 60) { // 吹き出しの別名称の入力欄
                if (HIWORD(wp) == EN_CHANGE) bl::onEditChange();
                return 0;
            }
            if (lp && id == 61) { // キー配置から探す の入力欄
                if (HIWORD(wp) == EN_CHANGE) onFindChange();
                return 0;
            }
            if (id == ID_DISCONNECT) g_manualOff = true;
            else if (id == ID_RECONNECT) { g_pausedByOther = false; g_manualOff = false; g_reqReload = true; clearOnce(L"other"); }
            else if (id == ID_UNLOCK) {
                if (mbox(hwnd,
                                L"Vial のアンロックを始めます。\n\n"
                                L"始めたあと、水色の枠で示すキーを約 5 秒押し続けてください。\n"
                                L"終わるまで GBC24 はキー入力を受け付けません\n"
                                L"（途中でやめるときは USB を挿し直してください）。",
                                L"GBC24 Viewer", MB_OKCANCEL | MB_ICONINFORMATION) == IDOK)
                    g_reqUnlock = true;
            } else if (id == ID_RELOAD) g_reqReload = true;
            else if (id >= ID_ARR0 && id <= ID_ARR2) {
                g_set.ms[0].arr = g_set.ms[1].arr = id - ID_ARR0; // 並びは両モード共通
                applySize(hwnd);
            } else if (id == ID_MODE) { bl::close(); bandClose(); switchMode(hwnd); }
            else if (id == ID_CLICKTHRU) toggleClickThru(hwnd, true);
            else if (id >= ID_OPA0 + 20 && id <= ID_OPA0 + 100) { // 不透明度 (右クリック・ヘッダー)
                g_set.ms[1].opacity = id - ID_OPA0;
                if (layeredNow()) renderLayered(hwnd);
                saveSettings(hwnd);
                if (st::wnd) InvalidateRect(st::wnd, nullptr, FALSE);
            }
            else if (id == ID_TRANSP) { // 配信モードの右クリックから透過を直接切り替える
                ModeSet &sm = g_set.ms[1];
                sm.transp = !sm.transp;
                if (!sm.transp) sm.clickThru = false;
                applyMode(hwnd);
                saveSettings(hwnd);
                if (st::wnd) InvalidateRect(st::wnd, nullptr, FALSE);
            } else if (id == ID_FIND) { if (g_band == 1) bandClose(); else bandOpen(1); return 0; }
            else if (id == ID_STATS) { if (g_band == 2) bandClose(); else { statsPump(); bandOpen(2); } return 0; }
            else if (id == ID_RECLIST) { openSettings(6); return 0; }
            else if (id == ID_SHEET) { openSettings(7); return 0; }
            else if (id >= ID_REC0 && id < ID_REC0 + (int)g_recs.size()) { showRecord(id - ID_REC0); return 0; }
            else if (id == ID_SAVEMAP) { saveMapNow(); return 0; }
            else if (id == ID_RESIZE) { openSettings(g_set.mode); return 0; }
            else if (id == ID_ZOOMIN || id == ID_ZOOMOUT || (id >= ID_ZOOM0 + ZOOM_MIN && id <= ID_ZOOM0 + ZOOM_MAX)) { // 拡大率
                int z = zoomShown(); // 縮めて表示しているときは、表示中の大きさから上げ下げする
                if (id == ID_ZOOMIN) z = std::min((z / 10 + 1) * 10, zoomTop()); // 10% 刻みの値にそろえる (113 → 120)。画面に入る大きさで止まる
                else if (id == ID_ZOOMOUT) z = ((z + 9) / 10 - 1) * 10;          // (113 → 110)
                else {
                    z = id - ID_ZOOM0;
                    if (z == M().zoom) return 0;      // 今の設定 (縮めて表示中でも、そのまま)
                    if (z > zoomTop()) return 0;      // 画面に入らない値 (灰色で選べない)
                }
                if (id == ID_ZOOMIN && z <= zoomShown()) return 0;
                M().zoom = std::clamp(z, ZOOM_MIN, ZOOM_MAX);
                applySize(hwnd);
                st::changed();
                return 0;
            }
            else if (id == ID_HIDEALL) M().hideAll = !M().hideAll;
            else if (id == ID_LOCK) { g_set.ms[1].lock = !g_set.ms[1].lock; if (g_set.ms[1].lock && streamMode()) bl::close(); }
            else if (id == ID_TOPMOST) {
                M().topmost = !M().topmost;
                SetWindowPos(hwnd, M().topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                listWndPlace();
            }
            else if (id == ID_SHOW) showWindowFront(hwnd);
            else if (id == ID_SETTINGS) { openSettings(); return 0; }
            else if (id == ID_ALIAS_EDIT) { openSettings(3); return 0; }
            else if (id >= ID_SET0 && id < ID_SET0 + (int)g_sets.size()) {
                g_curSet = id - ID_SET0;
                saveNames();
                if (st::wnd) InvalidateRect(st::wnd, nullptr, FALSE);
            } else if (id == ID_EXIT) { DestroyWindow(hwnd); return 0; }
            saveSettings(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_CLOSE: // ✕ はトレイに入れる (終了は右クリックの「終了」)
            ShowWindow(hwnd, SW_HIDE);
            if (st::wnd) DestroyWindow(st::wnd); // 本体を閉じたら設定も閉じる
            g_set.hiddenToTray = true;
            if (!g_set.trayNoticeShown) {
                g_set.trayNoticeShown = true;
                notify(L"GBC24 Viewer はタスクトレイにいます", L"終了するときは、トレイのアイコンを右クリックして「終了」を選んでください。");
            }
            saveSettings(hwnd);
            return 0;
        case WM_APP + 21: // GBC24 の操作で有効なレイヤーに戻ったとき
            saveSettings(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_APP + 20: // 2 つ目の EXE から: 前に出す
            showWindowFront(hwnd);
            return 0;
        case WM_QUERYENDSESSION:
            return TRUE;
        case WM_ENDSESSION: // Windows のシャットダウンでも設定を書く
            if (wp) { saveSettings(hwnd); statsPump(); statsSave(); }
            return 0;
        case WM_DESTROY:
            obs::stop();
            statsPump();
            statsSave();
            if (st::wnd) DestroyWindow(st::wnd);
            saveSettings(hwnd);
            Shell_NotifyIconW(NIM_DELETE, &g_nid);
            g_quit = true;
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void dpiAware() {
    typedef BOOL(WINAPI * F)(HANDLE);
    F f = (F)GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetProcessDpiAwarenessContext");
    if (!(f && f((HANDLE)-4))) SetProcessDPIAware(); // -4 = PER_MONITOR_AWARE_V2
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR cmd, int show) {
    {
        INITCOMMONCONTROLSEX ic = {sizeof(ic), ICC_WIN95_CLASSES}; // ヘッダーのボタンの名前 (ツールチップ)
        InitCommonControlsEx(&ic);
    }
    // 二重起動の防止: 2 つ目は、すでに動いている EXE を前に出して終わる
    HANDLE once = CreateMutexW(nullptr, TRUE, L"Local\\GBC24Viewer_once");
    if (once && GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HWND other = FindWindowW(L"GBC24Viewer", nullptr)) PostMessageW(other, WM_APP + 20, 0, 0);
        return 0;
    }
    dpiAware();
    timeBeginPeriod(1);
    InitializeCriticalSection(&g_lock);
    InitializeCriticalSection(&g_logLock);
    SetUnhandledExceptionFilter(crashFilter);
    loadSettings();
    g_set.mode = 0; // 起動したときはいつも通常モード (前回配信モードで終わっていても)
    dataDirInit();
    logPurge();
    loadNames();
    statsLoad();
    recsLoad();
    g_readRate = g_set.c.readRate;
    if (g_set.c.devFixed) g_devWanted = g_set.c.devId; // 次からも同じ 1 台
    g_pauseOnOther = g_set.c.pauseOnOther;
    if (cmd && wcsstr(cmd, L"--demo-trackball")) { g_demo = true; g_demoTrackball = true; }
    else if (cmd && wcsstr(cmd, L"--demo")) g_demo = true;
    // 画面写真用の切り替え (説明書には載せない)
    if (cmd && wcsstr(cmd, L"--stream")) g_set.mode = 1;
    if (cmd && wcsstr(cmd, L"--normal")) g_set.mode = 0;
    for (int i = 0; i < 3; i++) {
        wchar_t k[16];
        swprintf(k, 16, L"--arr=%d", i);
        if (cmd && wcsstr(cmd, k)) g_set.ms[0].arr = g_set.ms[1].arr = i;
    }
    if (cmd && wcsstr(cmd, L"--hideall")) M().hideAll = true;
    if (cmd && wcsstr(cmd, L"--history")) g_set.ms[1].history = true;

    GdiplusStartupInput gsi;
    ULONG_PTR           token;
    GdiplusStartup(&token, &gsi, nullptr);
    if (!tx::init(inst)) MessageBoxW(nullptr, L"フォントを読み込めませんでした。", L"GBC24 Viewer", MB_ICONWARNING);

    WNDCLASSW wc = {};
    wc.lpfnWndProc = wndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(IDI_APP));
    wc.lpszClassName = L"GBC24Viewer";
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowExW(exStyleFor(g_set.mode), wc.lpszClassName, L"GBC24 Viewer", styleFor(g_set.mode), CW_USEDEFAULT, CW_USEDEFAULT, 800,
                                600, nullptr, nullptr, inst, nullptr);
    if (!hwnd) return 1;
    g_hwnd = hwnd;
    g_taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    trayAdd(hwnd, inst);
    if (!g_brokenFiles.empty()) { // 壊れていて読めなかったファイルを知らせる (クリックでデータのフォルダを開く)
        wstring list;
        for (auto &f : g_brokenFiles) list += (list.empty() ? L"" : L"・") + f;
        notify(L"読めないファイルがありました", list + L" を .bak を付けて残し、初めからにしました。クリックでフォルダを開きます");
        g_brokenNotice = true;
    }
    applyMode(hwnd);
    // Windows の起動時に自動で起動したときは、前回の終わり方に合わせる (トレイに入れたまま終了していればトレイから)
    bool startHidden = cmd && wcsstr(cmd, L"--autostart") && g_set.hiddenToTray;
    if (!startHidden) ShowWindow(hwnd, streamMode() ? SW_SHOWNOACTIVATE : show);
    if (!registerHotkeys(hwnd)) {
        wstring t;
        for (int i = 0; i < 4; i++)
            if (g_hkFail & (1u << i)) t += (t.empty() ? L"" : L"、") + hkText(i);
        logError(L"ホットキーを登録できませんでした (" + t + L")");
        notify(L"GBC24 Viewer：ホットキーを登録できませんでした", L"ほかのアプリが同じ組み合わせ（" + t + L"）を使っています。設定の「メニューとホットキー」で変えられます。");
    }
    fixAutostart();
    g_obsBalloon = obsBalloon;
    if (g_set.c.obsOn) obs::start(g_set.c.obsPort);
    if (!g_set.guideHidden && !(cmd && (wcsstr(cmd, L"--autostart") || wcsstr(cmd, L"--settings=") || wcsstr(cmd, L"--no-guide")))) showGuide();
    if (cmd && wcsstr(cmd, L"--guide")) showGuide();
#ifdef GBC24_TEST // 試験・画面写真用。配る EXE には入れない
    if (cmd && wcsstr(cmd, L"--choose-test")) { // 画面写真用: 選ぶ画面
        g_devs = {{L"a", L"USB\\VID_1\\5&1&0&3", L"Vial・ジョイスティック・RP2040・USB ポート 3"}, {L"b", L"USB\\VID_1\\5&1&0&4", L"QMK・トラックボール・RP2040・USB ポート 4"}};
        showChooser();
    }
#endif

    for (int i = 9; i >= 0; i--) { // 画面写真用 (説明書には載せない)
        wchar_t k[24];
        swprintf(k, 24, L"--settings=%d", i);
        if (cmd && wcsstr(cmd, k)) openSettings(i);
    }
    if (cmd && wcsstr(cmd, L"--jis")) g_set.c.symLayout = 1;
    if (cmd && wcsstr(cmd, L"--find=")) { g_findQuery = wcsstr(cmd, L"--find=") + 7; if (size_t sp = g_findQuery.find(L' '); sp != wstring::npos) g_findQuery.resize(sp); bandOpen(1); }
    if (cmd && wcsstr(cmd, L"--band-stats")) bandOpen(2);
    if (cmd && wcsstr(cmd, L"--band-rec")) showRecord(0);
    HANDLE th = CreateThread(nullptr, 0, worker, nullptr, 0, nullptr);
#ifdef GBC24_TEST // 試験・画面写真用。配る EXE には入れない
    if (cmd && wcsstr(cmd, L"--pack-test")) { // 試験用: 設定をまとめて書き、読み戻して調べる
        Sleep(800);
        std::string d = packSettings(true);
        writeFileAtomic((wstring(g_dataDir) + L"\\pack_test.gbc24viewer").c_str(), d);
        std::vector<ZipEntry> es;
        bool        hd;
        std::string bo;
        wstring     why = checkPack(d, es, hd, bo);
        logError(L"pack-test: " + (why.empty() ? L"OK " + std::to_wstring(es.size()) + L" 個" + (hd ? L"（記録と集計あり）" : L"") : why));
    }
#endif
#ifdef GBC24_TEST // 試験・画面写真用。配る EXE には入れない
    if (cmd && wcsstr(cmd, L"--apply-test")) { // 試験用: まとめたものを読み込む (確認なし)
        Sleep(800);
        std::string d;
        std::vector<ZipEntry> es;
        bool        hd;
        std::string bo;
        readBytes((wstring(g_dataDir) + L"\\pack_test.gbc24viewer").c_str(), d);
        wstring why = checkPack(d, es, hd, bo);
        if (why.empty()) applyPack(es, true);
        logError(L"apply-test: " + (why.empty() ? L"OK レイヤー0の名前=" + g_set.c.layerName[0] + L" セット=" + g_sets[g_curSet].name + L" 記録 " + std::to_wstring(g_recs.size()) : why));
    }
#endif
#ifdef GBC24_TEST // 試験・画面写真用。配る EXE には入れない
    if (cmd && wcsstr(cmd, L"--sheet-test")) { // 画面写真用: 早見表をデータのフォルダに書き出す
        Sleep(1500);
        sheetWrite(wstring(g_dataDir) + L"\\sheet_test.pdf", true);
        sheetWrite(wstring(g_dataDir) + L"\\sheet_test.png", false);
    }
#endif
    MSG    msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    g_quit = true;
    WaitForSingleObject(th, 2000);
    GdiplusShutdown(token);
    return 0;
}
