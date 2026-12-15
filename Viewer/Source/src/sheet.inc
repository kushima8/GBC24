// GBC24 Viewer: 早見表の書き出し (仕様書「早見表の書き出し」)。main.cpp の settings.inc の前で #include する
//
// 4 レイヤー分の割り当てと別名称を 1 枚に 2 × 2 で並べる (横は A4 横、縦・実際の配置は A4 縦)。
// PNG は A4 を 300dpi 相当で、PDF は文字も図形も形 (ベクター) のまま書くので拡大してもぼやけない。
// 早見表は通常モードの見え方で書く (全部隠すは効かず、隠したキーは「通常モードでは薄く出す」に合わせる)。
// 過去のマッピングを表示中でも、書き出すのは今の割り当て。

struct SheetOpt {
    unsigned layers = 0xF;  // 入れるレイヤー
    bool     white = false; // 下地: 白 / 今の色 (初めは今の色)
    bool     pdf = true;
    int      arr = -1;      // 並び 0 横 / 1 縦 / 2 実際の配置。-1 は今の本体の並び (初め)
};
static SheetOpt g_sheet;

static int  sheetArr() { return g_sheet.arr >= 0 ? g_sheet.arr : g_set.ms[0].arr; }
static SIZE sheetPage() { return sheetArr() == 0 ? SIZE{3508, 2480} : SIZE{2480, 3508}; } // A4 を 300dpi で

// 白の下地の色 (印刷向け)
static void sheetPalette(bool white) {
    applyPalette(); // 今の色 (このあと通常モードの色を入れる)
    const ModeSet &m = g_set.ms[0];
    C_PLATE = toColor(m.col[COL_PLATE]); C_KEY = toColor(m.col[COL_KEY]); C_EDGE = toColor(m.col[COL_EDGE]);
    C_TEXT = toColor(m.col[COL_TEXT]); C_CAP = toColor(m.col[COL_CAP]);
    if (!white) return;
    C_PLATE = Color(255, 0xEE, 0xF0, 0xF3); C_KEY = Color(255, 0xFF, 0xFF, 0xFF); C_EDGE = Color(255, 0x8A, 0x90, 0x99);
    C_TEXT = Color(255, 0x16, 0x18, 0x1B); C_CAP = Color(255, 0x55, 0x5B, 0x63); C_DIM = Color(255, 0x7A, 0x80, 0x88);
    C_NONE = Color(255, 0xF6, 0xF7, 0xF9); C_ACC2 = Color(255, 0x20, 0x8E, 0xD8); C_ON = Color(255, 0xFF, 0xFF, 0xFF);
}

