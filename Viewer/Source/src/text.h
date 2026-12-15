// GBC24 Viewer: EXE に入れた Noto Sans JP で文字を測って描く
#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include <algorithm>
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>
#include "labels.h"

namespace tx {
// 描く先を差し替える (早見表の PDF)。設定されている間は、文字も図形も形 (パス) にしてここへ渡す
struct Sink {
    virtual void fill(Gdiplus::GraphicsPath &p, Gdiplus::Color c) = 0;
    virtual void stroke(Gdiplus::GraphicsPath &p, Gdiplus::Color c, float w, bool dash) = 0;
    virtual ~Sink() {}
};
extern Sink *g_sink;
bool  init(HINSTANCE inst);                 // 埋め込んだフォントを読む
float em(const wstring &s, bool bold);      // 文字の大きさ 1px あたりの幅
// x はそろえ方 (align: 0 左 / 1 中央 / 2 右) の基準。cy は字の見た目の中心
void  draw(Gdiplus::Graphics &g, const wstring &s, float x, float cy, float size, Gdiplus::Color c, bool bold = true, int align = 1);
// 1 文字のボタン用: 字の形 (インク) の上下左右を測って、その真ん中を (cx, cy) に合わせて描く
void  drawCentered(Gdiplus::Graphics &g, const wstring &s, float cx, float cy, float size, Gdiplus::Color c, bool bold = true);
// lines が幅 w・高さ h に収まる大きさ (上限 maxpx)
float fit(const std::vector<wstring> &lines, float w, float h, float maxpx, bool bold = true);
// キーの文字 (Lbl) を枠の中に描く。maxpx は 1U のキーの文字の上限
void  label(Gdiplus::Graphics &g, const Lbl &l, float x, float y, float w, float h, float maxpx, Gdiplus::Color c);
// そのラベルがいちばん大きく書けるときの大きさ (ダイヤルの 3 つの札をそろえるのに使う)
float labelMax(const Lbl &l, float w, float h);
}
