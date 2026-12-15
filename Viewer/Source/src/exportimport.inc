// GBC24 Viewer: 設定の書き出し・読み込み (.gbc24viewer = zip) と、読み込む前に戻す・診断情報のコピー。
// main.cpp の settings.inc の前で #include する (仕様書「設定の書き出し・読み込み」)

static bool registerHotkeys(HWND hwnd); // settings.inc
static void closeBalloonHook();          // balloon.inc の後

// ---------------------------------------------------------------- zip (無圧縮で書き、無圧縮のものだけ読む)

static uint32_t crc32of(const std::string &d) {
    static uint32_t tab[256];
    static bool     init = false;
    if (!init) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            tab[i] = c;
        }
        init = true;
    }
    uint32_t c = 0xFFFFFFFFu;
    for (unsigned char ch : d) c = tab[(c ^ ch) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}
struct ZipEntry {
    std::string name, data;
};
static void put16(std::string &o, uint16_t v) { o += (char)(v & 0xFF); o += (char)(v >> 8); }
static void put32(std::string &o, uint32_t v) { put16(o, (uint16_t)v); put16(o, (uint16_t)(v >> 16)); }
static std::string zipBuild(const std::vector<ZipEntry> &es) {
    SYSTEMTIME t;
    GetLocalTime(&t);
    uint16_t dt = (uint16_t)(((t.wYear - 1980) << 9) | (t.wMonth << 5) | t.wDay), tm = (uint16_t)((t.wHour << 11) | (t.wMinute << 5) | (t.wSecond / 2));
    std::string out, cd;
    for (auto &e : es) {
        uint32_t crc = crc32of(e.data), off = (uint32_t)out.size();
        auto     head = [&](std::string &o, bool central) {
            put32(o, central ? 0x02014b50 : 0x04034b50);
            if (central) put16(o, 20);
            put16(o, 20);
            put16(o, 0x0800); // 名前は UTF-8
            put16(o, 0);      // 無圧縮
            put16(o, tm);
            put16(o, dt);
            put32(o, crc);
            put32(o, (uint32_t)e.data.size());
            put32(o, (uint32_t)e.data.size());
            put16(o, (uint16_t)e.name.size());
            put16(o, 0);
            if (central) { put16(o, 0); put16(o, 0); put16(o, 0); put32(o, 0); put32(o, off); }
            o += e.name;
        };
        head(out, false);
        out += e.data;
        head(cd, true);
    }
    uint32_t cdOff = (uint32_t)out.size();
    out += cd;
    put32(out, 0x06054b50);
    put16(out, 0);
    put16(out, 0);
    put16(out, (uint16_t)es.size());
    put16(out, (uint16_t)es.size());
    put32(out, (uint32_t)cd.size());
    put32(out, cdOff);
    put16(out, 0);
    return out;
}
static uint32_t get32(const std::string &d, size_t p) { return p + 4 <= d.size() ? (uint8_t)d[p] | ((uint8_t)d[p + 1] << 8) | ((uint8_t)d[p + 2] << 16) | ((uint32_t)(uint8_t)d[p + 3] << 24) : 0; }
static uint16_t get16(const std::string &d, size_t p) { return p + 2 <= d.size() ? (uint16_t)((uint8_t)d[p] | ((uint8_t)d[p + 1] << 8)) : 0; }
static bool zipRead(const std::string &d, std::vector<ZipEntry> &es) {
    es.clear();
    if (d.size() < 22) return false;
    size_t e = d.size() - 22;
    while (e > 0 && get32(d, e) != 0x06054b50) e--;
    if (get32(d, e) != 0x06054b50) return false;
    int    n = get16(d, e + 10);
    size_t p = get32(d, e + 16);
    for (int i = 0; i < n; i++) {
        if (get32(d, p) != 0x02014b50) return false;
        uint16_t method = get16(d, p + 10), nl = get16(d, p + 28), xl = get16(d, p + 30), cl = get16(d, p + 32);
        uint32_t crc = get32(d, p + 16), size = get32(d, p + 20), off = get32(d, p + 42);
        if (method != 0) return false;
        if (p + 46 + nl > d.size()) return false; // 壊れたファイル: 名前が末尾を越える (substr が例外で落ちないように)
        ZipEntry z;
        z.name = d.substr(p + 46, nl);
        if (get32(d, off) != 0x04034b50) return false;
        size_t data = off + 30 + get16(d, off + 26) + get16(d, off + 28);
        if (data + size > d.size()) return false;
        z.data = d.substr(data, size);
        if (crc32of(z.data) != crc) return false;
        es.push_back(z);
        p += 46 + nl + xl + cl;
    }
    return true;
}
static bool readBytes(const wchar_t *path, std::string &out) {
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD n = GetFileSize(h, nullptr), got = 0;
    out.assign(n, 0);
    bool ok = n == 0 || (ReadFile(h, &out[0], n, &got, nullptr) && got == n);
    CloseHandle(h);
    return ok;
}

