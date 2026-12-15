package jp.gbc24.viewer;

import android.hardware.usb.UsbDevice;
import android.os.SystemClock;

import java.io.ByteArrayOutputStream;
import java.util.Arrays;

import static jp.gbc24.viewer.Proto.COLS;
import static jp.gbc24.viewer.Proto.MAX_LAYERS;
import static jp.gbc24.viewer.Proto.ROWS;

/** 通信スレッド (PC 版 comm.cpp の worker の移植) */
final class Worker extends Thread {
    private final Hub hub;
    private final UsbLink usb;
    private volatile boolean quit;
    private final Object wake = new Object();

    Worker(Hub hub) {
        super("GBC24-usb");
        this.hub = hub;
        this.usb = new UsbLink(hub.app, null);
        setDaemon(true);
    }

    void quit() {
        quit = true;
        kick();
    }

    void kick() {
        synchronized (wake) { wake.notifyAll(); }
    }

    private static long now() { return SystemClock.uptimeMillis(); }

    private void sleepMs(long ms) {
        try { Thread.sleep(ms); } catch (InterruptedException ignored) { }
    }

    /** 待つ (kick で早く起きる) */
    private void waitMs(long ms) {
        long end = now() + ms;
        while (!quit && !hub.demo && !hub.manualOff) {
            long left = end - now();
            if (left <= 0) break;
            synchronized (wake) {
                try { wake.wait(Math.min(left, 50)); } catch (InterruptedException ignored) { }
            }
        }
    }

    private void bump() { hub.model.seq++; }

    private void setLink(Model.Link l) {
        boolean ch;
        synchronized (hub.lock) {
            ch = hub.model.link != l;
            if (ch) { hub.model.link = l; bump(); }
        }
        if (ch) hub.notifyChanged();
    }

    // ============================================================ やり取り

    private interface Accept { boolean ok(byte[] r); }

    private boolean xfer(byte[] req, byte[] resp, Accept accept) {
        if (!usb.write(req)) return false;
        for (int tries = 0; tries < 4; tries++) {
            int r = usb.read(resp, 250);
            if (r < 0) return false;
            if (r == 1 && accept.ok(resp)) return true;
        }
        return false;
    }

    private Proto.Reply viewerCmd(int cmd, byte[] resp) {
        byte[] req = new byte[32];
        req[0] = (byte) Proto.ID0; req[1] = (byte) Proto.ID1; req[2] = (byte) cmd;
        if (!xfer(req, resp, r -> Proto.classify(r, cmd) != Proto.Reply.BAD)) return Proto.Reply.BAD;
        return Proto.classify(resp, cmd);
    }

    private boolean viaCmd(byte[] req, byte[] resp) {
        int id = req[0] & 0xFF;
        return xfer(req, resp, r -> (r[0] & 0xFF) == id || (r[0] & 0xFF) == 0xFF) && (resp[0] & 0xFF) == id;
    }

    private boolean vialCmd(int sub, int a, int b, byte[] resp) {
        byte[] req = new byte[32];
        req[0] = (byte) 0xFE; req[1] = (byte) sub; req[2] = (byte) a; req[3] = (byte) b;
        usb.drain();
        return xfer(req, resp, r -> true);
    }

    private static byte[] q(int... v) {
        byte[] b = new byte[32];
        for (int i = 0; i < v.length; i++) b[i] = (byte) v[i];
        return b;
    }

    private interface Between { boolean run(); }

