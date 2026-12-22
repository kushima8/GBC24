// GBC24 Viewer: 文字の計測と描画。キーの文字の大きさの決め方はデザイン案 (gen58.py の lab) と同じ
#include "text.h"
#include <map>
#include "resource.h"

using namespace Gdiplus;

namespace tx {

Sink *g_sink = nullptr;

static PrivateFontCollection *g_pfc = nullptr;
static const wchar_t *const   FAMILY = L"GBC24 Noto Sans JP";
static float                  g_asc = 0.88f; // 文字の大きさに対する上の高さ (行の上端からベースラインまで)
static StringFormat          *g_fmt = nullptr;
static Bitmap                *g_mb = nullptr;
static Graphics              *g_mg = nullptr;
static FontFamily            *g_fam = nullptr;

static bool addFont(HINSTANCE inst, int id) {
    HRSRC r = FindResourceW(inst, MAKEINTRESOURCEW(id), (LPCWSTR)RT_RCDATA);
    if (!r) return false;
    HGLOBAL h = LoadResource(inst, r);
    void   *p = LockResource(h);
    DWORD   n = SizeofResource(inst, r);
    return p && g_pfc->AddMemoryFont(p, (INT)n) == Ok;
}

bool init(HINSTANCE inst) {
    g_pfc = new PrivateFontCollection();
    bool ok = addFont(inst, IDR_FONT_REGULAR) && addFont(inst, IDR_FONT_BOLD);
    // 名前で探すと見つからない環境があるので、読み込んだファミリーをそのまま使う
    FontFamily fams[2];
    INT        found = 0;
    g_pfc->GetFamilies(2, fams, &found);
    g_fam = found > 0 ? fams[0].Clone() : new FontFamily(FAMILY, g_pfc);
    if (g_fam->IsAvailable()) g_asc = (float)g_fam->GetCellAscent(FontStyleRegular) / g_fam->GetEmHeight(FontStyleRegular);
    ok = ok && found > 0;
    g_fmt = StringFormat::GenericTypographic()->Clone();
    g_fmt->SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsNoClip | StringFormatFlagsMeasureTrailingSpaces);
    g_mb = new Bitmap(4, 4, PixelFormat32bppARGB);
    g_mg = new Graphics(g_mb);
    g_mg->SetTextRenderingHint(TextRenderingHintAntiAlias);
    return ok;
}

static Font *font(float size, bool bold) {
    return new Font(g_fam, std::max(1.0f, size), bold ? FontStyleBold : FontStyleRegular, UnitPixel);
}

float em(const wstring &s, bool bold) {
    static std::map<wstring, float> cache[2];
    auto it = cache[bold].find(s);
    if (it != cache[bold].end()) return it->second;
    Font *f = font(100, bold);
    RectF m;
    g_mg->MeasureString(s.c_str(), (INT)s.size(), f, PointF(0, 0), g_fmt, &m);
    delete f;
    float w = m.Width / 100.0f;
    cache[bold][s] = w;
    return w;
}

void draw(Graphics &g, const wstring &s, float x, float cy, float size, Color c, bool bold, int align) {
    if (s.empty() || size < 1) return;
    float w = em(s, bold) * size;
    float left = align == 1 ? x - w / 2 : (align == 2 ? x - w : x);
    // 字の見た目の中心がベースラインから 0.38 字分上にあるとして、行の上端を決める
    float top = cy + 0.38f * size - g_asc * size;
    if (g_sink) { // PDF: 字の形をそのまま渡す (拡大してもぼやけない)
        GraphicsPath p;
        p.AddString(s.c_str(), (INT)s.size(), g_fam, bold ? FontStyleBold : FontStyleRegular, size, PointF(left, top), g_fmt);
        g_sink->fill(p, c);
        return;
    }
    Font *f = font(size, bold);
    SolidBrush b(c);
    g.DrawString(s.c_str(), (INT)s.size(), f, PointF(left, top), g_fmt, &b);
    delete f;
}

void drawCentered(Graphics &g, const wstring &s, float cx, float cy, float size, Color c, bool bold) {
    if (s.empty() || size < 1) return;
    // 字の形の外枠を測る (行の高さや字送りではなく、見えている形の真ん中を合わせる)
    GraphicsPath p;
    p.AddString(s.c_str(), (INT)s.size(), g_fam, bold ? FontStyleBold : FontStyleRegular, size, PointF(0, 0), g_fmt);
    RectF b;
    p.GetBounds(&b);
    if (b.Width <= 0 || b.Height <= 0) { draw(g, s, cx, cy, size, c, bold, 1); return; }
    float left = cx - (b.X + b.Width / 2), top = cy - (b.Y + b.Height / 2);
    if (g_sink) {
        GraphicsPath q;
        q.AddString(s.c_str(), (INT)s.size(), g_fam, bold ? FontStyleBold : FontStyleRegular, size, PointF(left, top), g_fmt);
        g_sink->fill(q, c);
        return;
    }
    // 字の形をそのまま塗る (DrawString は画素にそろえるときに 1px ずれることがある)
    Matrix m;
    m.Translate(left, top);
    p.Transform(&m);
    SolidBrush br(c);
    SmoothingMode sm = g.GetSmoothingMode();
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.FillPath(&br, &p);
    g.SetSmoothingMode(sm);
}

