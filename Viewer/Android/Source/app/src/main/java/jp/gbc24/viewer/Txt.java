package jp.gbc24.viewer;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.os.Build;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;

/** 文字の計測と描画 (PC 版 text.cpp の移植)。フォントはアプリに入れた Noto Sans JP */
final class Txt {
    private Txt() {}

    private static Typeface regular, bold;
    private static final Paint mp = new Paint(Paint.ANTI_ALIAS_FLAG);
    private static final Paint dp = new Paint(Paint.ANTI_ALIAS_FLAG);
    @SuppressWarnings("unchecked")
    private static final HashMap<String, Float>[] cache = new HashMap[] {new HashMap<String, Float>(), new HashMap<String, Float>()};

    static synchronized void init(Context c) {
        if (regular != null) return;
        regular = load(c, "fonts/NotoJP-Regular.ttf", Typeface.DEFAULT);
        bold = load(c, "fonts/NotoJP-Bold.ttf", Typeface.DEFAULT_BOLD);
        dp.setSubpixelText(true);
        mp.setSubpixelText(true);
    }

    private static Typeface load(Context c, String path, Typeface def) {
        try {
            if (Build.VERSION.SDK_INT >= 26)
                return new Typeface.Builder(c.getAssets(), path).setFallback("sans-serif").build();
            return Typeface.createFromAsset(c.getAssets(), path);
        } catch (Exception e) {
            return def;
        }
    }

    static Typeface face(boolean b) { return b ? bold : regular; }

    /** 文字の大きさ 1px あたりの幅 */
    static synchronized float em(String s, boolean b) {
        HashMap<String, Float> m = cache[b ? 1 : 0];
        Float v = m.get(s);
        if (v != null) return v;
        mp.setTypeface(face(b));
        mp.setTextSize(100);
        float w = mp.measureText(s) / 100f;
        if (m.size() > 4000) m.clear();
        m.put(s, w);
        return w;
    }

    /** x はそろえ方 (align: 0 左 / 1 中央 / 2 右) の基準。cy は字の見た目の中心 */
    static void draw(Canvas g, String s, float x, float cy, float size, int color, boolean b, int align) {
        if (s == null || s.isEmpty() || size < 1) return;
        float w = em(s, b) * size;
        float left = align == 1 ? x - w / 2 : (align == 2 ? x - w : x);
        dp.setTypeface(face(b));
        dp.setTextSize(size);
        dp.setColor(color);
        g.drawText(s, left, cy + 0.38f * size, dp); // 字の見た目の中心はベースラインから 0.38 字分上
    }

    private static final android.graphics.Rect ink = new android.graphics.Rect();

    /** 1 文字のボタン用: 字の形 (インク) の上下左右を測って、その真ん中を (cx, cy) に合わせて描く */
    static synchronized void drawCentered(Canvas g, String s, float cx, float cy, float size, int color, boolean b) {
        if (s == null || s.isEmpty() || size < 1) return;
        dp.setTypeface(face(b));
        dp.setTextSize(size);
        dp.setColor(color);
        dp.getTextBounds(s, 0, s.length(), ink);
        if (ink.isEmpty()) { draw(g, s, cx, cy, size, color, b, 1); return; }
        g.drawText(s, cx - ink.exactCenterX(), cy - ink.exactCenterY(), dp);
    }

    static float fit(List<String> lines, float w, float h, float maxpx, boolean b) {
        if (lines.isEmpty()) return maxpx;
        float s = maxpx;
        for (String l : lines) {
            float e = em(l, b);
            if (e > 0) s = Math.min(s, w / e);
        }
        s = Math.min(s, h / (lines.size() * 1.12f));
        return Math.max(s, 1f);
    }

    static float fit(List<String> lines, float w, float h, float maxpx) { return fit(lines, w, h, maxpx, true); }

    static int alpha(int c, float a) {
        int al = Math.round(((c >>> 24) & 0xFF) * Math.max(0f, Math.min(1f, a)));
        return (al << 24) | (c & 0xFFFFFF);
    }

