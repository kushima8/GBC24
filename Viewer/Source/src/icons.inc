// GBC24 Viewer: ヘッダーと状態アイコンの絵。EXE・Android 版・ブラウザ版で同じ絵にそろえてある (24 マスの座標)。
// main.cpp で、描画の部品 (fillRound など) の後に #include する。
// 出どころ: 鍵・矢印と点線・重ねた四角・−・＋ は EXE、差し込み・回る矢印・歯車・開いた鍵 は Android 版、
// 小窓・札・時計・棒・紙・虫めがね・点 3 つ は ブラウザ版。「透」と「×」だけ新しく足した。

enum {
    ICN_LOCK, ICN_UNLOCK, ICN_POINTER, ICN_SQUARES, ICN_PLUG, ICN_PLUG_OFF, ICN_REFRESH, ICN_GEAR, ICN_PIP, ICN_ALIAS, ICN_REC,
    ICN_STATS, ICN_SHEET, ICN_FIND, ICN_MENU, ICN_MINUS, ICN_PLUS, ICN_X, ICN_HIDE, ICN_TRANSP
};

// 絵を 1 つ描く。(cx, cy) が絵の真ん中、s が 24 マスの一辺 (px)
static void paintIcon(Graphics &g, int kind, float cx, float cy, float s, Color c) {
    float k = s / 24, ox = cx - s / 2, oy = cy - s / 2;
    auto  P = [&](float x, float y) { return PointF(ox + x * k, oy + y * k); };
    auto  round = [](Pen &p) {
        p.SetStartCap(LineCapRound);
        p.SetEndCap(LineCapRound);
        p.SetLineJoin(LineJoinRound);
    };
    auto line = [&](float x1, float y1, float x2, float y2, float w, Color col) {
        Pen p(col, std::max(1.0f, w * k));
        round(p);
        g.DrawLine(&p, P(x1, y1), P(x2, y2));
    };
    auto poly = [&](std::vector<PointF> pts, float w, bool close) {
        for (auto &q : pts) q = P(q.X, q.Y);
        Pen p(c, std::max(1.0f, w * k));
        round(p);
        if (close) g.DrawPolygon(&p, pts.data(), (INT)pts.size());
        else g.DrawLines(&p, pts.data(), (INT)pts.size());
    };
    auto rrect = [&](float x, float y, float w, float h, float r, bool fill, float sw = 0) {
        RectF rr(ox + x * k, oy + y * k, w * k, h * k);
        if (fill) fillRound(g, rr, r * k, c);
        else strokeRound(g, rr, r * k, c, std::max(1.0f, sw * k));
    };
    auto arc = [&](float x, float y, float w, float h, float a0, float sweep, float sw, Color col) {
        Pen p(col, std::max(1.0f, sw * k));
        round(p);
        g.DrawArc(&p, ox + x * k, oy + y * k, w * k, h * k, a0, sweep);
    };
    auto dot = [&](float x, float y, float r) { circle(g, ox + x * k, oy + y * k, r * k, c); };
    auto ringAt = [&](float x, float y, float r, float sw) {
        Pen p(c, std::max(1.0f, sw * k));
        g.DrawEllipse(&p, ox + (x - r) * k, oy + (y - r) * k, 2 * r * k, 2 * r * k);
    };
    switch (kind) {
        case ICN_LOCK:
        case ICN_UNLOCK: {
            Color col = kind == ICN_UNLOCK ? C_ACC2 : c; // 開いた鍵は目立つように水色
            RectF body(ox + 6.96f * k, oy + 11.4f * k, 10.08f * k, 7.2f * k);
            fillRound(g, body, 1.2f * k, col);
            if (kind == ICN_LOCK) {
                arc(8.76f, 5.4f, 6.48f, 9, 180, 180, 1.56f, col);
                line(8.76f, 9.9f, 8.76f, 11.76f, 1.56f, col);
                line(15.24f, 9.9f, 15.24f, 11.76f, 1.56f, col);
            } else {
                arc(11.4f, 3, 6.48f, 9, 180, 180, 1.56f, col);
                line(17.88f, 7.5f, 17.88f, 9.6f, 1.56f, col);
            }
            break;
        }
        case ICN_POINTER: { // 矢印と点線 (クリックを通す)
            poly({PointF(7.44f, 4.8f), PointF(7.44f, 15.6f), PointF(10.2f, 13.2f), PointF(12.24f, 17.76f), PointF(13.92f, 17.04f), PointF(11.88f, 12.48f),
                  PointF(15.6f, 12.48f)},
                 1.08f, true);
            for (float y = 5.4f; y <= 19.3f; y += 1.92f) dot(17.4f, y, 0.48f);
            break;
        }
        case ICN_SQUARES: { // 重ねた四角 (最前面)
            Pen p(c, std::max(1.0f, 1.08f * k));
            g.DrawRectangle(&p, ox + 6 * k, oy + 6 * k, 7.44f * k, 7.44f * k);
            SolidBrush b(c);
            g.FillRectangle(&b, ox + 10.56f * k, oy + 10.56f * k, 7.44f * k, 7.44f * k);
            break;
        }
        case ICN_PLUG:
        case ICN_PLUG_OFF: { // 差し込み (接続)。切断中は赤い斜めの線
            rrect(8.16f, 10.56f, 7.68f, 5.04f, 1.2f, true);
            line(10.08f, 10.56f, 10.08f, 6, 1.2f, c);
            line(13.92f, 10.56f, 13.92f, 6, 1.2f, c);
            line(12, 15.6f, 12, 19.2f, 1.2f, c);
            if (kind == ICN_PLUG_OFF) line(5.04f, 18.96f, 18.96f, 5.04f, 1.44f, C_WARN);
            break;
        }
        case ICN_REFRESH: { // 回る矢印 (読み直す)
            float r = 5.76f;
            arc(12 - r, 12 - r, 2 * r, 2 * r, 20, 290, 1.32f, c);
            float th = 310 * 3.14159265f / 180, px = 12 + r * cosf(th), py = 12 + r * sinf(th);
            float tx = -sinf(th), ty = cosf(th), nx = cosf(th), ny = sinf(th), L = 3.6f;
            fillPoly(g, {P(px + tx * L * 0.6f, py + ty * L * 0.6f), P(px - tx * L * 0.4f + nx * L * 0.5f, py - ty * L * 0.4f + ny * L * 0.5f),
                         P(px - tx * L * 0.4f - nx * L * 0.5f, py - ty * L * 0.4f - ny * L * 0.5f)},
                     c);
            break;
        }
        case ICN_GEAR: { // 歯車 (設定)
            ringAt(12, 12, 3.6f, 1.56f);
            Pen p(c, std::max(1.0f, 2.04f * k));
            for (int i = 0; i < 8; i++) {
                float a = i * 3.14159265f / 4;
                g.DrawLine(&p, P(12 + 4.32f * cosf(a), 12 + 4.32f * sinf(a)), P(12 + 6.96f * cosf(a), 12 + 6.96f * sinf(a)));
            }
            break;
        }
        case ICN_PIP: // 小窓 (配信モード)
            rrect(3.5f, 5, 17, 13, 2, false, 1.6f);
            rrect(11.5f, 11, 7, 5, 1, true);
            break;
        case ICN_ALIAS: // 札 (別名称)
            poly({PointF(4.5f, 12.2f), PointF(4.5f, 5.5f), PointF(5.5f, 4.5f), PointF(12.2f, 4.5f), PointF(19.5f, 11.8f), PointF(19.5f, 13.2f),
                  PointF(13.6f, 19.1f), PointF(12.2f, 19.1f)},
                 1.6f, true);
            dot(8.6f, 8.6f, 1.4f);
            break;
        case ICN_REC: // 時計と戻る矢印 (過去のマッピング)
            ringAt(12, 12, 7.5f, 1.6f);
            poly({PointF(12, 8), PointF(12, 12.3f), PointF(14.8f, 14.1f)}, 1.6f, false);
            poly({PointF(3.6f, 9.4f), PointF(4.4f, 12), PointF(6.8f, 10.7f)}, 1.4f, false);
            break;
        case ICN_STATS: // 棒 (よく押すキー)
            line(5, 19, 5, 12, 2.4f, c);
            line(10, 19, 10, 6, 2.4f, c);
            line(15, 19, 15, 10, 2.4f, c);
            line(20, 19, 20, 15, 2.4f, c);
            break;
        case ICN_SHEET: // 紙 (早見表)
            poly({PointF(7, 3.8f), PointF(14, 3.8f), PointF(18, 7.8f), PointF(18, 20), PointF(7, 20)}, 1.5f, true);
            poly({PointF(14, 3.8f), PointF(14, 7.8f), PointF(18, 7.8f)}, 1.4f, false);
            line(9.5f, 12, 15.5f, 12, 1.4f, c);
            line(9.5f, 15, 15.5f, 15, 1.4f, c);
            break;
        case ICN_FIND: // 虫めがね (探す)
            ringAt(10.5f, 10.5f, 5.2f, 1.7f);
            line(14.4f, 14.4f, 19, 19, 2, c);
            break;
        case ICN_MENU: // 点 3 つ (入りきらない分)
            dot(12, 5.5f, 1.6f);
            dot(12, 12, 1.6f);
            dot(12, 18.5f, 1.6f);
            break;
        case ICN_MINUS:
        case ICN_PLUS:
            line(6, 12, 18, 12, 1.67f, c);
            if (kind == ICN_PLUS) line(12, 6, 12, 18, 1.67f, c);
            break;
        case ICN_X: // 終了
            line(6.5f, 6.5f, 17.5f, 17.5f, 1.67f, c);
            line(17.5f, 6.5f, 6.5f, 17.5f, 1.67f, c);
            break;
        case ICN_HIDE: tx::drawCentered(g, L"隠", cx, cy, s * 0.62f, c, true); break; // 字の形の真ん中を箱の真ん中に
        case ICN_TRANSP: tx::drawCentered(g, L"透", cx, cy, s * 0.62f, c, true); break;
    }
}

// ヘッダーのボタンと同じ見た目の箱 (状態アイコンもこれで描く)。オンは橙に塗り、押せないときは薄く
static void paintIconBox(Graphics &g, RectF r, int kind, bool on, bool enabled = true) {
    float rad = r.Height * 0.16f;
    fillRound(g, r, rad, on ? C_ACC : C_KEY);
    strokeRound(g, r, rad, on ? C_ACC : (enabled ? C_EDGE : withA(C_EDGE, 0.5f)), 1);
    Color c = on ? C_ON : (enabled ? C_TEXT : C_DIM);
    paintIcon(g, kind, r.X + r.Width / 2, r.Y + r.Height / 2, r.Height * 1.08f, c); // 絵は箱いっぱいに近く (24 マスの絵は周りに余白がある)
}
