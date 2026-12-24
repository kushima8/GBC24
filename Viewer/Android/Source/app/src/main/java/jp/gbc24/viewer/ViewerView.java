package jp.gbc24.viewer;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.DashPathEffect;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.PorterDuff;
import android.graphics.RadialGradient;
import android.graphics.RectF;
import android.graphics.Shader;
import android.os.SystemClock;
import android.view.MotionEvent;
import android.view.View;

import java.util.ArrayList;
import java.util.List;

import static jp.gbc24.viewer.Proto.COLS;
import static jp.gbc24.viewer.Proto.ROWS;

/**
 * GBC24 の本体の絵 (PC 版 main.cpp の paintBody 一式の移植)。
 * overlay = false はアプリの画面 (通常モード)、true はクリスタなどの上に重ねる窓 (配信モードに当たる)
 */
public class ViewerView extends View {
    // ---- 色 (仕様書「色」)
    static final int C_DIM = 0xFF8D929A, C_WARN = 0xFFFF6E5A, C_KNOB = 0xFF969BA3, C_MCU = 0xFF1D1F23, C_NONE = 0xFF222428;
    static final int C_BG = 0xFF202124, C_PLATE = 0xFF16181B, C_KEY = 0xFF2C2F34, C_EDGE = 0xFF5C6169, C_TEXT = 0xFFDEE0E4,
            C_CAP = 0xFFAEB3BC, C_ACC = 0xFFFFB000, C_ON = 0xFF141414, C_ACC2 = 0xFF50BEFF, C_PUSH = 0xFFFFB000;
    /** オーバーレイの実際の配置で、窓の四角 (タッチを受ける範囲) を見せる薄い下地と縁 (板と同じ色を薄くしたもの) */
    static final int C_RANGE = 0x4016181B, C_RANGE_EDGE = 0x605C6169;

    static final float TABH = 0.62f, STAB_K = 1.45f, GAP = 0.05f, KPAD = 0.03f, KMAX = 0.36f;
    static final float INF_FS = 0.33f, INF_LH = 0.5f, INF_HEAD = 0.3f;
    static final int DIAL_FADE_LEN = 400;
    static final String[] TD_NAMES = {"1 回", "長押し", "2 回", "1 回＋長押し"};

    public interface OnPart { void onPart(int layer, int row, int col, int enc); }

    private final Hub hub;
    private final boolean overlay;
    /** オーバーレイで上にヘッダーが出ている間は true (本体の上の角を丸めず、ヘッダーと 1 枚につなぐ) */
    private boolean topJoined;
    private OnPart onPart;
    private final Runnable changed = this::postInvalidateOnAnimation;

    // 表示するレイヤー (タブで選ぶ。GBC24 の入力で有効なレイヤーに戻る)
    private boolean follow = true;
    private int viewLayer = 0;

    private final Paint fp = new Paint(Paint.ANTI_ALIAS_FLAG), sp = new Paint(Paint.ANTI_ALIAS_FLAG);

    public ViewerView(Context c, boolean overlay) {
        super(c);
        this.overlay = overlay;
        this.hub = Hub.get(c);
        Txt.init(c);
        fp.setStyle(Paint.Style.FILL);
        sp.setStyle(Paint.Style.STROKE);
        sp.setStrokeCap(Paint.Cap.ROUND);
        sp.setStrokeJoin(Paint.Join.ROUND);
        setLayerType(LAYER_TYPE_HARDWARE, null);
    }

    public void setOnPart(OnPart p) { onPart = p; }

    @Override protected void onAttachedToWindow() {
        super.onAttachedToWindow();
        hub.addListener(changed);
    }

    @Override protected void onDetachedFromWindow() {
        hub.removeListener(changed);
        super.onDetachedFromWindow();
    }

    // ============================================================ 寸法

    private static final class Lay {
        Geom.Arr a;
        float U, ox, oy, lh;
        float X(float u) { return ox + u * U; }
        float Y(float u) { return oy + u * U; }
    }

    int arrNow() {
        if (overlay) return hub.arrOverlay;
        return hub.arrApp;
    }

    private boolean infoOn() { return overlay ? hub.ovInfo : hub.appInfo; }

    /** 今つないでいる版: 0 QMK / 1 Vial / 2 タップダンスが無効の Vial。分からないときは -1 */
    private static int tdFw(Model m) {
        if (m.link == Model.Link.DEMO) return 0;
        boolean ok = m.link == Model.Link.OK || m.link == Model.Link.LOCKED || m.link == Model.Link.UNLOCKING;
        if (!ok) return -1;
        boolean vial = m.isVial || m.link == Model.Link.LOCKED || m.link == Model.Link.UNLOCKING;
        if (!vial) return 0;
        if (m.keymapValid && m.tdCount == 0) return 2;
        return 1;
    }

    private boolean tdRowOn(Model m) { return (overlay ? hub.ovTdRow : hub.appTdRow) && tdFw(m) == 1; }

    private int infoRows() { return infoOn() ? 3 : 0; }

    private float bodyLH(Model m, int arr) {
        Geom.Arr a = Geom.ARR[arr];
        int rows = infoRows();
        if (tdRowOn(m)) rows += 2;
        if (m.link == Model.Link.UNLOCKING) rows = Math.max(rows, 3);
        if (rows == 0) return a.infoY - 0.3f;
        return a.infoY + rows * INF_LH * a.infoScale + 0.2f;
    }

    private static float bodyWU(int arr) { Geom.Arr a = Geom.ARR[arr]; return a.lw + 2 * a.pad; }

    private static float tabsHU() { return TABH + 0.44f * (STAB_K - 1); }

    private float totalHU(Model m, int arr) { return bodyLH(m, arr) + 2 * Geom.ARR[arr].pad + tabsHU(); }

    /** 高さ ÷ 幅 (オーバーレイの窓の大きさを決めるのに使う) */
    public float aspect() {
        Model m = hub.snapshot(false);
        int arr = arrNow();
        return totalHU(m, arr) / bodyWU(arr);
    }

    private Lay layout(Model m, int cw, int ch) {
        Lay L = new Lay();
        int arr = arrNow();
        L.a = Geom.ARR[arr];
        float tw = bodyWU(arr), th = totalHU(m, arr);
        L.U = Math.min(cw / tw, ch / th);
        float offX = (cw - tw * L.U) / 2, offY = 0; // 上にそろえる (スマホの縦画面で上下に大きな空きを作らない)
        L.ox = offX + L.a.pad * L.U;
        L.oy = offY + (L.a.pad + tabsHU()) * L.U;
        L.lh = bodyLH(m, arr);
        return L;
    }

    // ============================================================ 描画の部品

    private final RectF tmp = new RectF();

    private void fillRound(Canvas g, RectF r, float rad, int col) {
        rad = Math.min(rad, Math.min(r.width(), r.height()) / 2);
        fp.setColor(col);
        fp.setShader(null);
        g.drawRoundRect(r, rad, rad, fp);
    }

    /** 上の角と下の角で丸みを変えた四角 */
    private static Path round4(RectF r, float top, float bottom) {
        Path p = new Path();
        p.addRoundRect(r, new float[] {top, top, top, top, bottom, bottom, bottom, bottom}, Path.Direction.CW);
        return p;
    }

    private void fillRound4(Canvas g, RectF r, float top, float bottom, int col) {
        fp.setColor(col);
        fp.setShader(null);
        g.drawPath(round4(r, top, bottom), fp);
    }

    private void strokeRound(Canvas g, RectF r, float rad, int col, float w, boolean dash) {
        rad = Math.min(rad, Math.min(r.width(), r.height()) / 2);
        sp.setColor(col);
        sp.setStrokeWidth(Math.max(1f, w));
        sp.setPathEffect(dash ? new DashPathEffect(new float[] {Math.max(3f, w * 3), Math.max(2f, w * 1.6f)}, 0) : null);
        g.drawRoundRect(r, rad, rad, sp);
        sp.setPathEffect(null);
    }

    private void circle(Canvas g, float cx, float cy, float r, int col) {
        fp.setColor(col);
        fp.setShader(null);
        g.drawCircle(cx, cy, r, fp);
    }

    private void ring(Canvas g, float cx, float cy, float r, int col, float w, boolean dash) {
        sp.setColor(col);
        sp.setStrokeWidth(Math.max(1f, w));
        sp.setPathEffect(dash ? new DashPathEffect(new float[] {Math.max(3f, w * 3), Math.max(2f, w * 2)}, 0) : null);
        g.drawCircle(cx, cy, r, sp);
        sp.setPathEffect(null);
    }

    private void line(Canvas g, float x1, float y1, float x2, float y2, int col, float w) {
        sp.setColor(col);
        sp.setStrokeWidth(Math.max(1f, w));
        g.drawLine(x1, y1, x2, y2, sp);
    }

    private static int withA(int c, float a) { return Txt.alpha(c, a); }
    /** a と b を t の割合で混ぜる (不透明) */
    private static int mixC(int a, int b, float t) {
        int r = 0xFF;
        for (int s = 16; s >= 0; s -= 8) r = (r << 8) | Math.round(((a >> s) & 255) + (((b >> s) & 255) - ((a >> s) & 255)) * t);
        return r;
    }

    // ============================================================ 動き

