// GBC24 Viewer: キーコード → キーの上に書く文字
#include "labels.h"
#include <cwchar>
#include "keynames.h"

static wstring num(int v) { return std::to_wstring(v); }
static wstring hex4(uint16_t kc) {
    wchar_t b[16];
    swprintf(b, 16, L"%04X", kc);
    return b;
}

// 日本語の名前を用意したキー (大きく出し、元の名前を下に小さく添える)
struct Jp { uint16_t code; const wchar_t *jp; const wchar_t *orig; };
static const Jp JP[] = {
    {0x00A5, L"電源", L"PWR"}, {0x00A6, L"スリープ", L"SLEP"}, {0x00A7, L"復帰", L"WAKE"},
    {0x00A8, L"消音", L"Mute"}, {0x00A9, L"音量＋", L"Vol+"}, {0x00AA, L"音量－", L"Vol-"},
    {0x00AB, L"次の曲", L"Next"}, {0x00AC, L"前の曲", L"Prev"}, {0x00AD, L"停止", L"Stop"}, {0x00AE, L"再生", L"Play"},
    {0x00AF, L"メディア", L"MSEL"}, {0x00B0, L"取り出し", L"Eject"}, {0x00B1, L"メール", L"Mail"}, {0x00B2, L"電卓", L"Calc"},
    {0x00B3, L"PC", L"MyComp"}, {0x00B4, L"検索", L"WSCH"}, {0x00B5, L"ホーム", L"WHOM"}, {0x00B6, L"戻る", L"WBAK"},
    {0x00B7, L"進む", L"WFWD"}, {0x00B8, L"中止", L"WSTP"}, {0x00B9, L"再読込", L"WREF"}, {0x00BA, L"お気に入り", L"WFAV"},
    {0x00BB, L"早送り", L"MFFD"}, {0x00BC, L"巻き戻し", L"MRWD"}, {0x00BD, L"明るく", L"Bri+"}, {0x00BE, L"暗く", L"Bri-"},
    {0x00CD, L"マウス↑", L"MS_UP"}, {0x00CE, L"マウス↓", L"MS_DOWN"}, {0x00CF, L"マウス←", L"MS_LEFT"}, {0x00D0, L"マウス→", L"MS_RGHT"},
    {0x00D1, L"左クリック", L"BTN1"}, {0x00D2, L"右クリック", L"BTN2"}, {0x00D3, L"中クリック", L"BTN3"},
    {0x00D4, L"ボタン4", L"BTN4"}, {0x00D5, L"ボタン5", L"BTN5"}, {0x00D6, L"ボタン6", L"BTN6"}, {0x00D7, L"ボタン7", L"BTN7"}, {0x00D8, L"ボタン8", L"BTN8"},
    {0x00D9, L"ホイール↑", L"WH_U"}, {0x00DA, L"ホイール↓", L"WH_D"}, {0x00DB, L"ホイール←", L"WH_L"}, {0x00DC, L"ホイール→", L"WH_R"},
    {0x00DD, L"加速 0", L"ACL0"}, {0x00DE, L"加速 1", L"ACL1"}, {0x00DF, L"加速 2", L"ACL2"},
    // キーボードそのものの操作: 何が起きるかの言葉
    {0x7C00, L"書き込み\nモード", L"Boot"}, {0x7C01, L"再起動", L"Reboot"}, {0x7C03, L"設定の消去", L"EEClr"},
};

