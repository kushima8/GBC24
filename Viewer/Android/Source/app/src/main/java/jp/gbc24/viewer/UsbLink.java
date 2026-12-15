package jp.gbc24.viewer;

import android.app.PendingIntent;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.hardware.usb.UsbConstants;
import android.hardware.usb.UsbDevice;
import android.hardware.usb.UsbDeviceConnection;
import android.hardware.usb.UsbEndpoint;
import android.hardware.usb.UsbInterface;
import android.hardware.usb.UsbManager;
import android.os.Build;

/**
 * GBC24 の Raw HID (Usage Page 0xFF60 / Usage 0x61) と 32 バイトずつやり取りする。
 * Android の USB ホスト機能 (OTG) を使う。キーボードとしての入力 (ほかのインターフェース) はそのまま使える
 */
final class UsbLink {
    static final String ACTION_PERMISSION = "jp.gbc24.viewer.USB_PERMISSION";

    private final Context ctx;
    private final UsbManager um;
    private UsbDeviceConnection conn;
    private UsbInterface itf;
    private UsbEndpoint epIn, epOut;
    private UsbDevice dev;
    private static volatile boolean asked; // この抜き差しの間に許可を聞いた
    private static boolean receiverOn;

    UsbLink(Context ctx, Runnable onEvent) {
        this.ctx = ctx;
        this.um = (UsbManager) ctx.getSystemService(Context.USB_SERVICE);
        synchronized (UsbLink.class) {
            if (!receiverOn) {
                receiverOn = true;
                BroadcastReceiver r = new BroadcastReceiver() {
                    @Override public void onReceive(Context c, Intent i) {
                        if (UsbManager.ACTION_USB_DEVICE_DETACHED.equals(i.getAction())) asked = false;
                        Hub.get(c).kick();
                    }
                };
                IntentFilter f = new IntentFilter();
                f.addAction(ACTION_PERMISSION);
                f.addAction(UsbManager.ACTION_USB_DEVICE_ATTACHED);
                f.addAction(UsbManager.ACTION_USB_DEVICE_DETACHED);
                if (Build.VERSION.SDK_INT >= 33) ctx.registerReceiver(r, f, Context.RECEIVER_NOT_EXPORTED);
                else ctx.registerReceiver(r, f);
            }
        }
    }

    boolean isOpen() { return conn != null; }

    /** GBC24 が USB に差さっているか (許可の有無は問わない) */
    static boolean present(Context c) {
        UsbManager m = (UsbManager) c.getSystemService(Context.USB_SERVICE);
        if (m == null) return false;
        for (UsbDevice d : m.getDeviceList().values())
            if (d.getVendorId() == Proto.USB_VID && d.getProductId() == Proto.USB_PID) return true;
        return false;
    }

    /** つながっている GBC24 */
    UsbDevice find() {
        if (um == null) return null;
        for (UsbDevice d : um.getDeviceList().values())
            if (d.getVendorId() == Proto.USB_VID && d.getProductId() == Proto.USB_PID) return d;
        return null;
    }

    boolean hasPermission(UsbDevice d) { return um.hasPermission(d); }

    /** USB の許可を聞く (抜き差しごとに 1 回だけ) */
    void askPermission(UsbDevice d) {
        if (asked) return;
        asked = true;
        Intent i = new Intent(ACTION_PERMISSION).setPackage(ctx.getPackageName());
        int flags = Build.VERSION.SDK_INT >= 31 ? PendingIntent.FLAG_MUTABLE : 0;
        PendingIntent pi = PendingIntent.getBroadcast(ctx, 0, i, flags | PendingIntent.FLAG_UPDATE_CURRENT);
        um.requestPermission(d, pi);
    }

    void resetAsk() { asked = false; }

    static void clearAsked() { asked = false; }

    /** Raw HID のインターフェースを探して開く */
    boolean open(UsbDevice d) {
        close();
        UsbDeviceConnection c = um.openDevice(d);
        if (c == null) return false;
        UsbInterface fallback = null;
        UsbEndpoint fbIn = null, fbOut = null;
        for (int i = 0; i < d.getInterfaceCount(); i++) {
            UsbInterface f = d.getInterface(i);
            if (f.getInterfaceClass() != UsbConstants.USB_CLASS_HID) continue;
            UsbEndpoint in = null, out = null;
            for (int e = 0; e < f.getEndpointCount(); e++) {
                UsbEndpoint ep = f.getEndpoint(e);
                if (ep.getType() != UsbConstants.USB_ENDPOINT_XFER_INT) continue;
                if (ep.getDirection() == UsbConstants.USB_DIR_IN) in = ep;
                else out = ep;
            }
            if (in == null || out == null || in.getMaxPacketSize() < 32 || out.getMaxPacketSize() < 32) continue;
            if (!c.claimInterface(f, true)) continue;
            // レポート記述子が Usage Page 0xFF60 (06 60 FF) で始まるかを見る
            byte[] desc = new byte[256];
            int n = c.controlTransfer(0x81, 0x06, 0x2200, f.getId(), desc, desc.length, 500);
            boolean raw = false;
            for (int k = 0; k + 2 < n; k++)
                if ((desc[k] & 0xFF) == 0x06 && (desc[k + 1] & 0xFF) == 0x60 && (desc[k + 2] & 0xFF) == 0xFF) { raw = true; break; }
            if (raw) {
                conn = c; itf = f; epIn = in; epOut = out; dev = d;
                if (fallback != null && fallback != f) c.releaseInterface(fallback);
                return true;
            }
            if (n < 0 && fallback == null) { fallback = f; fbIn = in; fbOut = out; } // 記述子を読めない端末: 形だけで選ぶ
            else c.releaseInterface(f);
        }
        if (fallback != null) {
            conn = c; itf = fallback; epIn = fbIn; epOut = fbOut; dev = d;
            return true;
        }
        c.close();
        return false;
    }

    void close() {
        if (conn != null) {
            try {
                if (itf != null) conn.releaseInterface(itf);
            } catch (Exception ignored) {
            }
            conn.close();
        }
        conn = null; itf = null; epIn = null; epOut = null; dev = null;
    }

    boolean write(byte[] req) {
        if (conn == null) return false;
        byte[] b = new byte[32];
        System.arraycopy(req, 0, b, 0, Math.min(32, req.length));
        return conn.bulkTransfer(epOut, b, 32, 500) == 32;
    }

    /** 1 = 受信した / 0 = 時間切れ (またはエラー) */
    int read(byte[] resp, int timeoutMs) {
        if (conn == null) return -1;
        byte[] b = new byte[Math.max(32, epIn.getMaxPacketSize())];
        int n = conn.bulkTransfer(epIn, b, b.length, timeoutMs);
        if (n < 32) return 0;
        System.arraycopy(b, 0, resp, 0, 32);
        return 1;
    }

    void drain() {
        byte[] t = new byte[32];
        for (int i = 0; i < 8 && read(t, 3) == 1; i++) { /* 古い応答を捨てる */ }
    }

    /** 開いている機器がまだつながっているか */
    boolean stillThere() {
        if (dev == null) return false;
        for (UsbDevice d : um.getDeviceList().values())
            if (d.getDeviceName().equals(dev.getDeviceName())) return true;
        return false;
    }
}