    private static List<String> split2(String t, String sep) {
        List<String> r = new ArrayList<>();
        if (sep != null) {
            List<String> parts = new ArrayList<>();
            int p = 0, q;
            while ((q = t.indexOf(sep, p)) >= 0) { parts.add(t.substring(p, q)); p = q + sep.length(); }
            parts.add(t.substring(p));
            if (parts.size() < 2) { r.add(t); return r; }
            float best = 1e9f;
            for (int i = 1; i < parts.size(); i++) {
                StringBuilder a = new StringBuilder(), bb = new StringBuilder();
                for (int k = 0; k < i; k++) a.append(parts.get(k)).append(sep);
                for (int k = i; k < parts.size(); k++) { if (k > i) bb.append(sep); bb.append(parts.get(k)); }
                float d = Math.abs(em(a.toString(), true) - em(bb.toString(), true));
                if (d < best) { best = d; r.clear(); r.add(a.toString()); r.add(bb.toString()); }
            }
            return r;
        }
        int cps = t.codePointCount(0, t.length());
        int h = t.offsetByCodePoints(0, (cps + 1) / 2);
        r.add(t.substring(0, h));
        r.add(t.substring(h));
        return r;
    }

    /** 添える文字が「長押し Shift」の形なら、「長押し」を「長」の印 (小さな枠) に縮めて描く。印の右に書く名前を返す (違えば null) */
    private static final String HOLD = "長押し ";
    private static final float HOLD_BOX = 0.98f, HOLD_GAP = 0.22f; // 印の枠の大きさと、名前とのすき間 (文字の大きさに対して)
    private static String holdRest(String s) { return s.startsWith(HOLD) && s.length() > HOLD.length() ? s.substring(HOLD.length()) : null; }
    private static float subEm(String s) {
        String r = holdRest(s);
        return r != null ? HOLD_BOX + HOLD_GAP + em(r, true) : em(s, true);
    }

    private static final class NameFit { List<String> nl, sl; float ns, ss; }

    private static NameFit nameFit(Labels.Lbl l, float w, float h, float maxpx) {
        NameFit r = new NameFit();
        r.nl = l.main;
        r.ns = fit(r.nl, w, h * (r.nl.size() == 1 ? 0.58f : 0.66f), maxpx * 0.9f);
        StringBuilder sb = new StringBuilder();
        for (String s : l.sub) sb.append(s);
        String sc = sb.toString();
        r.sl = new ArrayList<>();
        r.sl.add(sc);
        r.ss = Math.min(maxpx * 0.62f, (w - 2) / Math.max(subEm(sc) * 1.08f, 0.1f));
        if (r.ss < maxpx * 0.4f && sc.contains("+")) {
            r.sl = split2(sc, "+");
            r.ss = maxpx * 0.5f;
            for (String x : r.sl) r.ss = Math.min(r.ss, (w - 2) / Math.max(subEm(x) * 1.08f, 0.1f));
        }
        r.ss = Math.min(r.ss, r.ns * 0.75f);
        if (r.nl.size() > 1 && !l.alias) r.ss *= 0.84f; // 名前が 2 行のときは、キーの縁に付かないように少し小さく
        float tot = r.nl.size() * r.ns * 1.12f + r.sl.size() * r.ss * 1.1f;
        if (tot > h) { r.ns *= h / tot; r.ss *= h / tot; }
        return r;
    }

    private static final class ModFit { List<String> tl; float ts, ks; }

    private static ModFit modFit(Labels.Lbl l, float w, float h, float maxpx) {
        ModFit r = new ModFit();
        String top = l.top.get(0);
        r.tl = new ArrayList<>();
        r.tl.add(top);
        r.ts = Math.min(maxpx * 0.55f, (w - 4) / Math.max(em(top, true), 0.1f));
        String[] mods = top.split("\\+", -1);
        if (r.ts < maxpx * 0.45f && mods.length > 1) {
            r.tl.clear();
            if (mods.length == 2) { r.tl.add(mods[0]); r.tl.add(mods[1]); }
            else
                for (int i = 0; i < mods.length; i += 2) r.tl.add(mods[i] + (i + 1 < mods.length ? "+" + mods[i + 1] : ""));
            r.ts = maxpx * 0.48f;
            for (String x : r.tl) r.ts = Math.min(r.ts, (w - 4) / Math.max(em(x, true), 0.1f));
        }
        float ks0 = fit(l.main, w, h * (r.tl.size() == 1 ? 0.62f : 0.5f), maxpx);
        float n = r.tl.size();
        r.ks = Math.min(ks0, (h - n * r.ts * 1.05f) / 1.15f);
        if (r.ks < r.ts / 0.55f) {
            r.ks = Math.min(ks0, h / (n * 0.55f * 1.05f + 1.15f));
            r.ts = Math.min(r.ts, 0.55f * r.ks);
        }
        return r;
    }