// GBC24 独自のキー (QK_KB_0〜31。vial.json の customKeycodes と同じ並び)。「\n」はキーの上で 2 行に分ける所 (「 \n」は 1 行で書くときに空白を残す)
static const Jp CUSTOM[] = {
    {0, L"ボール\n初期化", L"Ball Rst"}, {1, L"設定保存", L"Ball Save"}, {2, L"CPI +100", L"CPI+100"}, {3, L"CPI -100", L"CPI-100"},
    {4, L"CPI +1000", L"CPI+1k"}, {5, L"CPI -1000", L"CPI-1k"}, {6, L"スクロール\n切替", L"Scrl TO"}, {7, L"押す間\nスクロール", L"Scrl MO"},
    {8, L"スクロール\n遅く", L"Scrl Div+"}, {9, L"スクロール\n速く", L"Scrl Div-"}, {10, L"自動マウス\n切替", L"AML TO"},
    {11, L"自動マウス \n+50", L"AML+50"}, {12, L"自動マウス \n-50", L"AML-50"}, {13, L"スナップ縦", L"Snap Vert"},
    {14, L"スナップ横", L"Snap Horz"}, {15, L"スナップ\nなし", L"Snap Free"}, {16, L"スティック \nデジタル", L"Joy Digi"},
    {17, L"スティック \nマウス", L"Joy Mous"}, {18, L"スティック \nアナログ", L"Joy Anlg"}, {19, L"マウス\n速度＋", L"Joy Spd+"},
    {20, L"マウス\n速度－", L"Joy Spd-"}, {21, L"デッド\nゾーン＋", L"Joy DZ+"}, {22, L"デッド\nゾーン－", L"Joy DZ-"},
    {23, L"デッドゾーン\n初期化", L"Joy DZRst"}, {24, L"設定を表示", L"Config Show"}, {25, L"キャリブ\nレーション", L"Joy Calib"},
    {26, L"斜め入力\n切替", L"Joy Diag"}, {27, L"斜め\nしきい値＋", L"Joy T+"}, {28, L"斜め\nしきい値－", L"Joy T-"}, {29, L"斜めしきい値\n初期化", L"Joy TRst"},
    {30, L"かな⇔英字", L"Flick あa"}, {31, L"トグル入力\n切替", L"Flick Tog"},
};

static const Jp *findJp(uint16_t kc) {
    for (const auto &e : JP)
        if (e.code == kc) return &e;
    return nullptr;
}

bool g_labelsJis = false;

// JIS 配列のときの記号キーの刻印 (KC_QUOT は「:」など、US と位置が同じで刻印が違うもの)
static const wchar_t *jisName(uint16_t kc) {
    switch (kc) {
        case 0x2E: return L"^";
        case 0x2F: return L"@";
        case 0x30: return L"[";
        case 0x31: return L"]";
        case 0x32: return L"]";
        case 0x34: return L":";
        case 0x35: return L"半角/全角";
        case 0x87: return L"\\";
        case 0x88: return L"かな";
        case 0x89: return L"¥";
        case 0x8A: return L"変換";
        case 0x8B: return L"無変換";
    }
    return nullptr;
}

wstring basicName(uint16_t kc) {
    if (g_labelsJis)
        if (const wchar_t *j = jisName(kc)) return j;
    if (const Jp *j = findJp(kc)) return j->jp;
    for (const auto &e : KEYNAMES)
        if (e.code == kc) return e.label;
    return hex4(kc);
}

wstring modWords(uint8_t m5, const wchar_t *sep) {
    wstring s;
    static const wchar_t *const N[4] = {L"Ctrl", L"Shift", L"Alt", L"GUI"};
    bool right = (m5 & 0x10) != 0;
    for (int i = 0; i < 4; i++)
        if (m5 & (1 << i)) {
            if (!s.empty()) s += sep;
            if (right) s += L"右";
            s += N[i];
        }
    return s;
}
static std::vector<wstring> modList(uint8_t m5) {
    std::vector<wstring> v;
    static const wchar_t *const N[4] = {L"Ctrl", L"Shift", L"Alt", L"GUI"};
    for (int i = 0; i < 4; i++)
        if (m5 & (1 << i)) v.push_back(wstring((m5 & 0x10) ? L"右" : L"") + N[i]);
    return v;
}
static wstring joinPlus(const std::vector<wstring> &v) {
    wstring s;
    for (size_t i = 0; i < v.size(); i++) s += (i ? L"+" : L"") + v[i];
    return s;
}