float fit(const std::vector<wstring> &lines, float w, float h, float maxpx, bool bold) {
    if (lines.empty()) return maxpx;
    float s = maxpx;
    for (auto &l : lines) {
        float e = em(l, bold);
        if (e > 0) s = std::min(s, w / e);
    }
    s = std::min(s, h / (lines.size() * 1.12f));
    return std::max(s, 1.0f);
}

static Color alpha(Color c, float a) { return Color((BYTE)(c.GetA() * a), c.GetR(), c.GetG(), c.GetB()); }

// 2 つに分ける (区切りがあればそこで、なければ半分で)
static std::vector<wstring> split2(const wstring &t, const wchar_t *sep) {
    if (sep) {
        std::vector<wstring> parts;
        size_t p = 0, q;
        while ((q = t.find(sep, p)) != wstring::npos) { parts.push_back(t.substr(p, q - p)); p = q + wcslen(sep); }
        parts.push_back(t.substr(p));
        if (parts.size() < 2) return {t};
        float best = 1e9f;
        std::vector<wstring> r;
        for (size_t i = 1; i < parts.size(); i++) {
            wstring a, b;
            for (size_t k = 0; k < i; k++) a += parts[k] + sep;
            for (size_t k = i; k < parts.size(); k++) b += (k > i ? wstring(sep) : L"") + parts[k];
            float d = std::fabs(em(a, true) - em(b, true));
            if (d < best) { best = d; r = {a, b}; }
        }
        return r;
    }
    size_t h = (t.size() + 1) / 2;
    if (h < t.size() && t[h] >= 0xDC00 && t[h] <= 0xDFFF) h++; // 「𠮷」など 2 つで 1 文字のものは途中で分けない
    return {t.substr(0, h), t.substr(h)};
}

// 添える文字が「長押し Shift」の形なら、「長押し」を「長」の印 (小さな枠) に縮めて描く。rest = 印の右に書く名前
static bool holdMark(const wstring &s, wstring &rest) {
    static const wstring H = L"長押し ";
    if (s.compare(0, H.size(), H) != 0 || s.size() == H.size()) return false;
    rest = s.substr(H.size());
    return true;
}
constexpr float HOLD_BOX = 0.98f, HOLD_GAP = 0.22f; // 印の枠の大きさと、名前とのすき間 (文字の大きさに対して)
static float subEm(const wstring &s) { // 添える文字の幅
    wstring rest;
    return holdMark(s, rest) ? HOLD_BOX + HOLD_GAP + em(rest, true) : em(s, true);
}

// 名前 (大) ＋ 下に小さく添える形の大きさ
struct NameFit { std::vector<wstring> nl, sl; float ns, ss; };
static NameFit nameFit(const Lbl &l, float w, float h, float maxpx) {
    NameFit r;
    r.nl = l.main;
    r.ns = fit(r.nl, w, h * (r.nl.size() == 1 ? 0.58f : 0.66f), maxpx * 0.9f);
    wstring sc;
    for (auto &s : l.sub) sc += s;
    r.sl = {sc};
    // 測った幅より少し広く見る (「長押し Shift」のような長い字が縁に付かないように)
    r.ss = std::min(maxpx * 0.62f, (w - 2) / std::max(subEm(sc) * 1.08f, 0.1f));
    if (r.ss < maxpx * 0.4f && sc.find(L'+') != wstring::npos) {
        r.sl = split2(sc, L"+");
        r.ss = maxpx * 0.5f;
        for (auto &x : r.sl) r.ss = std::min(r.ss, (w - 2) / std::max(subEm(x) * 1.08f, 0.1f));
    }
    r.ss = std::min(r.ss, r.ns * 0.75f); // 添える文字は名前の 0.75 倍より大きくしない
    if (r.nl.size() > 1 && !l.alias) r.ss *= 0.84f; // 名前が 2 行のときは、キーの縁に付かないように少し小さく
    float tot = r.nl.size() * r.ns * 1.12f + r.sl.size() * r.ss * 1.1f;
    if (tot > h) { r.ns *= h / tot; r.ss *= h / tot; }
    return r;
}