// ---------------------------------------------------------------- 書き出し

static wstring todayText() {
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t b[16];
    swprintf(b, 16, L"%04d-%02d-%02d", t.wYear, t.wMonth, t.wDay);
    return b;
}
// 今の設定をまとめる (withData: 過去のマッピングと集計も)
static std::string packSettings(bool withData, const wstring &backupOf = L"") {
    saveSettings(g_hwnd);
    saveNames();
    statsPump();
    g_statsDirty = true;
    statsSave();
    std::vector<ZipEntry> es;
    std::string           ini, names;
    readBytes(g_ini, ini);
    readBytes((wstring(g_dataDir) + L"\\names.json").c_str(), names);
    es.push_back({"manifest.json", "{\n  \"app\": \"GBC24 Viewer\",\n  \"version\": \"1.0.0\",\n  \"exported\": \"" + toUtf8(todayText()) + "\",\n  \"history\": " +
                                       (withData ? "true" : "false") + ",\n  \"backupOf\": " + jsonStr(backupOf) + "\n}\n"});
    es.push_back({"GBC24Viewer.ini", ini});
    es.push_back({"names.json", names});
    if (withData) {
        std::string st;
        if (readBytes((wstring(g_dataDir) + L"\\stats.json").c_str(), st)) es.push_back({"stats.json", st});
        for (auto &r : g_recs) {
            std::string d;
            if (readBytes((histDir() + L"\\" + r.file).c_str(), d)) es.push_back({"history/" + toUtf8(r.file), d});
        }
    }
    return zipBuild(es);
}

// 前回保存した場所 (初回はドキュメント)
static wstring lastDir() {
    wchar_t b[MAX_PATH] = {};
    GetPrivateProfileStringW(L"Export", L"LastDir", L"", b, MAX_PATH, g_ini);
    if (b[0] && GetFileAttributesW(b) != INVALID_FILE_ATTRIBUTES) return b;
    if (SHGetFolderPathW(nullptr, CSIDL_PERSONAL, nullptr, 0, b) == S_OK) return b;
    return L"";
}
static void rememberDir(const wchar_t *file) {
    wstring d = file;
    size_t  p = d.find_last_of(L'\\');
    if (p != wstring::npos) WritePrivateProfileStringW(L"Export", L"LastDir", d.substr(0, p).c_str(), g_ini);
}
// Windows の保存ダイアログ。filter は「説明\0*.ext\0\0」
static bool askSavePath(HWND owner, const wstring &defName, const wchar_t *filter, const wchar_t *ext, wstring &out) {
    wchar_t file[MAX_PATH];
    wcsncpy(file, defName.c_str(), MAX_PATH - 1);
    file[MAX_PATH - 1] = 0;
    wstring       dir = lastDir();
    OPENFILENAMEW of = {sizeof(of)};
    of.hwndOwner = owner;
    of.lpstrFilter = filter;
    of.lpstrFile = file;
    of.nMaxFile = MAX_PATH;
    of.lpstrInitialDir = dir.c_str();
    of.lpstrDefExt = ext;
    of.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    centerNextDialog(of.hwndOwner);
    BOOL okSave = GetSaveFileNameW(&of);
    endCenterDialog();
    if (!okSave) return false;
    out = file;
    rememberDir(file);
    return true;
}

static void exportSettings(HWND owner, bool withData) {
    wstring path;
    if (!askSavePath(owner, L"GBC24Viewer_設定_" + todayText() + L".gbc24viewer", L"GBC24 Viewer の設定 (*.gbc24viewer)\0*.gbc24viewer\0\0", L"gbc24viewer", path))
        return;
    if (!writeFileAtomic(path.c_str(), packSettings(withData))) {
        logError(L"設定を書き出せませんでした");
        mbox(owner, L"設定を書き出せませんでした。保存する場所を変えてください。", L"GBC24 Viewer", MB_ICONWARNING);
        return;
    }
    mbox(owner, (L"設定を書き出しました。\n" + path).c_str(), L"GBC24 Viewer", MB_ICONINFORMATION);
}