wstring keyText(uint16_t kc) {
    if (kc == 0x0000) return L"なし";
    if (kc == 0x0001) return L"透過";
    if (kc <= 0x00FF) return basicName(kc);
    if (kc <= 0x1FFF) return modWords((kc >> 8) & 0x1F, L"+") + L"+" + basicName(kc & 0xFF);
    Lbl l = keyLabel(kc, nullptr);
    wstring s;
    for (auto &t : l.top) s += t + L"+";
    return s + lineText(l);
}
wstring lineText(const Lbl &l) {
    if (!l.line.empty()) return l.line;
    wstring s;
    for (auto &t : l.main) s += t;
    return s;
}
std::vector<wstring> nameLines(uint16_t kc) {
    Lbl l = keyLabel(kc, nullptr);
    return l.kind != Lbl::Normal || !l.top.empty() ? std::vector<wstring>{keyText(kc)} : l.main;
}

Lbl keyLabel(uint16_t kc, const TdDef *td) {
    Lbl l;
    auto one = [&](const wstring &m, const wstring &sub = L"") {
        l.main.clear(); // 「\n」で 2 行に分ける (1 行で出す所 (lineText) はつなげて読む)
        l.line.clear();
        size_t a = 0, b;
        while ((b = m.find(L'\n', a)) != wstring::npos) {
            wstring t = m.substr(a, b - a);
            l.line += t;
            if (!t.empty() && t.back() == L' ') t.pop_back();
            l.main.push_back(t);
            a = b + 1;
        }
        l.main.push_back(m.substr(a));
        l.line = a ? l.line + m.substr(a) : L"";
        if (!sub.empty()) l.sub = {sub};
    };
    // レイヤーのキー: キーの上は「L1」、1 行で書くときは「レイヤー1」
    auto layer = [&](int n, const wstring &sub) { one(L"L" + num(n), sub); l.line = L"レイヤー" + num(n); };
    if (kc == 0x0000) { l.kind = Lbl::None; one(L"なし"); return l; }
    if (kc == 0x0001) { l.kind = Lbl::Trans; return l; }
    if (kc <= 0x00FF) {
        if (const Jp *j = findJp(kc)) one(j->jp, j->orig);
        else one(basicName(kc));
        return l;
    }
    if (kc <= 0x1FFF) { // 修飾キー＋キー: 修飾キーを上に小さく、キー名を大きく
        l.top = {joinPlus(modList((kc >> 8) & 0x1F))};
        l.main = {basicName(kc & 0xFF)};
        return l;
    }
    if (kc <= 0x3FFF) { // Mod-Tap: 押したときを大きく、長押しを下に。押したときが「なし」(長押し専用) は修飾キーを大きく
        if ((kc & 0xFF) == 0) one(modWords((kc >> 8) & 0x1F, L"+"), L"長押し");
        else one(basicName(kc & 0xFF), L"長押し " + modWords((kc >> 8) & 0x1F, L"+")); // 下に「長押し Shift」(上に小さく書く修飾キー＋キーと見分ける)。キーの上では「長押し」を「長」の印で描く (text.cpp)
        return l;
    }
    if (kc <= 0x4FFF) { // Layer-Tap。押したときが「なし」はレイヤーを大きく
        if ((kc & 0xFF) == 0) layer((kc >> 8) & 0xF, L"長押しの間");
        else one(basicName(kc & 0xFF), L"長押し L" + num((kc >> 8) & 0xF)); // 下に「長押し L2」
        return l;
    }
    if (kc >= 0x5000 && kc <= 0x51FF) { layer((kc >> 5) & 0xF, L"押す間＋" + modWords(kc & 0x1F, L"+")); return l; } // LM
    if (kc >= 0x5200 && kc <= 0x521F) { layer(kc & 0x1F, L"へ移動"); return l; }      // TO
    if (kc >= 0x5220 && kc <= 0x523F) { layer(kc & 0x1F, L"押す間"); return l; }      // MO
    if (kc >= 0x5240 && kc <= 0x525F) { layer(kc & 0x1F, L"既定レイヤー"); return l; } // DF
    if (kc >= 0x5260 && kc <= 0x527F) { layer(kc & 0x1F, L"切替"); return l; }        // TG
    if (kc >= 0x5280 && kc <= 0x529F) { layer(kc & 0x1F, L"次の 1 回"); return l; }   // OSL
    if (kc >= 0x52A0 && kc <= 0x52BF) { one(modWords(kc & 0x1F, L"+"), L"次の 1 回"); return l; }      // OSM
    if (kc >= 0x52C0 && kc <= 0x52DF) { layer(kc & 0x1F, L"タップで切替"); return l; } // TT
    if (kc >= 0x5700 && kc <= 0x57FF) { // タップダンス: 1 回の動作を大きく、長押しを下に
        l.td = true;
        if (td && td->valid && td->act[0]) {
            l.main = nameLines(td->act[0]);
            l.line = keyText(td->act[0]);
            if (td->act[1]) { // 下に小さく: 「L1」「Shift」のように短い名前で
                Lbl h = keyLabel(td->act[1], nullptr);
                bool lay = td->act[1] >= 0x5000 && td->act[1] <= 0x529F;
                l.sub = {lay ? h.main[0] : keyText(td->act[1])};
            }
        } else one(L"TD " + num(kc & 0xFF));
        return l;
    }
    if (kc >= 0x7700 && kc <= 0x777F) { one(L"M" + num(kc & 0x7F), L"マクロ"); return l; }
    if (kc >= 0x7C00 && kc <= 0x7DFF) {
        if (const Jp *j = findJp(kc)) one(j->jp, j->orig);
        else one(basicName(kc));
        return l;
    }
    if (kc >= 0x7E00 && kc <= 0x7E3F) {
        int i = kc - 0x7E00;
        if (i < (int)(sizeof(CUSTOM) / sizeof(CUSTOM[0]))) one(CUSTOM[i].jp, CUSTOM[i].orig);
        else one(L"KB " + num(i));
        return l;
    }
    if (kc >= 0x7E40 && kc <= 0x7FFF) { one(L"User " + num(kc - 0x7E40)); return l; }
    for (const auto &e : KEYNAMES)
        if (e.code == kc) { one(e.label); return l; }
    one(hex4(kc)); // まったく知らないものだけ 16 進
    return l;
}

