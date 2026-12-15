package jp.gbc24.viewer;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.DashPathEffect;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.view.View;

/**
 * ヘッダーと状態アイコンの絵 (PC 版・ブラウザ版と同じ絵と見え方)。
 * オンは橙に塗る、オフは普通、押せないときは薄く出す。
 * 0 鍵 (ロック) / 1 矢印と点線 (タッチを通す) / 3 「隠」(全部隠す)
 */
final class StateIcon extends View {
    static final int LOCK = 0, TOUCH = 1, HIDE = 3, MOVE = 10, APP = 11, PLUG = 12, REFRESH = 13, GEAR = 14, LAYERS = 15, UNLOCK = 16, MINUS = 17, PLUS = 18, CLOSE = 19;
    private boolean slash; // 線を引く (切断中の差し込み)

    void setSlash(boolean v) {
        if (slash != v) { slash = v; invalidate(); }
    }
    private final int kind;
    private boolean on;  // オン (橙)
    private boolean dim; // 押せない (薄く)
    private final Paint fp = new Paint(Paint.ANTI_ALIAS_FLAG), sp = new Paint(Paint.ANTI_ALIAS_FLAG);

    StateIcon(Context c, int kind) {
        super(c);
        this.kind = kind;
        Txt.init(c);
        fp.setStyle(Paint.Style.FILL);
        sp.setStyle(Paint.Style.STROKE);
        sp.setStrokeJoin(Paint.Join.ROUND);
        sp.setStrokeCap(Paint.Cap.ROUND);
    }

    void setOn(boolean v) {
        if (on != v) { on = v; invalidate(); }
    }

    void setDim(boolean v) {
        if (dim != v) { dim = v; invalidate(); }
    }