    private final long[][] keyLit = new long[ROWS][COLS], keyGap = new long[ROWS][COLS];
    private final int[] prevRaw = new int[ROWS];
    private final long[] dirLit = new long[5];
    /** フリック入力: 行キーごとの、最後の見え方 (held = 押していた / weak = 枠だけだった / dir = 選んでいた文字の方向 / tap = トグル入力で選んでいた / done = 倒してから中心に戻した) */
    private static final class FlickMem {
        boolean held, weak, done, tap;
        int dir;
    }
    private final FlickMem[] flickMem = new FlickMem[ROWS * COLS];
    private int prevDirs;
    private boolean animInit;
    private int lastCw, lastCcw;
    private float needle, shown, runStart;
    private long lastTurn;
    private int turnCount, turnSide;
    private int lastTbX, lastTbY;
    private float flowX, flowY;
    private long lastRoll;

    // タップダンスの途中
    private static final class TdNow { boolean active; int idx, act, count; int[] acts = new int[4]; }
    private TdNow tdLast = new TdNow();
    private long tdLastAt;

    private TdNow tdNow(Model m, boolean live, long now) {
        TdNow t = new TdNow();
        Proto.State s = m.st;
        if (!live) { tdLast = new TdNow(); return t; }
        if (s.tdIndex == 0) {
            if (tdLast.active && now - tdLastAt < Math.max(500, hub.keyFadeMs)) return tdLast;
            return t;
        }
        t.active = true;
        t.idx = s.tdIndex - 1;
        t.count = s.tdCount;
        if (t.idx < m.tdCount)
            for (int i = 0; i < 4; i++) t.acts[i] = m.td[t.idx][i];
        boolean held = s.tdFinished && s.tdPressed;
        if (s.tdCount >= 3) t.act = 0;
        else if (s.tdCount == 1) t.act = held ? 1 : 0;
        else t.act = held ? 3 : 2;
        tdLast = t;
        tdLastAt = now;
        return t;
    }

    private static int tdAct(TdNow t, int i) {
        if (t.acts[i] != 0) return t.acts[i];
        if (i == 3 && t.acts[1] != 0) return t.acts[1];
        return t.acts[0];
    }

    private boolean animating(long now) {
        int hold = hub.keyFadeMs;
        for (long[] row : keyLit)
            for (long t : row)
                if (t != 0 && now - t < hold + 30) return true;
        for (long t : dirLit)
            if (t != 0 && now - t < hold + 30) return true;
        if (turnCount != 0 && now - lastTurn < hub.dialFadeMs + DIAL_FADE_LEN + 50) return true;
        if (shown != needle) return true;
        if (now - lastRoll < 600) return true;
        return tdLast.active && now - tdLastAt < 600;
    }

    // ============================================================ キー配置の取り出し

    private Labels.Lbl withAlias(int kc, Labels.Lbl l) {
        String a = hub.aliasOf(kc);
        if (a == null || l.kind != Labels.Lbl.NORMAL) return l;
        StringBuilder orig = new StringBuilder();
        for (String t : l.top) orig.append(t);
        if (orig.length() > 0) orig.append("+");
        orig.append(Labels.lineText(l));
        boolean hold = (kc >= 0x2000 && kc <= 0x4FFF) || l.td;
        if (hold && !l.sub.isEmpty()) { orig.append("／"); for (String t : l.sub) orig.append(t); }
        Labels.Lbl r = new Labels.Lbl();
        r.td = l.td;
        r.alias = true;
        for (String p : a.split("\n", -1)) r.main.add(p);
        if (hub.showOrig) r.sub.add(orig.toString());
        return r;
    }

    String aliasText(int kc) {
        String a = hub.aliasOf(kc);
        if (a != null) return a.replace('\n', ' ');
        return Labels.keyText(kc);
    }

    /** 押している行キー f で、いま選んでいる文字の方向と、トグル入力で選んでいるか ({方向, 0 / 1})。
     *  トラックボール構成は、押した時点で出した文字がそのまま入っている。ジョイスティック構成のトグル入力は離したときに文字を出すので、
     *  同じ行キーを続けて押している間は「直前に出した文字の次」 */
    private static int[] flickPick(Proto.State st, int f) {
        if (st.flickTap || st.flickDir != 0 || st.flickKey != f + 1 || (st.flickTog & 0x0F) != f + 1) return new int[] {st.flickDir, st.flickTap ? 1 : 0};
        return new int[] {Proto.flickPosDir(Labels.flickNextPos(f, st.flickAlpha, (st.flickTog >> 4) & 0x07)), 1};
    }

    /** フリック入力の行キー (Remap は User 0〜11、Vial 版は Flick Tog の後ろの 12 個。トグル入力がない前のファームは Flick Aa の後ろの 12 個) なら何番目か。対応していないファームや、ほかのキーなら -1 */
    private static int flickIndex(Model m, int kc) {
        if (!m.info.valid || !m.info.flick) return -1;
        int i = kc - (kc >= Labels.FLICK_FIRST ? Labels.FLICK_FIRST : m.info.flickTog ? Labels.FLICK_FIRST_VIAL : Labels.FLICK_FIRST_VIAL_OLD);
        return i >= 0 && i < Labels.FLICK_COUNT ? i : -1;
    }

    Labels.Lbl labelOfCode(Model m, int kc) {
        int f = flickIndex(m, kc);
        if (f >= 0) {
            // 押している間は、別名称があっても 5 文字を出し、いま選んでいる文字を強調する (゛゜小 は倒さないので名前のまま)
            Proto.State st = m.st;
            boolean held = st.flickKey == f + 1 && f != Labels.FLICK_MARK;
            int[] p = flickPick(st, f);
            Labels.Lbl l = Labels.flickLabel(f, st.flickAlpha, held ? p[0] : -1, p[1] != 0);
            return held ? l : withAlias(kc, l);
        }
        return withAlias(kc, Labels.keyLabel(kc, m.tdOf(kc)));
    }

    /** 光っている行キーの見え方を決める (down = 今も押している)。フリックの対象は、最後に押した行キー 1 つだけ (st.flickKey)。
     *  押したままでも、もうフリックの対象ではない行キーは枠だけにする (k.weak)。
     *  離したあと光が残っている間は、離す直前の見え方のまま (枠だけだった行キーは枠だけ、光っていた行キーは最後に選んでいた文字)。
     *  倒してから中心に戻すと、その時点で文字が入力され、離しても何も入力されない。この間 (done) は FLICK_NOSEL (どれも大きくしない) */
    private Labels.Lbl flickLook(Model m, int kc, Labels.Lbl l, KeyLook k, boolean down, int r, int c) {
        int f = flickIndex(m, kc);
        if (f < 0 || f == Labels.FLICK_MARK) return l;
        FlickMem mem = flickMem[r * COLS + c];
        if (mem == null) mem = flickMem[r * COLS + c] = new FlickMem();
        if (!k.lit || (down && !mem.held)) {
            mem.weak = mem.done = mem.tap = false;
            mem.dir = 0;
        }
        if (down) {
            mem.weak = m.st.flickKey != f + 1;
            if (!mem.weak) {
                int[] p = flickPick(m.st, f);
                mem.done = p[1] == 0 && p[0] == 0 && (mem.done || (mem.dir > 0 && !mem.tap));
                mem.dir = p[0];
                mem.tap = p[1] != 0;
            }
        }
        mem.held = down;
        if (m.st.flickKey == f + 1) {
            if (!down && !k.lit) return withAlias(kc, Labels.flickLabel(f, m.st.flickAlpha, -1, false)); // 同じ行キーをほかにも置いているとき、押した方だけ
        } else {
            if (!k.lit) return l;
            if (mem.weak) { k.weak = !k.hide; return l; }
            if (l.flick == null) return l;
            l = Labels.flickLabel(f, m.st.flickAlpha, mem.dir, mem.tap);
        }
        if (mem.done && l.flick != null) l.flickSel = Labels.FLICK_NOSEL;
        return l;
    }

    /** 表示するレイヤーでのラベル。透過なら下のレイヤーで効く割り当てを under に入れる */
    private Labels.Lbl[] labelAt(Model m, int layer, int r, int c) {
        if (!m.keymapValid) return new Labels.Lbl[] {new Labels.Lbl(), null};
        int l0 = Math.min(layer, m.layerCount - 1);
        int kc = m.keymap[l0][r][c];
        Labels.Lbl out = labelOfCode(m, kc), under = null;
        if (out.kind == Labels.Lbl.TRANS)
            for (int l = l0 - 1; l >= 0; l--) {
                int k2 = m.keymap[l][r][c];
                if (k2 == 0x0001) continue;
                under = labelOfCode(m, k2);
                break;
            }
        return new Labels.Lbl[] {out, under};
    }

    // ============================================================ キー 1 つ

    private static final class KeyLook {
        boolean lit, dim, blink, hide, faint;
        /** 押しているが、もうフリックの対象ではないフリック入力の行キー (面は光らせず、枠だけ) */
        boolean weak;
        float alpha = 1f;
    }

    private void hidMark(Canvas g, float x, float y, float size) {
        RectF b = new RectF(x - size, y, x, y + size);
        fillRound(g, b, size * 0.2f, C_DIM);
        Txt.draw(g, "隠", b.centerX(), b.centerY(), size * 0.72f, C_ON, true, 1);
    }

