package jp.gbc24.viewer;

import static jp.gbc24.viewer.Proto.COLS;
import static jp.gbc24.viewer.Proto.MAX_LAYERS;
import static jp.gbc24.viewer.Proto.ROWS;

/** 通信スレッドと画面で分け合うデータ (PC 版 comm.h の Model) */
public final class Model {
    public enum Link {
        DISCONNECTED, // GBC24 が見つからない
        NO_PERMISSION,// 見つかったが USB の許可がない (Android だけ)
        CONNECTING,
        OK,
        LOCKED,       // Vial がロック中
        UNLOCKING,
        UNSUPPORTED,  // 入力表示に対応していないファーム
        TOO_NEW,      // ファームの取り決めがこのアプリより新しい
        OFF,          // 利用者が「切断する」を選んだ
        DEMO,
    }

    public static final int MAX_TD = 32;

    public Link link = Link.DISCONNECTED;
    public boolean isVial;
    public Proto.State st = new Proto.State();
    public Proto.Config cfg = new Proto.Config();
    public Proto.Info info = new Proto.Info();
    public boolean keymapValid;
    public int layerCount = 4;
    public int[][][] keymap = new int[MAX_LAYERS][ROWS][COLS];
    public int[][] enc = new int[MAX_LAYERS][2]; // [レイヤー][0 反時計回り / 1 時計回り]
    public int tdCount;
    public int[][] td = new int[MAX_TD][5];     // 1 回・長押し・2 回・1 回＋長押し・タッピングターム
    public int[] latch = new int[ROWS];         // 前回の描画以降に一度でも押されたキー
    public int dirLatch;
    public int encCwTotal, encCcwTotal;
    public int tbX, tbY;
    public int unlockCounter, unlockMax = 50;
    public int[][] unlockKeys = new int[8][2];
    public int unlockKeyCount;
    public double pollHz;
    public int macroCount, macroLen;
    public byte[] macroBuf = new byte[2048];
    public int seq;

    public Model copy() {
        Model m = new Model();
        m.link = link; m.isVial = isVial;
        m.st = st.copy(); m.cfg = cfg.copy(); m.info = info.copy();
        m.keymapValid = keymapValid; m.layerCount = layerCount;
        for (int l = 0; l < MAX_LAYERS; l++) {
            for (int r = 0; r < ROWS; r++) m.keymap[l][r] = keymap[l][r].clone();
            m.enc[l] = enc[l].clone();
        }
        m.tdCount = tdCount;
        for (int i = 0; i < MAX_TD; i++) m.td[i] = td[i].clone();
        m.latch = latch.clone(); m.dirLatch = dirLatch;
        m.encCwTotal = encCwTotal; m.encCcwTotal = encCcwTotal; m.tbX = tbX; m.tbY = tbY;
        m.unlockCounter = unlockCounter; m.unlockMax = unlockMax;
        for (int i = 0; i < 8; i++) m.unlockKeys[i] = unlockKeys[i].clone();
        m.unlockKeyCount = unlockKeyCount; m.pollHz = pollHz;
        m.macroCount = macroCount; m.macroLen = macroLen; m.macroBuf = macroBuf.clone();
        m.seq = seq;
        return m;
    }

    /** タップダンスの中身 */
    public Labels.TdDef tdOf(int kc) {
        Labels.TdDef d = new Labels.TdDef();
        if (kc < 0x5700 || kc > 0x57FF) return d;
        int n = kc & 0xFF;
        if (n >= tdCount) return d;
        for (int i = 0; i < 4; i++) d.act[i] = td[n][i];
        d.valid = true;
        return d;
    }
}
