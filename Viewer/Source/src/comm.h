// GBC24 Viewer: GBC24 との通信 (Raw HID・VIA・Vial・Viewer の独自コマンド) と、共有データ
#pragma once
#include <windows.h>
#include <setupapi.h>
extern "C" {
#include <hidsdi.h>
#include <hidpi.h>
}
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>
#include "proto.h"

using namespace gv;

constexpr int VIEWER_PROTO = 2;   // この EXE が読める取り決めの版 (ファームの GBC24_VIEWER_VERSION)。版 1・版 2 の両方を読む
constexpr int MAX_TD = 32;

enum class Link {
    Disconnected, // GBC24 が見つからない
    Connecting,   // 見つかって読み取り中
    Ok,
    Locked,       // Vial がロック中
    Unlocking,    // Vial のアンロック中
    Unsupported,  // 入力表示に対応していないファーム
    TooNew,       // ファームの取り決めがこの EXE より新しい
    Off,          // 利用者が「切断する」を選んだ
    Demo,
};

struct Model {
    Link     link = Link::Disconnected;
    bool     isVial = false;
    State    st;
    Config   cfg;
    Info     info;
    bool     keymapValid = false;
    int      layerCount = 4;
    uint16_t keymap[MAX_LAYERS][ROWS][COLS] = {};
    uint16_t enc[MAX_LAYERS][2] = {}; // [レイヤー][0 反時計回り / 1 時計回り]
    int      tdCount = 0;
    uint16_t td[MAX_TD][5] = {};      // 1 回・長押し・2 回・1 回＋長押し・タッピングターム
    uint8_t  latch[ROWS] = {};        // 前回の描画以降に一度でも押されたキー
    uint8_t  dirLatch = 0;
    int      encCwTotal = 0, encCcwTotal = 0;
    int      tbX = 0, tbY = 0;
    int      unlockCounter = 0, unlockMax = 50;
    uint8_t  unlockKeys[8][2] = {};
    int      unlockKeyCount = 0;
    double   pollHz = 0;
    unsigned keymapGen = 0;           // 割り当てを読み直すたびに増える (過去のマッピングの自動の記録に使う)
    int      macroCount = 0, macroLen = 0;
    uint8_t  macroBuf[2048] = {};     // マクロの中身 (VIA の形。0x00 で区切る)
    unsigned seq = 0;                 // 表示に関わる値が変わるたびに増える (描き直すかどうかの判断に使う)
};

extern CRITICAL_SECTION g_lock;
extern Model            g_model;
extern volatile bool    g_quit, g_reqUnlock, g_reqReload, g_demo, g_demoTrackball, g_manualOff, g_demoVial;
extern volatile int     g_readRate; // 読み取りの頻度 0 高 / 1 中 / 2 低
extern uint32_t         g_press[42];  // 押した回数の通算 (段*8+列、40 左回転、41 右回転)。g_lock の中で読む

DWORD WINAPI worker(LPVOID);
void         logError(const wchar_t *what); // エラーのログ (main.cpp)

// 複数台 (仕様書「複数台」)
#include <string>
struct DevInfo {
    std::wstring path, id, label; // id: USB の親デバイスのインスタンス ID (つなぐポートで変わる)。label: 「Vial・ジョイスティック・USB ポート 3」
};
extern std::vector<DevInfo> g_devs;          // 見つかった GBC24 (g_lock の中で読む)
extern std::wstring         g_devWanted;     // 表示する 1 台の id (空 = まだ選んでいない)。g_lock の中で読み書き
extern std::wstring         g_devCurrent;    // 今つないでいる 1 台の id
extern volatile bool        g_chooseNeeded;  // 選ぶ画面を出してほしい (通信側 → 画面側)
extern volatile bool        g_chooseWait;    // 「待つ」を選んだ (選んだ 1 台が戻るまで聞かない)
extern volatile bool        g_reqChoose;     // 設定から「選び直す」
extern volatile bool        g_pausedByOther; // ほかのアプリの通信を見つけて一時停止した
extern volatile bool        g_pauseOnOther;  // 設定「ほかのアプリの通信を検知したら一時停止」