wstring qmkName(uint16_t kc) {
    for (const auto &e : KEYNAMES)
        if (e.code == kc && e.qmk) {
            wstring q = e.qmk;
            if (kc < 0x0100 && q.rfind(L"KC_", 0) != 0) q = L"KC_" + q;
            else if (kc >= 0x7000 && q.rfind(L"QK_", 0) != 0) q = L"QK_" + q;
            return q;
        }
    if (kc >= 0x7700 && kc <= 0x777F) return L"QK_MACRO_" + std::to_wstring(kc - 0x7700);
    if (kc >= 0x5700 && kc <= 0x57FF) return L"TD(" + std::to_wstring(kc & 0xFF) + L")";
    if (kc >= 0x5220 && kc <= 0x523F) return L"MO(" + std::to_wstring(kc & 0x1F) + L")";
    if (kc >= 0x5260 && kc <= 0x527F) return L"TG(" + std::to_wstring(kc & 0x1F) + L")";
    if (kc >= 0x5200 && kc <= 0x521F) return L"TO(" + std::to_wstring(kc & 0x1F) + L")";
    if (kc >= 0x5240 && kc <= 0x525F) return L"DF(" + std::to_wstring(kc & 0x1F) + L")";
    if (kc >= 0x5280 && kc <= 0x529F) return L"OSL(" + std::to_wstring(kc & 0x1F) + L")";
    if (kc >= 0x52C0 && kc <= 0x52DF) return L"TT(" + std::to_wstring(kc & 0x1F) + L")";
    // 5 ビットの修飾 (bit4 = 右側) を MOD_LCTL | MOD_LSFT の形に
    auto modMask = [](uint8_t m) {
        static const wchar_t *N[4] = {L"CTL", L"SFT", L"ALT", L"GUI"};
        wstring s;
        for (int i = 0; i < 4; i++)
            if (m & (1 << i)) s += (s.empty() ? L"" : L" | ") + wstring(L"MOD_") + ((m & 0x10) ? L"R" : L"L") + N[i];
        return s;
    };
    if (kc >= 0x52A0 && kc <= 0x52BF) { uint8_t m = kc & 0x1F; return (m & 0xF) ? L"OSM(" + modMask(m) + L")" : L""; } // 1 回だけの修飾キー
    if (kc >= 0x4000 && kc <= 0x4FFF) { // 長押しでレイヤー: LT(2, KC_X)
        wstring base = qmkName(kc & 0xFF);
        return base.empty() ? L"" : L"LT(" + std::to_wstring((kc >> 8) & 0xF) + L", " + base + L")";
    }
    if (kc >= 0x2000 && kc <= 0x3FFF) { // 長押しで修飾キー: 1 つなら LSFT_T(KC_A)、2 つ以上なら MT(MOD_LCTL | MOD_LSFT, KC_A)
        wstring base = qmkName(kc & 0xFF);
        uint8_t m = (kc >> 8) & 0x1F;
        if (base.empty() || !(m & 0xF)) return L"";
        static const wchar_t *N[4] = {L"CTL", L"SFT", L"ALT", L"GUI"};
        int n = 0, one = 0;
        for (int i = 0; i < 4; i++) if (m & (1 << i)) { n++; one = i; }
        if (n == 1) return wstring((m & 0x10) ? L"R" : L"L") + N[one] + L"_T(" + base + L")";
        return L"MT(" + modMask(m) + L", " + base + L")";
    }
    if (kc >= 0x7E00 && kc <= 0x7E3F) return L"QK_KB_" + std::to_wstring(kc - 0x7E00); // キーボードの独自のキー
    if (kc >= 0x7E40 && kc <= 0x7FFF) return L"QK_USER_" + std::to_wstring(kc - 0x7E40);
    if (kc >= 0x0100 && kc <= 0x1FFF) { // 修飾キー＋キー: LCTL(KC_Z) の形
        wstring base = qmkName(kc & 0xFF);
        if (base.empty()) return L"";
        static const wchar_t *L4[4] = {L"LCTL", L"LSFT", L"LALT", L"LGUI"}, *R4[4] = {L"RCTL", L"RSFT", L"RALT", L"RGUI"};
        uint8_t m = (kc >> 8) & 0x1F;
        wstring s = base;
        for (int i = 3; i >= 0; i--)
            if (m & (1 << i)) s = wstring((m & 0x10) ? R4[i] : L4[i]) + L"(" + s + L")";
        return s;
    }
    return L"";
}

