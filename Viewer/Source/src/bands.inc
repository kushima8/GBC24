// GBC24 Viewer: 通常モードの帯 (割り当てで探す・よく押すキーの集計・過去のマッピング) の状態と中身。
// main.cpp の paintTabs の前で #include する。描く所は bandsdraw.inc
//
// 部分の番号 (bit) は隠す設定と同じ: 段*8+列、40 ダイヤル左回転、41 ダイヤル右回転

constexpr float BANDH = 0.62f;     // 帯の高さ (U)
static int      g_band = 0;        // 0 なし / 1 探す / 2 集計 / 3 過去のマッピング

struct BandHit {
    RectF                 r;
    std::function<void()> fn;
};
static std::vector<BandHit> g_bandHits;

// 本体にある部分の一覧 (キー・十字・押込 2 つ・ダイヤルの回転 2 つ)
static std::vector<int> allBits() {
    std::vector<int> v;
    const geo::Arr &a = geo::ARR[0];
    for (const geo::K &k : a.keys) v.push_back(k.r * 8 + k.c);
    for (const geo::K &k : a.cross) v.push_back(k.r * 8 + k.c);
    v.push_back(4 * 8 + 3);
    v.push_back(4 * 8 + 2);
    v.push_back(40);
    v.push_back(41);
    return v;
}
static uint16_t codeAtBit(const Model &m, int l, int bit) {
    if (!m.keymapValid || l >= m.layerCount) return 0;
    if (bit == 40) return m.enc[l][0];
    if (bit == 41) return m.enc[l][1];
    return m.keymap[l][bit / 8][bit % 8];
}

// ---------------------------------------------------------------- マクロの中身

// マクロの 1 つを言葉の並びにする (「Hello」と打つ・Enter を押す・0.10 秒待つ など)
static std::vector<wstring> macroWords(const Model &m, int idx) {
    std::vector<wstring> out;
    int i = 0, n = 0;
    while (i < m.macroLen && n < idx) // idx 番目の始まりまで進める
        if (m.macroBuf[i++] == 0) n++;
    if (n < idx || i >= m.macroLen) return out;
    wstring text;
    auto    flush = [&] {
        if (!text.empty()) out.push_back(L"「" + text + L"」と打つ");
        text.clear();
    };
    while (i < m.macroLen && m.macroBuf[i] != 0 && out.size() < 40) {
        uint8_t b = m.macroBuf[i++];
        if (b == 1 && i < m.macroLen) { // SS_QMK_PREFIX
            uint8_t act = m.macroBuf[i++];
            flush();
            if (act >= 1 && act <= 3 && i < m.macroLen) {
                uint16_t kc = m.macroBuf[i++];
                out.push_back(keyText(kc) + (act == 1 ? L" を押す" : act == 2 ? L" を押したままにする" : L" を離す"));
            } else if (act == 4 && (!m.isVial || i + 1 < m.macroLen)) {
                int ms = 0;
                if (m.isVial) { // Vial 版: 2 バイト
                    ms = (m.macroBuf[i] - 1) + (m.macroBuf[i + 1] - 1) * 255;
                    i += 2;
                } else { // QMK 版: 数字と「|」(例 100|)
                    for (int k = 0; k < 4 && i < m.macroLen && m.macroBuf[i] >= '0' && m.macroBuf[i] <= '9'; k++) ms = ms * 10 + (m.macroBuf[i++] - '0');
                    if (i >= m.macroLen || m.macroBuf[i] != '|') break;
                    i++;
                }
                wchar_t b2[32];
                swprintf(b2, 32, L"%.2f 秒待つ", ms / 1000.0);
                out.push_back(b2);
            } else if (act >= 5 && act <= 7 && i + 1 < m.macroLen) { // Vial の 16 ビットのキーコード
                uint16_t kc = (uint16_t)(m.macroBuf[i] | (m.macroBuf[i + 1] << 8));
                if (kc > 0xFF00) kc = (uint16_t)((kc & 0xFF) << 8);
                i += 2;
                out.push_back(keyText(kc) + (act == 5 ? L" を押す" : act == 6 ? L" を押したままにする" : L" を離す"));
            } else break;
        } else if (b >= 0x20 && b < 0x7F) text += (wchar_t)b;
        else if (b == '\n') { flush(); out.push_back(L"改行を打つ"); }
        else if (b == '\t') { flush(); out.push_back(L"Tab を打つ"); }
    }
    flush();
    return out;
}

// ---------------------------------------------------------------- 割り当てで探す

