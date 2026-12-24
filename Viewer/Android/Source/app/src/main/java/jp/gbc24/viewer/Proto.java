package jp.gbc24.viewer;

/** ファームとの通信内容の解釈 (PC 版 proto.h の移植。仕様はファーム側 gbc24.h の「GBC24 Viewer プロトコル」) */
public final class Proto {
    private Proto() {}

    public static final int ROWS = 5, COLS = 8, MAX_LAYERS = 8;
    public static final int ID0 = 0x47, ID1 = 0x42;
    public static final int CMD_STATE = 1, CMD_CONFIG = 2, CMD_INFO = 3;
    public static final int USB_VID = 0x3938, USB_PID = 0x3234;
    public static final int VIEWER_PROTO = 2; // このアプリが読める取り決めの版

    public enum Reply { OK, LOCKED, UNSUPPORTED, BUSY, BAD }

    public static final int PT_NONE = 0, PT_JOYSTICK = 1, PT_TRACKBALL = 2;

    static int u8(byte[] r, int i) { return r[i] & 0xFF; }
    static int le16(byte[] r, int i) { return (r[i] & 0xFF) | ((r[i + 1] & 0xFF) << 8); }

    public static Reply classify(byte[] r, int cmd) {
        if (u8(r, 0) == 0xFF) return Reply.UNSUPPORTED;
        if (u8(r, 0) != ID0 || u8(r, 1) != ID1 || u8(r, 2) != cmd) return Reply.BAD;
        if (u8(r, 3) == 0) return Reply.BUSY; // 版が 0 = ファームが何も書いていない
        if (cmd == CMD_STATE && (u8(r, 4) & 0x80) != 0) return Reply.LOCKED;
        return Reply.OK;
    }

    public static int pointingOf(int flags) {
        if ((flags & 0x01) != 0) return PT_JOYSTICK;
        if ((flags & 0x02) != 0) return PT_TRACKBALL;
        return PT_NONE;
    }

    /** 入力中の方向を方向ごとの印にする (bit0 上 / bit1 右 / bit2 下 / bit3 左) */
    public static int dirMask(int version, int d) {
        if (version >= 2) return d & 0x0F;
        return (d >= 1 && d <= 4) ? (1 << (d - 1)) : 0;
    }

    public static final class State {
        public int version, pointing;
        public boolean vialLocked;
        public int[] matrix = new int[ROWS];
        public int layerState, defaultLayerState, mods, encCw, encCcw;
        public int tdIndex, tdCount;
        public boolean tdPressed, tdFinished;
        public int joyMode, joyCal, joyDir, joyRawX, joyRawY;
        /** フリック入力 (情報の flick が立っているファームだけ。それ以外は 0 のまま) */
        public boolean flickAlpha;        // 英字 (false = かな)
        public int flickKey, flickDir;    // 押している行キー + 1 (0 = なし。User 0 が 1) / 倒している方向 (0 なし / 1 上 / 2 右 / 3 下 / 4 左)
        public boolean flickTap;          // トラックボール構成 (トグル入力だけ)。flickDir は、倒している方向ではなく、いま出した文字の方向
        public int flickTog;              // ジョイスティック構成のトグル入力: bit0-3 直前に出した行キー + 1 (0 = 次は新しい文字) / bit4-6 その文字の位置 (0 中央 / 1 左 / 2 上 / 3 右 / 4 下)
        public boolean tbScroll, tbAmlEnabled, tbHaveBall;
        public int tbTotalX, tbTotalY;

        public State copy() {
            State s = new State();
            s.version = version; s.pointing = pointing; s.vialLocked = vialLocked;
            s.matrix = matrix.clone();
            s.layerState = layerState; s.defaultLayerState = defaultLayerState; s.mods = mods;
            s.encCw = encCw; s.encCcw = encCcw;
            s.tdIndex = tdIndex; s.tdCount = tdCount; s.tdPressed = tdPressed; s.tdFinished = tdFinished;
            s.joyMode = joyMode; s.joyCal = joyCal; s.joyDir = joyDir; s.joyRawX = joyRawX; s.joyRawY = joyRawY;
            s.flickAlpha = flickAlpha; s.flickKey = flickKey; s.flickDir = flickDir; s.flickTap = flickTap; s.flickTog = flickTog;
            s.tbScroll = tbScroll; s.tbAmlEnabled = tbAmlEnabled; s.tbHaveBall = tbHaveBall;
            s.tbTotalX = tbTotalX; s.tbTotalY = tbTotalY;
            return s;
        }
    }

    /** 行キーの文字の位置 (0 中央 / 1 左 / 2 上 / 3 右 / 4 下) → 倒す方向 (0 なし / 1 上 / 2 右 / 3 下 / 4 左) */
    public static int flickPosDir(int pos) { return pos >= 1 && pos <= 4 ? ((pos + 2) & 3) + 1 : 0; }