    /** 倒している方向の印: キーの中央から、倒した側の辺へ開く明るい三角 (角はキーの丸みに合わせる) */
    private void flickMark(Canvas g, RectF r, float rad, int dir, float a) {
        boolean ud = (dir & 1) != 0; // 1 上 / 2 右 / 3 下 / 4 左
        float cx = r.centerX(), cy = r.centerY();
        float hw = (ud ? r.width() : r.height()) / 2 - rad, hd = (ud ? r.height() : r.width()) / 2 - rad;
        Path p = new Path();
        p.moveTo(cx, cy);
        for (int i = 0; i < 10; i++) {
            double t = Math.toRadians(i < 5 ? 45 + i * 11.25 : 90 - (i - 5) * 11.25);
            float s = (hw + rad * (float) Math.cos(t)) * (i < 5 ? -1 : 1), n = hd + rad * (float) Math.sin(t);
            if (dir == 1) p.lineTo(cx + s, cy - n);
            else if (dir == 2) p.lineTo(cx + n, cy + s);
            else if (dir == 3) p.lineTo(cx - s, cy + n);
            else p.lineTo(cx - n, cy - s);
        }
        p.close();
        fp.setColor(Color.argb((int) (158 * a), 255, 255, 255));
        fp.setShader(null);
        g.drawPath(p, fp);
    }

    private void drawKey(Canvas g, Lay L, float x, float y, float w, float h, Labels.Lbl l, Labels.Lbl under, KeyLook k, boolean shadow) {
        float u = L.U, gp = GAP * u;
        RectF r = new RectF(L.X(x) + gp, L.Y(y) + gp, L.X(x) + w * u - gp, L.Y(y) + h * u - gp);
        float rad = 0.12f * u, bw = 0.03f * u, a = k.alpha;
        if (k.weak) k.lit = false;
        if (shadow) fillRound(g, new RectF(r.left + 0.025f * u, r.top + 0.045f * u, r.right + 0.025f * u, r.bottom + 0.045f * u), rad, Color.argb((int) (90 * a), 0, 0, 0));
        if (l.kind == Labels.Lbl.NONE && !k.lit) {
            fillRound(g, r, rad, withA(C_NONE, a));
            strokeRound(g, r, rad, withA(C_EDGE, a), bw, true);
        } else {
            fillRound(g, r, rad, withA(k.lit ? C_ACC : C_KEY, a));
            strokeRound(g, r, rad, withA(k.lit ? C_ACC : C_EDGE, a), bw, l.kind == Labels.Lbl.TRANS && !k.lit && !k.hide);
        }
        if (k.weak) strokeRound(g, r, rad, withA(C_ACC, a), 0.045f * u, false);
        if (k.blink) strokeRound(g, r, rad, C_ACC2, 0.07f * u, false);
        if (k.hide) return;
        if (l.flickDir > 0) flickMark(g, r, rad, l.flickDir, a);
        float fw = w * u - 2 * gp - 2 * KPAD * u, fh = Math.min(h, 1f) * u - 2 * gp - 2 * KPAD * u;
        float fx = r.left + (r.width() - fw) / 2, fy = r.top + (r.height() - fh) / 2;
        if (l.td || l.alias) {
            float top = L.Y(y) + 0.16f * u;
            if (fy < top) { fh -= top - fy; fy = top; }
        }
        int tc = k.lit ? C_ON : (k.dim ? C_DIM : C_TEXT);
        if (k.faint) a *= 0.45f;
        if (l.flick != null) {
            // フリック入力の行キー: 中央に「倒さない」の文字、左・上・右・下の端に、その方向へ倒したときの文字。
            // 押している間は、選んでいる文字を大きく濃く、ほかを薄くする (文字の場所は変えない)
            float off = 0.15f * u, cx = r.centerX(), cy = r.centerY();
            float[][] at = {{cx, cy}, {r.left + off, cy}, {cx, r.top + off}, {r.right - off, cy}, {cx, r.bottom - off}};
            int s = l.flickSel, sub = s < 0 ? withA(k.lit ? C_ON : C_DIM, a) : withA(k.lit ? C_ON : C_TEXT, a * 0.55f);
            for (int i = 0; i < 5; i++) {
                boolean on = i == (s < 0 ? 0 : s);
                float size = s < 0 ? (i > 0 ? 0.20f : 0.28f) : on ? (i > 0 ? 0.27f : 0.32f) : (i > 0 ? 0.20f : 0.24f);
                Txt.draw(g, l.flick[i], at[i][0], at[i][1], size * u, on ? withA(tc, a) : sub, true, 1);
            }
        } else if (l.kind == Labels.Lbl.TRANS) {
            if (under != null) Txt.label(g, under, fx, fy, fw, fh, KMAX * u, withA(k.lit ? C_ON : C_DIM, a * (k.lit ? 1f : 0.7f)));
        } else if (l.kind == Labels.Lbl.NONE) {
            Txt.label(g, l, fx, fy, fw, fh, KMAX * u * 0.8f, withA(k.lit ? C_ON : C_DIM, a));
        } else {
            Txt.label(g, l, fx, fy, fw, fh, KMAX * u, withA(tc, a));
        }
        if (l.alias) {
            RectF t = l.td ? new RectF(L.X(x) + 0.50f * u, L.Y(y) - 0.02f * u, L.X(x) + 0.88f * u, L.Y(y) + 0.14f * u)
                    : new RectF(L.X(x) + w * u - 0.56f * u, L.Y(y) - 0.02f * u, L.X(x) + w * u - 0.14f * u, L.Y(y) + 0.14f * u);
            fillRound(g, t, 0.05f * u, withA(C_CAP, a));
            Txt.draw(g, "別名", t.centerX(), t.centerY(), 0.11f * u, withA(C_ON, a), true, 1);
        }
        if (l.td) {
            RectF t = new RectF(L.X(x) + 0.14f * u, L.Y(y) - 0.02f * u, L.X(x) + 0.46f * u, L.Y(y) + 0.14f * u);
            fillRound(g, t, 0.05f * u, withA(C_ACC2, a));
            Txt.draw(g, "TD", t.centerX(), t.centerY(), 0.11f * u, withA(C_ON, a), true, 1);
        }
        if (k.faint) hidMark(g, r.right - 0.03f * u, r.top + 0.03f * u, 0.25f * u);
    }

    // ============================================================ クリックできる所

    private static final class Part { RectF r; int row, col, enc; Part(RectF r, int row, int col, int enc) { this.r = r; this.row = row; this.col = col; this.enc = enc; } }
    private static final class TabHit { RectF r; int layer; TabHit(RectF r, int l) { this.r = r; layer = l; } }
    private final List<Part> parts = new ArrayList<>();
    private final List<TabHit> tabHits = new ArrayList<>();
    private int viewShown;

    // ============================================================ タブ

    private void paintTabs(Canvas g, Lay L, int cw, Model m, boolean live, int view, boolean hide) {
        tabHits.clear();
        float k = STAB_K, u = L.U, h = 0.44f * u * k, x = L.ox;
        float y = L.oy - (L.a.pad + tabsHU()) * u + 0.16f * u;
        int cur = live ? Proto.highestLayer(m.st.layerState, m.st.defaultLayerState) : -1;
        int def = live ? Proto.highestLayer(0, m.st.defaultLayerState) : 0;
        int n = m.keymapValid ? Math.min(m.layerCount, 4) : 4;
        float right = L.X(L.a.lw);
        if (overlay && L.a.caseN > 0) right = Math.min(right, L.X(L.a.casePts[1][0]) - 0.05f * u); // 実際の配置: 外装の形の上の辺の中に収める
        // タッチを通している間は、タブの段の右端に印を出す (窓を押しても反応しない理由が分かるように)。
        // タブの段はキー・ダイヤル・スティックより上なので、どの並びでも重ならない。タブはその分だけ左に詰める
        if (overlay && hub.ovTouchThrough) {
            RectF br = new RectF(right - h, y, right, y + h);
            drawTouchBadge(g, br, u);
            right -= h + 0.12f * u;
        }
        float ts = 0.21f * u * k, pad = 0.16f * u * k, gapw = 0.08f * u * k;
        float full = 0;
        for (int l = 0; l < n; l++) full += Txt.em(hub.layerTitle(l), true) * ts + 2 * pad + gapw;
        boolean narrow = full > right - x;
        for (int l = 0; l < n; l++) {
            String t = (!narrow || l == view) ? hub.layerTitle(l) : String.valueOf(l);
            if (hide) t = String.valueOf(l);
            float w = Math.max(Txt.em(t, true) * ts + 2 * pad, 0.44f * u * k);
            RectF r = new RectF(x, y, x + w, y + h);
            boolean on = l == view;
            // 表示中のタブは白い枠 (文字の色)。橙で塗るのは押したキーだけにして、見分けやすくする
            fillRound(g, r, 0.08f * u, on ? mixC(C_PLATE, C_TEXT, 0.16f) : C_PLATE);
            strokeRound(g, r, 0.08f * u, on ? C_TEXT : (l == cur ? C_ACC2 : C_EDGE), (on ? 0.045f : l == cur ? 0.035f : 0.02f) * u, false);
            Txt.draw(g, t, r.centerX(), r.centerY(), ts, on ? C_TEXT : mixC(C_PLATE, C_TEXT, 0.7f), true, 1);
            if (live && l == def) {
                float bs = 0.13f * u * k, bwid = Txt.em("既定", true) * bs + 0.12f * u * k, bh = 0.2f * u * k;
                RectF br = new RectF(r.left + 0.06f * u, y - bh * 0.55f, r.left + 0.06f * u + bwid, y - bh * 0.55f + bh);
                fillRound(g, br, bh / 2, C_ACC2);
                Txt.draw(g, "既定", br.centerX(), br.centerY(), bs, C_ON, true, 1);
            }
            if (!(overlay && hub.ovLock)) tabHits.add(new TabHit(r, l));
            x += w + gapw;
        }
    }