static HWND    g_findEdit = nullptr;
static WNDPROC g_findOld = nullptr;
static HFONT   g_findFont = nullptr;
static wstring g_findQuery;
static std::vector<std::pair<int, int>> g_findHits; // (レイヤー, 部分)
static int     g_findCur = -1;
static int     g_findCount[4] = {};

// キーに出ている名前 (表示名) と別名称だけで探す。QMK の名前や 16 進は探さない (ヒットしすぎるので)
static bool findMatch(const Model &m, uint16_t kc, const wstring &q) {
    (void)m;
    if (kc <= 1) return false;
    std::vector<wstring> cands = {keyText(kc)};
    if (const wstring *a = aliasOf(kc)) {
        wstring t = *a;
        std::replace(t.begin(), t.end(), L'\n', L' ');
        cands.push_back(t);
        cands.push_back(*a);
    }
    for (auto &c : cands)
        if (!c.empty() && lowerOf(c).find(q) != wstring::npos) return true;
    return false;
}

static void findRecompute(const Model &m) {
    g_findHits.clear();
    memset(g_findCount, 0, sizeof(g_findCount));
    wstring q = lowerOf(g_findQuery);
    while (!q.empty() && (q.back() == L' ' || q.back() == L'　')) q.pop_back();
    while (!q.empty() && (q[0] == L' ' || q[0] == L'　')) q.erase(0, 1);
    if (q.empty() || !m.keymapValid) { g_findCur = -1; return; }
    for (int l = 0; l < std::min(4, m.layerCount); l++)
        for (int bit : allBits())
            if (findMatch(m, codeAtBit(m, l, bit), q)) {
                g_findHits.push_back({l, bit});
                g_findCount[l]++;
            }
    if (g_findCur >= (int)g_findHits.size()) g_findCur = -1;
}

// ---------------------------------------------------------------- よく押すキーの集計 (stats.json)

static std::map<std::string, std::array<uint32_t, 42>> g_stats; // 日付 → 部分ごとの回数
static std::string g_statsSince;
static uint32_t    g_pressSeen[42] = {};
static bool        g_pressInit = false, g_statsDirty = false;
static int         g_statsPeriod = 0; // 0 今日 / 1 7 日 / 2 全部

static std::string dayKey(int daysAgo = 0) {
    SYSTEMTIME st;
    GetLocalTime(&st);
    FILETIME ft;
    SystemTimeToFileTime(&st, &ft);
    ULARGE_INTEGER u;
    u.LowPart = ft.dwLowDateTime;
    u.HighPart = ft.dwHighDateTime;
    u.QuadPart -= (ULONGLONG)daysAgo * 864000000000ULL;
    ft.dwLowDateTime = u.LowPart;
    ft.dwHighDateTime = u.HighPart;
    FileTimeToSystemTime(&ft, &st);
    char b[16];
    snprintf(b, 16, "%04d-%02d-%02d", st.wYear, st.wMonth, st.wDay);
    return b;
}

