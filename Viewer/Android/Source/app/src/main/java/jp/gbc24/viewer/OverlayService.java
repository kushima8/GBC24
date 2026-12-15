package jp.gbc24.viewer;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.graphics.PixelFormat;
import android.graphics.drawable.GradientDrawable;
import android.hardware.usb.UsbDevice;
import android.hardware.usb.UsbManager;
import android.os.Build;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;
import android.util.DisplayMetrics;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.ScaleGestureDetector;
import android.view.View;
import android.view.WindowManager;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;
import android.widget.Toast;

/**
 * クリスタなどの上に GBC24 Viewer を重ねて出す (PC 版の配信モードに当たる)。
 * 出している間はフォアグラウンドサービスとして動き、裏でも USB の読み取りを続ける
 */
public class OverlayService extends Service {
    static final String ACT_SHOW = "show", ACT_TOGGLE_TOUCH = "touch", ACT_TOGGLE_VISIBLE = "visible", ACT_STOP = "stop", ACT_RENOTIFY = "renotify";

    /** 通知が出せるか (許可があり、アプリの通知もこのアプリの通知の種類も止められていない)。タッチを通すの戻し方は通知だけなので、出せないときは使わせない */
    static boolean notificationsUsable(Context c) {
        if (Build.VERSION.SDK_INT >= 33 && c.checkSelfPermission(android.Manifest.permission.POST_NOTIFICATIONS) != android.content.pm.PackageManager.PERMISSION_GRANTED) return false;
        NotificationManager nm = (NotificationManager) c.getSystemService(Context.NOTIFICATION_SERVICE);
        if (nm == null || !nm.areNotificationsEnabled()) return false;
        if (Build.VERSION.SDK_INT >= 26) {
            NotificationChannel ch = nm.getNotificationChannel(CH);
            if (ch != null && ch.getImportance() == NotificationManager.IMPORTANCE_NONE) return false;
        }
        return true;
    }
    private static final String CH = "overlay";
    private static final int NID = 1;

    private Hub hub;
    private WindowManager wm;
    private FrameLayout root;   // 窓の中身 (ヘッダーと本体の縦並び + その上に重ねる確認)
    private LinearLayout bar;
    private ViewerView view;
    private WindowManager.LayoutParams lp;
    private boolean shown, visible = true;
    private final Handler h = new Handler(Looper.getMainLooper());
    private LinearLayout barBox, bar2;                          // ヘッダーの箱と 2 段目
    private final java.util.List<View> barItems = new java.util.ArrayList<>();
    private int[] barItemW;                                       // ボタンごとの幅 (余白込み)
    private int barSplit = -1;                                    // 2 段目の始まり (ボタンの番号。全部 1 段なら個数)
    private final Runnable hideBar = () -> { if (barBox != null) barBox.setVisibility(View.INVISIBLE); if (view != null) view.setTopJoined(false); };
    private final Runnable onChange = () -> h.post(this::applyLayout);
    private TextView bArr;
    private StateIcon iLock, iTouch, iHide;

    @Override public IBinder onBind(Intent i) { return null; }

    // ---- アプリを開いている間だけ隠す (アプリにも同じ絵が出ているため)。オーバーレイの設定を開いている間は出す (見た目を確かめるため)
    private static OverlayService sRunning;
    private static boolean sAppFront, sPreview;

    /** アプリの画面が前に出た・後ろに下がった (MainActivity の onResume / onPause から) */
    static void setAppFront(boolean front) {
        sAppFront = front;
        if (sRunning != null) sRunning.applyVisible();
    }

    /** オーバーレイの設定を開いている・閉じた */
    static void setPreview(boolean on) {
        sPreview = on;
        if (sRunning != null) sRunning.applyVisible();
    }

    private void applyVisible() {
        if (root == null) return;
        boolean show = visible && (!sAppFront || sPreview);
        hiddenNow = !show;
        root.setVisibility(show ? View.VISIBLE : View.GONE);
        applyLayout(); // 隠している間はタッチも下へ通す (見えない窓が触った所を取らないように)
    }

