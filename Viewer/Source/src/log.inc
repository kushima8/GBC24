// GBC24 Viewer: エラーのログ (仕様書「ファイルとデータ」「配布とサポート」)。main.cpp の names.inc の後で #include する
//
// GBC24Viewer_data/log/GBC24Viewer_2026-12-11.log に 1 日 1 ファイル。30 日より古いものは起動時に消す。
// キーの入力や別名称は書かない。エラーのない日はファイルを作らない。

static CRITICAL_SECTION      g_logLock;
static std::vector<wstring>  g_recentErrors; // 診断情報に入れる直近のエラー (10 件)

static wstring logDir() { return wstring(g_dataDir) + L"\\log"; }

void logError(const wchar_t *what) { // 通信側からも呼ぶ (comm.h)
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t head[64], file[MAX_PATH];
    swprintf(head, 64, L"%04d-%02d-%02d %02d:%02d:%02d ", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    EnterCriticalSection(&g_logLock);
    CreateDirectoryW(logDir().c_str(), nullptr);
    swprintf(file, MAX_PATH, L"%ls\\GBC24Viewer_%04d-%02d-%02d.log", logDir().c_str(), t.wYear, t.wMonth, t.wDay);
    std::string line = toUtf8(wstring(head) + what) + "\r\n";
    HANDLE h = CreateFileW(file, FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, 0, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        DWORD w;
        WriteFile(h, line.data(), (DWORD)line.size(), &w, nullptr);
        CloseHandle(h);
    }
    g_recentErrors.push_back(wstring(head) + what);
    if (g_recentErrors.size() > 10) g_recentErrors.erase(g_recentErrors.begin());
    LeaveCriticalSection(&g_logLock);
}
static void logError(const wstring &what) { logError(what.c_str()); }

// 30 日より古いログを消す
static void logPurge() {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((logDir() + L"\\GBC24Viewer_*.log").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    ULARGE_INTEGER n = {{now.dwLowDateTime, now.dwHighDateTime}};
    do {
        ULARGE_INTEGER w = {{fd.ftLastWriteTime.dwLowDateTime, fd.ftLastWriteTime.dwHighDateTime}};
        if (n.QuadPart > w.QuadPart && n.QuadPart - w.QuadPart > 30ULL * 864000000000ULL) DeleteFileW((logDir() + L"\\" + fd.cFileName).c_str());
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

static void openFolder(const wstring &dir) {
    CreateDirectoryW(dir.c_str(), nullptr);
    ShellExecuteW(nullptr, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

// 予期しないエラーで落ちるとき: 落ちる前にログを書き、「エラーで終了しました」と「ログフォルダを開く」を出す
static LONG WINAPI crashFilter(EXCEPTION_POINTERS *e) {
    wchar_t b[160];
    swprintf(b, 160, L"予期しないエラーで終了しました (コード 0x%08lX、場所 %p)", e->ExceptionRecord->ExceptionCode, e->ExceptionRecord->ExceptionAddress);
    logError(b);
    if (MessageBoxW(nullptr, L"エラーで終了しました。\n\nログフォルダを開きますか？（問い合わせのときにログを添えてください）", L"GBC24 Viewer",
                    MB_YESNO | MB_ICONERROR) == IDYES)
        openFolder(logDir());
    return EXCEPTION_EXECUTE_HANDLER;
}