    /** そのラベルがいちばん大きく書けるときの大きさ */
    static float labelMax(Labels.Lbl l, float w, float h) {
        if (!l.top.isEmpty()) return modFit(l, w, h, 999).ks;
        if (!l.sub.isEmpty()) return nameFit(l, w, h, 999).ns / 0.9f;
        return fit(l.main, w, h, 999);
    }

    /** 別名称に改行がないときは、2 行に折ったほうが 2 割以上大きく書けるときだけ折る (5 文字以上) */
    private static Labels.Lbl autoBreak(Labels.Lbl l0, float w, float h, float maxpx) {
        if (!l0.alias || l0.main.size() != 1 || l0.main.get(0).codePointCount(0, l0.main.get(0).length()) < 5) return l0;
        Labels.Lbl l2 = l0.copy();
        l2.main = split2(l0.main.get(0), null);
        float a = l0.sub.isEmpty() ? fit(l0.main, w, h, maxpx) : nameFit(l0, w, h, maxpx).ns;
        float b = l2.sub.isEmpty() ? fit(l2.main, w, h, maxpx) : nameFit(l2, w, h, maxpx).ns;
        return b > a * 1.2f ? l2 : l0;
    }

    private static final class Ln {
        final String s; final float size, lh; final int col;
        Ln(String s, float size, float lh, int col) { this.s = s; this.size = size; this.lh = lh; this.col = col; }
    }

    private static final Paint bp = new Paint(Paint.ANTI_ALIAS_FLAG);
    private static synchronized void drawBox(Canvas g, float x, float y, float s, int col) {
        bp.setColor(col);
        g.drawRoundRect(x, y, x + s, y + s, s * 0.2f, s * 0.2f, bp);
    }

    /** キーの文字 (Lbl) を枠の中に描く。maxpx は 1U のキーの文字の上限 */
    static void label(Canvas g, Labels.Lbl l0, float x, float y, float w, float h, float maxpx, int c) {
        if (w <= 2 || h <= 2 || l0 == null) return;
        Labels.Lbl l = autoBreak(l0, w, h, maxpx);
        float cx = x + w / 2;
        List<Ln> ls = new ArrayList<>();
        if (!l.top.isEmpty()) {
            ModFit m = modFit(l, w, h, maxpx);
            for (String t : m.tl) ls.add(new Ln(t, m.ts, m.ts * 1.05f, alpha(c, 0.8f)));
            for (String t : l.main) ls.add(new Ln(t, m.ks, m.ks * 1.15f, c));
        } else if (!l.sub.isEmpty()) {
            NameFit m = nameFit(l, w, h, maxpx);
            for (String t : m.nl) ls.add(new Ln(t, m.ns, m.ns * 1.12f, c));
            for (String t : m.sl) ls.add(new Ln(t, m.ss, m.ss * 1.1f, alpha(c, 0.7f)));
        } else {
            float s = fit(l.main, w, h, maxpx);
            for (String t : l.main) ls.add(new Ln(t, s, s * 1.12f, c));
        }
        float tot = 0;
        for (Ln a : ls) tot += a.lh;
        float yy = y + (h - tot) / 2;
        for (Ln a : ls) {
            String rest = holdRest(a.s);
            float cy = yy + a.lh / 2;
            if (rest != null) { // 「長」を小さな枠に入れ、その右に名前
                float s = a.size * 0.92f, bs = s * HOLD_BOX, gp = s * HOLD_GAP, bx = cx - (bs + gp + em(rest, true) * s) / 2;
                drawBox(g, bx, cy - bs / 2, bs, alpha(c, 0.22f));
                draw(g, "長", bx + bs / 2, cy, s * 0.76f, a.col, true, 1);
                draw(g, rest, bx + bs + gp, cy, s, a.col, true, 0);
            } else draw(g, a.s, cx, cy, a.size, a.col, true, 1);
            yy += a.lh;
        }
    }
}