    /** タッチを通しているときの印 (矢印と点線。PC 版の状態アイコンと同じ絵) */
    private void drawTouchBadge(Canvas g, RectF r, float u) {
        float s = r.width(), cx = r.centerX(), cy = r.centerY(), q = s * 0.5f;
        fillRound(g, r, s * 0.18f, C_KEY);
        strokeRound(g, r, s * 0.18f, C_ACC2, Math.max(1.5f, s * 0.06f), false);
        float[][] pa = {{-0.38f, -0.6f}, {-0.38f, 0.3f}, {-0.15f, 0.1f}, {0.02f, 0.48f}, {0.16f, 0.42f}, {-0.01f, 0.04f}, {0.3f, 0.04f}};
        Path p = new Path();
        for (int i = 0; i < pa.length; i++) {
            float px = cx - q * 0.06f + q * pa[i][0], py = cy + q * pa[i][1];
            if (i == 0) p.moveTo(px, py); else p.lineTo(px, py);
        }
        p.close();
        fp.setColor(C_ACC2);
        fp.setShader(null);
        g.drawPath(p, fp);
        for (int i = 0; i < 5; i++) g.drawCircle(cx + q * 0.5f, cy - q * 0.55f + i * q * 0.29f, Math.max(1f, q * 0.075f), fp);
    }

    // ============================================================ 下地

    private Path casePath(Lay L) {
        Path p = new Path();
        Geom.Arr a = L.a;
        for (int i = 0; i < a.caseN; i++) {
            float px = L.X(a.casePts[i][0]), py = L.Y(a.casePts[i][1]);
            if (i == 0) p.moveTo(px, py); else p.lineTo(px, py);
        }
        p.close();
        return p;
    }

    private void paintPlate(Canvas g, Lay L) {
        Geom.Arr a = L.a;
        float u = L.U;
        if (a.caseN > 0) {
            Path p = casePath(L);
            fp.setColor(C_PLATE);
            fp.setShader(null);
            g.drawPath(p, fp);
            sp.setColor(C_PLATE);
            sp.setStrokeWidth(0.28f * u);
            g.drawPath(p, sp);
            if (L.lh > a.infoY - 0.3f)
                fillRound(g, new RectF(L.X(-0.24f), L.Y(a.infoY - 0.45f), L.X(a.lw + 0.24f), L.Y(L.lh + 0.24f)), 0.25f * u, C_PLATE);
            RectF mc = new RectF(L.X(a.mcu[0]), L.Y(a.mcu[1]), L.X(a.mcu[0] + a.mcu[2]), L.Y(a.mcu[1] + a.mcu[3]));
            fillRound(g, mc, 0.1f * u, C_MCU);
            strokeRound(g, mc, 0.1f * u, 0x0DFFFFFF, 1, false);
        } else {
            fillRound(g, new RectF(L.X(-0.24f), L.Y(-0.24f), L.X(a.lw + 0.24f), L.Y(L.lh + 0.24f)), 0.25f * u, C_PLATE);
        }
    }

    // ============================================================ ダイヤル

    private void paintDial(Canvas g, Lay L, Model m, int layer, boolean live, long now, boolean push, boolean hidden, boolean shadow) {
        Geom.Arr a = L.a;
        float cx = L.X(a.dialX), cy = L.Y(a.dialY), R = a.dialR * L.U, k = R / 84;
        boolean[] hb = {hub.isHid(layer, 40), hub.isHid(layer, 41), hub.isHid(layer, Hub.hidBit(4, 2))};
        boolean[] gone = new boolean[3], faint = new boolean[3];
        for (int i = 0; i < 3; i++) {
            gone[i] = hb[i] && (overlay || !hub.showHiddenNormal);
            faint[i] = hb[i] && !gone[i];
        }
        if (shadow) circle(g, cx + 0.025f * L.U, cy + 0.045f * L.U, R, Color.argb(90, 0, 0, 0));
        circle(g, cx, cy, R, C_KEY);
        float tw = Math.max(1f, R * 6.2832f * 1.4f / 360);
        for (int i = 0; i < 24; i++) {
            double an = Math.toRadians(i * 15.0 - 90);
            line(g, cx + (float) Math.cos(an) * R * 0.845f, cy + (float) Math.sin(an) * R * 0.845f,
                    cx + (float) Math.cos(an) * R * 0.99f, cy + (float) Math.sin(an) * R * 0.99f, C_DIM, tw);
        }
        float fade = 0;
        if (live && turnCount > 0) {
            long dt = now - lastTurn;
            fade = dt < hub.dialFadeMs ? 1f : Math.max(0f, 1f - (float) (dt - hub.dialFadeMs) / DIAL_FADE_LEN);
        }
        if (fade > 0) {
            float a0 = Math.min(runStart, shown), a1 = Math.max(runStart, shown);
            if (a1 - a0 > 0.5f) {
                fp.setColor(withA(C_ACC2, fade));
                fp.setShader(null);
                g.drawArc(new RectF(cx - R + 2, cy - R + 2, cx + R - 2, cy + R - 2), a0 - 90, a1 - a0, true, fp);
            }
        }
        ring(g, cx, cy, R - 1, push ? C_PUSH : C_EDGE, 2, false);
        circle(g, cx, cy, R * 0.845f, C_KEY);
        // 針
        g.save();
        g.translate(cx, cy);
        g.rotate(shown);
        float nw = Math.max(3f, R * 0.054f);
        fillRound(g, new RectF(-nw / 2, -R + 2, nw / 2, -R + 2 + R * 0.23f), nw / 2, C_ACC);
        g.restore();
        if (fade > 0 && turnCount > 1)
            Txt.draw(g, "×" + turnCount, cx, cy - 51.5f * k, 9 * k, withA(C_ACC2, fade), true, 1);
        float cap = 0.20f * L.U, ch = 10 * k * 1.25f, off = 25 * k, lw = 44 * k, lh = 31 * k, G = 4 * k;
        float cyCap = cy - 44 * k, ly = cyCap + ch + G;
        Labels.Lbl[] lb = {new Labels.Lbl(), new Labels.Lbl(), new Labels.Lbl()};
        if (!hidden && m.keymapValid) {
            int l = Math.min(layer, m.layerCount - 1);
            for (int d = 0; d < 2; d++) {
                int ll = l;
                while (ll > 0 && m.enc[ll][d] == 0x0001) ll--;
                lb[d] = labelOfCode(m, m.enc[ll][d]);
            }
            int ll = l;
            while (ll > 0 && m.keymap[ll][4][2] == 0x0001) ll--;
            lb[2] = labelOfCode(m, m.keymap[ll][4][2]);
        }
        for (int i = 0; i < 3; i++) if (gone[i]) lb[i] = new Labels.Lbl();
        parts.add(new Part(new RectF(cx - off - lw / 2, cyCap, cx - off + lw / 2, cyCap + ch + G + lh), -1, -1, 0));
        parts.add(new Part(new RectF(cx + off - lw / 2, cyCap, cx + off + lw / 2, cyCap + ch + G + lh), -1, -1, 1));
        parts.add(new Part(new RectF(cx - lw / 2, ly + lh + 5 * k, cx + lw / 2, ly + lh + 5 * k + ch + G + lh), 4, 2, -1));
        float mx = 24 * k;
        for (Labels.Lbl x : lb) if (!x.main.isEmpty()) mx = Math.min(mx, Txt.labelMax(x, lw, lh));
        if (hidden) {
            for (int i = 0; i < 2; i++) {
                float x0 = i == 0 ? cx - off : cx + off;
                boolean on = fade > 0 && ((i == 1) == (turnSide > 0));
                RectF bx = new RectF(x0 - lw / 2, ly - ch * 0.4f, x0 + lw / 2, ly - ch * 0.4f + lh * 0.8f);
                if (on) fillRound(g, bx, 8 * k, withA(C_ACC2, fade));
                else strokeRound(g, bx, 8 * k, C_EDGE, 1.5f, false);
                Txt.draw(g, i == 0 ? "左回転" : "右回転", x0, bx.centerY(), 0.24f * L.U, on && fade >= 1 ? C_ON : (on ? C_TEXT : C_CAP), true, 1);
            }
            RectF bp = new RectF(cx - lw / 2, ly + lh + 5 * k, cx + lw / 2, ly + lh + 5 * k + lh * 0.8f);
            if (push) fillRound(g, bp, 8 * k, C_ACC);
            else strokeRound(g, bp, 8 * k, C_EDGE, 1.5f, false);
            Txt.draw(g, "押込", cx, bp.centerY(), 0.24f * L.U, push ? C_ON : C_CAP, true, 1);
            return;
        }
        for (int i = 0; i < 2; i++) {
            float x0 = i == 0 ? cx - off : cx + off;
            boolean on = fade > 0 && ((i == 1) == (turnSide > 0));
            Txt.draw(g, i == 0 ? "左回転" : "右回転", x0, cyCap + ch / 2, cap, on ? withA(C_ACC2, fade) : C_CAP, true, 1);
            int col = C_TEXT;
            if (on) {
                fillRound(g, new RectF(x0 - lw / 2 - 2, ly - 2, x0 + lw / 2 + 2, ly + lh + 2), 8 * k, withA(C_ACC2, fade));
                col = fade >= 1 ? C_ON : C_TEXT;
            }
            Txt.label(g, lb[i], x0 - lw / 2, ly, lw, lh, mx, withA(col, faint[i] ? 0.45f : 1f));
            if (faint[i]) hidMark(g, x0 + lw / 2, ly - 2, 9 * k);
        }
        float pyCap = ly + lh + 5 * k;
        Txt.draw(g, "押込", cx, pyCap + ch / 2, cap, push ? C_PUSH : C_CAP, true, 1);
        float pt = pyCap + ch + G;
        if (push) fillRound(g, new RectF(cx - lw / 2 - 2, pt - 2, cx + lw / 2 + 2, pt + lh + 2), 8 * k, C_ACC);
        Txt.label(g, lb[2], cx - lw / 2, pt, lw, lh, mx, withA(push ? C_ON : C_TEXT, faint[2] ? 0.45f : 1f));
        if (faint[2]) hidMark(g, cx + lw / 2, pt - 2, 9 * k);
    }