    @Override protected void onDraw(Canvas g) {
        float s = Math.min(getWidth(), getHeight()) - 2;
        float x0 = (getWidth() - s) / 2, y0 = (getHeight() - s) / 2;
        // 絵は 24 マスの一辺を箱の 1.08 倍に (PC 版と同じ割合。絵の周りには余白がある)
        float cx = x0 + s / 2, cy = y0 + s / 2, q = s * 0.54f;
        RectF r = new RectF(x0, y0, x0 + s, y0 + s);
        fp.setColor(on ? ViewerView.C_ACC : ViewerView.C_KEY);
        g.drawRoundRect(r, s * 0.16f, s * 0.16f, fp);
        sp.setColor(on ? ViewerView.C_ACC : dim ? Txt.alpha(ViewerView.C_EDGE, 0.5f) : ViewerView.C_EDGE);
        sp.setStrokeWidth(Math.max(1f, s * 0.045f));
        sp.setPathEffect(null);
        g.drawRoundRect(r, s * 0.16f, s * 0.16f, sp);
        int c = on ? ViewerView.C_ON : dim ? ViewerView.C_DIM : ViewerView.C_TEXT; // 今は押せない: 箱はそのまま、縁は半分の濃さ、絵は灰色 (PC 版と同じ);
        fp.setColor(c);
        sp.setColor(c);
        if (kind == LOCK) {
            RectF body = new RectF(cx - q * 0.42f, cy - q * 0.05f, cx + q * 0.42f, cy + q * 0.55f);
            g.drawRoundRect(body, q * 0.1f, q * 0.1f, fp);
            sp.setStrokeWidth(q * 0.13f);
            g.drawArc(new RectF(cx - q * 0.27f, cy - q * 0.55f, cx + q * 0.27f, cy + q * 0.2f), 180, 180, false, sp);
            g.drawLine(cx - q * 0.27f, cy - q * 0.17f, cx - q * 0.27f, cy - q * 0.02f, sp);
            g.drawLine(cx + q * 0.27f, cy - q * 0.17f, cx + q * 0.27f, cy - q * 0.02f, sp);
        } else if (kind == TOUCH) {
            float[][] pa = {{-0.38f, -0.6f}, {-0.38f, 0.3f}, {-0.15f, 0.1f}, {0.02f, 0.48f}, {0.16f, 0.42f}, {-0.01f, 0.04f}, {0.3f, 0.04f}};
            Path p = new Path();
            for (int i = 0; i < pa.length; i++) {
                float px = cx + q * pa[i][0], py = cy + q * pa[i][1];
                if (i == 0) p.moveTo(px, py); else p.lineTo(px, py);
            }
            p.close();
            sp.setStrokeWidth(q * 0.09f);
            g.drawPath(p, sp);
            sp.setStrokeWidth(q * 0.08f);
            sp.setPathEffect(new DashPathEffect(new float[] {0.01f, q * 0.16f}, 0)); // 点線
            g.drawLine(cx + q * 0.45f, cy - q * 0.55f, cx + q * 0.45f, cy + q * 0.6f, sp);
            sp.setPathEffect(null);
        } else if (kind == MOVE) { // 4 方向の矢印 (窓を動かすつまみ)
            sp.setStrokeWidth(q * 0.1f);
            float a = q * 0.62f, h = q * 0.2f;
            g.drawLine(cx - a, cy, cx + a, cy, sp);
            g.drawLine(cx, cy - a, cx, cy + a, sp);
            for (int i = 0; i < 4; i++) {
                float dx = i == 0 ? 1 : (i == 1 ? -1 : 0), dy = i == 2 ? 1 : (i == 3 ? -1 : 0);
                float tx = cx + dx * a, ty = cy + dy * a;
                g.drawLine(tx, ty, tx - dx * h + dy * h, ty - dy * h + dx * h, sp);
                g.drawLine(tx, ty, tx - dx * h - dy * h, ty - dy * h - dx * h, sp);
            }
        } else if (kind == APP) { // 四角から右上へ出る矢印 (アプリを開く)
            sp.setStrokeWidth(q * 0.1f);
            Path p = new Path();
            p.moveTo(cx + q * 0.05f, cy - q * 0.5f);
            p.lineTo(cx - q * 0.5f, cy - q * 0.5f);
            p.lineTo(cx - q * 0.5f, cy + q * 0.5f);
            p.lineTo(cx + q * 0.5f, cy + q * 0.5f);
            p.lineTo(cx + q * 0.5f, cy - q * 0.05f);
            g.drawPath(p, sp);
            g.drawLine(cx - q * 0.08f, cy + q * 0.08f, cx + q * 0.62f, cy - q * 0.62f, sp);
            g.drawLine(cx + q * 0.62f, cy - q * 0.62f, cx + q * 0.22f, cy - q * 0.62f, sp);
            g.drawLine(cx + q * 0.62f, cy - q * 0.62f, cx + q * 0.62f, cy - q * 0.22f, sp);
        } else if (kind == PLUG) { // 差し込み (接続)。切断中は斜めの線
            sp.setStrokeWidth(q * 0.1f);
            g.drawRoundRect(new RectF(cx - q * 0.32f, cy - q * 0.12f, cx + q * 0.32f, cy + q * 0.3f), q * 0.1f, q * 0.1f, fp);
            g.drawLine(cx - q * 0.16f, cy - q * 0.12f, cx - q * 0.16f, cy - q * 0.5f, sp);
            g.drawLine(cx + q * 0.16f, cy - q * 0.12f, cx + q * 0.16f, cy - q * 0.5f, sp);
            g.drawLine(cx, cy + q * 0.3f, cx, cy + q * 0.6f, sp);
            if (slash) {
                sp.setColor(ViewerView.C_WARN);
                sp.setStrokeWidth(q * 0.12f);
                g.drawLine(cx - q * 0.58f, cy + q * 0.58f, cx + q * 0.58f, cy - q * 0.58f, sp);
            }
        } else if (kind == REFRESH) { // 回る矢印 (読み直す)
            float rr = q * 0.48f;
            sp.setStrokeWidth(q * 0.11f);
            g.drawArc(new RectF(cx - rr, cy - rr, cx + rr, cy + rr), 20, 290, false, sp);
            double th = Math.toRadians(310);
            float px = cx + rr * (float) Math.cos(th), py = cy + rr * (float) Math.sin(th);
            float tx = -(float) Math.sin(th), ty = (float) Math.cos(th); // 時計回りの向き
            float nx = (float) Math.cos(th), ny = (float) Math.sin(th);
            float L = q * 0.3f;
            Path p = new Path();
            p.moveTo(px + tx * L * 0.6f, py + ty * L * 0.6f);
            p.lineTo(px - tx * L * 0.4f + nx * L * 0.5f, py - ty * L * 0.4f + ny * L * 0.5f);
            p.lineTo(px - tx * L * 0.4f - nx * L * 0.5f, py - ty * L * 0.4f - ny * L * 0.5f);
            p.close();
            g.drawPath(p, fp);
        } else if (kind == GEAR) { // 歯車 (設定)
            sp.setStrokeWidth(q * 0.13f);
            g.drawCircle(cx, cy, q * 0.3f, sp);
            sp.setStrokeWidth(q * 0.17f);
            sp.setStrokeCap(Paint.Cap.BUTT);
            for (int i = 0; i < 8; i++) {
                double a = Math.toRadians(i * 45);
                g.drawLine(cx + q * 0.36f * (float) Math.cos(a), cy + q * 0.36f * (float) Math.sin(a),
                        cx + q * 0.58f * (float) Math.cos(a), cy + q * 0.58f * (float) Math.sin(a), sp);
            }
            sp.setStrokeCap(Paint.Cap.ROUND);
        } else if (kind == LAYERS) { // 重なった板 (オーバーレイの設定)
            sp.setStrokeWidth(q * 0.1f);
            Path lo = new Path();
            lo.moveTo(cx - q * 0.55f, cy + q * 0.15f);
            lo.lineTo(cx, cy + q * 0.45f);
            lo.lineTo(cx + q * 0.55f, cy + q * 0.15f);
            g.drawPath(lo, sp);
            Path up = new Path();
            up.moveTo(cx, cy - q * 0.5f);
            up.lineTo(cx + q * 0.55f, cy - q * 0.15f);
            up.lineTo(cx, cy + q * 0.2f);
            up.lineTo(cx - q * 0.55f, cy - q * 0.15f);
            up.close();
            g.drawPath(up, fp);
        } else if (kind == UNLOCK) { // 開いた鍵 (Vial のアンロック)。目立つように水色
            fp.setColor(ViewerView.C_ACC2);
            sp.setColor(ViewerView.C_ACC2);
            RectF body = new RectF(cx - q * 0.42f, cy - q * 0.05f, cx + q * 0.42f, cy + q * 0.55f);
            g.drawRoundRect(body, q * 0.1f, q * 0.1f, fp);
            sp.setStrokeWidth(q * 0.13f);
            g.drawArc(new RectF(cx - q * 0.05f, cy - q * 0.75f, cx + q * 0.49f, cy), 180, 180, false, sp);
            g.drawLine(cx + q * 0.49f, cy - q * 0.37f, cx + q * 0.49f, cy - q * 0.2f, sp);
        } else if (kind == MINUS || kind == PLUS) { // −・＋ (PC 版と同じ線)
            sp.setStrokeWidth(q * 0.139f);
            g.drawLine(cx - q * 0.5f, cy, cx + q * 0.5f, cy, sp);
            if (kind == PLUS) g.drawLine(cx, cy - q * 0.5f, cx, cy + q * 0.5f, sp);
        } else if (kind == CLOSE) { // × (閉じる。PC 版の終了と同じ線)
            sp.setStrokeWidth(q * 0.139f);
            float a = q * 0.458f;
            g.drawLine(cx - a, cy - a, cx + a, cy + a, sp);
            g.drawLine(cx + a, cy - a, cx - a, cy + a, sp);
        } else {
            Txt.drawCentered(g, "隠", cx, cy, q * 2 * 0.62f, c, true); // PC 版と同じ大きさ。字の形の真ん中を箱の真ん中に
        }
    }
}