// ============================================================ フリック入力 (行キーは User 0〜11。ファームの flick_sym・flick_out と同じ並び)

static const wchar_t *const FLICK_ROW[2][FLICK_COUNT] = {
    {L"あ", L"か", L"さ", L"た", L"な", L"は", L"ま", L"や", L"ら", L"゛゜小", L"わ", L"、。?!"},
    {L"@-_/", L"ABC", L"DEF", L"GHI", L"JKL", L"MNO", L"PQRS", L"TUV", L"WXYZ", L"a⇔A", L"'\":;", L".,?!"},
};
// 倒さない / 左 / 上 / 右 / 下 の順。"" はその方向に何もない。nullptr の行 (゛゜小 / a⇔A) は倒す文字がない
static const wchar_t *const FLICK_CHAR[2][FLICK_COUNT][5] = {
    {{L"あ", L"い", L"う", L"え", L"お"}, {L"か", L"き", L"く", L"け", L"こ"}, {L"さ", L"し", L"す", L"せ", L"そ"}, {L"た", L"ち", L"つ", L"て", L"と"},
     {L"な", L"に", L"ぬ", L"ね", L"の"}, {L"は", L"ひ", L"ふ", L"へ", L"ほ"}, {L"ま", L"み", L"む", L"め", L"も"}, {L"や", L"（", L"ゆ", L"）", L"よ"},
     {L"ら", L"り", L"る", L"れ", L"ろ"}, {nullptr, nullptr, nullptr, nullptr, nullptr}, {L"わ", L"を", L"ん", L"ー", L"〜"}, {L"、", L"。", L"？", L"！", L"…"}},
    {{L"@", L"-", L"_", L"/", L"1"}, {L"A", L"B", L"C", L"", L"2"}, {L"D", L"E", L"F", L"", L"3"}, {L"G", L"H", L"I", L"", L"4"},
     {L"J", L"K", L"L", L"", L"5"}, {L"M", L"N", L"O", L"", L"6"}, {L"P", L"Q", L"R", L"S", L"7"}, {L"T", L"U", L"V", L"", L"8"},
     {L"W", L"X", L"Y", L"Z", L"9"}, {nullptr, nullptr, nullptr, nullptr, nullptr}, {L"'", L"\"", L":", L";", L"0"}, {L".", L",", L"?", L"!", L""}},
};