    /** キーマップ・ダイヤル・タップダンス・マクロを読む */
    private boolean readKeymap(boolean isVial, int viaVersion, Between between) {
        byte[] resp = new byte[32];
        if (!viaCmd(q(0x11), resp)) return false;
        int layers = Math.min(resp[1] & 0xFF, MAX_LAYERS);
        if (layers <= 0) return false;
        byte[] raw = new byte[layers * ROWS * COLS * 2];
        for (int off = 0; off < raw.length; ) {
            int n = Math.min(28, raw.length - off);
            if (!viaCmd(q(0x12, off >> 8, off & 0xFF, n), resp)) return false;
            System.arraycopy(resp, 4, raw, off, n);
            off += n;
            if (!between.run()) return false;
        }
        int[][] enc = new int[MAX_LAYERS][2];
        for (int l = 0; l < layers; l++) {
            if (isVial) {
                if (!vialCmd(0x03, l, 0, resp)) return false;
                enc[l][0] = ((resp[0] & 0xFF) << 8) | (resp[1] & 0xFF);
                enc[l][1] = ((resp[2] & 0xFF) << 8) | (resp[3] & 0xFF);
                if (!between.run()) return false;
            } else if (viaVersion >= 10) {
                for (int cw = 0; cw < 2; cw++) {
                    if (!viaCmd(q(0x14, l, 0, cw), resp)) return false;
                    enc[l][cw] = ((resp[4] & 0xFF) << 8) | (resp[5] & 0xFF);
                }
            }
        }
        int tdN = 0;
        int[][] td = new int[Model.MAX_TD][5];
        if (isVial && vialCmd(0x0D, 0x00, 0, resp)) {
            tdN = Math.min(resp[0] & 0xFF, Model.MAX_TD);
            for (int i = 0; i < tdN; i++) {
                if (!vialCmd(0x0D, 0x01, i, resp)) return false;
                if (resp[0] == 0)
                    for (int k = 0; k < 5; k++) td[i][k] = Proto.le16(resp, 1 + k * 2);
                if (!between.run()) return false;
            }
        }
        int macroN = 0;
        ByteArrayOutputStream mac = new ByteArrayOutputStream();
        if (viaCmd(q(0x0C), resp)) macroN = resp[1] & 0xFF;
        if (macroN > 0 && viaCmd(q(0x0D), resp)) {
            int size = Math.min(((resp[1] & 0xFF) << 8) | (resp[2] & 0xFF), 2048), zeros = 0;
            for (int off = 0; off < size && zeros < macroN; ) {
                int n = Math.min(28, size - off);
                if (!viaCmd(q(0x0E, off >> 8, off & 0xFF, n), resp)) break;
                for (int i = 0; i < n; i++) {
                    mac.write(resp[4 + i]);
                    if (resp[4 + i] == 0) zeros++;
                }
                off += n;
                if (!between.run()) return false;
            }
        }
        synchronized (hub.lock) {
            Model m = hub.model;
            byte[] mb = mac.toByteArray();
            m.macroCount = macroN;
            m.macroLen = Math.min(mb.length, m.macroBuf.length);
            System.arraycopy(mb, 0, m.macroBuf, 0, m.macroLen);
            m.layerCount = layers;
            for (int l = 0; l < layers; l++)
                for (int r = 0; r < ROWS; r++)
                    for (int c = 0; c < COLS; c++) {
                        int p = ((l * ROWS + r) * COLS + c) * 2;
                        m.keymap[l][r][c] = ((raw[p] & 0xFF) << 8) | (raw[p + 1] & 0xFF);
                    }
            for (int l = 0; l < MAX_LAYERS; l++) m.enc[l] = enc[l];
            m.tdCount = tdN;
            for (int i = 0; i < Model.MAX_TD; i++) m.td[i] = td[i];
            m.keymapValid = true;
            bump();
        }
        hub.notifyChanged();
        return true;
    }

    // ============================================================ 押した回数 (今は数えるだけ)

    private final int[] prevMat = new int[ROWS];
    private int prevDir;
    private static final int[] DIRBIT = {-1, 1 * 8 + 7, 2 * 8 + 6, 3 * 8 + 4, 2 * 8 + 5};

    private void countPresses(Proto.State s, int dCw, int dCcw) {
        for (int r = 0; r < ROWS; r++) {
            int up = s.matrix[r] & ~prevMat[r];
            for (int c = 0; c < COLS; c++)
                if ((up & (1 << c)) != 0) hub.press[r * 8 + c]++;
            prevMat[r] = s.matrix[r];
        }
        int d = s.pointing == Proto.PT_JOYSTICK ? Proto.dirMask(s.version, s.joyDir) : 0;
        if (s.pointing == Proto.PT_JOYSTICK && s.joyMode == 0)
            for (int b = 0; b < 4; b++)
                if (((d & ~prevDir) & (1 << b)) != 0) hub.press[DIRBIT[b + 1]]++;
        prevDir = d;
        if (dCcw > 0) hub.press[40] += dCcw;
        if (dCw > 0) hub.press[41] += dCw;
    }

    // ============================================================ 状態を読む

    private final class Poller {
        boolean first = true;
        int lastCw, lastCcw, lastTx, lastTy;
        long tRate = now();
        int nRate;
        byte[] prev = new byte[32];
        long lastActive = now(); // 最後に入力があった時刻