// 1 レイヤー分を cell の中に描く
static void sheetLayer(Graphics &g, const Model &m, int layer, RectF cell) {
    const geo::Arr &a = geo::ARR[sheetArr()];
    float hs = cell.Height * 0.05f;
    tx::draw(g, layerTitle(layer), cell.X, cell.Y + hs * 0.6f, hs, C_TEXT, true, 0);
    RectF body(cell.X, cell.Y + hs * 1.6f, cell.Width, cell.Height - hs * 1.6f);
    // 本体の広がり (情報欄は入れない)
    float x0 = -0.25f, y0 = -0.25f, x1 = a.dialX + a.dialR, y1 = a.dialY + a.dialR;
    for (const geo::K &k : a.keys) { x1 = std::max(x1, k.x + k.w); y1 = std::max(y1, k.y + k.h); }
    for (int i = 0; i < a.caseN; i++) { x1 = std::max(x1, a.casePts[i][0]); y1 = std::max(y1, a.casePts[i][1]); }
    x1 += 0.25f;
    y1 += 0.25f;
    Lay L;
    L.a = &a;
    L.U = std::min(body.Width / (x1 - x0), body.Height / (y1 - y0));
    L.ox = body.X + (body.Width - (x1 - x0) * L.U) / 2 - x0 * L.U;
    L.oy = body.Y - y0 * L.U;
    L.lh = a.lh;
    float u = L.U;
    // 下地
    if (a.caseN) {
        std::vector<PointF> pts;
        for (int i = 0; i < a.caseN; i++) pts.push_back(PointF(L.X(a.casePts[i][0]), L.Y(a.casePts[i][1])));
        fillPoly(g, pts, C_PLATE);
    } else fillRound(g, RectF(L.X(-0.24f), L.Y(-0.24f), (x1 - 0.25f + 0.48f) * u, (y1 - 0.25f + 0.48f) * u), 0.25f * u, C_PLATE);
    auto look = [&](int bit) {
        KeyLook kl;
        bool kh = isHid(layer, bit);
        kl.hide = kh && !g_set.c.showHiddenNormal;
        kl.faint = kh && g_set.c.showHiddenNormal;
        return kl;
    };
    for (const geo::K &k : a.keys) {
        Lbl  l, under;
        bool hu;
        labelAt(m, layer, k.r, k.c, l, under, hu);
        drawKey(g, L, k.x, k.y, k.w, k.h, l, hu ? &under : nullptr, look(hidBit(k.r, k.c)));
    }
    Pointing pt = m.info.valid ? m.info.pointing : m.st.pointing;
    if (pt == Pointing::Trackball) {
        float cx = L.X(a.stickX + 0.05f), cy = L.Y(a.stickY - 0.25f), R = 1.2f * u;
        circle(g, cx, cy, R, C_KEY);
        ring(g, cx, cy, R, C_EDGE, 0.03f * u);
        tx::draw(g, L"トラックボール", cx, cy, 0.22f * u, C_CAP, true, 1);
    } else {
        for (int i = 0; i < 4; i++) {
            const geo::K &k = a.cross[i];
            Lbl           l, under;
            bool          hu;
            labelAt(m, layer, k.r, k.c, l, under, hu);
            drawKey(g, L, k.x, k.y, k.w, k.h, l, hu ? &under : nullptr, look(hidBit(k.r, k.c)));
        }
        float pd = 1.1f * u, px = L.X(a.pushX), py = L.Y(a.pushY);
        tx::draw(g, L"押込", px, py - pd / 2 - 0.18f * u, 0.2f * u, C_CAP, true, 1);
        circle(g, px, py, pd / 2, C_KEY);
        ring(g, px, py, pd / 2, C_EDGE, 0.03f * u);
        KeyLook kl = look(hidBit(4, 3));
        if (!kl.hide) {
            Lbl  pl, pu;
            bool phu;
            labelAt(m, layer, 4, 3, pl, pu, phu);
            float fw = u - 2 * GAP * u - 2 * KPAD * u;
            tx::label(g, phu ? pu : pl, px - fw / 2, py - fw / 2, fw, fw, KMAX * u, withA(C_TEXT, kl.faint ? 0.45f : 1.0f));
            if (kl.faint) hidMark(g, px + pd * 0.42f, py - pd * 0.5f, 0.2f * u);
        }
    }
    // ダイヤル (目盛りと 3 つの札)
    float cx = L.X(a.dialX), cy = L.Y(a.dialY), R = a.dialR * u, k = R / 84;
    circle(g, cx, cy, R, C_KEY);
    for (int i = 0; i < 24; i++) {
        float an = (i * 15.0f - 90) * 3.14159265f / 180;
        lineSeg(g, cx + cosf(an) * R * 0.845f, cy + sinf(an) * R * 0.845f, cx + cosf(an) * R * 0.99f, cy + sinf(an) * R * 0.99f, C_DIM, std::max(1.0f, R * 0.0245f));
    }
    ring(g, cx, cy, R - 1, C_EDGE, 2);
    float cap = 0.20f * u, ch = 10 * k * 1.25f, off = 25 * k, lw = 44 * k, lh = 31 * k, G = 4 * k;
    float cyCap = cy - 44 * k, ly = cyCap + ch + G;
    Lbl   lb[3];
    bool  hb[3] = {isHid(layer, 40), isHid(layer, 41), isHid(layer, hidBit(4, 2))};
    if (m.keymapValid) {
        int l = std::min(layer, m.layerCount - 1);
        for (int d = 0; d < 2; d++) {
            int ll = l;
            while (ll > 0 && m.enc[ll][d] == 0x0001) ll--;
            lb[d] = labelOfCode(m, m.enc[ll][d]);
        }
        int ll = l;
        while (ll > 0 && m.keymap[ll][4][2] == 0x0001) ll--;
        lb[2] = labelOfCode(m, m.keymap[ll][4][2]);
    }
    for (int i = 0; i < 3; i++)
        if (hb[i] && !g_set.c.showHiddenNormal) lb[i] = Lbl();
    float mx = 24 * k;
    for (auto &x : lb)
        if (!x.main.empty()) mx = std::min(mx, tx::labelMax(x, lw, lh));
    for (int i = 0; i < 2; i++) {
        float x0c = i == 0 ? cx - off : cx + off;
        tx::draw(g, i == 0 ? L"左回転" : L"右回転", x0c, cyCap + ch / 2, cap, C_CAP, true, 1);
        tx::label(g, lb[i], x0c - lw / 2, ly, lw, lh, mx, withA(C_TEXT, hb[i] ? 0.45f : 1.0f));
        if (hb[i] && g_set.c.showHiddenNormal) hidMark(g, x0c + lw / 2, ly - 2, 9 * k);
    }
    float pyCap = ly + lh + 5 * k;
    tx::draw(g, L"押込", cx, pyCap + ch / 2, cap, C_CAP, true, 1);
    tx::label(g, lb[2], cx - lw / 2, pyCap + ch + G, lw, lh, mx, withA(C_TEXT, hb[2] ? 0.45f : 1.0f));
}