wstring flickRowName(int i, bool alpha) { return FLICK_ROW[alpha ? 1 : 0][i]; }

// 倒さない・左・上・右・下の 5 文字を flick に入れる (キーの中央と四方に書く)。英字は大文字で書く。
// 押している間 (dir = 0 倒していない / 1 上 / 2 右 / 3 下 / 4 左) は、いま選んでいる文字が何番目かを flickSel に入れ (その文字だけを大きく濃く書く)、
// 倒している方向を flickDir に入れる (その側に三角を描く)。文字がない方向に倒しているときは FLICK_NOSEL (どれも大きくしない。三角も出さない)。
// トグル入力で選んでいるとき (tap) は、倒していないので flickDir は 0 のまま (三角を出さない)。
// 押していない間 (dir = -1) は、flickSel は -1
Lbl flickLabel(int i, bool alpha, int dir, bool tap) {
    Lbl l;
    const wchar_t *const *chars = FLICK_CHAR[alpha ? 1 : 0][i];
    if (!chars[0]) { l.main = {flickRowName(i, alpha)}; return l; } // ゛゜小 / a⇔A
    int  n = dir > 0 ? (dir & 3) + 1 : 0;                           // ファームと同じ並べ替え (上 2 / 右 3 / 下 4 / 左 1)
    bool has = chars[n][0] != 0;
    l.main = {chars[has ? n : 0]};
    l.flick.assign(chars, chars + 5);
    if (dir >= 0) {
        l.flickSel = has ? n : FLICK_NOSEL;
        l.flickDir = has && !tap ? dir : 0;
    }
    return l;
}

// トグル入力で、直前に出した文字の位置 pos (0 中央 / 1 左 / 2 上 / 3 右 / 4 下) の次の文字の位置。
// 文字のない位置と、や行の（ ）は飛ばす (ファームの flick_send と同じ)
int flickNextPos(int i, bool alpha, int pos) {
    const wchar_t *const *chars = FLICK_CHAR[alpha ? 1 : 0][i];
    do { pos = pos >= 4 ? 0 : pos + 1; } while (pos && (!chars[pos][0] || (i == 7 && !alpha && (pos & 1))));
    return pos;
}