    // ============================================================ 情報欄

    private float colRight;

    private float infoText(Canvas g, float x, float cy, String t, int col, float fs, float k) {
        float w = Txt.em(t, true) * fs * k * 1.08f, room = colRight - x - 4;
        if (w > room && room > 0) k *= Math.max(0.45f, room / w);
        Txt.draw(g, t, x, cy, fs * k, col, true, 0);
        return Txt.em(t, true) * fs * k;
    }

    private float infoBar(Canvas g, float x, float cy, float pct, boolean on, int col, String after, float ui, float fs, boolean shortForm) {
        float w = (shortForm ? 1.15f : 1.5f) * ui, h = 0.13f * ui;
        if (after != null) w = Math.max(0.45f * ui, Math.min(w, colRight - x - 4 - 8 - Txt.em(after, true) * fs * 0.85f * 1.08f));
        RectF r = new RectF(x, cy - h / 2, x + w, cy + h / 2);
        fillRound(g, r, 3, C_KEY);
        strokeRound(g, r, 3, C_EDGE, 1, false);
        if (pct > 0) fillRound(g, new RectF(x, cy - h / 2, x + w * Math.max(0f, Math.min(1f, pct)), cy + h / 2), 3, on ? col : C_DIM);
        return w + 8;
    }

    private interface Body { void draw(float x, float cy); }

    private static final class Item {
        final String head; final Body body; final int rows;
        Item(String h, Body b, int rows) { head = h; body = b; this.rows = rows; }
    }

    private void paintInfo(Canvas g, Lay L, Model m, boolean live, int pointing) {
        Geom.Arr a = L.a;
        float u = L.U, s = a.infoScale, ui = u * s;
        float fs = INF_FS * ui, lh = INF_LH * ui;
        boolean shortForm = a.infoCols == 2;
        float y0 = L.Y(a.infoY);
        if (a.caseN == 0) line(g, L.X(0), L.Y(a.infoY - 0.2f), L.X(a.lw), L.Y(a.infoY - 0.2f), C_EDGE, 1);
        Proto.State st = m.st;
        Proto.Config c = m.cfg;
        List<Item> col0 = new ArrayList<>(), col1 = new ArrayList<>();
        if (pointing == Proto.PT_TRACKBALL) {
            col0.add(new Item("CPI", (x, cy) -> {
                if (!c.valid) { infoText(g, x, cy, "—", C_DIM, fs, 1); return; }
                float mxv = Math.max(1, m.info.cpiMax);
                x += infoBar(g, x, cy, c.cpi / mxv, true, C_ACC2, null, ui, fs, shortForm);
                infoText(g, x, cy, (c.cpi * 100) + " / " + (m.info.cpiMax * 100), C_TEXT, fs, 0.85f);
            }, 1));
            col0.add(new Item("スクロール", (x, cy) -> {
                if (!c.valid) { infoText(g, x, cy, "—", C_DIM, fs, 1); return; }
                boolean on = live && st.tbScroll;
                String[] snap = {"縦", "横", "なし"};
                x += infoText(g, x, cy, on ? "ON" : "OFF", on ? C_ACC2 : C_TEXT, fs, 1) + 10;
                infoText(g, x, cy, "速さ 1/" + (1 << Math.max(0, c.scrollDiv - 1)) + "　スナップ " + snap[Math.min(c.scrollSnap, 2)], on ? C_ACC2 : C_TEXT, fs, 0.85f);
            }, 1));
            col0.add(new Item("自動マウス", (x, cy) -> {
                if (!c.valid) { infoText(g, x, cy, "—", C_DIM, fs, 1); return; }
                infoText(g, x, cy, c.amlEnabled ? "ON　レイヤー " + c.amlLayer + "　" + c.amlTimeout + " ms" : "OFF", c.amlEnabled ? C_TEXT : C_DIM, fs, 1);
            }, 1));
            col1.add(new Item("設定の保存", (x, cy) -> {
                if (!c.valid) { infoText(g, x, cy, "—", C_DIM, fs, 1); return; }
                infoText(g, x, cy, c.tbSaved ? "保存済み" : "未保存", c.tbSaved ? C_TEXT : C_WARN, fs, 1);
            }, 1));
        } else {
            col0.add(new Item("スティック", (x, cy) -> {
                if (!c.valid) { infoText(g, x, cy, "—", C_DIM, fs, 1); return; }
                String[] longn = {"デジタル（4 方向キー）", "マウス", "アナログ"};
                int md = Math.min(c.joyMode, 2);
                infoText(g, x, cy, longn[md], md != 0 ? C_ACC2 : C_TEXT, fs, 1);
            }, 1));
            col0.add(new Item("デッドゾーン", (x, cy) -> {
                if (!c.valid) { infoText(g, x, cy, "—", C_DIM, fs, 1); return; }
                int[] dz = {c.dzDigital, c.dzMouse, c.dzAnalog};
                int md = Math.min(c.joyMode, 2);
                String v = dz[md] + "%";
                x += infoBar(g, x, cy, dz[md] / 100f, true, C_ACC, v, ui, fs, shortForm);
                infoText(g, x, cy, v, C_TEXT, fs, 0.85f);
            }, 1));
            col0.add(new Item("斜め入力", (x, cy) -> {
                if (!c.valid || c.version < 2) { infoText(g, x, cy, "—", C_DIM, fs, 1); return; }
                String[] dg = {"オフ", "オン 角度", "オン 軸別"};
                int d = Math.min(c.diag, 2);
                boolean on = c.joyMode == 0;
                x += infoText(g, x, cy, dg[d], on ? (d != 0 ? C_ACC2 : C_TEXT) : C_DIM, fs, 1) + 10;
                if (d == 2) {
                    float lo = m.info.diagThMin, hi = Math.max(lo + 1f, m.info.diagThMax);
                    String v = c.diagTh + "%";
                    x += infoBar(g, x, cy, (c.diagTh - lo) / (hi - lo), on, C_ACC, v, ui, fs, shortForm);
                    infoText(g, x, cy, v, on ? C_TEXT : C_DIM, fs, 0.85f);
                }
            }, 1));
            col1.add(new Item("キャリブ", (x, cy) -> {
                if (!c.valid) { infoText(g, x, cy + lh / 2, "—", C_DIM, fs, 1); return; }
                String[] cal1 = {"", "計測中", "計測中", "保存しました", "保存しました", "失敗", "既定値に戻しました"};
                String[] cal2 = {"", "触らずに待つ", "端に当てて回す", "中心と可動域", "中心のみ", "保存していません", ""};
                if (live && st.joyCal >= 1 && st.joyCal <= 6) {
                    int cc = st.joyCal == 5 ? C_WARN : C_ACC2;
                    infoText(g, x, cy, cal1[st.joyCal], cc, fs, 1);
                    if (!cal2[st.joyCal].isEmpty()) infoText(g, x, cy + lh, cal2[st.joyCal], cc, fs, 1);
                } else {
                    infoText(g, x, cy, c.calSaved ? "保存済み" : "未保存", c.calSaved ? C_TEXT : C_DIM, fs, 1);
                    infoText(g, x, cy + lh, c.calSaved ? (c.calSpanSaved ? "中心と可動域" : "中心のみ") : "既定値", c.calSaved ? C_TEXT : C_DIM, fs, 1);
                }
            }, 2));
            col1.add(new Item("マウス速度", (x, cy) -> {
                if (!c.valid) { infoText(g, x, cy, "—", C_DIM, fs, 1); return; }
                boolean on = c.joyMode == 1;
                float mxv = Math.max(1, m.info.speedMax);
                String v = c.joySpeed + " / " + m.info.speedMax;
                x += infoBar(g, x, cy, c.joySpeed / mxv, on, C_ACC2, v, ui, fs, shortForm);
                infoText(g, x, cy, v, on ? C_TEXT : C_DIM, fs, 0.85f);
            }, 1));
        }
        float[] frac = shortForm ? new float[] {0.56f, 0.44f} : new float[] {0.5f, 0.5f};
        float totalW = a.lw * u, gapw = (shortForm ? 0.2f : 0.3f) * ui;
        float x = L.X(0), labW = (shortForm ? 1.3f : 1.5f) * ui;
        List<List<Item>> groups = new ArrayList<>();
        groups.add(col0);
        groups.add(col1);
        for (int gi = 0; gi < 2; gi++) {
            float colW = totalW * frac[gi] - gapw / 2;
            if (gi > 0) {
                line(g, x + gapw / 2, y0, x + gapw / 2, y0 + 3 * lh, C_EDGE, 1);
                x += gapw;
            }
            int save = g.save();
            g.clipRect(x, y0 - 2, x + colW, y0 + 3 * lh + 4);
            colRight = x + colW;
            int row = 0;
            for (Item it : groups.get(gi)) {
                float cy = y0 + (row + 0.5f) * lh;
                row += it.rows;
                Txt.draw(g, it.head, x, cy + (it.rows - 1) * lh / 2, INF_HEAD * ui, C_DIM, false, 0);
                float lw2 = Math.max(labW, Txt.em(it.head, false) * INF_HEAD * ui + 0.12f * ui);
                it.body.draw(x + lw2, cy);
            }
            g.restoreToCount(save);
            x += colW;
        }
    }