// 修飾キー (上に小さく) ＋ キー名 (大きく) の大きさ。B 方式
struct ModFit { std::vector<wstring> tl; float ts, ks; };
static ModFit modFit(const Lbl &l, float w, float h, float maxpx) {
    ModFit r;
    wstring top = l.top[0];
    r.tl = {top};
    r.ts = std::min(maxpx * 0.55f, (w - 4) / std::max(em(top, true), 0.1f));
    // 修飾キーが長くて小さくなりすぎるときは 2 個ずつで折り返す
    std::vector<wstring> mods;
    {
        size_t p = 0, q;
        while ((q = top.find(L'+', p)) != wstring::npos) { mods.push_back(top.substr(p, q - p)); p = q + 1; }
        mods.push_back(top.substr(p));
    }
    if (r.ts < maxpx * 0.45f && mods.size() > 1) {
        r.tl.clear();
        if (mods.size() == 2) r.tl = {mods[0], mods[1]};
        else
            for (size_t i = 0; i < mods.size(); i += 2) r.tl.push_back(mods[i] + (i + 1 < mods.size() ? L"+" + mods[i + 1] : L""));
        r.ts = maxpx * 0.48f;
        for (auto &x : r.tl) r.ts = std::min(r.ts, (w - 4) / std::max(em(x, true), 0.1f));
    }
    float ks0 = fit(l.main, w, h * (r.tl.size() == 1 ? 0.62f : 0.5f), maxpx);
    float n = (float)r.tl.size();
    r.ks = std::min(ks0, (h - n * r.ts * 1.05f) / 1.15f);
    if (r.ks < r.ts / 0.55f) { // 高さが足りないときは、キー名も一緒に縮めて釣り合いを保つ
        r.ks = std::min(ks0, h / (n * 0.55f * 1.05f + 1.15f));
        r.ts = std::min(r.ts, 0.55f * r.ks);
    }
    return r;
}

float labelMax(const Lbl &l, float w, float h) {
    if (!l.top.empty()) return modFit(l, w, h, 999).ks;
    if (!l.sub.empty()) return nameFit(l, w, h, 999).ns / 0.9f;
    return fit(l.main, w, h, 999);
}

// 別名称に改行がないときは、2 行に折ったほうが大きく書けるときだけ折る (4 文字以上)
static Lbl autoBreak(const Lbl &l0, float w, float h, float maxpx) {
    if (!l0.alias || l0.main.size() != 1 || l0.main[0].size() < 4) return l0;
    Lbl   l2 = l0;
    l2.main = split2(l0.main[0], nullptr);
    float a = l0.sub.empty() ? fit(l0.main, w, h, maxpx) : nameFit(l0, w, h, maxpx).ns;
    float b = l2.sub.empty() ? fit(l2.main, w, h, maxpx) : nameFit(l2, w, h, maxpx).ns;
    return b > a * 1.15f ? l2 : l0;
}

void label(Graphics &g, const Lbl &l0, float x, float y, float w, float h, float maxpx, Color c) {
    if (w <= 2 || h <= 2) return;
    Lbl l = autoBreak(l0, w, h, maxpx);
    float cx = x + w / 2;
    struct Ln { wstring s; float size, lh; Color col; bool bold; };
    std::vector<Ln> ls;
    if (!l.top.empty()) {
        ModFit m = modFit(l, w, h, maxpx);
        for (auto &t : m.tl) ls.push_back({t, m.ts, m.ts * 1.05f, alpha(c, 0.8f), true});
        for (auto &t : l.main) ls.push_back({t, m.ks, m.ks * 1.15f, c, true});
    } else if (!l.sub.empty()) {
        NameFit m = nameFit(l, w, h, maxpx);
        for (auto &t : m.nl) ls.push_back({t, m.ns, m.ns * 1.12f, c, true});
        for (auto &t : m.sl) ls.push_back({t, m.ss, m.ss * 1.1f, alpha(c, 0.7f), true});
    } else {
        float s = fit(l.main, w, h, maxpx);
        for (auto &t : l.main) ls.push_back({t, s, s * 1.12f, c, true});
    }
    float tot = 0;
    for (auto &a : ls) tot += a.lh;
    float yy = y + (h - tot) / 2;
    for (auto &a : ls) {
        wstring rest;
        if (holdMark(a.s, rest)) { // 「長」を小さな枠に入れ、その右に名前
            float s = a.size * 0.92f, bs = s * HOLD_BOX, gp = s * HOLD_GAP;
            float bx = cx - (bs + gp + em(rest, true) * s) / 2, cy = yy + a.lh / 2, d = bs * 0.4f;
            GraphicsPath p;
            p.AddArc(bx, cy - bs / 2, d, d, 180, 90);
            p.AddArc(bx + bs - d, cy - bs / 2, d, d, 270, 90);
            p.AddArc(bx + bs - d, cy + bs / 2 - d, d, d, 0, 90);
            p.AddArc(bx, cy + bs / 2 - d, d, d, 90, 90);
            p.CloseFigure();
            SolidBrush br(alpha(c, 0.22f));
            g.FillPath(&br, &p);
            draw(g, L"長", bx + bs / 2, cy, s * 0.76f, a.col, true, 1);
            draw(g, rest, bx + bs + gp, cy, s, a.col, true, 0);
        } else draw(g, a.s, cx, yy + a.lh / 2, a.size, a.col, a.bold, 1);
        yy += a.lh;
    }
}

} // namespace tx