// 1 枚分を描く (座標は 300dpi の px)
static void drawSheet(Graphics &g, const SheetOpt &o) {
    Model m;
    EnterCriticalSection(&g_lock);
    m = g_model;
    LeaveCriticalSection(&g_lock);
    Color keep[13] = {C_WIN, C_DIM, C_WARN, C_KNOB, C_MCU, C_NONE, C_PLATE, C_KEY, C_EDGE, C_TEXT, C_CAP, C_ACC2, C_ON};
    sheetPalette(o.white);
    SIZE  pg = sheetPage();
    Color bg = o.white ? Color(255, 255, 255, 255) : toColor(g_set.ms[0].col[COL_BG]);
    fillRound(g, RectF(0, 0, (float)pg.cx, (float)pg.cy), 0, bg);
    float mg = 130, hh = 150;
    tx::draw(g, L"GBC24 早見表", mg, mg + 40, 70, C_TEXT, true, 0);
    wstring sub = L"別名称のセット：" + g_sets[g_curSet].name + L"　" + todayText();
    tx::draw(g, sub, pg.cx - mg, mg + 40, 38, C_CAP, false, 2);
    tx::draw(g, L"GBC24 Viewer 1.1.0", pg.cx - mg, pg.cy - mg * 0.55f, 26, C_DIM, false, 2);
    std::vector<int> ls;
    for (int l = 0; l < 4; l++)
        if ((o.layers >> l) & 1 && (!m.keymapValid || l < m.layerCount)) ls.push_back(l);
    float gx = mg, gy = mg + hh, gw = pg.cx - 2 * mg, gh = pg.cy - 2 * mg - hh - 40, gap = 90;
    float cw = (gw - gap) / 2, ch = (gh - gap) / 2;
    if (!m.keymapValid) tx::draw(g, L"GBC24 をつなぐと割り当てを書き出せます", pg.cx / 2.0f, pg.cy / 2.0f, 60, C_CAP, true, 1);
    else
        for (size_t i = 0; i < ls.size() && i < 4; i++) {
            RectF cell(gx + (i % 2) * (cw + gap), gy + (i / 2) * (ch + gap), cw, ch);
            sheetLayer(g, m, ls[i], cell);
        }
    C_WIN = keep[0]; C_DIM = keep[1]; C_WARN = keep[2]; C_KNOB = keep[3]; C_MCU = keep[4]; C_NONE = keep[5];
    C_PLATE = keep[6]; C_KEY = keep[7]; C_EDGE = keep[8]; C_TEXT = keep[9]; C_CAP = keep[10]; C_ACC2 = keep[11]; C_ON = keep[12];
}