    // ============================================================ タップダンスの行

    private void paintTdRow(Canvas g, Lay L, Model m, boolean live, int rowsAbove, boolean hide, TdNow t) {
        Geom.Arr a = L.a;
        if (m.info.valid && !m.info.tapDance) return;
        float ui = L.U * a.infoScale, fs = INF_FS * ui, lh = INF_LH * ui;
        float y = L.Y(a.infoY) + rowsAbove * lh;
        float x = L.X(0), W = a.lw * L.U;
        Txt.draw(g, "タップ", x, y + lh * 0.72f, INF_HEAD * ui, C_DIM, false, 0);
        Txt.draw(g, "ダンス", x, y + lh * 1.28f, INF_HEAD * ui, C_DIM, false, 0);
        float labW = Txt.em("タップ", false) * INF_HEAD * ui + 0.15f * ui;
        float cx0 = x + labW, avail = W - labW - 6 * 3, cwid = avail / 4;
        for (int i = 0; i < 4; i++) {
            RectF r = new RectF(cx0 + i * (cwid + 6), y + lh * 0.1f, cx0 + i * (cwid + 6) + cwid, y + lh * 1.9f);
            boolean on = t.active && i == t.act;
            fillRound(g, r, 6, on ? C_ACC : C_KEY);
            strokeRound(g, r, 6, on ? C_ACC : C_EDGE, 2, false);
            String head = TD_NAMES[i];
            if (on && t.count >= 3 && i == 0) head += " ×" + t.count;
            if (hide || !t.active) {
                float hs = hide && t.active ? fs * 0.75f : fs * 0.62f;
                if (!(hide && t.active)) Txt.draw(g, head, r.centerX(), r.top + lh * 0.42f, hs, on ? C_ON : C_DIM, true, 1);
                else Txt.draw(g, head, r.centerX(), r.centerY(), hs, on ? C_ON : C_DIM, true, 1);
                continue;
            }
            String k = t.idx < m.tdCount ? aliasText(tdAct(t, i)) : "?";
            float inner = r.width() - 0.2f * ui, kmax = fs * 1.05f;
            float ks = Math.min(kmax, Math.max(fs * 0.5f, inner / Math.max(Txt.em(k, true) * 1.08f, 0.1f)));
            if (Txt.em(k, true) * 1.08f * ks > inner) {
                int p = k.lastIndexOf('+');
                if (p >= 0) {
                    StringBuilder ab = new StringBuilder();
                    int s0 = 0, q;
                    while ((q = k.indexOf('+', s0)) >= 0 && q <= p) {
                        if (k.substring(s0, q).matches("右(Ctrl|Shift|Alt|GUI)")) { // 右側の修飾キーは「右CSAG」(「右」は初めの 1 回だけ)
                            if (ab.length() == 0) ab.append('右');
                            s0++;
                        }
                        ab.append(k.charAt(s0));
                        s0 = q + 1;
                    }
                    k = ab + "+" + k.substring(p + 1);
                }
                if (Txt.em(k, true) * 1.08f * ks > inner) { // まだ入らなければ、末尾を「…」にする
                    while (k.codePointCount(0, k.length()) > 1 && Txt.em(k + "…", true) * 1.08f * ks > inner) k = k.substring(0, k.offsetByCodePoints(k.length(), -1));
                    k += "…";
                }
            }
            int save = g.save();
            g.clipRect(r);
            float hs = Math.min(fs * 0.62f, (r.width() - 0.2f * ui) / Math.max(Txt.em(head, true) * 1.08f, 0.1f));
            Txt.draw(g, head, r.centerX(), r.top + lh * 0.42f, hs, on ? C_ON : C_DIM, true, 1);
            Txt.draw(g, k, r.centerX(), r.top + lh * 1.2f, ks, on ? C_ON : C_TEXT, true, 1);
            g.restoreToCount(save);
        }
    }

    // ============================================================ 本体

