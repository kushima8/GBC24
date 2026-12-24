package jp.gbc24.viewer;

import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/** キーコード → キーの上に書く文字 (PC 版 labels.cpp の移植。仕様書「表示の規則」) */
public final class Labels {
    private Labels() {}

    /** キーの上の文字。top = 上に小さく (修飾キー)、main = 大きく、sub = 下に小さく */
    public static final class Lbl {
        public static final int NORMAL = 0, NONE = 1, TRANS = 2;
        public List<String> top = new ArrayList<>(), main = new ArrayList<>(), sub = new ArrayList<>();
        /** main を 1 行で書くときの名前 (キーの上では 2 行に分ける・「L1」と縮めるものだけ。空なら main をつなげる) */
        public String line = "";
        public int kind = NORMAL;
        public boolean td, alias;
        /** フリック入力の行キー: 倒さない・左・上・右・下の 5 文字 (キーの中央と四方に書く)。null なら使わない */
        public String[] flick;
        /** 押している行キーで、いま選んでいる文字が何番目か (その文字だけを大きく濃く書く)。押していなければ -1、文字がない方向なら FLICK_NOSEL */
        public int flickSel = -1;
        /** フリック入力で倒している方向 (1 上 / 2 右 / 3 下 / 4 左。0 = なし) */
        public int flickDir;

        public Lbl copy() {
            Lbl l = new Lbl();
            l.top = new ArrayList<>(top); l.main = new ArrayList<>(main); l.sub = new ArrayList<>(sub); l.line = line;
            l.kind = kind; l.td = td; l.alias = alias; l.flick = flick; l.flickSel = flickSel; l.flickDir = flickDir;
            return l;
        }
    }

    /** タップダンスの中身: 1 回・長押し・2 回・1 回＋長押し */
    public static final class TdDef {
        public int[] act = new int[4];
        public boolean valid;
    }

    /** 記号キーを JIS の刻印で出す */
    public static volatile boolean jis = false;

    private static final Object[][] JP = {
        {0x00A5, "電源", "PWR"}, {0x00A6, "スリープ", "SLEP"}, {0x00A7, "復帰", "WAKE"},
        {0x00A8, "消音", "Mute"}, {0x00A9, "音量＋", "Vol+"}, {0x00AA, "音量－", "Vol-"},
        {0x00AB, "次の曲", "Next"}, {0x00AC, "前の曲", "Prev"}, {0x00AD, "停止", "Stop"}, {0x00AE, "再生", "Play"},
        {0x00AF, "メディア", "MSEL"}, {0x00B0, "取り出し", "Eject"}, {0x00B1, "メール", "Mail"}, {0x00B2, "電卓", "Calc"},
        {0x00B3, "PC", "MyComp"}, {0x00B4, "検索", "WSCH"}, {0x00B5, "ホーム", "WHOM"}, {0x00B6, "戻る", "WBAK"},
        {0x00B7, "進む", "WFWD"}, {0x00B8, "中止", "WSTP"}, {0x00B9, "再読込", "WREF"}, {0x00BA, "お気に入り", "WFAV"},
        {0x00BB, "早送り", "MFFD"}, {0x00BC, "巻き戻し", "MRWD"}, {0x00BD, "明るく", "Bri+"}, {0x00BE, "暗く", "Bri-"},
        {0x00CD, "マウス↑", "MS_UP"}, {0x00CE, "マウス↓", "MS_DOWN"}, {0x00CF, "マウス←", "MS_LEFT"}, {0x00D0, "マウス→", "MS_RGHT"},
        {0x00D1, "左クリック", "BTN1"}, {0x00D2, "右クリック", "BTN2"}, {0x00D3, "中クリック", "BTN3"},
        {0x00D4, "ボタン4", "BTN4"}, {0x00D5, "ボタン5", "BTN5"}, {0x00D6, "ボタン6", "BTN6"}, {0x00D7, "ボタン7", "BTN7"}, {0x00D8, "ボタン8", "BTN8"},
        {0x00D9, "ホイール↑", "WH_U"}, {0x00DA, "ホイール↓", "WH_D"}, {0x00DB, "ホイール←", "WH_L"}, {0x00DC, "ホイール→", "WH_R"},
        {0x00DD, "加速 0", "ACL0"}, {0x00DE, "加速 1", "ACL1"}, {0x00DF, "加速 2", "ACL2"},
        {0x7C00, "書き込み\nモード", "Boot"}, {0x7C01, "再起動", "Reboot"}, {0x7C03, "設定の消去", "EEClr"},
    };

