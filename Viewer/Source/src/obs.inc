// GBC24 Viewer: OBS ブラウザソース (仕様書「OBS ブラウザソース」)。main.cpp の settings.inc の前で #include する
//
// 127.0.0.1 だけで待ち受け (ファイアウォールの確認は出ない)。ページは配信モードの見た目を透明な背景で出し、
// OBS 側の幅と高さに合わせて縦横比を保って拡大縮小する。EXE が止まっている間は透明のまま 1 秒ごとにつなぎ直す。

static void (*g_obsBalloon)(Graphics &, int, int) = nullptr; // balloon.inc の後で入れる

namespace obs {

static SOCKET           lsock = INVALID_SOCKET;
static volatile bool    running = false;
static int              port = 0;          // 実際に待ち受けている番号 (0 = 止まっている)
static CRITICAL_SECTION cs;
static std::string      png;               // いちばん新しい画面 (PNG)
static volatile unsigned frameId = 0;
static volatile DWORD   lastReq = 0;       // 最後にページから画面を頼まれた時刻 (頼まれている間だけ描く)
static bool             inited = false;

static const char *PAGE =
    "<!doctype html><html><head><meta charset=\"utf-8\"><title>GBC24 Viewer</title><style>"
    "html,body{margin:0;width:100%;height:100%;background:transparent;overflow:hidden}"
    "img{position:absolute;left:0;top:0;width:100%;height:100%;object-fit:contain}</style></head><body><img id=\"f\" alt=\"\"><script>"
    "const img=document.getElementById('f');let id=0,url=null;"
    "async function loop(){for(;;){try{const r=await fetch('/frame?after='+id,{cache:'no-store'});"
    "if(!r.ok)throw 0;id=+(r.headers.get('X-Frame')||0);const b=await r.blob();const u=URL.createObjectURL(b);"
    "await new Promise(res=>{img.onload=res;img.onerror=res;img.src=u;});if(url)URL.revokeObjectURL(url);url=u;}"
    "catch(e){img.removeAttribute('src');id=0;await new Promise(r=>setTimeout(r,1000));}}}loop();"
    "</script></body></html>";

static void sendAll(SOCKET s, const std::string &d) {
    size_t off = 0;
    while (off < d.size()) {
        int n = send(s, d.data() + off, (int)std::min<size_t>(d.size() - off, 65536), 0);
        if (n <= 0) return;
        off += n;
    }
}

static DWORD WINAPI client(LPVOID p) {
    SOCKET s = (SOCKET)(uintptr_t)p;
    DWORD  to = 3000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&to, sizeof(to));
    std::string req;
    char        buf[2048];
    while (req.find("\r\n\r\n") == std::string::npos && req.size() < 8192) {
        int n = recv(s, buf, sizeof(buf), 0);
        if (n <= 0) break;
        req.append(buf, n);
    }
    std::string path;
    if (req.rfind("GET ", 0) == 0) path = req.substr(4, req.find(' ', 4) - 4);
    if (path == "/" || path == "/index.html") {
        std::string body = PAGE;
        sendAll(s, "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\nContent-Length: " + std::to_string(body.size()) +
                       "\r\nConnection: close\r\n\r\n" + body);
    } else if (path.rfind("/frame", 0) == 0) {
        unsigned after = 0;
        size_t   q = path.find("after=");
        if (q != std::string::npos) after = (unsigned)strtoul(path.c_str() + q + 6, nullptr, 10);
        lastReq = GetTickCount();
        for (int i = 0; i < 70 && frameId == after && running; i++) { // 新しい画面ができるまで最大 1 秒待つ
            Sleep(15);
            lastReq = GetTickCount();
        }
        std::string body;
        unsigned    idNow;
        EnterCriticalSection(&cs);
        body = png;
        idNow = frameId;
        LeaveCriticalSection(&cs);
        if (body.empty()) sendAll(s, "HTTP/1.1 503 Service Unavailable\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
        else
            sendAll(s, "HTTP/1.1 200 OK\r\nContent-Type: image/png\r\nCache-Control: no-store\r\nX-Frame: " + std::to_string(idNow) +
                           "\r\nAccess-Control-Expose-Headers: X-Frame\r\nContent-Length: " + std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
    } else sendAll(s, "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
    shutdown(s, SD_SEND);
    closesocket(s);
    return 0;
}

static DWORD WINAPI acceptLoop(LPVOID) {
    while (running) {
        fd_set fs;
        FD_ZERO(&fs);
        FD_SET(lsock, &fs);
        timeval tv = {0, 300000};
        if (select(0, &fs, nullptr, nullptr, &tv) <= 0) continue;
        SOCKET c = accept(lsock, nullptr, nullptr);
        if (c == INVALID_SOCKET) continue;
        HANDLE t = CreateThread(nullptr, 0, client, (LPVOID)(uintptr_t)c, 0, nullptr);
        if (t) CloseHandle(t);
        else closesocket(c);
    }
    return 0;
}

static void stop() {
    if (!running) return;
    running = false;
    closesocket(lsock);
    lsock = INVALID_SOCKET;
    port = 0;
}

// 待ち受けを始める。番号が使われていたら次の番号を順に試す
static bool start(int want) {
    stop();
    if (!inited) {
        WSADATA wd;
        if (WSAStartup(MAKEWORD(2, 2), &wd) != 0) return false;
        InitializeCriticalSection(&cs);
        inited = true;
    }
    for (int p = want; p < want + 20 && p <= 65535; p++) {
        SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (s == INVALID_SOCKET) return false;
        BOOL one = TRUE;
        setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&one, sizeof(one));
        sockaddr_in a = {};
        a.sin_family = AF_INET;
        a.sin_port = htons((u_short)p);
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); // 自分の PC からだけ
        if (bind(s, (sockaddr *)&a, sizeof(a)) == 0 && listen(s, 16) == 0) {
            lsock = s;
            port = p;
            running = true;
            HANDLE t = CreateThread(nullptr, 0, acceptLoop, nullptr, 0, nullptr);
            if (t) CloseHandle(t);
            return true;
        }
        closesocket(s);
    }
    logError(L"OBS ブラウザソースの番号をすべて使えませんでした");
    return false;
}

static wstring address() { return L"http://127.0.0.1:" + std::to_wstring(port ? port : g_set.c.obsPort) + L"/"; }

// 配信モードの大きさ (100% の px)
static SIZE streamSize() {
    int   arr = g_set.ms[1].arr;
    float U = uFor(g_set.ms[1].zoom, 96); // OBS の絵は 96dpi の大きさ (上の段は入れない)
    int   save = g_set.mode;
    g_set.mode = 1;
    SIZE  s = {(LONG)lroundf(U * totalWU(1, arr)), (LONG)lroundf(U * totalHU(1, arr))};
    g_set.mode = save;
    return s;
}

// 画面を描いて PNG にする (メインのスレッドから。頼まれている間だけ)
static void render() {
    if (!running || GetTickCount() - lastReq > 3000) return;
    SIZE sz = streamSize();
    if (sz.cx <= 0 || sz.cy <= 0) return;
    // 本体の窓のための状態を描き換えないように残しておく
    auto parts = g_parts;
    auto tabs = g_tabHits;
    auto icons = g_iconHits;
    auto bands = g_bandHits;
    int  view = g_viewShown;
    int  badge[4];
    memcpy(badge, g_tabBadge, sizeof(badge));
    int save = g_set.mode;
    g_set.mode = 1;
    Bitmap bmp(sz.cx, sz.cy, PixelFormat32bppPARGB);
    {
        Graphics g(&bmp);
        g_transpNow = true;
        g_noHeader = true;
        paintBody(g, sz.cx, sz.cy);
        g_noHeader = false;
        if (g_obsBalloon) g_obsBalloon(g, sz.cx, sz.cy); // 配信モードの吹き出し (映すときだけ)
        g_transpNow = false;
    }
    g_set.mode = save;
    applyPalette();
    g_parts = parts;
    g_tabHits = tabs;
    g_iconHits = icons;
    g_bandHits = bands;
    g_viewShown = view;
    memcpy(g_tabBadge, badge, sizeof(badge));
    CLSID   id;
    IStream *st = nullptr;
    if (!pngClsid(&id) || CreateStreamOnHGlobal(nullptr, TRUE, &st) != S_OK) return;
    if (bmp.Save(st, &id, nullptr) == Ok) {
        STATSTG ss;
        st->Stat(&ss, STATFLAG_NONAME);
        std::string d((size_t)ss.cbSize.QuadPart, 0);
        LARGE_INTEGER z = {};
        st->Seek(z, STREAM_SEEK_SET, nullptr);
        ULONG got = 0;
        st->Read(&d[0], (ULONG)d.size(), &got);
        EnterCriticalSection(&cs);
        png.swap(d);
        frameId++;
        LeaveCriticalSection(&cs);
    }
    st->Release();
}

} // namespace obs