// ---------------------------------------------------------------- PDF (文字も形のまま)

struct PdfSink : tx::Sink {
    std::string      ops;
    std::vector<int> alphas; // 使った透明度 (ExtGState)
    static void num(std::string &o, float v) {
        char b[32];
        snprintf(b, 32, "%.2f ", v);
        o += b;
    }
    void color(Color c, bool fill) {
        char b[64];
        snprintf(b, 64, "%.3f %.3f %.3f %s\n", c.GetR() / 255.0, c.GetG() / 255.0, c.GetB() / 255.0, fill ? "rg" : "RG");
        ops += b;
        int a = (int)lroundf(c.GetA() / 255.0f * 100);
        if (a < 100) {
            if (std::find(alphas.begin(), alphas.end(), a) == alphas.end()) alphas.push_back(a);
            ops += "/GA" + std::to_string(a) + " gs\n";
        }
    }
    void path(GraphicsPath &p) {
        PathData d;
        p.GetPathData(&d);
        for (int i = 0; i < d.Count; i++) {
            BYTE t = d.Types[i] & PathPointTypePathTypeMask;
            if (t == PathPointTypeStart) { num(ops, d.Points[i].X); num(ops, d.Points[i].Y); ops += "m\n"; }
            else if (t == PathPointTypeLine) { num(ops, d.Points[i].X); num(ops, d.Points[i].Y); ops += "l\n"; }
            else if (t == PathPointTypeBezier && i + 2 < d.Count) {
                for (int k = 0; k < 3; k++) { num(ops, d.Points[i + k].X); num(ops, d.Points[i + k].Y); }
                ops += "c\n";
                i += 2;
            }
            if (d.Types[i] & PathPointTypeCloseSubpath) ops += "h\n";
        }
    }
    void fill(GraphicsPath &p, Color c) override {
        if (c.GetA() == 0) return;
        ops += "q\n";
        color(c, true);
        path(p);
        ops += p.GetFillMode() == FillModeAlternate ? "f*\nQ\n" : "f\nQ\n";
    }
    void stroke(GraphicsPath &p, Color c, float w, bool dash) override {
        if (c.GetA() == 0) return;
        ops += "q\n";
        color(c, false);
        num(ops, w);
        ops += "w\n";
        if (dash) { ops += "["; num(ops, w * 3); num(ops, w * 2); ops += "] 0 d\n"; }
        path(p);
        ops += "S\nQ\n";
    }
    // 1 ページの PDF にする。px は 300dpi、PDF の単位は 1/72 インチ
    std::string build(SIZE px) {
        float       W = px.cx * 72.0f / 300, H = px.cy * 72.0f / 300;
        std::string content;
        char        b[96];
        snprintf(b, 96, "0.24 0 0 -0.24 0 %.2f cm\n", H);
        content = b + ops;
        std::vector<std::string> objs;
        objs.push_back("<< /Type /Catalog /Pages 2 0 R >>");
        objs.push_back("<< /Type /Pages /Kids [3 0 R] /Count 1 >>");
        std::string gs;
        for (size_t i = 0; i < alphas.size(); i++) gs += "/GA" + std::to_string(alphas[i]) + " " + std::to_string(6 + i) + " 0 R ";
        snprintf(b, 96, "[0 0 %.2f %.2f]", W, H);
        objs.push_back("<< /Type /Page /Parent 2 0 R /MediaBox " + std::string(b) + " /Contents 4 0 R /Resources << /ExtGState << " + gs + ">> >> >>");
        objs.push_back("<< /Length " + std::to_string(content.size()) + " >>\nstream\n" + content + "endstream");
        objs.push_back("<< /Producer (GBC24 Viewer 1.1.0) >>");
        for (int a : alphas) {
            snprintf(b, 96, "<< /Type /ExtGState /ca %.2f /CA %.2f >>", a / 100.0, a / 100.0);
            objs.push_back(b);
        }
        std::string out = "%PDF-1.4\n%\xE2\xE3\xCF\xD3\n";
        std::vector<size_t> offs;
        for (size_t i = 0; i < objs.size(); i++) {
            offs.push_back(out.size());
            out += std::to_string(i + 1) + " 0 obj\n" + objs[i] + "\nendobj\n";
        }
        size_t xref = out.size();
        out += "xref\n0 " + std::to_string(objs.size() + 1) + "\n0000000000 65535 f \n";
        for (size_t o : offs) {
            snprintf(b, 96, "%010zu 00000 n \n", o);
            out += b;
        }
        out += "trailer\n<< /Size " + std::to_string(objs.size() + 1) + " /Root 1 0 R /Info 5 0 R >>\nstartxref\n" + std::to_string(xref) + "\n%%EOF\n";
        return out;
    }
};