        /** 入力があったか: キー・レイヤー・修飾・ダイヤル・タップダンス・方向が変わった、トラックボールが動いた、スティックを少し以上動かした */
        private boolean active(byte[] a, byte[] b) {
            for (int i = 4; i <= 17; i++) if (a[i] != b[i]) return true;
            if (a[22] != b[22] || a[23] != b[23]) return true;
            int pt = Proto.pointingOf(b[4] & 0xFF);
            if (pt == Proto.PT_TRACKBALL) { for (int i = 18; i <= 21; i++) if (a[i] != b[i]) return true; }
            else if (pt == Proto.PT_JOYSTICK) {
                if (Math.abs(Proto.le16(a, 18) - Proto.le16(b, 18)) > 8 || Math.abs(Proto.le16(a, 20) - Proto.le16(b, 20)) > 8) return true;
            }
            return false;
        }

        Proto.Reply poll() {
            byte[] resp = new byte[32];
            Proto.Reply r = viewerCmd(Proto.CMD_STATE, resp);
            if (r != Proto.Reply.OK && r != Proto.Reply.LOCKED) return r;
            Proto.State s = Proto.parseState(resp);
            long t = now();
            boolean changed = !Arrays.equals(prev, resp);
            if (active(prev, resp)) lastActive = t;
            prev = resp.clone();
            synchronized (hub.lock) {
                Model m = hub.model;
                if (r == Proto.Reply.LOCKED) {
                    if (m.link != Model.Link.LOCKED) changed = true;
                    m.link = Model.Link.LOCKED;
                    m.st = s;
                    first = true;
                } else {
                    if (first) { lastCw = s.encCw; lastCcw = s.encCcw; lastTx = s.tbTotalX; lastTy = s.tbTotalY; first = false; }
                    int dCw = (s.encCw - lastCw) & 0xFF, dCcw = (s.encCcw - lastCcw) & 0xFF;
                    countPresses(s, dCw, dCcw);
                    m.encCwTotal += dCw;
                    m.encCcwTotal += dCcw;
                    m.tbX += (short) (s.tbTotalX - lastTx);
                    m.tbY += (short) (s.tbTotalY - lastTy);
                    lastCw = s.encCw; lastCcw = s.encCcw; lastTx = s.tbTotalX; lastTy = s.tbTotalY;
                    for (int i = 0; i < ROWS; i++) m.latch[i] |= s.matrix[i];
                    m.dirLatch |= Proto.dirMask(s.version, s.joyDir) << 1;
                    m.st = s;
                    if (m.link != Model.Link.OK) changed = true;
                    m.link = Model.Link.OK;
                }
                if (changed) bump();
                nRate++;
                if (t - tRate >= 1000) {
                    m.pollHz = nRate * 1000.0 / (t - tRate);
                    nRate = 0;
                    tRate = t;
                }
            }
            if (changed) hub.notifyChanged();
            return r;
        }
    }

    /** 対応していないファームや新しすぎるファーム: 抜き差しされるか切断を選ばれるまで待つ */
    private void waitWhile(Model.Link l) {
        byte[] resp = new byte[32];
        setLink(l);
        while (!quit && !hub.demo && !hub.manualOff) {
            waitMs(1000);
            if (!viaCmd(q(0x01), resp)) break;
        }
        usb.close();
    }

    // ============================================================ デモ表示 (機器なしで見た目を確かめる)

    private final long demoT0 = now();
    private long tPresent;

    /** 差さっているかが変わったら知らせる (メニューのデモ表示を使えるかが変わる) */
    private void setPresent(boolean on) {
        if (hub.devicePresent == on) return;
        hub.devicePresent = on;
        hub.notifyChanged();
    }