    private boolean hiddenNow;

    @Override public void onCreate() {
        super.onCreate();
        sRunning = this;
        hub = Hub.get(this);
        wm = (WindowManager) getSystemService(Context.WINDOW_SERVICE);
    }

    @Override public int onStartCommand(Intent i, int flags, int startId) {
        goForeground();
        String a = i != null ? i.getAction() : ACT_SHOW;
        if (ACT_STOP.equals(a)) { stopSelf(); return START_NOT_STICKY; }
        if (!shown) show();
        if (ACT_TOGGLE_TOUCH.equals(a)) {
            if (hub.ovTouchThrough) setTouchThrough(false); // 戻すのはすぐ
            else { visible = true; applyVisible(); askTouchThrough(); } // オンにするのは確認してから
        }
        else if (ACT_TOGGLE_VISIBLE.equals(a)) { visible = !visible; applyVisible(); }
        else if (ACT_SHOW.equals(a) && !visible) { visible = true; applyVisible(); }
        updateNotification();
        return START_STICKY;
    }

    @Override public void onDestroy() {
        if (sRunning == this) sRunning = null;
        h.removeCallbacksAndMessages(null);
        if (shown) {
            hub.removeListener(onChange);
            try { wm.removeView(root); } catch (Exception ignored) { }
            hub.release();
            shown = false;
        }
        super.onDestroy();
    }

    // ============================================================ 通知 (タッチを通している間は、ここから戻す)

    private PendingIntent action(String act, int code) {
        Intent i = new Intent(this, OverlayService.class).setAction(act);
        int f = PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT;
        return Build.VERSION.SDK_INT >= 26 ? PendingIntent.getForegroundService(this, code, i, f) : PendingIntent.getService(this, code, i, f);
    }

    private Notification buildNotification() {
        Notification.Builder b = Build.VERSION.SDK_INT >= 26 ? new Notification.Builder(this, CH) : oldBuilder();
        PendingIntent open = PendingIntent.getActivity(this, 0, new Intent(this, MainActivity.class), PendingIntent.FLAG_IMMUTABLE);
        b.setSmallIcon(R.drawable.ic_notification) // 通知欄は白一色のアイコン (いつも同じ絵。タッチを通している間は窓の隅に印を出す)
                .setContentTitle("GBC24 Viewer をオーバーレイで表示中")
                .setContentText(hub.ovTouchThrough ? "タッチを通す：オン（窓は押せません）" : "窓はドラッグで動かせます")
                .setContentIntent(open)
                .setOngoing(true)
                .setDeleteIntent(action(ACT_RENOTIFY, 4)) // 消されたらすぐ出し直す
                .addAction(new Notification.Action.Builder(null, hub.ovTouchThrough ? "タッチを通す：オフ" : "タッチを通す：オン", action(ACT_TOGGLE_TOUCH, 1)).build())
                .addAction(new Notification.Action.Builder(null, visible ? "隠す" : "出す", action(ACT_TOGGLE_VISIBLE, 2)).build())
                .addAction(new Notification.Action.Builder(null, "終了", action(ACT_STOP, 3)).build());
        return b.build();
    }

    // Android 7 (API 24・25) だけで使う古い書き方。新しい Android では上の新しい方を使う
    @SuppressWarnings("deprecation")
    private Notification.Builder oldBuilder() { return new Notification.Builder(this); }

    @SuppressWarnings("deprecation")
    private static int oldOverlayType() { return WindowManager.LayoutParams.TYPE_PHONE; }