// ---------------------------------------------------------------- 読み込み

static int verNum(const std::string &v) { // "1.2.3" → 10203
    int a = 0, b = 0, c = 0;
    sscanf(v.c_str(), "%d.%d.%d", &a, &b, &c);
    return a * 10000 + b * 100 + c;
}
static wstring backupPath() { return wstring(g_dataDir) + L"\\backup\\before_import.gbc24viewer"; }

// まとめたものを今の設定にする (withData: 過去のマッピングと集計も置き換える)
static void applyPack(const std::vector<ZipEntry> &es, bool withData) {
    for (auto &e : es) {
        if (e.name == "GBC24Viewer.ini") writeFileAtomic(g_ini, e.data);
        else if (e.name == "names.json") writeFileAtomic((wstring(g_dataDir) + L"\\names.json").c_str(), e.data);
    }
    if (withData) {
        for (auto &r : g_recs) DeleteFileW((histDir() + L"\\" + r.file).c_str());
        CreateDirectoryW(histDir().c_str(), nullptr);
        DeleteFileW((wstring(g_dataDir) + L"\\stats.json").c_str());
        for (auto &e : es) {
            if (e.name == "stats.json") writeFileAtomic((wstring(g_dataDir) + L"\\stats.json").c_str(), e.data);
            else if (e.name.rfind("history/", 0) == 0 && e.name.find("..") == std::string::npos && e.name.find('\\') == std::string::npos) {
                wstring f = fromUtf8(e.name.substr(8));
                if (!f.empty() && f.find(L'/') == wstring::npos) writeFileAtomic((histDir() + L"\\" + f).c_str(), e.data);
            }
        }
    }
    // 読み直して窓とホットキーに当てる
    bandClose();
    closeBalloonHook();
    g_set = Settings();
    loadSettings();
    loadNames();
    if (withData) { recsLoad(); statsLoad(); g_recShown = -1; }
    g_readRate = g_set.c.readRate;
    applyMode(g_hwnd);
    registerHotkeys(g_hwnd);
    InvalidateRect(g_hwnd, nullptr, FALSE);
}

// ファイルを調べる。だめなら理由を返す
static wstring checkPack(const std::string &d, std::vector<ZipEntry> &es, bool &hasData, std::string &backupOf) {
    hasData = false;
    if (!zipRead(d, es)) return L"ファイルが壊れています。";
    const ZipEntry *man = nullptr;
    for (auto &e : es) {
        if (e.name == "manifest.json") man = &e;
        if (e.name == "stats.json" || e.name.rfind("history/", 0) == 0) hasData = true;
    }
    if (!man) return L"GBC24 Viewer の設定のファイルではありません。";
    wstring text = fromUtf8(man->data);
    JParse  jp{text.c_str(), text.c_str() + text.size()};
    JVal    root = jp.val();
    const JVal *app = root.get(L"app"), *ver = root.get(L"version");
    if (!jp.ok || !app || app->s != L"GBC24 Viewer" || !ver) return L"ファイルが壊れています。";
    if (verNum(toUtf8(ver->s)) > verNum("1.0.0")) return L"このファイルは新しい版（" + ver->s + L"）の EXE で書き出されています。EXE を新しくしてから読み込んでください。";
    if (const JVal *b = root.get(L"backupOf")) backupOf = toUtf8(b->s);
    return L"";
}