    @Override protected void onDraw(Canvas g) {
        int cw = getWidth(), ch = getHeight();
        if (cw <= 0 || ch <= 0) return;
        Model m = hub.snapshot(true);
        long now = SystemClock.uptimeMillis();
        Proto.State st = m.st;
        boolean live = m.link == Model.Link.OK || m.link == Model.Link.DEMO;
        boolean hide = hub.hideAll;
        boolean shadow = overlay && hub.ovShadow;
        int hold = hub.keyFadeMs;

        if (overlay) g.drawColor(Color.TRANSPARENT, PorterDuff.Mode.CLEAR);
        else g.drawColor(C_BG);

        Lay L = layout(m, cw, ch);
        Geom.Arr a = L.a;
        float u = L.U;

        if (overlay) {
            float rad = Math.min(0.25f * u, 8 * getResources().getDisplayMetrics().density);
            float rt = topJoined ? 0 : rad; // ヘッダーが出ている間は上の角を丸めない (つなぎ目に凹みを作らない)
            RectF all = new RectF(0, 0, cw, ch);
            if (a.caseN > 0) {
                // 実際の配置: 窓は四角のまま (四角の中はどこでもタッチを受ける) なので、その範囲を薄い下地と縁で見せる
                fillRound4(g, all, rt, rad, C_RANGE);
                sp.setColor(C_RANGE_EDGE);
                sp.setStrokeWidth(1f);
                sp.setPathEffect(null);
                g.drawPath(round4(new RectF(0.5f, 0.5f, cw - 0.5f, ch - 0.5f), rt, rad), sp);
                // タブの所まで外装の板を上に広げる
                float bx0 = L.X(a.casePts[0][0]) - 0.14f * u, bx1 = L.X(a.casePts[1][0]) + 0.14f * u;
                fillRound(g, new RectF(bx0, L.oy - (a.pad + tabsHU()) * u, bx1, L.Y(0.2f)), 0.25f * u, C_PLATE);
            } else {
                // 横・縦: 板を窓いっぱいに広げ、上のヘッダーと左右の端をそろえる
                fillRound4(g, all, rt, rad, C_PLATE);
            }
        }

        // ---- 動きの更新
        int[] newPress = new int[ROWS];
        for (int r = 0; r < ROWS; r++) {
            int down = st.matrix[r] | m.latch[r], edge = down & ~prevRaw[r];
            if (live) newPress[r] = edge;
            prevRaw[r] = st.matrix[r];
            for (int c = 0; c < COLS; c++) {
                if (!live || (down & (1 << c)) == 0) continue;
                if ((edge & (1 << c)) != 0 && hold > 150 && keyLit[r][c] != 0 && now - keyLit[r][c] < hold && !((st.matrix[r] & (1 << c)) != 0 && keyGap[r][c] > now))
                    keyGap[r][c] = now + 50;
                keyLit[r][c] = now;
            }
        }
        int newDir;
        {
            int dirs = 0;
            for (int d = 1; d <= 4; d++)
                if (live && ((Proto.dirMask(st.version, st.joyDir) & (1 << (d - 1))) != 0 || (m.dirLatch & (1 << d)) != 0)) { dirLit[d] = now; dirs |= 1 << d; }
            newDir = dirs & ~prevDirs;
            prevDirs = dirs;
        }
        if (!animInit || !live) { lastCw = m.encCwTotal; lastCcw = m.encCcwTotal; animInit = live; }
        int dCw = m.encCwTotal - lastCw, dCcw = m.encCcwTotal - lastCcw;
        lastCw = m.encCwTotal;
        lastCcw = m.encCcwTotal;
        int d = dCw - dCcw;
        int curLayer = live ? Proto.highestLayer(st.layerState, st.defaultLayerState) : 0;
        if (live && !follow) { // タブで別のレイヤーを見ている間に GBC24 を操作したら、有効なレイヤーに戻す
            boolean back = dCw != 0 || dCcw != 0 || newDir != 0;
            for (int r = 0; r < ROWS && !back; r++)
                for (int c = 0; c < COLS && !back; c++)
                    if ((newPress[r] & (1 << c)) != 0) {
                        int kc = 0;
                        if (m.keymapValid) {
                            int l = Math.min(curLayer, m.layerCount - 1);
                            kc = m.keymap[l][r][c];
                            while (kc == 0x0001 && l > 0) kc = m.keymap[--l][r][c];
                        }
                        if (!(kc >= 0x00D1 && kc <= 0x00D8)) back = true;
                    }
            if (back) follow = true;
        }
        int view = follow ? curLayer : Math.max(0, Math.min(viewLayer, Math.max(0, Math.min(m.layerCount, 4) - 1)));
        if (m.keymapValid) view = Math.min(view, m.layerCount - 1);
        viewShown = view;
        if (dCw != 0 || dCcw != 0) {
            int side = d > 0 ? 1 : (d < 0 ? -1 : turnSide);
            boolean fresh = turnCount == 0 || now - lastTurn > hub.dialFadeMs + DIAL_FADE_LEN || side != turnSide;
            if (fresh) { runStart = needle; turnCount = 0; }
            needle += d * 15f;
            turnCount += dCw + dCcw;
            turnSide = side;
            lastTurn = now;
        }
        if (turnCount != 0 && now - lastTurn > hub.dialFadeMs + DIAL_FADE_LEN) turnCount = 0;
        shown += (needle - shown) * 0.45f;
        if (Math.abs(needle - shown) < 0.2f) shown = needle;
        {
            int dx = m.tbX - lastTbX, dy = m.tbY - lastTbY;
            lastTbX = m.tbX;
            lastTbY = m.tbY;
            if (dx != 0 || dy != 0) { flowX = flowX * 0.6f + dx * 0.4f; flowY = flowY * 0.6f + dy * 0.4f; lastRoll = now; }
        }

        TdNow td = tdNow(m, live, now);
        parts.clear();
        paintTabs(g, L, cw, m, live, view, hide);
        paintPlate(g, L);

        // ---- キー (メイン 22 キーと Del・F)
        for (Geom.K k : a.keys) {
            Labels.Lbl[] lu = labelAt(m, view, k.r, k.c);
            Labels.Lbl l = lu[0];
            boolean kh = hub.isHid(view, Hub.hidBit(k.r, k.c));
            if (!hide && !(overlay && kh) && td.active && m.keymapValid && m.keymap[view][k.r][k.c] == 0x5700 + td.idx && td.idx < m.tdCount) {
                l = l.copy();
                l.main.clear();
                int ac = tdAct(td, td.act);
                if (hub.aliasOf(ac) != null) l.main.add(aliasText(ac)); else l.main.addAll(Labels.nameLines(ac));
                l.top.clear();
                l.sub.clear();
                l.sub.add(TD_NAMES[td.act]);
            }
            KeyLook kl = new KeyLook();
            kl.lit = lit(k.r, k.c, live, now, hold);
            kl.blink = unlockKey(m, k.r, k.c, now);
            kl.hide = hide || (kh && (overlay || !hub.showHiddenNormal));
            kl.faint = !kl.hide && kh;
            if (m.keymapValid) l = flickLook(m, m.keymap[Math.min(view, m.layerCount - 1)][k.r][k.c], l, kl, live && (st.matrix[k.r] & (1 << k.c)) != 0, k.r, k.c);
            drawKey(g, L, k.x, k.y, k.w, k.h, l, lu[1], kl, shadow);
            parts.add(new Part(new RectF(L.X(k.x), L.Y(k.y), L.X(k.x + k.w), L.Y(k.y + k.h)), k.r, k.c, -1));
        }

        int pointing = live ? st.pointing : (m.info.valid ? m.info.pointing : Proto.PT_JOYSTICK);
        if (pointing != Proto.PT_TRACKBALL) {
            boolean digital = !live || st.joyMode == 0;
            for (int i = 0; i < 4; i++) {
                Geom.K k = a.cross[i];
                Labels.Lbl[] lu = labelAt(m, view, k.r, k.c);
                KeyLook kl = new KeyLook();
                kl.lit = live && digital && now - dirLit[i + 1] < hold;
                kl.dim = !digital;
                kl.alpha = digital ? 1f : 0.35f;
                boolean kh = hub.isHid(view, Hub.hidBit(k.r, k.c));
                kl.hide = hide || (kh && (overlay || !hub.showHiddenNormal));
                kl.faint = !kl.hide && kh;
                drawKey(g, L, k.x, k.y, k.w, k.h, lu[0], lu[1], kl, shadow);
                parts.add(new Part(new RectF(L.X(k.x), L.Y(k.y), L.X(k.x + k.w), L.Y(k.y + k.h)), k.r, k.c, -1));
            }
            float cx = L.X(a.stickX), cy = L.Y(a.stickY), R = 0.46f * u, travel = 0.24f * u, kr = 0.22f * u;
            circle(g, cx, cy, R, C_KEY);
            ring(g, cx, cy, R, C_EDGE, 0.03f * u, false);
            double nx = 0, ny = 0;
            int dz = 54;
            if (m.cfg.valid) {
                dz = st.joyMode == 0 ? m.cfg.dzDigital : (st.joyMode == 1 ? m.cfg.dzMouse : m.cfg.dzAnalog);
                if (live) {
                    nx = Proto.joyNorm(st.joyRawX, m.cfg.centerX, m.cfg.spanXn, m.cfg.spanXp);
                    ny = Proto.joyNorm(st.joyRawY, m.cfg.centerY, m.cfg.spanYn, m.cfg.spanYp);
                    double mag = Math.sqrt(nx * nx + ny * ny);
                    if (mag > 1.0) { nx /= mag; ny /= mag; }
                }
            }
            float dr = travel * dz / 100f;
            ring(g, cx, cy, dr, Color.argb(187, 255, 255, 255), 1.5f, true);
            float kx = cx + (float) nx * travel, ky = cy - (float) ny * travel;
            boolean moving = !digital && Math.sqrt(nx * nx + ny * ny) > dz / 100.0;
            if (moving) line(g, cx, cy, kx, ky, C_ACC2, 4);
            circle(g, kx, ky, kr, moving ? C_ACC2 : C_KNOB);
            ring(g, kx, ky, kr, moving ? C_ACC2 : C_TEXT, 0.025f * u, false);
            // 押込の丸
            boolean push = lit(4, 3, live, now, hold);
            float pd = 1.1f * u, px = L.X(a.pushX), py = L.Y(a.pushY);
            boolean ph = hub.isHid(view, Hub.hidBit(4, 3));
            boolean phide = hide || (ph && (overlay || !hub.showHiddenNormal));
            parts.add(new Part(new RectF(px - pd / 2, py - pd / 2, px + pd / 2, py + pd / 2), 4, 3, -1));
            if (shadow) circle(g, px + 0.025f * u, py + 0.045f * u, pd / 2, Color.argb(90, 0, 0, 0));
            if (!phide) Txt.draw(g, "押込", px, py - pd / 2 - 0.18f * u, 0.2f * u, push ? C_PUSH : C_CAP, true, 1);
            circle(g, px, py, pd / 2, push ? C_PUSH : C_KEY);
            ring(g, px, py, pd / 2, push ? C_PUSH : C_EDGE, 0.03f * u, false);
            if (unlockKey(m, 4, 3, now)) ring(g, px, py, pd / 2, C_ACC2, 0.07f * u, false);
            if (phide) Txt.draw(g, "押込", px, py, 0.24f * u, push ? C_ON : C_CAP, true, 1);
            else {
                Labels.Lbl[] pl = labelAt(m, view, 4, 3);
                float fw = u - 2 * GAP * u - 2 * KPAD * u;
                Txt.label(g, pl[1] != null ? pl[1] : pl[0], px - fw / 2, py - fw / 2, fw, fw, KMAX * u, withA(push ? C_ON : C_TEXT, ph ? 0.45f : 1f));
                if (ph) hidMark(g, px + pd * 0.42f, py - pd * 0.5f, 0.2f * u);
            }
        } else {
            float cx = L.X(a.stickX + 0.05f), cy = L.Y(a.stickY - 0.25f), R = 1.2f * u, spc = 0.3f * u;
            boolean scroll = live && st.tbScroll;
            circle(g, cx, cy, R, C_KEY);
            int save = g.save();
            Path clip = new Path();
            clip.addCircle(cx, cy, R, Path.Direction.CW);
            g.clipPath(clip);
            float kk = u * 0.004f;
            float ox = (-m.tbX * kk) % spc, oy = (-m.tbY * kk) % spc;
            fp.setColor(scroll ? C_ACC2 : C_KNOB);
            fp.setShader(null);
            for (float yy = -R - spc; yy <= R + spc; yy += spc)
                for (float xx = -R - spc; xx <= R + spc; xx += spc) {
                    float ppx = xx + ox, ppy = yy + oy;
                    float d2 = (ppx * ppx + ppy * ppy) / (R * R);
                    if (d2 >= 1) continue;
                    float rr = 0.055f * u * (0.25f + 0.75f * (float) Math.sqrt(1 - d2));
                    g.drawCircle(cx + ppx, cy + ppy, rr, fp);
                }
            fp.setShader(new RadialGradient(cx - R * 0.24f, cy - R * 0.36f, R, Color.argb(18, 255, 255, 255), Color.argb(0, 255, 255, 255), Shader.TileMode.CLAMP));
            g.drawCircle(cx, cy, R, fp);
            fp.setShader(null);
            g.restoreToCount(save);
            ring(g, cx, cy, R, scroll ? C_ACC2 : C_EDGE, 0.045f * u, false);
            if (scroll) Txt.draw(g, "スクロール", cx, cy + R + 0.19f * u, 0.2f * u, C_ACC2, true, 1);
            else if (live && now - lastRoll < 200 && (Math.abs(flowX) + Math.abs(flowY)) > 0.5f) {
                double ang = Math.atan2(flowY, -flowX);
                float c0 = (float) Math.cos(ang), s0 = (float) Math.sin(ang);
                float x1 = cx - c0 * 0.35f * u, y1 = cy - s0 * 0.35f * u, x2 = cx + c0 * 0.35f * u, y2 = cy + s0 * 0.35f * u;
                line(g, x1, y1, x2, y2, C_ACC2, 0.06f * u);
                Path head = new Path();
                float hl = 0.16f * u, hw = 0.11f * u;
                head.moveTo(x2 + c0 * hl * 0.3f, y2 + s0 * hl * 0.3f);
                head.lineTo(x2 - c0 * hl - s0 * hw, y2 - s0 * hl + c0 * hw);
                head.lineTo(x2 - c0 * hl + s0 * hw, y2 - s0 * hl - c0 * hw);
                head.close();
                fp.setColor(C_ACC2);
                g.drawPath(head, fp);
                circle(g, cx, cy, 0.1f * u, C_ACC2);
            }
            if (live && !st.tbHaveBall) Txt.draw(g, "センサー未検出", cx, cy, 0.24f * u, C_WARN, true, 1);
        }

        paintDial(g, L, m, view, live, now, lit(4, 2, live, now, hold), hide, shadow);
        if (unlockKey(m, 4, 2, now)) ring(g, L.X(a.dialX), L.Y(a.dialY), a.dialR * u, C_ACC2, 0.07f * u, false);

        // ---- 情報欄 (アンロック中は案内と進み具合)
        if (m.link == Model.Link.UNLOCKING) {
            paintUnlock(g, L, m);
        } else {
            int rows = infoRows();
            if (rows > 0) paintInfo(g, L, m, live, pointing);
            else if (tdRowOn(m) && a.caseN == 0) line(g, L.X(0), L.Y(a.infoY - 0.2f), L.X(a.lw), L.Y(a.infoY - 0.2f), C_EDGE, 1);
            if (tdRowOn(m)) paintTdRow(g, L, m, live, rows, hide, td);
        }

        paintStatus(g, L, m, live, cw, ch);

        if (animating(now) || m.link == Model.Link.UNLOCKING) postInvalidateOnAnimation();
    }