    private void demoStep() {
        final int[][] base = {
            {0x011D, 0x031D, 0x05, 0x08, 0x0A, 0x0C, 0x0F, 0x29}, {0x0116, 0x0106, 0x0119, 0x10, 0x1B, 0x28, 0, 0x52},
            {0x0819, 0x0219, 0x011A, 0x08, 0, 0x50, 0x4F, 0x2C}, {0x1A, 0x19, 0xE1, 0xE0, 0x51, 0, 0, 0},
            {0x4C, 0x09, 0x0127, 0x29, 0, 0, 0, 0}};
        double t = (now() - demoT0) / 1000.0;
        boolean tb = hub.demoTrackball;
        synchronized (hub.lock) {
            Model old = hub.model;
            Model m = new Model();
            m.link = Model.Link.DEMO;
            m.isVial = false;
            m.layerCount = 4;
            m.keymapValid = true;
            for (int l = 0; l < 4; l++) {
                for (int r = 0; r < ROWS; r++) m.keymap[l][r] = base[r].clone();
                m.enc[l][0] = 0x2F;
                m.enc[l][1] = 0x30;
            }
            m.keymap[0][0][4] = 0x5221;
            m.keymap[0][1][4] = 0x421B;
            m.keymap[0][0][3] = 0x2204;
            m.keymap[0][1][3] = 0x00A9;
            m.keymap[0][3][1] = 0x7700;
            m.keymap[0][0][6] = 0x52A1;
            m.keymap[0][1][6] = 0x0000;
            m.keymap[0][3][2] = tb ? 0x7E06 : 0x7E11;
            m.keymap[1][0][0] = 0x0001;
            m.keymap[1][0][1] = 0x003A;
            Proto.State s = m.st;
            s.version = 2;
            s.pointing = tb ? Proto.PT_TRACKBALL : Proto.PT_JOYSTICK;
            int k = (int) (t * 3) % 24;
            final int[][] order = {{0,0},{0,1},{0,2},{0,3},{1,0},{1,1},{1,2},{1,3},{2,0},{2,1},{2,2},{2,3},{3,0},{3,1},{3,2},{3,3},{0,4},{0,5},{0,6},{0,7},{1,4},{1,5},{4,0},{4,1}};
            if ((t * 3) % 1.0 < 0.6) s.matrix[order[k][0]] |= 1 << order[k][1];
            boolean l1 = t % 12 > 9;
            s.layerState = l1 ? 0x03 : 0x01;
            s.defaultLayerState = 0x01;
            s.mods = t % 6 > 4 ? 0x03 : 0;
            if (t % 5 > 4.2) s.matrix[4] |= 0x04;
            double ph = t % 6;
            int cyc = (int) (t / 6);
            m.encCwTotal = cyc * 4 + (ph < 1.2 ? (int) (ph / 0.3) : 4);
            m.encCcwTotal = cyc * 2 + (ph > 3.0 && ph < 3.6 ? (int) ((ph - 3.0) / 0.3) : (ph >= 3.6 ? 2 : 0));
            Proto.Config c = m.cfg;
            c.valid = true;
            c.version = s.version;
            c.pointing = s.pointing;
            Proto.Info i = m.info;
            i.valid = true;
            i.version = s.version;
            i.pointing = s.pointing;
            i.mcu = 1; i.oled = true; i.oneShot = true;
            i.year = 26; i.month = 12; i.day = 1; i.hour = 1; i.minute = 11;
            if (s.pointing == Proto.PT_JOYSTICK) {
                int mode = (int) (t / 8) % 3;
                s.joyMode = c.joyMode = mode;
                c.joySpeed = 15; c.dzDigital = 54; c.dzMouse = 24; c.dzAnalog = 12;
                c.diag = 1; c.diagTh = 25;
                c.calSaved = true; c.calSpanSaved = true;
                c.centerX = 530; c.centerY = 495; c.spanXn = 273; c.spanXp = 249; c.spanYn = 263; c.spanYp = 234;
                double mag = 0.5 + 0.5 * Math.sin(t * 0.9), a = t * 1.7;
                s.joyRawX = (int) (530 + Math.cos(a) * mag * 255);
                s.joyRawY = (int) (495 + Math.sin(a) * mag * 245);
                if (mode == 0 && mag > 0.56) {
                    int sec = (((int) Math.round(a / (Math.PI / 4))) % 8 + 8) % 8;
                    final int[] mask8 = {0x02, 0x03, 0x01, 0x09, 0x08, 0x0C, 0x04, 0x06};
                    s.joyDir = mask8[sec];
                }
                if (t % 4 > 3.5) s.matrix[4] |= 0x08;
            } else {
                s.tbHaveBall = true;
                s.tbAmlEnabled = true;
                s.tbScroll = t % 9 > 6;
                i.aml = true;
                c.cpi = 5; c.scrollDiv = 4; c.scrollSnap = 0; c.tbSaved = true; c.amlEnabled = true; c.amlLayer = 3; c.amlTimeout = 650;
                m.tbX = (int) (Math.sin(t * 0.8) * 900);
                m.tbY = (int) (Math.cos(t * 0.5) * 700);
            }
            i.speedMax = 50;
            for (int r = 0; r < ROWS; r++) m.latch[r] = old.latch[r] | s.matrix[r];
            m.dirLatch = old.dirLatch | (Proto.dirMask(s.version, s.joyDir) << 1);
            m.pollHz = 60;
            m.seq = old.seq + 1;
            copyInto(m, old);
        }
        hub.notifyChanged();
    }