    private void goForeground() {
        if (Build.VERSION.SDK_INT >= 26) {
            NotificationManager nm = getSystemService(NotificationManager.class);
            if (nm.getNotificationChannel(CH) == null)
                nm.createNotificationChannel(new NotificationChannel(CH, "オーバーレイ表示", NotificationManager.IMPORTANCE_LOW));
        }
        Notification n = buildNotification();
        if (Build.VERSION.SDK_INT >= 34) {
            int type = hasUsbPermission() ? ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE : ServiceInfo.FOREGROUND_SERVICE_TYPE_SPECIAL_USE;
            try {
                startForeground(NID, n, type);
            } catch (Exception e) {
                startForeground(NID, n, ServiceInfo.FOREGROUND_SERVICE_TYPE_SPECIAL_USE);
            }
        } else {
            startForeground(NID, n);
        }
    }

    private boolean hasUsbPermission() {
        UsbManager um = (UsbManager) getSystemService(Context.USB_SERVICE);
        if (um == null) return false;
        for (UsbDevice d : um.getDeviceList().values())
            if (d.getVendorId() == Proto.USB_VID && d.getProductId() == Proto.USB_PID && um.hasPermission(d)) return true;
        return false;
    }

    private void updateNotification() {
        NotificationManager nm = (NotificationManager) getSystemService(Context.NOTIFICATION_SERVICE);
        nm.notify(NID, buildNotification());
    }

    // ============================================================ 窓