    /** GBC24 独自のキー (QK_KB_0〜29)。「\n」はキーの上で 2 行に分ける所 (「 \n」は 1 行で書くときに空白を残す) */
    private static final String[][] CUSTOM = {
        {"ボール\n初期化", "Ball Rst"}, {"設定保存", "Ball Save"}, {"CPI +100", "CPI+100"}, {"CPI -100", "CPI-100"},
        {"CPI +1000", "CPI+1k"}, {"CPI -1000", "CPI-1k"}, {"スクロール\n切替", "Scrl TO"}, {"押す間\nスクロール", "Scrl MO"},
        {"スクロール\n遅く", "Scrl Div+"}, {"スクロール\n速く", "Scrl Div-"}, {"自動マウス\n切替", "AML TO"}, {"自動マウス \n+50", "AML+50"},
        {"自動マウス \n-50", "AML-50"}, {"スナップ縦", "Snap Vert"}, {"スナップ横", "Snap Horz"}, {"スナップ\nなし", "Snap Free"},
        {"スティック \nデジタル", "Joy Digi"}, {"スティック \nマウス", "Joy Mous"}, {"スティック \nアナログ", "Joy Anlg"}, {"マウス\n速度＋", "Joy Spd+"},
        {"マウス\n速度－", "Joy Spd-"}, {"デッド\nゾーン＋", "Joy DZ+"}, {"デッド\nゾーン－", "Joy DZ-"}, {"デッドゾーン\n初期化", "Joy DZRst"},
        {"設定を表示", "Config Show"}, {"キャリブ\nレーション", "Joy Calib"}, {"斜め入力\n切替", "Joy Diag"}, {"斜め\nしきい値＋", "Joy T+"},
        {"斜め\nしきい値－", "Joy T-"}, {"斜めしきい値\n初期化", "Joy TRst"}, {"かな⇔英字", "Flick あa"},
        {"トグル入力\n切替", "Flick Tog"},
    };

    private static Object[] findJp(int kc) {
        for (Object[] e : JP)
            if ((Integer) e[0] == kc) return e;
        return null;
    }

    private static String jisName(int kc) {
        switch (kc) {
            case 0x2E: return "^";
            case 0x2F: return "@";
            case 0x30: return "[";
            case 0x31: return "]";
            case 0x32: return "]";
            case 0x34: return ":";
            case 0x35: return "半角/全角";
            case 0x87: return "\\";
            case 0x88: return "かな";
            case 0x89: return "¥";
            case 0x8A: return "変換";
            case 0x8B: return "無変換";
            default: return null;
        }
    }

    static String hex4(int kc) { return String.format(Locale.ROOT, "%04X", kc & 0xFFFF); }

    private static int findName(int kc) {
        for (int i = 0; i < KeyNames.CODE.length; i++)
            if (KeyNames.CODE[i] == kc) return i;
        return -1;
    }

    /** 1 行の短い名前 */
    public static String basicName(int kc) {
        if (jis) {
            String j = jisName(kc);
            if (j != null) return j;
        }
        Object[] j = findJp(kc);
        if (j != null) return (String) j[1];
        int i = findName(kc);
        if (i >= 0) return KeyNames.LABEL[i];
        return hex4(kc);
    }

    private static final String[] MODN = {"Ctrl", "Shift", "Alt", "GUI"};

    /** 5 ビットの修飾 (bit4 = 右側) を「Ctrl+Shift」の形に */
    public static String modWords(int m5, String sep) {
        StringBuilder s = new StringBuilder();
        boolean right = (m5 & 0x10) != 0;
        for (int i = 0; i < 4; i++)
            if ((m5 & (1 << i)) != 0) {
                if (s.length() > 0) s.append(sep);
                if (right) s.append("右");
                s.append(MODN[i]);
            }
        return s.toString();
    }