    /** 割り当て・情報欄・光り方などを全部空にする (デモを切ったとき) */
    private void clearModel() {
        synchronized (hub.lock) {
            Model blank = new Model();
            blank.link = Model.Link.DISCONNECTED;
            blank.seq = hub.model.seq + 1;
            copyInto(blank, hub.model);
        }
        hub.notifyChanged();
    }

    /** hub.model は差し替えず中身を入れ替える (final のため) */
    private static void copyInto(Model src, Model dst) {
        Model c = src.copy();
        dst.link = c.link; dst.isVial = c.isVial; dst.st = c.st; dst.cfg = c.cfg; dst.info = c.info;
        dst.keymapValid = c.keymapValid; dst.layerCount = c.layerCount; dst.keymap = c.keymap; dst.enc = c.enc;
        dst.tdCount = c.tdCount; dst.td = c.td; dst.latch = c.latch; dst.dirLatch = c.dirLatch;
        dst.encCwTotal = c.encCwTotal; dst.encCcwTotal = c.encCcwTotal; dst.tbX = c.tbX; dst.tbY = c.tbY;
        dst.unlockCounter = c.unlockCounter; dst.unlockMax = c.unlockMax; dst.unlockKeys = c.unlockKeys;
        dst.unlockKeyCount = c.unlockKeyCount; dst.pollHz = c.pollHz;
        dst.macroCount = c.macroCount; dst.macroLen = c.macroLen; dst.macroBuf = c.macroBuf; dst.seq = c.seq;
    }

    // ============================================================ 本体