static void importSettings(HWND owner) {
    wchar_t file[MAX_PATH] = {};
    wstring dir = lastDir();
    OPENFILENAMEW of = {sizeof(of)};
    of.hwndOwner = owner;
    of.lpstrFilter = L"GBC24 Viewer の設定 (*.gbc24viewer)\0*.gbc24viewer\0\0";
    of.lpstrFile = file;
    of.nMaxFile = MAX_PATH;
    of.lpstrInitialDir = dir.c_str();
    of.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    centerNextDialog(of.hwndOwner);
    BOOL okOpen = GetOpenFileNameW(&of);
    endCenterDialog();
    if (!okOpen) return;
    std::string d;
    std::vector<ZipEntry> es;
    bool        hasData = false;
    std::string bo;
    wstring     why = readBytes(file, d) ? checkPack(d, es, hasData, bo) : L"ファイルを開けませんでした。";
    if (!why.empty()) {
        logError(L"設定を読み込めませんでした: " + why);
        mbox(owner, (L"読み込めませんでした。\n\n" + why).c_str(), L"GBC24 Viewer", MB_ICONWARNING);
        return;
    }
    if (mbox(owner,
                    L"今の設定・別名称・隠すキーを、このファイルの内容に置き換えます（足し合わせません）。\n\n"
                    L"置き換える前の設定は残しておき、「読み込む前に戻す」で戻せます。",
                    L"GBC24 Viewer", MB_OKCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2) != IDOK)
        return;
    bool withData = hasData && mbox(owner, L"このファイルには過去のマッピングと集計も入っています。\n過去のマッピングと集計も読み込みますか？（今のものと置き換えます）",
                                           L"GBC24 Viewer", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES;
    // 置き換える前の設定を backup に 1 つだけ残す
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t when[32];
    swprintf(when, 32, L"%04d-%02d-%02d %02d:%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute);
    CreateDirectoryW((wstring(g_dataDir) + L"\\backup").c_str(), nullptr);
    if (!writeFileAtomic(backupPath().c_str(), packSettings(withData, when))) logError(L"読み込む前の設定を残せませんでした");
    applyPack(es, withData);
    rememberDir(file);
    mbox(owner, L"設定を読み込みました。", L"GBC24 Viewer", MB_ICONINFORMATION);
}

static bool hasBackup() { return GetFileAttributesW(backupPath().c_str()) != INVALID_FILE_ATTRIBUTES; }
static void restoreBackup(HWND owner) {
    std::string d, bo;
    std::vector<ZipEntry> es;
    bool        hasData = false;
    if (!readBytes(backupPath().c_str(), d)) return;
    wstring why = checkPack(d, es, hasData, bo);
    if (!why.empty()) {
        logError(L"読み込む前の設定に戻せませんでした: " + why);
        mbox(owner, (L"戻せませんでした。\n\n" + why).c_str(), L"GBC24 Viewer", MB_ICONWARNING);
        return;
    }
    wstring q = fromUtf8(bo) + L" に読み込む前の設定に戻します。今の設定は消えます。";
    if (mbox(owner, q.c_str(), L"GBC24 Viewer", MB_OKCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2) != IDOK) return;
    applyPack(es, hasData);
    DeleteFileW(backupPath().c_str()); // 戻したら backup は消す
}

// ---------------------------------------------------------------- 診断情報のコピー

static void copyDiagnostics(HWND owner) {
    Model m;
    EnterCriticalSection(&g_lock);
    m = g_model;
    LeaveCriticalSection(&g_lock);
    wstring s = L"GBC24 Viewer 1.1.0\r\n";
    typedef LONG(WINAPI * RtlGetVersionF)(OSVERSIONINFOW *);
    OSVERSIONINFOW ov = {sizeof(ov)};
    if (auto f = (RtlGetVersionF)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion")) f(&ov);
    wchar_t b[256];
    swprintf(b, 256, L"Windows %lu.%lu (ビルド %lu)\r\n", ov.dwMajorVersion, ov.dwMinorVersion, ov.dwBuildNumber);
    s += b;
    s += wstring(L"接続の状態：") + linkWord(m.link) + L"\r\n";
    if (m.info.valid) {
        swprintf(b, 256, L"ファーム：%ls・%ls・%ls・20%02d-%02d-%02d\r\n", m.isVial ? L"Vial" : L"QMK", m.info.mcu == 1 ? L"RP2040" : L"ATmega32U4",
                 m.info.pointing == Pointing::Trackball ? L"トラックボール" : L"ジョイスティック", m.info.year, m.info.month, m.info.day);
        s += b;
    }
    swprintf(b, 256, L"画面の拡大率：%u%%\r\n読み取り：毎秒 %.0f 回\r\n", dpiOf(g_hwnd) * 100 / 96, m.pollHz);
    s += b;
    s += L"ログのある場所：" + logDir() + L"\r\n直近のエラー：\r\n";
    EnterCriticalSection(&g_logLock);
    if (g_recentErrors.empty()) s += L"  なし\r\n";
    for (auto &e : g_recentErrors) s += L"  " + e + L"\r\n";
    LeaveCriticalSection(&g_logLock);
    if (!OpenClipboard(owner)) return;
    EmptyClipboard();
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (s.size() + 1) * sizeof(wchar_t));
    if (h) {
        memcpy(GlobalLock(h), s.c_str(), (s.size() + 1) * sizeof(wchar_t));
        GlobalUnlock(h);
        SetClipboardData(CF_UNICODETEXT, h);
    }
    CloseClipboard();
}