    private static String joinPlusMods(int m5) {
        StringBuilder s = new StringBuilder();
        for (int i = 0; i < 4; i++)
            if ((m5 & (1 << i)) != 0) {
                if (s.length() > 0) s.append("+");
                s.append((m5 & 0x10) != 0 ? "右" : "").append(MODN[i]);
            }
        return s.toString();
    }

    /** 1 行で表す名前 (タップダンスの札などに使う) */
    public static String keyText(int kc) {
        if (kc == 0x0000) return "なし";
        if (kc == 0x0001) return "透過";
        if (kc <= 0x00FF) return basicName(kc);
        if (kc <= 0x1FFF) return modWords((kc >> 8) & 0x1F, "+") + "+" + basicName(kc & 0xFF);
        Lbl l = keyLabel(kc, null);
        StringBuilder s = new StringBuilder();
        for (String t : l.top) s.append(t).append("+");
        return s.append(lineText(l)).toString();
    }

    /** main を 1 行で書く (「レイヤー1」「自動マウス +50」) */
    public static String lineText(Lbl l) {
        if (!l.line.isEmpty()) return l.line;
        StringBuilder s = new StringBuilder();
        for (String t : l.main) s.append(t);
        return s.toString();
    }

    /** キーの上に大きく書く名前 (「L1」、「自動マウス」「+50」)。修飾キー＋キーは 1 行 */
    public static List<String> nameLines(int kc) {
        Lbl l = keyLabel(kc, null);
        if (l.kind == Lbl.NORMAL && l.top.isEmpty()) return l.main;
        List<String> r = new ArrayList<>();
        r.add(keyText(kc));
        return r;
    }

    /** レイヤーのキー: キーの上は「L1」、1 行で書くときは「レイヤー1」 */
    private static void layer(Lbl l, int n, String sub) { one(l, "L" + n, sub); l.line = "レイヤー" + n; }

    private static void one(Lbl l, String m, String sub) {
        l.main.clear();
        for (String part : m.split("\n", -1)) l.main.add(part.endsWith(" ") ? part.substring(0, part.length() - 1) : part);
        l.line = l.main.size() > 1 ? m.replace("\n", "") : "";
        if (sub != null && !sub.isEmpty()) { l.sub.clear(); l.sub.add(sub); }
    }

    // ============================================================ フリック入力 (行キーは User 0〜11。ファームの flick_sym・flick_out と同じ並び)

    public static final int FLICK_FIRST = 0x7E40, FLICK_FIRST_VIAL = 0x7E20, FLICK_FIRST_VIAL_OLD = 0x7E1F, FLICK_COUNT = 12, FLICK_MARK = 9;
    private static final String[][] FLICK_ROW = {
        {"あ", "か", "さ", "た", "な", "は", "ま", "や", "ら", "゛゜小", "わ", "、。?!"},
        {"@-_/", "ABC", "DEF", "GHI", "JKL", "MNO", "PQRS", "TUV", "WXYZ", "a⇔A", "'\":;", ".,?!"},
    };
    /** 倒さない / 左 / 上 / 右 / 下 の順。"" はその方向に何もない。null の行 (゛゜小 / a⇔A) は倒す文字がない */
    private static final String[][][] FLICK_CHAR = {
        {{"あ", "い", "う", "え", "お"}, {"か", "き", "く", "け", "こ"}, {"さ", "し", "す", "せ", "そ"}, {"た", "ち", "つ", "て", "と"},
         {"な", "に", "ぬ", "ね", "の"}, {"は", "ひ", "ふ", "へ", "ほ"}, {"ま", "み", "む", "め", "も"}, {"や", "（", "ゆ", "）", "よ"},
         {"ら", "り", "る", "れ", "ろ"}, null, {"わ", "を", "ん", "ー", "〜"}, {"、", "。", "？", "！", "…"}},
        {{"@", "-", "_", "/", "1"}, {"A", "B", "C", "", "2"}, {"D", "E", "F", "", "3"}, {"G", "H", "I", "", "4"},
         {"J", "K", "L", "", "5"}, {"M", "N", "O", "", "6"}, {"P", "Q", "R", "S", "7"}, {"T", "U", "V", "", "8"},
         {"W", "X", "Y", "Z", "9"}, null, {"'", "\"", ":", ";", "0"}, {".", ",", "?", "!", ""}},
    };

