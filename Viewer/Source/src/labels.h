// GBC24 Viewer: キーコード → キーの上に書く文字 (仕様書「表示の規則」)
#pragma once
#include <cstdint>
#include <string>
#include <vector>

using std::wstring;

// キーの上の文字。top = 上に小さく (修飾キー)、main = 大きく、sub = 下に小さく
struct Lbl {
    std::vector<wstring> top, main, sub;
    enum Kind { Normal, None, Trans } kind = Normal;   // None = 未設定 (何もしない)、Trans = 透過
    bool td = false;                                  // タップダンス (上の縁に TD の印)
    bool alias = false;                               // main が別名称 (改行がなければ、大きく書けるときだけ 2 行に折る)
};

extern bool g_labelsJis;                               // 記号キーを JIS の刻印で出す

struct TdDef { uint16_t act[4]; bool valid; };         // 1 回・長押し・2 回・1 回＋長押し

wstring basicName(uint16_t kc);                        // 1 行の短い名前 (修飾キー＋キーは「Ctrl+Z」)
wstring keyText(uint16_t kc);                          // 1 行で表す名前 (タップダンスの札などに使う)
Lbl     keyLabel(uint16_t kc, const TdDef *td);        // キーの上に書く形
wstring modWords(uint8_t m5, const wchar_t *sep);
wstring qmkName(uint16_t kc);                         // QMK の名前 (KC_Z など)。表にないときは空      // 5 ビットの修飾 (bit4 = 右側) を「Ctrl+Shift」の形に