    public static State parseState(byte[] r) {
        State s = new State();
        s.version = u8(r, 3);
        s.pointing = pointingOf(u8(r, 4));
        s.vialLocked = (u8(r, 4) & 0x80) != 0;
        if (s.vialLocked) return s;
        for (int i = 0; i < ROWS; i++) s.matrix[i] = u8(r, 5 + i);
        s.layerState = u8(r, 10);
        s.defaultLayerState = u8(r, 11);
        s.mods = u8(r, 12);
        s.encCw = u8(r, 13);
        s.encCcw = u8(r, 14);
        s.tdIndex = u8(r, 22);
        s.tdCount = u8(r, 23) & 0x3F;
        s.tdPressed = (u8(r, 23) & 0x40) != 0;
        s.tdFinished = (u8(r, 23) & 0x80) != 0;
        if (s.pointing == PT_JOYSTICK) {
            s.joyMode = u8(r, 16) & 0x0F;
            s.joyCal = u8(r, 16) >> 4;
            s.joyDir = u8(r, 17);
            s.joyRawX = le16(r, 18);
            s.joyRawY = le16(r, 20);
            s.flickAlpha = (u8(r, 15) & 0x80) != 0;
            s.flickDir = (u8(r, 15) >> 4) & 0x07;
            s.flickKey = u8(r, 15) & 0x0F;
            s.flickTog = u8(r, 24);
        } else if (s.pointing == PT_TRACKBALL) {
            s.flickAlpha = (u8(r, 15) & 0x80) != 0;
            s.flickDir = flickPosDir((u8(r, 15) >> 4) & 0x07);
            s.flickKey = u8(r, 15) & 0x0F;
            s.flickTap = true;
            s.tbScroll = (u8(r, 16) & 1) != 0;
            s.tbAmlEnabled = (u8(r, 16) & 2) != 0;
            s.tbHaveBall = (u8(r, 16) & 4) != 0;
            s.tbTotalX = le16(r, 18);
            s.tbTotalY = le16(r, 20);
        }
        return s;
    }

    public static final class Config {
        public boolean valid;
        public int version, pointing;
        public int joyMode, joySpeed, dzDigital, dzMouse, dzAnalog;
        public int diag, diagTh = 25;
        public boolean calSaved, calSpanSaved;
        public int calResult;
        public int centerX = 512, centerY = 512, spanXn = 1, spanXp = 1, spanYn = 1, spanYp = 1;
        public int cpi, scrollDiv, scrollSnap;
        public boolean tbSaved, amlEnabled;
        public int amlLayer, amlTimeout;

        public Config copy() {
            Config c = new Config();
            c.valid = valid; c.version = version; c.pointing = pointing;
            c.joyMode = joyMode; c.joySpeed = joySpeed; c.dzDigital = dzDigital; c.dzMouse = dzMouse; c.dzAnalog = dzAnalog;
            c.diag = diag; c.diagTh = diagTh; c.calSaved = calSaved; c.calSpanSaved = calSpanSaved; c.calResult = calResult;
            c.centerX = centerX; c.centerY = centerY; c.spanXn = spanXn; c.spanXp = spanXp; c.spanYn = spanYn; c.spanYp = spanYp;
            c.cpi = cpi; c.scrollDiv = scrollDiv; c.scrollSnap = scrollSnap; c.tbSaved = tbSaved; c.amlEnabled = amlEnabled;
            c.amlLayer = amlLayer; c.amlTimeout = amlTimeout;
            return c;
        }
    }

    public static Config parseConfig(byte[] r) {
        Config c = new Config();
        c.valid = true;
        c.version = u8(r, 3);
        c.pointing = pointingOf(u8(r, 4));
        if (c.pointing == PT_JOYSTICK) {
            c.joyMode = u8(r, 5);
            c.joySpeed = u8(r, 6);
            c.dzDigital = u8(r, 7);
            c.dzMouse = u8(r, 8);
            c.dzAnalog = u8(r, 9);
            c.calSaved = (u8(r, 10) & 1) != 0;
            c.calSpanSaved = (u8(r, 10) & 2) != 0;
            c.calResult = u8(r, 10) >> 4;
            c.centerX = le16(r, 11);
            c.centerY = le16(r, 13);
            c.spanXn = le16(r, 15);
            c.spanXp = le16(r, 17);
            c.spanYn = le16(r, 19);
            c.spanYp = le16(r, 21);
            if (c.version >= 2) { c.diag = u8(r, 23); c.diagTh = u8(r, 24); }
        } else if (c.pointing == PT_TRACKBALL) {
            c.cpi = u8(r, 5);
            c.scrollDiv = u8(r, 6);
            c.scrollSnap = u8(r, 7);
            c.tbSaved = (u8(r, 8) & 1) != 0;
            c.amlEnabled = u8(r, 9) != 0;
            c.amlLayer = u8(r, 10);
            c.amlTimeout = le16(r, 11);
        }
        return c;
    }