    /** フリック入力の行キーの名前 (i = 0〜11、alpha = 英字か) */
    public static String flickRowName(int i, boolean alpha) { return FLICK_ROW[alpha ? 1 : 0][i]; }

    public static final int FLICK_NOSEL = 5;

    /** フリック入力の行キーに書く形。倒さない・左・上・右・下の 5 文字を flick に入れる (キーの中央と四方に書く)。英字は大文字で書く。
     *  押している間 (dir = 0 倒していない / 1 上 / 2 右 / 3 下 / 4 左) は、いま選んでいる文字が何番目かを flickSel に入れ (その文字だけを大きく濃く書く)、
     *  倒している方向を flickDir に入れる (その側に三角を描く)。文字がない方向に倒しているときは FLICK_NOSEL (どれも大きくしない。三角も出さない)。
     *  トグル入力で選んでいるとき (tap) は、倒していないので flickDir は 0 のまま (三角を出さない)。
     *  押していない間 (dir = -1) は、flickSel は -1 */
    public static Lbl flickLabel(int i, boolean alpha, int dir, boolean tap) {
        Lbl l = new Lbl();
        String[] chars = FLICK_CHAR[alpha ? 1 : 0][i];
        if (chars == null) { one(l, flickRowName(i, alpha), null); return l; } // ゛゜小 / a⇔A
        int n = dir > 0 ? (dir & 3) + 1 : 0;                                   // ファームと同じ並べ替え (上 2 / 右 3 / 下 4 / 左 1)
        boolean has = !chars[n].isEmpty();
        one(l, chars[has ? n : 0], null);
        l.flick = chars;
        if (dir >= 0) {
            l.flickSel = has ? n : FLICK_NOSEL;
            l.flickDir = has && !tap ? dir : 0;
        }
        return l;
    }

    /** トグル入力で、直前に出した文字の位置 pos (0 中央 / 1 左 / 2 上 / 3 右 / 4 下) の次の文字の位置。
     *  文字のない位置と、や行の（ ）は飛ばす (ファームの flick_send と同じ) */
    public static int flickNextPos(int i, boolean alpha, int pos) {
        String[] chars = FLICK_CHAR[alpha ? 1 : 0][i];
        do { pos = pos >= 4 ? 0 : pos + 1; } while (pos != 0 && (chars[pos].isEmpty() || (i == 7 && !alpha && (pos & 1) != 0)));
        return pos;
    }