    private int dp(float v) { return (int) TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v, getResources().getDisplayMetrics()); }

    private TextView button(String s, View.OnClickListener l) {
        TextView t = new TextView(this);
        t.setText(s);
        t.setTextSize(12);
        t.setTextColor(ViewerView.C_TEXT);
        t.setGravity(Gravity.CENTER);
        t.setPadding(dp(7), dp(3), dp(7), dp(3));
        GradientDrawable bg = new GradientDrawable();
        bg.setColor(ViewerView.C_KEY);
        bg.setCornerRadius(dp(6));
        bg.setStroke(1, ViewerView.C_EDGE);
        t.setBackground(bg);
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.MATCH_PARENT);
        p.setMargins(dp(2), 0, dp(2), 0);
        t.setLayoutParams(p);
        t.setOnClickListener(v -> { l.onClick(v); pokeBar(); });
        return t;
    }

    private StateIcon icon(int kind, View.OnClickListener l) {
        StateIcon ic = new StateIcon(this, kind);
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(dp(28), LinearLayout.LayoutParams.MATCH_PARENT);
        p.setMargins(dp(2), 0, dp(2), 0);
        ic.setLayoutParams(p);
        ic.setOnClickListener(v -> { l.onClick(v); pokeBar(); });
        return ic;
    }

    private void show() {
        shown = true;
        hub.acquire();
        Txt.init(this);
        root = new FrameLayout(this);
        LinearLayout col = new LinearLayout(this);
        col.setOrientation(LinearLayout.VERTICAL);
        root.addView(col, new FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));

        bar = new LinearLayout(this);
        bar.setOrientation(LinearLayout.HORIZONTAL);
        GradientDrawable bbg = new GradientDrawable();
        bbg.setColor(0xF016181B);
        // 下の角は丸めない (本体の板と 1 枚につなぐ)
        bbg.setCornerRadii(new float[] {dp(8), dp(8), dp(8), dp(8), 0, 0, 0, 0});
        barBox = new LinearLayout(this);
        barBox.setOrientation(LinearLayout.VERTICAL);
        barBox.setPadding(dp(4), dp(3), dp(4), dp(3));
        barBox.setBackground(bbg);
        // 窓は本体のどこをドラッグしても動かせるので、移動のつまみは置かない
        bArr = button("横", v -> { hub.arrOverlay = (hub.arrOverlay + 2) % 3; hub.save(); }); // 横 → 実際 → 縦
        bar.addView(bArr);
        bar.addView(icon(StateIcon.MINUS, v -> resize(0.9f))); // −・＋・× は PC 版と同じ線の絵
        bar.addView(icon(StateIcon.PLUS, v -> resize(1.1f)));
        // 状態のボタン (左から タッチを通す・ロック・全部隠す)
        iTouch = icon(StateIcon.TOUCH, v -> askTouchThrough()); // 1 回押しではオンにしない (確認の窓を出す)
        iLock = icon(StateIcon.LOCK, v -> { hub.ovLock = !hub.ovLock; hub.save(); Toast.makeText(this, hub.ovLock ? "ロック：オン（窓は動かず、大きさも変わりません）" : "ロック：オフ（ドラッグで動かせます）", Toast.LENGTH_SHORT).show(); });
        iHide = icon(StateIcon.HIDE, v -> { hub.hideAll = !hub.hideAll; hub.save(); });
        bar.addView(iTouch);
        bar.addView(iLock);
        bar.addView(iHide);
        StateIcon app = icon(StateIcon.APP, v -> {
            Intent i = new Intent(this, MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            startActivity(i);
        });
        bar.addView(app);
        bar.addView(icon(StateIcon.CLOSE, v -> stopSelf()));
        // 入りきらないときは 2 段に折り返す (ボタンを隠さない)
        for (int i = 0; i < bar.getChildCount(); i++) barItems.add(bar.getChildAt(i));
        barItemW = new int[barItems.size()];
        for (int i = 0; i < barItems.size(); i++) {
            View v = barItems.get(i);
            v.measure(View.MeasureSpec.makeMeasureSpec(0, View.MeasureSpec.UNSPECIFIED), View.MeasureSpec.makeMeasureSpec(dp(28), View.MeasureSpec.EXACTLY));
            barItemW[i] = Math.max(v.getMeasuredWidth(), dp(26)) + dp(4); // 左右の余白 2dp ずつ
        }
        bar.removeAllViews();
        bar2 = new LinearLayout(this);
        bar2.setOrientation(LinearLayout.HORIZONTAL);
        barBox.addView(bar, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, dp(28)));
        LinearLayout.LayoutParams b2 = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, dp(28));
        b2.setMargins(0, dp(6), 0, 0);
        barBox.addView(bar2, b2);
        col.addView(barBox, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT)); // 本体と同じ幅 (右の凹みを作らない)
        applyBarSplit(splitFor(hub.ovW > 0 ? hub.ovW : dp(300)));

        view = new ViewerView(this, true);
        view.setOnDrag(this::drag);
        body = new FrameLayout(this);
        body.addView(view, new FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
        col.addView(body, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1));
        // 確認は窓の全体 (ヘッダーの段も含む) に重ねる。本体だけだと、横の並びで小さい窓のときに押す所が入らない
        root.addView(buildConfirm(), new FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));

        int type = Build.VERSION.SDK_INT >= 26 ? WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY : oldOverlayType();
        lp = new WindowManager.LayoutParams(100, 100, type,
                WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE | WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS,
                PixelFormat.TRANSLUCENT);
        lp.gravity = Gravity.TOP | Gravity.START;
        lp.x = hub.ovX;
        lp.y = hub.ovY;
        if (hub.ovW <= 0) {
            DisplayMetrics dm = getResources().getDisplayMetrics();
            hub.ovW = (int) (Math.min(dm.widthPixels, dm.heightPixels) * 0.75f);
        }
        applyFlags();
        sizeTo(hub.ovW);
        clampToScreen(); // 前に回した画面で覚えた位置が、今の画面の外のことがある
        wm.addView(root, lp);
        hub.addListener(onChange);
        pokeBar();
        applyLayout();
        applyVisible();
        if (hub.ovTouchThrough) { // 前回タッチを通したまま終えていたとき
            if (notificationsUsable(this)) h.postDelayed(notifyWatch, 2000);
            else { hub.ovTouchThrough = false; hub.save(); }
        }
    }

    /** 上の帯を出す (3 秒触らなければ隠す。場所は空けたまま) */
    private void pokeBar() {
        if (barBox == null) return;
        barBox.setVisibility(View.VISIBLE);
        if (view != null) view.setTopJoined(true);
        h.removeCallbacks(hideBar);
        h.postDelayed(hideBar, 3000);
    }

    /** 窓の幅 w で 1 段目に入るボタンの数 (全部入れば個数) */
    private int splitFor(int w) {
        if (barItemW == null) return Integer.MAX_VALUE;
        int room = w - dp(8), used = 0;
        for (int i = 0; i < barItemW.length; i++) {
            used += barItemW[i];
            if (used > room) return Math.max(1, i);
        }
        return barItemW.length;
    }

    private int barRows(int split) { return barItemW == null || split >= barItemW.length ? 1 : 2; }

    /** ボタンを 1 段目と 2 段目に分け直す (分け目が変わったときだけ) */
    private void applyBarSplit(int split) {
        if (barItemW == null) return;
        split = Math.min(split, barItems.size());
        if (split == barSplit) return;
        barSplit = split;
        bar.removeAllViews();
        bar2.removeAllViews();
        for (int i = 0; i < barItems.size(); i++) {
            View v = barItems.get(i);
            if (v.getParent() != null) ((ViewGroup) v.getParent()).removeView(v);
            LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(barItemW[i] - dp(4), LinearLayout.LayoutParams.MATCH_PARENT);
            p.setMargins(dp(2), 0, dp(2), 0);
            (i < split ? bar : bar2).addView(v, p);
        }
        bar2.setVisibility(split < barItems.size() ? View.VISIBLE : View.GONE);
    }

    private void sizeTo(int w) {
        DisplayMetrics dm = getResources().getDisplayMetrics();
        int maxW = dm.widthPixels;
        w = Math.max(dp(200), Math.min(w, maxW));
        int split = splitFor(w);
        int barH = barRows(split) == 1 ? dp(34) : dp(68); // 2 段のときはヘッダーの場所が 1 段分のびる
        int hh = barH + Math.round(w * view.aspect());
        if (hh > dm.heightPixels) { // 画面に入らないときは入る大きさまで小さくする
            w = Math.round((dm.heightPixels - barH) / view.aspect());
            split = splitFor(w);
            int barH2 = barRows(split) == 1 ? dp(34) : dp(68);
            if (barH2 != barH) { // 小さくして段数が変わったら、その段数でもう一度決める
                barH = barH2;
                w = Math.round((dm.heightPixels - barH) / view.aspect());
                split = splitFor(w);
                if (barRows(split) == 1 && barH == dp(68)) split = Math.max(1, barItemW.length - 1); // 2 段の高さで決めたので 2 段のままにする
            }
            hh = barH + Math.round(w * view.aspect());
        }
        lp.width = w;
        lp.height = hh;
        applyBarSplit(split);
    }

    /** 窓を画面の中に寄せる (画面を回したときや、大きくしてはみ出したとき) */
    private void clampToScreen() {
        DisplayMetrics dm = getResources().getDisplayMetrics();
        lp.x = Math.max(0, Math.min(lp.x, dm.widthPixels - lp.width));
        lp.y = Math.max(0, Math.min(lp.y, dm.heightPixels - lp.height));
    }

    @Override public void onConfigurationChanged(android.content.res.Configuration c) {
        super.onConfigurationChanged(c);
        if (!shown || lp == null) return;
        h.post(() -> { // 画面の大きさが新しくなってから
            sizeTo(hub.ovW);
            clampToScreen();
            hub.ovX = lp.x;
            hub.ovY = lp.y;
            lastW = -1; // 必ず窓を直す
            applyLayout();
        });
    }

    private void resize(float k) {
        hub.ovW = Math.round(lp.width * k);
        sizeTo(hub.ovW);
        clampToScreen();
        lastW = -1;
        hub.ovW = lp.width;
        hub.save();
    }

    private void applyFlags() {
        float a = hub.ovOpacity / 100f;
        if (hub.ovTouchThrough || hiddenNow) {
            lp.flags |= WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE;
            if (Build.VERSION.SDK_INT >= 31) a = Math.min(a, 0.8f); // Android 12 以降: 0.8 を超えるとタッチが下に届かない
        } else lp.flags &= ~WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE;
        if (hub.keepScreenOn) lp.flags |= WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON;
        else lp.flags &= ~WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON;
        lp.alpha = hiddenNow ? 0f : a; // 隠している間は透明に (Android 12 以降は、濃い窓の下へはタッチが届かないため)
    }

    private int lastW = -1, lastH = -1, lastFlags = -1;
    private float lastAlpha = -1;

    /** 設定や表示の変化に合わせて窓を直す */
    private void applyLayout() {
        if (!shown || root == null) return;
        applyFlags();
        if (!pinching) sizeTo(hub.ovW); // 2 本指で大きさを変えている途中は、保存した幅に戻さない
        String[] arr = {"横", "縦", "実"}; // ヘッダーはアイコンか 1 文字
        bArr.setText(arr[hub.arrOverlay]);
        iLock.setOn(hub.ovLock);
        iHide.setOn(hub.hideAll);
        iTouch.setOn(hub.ovTouchThrough);
        if (lp.width != lastW || lp.height != lastH || lp.flags != lastFlags || lp.alpha != lastAlpha) {
            lastW = lp.width; lastH = lp.height; lastFlags = lp.flags; lastAlpha = lp.alpha;
            try { wm.updateViewLayout(root, lp); } catch (Exception ignored) { }
        }
    }

    // ============================================================ タッチを通す: 確認の窓 (案 A)

    private FrameLayout body;
    private View confirm;
    private final Runnable confirmTimeout = this::closeConfirm;

    /** オーバーレイの窓の中に出す確認。別の画面は開かない (クリスタの画面を動かさない) */
    private View buildConfirm() {
        FrameLayout scrim = new FrameLayout(this);
        scrim.setBackgroundColor(0x99141414);
        scrim.setClickable(true);
        scrim.setOnClickListener(v -> closeConfirm()); // 外を触ったら「やめる」
        LinearLayout card = new LinearLayout(this);
        card.setOrientation(LinearLayout.VERTICAL);
        card.setPadding(dp(14), dp(12), dp(14), dp(12));
        card.setClickable(true); // カードの中を触っても閉じない
        GradientDrawable bg = new GradientDrawable();
        bg.setColor(0xFF2A2D32);
        bg.setCornerRadius(dp(10));
        bg.setStroke(dp(1), ViewerView.C_EDGE);
        card.setBackground(bg);
        confirmCard = card;
        TextView t = new TextView(this);
        confirmTitle = t;
        t.setText("タッチを通す をオンにしますか？");
        t.setTextSize(14);
        t.setTextColor(ViewerView.C_TEXT);
        t.setTypeface(android.graphics.Typeface.DEFAULT_BOLD);
        card.addView(t);
        TextView m = new TextView(this);
        confirmMsg = m;
        m.setText(CONFIRM_MSG);
        m.setTextSize(12);
        m.setTextColor(ViewerView.C_CAP);
        m.setPadding(0, dp(4), 0, dp(10));
        card.addView(m);
        LinearLayout btns = new LinearLayout(this);
        btns.setOrientation(LinearLayout.HORIZONTAL);
        btns.setGravity(Gravity.END);
        TextView no = button("やめる", v -> closeConfirm());
        TextView yes = button("オンにする", v -> { closeConfirm(); setTouchThrough(true); });
        GradientDrawable ybg = new GradientDrawable();
        ybg.setColor(ViewerView.C_ACC);
        ybg.setCornerRadius(dp(6));
        yes.setBackground(ybg);
        yes.setTextColor(ViewerView.C_ON);
        no.setPadding(dp(12), dp(6), dp(12), dp(6));
        yes.setPadding(dp(12), dp(6), dp(12), dp(6));
        btns.addView(no, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT));
        LinearLayout.LayoutParams yp = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        yp.setMargins(dp(8), 0, 0, 0);
        btns.addView(yes, yp);
        card.addView(btns);
        FrameLayout.LayoutParams cp = new FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.CENTER);
        cp.setMargins(dp(16), dp(8), dp(16), dp(8));
        scrim.addView(card, cp);
        scrim.setVisibility(View.GONE);
        scrim.addOnLayoutChangeListener((v, l, tp, r, b, ol, ot, or, ob) -> {
            if (r - l != or - ol || b - tp != ob - ot) h.post(this::fitConfirm); // 窓の大きさが変わったら入れ直す
        });
        confirm = scrim;
        return scrim;
    }

    private static final String CONFIRM_MSG = "オンの間は、この窓を押せません。\n戻すときは、通知の「タッチを通す：オフ」を押します。";
    private LinearLayout confirmCard;
    private TextView confirmTitle, confirmMsg;
    private boolean confirmTell; // 説明の文が入らなかったら、代わりに下に出す (1 回だけ)

    /**
     * 確認の中身を、窓に入る形にする (押す所はいつも出す)。
     * 0: 題・説明・ボタン / 1: 題・ボタン (説明は画面の下に出す) / 2: 小さい字の短い題・ボタン
     */
    private void fitConfirm() {
        if (confirm == null || confirm.getVisibility() != View.VISIBLE) return;
        int w = confirm.getWidth(), hgt = confirm.getHeight();
        if (w <= 0 || hgt <= 0) return;
        int level = 0;
        for (; level <= 2; level++) {
            int mar = level == 2 ? dp(4) : level == 1 ? dp(8) : dp(16), pad = level == 2 ? dp(6) : dp(12);
            confirmMsg.setVisibility(level == 0 ? View.VISIBLE : View.GONE);
            confirmTitle.setText(level == 2 ? "タッチを通しますか？" : "タッチを通す をオンにしますか？");
            confirmTitle.setTextSize(level == 2 ? 12 : 14);
            confirmTitle.setPadding(0, 0, 0, level == 0 ? 0 : level == 1 ? dp(8) : dp(4));
            confirmCard.setPadding(level == 2 ? dp(8) : dp(14), pad, level == 2 ? dp(8) : dp(14), pad);
            FrameLayout.LayoutParams cp = (FrameLayout.LayoutParams) confirmCard.getLayoutParams();
            cp.setMargins(mar, dp(4), mar, dp(4));
            confirmCard.setLayoutParams(cp);
            confirmCard.measure(View.MeasureSpec.makeMeasureSpec(Math.max(1, w - 2 * mar), View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(0, View.MeasureSpec.UNSPECIFIED));
            if (confirmCard.getMeasuredHeight() <= hgt - dp(8) || level == 2) break;
        }
        if (level > 0 && confirmTell) Toast.makeText(this, CONFIRM_MSG, Toast.LENGTH_LONG).show();
        confirmTell = false;
    }

    private void askTouchThrough() {
        if (hub.ovTouchThrough || confirm == null) return;
        if (!notificationsUsable(this)) {
            Toast.makeText(this, "タッチを通すには、通知の許可が要ります（戻すのが通知からなので）。端末の設定で GBC24 Viewer の通知をオンにしてください", Toast.LENGTH_LONG).show();
            return;
        }
        confirm.setVisibility(View.VISIBLE);
        confirmTell = true;
        h.post(this::fitConfirm);
        h.removeCallbacks(confirmTimeout);
        h.postDelayed(confirmTimeout, 10000); // 10 秒で「やめる」
        pokeBar();
    }

    private void closeConfirm() {
        h.removeCallbacks(confirmTimeout);
        if (confirm != null) confirm.setVisibility(View.GONE);
    }

    // タッチを通している間に通知が止められたら、戻せなくなる前にタッチを通すをやめる
    private final Runnable notifyWatch = new Runnable() {
        @Override public void run() {
            if (!hub.ovTouchThrough) return;
            if (!notificationsUsable(OverlayService.this)) {
                setTouchThrough(false);
                Toast.makeText(OverlayService.this, "通知が止められたので、タッチを通すをオフにしました", Toast.LENGTH_LONG).show();
                return;
            }
            h.postDelayed(this, 2000);
        }
    };

    private void setTouchThrough(boolean on) {
        if (on && !notificationsUsable(this)) on = false;
        if (hub.ovTouchThrough == on) { updateNotification(); return; }
        hub.ovTouchThrough = on;
        hub.save();
        h.removeCallbacks(notifyWatch);
        if (on) h.postDelayed(notifyWatch, 2000);
        applyLayout();
        updateNotification();
        Toast.makeText(this, on ? "タッチを通す：オン\n窓は押せなくなります。戻すのは通知の「タッチを通す：オフ」から" : "タッチを通す：オフ", Toast.LENGTH_LONG).show();
    }

    // ============================================================ ドラッグで動かす

    private float dx0, dy0;
    private int x0, y0;

    // 2 本指で拡大縮小 (窓の真ん中を動かさずに大きさを変える)
    private ScaleGestureDetector pinch;
    private boolean pinching; // この操作の途中で 2 本指になった (指を全部離すまでドラッグで動かさない)
    private float pinchW;     // 拡大縮小を始めたときの幅に掛けた倍率の元

    private void ensurePinch() {
        if (pinch != null) return;
        pinch = new ScaleGestureDetector(this, new ScaleGestureDetector.SimpleOnScaleGestureListener() {
            @Override public boolean onScaleBegin(ScaleGestureDetector d) {
                pinching = true;
                pinchW = lp.width;
                return true;
            }
            @Override public boolean onScale(ScaleGestureDetector d) {
                pinchW *= d.getScaleFactor();
                int oldW = lp.width, oldH = lp.height;
                sizeTo(Math.round(pinchW));
                if (lp.width == oldW && lp.height == oldH) return true;
                lp.x -= (lp.width - oldW) / 2;
                lp.y -= (lp.height - oldH) / 2;
                lastW = lp.width; lastH = lp.height;
                try { wm.updateViewLayout(root, lp); } catch (Exception ignored) { }
                return true;
            }
        });
    }

    private long lockHintAt; // ロック中に動かそうとしたときの知らせ (出しすぎない)

    private void drag(MotionEvent e) {
        ensurePinch();
        if (hub.ovLock) { // ロック中: 窓の移動と拡大縮小をしない (ペンや手のひらが当たっても動かないように)
            int a = e.getActionMasked();
            if (a == MotionEvent.ACTION_DOWN) { pokeBar(); dx0 = e.getRawX(); dy0 = e.getRawY(); }
            boolean tried = a == MotionEvent.ACTION_POINTER_DOWN
                    || (a == MotionEvent.ACTION_MOVE && (Math.abs(e.getRawX() - dx0) > dp(24) || Math.abs(e.getRawY() - dy0) > dp(24)));
            long t = android.os.SystemClock.uptimeMillis();
            if (tried && t - lockHintAt > 4000) {
                lockHintAt = t;
                Toast.makeText(this, "ロック中は動かせません（上の鍵のアイコンで外せます）", Toast.LENGTH_SHORT).show();
            }
            return;
        }
        pinch.onTouchEvent(e);
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                pokeBar();
                pinching = false;
                dx0 = e.getRawX(); dy0 = e.getRawY(); x0 = lp.x; y0 = lp.y;
                break;
            case MotionEvent.ACTION_POINTER_DOWN:
                pinching = true;
                break;
            case MotionEvent.ACTION_MOVE:
                if (pinching || e.getPointerCount() > 1) break;
                lp.x = x0 + Math.round(e.getRawX() - dx0);
                lp.y = y0 + Math.round(e.getRawY() - dy0);
                try { wm.updateViewLayout(root, lp); } catch (Exception ignored) { }
                break;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_CANCEL:
                clampToScreen();
                try { wm.updateViewLayout(root, lp); } catch (Exception ignored) { }
                hub.ovX = lp.x;
                hub.ovY = lp.y;
                if (pinching) hub.ovW = lp.width;
                pinching = false;
                hub.save();
                break;
            default:
                break;
        }
    }
}