static void statsLoad() {
    g_stats.clear();
    g_statsSince.clear();
    wchar_t path[MAX_PATH];
    swprintf(path, MAX_PATH, L"%ls\\stats.json", g_dataDir);
    wstring text;
    if (!readFileText(path, text) || text.empty()) return;
    JParse jp{text.c_str(), text.c_str() + text.size()};
    JVal   root = jp.val();
    const JVal *days = root.get(L"days");
    if (!jp.ok || !days || days->t != JVal::Obj) { // 壊れていて読めない: .bak を付けて残し、初めから
        MoveFileExW(path, (wstring(path) + L".bak").c_str(), MOVEFILE_REPLACE_EXISTING);
        logError(L"stats.json が壊れていて読めないので、stats.json.bak として残して初めからにしました");
        g_brokenFiles.push_back(L"stats.json");
        return;
    }
    if (const JVal *s = root.get(L"since")) g_statsSince = toUtf8(s->s);
    for (auto &kv : days->o) {
        std::array<uint32_t, 42> a = {};
        for (size_t i = 0; i < kv.second.a.size() && i < 42; i++) a[i] = (uint32_t)std::max(0.0, kv.second.a[i].n);
        g_stats[toUtf8(kv.first)] = a;
    }
}
static void statsSave() {
    if (!g_statsDirty) return;
    std::string j = "{\n  \"app\": \"GBC24 Viewer\",\n  \"version\": \"1.0.0\",\n  \"since\": \"" + g_statsSince + "\",\n  \"days\": {";
    bool first = true;
    for (auto &kv : g_stats) {
        j += (first ? "\n    \"" : ",\n    \"") + kv.first + "\": [";
        for (int i = 0; i < 42; i++) j += (i ? "," : "") + std::to_string(kv.second[i]);
        j += "]";
        first = false;
    }
    j += "\n  }\n}\n";
    wchar_t path[MAX_PATH];
    swprintf(path, MAX_PATH, L"%ls\\stats.json", g_dataDir);
    if (writeFileAtomic(path, j)) g_statsDirty = false;
}
// 通信側の通算から増えた分を今日に足す (本体を隠していても数える)
static void statsPump() {
    uint32_t now[42];
    EnterCriticalSection(&g_lock);
    memcpy(now, g_press, sizeof(now));
    LeaveCriticalSection(&g_lock);
    if (!g_pressInit) { memcpy(g_pressSeen, now, sizeof(now)); g_pressInit = true; return; }
    bool any = false;
    uint32_t d[42];
    for (int i = 0; i < 42; i++) { d[i] = now[i] - g_pressSeen[i]; any |= d[i] != 0; }
    memcpy(g_pressSeen, now, sizeof(now));
    if (!any || !g_set.c.statsOn) return;
    std::string k = dayKey();
    auto &a = g_stats[k];
    for (int i = 0; i < 42; i++) a[i] += d[i];
    if (g_statsSince.empty()) g_statsSince = k;
    g_statsDirty = true;
}
static std::array<uint32_t, 42> statsSum(int period) {
    std::array<uint32_t, 42> s = {};
    std::string from = period == 0 ? dayKey() : period == 1 ? dayKey(6) : "";
    for (auto &kv : g_stats)
        if (kv.first >= from)
            for (int i = 0; i < 42; i++) s[i] += kv.second[i];
    return s;
}

// ---------------------------------------------------------------- 過去のマッピング (history/)

struct Record {
    wstring  file;
    std::string time;              // 2026-12-11T19:20:05
    wstring  name, memo;
    bool     manual = false;
    int      pointing = 0, mcu = 0;
    bool     vial = false;
    int      layers = 4;
    uint16_t km[4][42] = {};
};
static std::vector<Record> g_recs;   // 新しい順
static int      g_recShown = -1;     // 表示中の記録
static unsigned g_recGenSeen = 0;

static wstring recWhen(const Record &r) { // 「2026-12-11 19:20」
    wstring t = fromUtf8(r.time.substr(0, 16));
    std::replace(t.begin(), t.end(), L'T', L' ');
    return t;
}
static wstring recTitle(const Record &r) { return r.name.empty() ? recWhen(r) : r.name; }