    /** キーの上に書く形 */
    public static Lbl keyLabel(int kc, TdDef td) {
        Lbl l = new Lbl();
        if (kc == 0x0000) { l.kind = Lbl.NONE; one(l, "なし", null); return l; }
        if (kc == 0x0001) { l.kind = Lbl.TRANS; return l; }
        if (kc <= 0x00FF) {
            Object[] j = findJp(kc);
            if (j != null) one(l, (String) j[1], (String) j[2]);
            else one(l, basicName(kc), null);
            return l;
        }
        if (kc <= 0x1FFF) {
            l.top.add(joinPlusMods((kc >> 8) & 0x1F));
            l.main.add(basicName(kc & 0xFF));
            return l;
        }
        if (kc <= 0x3FFF) { // Mod-Tap
            if ((kc & 0xFF) == 0) one(l, modWords((kc >> 8) & 0x1F, "+"), "長押し");
            else one(l, basicName(kc & 0xFF), "長押し " + modWords((kc >> 8) & 0x1F, "+"));
            return l;
        }
        if (kc <= 0x4FFF) { // Layer-Tap
            if ((kc & 0xFF) == 0) layer(l, (kc >> 8) & 0xF, "長押しの間");
            else one(l, basicName(kc & 0xFF), "長押し L" + ((kc >> 8) & 0xF));
            return l;
        }
        if (kc >= 0x5000 && kc <= 0x51FF) { layer(l, (kc >> 5) & 0xF, "押す間＋" + modWords(kc & 0x1F, "+")); return l; }
        if (kc >= 0x5200 && kc <= 0x521F) { layer(l, kc & 0x1F, "へ移動"); return l; }
        if (kc >= 0x5220 && kc <= 0x523F) { layer(l, kc & 0x1F, "押す間"); return l; }
        if (kc >= 0x5240 && kc <= 0x525F) { layer(l, kc & 0x1F, "既定レイヤー"); return l; }
        if (kc >= 0x5260 && kc <= 0x527F) { layer(l, kc & 0x1F, "切替"); return l; }
        if (kc >= 0x5280 && kc <= 0x529F) { layer(l, kc & 0x1F, "次の 1 回"); return l; }
        if (kc >= 0x52A0 && kc <= 0x52BF) { one(l, modWords(kc & 0x1F, "+"), "次の 1 回"); return l; }
        if (kc >= 0x52C0 && kc <= 0x52DF) { layer(l, kc & 0x1F, "タップで切替"); return l; }
        if (kc >= 0x5700 && kc <= 0x57FF) { // タップダンス
            l.td = true;
            if (td != null && td.valid && td.act[0] != 0) {
                l.main = nameLines(td.act[0]);
                l.line = keyText(td.act[0]);
                int h = td.act[1]; // 下に小さく: 「L1」「Shift」のように短い名前で
                if (h != 0) l.sub.add(h >= 0x5000 && h <= 0x529F ? keyLabel(h, null).main.get(0) : keyText(h));
            } else one(l, "TD " + (kc & 0xFF), null);
            return l;
        }
        if (kc >= 0x7700 && kc <= 0x777F) { one(l, "M" + (kc & 0x7F), "マクロ"); return l; }
        if (kc >= 0x7C00 && kc <= 0x7DFF) {
            Object[] j = findJp(kc);
            if (j != null) one(l, (String) j[1], (String) j[2]);
            else one(l, basicName(kc), null);
            return l;
        }
        if (kc >= 0x7E00 && kc <= 0x7E3F) {
            int i = kc - 0x7E00;
            if (i < CUSTOM.length) one(l, CUSTOM[i][0], CUSTOM[i][1]);
            else one(l, "KB " + i, null);
            return l;
        }
        if (kc >= 0x7E40 && kc <= 0x7FFF) { one(l, "User " + (kc - 0x7E40), null); return l; }
        int i = findName(kc);
        if (i >= 0) { one(l, KeyNames.LABEL[i], null); return l; }
        one(l, hex4(kc), null);
        return l;
    }

    private static String modMask(int m) {
        String[] n = {"CTL", "SFT", "ALT", "GUI"};
        StringBuilder s = new StringBuilder();
        for (int i = 0; i < 4; i++)
            if ((m & (1 << i)) != 0) {
                if (s.length() > 0) s.append(" | ");
                s.append("MOD_").append((m & 0x10) != 0 ? "R" : "L").append(n[i]);
            }
        return s.toString();
    }

