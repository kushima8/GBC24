// GBC24 Viewer: キーコード → キーの上に書く文字 (仕様書「表示の規則」)
#pragma once
#include <cstdint>
#include <string>
#include <vector>

using std::wstring;

// キーの上の文字。top = 上に小さく (修飾キー)、main = 大きく、sub = 下に小さく
struct Lbl {
    std::vector<wstring> top, main, sub;
    wstring line;                                     // main を 1 行で書くときの名前 (キーの上では 2 行に分ける・「L1」と縮めるものだけ。空なら main をつなげる)
    enum Kind { Normal, None, Trans } kind = Normal;   // None = 未設定 (何もしない)、Trans = 透過
    bool td = false;                                  // タップダンス (上の縁に TD の印)
    bool alias = false;                               // main が別名称 (改行がなければ、大きく書けるときだけ 2 行に折る)
    std::vector<wstring> flick;                       // フリック入力の行キー: 倒さない・左・上・右・下の 5 文字 (キーの中央と四方に書く)。空なら使わない
    int                  flickSel = -1;               // 押している行キーで、いま選んでいる文字が何番目か (その文字だけを大きく濃く書く)。押していなければ -1、文字がない方向なら FLICK_NOSEL
    int                  flickDir = 0;                // フリック入力で倒している方向 (1 上 / 2 右 / 3 下 / 4 左。0 = なし)
};

extern bool g_labelsJis;                               // 記号キーを JIS の刻印で出す

struct TdDef { uint16_t act[4]; bool valid; };         // 1 回・長押し・2 回・1 回＋長押し

wstring basicName(uint16_t kc);                        // 1 行の短い名前 (修飾キー＋キーは「Ctrl+Z」)
// フリック入力 (行キーは User 0〜11)
constexpr int FLICK_FIRST = 0x7E40, FLICK_FIRST_VIAL = 0x7E20, FLICK_FIRST_VIAL_OLD = 0x7E1F, FLICK_COUNT = 12, FLICK_MARK = 9, FLICK_NOSEL = 5;
wstring flickRowName(int i, bool alpha);               // 行キーの名前 (i = 0〜11、alpha = 英字か)
Lbl     flickLabel(int i, bool alpha, int dir, bool tap = false); // 行キーに書く形 (dir = 押している間の倒している方向 0 なし / 1 上 / 2 右 / 3 下 / 4 左。押していなければ -1。tap = トグル入力で選んでいる)
int     flickNextPos(int i, bool alpha, int pos);      // トグル入力で、次に出る文字の位置
wstring keyText(uint16_t kc);                          // 1 行で表す名前 (タップダンスの札などに使う)
wstring lineText(const Lbl &l);                        // main を 1 行で書く (「レイヤー1」「自動マウス +50」)
std::vector<wstring> nameLines(uint16_t kc);           // キーの上に大きく書く名前 (「L1」、「自動マウス」「+50」)。修飾キー＋キーは 1 行
Lbl     keyLabel(uint16_t kc, const TdDef *td);        // キーの上に書く形
wstring modWords(uint8_t m5, const wchar_t *sep);
wstring qmkName(uint16_t kc);                         // QMK の名前 (KC_Z など)。表にないときは空      // 5 ビットの修飾 (bit4 = 右側) を「Ctrl+Shift」の形に
