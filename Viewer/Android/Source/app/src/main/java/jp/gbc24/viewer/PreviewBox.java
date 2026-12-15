package jp.gbc24.viewer;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.view.View;
import android.widget.FrameLayout;

/**
 * オーバーレイの設定の画面に出す「見本」。後ろに市松模様 (透け具合が分かる格子) を敷き、
 * その上にオーバーレイと同じ描き方の窓を、設定どおりの濃さで出す。触っても何も起きない
 */
final class PreviewBox extends FrameLayout {
    private final Hub hub;
    private final ViewerView view;
    private final Paint p = new Paint();
    private final int cell, pad, maxH;
    private final Runnable changed = () -> post(this::refresh);

    PreviewBox(Context c) {
        super(c);
        hub = Hub.get(c);
        float d = c.getResources().getDisplayMetrics().density;
        cell = Math.round(8 * d);
        pad = Math.round(12 * d);
        maxH = Math.round(230 * d);
        setWillNotDraw(false);
        view = new ViewerView(c, true);
        view.setOnTouchListener((v, e) -> true); // 見本は触っても何も起きない
        addView(view);
        refresh();
    }

    @Override protected void onAttachedToWindow() { super.onAttachedToWindow(); hub.addListener(changed); }

    @Override protected void onDetachedFromWindow() { hub.removeListener(changed); super.onDetachedFromWindow(); }

    /** 濃さと大きさを今の設定に合わせる */
    private void refresh() {
        float a = hub.ovOpacity / 100f;
        if (hub.ovTouchThrough && android.os.Build.VERSION.SDK_INT >= 31) a = Math.min(a, 0.8f); // 本物と同じく、タッチを通す間は 80% まで
        view.setAlpha(a);
        requestLayout();
        view.invalidate();
    }

    @Override protected void onMeasure(int ws, int hs) {
        int w = MeasureSpec.getSize(ws);
        float aspect = view.aspect();
        int cw = w - 2 * pad, ch = Math.round(cw * aspect);
        if (ch + 2 * pad > maxH) { ch = maxH - 2 * pad; cw = Math.round(ch / aspect); }
        view.measure(MeasureSpec.makeMeasureSpec(cw, MeasureSpec.EXACTLY), MeasureSpec.makeMeasureSpec(ch, MeasureSpec.EXACTLY));
        setMeasuredDimension(w, ch + 2 * pad);
    }

    @Override protected void onLayout(boolean changed, int l, int t, int r, int b) {
        int cw = view.getMeasuredWidth(), ch = view.getMeasuredHeight();
        int x = (r - l - cw) / 2;
        view.layout(x, pad, x + cw, pad + ch);
    }

    @Override protected void onDraw(Canvas g) {
        int w = getWidth(), h = getHeight();
        for (int y = 0; y < h; y += cell)
            for (int x = 0; x < w; x += cell) {
                p.setColor(((x / cell + y / cell) % 2 == 0) ? 0xFFE6E6E6 : 0xFFC8C8C8);
                g.drawRect(x, y, Math.min(x + cell, w), Math.min(y + cell, h), p);
            }
    }
}