    public static final class Info {
        public boolean valid;
        public int version, pointing, mcu = 0xFF;
        public boolean oled, tapDance, oneShot, aml;
        public boolean flick; // フリック入力に対応したファーム (状態の [15] を返す)
        public boolean flickTog; // トグル入力のキー (QK_KB_31) があるファーム。Vial 版の行キーは、これがあれば 0x7E20 から、なければ 0x7E1F から
        public int year, month, day, hour, minute;
        public int speedMin = 1, speedMax = 50, speedStep = 5, speedDefault = 15;
        public int[] dzMin = {6, 4, 2}, dzMax = {90, 90, 90}, dzDefault = {54, 24, 12};
        public int dzStep = 2;
        public int diagThMin = 10, diagThMax = 50, diagThDefault = 25, diagThStep = 1;
        public int cpiDefault = 5, cpiMax = 35, sdivDefault = 4, sdivMax = 7;
        public int amlMin = 100, amlMax = 1000, amlDefault = 650, amlStep = 50, amlDistance = 3;

        public Info copy() {
            Info i = new Info();
            i.valid = valid; i.version = version; i.pointing = pointing; i.mcu = mcu;
            i.oled = oled; i.tapDance = tapDance; i.oneShot = oneShot; i.aml = aml;
            i.flick = flick; i.flickTog = flickTog;
            i.year = year; i.month = month; i.day = day; i.hour = hour; i.minute = minute;
            i.speedMin = speedMin; i.speedMax = speedMax; i.speedStep = speedStep; i.speedDefault = speedDefault;
            i.dzMin = dzMin.clone(); i.dzMax = dzMax.clone(); i.dzDefault = dzDefault.clone(); i.dzStep = dzStep;
            i.diagThMin = diagThMin; i.diagThMax = diagThMax; i.diagThDefault = diagThDefault; i.diagThStep = diagThStep;
            i.cpiDefault = cpiDefault; i.cpiMax = cpiMax; i.sdivDefault = sdivDefault; i.sdivMax = sdivMax;
            i.amlMin = amlMin; i.amlMax = amlMax; i.amlDefault = amlDefault; i.amlStep = amlStep; i.amlDistance = amlDistance;
            return i;
        }
    }

    public static Info parseInfo(byte[] r) {
        Info i = new Info();
        i.valid = true;
        i.version = u8(r, 3);
        i.pointing = pointingOf(u8(r, 4));
        i.mcu = u8(r, 5);
        i.oled = (u8(r, 6) & 1) != 0;
        i.tapDance = (u8(r, 6) & 2) != 0;
        i.oneShot = (u8(r, 6) & 4) != 0;
        i.aml = (u8(r, 6) & 8) != 0;
        i.flick = (u8(r, 6) & 0x10) != 0;
        i.flickTog = (u8(r, 6) & 0x20) != 0;
        i.year = u8(r, 7); i.month = u8(r, 8); i.day = u8(r, 9); i.hour = u8(r, 10); i.minute = u8(r, 11);
        if (i.pointing == PT_JOYSTICK) {
            i.speedMin = u8(r, 12); i.speedMax = u8(r, 13); i.speedStep = u8(r, 14); i.speedDefault = u8(r, 15);
            for (int k = 0; k < 3; k++) {
                i.dzMin[k] = u8(r, 16 + k * 3);
                i.dzMax[k] = u8(r, 17 + k * 3);
                i.dzDefault[k] = u8(r, 18 + k * 3);
            }
            i.dzStep = u8(r, 25);
            if (i.version >= 2) { i.diagThMin = u8(r, 26); i.diagThMax = u8(r, 27); i.diagThDefault = u8(r, 28); i.diagThStep = u8(r, 29); }
        } else if (i.pointing == PT_TRACKBALL) {
            i.cpiDefault = u8(r, 12); i.cpiMax = u8(r, 13); i.sdivDefault = u8(r, 14); i.sdivMax = u8(r, 15);
            i.amlMin = le16(r, 16); i.amlMax = le16(r, 18); i.amlDefault = le16(r, 20);
            i.amlStep = u8(r, 22); i.amlDistance = u8(r, 23);
        }
        return i;
    }

    /** スティックの倒し量 (-1.0〜1.0 付近)。ファームの joy_norm_axis() と同じ計算 */
    public static double joyNorm(int raw, int center, int spanNeg, int spanPos) {
        int delta = raw - center;
        int span = delta < 0 ? spanNeg : spanPos;
        if (span == 0) span = 1;
        double v = (double) delta / span;
        return v < -2 ? -2 : (v > 2 ? 2 : v);
    }

    /** 今いちばん上で有効なレイヤー番号 */
    public static int highestLayer(int layerState, int defaultLayerState) {
        int layers = layerState | (defaultLayerState != 0 ? defaultLayerState : 1);
        for (int l = 7; l >= 0; l--)
            if ((layers & (1 << l)) != 0) return l;
        return 0;
    }
}
