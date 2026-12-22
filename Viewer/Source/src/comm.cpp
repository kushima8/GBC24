// GBC24 Viewer: 通信スレッド。今の EXE (旧 UI) の通信部分を土台にしている
#include "comm.h"
#include <cfgmgr32.h>

CRITICAL_SECTION g_lock;
Model            g_model;
volatile bool    g_quit = false, g_reqUnlock = false, g_reqReload = false, g_demo = false, g_demoTrackball = false, g_manualOff = false;
volatile bool    g_demoVial = false; // デモを Vial 版としてつないだ形にする (既定は QMK 版: タップダンスは出さない)
volatile int     g_readRate = 0;
uint32_t         g_press[42] = {};
std::vector<DevInfo> g_devs;
std::wstring     g_devWanted, g_devCurrent;
volatile bool    g_chooseNeeded = false, g_chooseWait = false, g_reqChoose = false, g_pausedByOther = false, g_pauseOnOther = true;
static int       s_foreign = 0;      // ほかのアプリへの応答らしいものを受け取った数
static DWORD     s_foreignT = 0;

// USB の親デバイスのインスタンス ID (HID → USB のインターフェース → USB の本体)
static std::wstring parentId(const wchar_t *ifacePath) {
    // インターフェースのパスからデバイスのインスタンス ID を作る: \\?\hid#vid_..#7&..&0000#{guid} → HID\VID_..\7&..&0000
    std::wstring p = ifacePath;
    if (p.rfind(L"\\\\?\\", 0) == 0) p = p.substr(4);
    size_t g = p.rfind(L"#{");
    if (g != std::wstring::npos) p = p.substr(0, g);
    for (auto &c : p)
        if (c == L'#') c = L'\\';
    DEVINST inst;
    if (CM_Locate_DevNodeW(&inst, (DEVINSTID_W)p.c_str(), CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS) return p;
    std::wstring best = p;
    for (int up = 0; up < 3; up++) { // 親をたどって USB\VID_ のうち「MI_」が付かないもの (複合デバイスの本体) を探す
        DEVINST par;
        if (CM_Get_Parent(&par, inst, 0) != CR_SUCCESS) break;
        wchar_t id[512];
        if (CM_Get_Device_IDW(par, id, 512, 0) != CR_SUCCESS) break;
        std::wstring s = id;
        if (s.rfind(L"USB\\", 0) == 0) {
            best = s;
            if (s.find(L"MI_") == std::wstring::npos) break;
        }
        inst = par;
    }
    return best;
}
static std::wstring portWords(const std::wstring &id) { // 「USB ポート 3」(末尾の &数字)。なければ ID の末尾
    size_t a = id.find_last_of(L'&');
    if (a != std::wstring::npos && a + 1 < id.size() && iswdigit(id[a + 1])) return L"USB ポート " + id.substr(a + 1);
    size_t b = id.find_last_of(L'\\');
    return L"USB " + (b == std::wstring::npos ? id : id.substr(b + 1));
}

// 押した回数を数える (よく押すキーの集計の材料。g_lock の中で呼ぶ)
static uint8_t s_prevMat[ROWS] = {}, s_prevDir = 0;
static void countPresses(const State &s, int dCw, int dCcw) {
    for (int r = 0; r < ROWS; r++) {
        uint8_t up = s.matrix[r] & ~s_prevMat[r];
        for (int c = 0; c < COLS; c++)
            if (up & (1 << c)) g_press[r * 8 + c]++;
        s_prevMat[r] = s.matrix[r];
    }
    // スティックの 4 方向 (デジタルのときだけキーとして数える)。上・右・下・左 = (1,7)(2,6)(3,4)(2,5)
    static const int DIRBIT[5] = {-1, 1 * 8 + 7, 2 * 8 + 6, 3 * 8 + 4, 2 * 8 + 5};
    // 方向ごとに、新しく押された向きを 1 回と数える (斜めは 2 方向それぞれ。ほかのキーと同じ数え方)
    uint8_t d = s.pointing == Pointing::Joystick ? dirMask(s.version, s.joyDir) : 0;
    if (s.pointing == Pointing::Joystick && s.joyMode == 0)
        for (int b = 0; b < 4; b++)
            if ((d & ~s_prevDir) & (1 << b)) g_press[DIRBIT[b + 1]]++;
    s_prevDir = d;
    if (dCcw > 0) g_press[40] += dCcw;
    if (dCw > 0) g_press[41] += dCw;
}

// ============================================================ HID

struct Hid {
    HANDLE h = INVALID_HANDLE_VALUE;
    HANDLE evR = nullptr, evW = nullptr;
    int    inLen = 33, outLen = 33;

    bool isOpen() const { return h != INVALID_HANDLE_VALUE; }
    void close() {
        if (isOpen()) { CancelIo(h); CloseHandle(h); h = INVALID_HANDLE_VALUE; }
    }
    // パスを指定して開く (GBC24 の Raw HID でなければ失敗)
    bool openPath(const std::wstring &path) {
        if (!evR) evR = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!evW) evW = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        HANDLE f = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
        if (f == INVALID_HANDLE_VALUE) return false;
        int il, ol;
        if (!isRaw(f, il, ol)) { CloseHandle(f); return false; }
        inLen = il;
        outLen = ol;
        h = f;
        return true;
    }
    static bool isRaw(HANDLE f, int &il, int &ol) {
        HIDD_ATTRIBUTES at;
        at.Size = sizeof(at);
        bool ok = false;
        PHIDP_PREPARSED_DATA pp = nullptr;
        if (HidD_GetAttributes(f, &at) && at.VendorID == USB_VID && at.ProductID == USB_PID && HidD_GetPreparsedData(f, &pp)) {
            HIDP_CAPS caps;
            if (HidP_GetCaps(pp, &caps) == HIDP_STATUS_SUCCESS && caps.UsagePage == RAW_USAGE_PAGE && caps.Usage == RAW_USAGE &&
                caps.InputReportByteLength >= 33 && caps.OutputReportByteLength >= 33) {
                il = caps.InputReportByteLength;
                ol = caps.OutputReportByteLength;
                ok = true;
            }
            HidD_FreePreparsedData(pp);
        }
        return ok;
    }
    // つながっている GBC24 の Raw HID の一覧 (パスと id)
    static std::vector<DevInfo> list() {
        std::vector<DevInfo> out;
        GUID guid;
        HidD_GetHidGuid(&guid);
        HDEVINFO di = SetupDiGetClassDevsW(&guid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
        if (di == INVALID_HANDLE_VALUE) return out;
        SP_DEVICE_INTERFACE_DATA ifd;
        ifd.cbSize = sizeof(ifd);
        for (DWORD i = 0; SetupDiEnumDeviceInterfaces(di, nullptr, &guid, i, &ifd); i++) {
            DWORD need = 0;
            SetupDiGetDeviceInterfaceDetailW(di, &ifd, nullptr, 0, &need, nullptr);
            if (!need) continue;
            std::vector<BYTE> buf(need);
            auto *det = (SP_DEVICE_INTERFACE_DETAIL_DATA_W *)buf.data();
            det->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
            if (!SetupDiGetDeviceInterfaceDetailW(di, &ifd, det, need, nullptr, nullptr)) continue;
            HANDLE f = CreateFileW(det->DevicePath, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
            if (f == INVALID_HANDLE_VALUE) continue;
            int il, ol;
            if (isRaw(f, il, ol)) {
                DevInfo d;
                d.path = det->DevicePath;
                d.id = parentId(det->DevicePath);
                d.label = portWords(d.id);
                out.push_back(d);
            }
            CloseHandle(f);
        }
        SetupDiDestroyDeviceInfoList(di);
        return out;
    }
    // GBC24 の Raw HID インターフェース (Usage Page 0xFF60 / Usage 0x61) を探して開く (使わない。openPath を使う)
    bool openFirst() {
        if (!evR) evR = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!evW) evW = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        GUID guid;
        HidD_GetHidGuid(&guid);
        HDEVINFO di = SetupDiGetClassDevsW(&guid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
        if (di == INVALID_HANDLE_VALUE) return false;
        SP_DEVICE_INTERFACE_DATA ifd;
        ifd.cbSize = sizeof(ifd);
        for (DWORD i = 0; !isOpen() && SetupDiEnumDeviceInterfaces(di, nullptr, &guid, i, &ifd); i++) {
            DWORD need = 0;
            SetupDiGetDeviceInterfaceDetailW(di, &ifd, nullptr, 0, &need, nullptr);
            if (!need) continue;
            std::vector<BYTE> buf(need);
            auto *det = (SP_DEVICE_INTERFACE_DETAIL_DATA_W *)buf.data();
            det->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
            if (!SetupDiGetDeviceInterfaceDetailW(di, &ifd, det, need, nullptr, nullptr)) continue;
            HANDLE f = CreateFileW(det->DevicePath, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
            if (f == INVALID_HANDLE_VALUE) continue;
            HIDD_ATTRIBUTES at;
            at.Size = sizeof(at);
            bool ok = false;
            PHIDP_PREPARSED_DATA pp = nullptr;
            if (HidD_GetAttributes(f, &at) && at.VendorID == USB_VID && at.ProductID == USB_PID && HidD_GetPreparsedData(f, &pp)) {
                HIDP_CAPS caps;
                if (HidP_GetCaps(pp, &caps) == HIDP_STATUS_SUCCESS && caps.UsagePage == RAW_USAGE_PAGE && caps.Usage == RAW_USAGE &&
                    caps.InputReportByteLength >= 33 && caps.OutputReportByteLength >= 33) {
                    inLen = caps.InputReportByteLength;
                    outLen = caps.OutputReportByteLength;
                    ok = true;
                }
                HidD_FreePreparsedData(pp);
            }
            if (ok) h = f; else CloseHandle(f);
        }
        SetupDiDestroyDeviceInfoList(di);
        return isOpen();
    }
    bool write(const uint8_t *req) {
        std::vector<BYTE> b(outLen, 0); // [0] はレポート ID (0)
        memcpy(b.data() + 1, req, 32);
        OVERLAPPED ov = {};
        ov.hEvent = evW;
        ResetEvent(evW);
        DWORD n = 0;
        if (!WriteFile(h, b.data(), (DWORD)b.size(), &n, &ov)) {
            if (GetLastError() != ERROR_IO_PENDING) return false;
            if (WaitForSingleObject(evW, 500) != WAIT_OBJECT_0) {
                CancelIo(h);
                GetOverlappedResult(h, &ov, &n, TRUE); // 取り消しが終わるまで待つ (先に戻ると、もうない ov と b に書かれることがある)
                return false;
            }
            if (!GetOverlappedResult(h, &ov, &n, FALSE)) return false;
        }
        return true;
    }
    // 1 = 受信した / 0 = 時間切れ / -1 = エラー (切断)
    int read(uint8_t *resp, DWORD timeoutMs) {
        return readRaw(resp, timeoutMs);
    }
    int readRaw(uint8_t *resp, DWORD timeoutMs) {
        std::vector<BYTE> b(inLen, 0);
        OVERLAPPED ov = {};
        ov.hEvent = evR;
        ResetEvent(evR);
        DWORD n = 0;
        if (!ReadFile(h, b.data(), (DWORD)b.size(), &n, &ov)) {
            if (GetLastError() != ERROR_IO_PENDING) return -1;
            DWORD w = WaitForSingleObject(evR, timeoutMs);
            if (w != WAIT_OBJECT_0) {
                CancelIo(h);
                GetOverlappedResult(h, &ov, &n, TRUE);
                return 0;
            }
            if (!GetOverlappedResult(h, &ov, &n, FALSE)) return -1;
        }
        if (n < 33) return 0;
        memcpy(resp, b.data() + 1, 32);
        return 1;
    }
    void drain() {
        uint8_t t[32];
        for (int i = 0; i < 8 && read(t, 1) == 1; i++) {}
    }
};

static Hid g_hid;

// ほかのアプリ (Remap・Vial など) への応答らしいもの: VIA のコマンド番号で始まり、自分の要求とは違う
static void noteForeign(const uint8_t *resp, const uint8_t *req) {
    uint8_t c = resp[0];
    bool    via = (c >= 0x01 && c <= 0x15) || c == 0xFE;
    if (!via || c == req[0] || c == ID0) return;
    DWORD now = GetTickCount();
    if (now - s_foreignT > 2000) s_foreign = 0;
    s_foreignT = now;
    if (++s_foreign >= 3 && g_pauseOnOther) g_pausedByOther = true; // 2 秒のうちに 3 回 → ほかのアプリが通信している
}
template <class F> static bool xfer(const uint8_t *req, uint8_t *resp, F accept) {
    if (!g_hid.write(req)) return false;
    for (int tries = 0; tries < 4; tries++) {
        int r = g_hid.read(resp, 250);
        if (r < 0) return false;
        if (r == 1 && accept(resp)) return true;
        if (r == 1) noteForeign(resp, req);
    }
    return false;
}

static Reply viewerCmd(uint8_t cmd, uint8_t *resp) {
    uint8_t req[32] = {ID0, ID1, cmd};
    if (!xfer(req, resp, [&](const uint8_t *r) { return classify(r, cmd) != Reply::Bad; })) return Reply::Bad;
    return classify(resp, cmd);
}

static bool viaCmd(uint8_t *req, uint8_t *resp) {
    uint8_t id = req[0];
    return xfer(req, resp, [&](const uint8_t *r) { return r[0] == id || r[0] == 0xFF; }) && resp[0] == id;
}

// Vial のコマンド (応答にコマンド番号が返らないので、送る前に古い応答を捨てておく)
static bool vialCmd(uint8_t sub, uint8_t a, uint8_t b, uint8_t *resp) {
    uint8_t req[32] = {0xFE, sub, a, b};
    g_hid.drain();
    return xfer(req, resp, [](const uint8_t *) { return true; });
}

static void bump() { g_model.seq++; }

// キーマップ・ダイヤル・タップダンスの中身を読む。between は通信 1 回ごとに呼ばれる
template <class F> static bool readKeymap(bool isVial, int viaVersion, F between) {
    uint8_t req[32] = {0x11}, resp[32];
    if (!viaCmd(req, resp)) return false;
    int layers = std::min<int>(resp[1], MAX_LAYERS);
    if (layers <= 0) return false;
    std::vector<uint8_t> raw(layers * ROWS * COLS * 2);
    for (size_t off = 0; off < raw.size();) {
        size_t n = std::min<size_t>(28, raw.size() - off);
        uint8_t q[32] = {0x12, (uint8_t)(off >> 8), (uint8_t)off, (uint8_t)n};
        if (!viaCmd(q, resp)) return false;
        memcpy(raw.data() + off, resp + 4, n);
        off += n;
        if (!between()) return false;
    }
    uint16_t enc[MAX_LAYERS][2] = {};
    for (int l = 0; l < layers; l++) {
        if (isVial) {
            if (!vialCmd(0x03, (uint8_t)l, 0, resp)) return false;
            enc[l][0] = (uint16_t)((resp[0] << 8) | resp[1]);
            enc[l][1] = (uint16_t)((resp[2] << 8) | resp[3]);
            if (!between()) return false;
        } else if (viaVersion >= 10) {
            for (int cw = 0; cw < 2; cw++) {
                uint8_t q[32] = {0x14, (uint8_t)l, 0, (uint8_t)cw};
                if (!viaCmd(q, resp)) return false;
                enc[l][cw] = (uint16_t)((resp[4] << 8) | resp[5]);
            }
        }
    }
    // タップダンスの中身 (Vial 版だけ。QMK 版は読めないので「TD 0」とだけ出す)
    int      tdN = 0;
    uint16_t td[MAX_TD][5] = {};
    if (isVial && vialCmd(0x0D, 0x00, 0, resp)) {
        tdN = std::min<int>(resp[0], MAX_TD);
        for (int i = 0; i < tdN; i++) {
            if (!vialCmd(0x0D, 0x01, (uint8_t)i, resp)) return false;
            if (resp[0] == 0)
                for (int k = 0; k < 5; k++) td[i][k] = le16(resp + 1 + k * 2);
            if (!between()) return false;
        }
    }
    // マクロの中身 (VIA: 0x0C 個数・0x0D 大きさ・0x0E 中身)。読めなくてもキー配置の表示は続ける
    int                  macroN = 0;
    std::vector<uint8_t> mac;
    {
        uint8_t q[32] = {0x0C};
        if (viaCmd(q, resp)) macroN = resp[1];
    }
    if (macroN > 0) {
        uint8_t q[32] = {0x0D};
        if (viaCmd(q, resp)) {
            int size = std::min<int>((resp[1] << 8) | resp[2], 2048), zeros = 0;
            for (int off = 0; off < size && zeros < macroN;) {
                int     n = std::min(28, size - off);
                uint8_t q2[32] = {0x0E, (uint8_t)(off >> 8), (uint8_t)off, (uint8_t)n};
                if (!viaCmd(q2, resp)) break;
                for (int i = 0; i < n; i++) {
                    mac.push_back(resp[4 + i]);
                    if (resp[4 + i] == 0) zeros++;
                }
                off += n;
                if (!between()) return false;
            }
        }
    }
    EnterCriticalSection(&g_lock);
    g_model.macroCount = macroN;
    g_model.macroLen = (int)std::min<size_t>(mac.size(), sizeof(g_model.macroBuf));
    if (g_model.macroLen) memcpy(g_model.macroBuf, mac.data(), g_model.macroLen);
    g_model.keymapGen++;
    g_model.layerCount = layers;
    for (int l = 0; l < layers; l++)
        for (int r = 0; r < ROWS; r++)
            for (int c = 0; c < COLS; c++) {
                const uint8_t *p = &raw[((l * ROWS + r) * COLS + c) * 2];
                g_model.keymap[l][r][c] = (uint16_t)((p[0] << 8) | p[1]);
            }
    memcpy(g_model.enc, enc, sizeof(enc));
    g_model.tdCount = tdN;
    memcpy(g_model.td, td, sizeof(td));
    g_model.keymapValid = true;
    bump();
    LeaveCriticalSection(&g_lock);
    return true;
}

static void setLink(Link l) {
    EnterCriticalSection(&g_lock);
    if (g_model.link != l) { g_model.link = l; bump(); }
    LeaveCriticalSection(&g_lock);
}

static void waitMs(DWORD ms) {
    for (DWORD t = 0; t < ms && !g_quit && !g_demo && !g_manualOff; t += 20) Sleep(20);
}

// ---- デモ表示 (機器なしで見た目を確認する。--demo / --demo-trackball)
static void demoStep() {
    static const uint16_t base[ROWS][COLS] = {
        {0x011D, 0x031D, 0x05, 0x08, 0x0A, 0x0C, 0x0F, 0x29}, {0x0116, 0x0106, 0x0119, 0x10, 0x1B, 0x28, 0, 0x52},
        {0x0819, 0x0219, 0x011A, 0x5700, 0, 0x50, 0x4F, 0x2C}, {0x1A, 0x19, 0xE1, 0xE0, 0x51, 0, 0, 0},
        {0x4C, 0x09, 0x0127, 0x29, 0, 0, 0, 0}};
    static DWORD t0 = GetTickCount();
    double t = (GetTickCount() - t0) / 1000.0;
    Model  m;
    m.link = Link::Demo;
    m.isVial = g_demoVial; // デモは QMK 版 (Remap) でつないだ形。QMK 版はタップダンス機能が有効ではないため出さない
    m.layerCount = 4;
    m.keymapValid = true;
    for (int l = 0; l < 4; l++) {
        memcpy(m.keymap[l], base, sizeof(base));
        m.enc[l][0] = 0x2F; // [
        m.enc[l][1] = 0x30; // ]
    }
    m.keymap[0][0][4] = 0x5221;             // MO(1)
    m.keymap[0][1][4] = 0x421B;             // LT(2, X)
    m.keymap[0][0][3] = 0x2204;             // MT(Shift, A)
    m.keymap[0][1][3] = 0x00A9;             // 音量＋
    m.keymap[0][3][1] = 0x7700;             // M0
    m.keymap[0][0][6] = 0x52A1;             // OSM(Ctrl)
    m.keymap[0][1][6] = 0x0000;             // なし
    m.keymap[0][3][2] = g_demoTrackball ? 0x7E06 : 0x7E11; // Scrl TO / Joy Mous
    m.keymap[1][0][0] = 0x0001;             // 透過
    m.keymap[1][0][1] = 0x003A;             // F1
    if (!g_demoVial) // QMK 版: タップダンスのキーは E にしておく (QMK 版はタップダンスが有効ではない)
        for (int l = 0; l < 4; l++)
            for (int r = 0; r < ROWS; r++)
                for (int c = 0; c < COLS; c++)
                    if ((m.keymap[l][r][c] & 0xFF00) == 0x5700) m.keymap[l][r][c] = 0x08;
    m.tdCount = g_demoVial ? 1 : 0;
    m.td[0][0] = 0x08; m.td[0][1] = 0xE2; m.td[0][2] = 0x0108; m.td[0][3] = 0xE1; m.td[0][4] = 200;
    State &s = m.st;
    s.version = 2;
    s.pointing = g_demoTrackball ? Pointing::Trackball : Pointing::Joystick;
    int k = (int)(t * 3) % 24;
    static const uint8_t order[24][2] = {{0,0},{0,1},{0,2},{0,3},{1,0},{1,1},{1,2},{1,3},{2,0},{2,1},{2,2},{2,3},{3,0},{3,1},{3,2},{3,3},{0,4},{0,5},{0,6},{0,7},{1,4},{1,5},{4,0},{4,1}};
    if (fmod(t * 3, 1.0) < 0.6) s.matrix[order[k][0]] |= (uint8_t)(1 << order[k][1]);
    bool l1 = fmod(t, 12) > 9;
    s.layerState = l1 ? 0x03 : 0x01;
    s.defaultLayerState = 0x01;
    s.mods = fmod(t, 6) > 4 ? 0x03 : 0;
    if (fmod(t, 5) > 4.2) s.matrix[4] |= 0x04;
    // ダイヤル: 右に 4 クリック → 止まる → 左に 2 クリック
    double ph = fmod(t, 6);
    int    cw = 0, ccw = 0, cyc = (int)(t / 6);
    cw = cyc * 4 + (ph < 1.2 ? (int)(ph / 0.3) : 4);
    ccw = cyc * 2 + (ph > 3.0 && ph < 3.6 ? (int)((ph - 3.0) / 0.3) : (ph >= 3.6 ? 2 : 0));
    m.encCwTotal = cw;
    m.encCcwTotal = ccw;
    double tp = fmod(t, 9);
    // タップダンス (QMK と同じ動き: 確定して離すとすぐ状態が消える): 1 回 → 長押し → 2 回
    {
        int  cnt = 0;
        bool pr = false, fin = false;
        if (tp > 6.5 && tp < 6.82) { cnt = 1; pr = tp < 6.62; }                    // 1 回: 押して離し、タームが過ぎたら消える
        else if (tp > 7.4 && tp < 8.2) { cnt = 1; pr = true; fin = tp > 7.6; }     // 長押し: 押したままタームが過ぎて確定、離すと消える
        else if (tp > 8.4 && tp < 8.9) { cnt = tp < 8.6 ? 1 : 2; pr = (tp < 8.5) || (tp > 8.6 && tp < 8.7); } // 2 回
        if (cnt && g_demoVial) {
            s.tdIndex = 1;
            s.tdCount = cnt;
            s.tdPressed = pr;
            s.tdFinished = fin;
            if (pr) s.matrix[2] |= 0x08;
        }
    }
    Config &c = m.cfg;
    c.valid = true;
    c.version = s.version;
    c.pointing = s.pointing;
    Info &i = m.info;
    i.valid = true;
    i.version = s.version;
    i.pointing = s.pointing;
    i.mcu = 1; i.oled = true; i.tapDance = g_demoVial; i.oneShot = true;
    i.year = 26; i.month = 12; i.day = 1; i.hour = 1; i.minute = 11;
    if (s.pointing == Pointing::Joystick) {
        int mode = (int)(t / 8) % 3;
        s.joyMode = c.joyMode = (uint8_t)mode;
        c.joySpeed = 15; c.dzDigital = 54; c.dzMouse = 24; c.dzAnalog = 12;
        c.diag = 1; c.diagTh = 25; // 斜め入力: オン 角度
        c.calSaved = true; c.calSpanSaved = true;
        c.centerX = 530; c.centerY = 495; c.spanXn = 273; c.spanXp = 249; c.spanYn = 263; c.spanYp = 234;
        double mag = 0.5 + 0.5 * sin(t * 0.9), a = t * 1.7;
        s.joyRawX = (uint16_t)(530 + cos(a) * mag * 255);
        s.joyRawY = (uint16_t)(495 + sin(a) * mag * 245);
        if (mode == 0 && mag > 0.56) { // 斜め入力 オン 角度: 45° ずつ 8 分割 (版 2 は方向ごとの印の合計)
            int sec = ((int)lround(a / (3.14159265358979 / 4)) % 8 + 8) % 8; // 0 右 1 右上 2 上 ...
            static const uint8_t MASK8[8] = {0x02, 0x03, 0x01, 0x09, 0x08, 0x0C, 0x04, 0x06};
            s.joyDir = MASK8[sec];
        }
        if (fmod(t, 4) > 3.5) s.matrix[4] |= 0x08;
    } else {
        s.tbHaveBall = true;
        s.tbAmlEnabled = true;
        s.tbScroll = fmod(t, 9) > 6;
        i.aml = true;
        c.cpi = 5; c.scrollDiv = 4; c.scrollSnap = 0; c.tbSaved = true; c.amlEnabled = true; c.amlLayer = 3; c.amlTimeout = 650;
        m.tbX = (int)(sin(t * 0.8) * 900);
        m.tbY = (int)(cos(t * 0.5) * 700);
    }
    i.speedMax = 50;
    // デモのマクロ 0: 「Hello」と打って Enter、0.1 秒待つ
    {
        static const uint8_t MACV[] = {'H', 'e', 'l', 'l', 'o', 1, 1, 0x28, 1, 4, 101, 1, 1, 2, 0xE0, 1, 1, 0x06, 1, 3, 0xE0, 0};                 // Vial 版の形
        static const uint8_t MACQ[] = {'H', 'e', 'l', 'l', 'o', 1, 1, 0x28, 1, 4, '1', '0', '0', '|', 1, 2, 0xE0, 1, 1, 0x06, 1, 3, 0xE0, 0}; // QMK 版の形
        m.macroLen = g_demoVial ? sizeof(MACV) : sizeof(MACQ);
        memcpy(m.macroBuf, g_demoVial ? MACV : MACQ, m.macroLen);
        m.macroCount = 1;
        m.keymapGen = 1;
    }
    EnterCriticalSection(&g_lock);
    countPresses(s, m.encCwTotal - g_model.encCwTotal, m.encCcwTotal - g_model.encCcwTotal);
    for (int r = 0; r < ROWS; r++) m.latch[r] = g_model.latch[r] | s.matrix[r];
    m.dirLatch = g_model.dirLatch | (uint8_t)(dirMask(s.version, s.joyDir) << 1);
    m.pollHz = 60;
    m.seq = g_model.seq + 1;
    g_model = m;
    LeaveCriticalSection(&g_lock);
}

// 状態を 1 回読んで共有データに反映する
struct Poller {
    bool     first = true;
    uint8_t  lastCw = 0, lastCcw = 0;
    uint16_t lastTx = 0, lastTy = 0;
    DWORD    tRate = GetTickCount();
    int      nRate = 0;
    uint8_t  prev[32] = {};

    Reply poll() {
        uint8_t resp[32];
        Reply   r = viewerCmd(CMD_STATE, resp);
        if (r != Reply::Ok && r != Reply::Locked) return r;
        State s;
        parseState(resp, s);
        DWORD now = GetTickCount();
        bool  changed = memcmp(prev, resp, 32) != 0;
        memcpy(prev, resp, 32);
        EnterCriticalSection(&g_lock);
        if (r == Reply::Locked) {
            if (g_model.link != Link::Locked) changed = true;
            g_model.link = Link::Locked;
            g_model.st = s;
            first = true;
        } else {
            if (first) { lastCw = s.encCw; lastCcw = s.encCcw; lastTx = s.tbTotalX; lastTy = s.tbTotalY; first = false; }
            countPresses(s, (uint8_t)(s.encCw - lastCw), (uint8_t)(s.encCcw - lastCcw));
            g_model.encCwTotal += (uint8_t)(s.encCw - lastCw);
            g_model.encCcwTotal += (uint8_t)(s.encCcw - lastCcw);
            g_model.tbX += (int16_t)(s.tbTotalX - lastTx);
            g_model.tbY += (int16_t)(s.tbTotalY - lastTy);
            lastCw = s.encCw; lastCcw = s.encCcw; lastTx = s.tbTotalX; lastTy = s.tbTotalY;
            for (int i = 0; i < ROWS; i++) g_model.latch[i] |= s.matrix[i];
            g_model.dirLatch |= (uint8_t)(dirMask(s.version, s.joyDir) << 1);
            g_model.st = s;
            if (g_model.link != Link::Ok) changed = true;
            g_model.link = Link::Ok;
        }
        if (changed) bump();
        nRate++;
        if (now - tRate >= 1000) {
            g_model.pollHz = nRate * 1000.0 / (now - tRate);
            nRate = 0;
            tRate = now;
        }
        LeaveCriticalSection(&g_lock);
        return r;
    }
};

// 対応していないファームや新しすぎるファームのとき: 抜き差しされるか、切断か「選び直す」を選ばれるまで待つ
static void waitWhile(Link l) {
    uint8_t resp[32];
    setLink(l);
    while (!g_quit && !g_demo && !g_manualOff && !g_reqChoose) {
        waitMs(1000);
        uint8_t t[32] = {0x01};
        if (!viaCmd(t, resp)) break;
    }
    g_hid.close();
}

DWORD WINAPI worker(LPVOID) {
    uint8_t resp[32];
    while (!g_quit) {
        if (g_demo) {
            g_hid.close();
            demoStep();
            Sleep(15);
            continue;
        }
        if (g_manualOff) {
            // 手動で切断中: 通信をやめ、最後に読んだキー配置は残す。自動の再接続もしない
            g_hid.close();
            setLink(Link::Off);
            Sleep(50);
            continue;
        }
        if (g_reqChoose) { // 設定から「選び直す」: 一覧を作り直して選ぶ画面を出す
            g_reqChoose = false;
            g_hid.close();
            EnterCriticalSection(&g_lock);
            g_devWanted.clear();
            LeaveCriticalSection(&g_lock);
            g_chooseWait = false;
        }
        if (!g_hid.isOpen()) {
            std::vector<DevInfo> devs = Hid::list();
            std::wstring         want;
            EnterCriticalSection(&g_lock);
            want = g_devWanted;
            LeaveCriticalSection(&g_lock);
            const DevInfo *pick = nullptr;
            for (auto &d : devs)
                if (!want.empty() && d.id == want) pick = &d;
            if (!pick && want.empty() && devs.size() == 1) pick = &devs[0]; // 1 台なら何も聞かない
            bool ask = !pick && !devs.empty() && !g_chooseWait && (devs.size() >= 2 || !want.empty());
            if (ask && !g_chooseNeeded) { // 2 台以上、または選んだ 1 台が見つからない: 種類を調べて選ぶ画面を頼む
                for (auto &d : devs) {
                    if (!g_hid.openPath(d.path)) continue;
                    uint8_t r2[32], q2[32] = {0x01};
                    std::wstring kind;
                    if (viaCmd(q2, r2)) {
                        bool vial = vialCmd(0x00, 0, 0, r2) && r2[0] != 0xFF;
                        Info inf;
                        Reply rr = viewerCmd(CMD_INFO, r2);
                        if (rr == Reply::Ok) parseInfo(r2, inf);
                        kind = std::wstring(vial ? L"Vial" : L"QMK") + (rr == Reply::Ok ? (inf.pointing == Pointing::Trackball ? L"・トラックボール" : L"・ジョイスティック") : L"");
                        if (rr == Reply::Ok) kind += inf.mcu == 1 ? L"・RP2040" : L"・ATmega32U4";
                    }
                    g_hid.close();
                    d.label = (kind.empty() ? L"" : kind + L"・") + d.label;
                }
                EnterCriticalSection(&g_lock);
                g_devs = devs;
                LeaveCriticalSection(&g_lock);
                g_chooseNeeded = true;
            }
            if (!pick || !g_hid.openPath(pick->path)) {
                setLink(Link::Disconnected); // キー配置は最後に読んだものを残す
                waitMs(1000);
                continue;
            }
            EnterCriticalSection(&g_lock);
            g_devCurrent = pick->id;
            g_devs = devs;
            LeaveCriticalSection(&g_lock);
            g_pausedByOther = false;
            s_foreign = 0;
            setLink(Link::Connecting);
        }
        g_hid.drain();
        uint8_t q[32] = {0x01};
        if (!viaCmd(q, resp)) { g_hid.close(); waitMs(500); continue; }
        int  viaVersion = (resp[1] << 8) | resp[2];
        bool isVial = vialCmd(0x00, 0, 0, resp) && resp[0] != 0xFF;
        EnterCriticalSection(&g_lock);
        g_model.isVial = isVial;
        LeaveCriticalSection(&g_lock);

        Reply ir = viewerCmd(CMD_INFO, resp);
        if (ir == Reply::Ok) {
            if (resp[3] > VIEWER_PROTO) { waitWhile(Link::TooNew); continue; }
            EnterCriticalSection(&g_lock);
            parseInfo(resp, g_model.info);
            bump();
            LeaveCriticalSection(&g_lock);
        } else if (ir == Reply::Unsupported) {
            logError(L"入力表示に対応していないファームです");
            waitWhile(Link::Unsupported);
            continue;
        }
        bool keymapOk = (ir == Reply::Ok) && readKeymap(isVial, viaVersion, [] { return true; });
        if (ir == Reply::Ok && !keymapOk) logError(L"キー配置を読めませんでした (つなぎ直すと読み直します)");

        Poller poller;
        DWORD  tConfig = 0, tKeymap = GetTickCount();
        bool   alive = true, unlocking = (ir == Reply::Busy);
        uint8_t lastCfg[32] = {};
        while (alive && !g_quit && !g_demo && !g_manualOff && !g_reqChoose) {
            DWORD now = GetTickCount();
            if (g_pausedByOther) { // ほかのアプリの通信を見つけた: 自動で一時停止 (再開は利用者が「再接続する」)
                logError(L"ほかのアプリが GBC24 と通信を始めたので一時停止しました");
                g_manualOff = true;
                break;
            }
            if (unlocking) {
                if (!vialCmd(0x07, 0, 0, resp)) { alive = false; break; }
                EnterCriticalSection(&g_lock);
                g_model.link = Link::Unlocking;
                g_model.unlockCounter = resp[2];
                bump();
                LeaveCriticalSection(&g_lock);
                if (resp[0] == 1 || resp[1] == 0) {
                    unlocking = false;
                    poller.first = true;
                    tConfig = 0;
                    if (!keymapOk) keymapOk = readKeymap(isVial, viaVersion, [] { return true; });
                    else g_reqReload = true; // 終わったらキー配置を読み直す
                }
                // Vial は前に数を減らしてから 100ms 以内に問い合わせると、押し続けていても数を初めに戻す。
                // 速く問い合わせると進まないので、100ms より長く空ける (Vial のアプリと同じくらい)
                Sleep(150);
                continue;
            }
            if (g_reqUnlock) {
                g_reqUnlock = false;
                if (isVial && vialCmd(0x05, 0, 0, resp) && resp[0] == 0) {
                    EnterCriticalSection(&g_lock);
                    g_model.unlockKeyCount = 0;
                    for (int i = 0; i < 8; i++) {
                        if (resp[2 + i * 2] == 0xFF) break;
                        g_model.unlockKeys[i][0] = resp[2 + i * 2];
                        g_model.unlockKeys[i][1] = resp[3 + i * 2];
                        g_model.unlockKeyCount = i + 1;
                    }
                    g_model.unlockCounter = g_model.unlockMax;
                    LeaveCriticalSection(&g_lock);
                    if (!vialCmd(0x06, 0, 0, resp)) { alive = false; break; }
                    unlocking = true;
                    continue;
                }
            }
            Reply r = poller.poll();
            if (r == Reply::Busy) { unlocking = true; continue; }
            if (r != Reply::Ok && r != Reply::Locked) { alive = false; break; }
            Sleep(r == Reply::Locked ? 100 : (g_readRate == 0 ? 2 : (g_readRate == 1 ? 6 : 14))); // 高 4ms・中 8ms・低 16ms ごと
            if (now - tConfig >= 250) {
                tConfig = now;
                Reply cr = viewerCmd(CMD_CONFIG, resp);
                if (cr == Reply::Bad) { alive = false; break; }
                if (cr == Reply::Ok && (memcmp(lastCfg, resp, 32) != 0 || !g_model.cfg.valid)) {
                    memcpy(lastCfg, resp, 32);
                    EnterCriticalSection(&g_lock);
                    parseConfig(resp, g_model.cfg);
                    bump();
                    LeaveCriticalSection(&g_lock);
                }
            }
            if (g_reqReload || now - tKeymap >= 5000) {
                g_reqReload = false;
                tKeymap = now;
                bool ok = readKeymap(isVial, viaVersion, [&] {
                    Reply pr = poller.poll();
                    return pr == Reply::Ok || pr == Reply::Locked;
                });
                if (!ok) { alive = false; break; }
                keymapOk = true;
            }
        }
        g_hid.close();
        if (!g_manualOff) waitMs(300);
    }
    g_hid.close();
    return 0;
}