static std::string recJson(const Record &r) {
    std::string j = "{\n  \"app\": \"GBC24 Viewer\",\n  \"version\": \"1.0.0\",\n  \"time\": \"" + r.time + "\",\n  \"name\": " + jsonStr(r.name) +
                    ",\n  \"memo\": " + jsonStr(r.memo) + ",\n  \"manual\": " + (r.manual ? "true" : "false") + ",\n  \"device\": {\"pointing\": " +
                    std::to_string(r.pointing) + ", \"mcu\": " + std::to_string(r.mcu) + ", \"vial\": " + (r.vial ? "true" : "false") +
                    "},\n  \"layers\": " + std::to_string(r.layers) + ",\n  \"map\": [";
    for (int l = 0; l < r.layers; l++) {
        j += l ? ",\n    [" : "\n    [";
        for (int i = 0; i < 42; i++) j += (i ? "," : "") + std::to_string(r.km[l][i]);
        j += "]";
    }
    return j + "\n  ]\n}\n";
}
static wstring histDir() { return wstring(g_dataDir) + L"\\history"; }
static bool recWrite(Record &r) {
    CreateDirectoryW(histDir().c_str(), nullptr);
    if (r.file.empty()) {
        wstring base = fromUtf8(r.time);
        for (auto &c : base)
            if (c == L':' || c == L'-') c = L'_';
        std::replace(base.begin(), base.end(), L'T', L'_');
        r.file = base + L".json";
        for (int n = 2; GetFileAttributesW((histDir() + L"\\" + r.file).c_str()) != INVALID_FILE_ATTRIBUTES; n++) r.file = base + L"_" + std::to_wstring(n) + L".json";
    }
    bool ok = writeFileAtomic((histDir() + L"\\" + r.file).c_str(), recJson(r));
    if (!ok) notifySaveFailed();
    return ok;
}
static void recsLoad() {
    g_recs.clear();
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((histDir() + L"\\*.json").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        wstring path = histDir() + L"\\" + fd.cFileName, text;
        if (!readFileText(path.c_str(), text)) continue;
        JParse jp{text.c_str(), text.c_str() + text.size()};
        JVal   root = jp.val();
        const JVal *map = root.get(L"map");
        if (!jp.ok || !map || map->t != JVal::Arr) { // 壊れていて読めない記録: .bak を付けて残す
            MoveFileExW(path.c_str(), (path + L".bak").c_str(), MOVEFILE_REPLACE_EXISTING);
            logError(L"過去のマッピングの記録 " + wstring(fd.cFileName) + L" が壊れていて読めないので、.bak を付けて残しました");
            g_brokenFiles.push_back(L"history\\" + wstring(fd.cFileName));
            continue;
        }
        Record r;
        r.file = fd.cFileName;
        if (auto *v = root.get(L"time")) r.time = toUtf8(v->s);
        if (auto *v = root.get(L"name")) r.name = cleanName(v->s, 3, nullptr);
        if (auto *v = root.get(L"memo")) r.memo = cleanName(v->s, 4, nullptr);
        if (auto *v = root.get(L"manual")) r.manual = v->n != 0;
        if (auto *d = root.get(L"device")) {
            if (auto *v = d->get(L"pointing")) r.pointing = (int)v->n;
            if (auto *v = d->get(L"mcu")) r.mcu = (int)v->n;
            if (auto *v = d->get(L"vial")) r.vial = v->n != 0;
        }
        r.layers = std::min<int>(4, (int)map->a.size());
        for (int l = 0; l < r.layers; l++)
            for (size_t i = 0; i < map->a[l].a.size() && i < 42; i++) r.km[l][i] = (uint16_t)map->a[l].a[i].n;
        g_recs.push_back(r);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    std::sort(g_recs.begin(), g_recs.end(), [](const Record &a, const Record &b) { return a.time > b.time; });
}
static Record recFromModel(const Model &m, bool manual) {
    Record r;
    SYSTEMTIME st;
    GetLocalTime(&st);
    char b[32];
    snprintf(b, 32, "%04d-%02d-%02dT%02d:%02d:%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    r.time = b;
    r.manual = manual;
    r.pointing = (int)(m.info.valid ? m.info.pointing : m.st.pointing);
    r.mcu = m.info.mcu;
    r.vial = m.isVial;
    r.layers = std::min(4, m.layerCount);
    for (int l = 0; l < r.layers; l++)
        for (int i = 0; i < 42; i++) r.km[l][i] = codeAtBit(m, l, i);
    return r;
}
static bool sameKind(const Record &a, const Record &b) { return a.pointing == b.pointing && a.mcu == b.mcu && a.vial == b.vial; }
static int recDiff(const Record &a, const Record &b) { // 違うキーの数 (4 レイヤー分)
    int n = 0;
    for (int l = 0; l < std::max(a.layers, b.layers); l++)
        for (int bit : allBits()) n += (l < a.layers ? a.km[l][bit] : 0) != (l < b.layers ? b.km[l][bit] : 0);
    return n;
}
// 接続して割り当てを読んだら、同じ種類の直前の記録と比べて、違えば自動で記録する (デモは記録しない)
static void recAuto(const Model &m) {
    if (!m.keymapValid || m.link != Link::Ok || m.keymapGen == g_recGenSeen) return;
    g_recGenSeen = m.keymapGen;
    Record r = recFromModel(m, false);
    for (auto &p : g_recs)
        if (sameKind(p, r)) {
            if (recDiff(p, r) == 0) return;
            break;
        }
    if (!recWrite(r)) return;
    g_recs.insert(g_recs.begin(), r);
    if (g_recShown >= 0) g_recShown++;
    // 自動の記録は新しい 50 件まで (手動の記録は消さない)
    int autoN = 0;
    for (size_t i = 0; i < g_recs.size(); i++) {
        if (g_recs[i].manual) continue;
        if (++autoN > 50) {
            DeleteFileW((histDir() + L"\\" + g_recs[i].file).c_str());
            if ((int)i == g_recShown) g_recShown = -1;
            g_recs.erase(g_recs.begin() + i);
            i--;
        }
    }
}

// タブに出す数 (探す: 見つかった数、過去のマッピング: 今と違う数)。出さないときは -1
static int g_tabBadge[4] = {-1, -1, -1, -1};
static int tabBadge(int l) { return l >= 0 && l < 4 ? g_tabBadge[l] : -1; }