    private boolean lit(int r, int c, boolean live, long now, int hold) {
        return live && keyLit[r][c] != 0 && now - keyLit[r][c] < hold && !(keyGap[r][c] > now);
    }

    private static boolean unlockKey(Model m, int r, int c, long now) {
        if (m.link != Model.Link.UNLOCKING) return false;
        for (int i = 0; i < m.unlockKeyCount; i++)
            if (m.unlockKeys[i][0] == r && m.unlockKeys[i][1] == c) return (now / 300) % 2 == 0;
        return false;
    }

    private void paintUnlock(Canvas g, Lay L, Model m) {
        Geom.Arr a = L.a;
        float u = L.U, ui = u * a.infoScale;
        if (a.caseN == 0) line(g, L.X(0), L.Y(a.infoY - 0.2f), L.X(a.lw), L.Y(a.infoY - 0.2f), C_EDGE, 1);
        float frac = Math.max(0f, Math.min(1f, (float) (m.unlockMax - m.unlockCounter) / Math.max(1, m.unlockMax)));
        float y0 = L.Y(a.infoY), W = a.lw * u;
        String msg = "水色の枠のキーを、棒がいっぱいになるまで押し続けてください";
        Txt.draw(g, "Vial のアンロック中", L.X(0), y0 + 0.2f * ui, 0.26f * ui, C_ACC2, true, 0);
        float ms = Math.min(0.21f * ui, W / Math.max(Txt.em(msg, false), 0.1f));
        Txt.draw(g, msg, L.X(0), y0 + 0.55f * ui, ms, C_TEXT, false, 0);
        float by = y0 + 0.82f * ui;
        float bh = 0.22f * ui, pw = Txt.em("100%", true) * 0.22f * ui + 0.15f * ui;
        RectF bar = new RectF(L.X(0), by, L.X(0) + W - pw, by + bh);
        fillRound(g, bar, bh / 2, C_KEY);
        strokeRound(g, bar, bh / 2, C_EDGE, 1, false);
        if (frac > 0) fillRound(g, new RectF(bar.left, bar.top, bar.left + Math.max(bh, bar.width() * frac), bar.bottom), bh / 2, C_ACC2);
        Txt.draw(g, Math.round(frac * 100) + "%", L.X(0) + W, by + bh / 2, 0.22f * ui, C_ACC2, true, 2);
    }

    /** 接続の状態の知らせ */
    private void paintStatus(Canvas g, Lay L, Model m, boolean live, int cw, int ch) {
        float u = L.U;
        Geom.Arr a = L.a;
        if (overlay) {
            if (live || m.link == Model.Link.UNLOCKING) return;
            Path veilPath = new Path();
            if (a.caseN > 0) veilPath.addPath(casePath(L));
            else veilPath.addRoundRect(new RectF(L.X(-0.24f), L.Y(-0.24f), L.X(a.lw + 0.24f), L.Y(L.lh + 0.24f)), 0.25f * u, 0.25f * u, Path.Direction.CW);
            veilPath.addCircle(L.X(a.dialX), L.Y(a.dialY), a.dialR * u, Path.Direction.CW);
            fp.setColor(Color.argb(150, 0x20, 0x21, 0x24));
            g.drawPath(veilPath, fp);
            String word = m.link == Model.Link.OFF ? "切断中" : (m.link == Model.Link.LOCKED ? "Vial がロック中" : "一時停止中");
            float fs = 0.26f * u, w = Txt.em(word, true) * fs + 0.6f * u;
            RectF r = new RectF((cw - w) / 2, L.oy + 0.3f * u, (cw + w) / 2, L.oy + 0.85f * u);
            fillRound(g, r, 0.12f * u, Color.argb(235, 0x2A, 0x2D, 0x32));
            Txt.draw(g, word, cw / 2f, r.centerY(), fs, C_CAP, true, 1);
            return;
        }
        helpHit = null;
        String msg = null, msg2 = null;
        switch (m.link) {
            case DISCONNECTED: msg = "GBC24 が見つかりません"; msg2 = "タップすると、つなぎ方の確かめ方が出ます"; break;
            case NO_PERMISSION: msg = "USB の使用を許可してください"; msg2 = "出てきた確認で「OK」（出ないときはつなぎ直す）"; break;
            case CONNECTING: msg = "読み取り中…"; break;
            case LOCKED: msg = "Vial がロック中"; msg2 = "上の水色の鍵のアイコンから外せます"; break;
            case UNSUPPORTED: msg = "このファームは入力表示に対応していません"; msg2 = "ファームウェアを最新版にしてください"; break;
            case TOO_NEW: msg = "ファームがこのアプリより新しい版です"; msg2 = "アプリを新しくしてください"; break;
            case OFF: msg = "切断中"; msg2 = "上の差し込みのアイコンを押すと戻ります"; break;
            default: break;
        }
        if (msg == null) return;
        fp.setColor(Color.argb(140, 0x20, 0x21, 0x24));
        g.drawRect(0, L.oy - (a.pad + tabsHU()) * u, cw, ch, fp);
        float emMax = Math.max(Txt.em(msg, true), msg2 != null ? Txt.em(msg2, true) * 0.8f : 0f);
        float fs = Math.min(0.3f * u, (cw * 0.96f - 0.8f * u) / Math.max(emMax, 0.1f));
        float w = emMax * fs + 0.8f * u, h = (msg2 != null ? 1.15f : 0.75f) * u;
        RectF r = new RectF((cw - w) / 2, L.oy + 0.4f * u, (cw + w) / 2, L.oy + 0.4f * u + h);
        fillRound(g, r, 0.14f * u, Color.argb(245, 0x2A, 0x2D, 0x32));
        strokeRound(g, r, 0.14f * u, m.link == Model.Link.OFF || m.link == Model.Link.CONNECTING ? C_EDGE : C_WARN, 2, false);
        Txt.draw(g, msg, cw / 2f, r.top + 0.37f * u, fs, C_TEXT, true, 1);
        if (msg2 != null) Txt.draw(g, msg2, cw / 2f, r.top + 0.8f * u, fs * 0.8f, C_ACC2, true, 1);
        if (m.link == Model.Link.DISCONNECTED) helpHit = r;
    }

    // ============================================================ タッチ

    private float downX, downY;
    private boolean moved;

    /** オーバーレイでは窓を動かすために外へ渡す */
    public interface OnDrag { void onDrag(MotionEvent e); }
    private OnDrag onDrag;
    public void setOnDrag(OnDrag d) { onDrag = d; }

    public void setTopJoined(boolean on) { if (topJoined != on) { topJoined = on; invalidate(); } }

    @Override public boolean onTouchEvent(MotionEvent e) {
        if (onDrag != null) onDrag.onDrag(e);
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                downX = e.getRawX(); downY = e.getRawY(); moved = false;
                return true;
            case MotionEvent.ACTION_POINTER_DOWN:
                moved = true; // 2 本指の操作のあとはタップとして扱わない
                return true;
            case MotionEvent.ACTION_MOVE:
                if (Math.abs(e.getRawX() - downX) > 12 || Math.abs(e.getRawY() - downY) > 12) moved = true;
                return true;
            case MotionEvent.ACTION_UP:
                if (!moved) tap(e.getX(), e.getY());
                return true;
            default:
                return true;
        }
    }

    private RectF helpHit;
    private Runnable onHelp;
    public void setOnHelp(Runnable r) { onHelp = r; }

    private void tap(float x, float y) {
        if (helpHit != null && onHelp != null && helpHit.contains(x, y)) { onHelp.run(); return; }
        for (TabHit t : tabHits)
            if (t.r.contains(x, y)) {
                Model m = hub.snapshot(false);
                boolean live = m.link == Model.Link.OK || m.link == Model.Link.DEMO;
                int cur = live ? Proto.highestLayer(m.st.layerState, m.st.defaultLayerState) : -1;
                viewLayer = t.layer;
                follow = t.layer == cur;
                invalidate();
                return;
            }
        if (overlay && hub.ovLock) return;
        for (Part p : parts)
            if (p.r.contains(x, y)) {
                if (onPart != null) onPart.onPart(viewShown, p.row, p.col, p.enc);
                return;
            }
    }

    public int shownLayer() { return viewShown; }

    private float dp(float v) { return v * getResources().getDisplayMetrics().density; }
}