    @Override public void run() {
        byte[] resp = new byte[32];
        while (!quit) {
            if (!hub.demo && hub.model.link == Model.Link.DEMO) clearModel(); // デモを切ったら、デモの中身を残さない
            if (hub.demo) {
                usb.close();
                long t = now();
                if (t - tPresent >= 500) { // デモ中に GBC24 をつないだら、デモを止めてつなぎに行く
                    tPresent = t;
                    setPresent(usb.find() != null);
                    if (hub.devicePresent) {
                        hub.demo = false;
                        hub.toast("GBC24 をつないだので、デモ表示を止めました");
                        hub.notifyChanged();
                        continue;
                    }
                }
                demoStep();
                sleepMs(16);
                continue;
            }
            if (hub.manualOff) {
                setPresent(usb.isOpen() || usb.find() != null);
                usb.close();
                setLink(Model.Link.OFF);
                synchronized (wake) {
                    try { wake.wait(200); } catch (InterruptedException ignored) { }
                }
                continue;
            }
            if (!usb.isOpen()) {
                UsbDevice d = usb.find();
                setPresent(d != null);
                if (d == null) {
                    usb.resetAsk();
                    setLink(Model.Link.DISCONNECTED);
                    waitMs(1000);
                    continue;
                }
                if (!usb.hasPermission(d)) {
                    setLink(Model.Link.NO_PERMISSION);
                    usb.askPermission(d);
                    waitMs(1000);
                    continue;
                }
                if (!usb.open(d)) {
                    setLink(Model.Link.DISCONNECTED);
                    waitMs(1000);
                    continue;
                }
                setLink(Model.Link.CONNECTING);
            }
            usb.drain();
            if (!viaCmd(q(0x01), resp)) { usb.close(); waitMs(500); continue; }
            int viaVersion = ((resp[1] & 0xFF) << 8) | (resp[2] & 0xFF);
            boolean isVial = vialCmd(0x00, 0, 0, resp) && (resp[0] & 0xFF) != 0xFF;
            synchronized (hub.lock) { hub.model.isVial = isVial; }

            Proto.Reply ir = viewerCmd(Proto.CMD_INFO, resp);
            if (ir == Proto.Reply.OK) {
                if ((resp[3] & 0xFF) > Proto.VIEWER_PROTO) { waitWhile(Model.Link.TOO_NEW); continue; }
                synchronized (hub.lock) { hub.model.info = Proto.parseInfo(resp); bump(); }
            } else if (ir == Proto.Reply.UNSUPPORTED) {
                waitWhile(Model.Link.UNSUPPORTED);
                continue;
            }
            boolean keymapOk = ir == Proto.Reply.OK && readKeymap(isVial, viaVersion, () -> true);

            Poller poller = new Poller();
            long tConfig = 0, tKeymap = now();
            boolean unlocking = ir == Proto.Reply.BUSY;
            byte[] lastCfg = new byte[32];
            boolean cfgValid = false;
            while (!quit && !hub.demo && !hub.manualOff) {
                long t = now();
                if (unlocking) {
                    if (!vialCmd(0x07, 0, 0, resp)) break;
                    synchronized (hub.lock) {
                        hub.model.link = Model.Link.UNLOCKING;
                        hub.model.unlockCounter = resp[2] & 0xFF;
                        bump();
                    }
                    hub.notifyChanged();
                    if (resp[0] == 1 || resp[1] == 0) {
                        unlocking = false;
                        poller.first = true;
                        tConfig = 0;
                        if (!keymapOk) keymapOk = readKeymap(isVial, viaVersion, () -> true);
                        else hub.reqReload = true;
                    }
                    sleepMs(150); // Vial は 100ms 以内に問い合わせると数を初めに戻すので、間を空ける
                    continue;
                }
                if (hub.reqUnlock) {
                    hub.reqUnlock = false;
                    if (isVial && vialCmd(0x05, 0, 0, resp) && resp[0] == 0) {
                        synchronized (hub.lock) {
                            Model m = hub.model;
                            m.unlockKeyCount = 0;
                            for (int i = 0; i < 8; i++) {
                                if ((resp[2 + i * 2] & 0xFF) == 0xFF) break;
                                m.unlockKeys[i][0] = resp[2 + i * 2] & 0xFF;
                                m.unlockKeys[i][1] = resp[3 + i * 2] & 0xFF;
                                m.unlockKeyCount = i + 1;
                            }
                            m.unlockCounter = m.unlockMax;
                        }
                        if (!vialCmd(0x06, 0, 0, resp)) break;
                        unlocking = true;
                        continue;
                    }
                }
                Proto.Reply r = poller.poll();
                if (r == Proto.Reply.BUSY) { unlocking = true; continue; }
                if (r != Proto.Reply.OK && r != Proto.Reply.LOCKED) break;
                int rate = hub.readRate;
                long idle = t - poller.lastActive;
                long base = rate == 0 ? 2 : (rate == 1 ? 6 : 14);   // 高 4ms・中 8ms・低 16ms ごと
                // 入力がない間は読み取りを減らして電池を持たせる (2 秒で 20ms ごと、30 秒で 40ms ごと)。押せばすぐ元に戻る
                long wait = idle > 30000 ? Math.max(base, 38) : (idle > 2000 ? Math.max(base, 18) : base);
                sleepMs(r == Proto.Reply.LOCKED ? 100 : wait);
                if (t - tConfig >= 250) {
                    tConfig = t;
                    Proto.Reply cr = viewerCmd(Proto.CMD_CONFIG, resp);
                    if (cr == Proto.Reply.BAD) break;
                    if (cr == Proto.Reply.OK && (!Arrays.equals(lastCfg, resp) || !cfgValid)) {
                        lastCfg = resp.clone();
                        cfgValid = true;
                        synchronized (hub.lock) { hub.model.cfg = Proto.parseConfig(resp); bump(); }
                        hub.notifyChanged();
                    }
                }
                if (hub.reqReload || t - tKeymap >= 5000) {
                    hub.reqReload = false;
                    tKeymap = t;
                    boolean ok = readKeymap(isVial, viaVersion, () -> {
                        Proto.Reply pr = poller.poll();
                        return pr == Proto.Reply.OK || pr == Proto.Reply.LOCKED;
                    });
                    if (!ok) break;
                    keymapOk = true;
                }
            }
            usb.close();
            if (!hub.manualOff && !quit) waitMs(300);
        }
        usb.close();
    }
}