    /** QMK の名前 (KC_Z など)。表にないときは空 */
    public static String qmkName(int kc) {
        int idx = findName(kc);
        if (idx >= 0 && KeyNames.QMK[idx] != null && !KeyNames.QMK[idx].isEmpty()) {
            String q = KeyNames.QMK[idx];
            if (kc < 0x0100 && !q.startsWith("KC_")) q = "KC_" + q;
            else if (kc >= 0x7000 && !q.startsWith("QK_")) q = "QK_" + q;
            return q;
        }
        if (kc >= 0x7700 && kc <= 0x777F) return "QK_MACRO_" + (kc - 0x7700);
        if (kc >= 0x5700 && kc <= 0x57FF) return "TD(" + (kc & 0xFF) + ")";
        if (kc >= 0x5220 && kc <= 0x523F) return "MO(" + (kc & 0x1F) + ")";
        if (kc >= 0x5260 && kc <= 0x527F) return "TG(" + (kc & 0x1F) + ")";
        if (kc >= 0x5200 && kc <= 0x521F) return "TO(" + (kc & 0x1F) + ")";
        if (kc >= 0x5240 && kc <= 0x525F) return "DF(" + (kc & 0x1F) + ")";
        if (kc >= 0x5280 && kc <= 0x529F) return "OSL(" + (kc & 0x1F) + ")";
        if (kc >= 0x52C0 && kc <= 0x52DF) return "TT(" + (kc & 0x1F) + ")";
        if (kc >= 0x52A0 && kc <= 0x52BF) { int m = kc & 0x1F; return (m & 0xF) != 0 ? "OSM(" + modMask(m) + ")" : ""; }
        if (kc >= 0x4000 && kc <= 0x4FFF) {
            String base = qmkName(kc & 0xFF);
            return base.isEmpty() ? "" : "LT(" + ((kc >> 8) & 0xF) + ", " + base + ")";
        }
        if (kc >= 0x2000 && kc <= 0x3FFF) {
            String base = qmkName(kc & 0xFF);
            int m = (kc >> 8) & 0x1F;
            if (base.isEmpty() || (m & 0xF) == 0) return "";
            String[] n = {"CTL", "SFT", "ALT", "GUI"};
            int cnt = 0, oneI = 0;
            for (int i = 0; i < 4; i++) if ((m & (1 << i)) != 0) { cnt++; oneI = i; }
            if (cnt == 1) return ((m & 0x10) != 0 ? "R" : "L") + n[oneI] + "_T(" + base + ")";
            return "MT(" + modMask(m) + ", " + base + ")";
        }
        if (kc >= 0x7E00 && kc <= 0x7E3F) return "QK_KB_" + (kc - 0x7E00);
        if (kc >= 0x7E40 && kc <= 0x7FFF) return "QK_USER_" + (kc - 0x7E40);
        if (kc >= 0x0100 && kc <= 0x1FFF) {
            String base = qmkName(kc & 0xFF);
            if (base.isEmpty()) return "";
            String[] l4 = {"LCTL", "LSFT", "LALT", "LGUI"}, r4 = {"RCTL", "RSFT", "RALT", "RGUI"};
            int m = (kc >> 8) & 0x1F;
            String s = base;
            for (int i = 3; i >= 0; i--)
                if ((m & (1 << i)) != 0) s = ((m & 0x10) != 0 ? r4[i] : l4[i]) + "(" + s + ")";
            return s;
        }
        return "";
    }

    /** 位置の言葉 (例「1 段目・左から 3 番目」) */
    public static String posText(int r, int c) {
        if (r == 4 && c == 0) return "親指 Del";
        if (r == 4 && c == 1) return "親指 F";
        if (r == 4 && c == 2) return "ダイヤル 押込";
        if (r == 4 && c == 3) return "スティック 押込";
        String[] dirs = {"スティック ↑", "スティック →", "スティック ↓", "スティック ←"};
        Geom.Arr a = Geom.ARR[0];
        for (int i = 0; i < 4; i++)
            if (a.cross[i].r == r && a.cross[i].c == c) return dirs[i];
        List<Float> ys = new ArrayList<>();
        float myY = -1, myX = 0;
        for (Geom.K k : a.keys) {
            if (k.r >= 4) continue;
            boolean found = false;
            for (float y : ys) if (Math.abs(y - k.y) < 0.3f) found = true;
            if (!found) ys.add(k.y);
            if (k.r == r && k.c == c) { myY = k.y; myX = k.x; }
        }
        if (myY < 0) return (r + 1) + " 段目・" + (c + 1) + " 番目";
        int row = 1, col = 1;
        for (float y : ys) if (y < myY - 0.3f) row++;
        for (Geom.K k : a.keys)
            if (k.r < 4 && Math.abs(k.y - myY) < 0.3f && k.x < myX - 0.01f) col++;
        return row + " 段目・左から " + col + " 番目";
    }
}