static bool pngClsid(CLSID *id) {
    UINT n = 0, sz = 0;
    GetImageEncodersSize(&n, &sz);
    if (!sz) return false;
    std::vector<BYTE> buf(sz);
    ImageCodecInfo   *ci = (ImageCodecInfo *)buf.data();
    GetImageEncoders(n, sz, ci);
    for (UINT i = 0; i < n; i++)
        if (wcscmp(ci[i].MimeType, L"image/png") == 0) { *id = ci[i].Clsid; return true; }
    return false;
}

static bool sheetWrite(const wstring &path, bool pdf) {
    SIZE pg = sheetPage();
    bool ok = false;
    if (pdf) {
        PdfSink  sink;
        Bitmap   dummy(4, 4, PixelFormat32bppARGB);
        Graphics g(&dummy);
        tx::g_sink = &sink;
        drawSheet(g, g_sheet);
        tx::g_sink = nullptr;
        ok = writeFileAtomic(path.c_str(), sink.build(pg));
    } else {
        Bitmap bmp(pg.cx, pg.cy, PixelFormat32bppARGB);
        bmp.SetResolution(300, 300);
        {
            Graphics g(&bmp);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintAntiAlias);
            g.SetPixelOffsetMode(PixelOffsetModeHalf);
            drawSheet(g, g_sheet);
        }
        CLSID id;
        wstring tmp = path + L".tmp";
        ok = pngClsid(&id) && bmp.Save(tmp.c_str(), &id, nullptr) == Ok && MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
        if (!ok) DeleteFileW(tmp.c_str());
    }
    return ok;
}

// 早見表を書き出す (保存ダイアログから)
static void exportSheet(HWND owner) {
    wstring set = g_sets[g_curSet].name, path;
    for (auto &c : set)
        if (wcschr(L"\\/:*?\"<>|", c)) c = L'_';
    wstring name = L"GBC24_早見表_" + set + L"_" + todayText() + (g_sheet.pdf ? L".pdf" : L".png");
    if (!askSavePath(owner, name, g_sheet.pdf ? L"PDF (*.pdf)\0*.pdf\0\0" : L"PNG 画像 (*.png)\0*.png\0\0", g_sheet.pdf ? L"pdf" : L"png", path)) return;
    bool ok = sheetWrite(path, g_sheet.pdf);
    if (!ok) {
        logError(L"早見表を書き出せませんでした");
        mbox(owner, L"早見表を書き出せませんでした。保存する場所を変えてください。", L"GBC24 Viewer", MB_ICONWARNING);
        return;
    }
    if (mbox(owner, (L"早見表を書き出しました。\n" + path + L"\n\n開きますか？").c_str(), L"GBC24 Viewer", MB_YESNO | MB_ICONINFORMATION) == IDYES)
        ShellExecuteW(owner, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}
