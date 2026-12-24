// GBC24 Viewer: ファームとの通信内容の解釈 (Windows に依存しない部分)
// 仕様はファーム側 keyboards/gbc/gbc24/gbc24.h の「GBC24 Viewer プロトコル」。
#pragma once
#include <cstdint>
#include <cstring>
#include <string>

namespace gv {

constexpr int ROWS = 5, COLS = 8, MAX_LAYERS = 8;
constexpr uint8_t ID0 = 0x47, ID1 = 0x42;
constexpr uint8_t CMD_STATE = 1, CMD_CONFIG = 2, CMD_INFO = 3;
constexpr uint16_t USB_VID = 0x3938, USB_PID = 0x3234;
constexpr uint16_t RAW_USAGE_PAGE = 0xFF60, RAW_USAGE = 0x61;

inline uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

// 応答の種類
enum class Reply {
    Ok,          // 正しい応答
    Locked,      // Vial がロック中 (状態は読めない)
    Unsupported, // ファームが Viewer に対応していない (0xFF)
    Busy,        // 要求がそのまま返ってきた (Vial のアンロック操作中)
    Bad,         // それ以外 (別のソフトあての応答など)
};

inline Reply classify(const uint8_t *r, uint8_t cmd) {
    if (r[0] == 0xFF) return Reply::Unsupported;
    if (r[0] != ID0 || r[1] != ID1 || r[2] != cmd) return Reply::Bad;
    if (r[3] == 0) return Reply::Busy; // 版が 0 = ファームが何も書いていない
    if (cmd == CMD_STATE && (r[4] & 0x80)) return Reply::Locked;
    return Reply::Ok;
}

enum class Pointing { None, Joystick, Trackball };
inline Pointing pointingOf(uint8_t flags) {
    if (flags & 0x01) return Pointing::Joystick;
    if (flags & 0x02) return Pointing::Trackball;
    return Pointing::None;
}

struct State {
    uint8_t  version = 0;
    Pointing pointing = Pointing::None;
    bool     vialLocked = false;
    uint8_t  matrix[ROWS] = {};
    uint8_t  layerState = 0, defaultLayerState = 0, mods = 0;
    uint8_t  encCw = 0, encCcw = 0;
    uint8_t  tdIndex = 0; // 0 = なし、1 以上 = 番号 + 1
    uint8_t  tdCount = 0;
    bool     tdPressed = false, tdFinished = false;
    // ジョイスティック構成
    uint8_t  joyMode = 0, joyCal = 0, joyDir = 0;
    uint16_t joyRawX = 0, joyRawY = 0;
    // フリック入力 (情報の flick が立っているファームだけ。それ以外は 0 のまま)
    bool     flickAlpha = false;          // 英字 (false = かな)
    uint8_t  flickKey = 0, flickDir = 0;  // 押している行キー + 1 (0 = なし。User 0 が 1) / 倒している方向 (0 なし / 1 上 / 2 右 / 3 下 / 4 左)
    bool     flickTap = false;            // トラックボール構成 (トグル入力だけ)。flickDir は、倒している方向ではなく、いま出した文字の方向
    uint8_t  flickTog = 0;                // ジョイスティック構成のトグル入力: bit0-3 直前に出した行キー + 1 (0 = 次は新しい文字) / bit4-6 その文字の位置 (0 中央 / 1 左 / 2 上 / 3 右 / 4 下)
    // トラックボール構成
    bool     tbScroll = false, tbAmlEnabled = false, tbHaveBall = false;
    uint16_t tbTotalX = 0, tbTotalY = 0;
};

// 行キーの文字の位置 (0 中央 / 1 左 / 2 上 / 3 右 / 4 下) → 倒す方向 (0 なし / 1 上 / 2 右 / 3 下 / 4 左)
inline uint8_t flickPosDir(uint8_t pos) { return pos >= 1 && pos <= 4 ? (uint8_t)(((pos + 2) & 3) + 1) : 0; }

// 入力中の方向 [17] を方向ごとの印にする (bit0 上 / bit1 右 / bit2 下 / bit3 左)。
// 版 2 は方向ごとの印の合計 (斜めは 2 方向。例 ↗ = 3)、版 1 は 0 なし 1 上 2 右 3 下 4 左 の数
inline uint8_t dirMask(uint8_t version, uint8_t d) { return version >= 2 ? (uint8_t)(d & 0x0F) : (d >= 1 && d <= 4 ? (uint8_t)(1 << (d - 1)) : 0); }

inline void parseState(const uint8_t *r, State &s) {
    s = State();
    s.version = r[3];
    s.pointing = pointingOf(r[4]);
    s.vialLocked = (r[4] & 0x80) != 0;
    if (s.vialLocked) return;
    memcpy(s.matrix, r + 5, ROWS);
    s.layerState = r[10];
    s.defaultLayerState = r[11];
    s.mods = r[12];
    s.encCw = r[13];
    s.encCcw = r[14];
    s.tdIndex = r[22];
    s.tdCount = r[23] & 0x3F;
    s.tdPressed = (r[23] & 0x40) != 0;
    s.tdFinished = (r[23] & 0x80) != 0;
    if (s.pointing == Pointing::Joystick) {
        s.joyMode = r[16] & 0x0F;
        s.joyCal = r[16] >> 4;
        s.joyDir = r[17];
        s.joyRawX = le16(r + 18);
        s.joyRawY = le16(r + 20);
        s.flickAlpha = (r[15] & 0x80) != 0;
        s.flickDir = (r[15] >> 4) & 0x07;
        s.flickKey = r[15] & 0x0F;
        s.flickTog = r[24];
    } else if (s.pointing == Pointing::Trackball) {
        s.flickAlpha = (r[15] & 0x80) != 0;
        s.flickDir = flickPosDir((r[15] >> 4) & 0x07);
        s.flickKey = r[15] & 0x0F;
        s.flickTap = true;
        s.tbScroll = (r[16] & 1) != 0;
        s.tbAmlEnabled = (r[16] & 2) != 0;
        s.tbHaveBall = (r[16] & 4) != 0;
        s.tbTotalX = le16(r + 18);
        s.tbTotalY = le16(r + 20);
    }
}

struct Config {
    bool     valid = false;
    uint8_t  version = 0; // プロトコル版 (版 2 から斜め入力)
    Pointing pointing = Pointing::None;
    // ジョイスティック構成
    uint8_t  joyMode = 0, joySpeed = 0, dzDigital = 0, dzMouse = 0, dzAnalog = 0;
    uint8_t  diag = 0, diagTh = 25; // 斜め入力 (0 オフ / 1 角度 / 2 軸別) と斜めしきい値 %。版 2 から
    bool     calSaved = false, calSpanSaved = false;
    uint8_t  calResult = 0;
    uint16_t centerX = 512, centerY = 512;
    uint16_t spanXn = 1, spanXp = 1, spanYn = 1, spanYp = 1;
    // トラックボール構成
    uint8_t  cpi = 0, scrollDiv = 0, scrollSnap = 0;
    bool     tbSaved = false, amlEnabled = false;
    uint8_t  amlLayer = 0;
    uint16_t amlTimeout = 0;
};

inline void parseConfig(const uint8_t *r, Config &c) {
    c = Config();
    c.valid = true;
    c.version = r[3];
    c.pointing = pointingOf(r[4]);
    if (c.pointing == Pointing::Joystick) {
        c.joyMode = r[5];
        c.joySpeed = r[6];
        c.dzDigital = r[7];
        c.dzMouse = r[8];
        c.dzAnalog = r[9];
        c.calSaved = (r[10] & 1) != 0;
        c.calSpanSaved = (r[10] & 2) != 0;
        c.calResult = r[10] >> 4;
        c.centerX = le16(r + 11);
        c.centerY = le16(r + 13);
        c.spanXn = le16(r + 15);
        c.spanXp = le16(r + 17);
        c.spanYn = le16(r + 19);
        c.spanYp = le16(r + 21);
        if (c.version >= 2) { c.diag = r[23]; c.diagTh = r[24]; }
    } else if (c.pointing == Pointing::Trackball) {
        c.cpi = r[5];
        c.scrollDiv = r[6];
        c.scrollSnap = r[7];
        c.tbSaved = (r[8] & 1) != 0;
        c.amlEnabled = r[9] != 0;
        c.amlLayer = r[10];
        c.amlTimeout = le16(r + 11);
    }
}

struct Info {
    bool     valid = false;
    uint8_t  version = 0; // プロトコル版
    Pointing pointing = Pointing::None;
    uint8_t  mcu = 0xFF; // 0 ATmega32U4 / 1 RP2040
    bool     oled = false, tapDance = false, oneShot = false, aml = false;
    bool     flick = false; // フリック入力に対応したファーム (状態の [15] を返す)
    bool     flickTog = false; // トグル入力のキー (QK_KB_31) があるファーム。Vial 版の行キーは、これがあれば 0x7E20 から、なければ 0x7E1F から
    uint8_t  year = 0, month = 0, day = 0, hour = 0, minute = 0;
    // ジョイスティック構成
    uint8_t  speedMin = 1, speedMax = 50, speedStep = 5, speedDefault = 15;
    uint8_t  dzMin[3] = {6, 4, 2}, dzMax[3] = {90, 90, 90}, dzDefault[3] = {54, 24, 12}; // デジタル / マウス / アナログ
    uint8_t  dzStep = 2;
    uint8_t  diagThMin = 10, diagThMax = 50, diagThDefault = 25, diagThStep = 1; // 斜めしきい値 (版 2 から)
    // トラックボール構成
    uint8_t  cpiDefault = 5, cpiMax = 35, sdivDefault = 4, sdivMax = 7;
    uint16_t amlMin = 100, amlMax = 1000, amlDefault = 650;
    uint8_t  amlStep = 50, amlDistance = 3;
};

inline void parseInfo(const uint8_t *r, Info &i) {
    i = Info();
    i.valid = true;
    i.version = r[3];
    i.pointing = pointingOf(r[4]);
    i.mcu = r[5];
    i.oled = (r[6] & 1) != 0;
    i.tapDance = (r[6] & 2) != 0;
    i.oneShot = (r[6] & 4) != 0;
    i.aml = (r[6] & 8) != 0;
    i.flick = (r[6] & 0x10) != 0;
    i.flickTog = (r[6] & 0x20) != 0;
    i.year = r[7]; i.month = r[8]; i.day = r[9]; i.hour = r[10]; i.minute = r[11];
    if (i.pointing == Pointing::Joystick) {
        i.speedMin = r[12]; i.speedMax = r[13]; i.speedStep = r[14]; i.speedDefault = r[15];
        for (int k = 0; k < 3; k++) {
            i.dzMin[k] = r[16 + k * 3];
            i.dzMax[k] = r[17 + k * 3];
            i.dzDefault[k] = r[18 + k * 3];
        }
        i.dzStep = r[25];
        if (i.version >= 2) { i.diagThMin = r[26]; i.diagThMax = r[27]; i.diagThDefault = r[28]; i.diagThStep = r[29]; }
    } else if (i.pointing == Pointing::Trackball) {
        i.cpiDefault = r[12]; i.cpiMax = r[13]; i.sdivDefault = r[14]; i.sdivMax = r[15];
        i.amlMin = le16(r + 16); i.amlMax = le16(r + 18); i.amlDefault = le16(r + 20);
        i.amlStep = r[22]; i.amlDistance = r[23];
    }
}

// スティックの倒し量 (-1.0〜1.0 付近。1.0 で倒し切り)。ファームの joy_norm_axis() と同じ計算。
inline double joyNorm(uint16_t raw, uint16_t center, uint16_t spanNeg, uint16_t spanPos) {
    int delta = (int)raw - (int)center;
    int span = delta < 0 ? spanNeg : spanPos;
    if (span == 0) span = 1;
    double v = (double)delta / span;
    return v < -2 ? -2 : (v > 2 ? 2 : v);
}

// 位置 (行, 列) で今有効なキーコード。QMK と同じく上のレイヤーから探し、透過 (KC_TRNS) は下へ抜ける。
inline uint16_t effectiveKeycode(const uint16_t keymap[][ROWS][COLS], int layerCount, uint8_t layerState, uint8_t defaultLayerState, int row, int col) {
    uint8_t layers = layerState | (defaultLayerState ? defaultLayerState : 1);
    for (int l = layerCount - 1; l >= 0; l--) {
        if (!(layers & (1 << l))) continue;
        uint16_t kc = keymap[l][row][col];
        if (kc != 0x0001) return kc;
    }
    return 0x0001;
}

// 今いちばん上で有効なレイヤー番号
inline int highestLayer(uint8_t layerState, uint8_t defaultLayerState) {
    uint8_t layers = layerState | (defaultLayerState ? defaultLayerState : 1);
    for (int l = 7; l >= 0; l--)
        if (layers & (1 << l)) return l;
    return 0;
}

} // namespace gv
