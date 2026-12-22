package jp.gbc24.viewer;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.graphics.Color;
import android.graphics.Typeface;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.provider.Settings;
import android.text.Editable;
import android.text.InputType;
import android.text.TextWatcher;
import android.util.TypedValue;
import android.view.Menu;
import android.view.MenuItem;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.CheckBox;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.TextView;
import android.widget.Toast;

import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

public class MainActivity extends Activity {
    private Hub hub;
    private ViewerView view;
    private final Runnable onChange = () -> runOnUiThread(this::refreshTitle);

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        hub = Hub.get(this);
        view = new ViewerView(this, false);
        view.setOnPart(this::showPart);
        view.setOnHelp(this::showConnectHelp);
        LinearLayout page = new LinearLayout(this);
        page.setOrientation(LinearLayout.VERTICAL);
        page.setBackgroundColor(ViewerView.C_BG);
        page.addView(buildHeader(), new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));
        page.addView(view, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1));
        setContentView(page);
        applyScreenOn();
        maybeFirstGuide();
    }

    @Override protected void onStart() {
        super.onStart();
        UsbLink.clearAsked(); // 前に「キャンセル」されていても、アプリを開き直したらもう一度聞く
        hub.acquire();
        hub.addListener(onChange);
        hub.kick();
        refreshTitle();
    }

    @Override protected void onStop() {
        hub.removeListener(onChange);
        hub.release();
        super.onStop();
    }

    @Override protected void onResume() {
        super.onResume();
        OverlayService.setAppFront(true); // アプリを開いている間はオーバーレイを隠す
    }

    @Override protected void onPause() {
        OverlayService.setAppFront(false); // アプリから離れたら出し直す
        super.onPause();
    }

    @Override protected void onNewIntent(Intent i) {
        super.onNewIntent(i);
        hub.kick(); // GBC24 をつないだ (USB_DEVICE_ATTACHED)
    }

    private void applyScreenOn() {
        if (hub.keepScreenOn) getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        else getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
    }

    private String shownState;

    private void refreshTitle() {
        Model.Link l;
        synchronized (hub.lock) { l = hub.model.link; }
        String key = l + "/" + hub.hideAll + "/" + hub.manualOff + "/" + hub.arrApp + "/" + hub.demo + "/" + hub.devicePresent;
        if (key.equals(shownState)) return;
        shownState = key;
        String s;
        switch (l) { // 題名は短く (スマホでは切れるので)
            case OK: s = "GBC24 Viewer"; break;
            case DEMO: s = "GBC24・デモ"; break;
            case OFF: s = "GBC24・切断中"; break;
            case LOCKED: s = "GBC24・ロック中"; break;
            case UNLOCKING: s = "GBC24・アンロック中"; break;
            case CONNECTING: s = "GBC24・読み取り中"; break;
            default: s = "GBC24・未接続"; break;
        }
        setTitle(hub.hideAll ? s + "・隠" : s);
        updateHeader(l);
        invalidateOptionsMenu();
    }

    // ============================================================ ヘッダー (レイヤーのタブの上。アイコンか 1 文字)

    private StateIcon hUnlock, hConn, hHide, hReload;
    private final TextView[] hArr = new TextView[3];
    private static final int[] ARR_OF_SEG = {2, 1, 0}; // 実・縦・横 → 設定の値 (2 実際 / 1 縦 / 0 横)

    /** 長押しで名前を出す */
    private void tip(View v, String name) {
        v.setContentDescription(name);
        if (Build.VERSION.SDK_INT >= 26) v.setTooltipText(name);
        else v.setOnLongClickListener(x -> { Toast.makeText(this, name, Toast.LENGTH_SHORT).show(); return true; });
    }

    private StateIcon hIcon(LinearLayout row, int kind, String name, View.OnClickListener l) {
        StateIcon ic = new StateIcon(this, kind);
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(dp(34), dp(34));
        p.setMargins(dp(2), 0, dp(2), 0);
        row.addView(ic, p);
        ic.setOnClickListener(l);
        tip(ic, name);
        return ic;
    }

    private View buildHeader() {
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(android.view.Gravity.CENTER_VERTICAL);
        row.setPadding(dp(8), dp(6), dp(8), dp(4));
        hUnlock = hIcon(row, StateIcon.UNLOCK, "Vial のアンロック", v -> { hub.reqUnlock = true; Toast.makeText(this, "水色の枠のキーを押し続けてください", Toast.LENGTH_SHORT).show(); });
        hConn = hIcon(row, StateIcon.PLUG, "切断する", v -> { hub.manualOff = !hub.manualOff; hub.kick(); shownState = null; refreshTitle(); });
        // 並び: 実・縦・横 を並べて、今のものを光らせる
        LinearLayout seg = new LinearLayout(this);
        seg.setOrientation(LinearLayout.HORIZONTAL);
        android.graphics.drawable.GradientDrawable sb = new android.graphics.drawable.GradientDrawable();
        sb.setColor(ViewerView.C_KEY);
        sb.setCornerRadius(dp(6));
        sb.setStroke(1, ViewerView.C_EDGE);
        seg.setBackground(sb);
        String[] segText = {"実", "縦", "横"}, segName = {"並び：実際の配置", "並び：縦", "並び：横"};
        for (int i = 0; i < segText.length; i++) {
            TextView t = new TextView(this);
            t.setText(segText[i]);
            t.setTextSize(13);
            t.setGravity(android.view.Gravity.CENTER);
            final int arr = ARR_OF_SEG[i];
            t.setOnClickListener(v -> { hub.arrApp = arr; hub.save(); });
            tip(t, segName[i]);
            seg.addView(t, new LinearLayout.LayoutParams(dp(28), dp(30)));
            hArr[i] = t;
        }
        LinearLayout.LayoutParams sp = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, dp(30));
        sp.setMargins(dp(2), 0, dp(2), 0);
        row.addView(seg, sp);
        hHide = hIcon(row, StateIcon.HIDE, "全部隠す", v -> { hub.hideAll = !hub.hideAll; hub.save(); });
        hReload = hIcon(row, StateIcon.REFRESH, "キー配置を読み直す", v -> {
            Model.Link l;
            synchronized (hub.lock) { l = hub.model.link; }
            if (l != Model.Link.OK) { Toast.makeText(this, "GBC24 とつながっていないので、読み直せません", Toast.LENGTH_SHORT).show(); return; }
            hub.reqReload = true;
            Toast.makeText(this, "キー配置を読み直します", Toast.LENGTH_SHORT).show();
        });
        hIcon(row, StateIcon.GEAR, "設定", v -> showSettings());
        hIcon(row, StateIcon.LAYERS, "オーバーレイの設定", v -> showOverlaySettings());
        android.widget.HorizontalScrollView sc = new android.widget.HorizontalScrollView(this);
        // 入りきらないときは横に動かせる。動かせることが分かるように、棒をいつも出し、端をぼかす
        sc.setHorizontalScrollBarEnabled(true);
        sc.setScrollbarFadingEnabled(false);
        sc.setHorizontalFadingEdgeEnabled(true);
        sc.setFadingEdgeLength(dp(24));
        sc.addView(row);
        return sc;
    }

    private void updateHeader(Model.Link l) {
        if (hConn == null) return;
        hUnlock.setVisibility(l == Model.Link.LOCKED ? View.VISIBLE : View.GONE);
        hConn.setVisibility(hub.demo ? View.GONE : View.VISIBLE);
        hConn.setSlash(hub.manualOff); // 切断中は赤い斜めの線 (薄くはしない。PC 版と同じ)
        tip(hConn, hub.manualOff ? "再接続する" : "切断する");
        hHide.setOn(hub.hideAll);
        hReload.setDim(l != Model.Link.OK); // つながっていないときは薄く
        int sel = 0;
        for (int i = 0; i < hArr.length; i++) if (ARR_OF_SEG[i] == hub.arrApp) sel = i;
        for (int i = 0; i < hArr.length; i++) {
            boolean on = i == sel;
            hArr[i].setTextColor(on ? ViewerView.C_ON : ViewerView.C_TEXT);
            if (on) {
                android.graphics.drawable.GradientDrawable b = new android.graphics.drawable.GradientDrawable();
                b.setColor(ViewerView.C_ACC);
                b.setCornerRadius(dp(5));
                hArr[i].setBackground(b);
            } else hArr[i].setBackground(null);
        }
    }

    // ============================================================ メニュー

    private static final int M_CONN = 1, M_UNLOCK = 2, M_OVERLAY = 3, M_ARR_AUTO = 10, M_ARR0 = 11, M_ARR1 = 12, M_ARR2 = 13,
            M_HIDEALL = 20, M_RELOAD = 21, M_SETTINGS = 30, M_OVSETTINGS = 31, M_DEMO = 40, M_DEMO_TB = 41, M_ABOUT = 50;

    @Override public boolean onCreateOptionsMenu(Menu menu) {
        menu.add(0, M_OVERLAY, 0, "オーバーレイで表示").setShowAsAction(MenuItem.SHOW_AS_ACTION_IF_ROOM);
        menu.add(0, M_DEMO, 1, "デモ表示").setCheckable(true);
        menu.add(0, M_DEMO_TB, 2, "デモ表示（トラックボール）").setCheckable(true);
        menu.add(0, M_ABOUT, 3, "このアプリについて");
        return true;
    }

    @Override public boolean onPrepareOptionsMenu(Menu menu) {
        // デモは GBC24 がつながっていないときだけ使える (つながっている間は灰色で選べない)
        boolean canDemo = hub.demo || !(hub.devicePresent || UsbLink.present(this));
        MenuItem d0 = menu.findItem(M_DEMO), d1 = menu.findItem(M_DEMO_TB);
        d0.setChecked(hub.demo && !hub.demoTrackball).setEnabled(canDemo);
        d1.setChecked(hub.demo && hub.demoTrackball).setEnabled(canDemo);
        d0.setTitle(canDemo ? "デモ表示" : "デモ表示（GBC24 を外すと使えます）");
        return true;
    }

    @Override public boolean onOptionsItemSelected(MenuItem item) {
        switch (item.getItemId()) {
            case M_OVERLAY: startOverlay(); return true;
            case M_CONN:
                hub.manualOff = !hub.manualOff;
                hub.kick();
                invalidateOptionsMenu();
                return true;
            case M_UNLOCK: hub.reqUnlock = true; return true;
            case M_ARR0: case M_ARR1: case M_ARR2: hub.arrApp = item.getItemId() - M_ARR0; hub.save(); return true;
            case M_HIDEALL: hub.hideAll = !hub.hideAll; hub.save(); return true;
            case M_RELOAD: hub.reqReload = true; return true;
            case M_SETTINGS: showSettings(); return true;
            case M_OVSETTINGS: showOverlaySettings(); return true;
            case M_DEMO: case M_DEMO_TB: {
                boolean tb = item.getItemId() == M_DEMO_TB;
                boolean on = !(hub.demo && hub.demoTrackball == tb);
                if (on && !hub.demo && (hub.devicePresent || UsbLink.present(this))) {
                    Toast.makeText(this, "GBC24 がつながっている間は、デモ表示は使えません", Toast.LENGTH_LONG).show();
                    invalidateOptionsMenu();
                    return true;
                }
                hub.demoTrackball = tb;
                hub.demo = on;
                hub.kick();
                shownState = null;
                refreshTitle();
                return true;
            }
            case M_ABOUT: showAbout(); return true;
            default: return super.onOptionsItemSelected(item);
        }
    }

    // ============================================================ オーバーレイ

    private static final int REQ_OVERLAY = 7;

    private void startOverlay() {
        if (Build.VERSION.SDK_INT >= 23 && !Settings.canDrawOverlays(this)) {
            new AlertDialog.Builder(this)
                    .setTitle("ほかのアプリの上に重ねて表示")
                    .setMessage("クリスタなどの上に GBC24 Viewer を重ねて出すには、「ほかのアプリの上に重ねて表示」の許可が要ります。\n\n次の画面で「GBC24 Viewer」をオンにして、戻ってきてください。")
                    .setPositiveButton("許可の画面を開く", (d, w) -> {
                        Intent i = new Intent(Settings.ACTION_MANAGE_OVERLAY_PERMISSION, Uri.parse("package:" + getPackageName()));
                        try { startActivityForResult(i, REQ_OVERLAY); } catch (Exception e) { startActivity(new Intent(Settings.ACTION_MANAGE_OVERLAY_PERMISSION)); }
                    })
                    .setNegativeButton("やめる", null)
                    .show();
            return;
        }
        // オーバーレイの操作 (タッチを通すの戻し方など) は通知から行うので、通知が出せないときは出さない
        if (!OverlayService.notificationsUsable(this)) {
            if (Build.VERSION.SDK_INT >= 33 && checkSelfPermission(android.Manifest.permission.POST_NOTIFICATIONS) != android.content.pm.PackageManager.PERMISSION_GRANTED
                    && !askedNotify) {
                askedNotify = true;
                requestPermissions(new String[] {android.Manifest.permission.POST_NOTIFICATIONS}, REQ_NOTIFY);
                return;
            }
            new AlertDialog.Builder(this)
                    .setTitle("通知の許可が要ります")
                    .setMessage("オーバーレイは、通知から「タッチを通す：オフ」「隠す」「終了」を操作します。通知が出せないと、タッチを通したときに戻せなくなるため、通知の許可がないとオーバーレイは出せません。\n\n次の画面で、GBC24 Viewer の通知をオンにして戻ってきてください。")
                    .setPositiveButton("通知の設定を開く", (d, w) -> openNotifySettings())
                    .setNegativeButton("やめる", null)
                    .show();
            return;
        }
        Intent i = new Intent(this, OverlayService.class).setAction(OverlayService.ACT_SHOW);
        if (Build.VERSION.SDK_INT >= 26) startForegroundService(i);
        else startService(i);
        Toast.makeText(this, "オーバーレイを出しました。クリスタを開いてください", Toast.LENGTH_SHORT).show();
        moveTaskToBack(true);
    }

    private static final int REQ_NOTIFY = 8;
    private boolean askedNotify;

    private void openNotifySettings() {
        Intent i;
        if (Build.VERSION.SDK_INT >= 26) i = new Intent(Settings.ACTION_APP_NOTIFICATION_SETTINGS).putExtra(Settings.EXTRA_APP_PACKAGE, getPackageName());
        else i = new Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, Uri.parse("package:" + getPackageName()));
        try { startActivity(i); } catch (Exception e) { startActivity(new Intent(Settings.ACTION_SETTINGS)); }
    }

    @Override public void onRequestPermissionsResult(int req, String[] perms, int[] res) {
        super.onRequestPermissionsResult(req, perms, res);
        if (req == REQ_NOTIFY) startOverlay(); // 許可されたら出す。断られたら説明を出す
    }

    @Override protected void onActivityResult(int req, int res, Intent data) {
        super.onActivityResult(req, res, data);
        if (req == REQ_OVERLAY && Build.VERSION.SDK_INT >= 23 && Settings.canDrawOverlays(this)) startOverlay();
        if (req == REQ_IMPORT && res == RESULT_OK && data != null && data.getData() != null) doImport(data.getData());
    }

    // ============================================================ 画面の部品

    private int dp(float v) { return (int) TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v, getResources().getDisplayMetrics()); }

    private LinearLayout column() {
        LinearLayout l = new LinearLayout(this);
        l.setOrientation(LinearLayout.VERTICAL);
        l.setPadding(dp(20), dp(8), dp(20), dp(8));
        return l;
    }

    private TextView text(String s, float sp, int color, boolean bold) {
        TextView t = new TextView(this);
        t.setText(s);
        t.setTextSize(sp);
        t.setTextColor(color);
        if (bold) t.setTypeface(Typeface.DEFAULT_BOLD);
        t.setPadding(0, dp(3), 0, dp(3));
        return t;
    }

    private void row(LinearLayout col, String head, String value) {
        col.addView(text(head, 12, ViewerView.C_DIM, false));
        TextView v = text(value, 16, ViewerView.C_TEXT, false);
        v.setTextIsSelectable(true);
        col.addView(v);
    }

    /** APK に入れているライセンスの文 (assets/licenses) を開く行 */
    private void licenseLink(LinearLayout col, String title, String file) {
        TextView t = text(title, 15, ViewerView.C_ACC2, false);
        t.setOnClickListener(v -> {
            String body;
            try (java.io.InputStream in = getAssets().open("licenses/" + file)) {
                java.io.ByteArrayOutputStream o = new java.io.ByteArrayOutputStream();
                byte[] buf = new byte[8192];
                for (int n; (n = in.read(buf)) > 0; ) o.write(buf, 0, n);
                body = new String(o.toByteArray(), java.nio.charset.StandardCharsets.UTF_8);
                if (body.startsWith("\uFEFF")) body = body.substring(1);
            } catch (Exception e) {
                body = "開けませんでした";
            }
            LinearLayout c = column();
            TextView tv = text(body, 12, ViewerView.C_TEXT, false);
            tv.setTextIsSelectable(true);
            c.addView(tv);
            new AlertDialog.Builder(this).setTitle(title).setView(scroll(c)).setPositiveButton("閉じる", null).show();
        });
        col.addView(t);
    }

    private ScrollView scroll(View v) {
        ScrollView s = new ScrollView(this);
        s.addView(v);
        return s;
    }

    // ============================================================ キーの詳しい情報 (PC 版の吹き出し)

    private static String join(String sep, List<String> v) {
        StringBuilder b = new StringBuilder();
        for (int i = 0; i < v.size(); i++) { if (i > 0) b.append(sep); b.append(v.get(i)); }
        return b.toString();
    }

    private String codeWords(Model m, int kc) {
        if (kc == 0x0000) return "なし（未設定）";
        if (kc == 0x0001) return "透過";
        if (kc >= 0x5700 && kc <= 0x57FF && hub.aliasOf(kc) == null) {
            Labels.TdDef t = m.tdOf(kc);
            if (t.valid) {
                Labels.Lbl lb = Labels.keyLabel(kc, t);
                StringBuilder s = new StringBuilder();
                for (String x : lb.top) s.append(x).append("+");
                s.append(Labels.lineText(lb));
                if (!lb.sub.isEmpty()) s.append("（").append(join("", lb.sub)).append("）");
                return s.toString();
            }
        }
        String a = hub.aliasOf(kc);
        String t = a != null ? a.replace('\n', ' ') : Labels.keyText(kc);
        if (a == null && kc >= 0x2000 && kc <= 0x4FFF && (kc & 0xFF) != 0)
            t += "（長押し " + (kc < 0x4000 ? Labels.modWords((kc >> 8) & 0x1F, "+") : "L" + ((kc >> 8) & 0xF)) + "）";
        return t;
    }

    private static List<String> macroWords(Model m, int idx) {
        List<String> out = new ArrayList<>();
        int i = 0, n = 0;
        while (i < m.macroLen && n < idx)
            if (m.macroBuf[i++] == 0) n++;
        if (n < idx || i >= m.macroLen) return out;
        StringBuilder text = new StringBuilder();
        while (i < m.macroLen && m.macroBuf[i] != 0 && out.size() < 40) {
            int b = m.macroBuf[i++] & 0xFF;
            if (b == 1 && i < m.macroLen) {
                int act = m.macroBuf[i++] & 0xFF;
                if (text.length() > 0) { out.add("「" + text + "」と打つ"); text.setLength(0); }
                if (act >= 1 && act <= 3 && i < m.macroLen) {
                    int kc = m.macroBuf[i++] & 0xFF;
                    out.add(Labels.keyText(kc) + (act == 1 ? " を押す" : act == 2 ? " を押したままにする" : " を離す"));
                } else if (act == 4 && !m.isVial) { // QMK 版: 待つ時間は数字と「|」(例 100|)
                    int ms = 0;
                    for (int k = 0; k < 4 && i < m.macroLen && m.macroBuf[i] >= '0' && m.macroBuf[i] <= '9'; k++) ms = ms * 10 + (m.macroBuf[i++] - '0');
                    if (i >= m.macroLen || m.macroBuf[i] != '|') break;
                    i++;
                    out.add(String.format(Locale.ROOT, "%.2f 秒待つ", ms / 1000.0));
                } else if (act == 4 && i + 1 < m.macroLen) { // Vial 版: 2 バイト
                    int ms = ((m.macroBuf[i] & 0xFF) - 1) + ((m.macroBuf[i + 1] & 0xFF) - 1) * 255;
                    i += 2;
                    out.add(String.format(Locale.ROOT, "%.2f 秒待つ", ms / 1000.0));
                } else if (act >= 5 && act <= 7 && i + 1 < m.macroLen) {
                    int kc = (m.macroBuf[i] & 0xFF) | ((m.macroBuf[i + 1] & 0xFF) << 8);
                    if (kc > 0xFF00) kc = (kc & 0xFF) << 8;
                    i += 2;
                    out.add(Labels.keyText(kc) + (act == 5 ? " を押す" : act == 6 ? " を押したままにする" : " を離す"));
                } else break;
            } else if (b >= 0x20 && b < 0x7F) text.append((char) b);
            else if (b == '\n') { if (text.length() > 0) { out.add("「" + text + "」と打つ"); text.setLength(0); } out.add("改行を打つ"); }
            else if (b == '\t') { if (text.length() > 0) { out.add("「" + text + "」と打つ"); text.setLength(0); } out.add("Tab を打つ"); }
        }
        if (text.length() > 0) out.add("「" + text + "」と打つ");
        return out;
    }

    private static int rawCode(Model m, int layer, int row, int col, int enc) {
        int l = Math.min(layer, m.layerCount - 1);
        return enc >= 0 ? m.enc[l][enc] : m.keymap[l][row][col];
    }

    private void showPart(int layer, int row, int col, int enc) {
        Model m = hub.snapshot(false);
        if (!m.keymapValid) {
            Toast.makeText(this, "まだキー配置を読んでいません", Toast.LENGTH_SHORT).show();
            return;
        }
        int lay = Math.min(layer, m.layerCount - 1);
        int from = lay;
        int code = rawCode(m, lay, row, col, enc);
        while (code == 0x0001 && from > 0) code = rawCode(m, --from, row, col, enc);
        final int kc = code;
        int bit = enc >= 0 ? 40 + enc : Hub.hidBit(row, col);
        String pos = enc >= 0 ? (enc == 1 ? "ダイヤル 右回転" : "ダイヤル 左回転") : Labels.posText(row, col);

        LinearLayout c = column();
        Labels.Lbl lb = Labels.keyLabel(kc, m.tdOf(kc));
        StringBuilder orig = new StringBuilder();
        for (String t : lb.top) orig.append(t).append("+");
        orig.append(Labels.lineText(lb));
        if (!lb.sub.isEmpty()) orig.append("（").append(join("", lb.sub)).append("）");
        if (kc == 0) orig = new StringBuilder("なし（未設定）");
        String assign = orig.toString();
        if (rawCode(m, lay, row, col, enc) == 0x0001) assign += "\n透過（レイヤー" + from + " のキーが効きます）";
        row(c, hub.layerTitle(lay) + " のキー配置", assign);
        String q = Labels.qmkName(kc);
        row(c, "キーコード", String.format(Locale.ROOT, "0x%04X", kc) + (q.isEmpty() ? "" : "・" + q));
        if (kc >= 0x2000 && kc <= 0x4FFF) {
            String tap = (kc & 0xFF) != 0 ? Labels.keyText(kc & 0xFF) : "なし";
            String hold = kc < 0x4000 ? Labels.modWords((kc >> 8) & 0x1F, "+") : "レイヤー" + ((kc >> 8) & 0xF) + "（押している間）";
            row(c, "押したとき", tap);
            row(c, "長押し", hold);
        }
        if (kc >= 0x5700 && kc <= 0x57FF) {
            int n = kc & 0xFF;
            StringBuilder s = new StringBuilder();
            for (int i = 0; i < 4; i++)
                s.append(ViewerView.TD_NAMES[i]).append("：").append(n < m.tdCount ? codeWords(m, m.td[n][i]) : "—").append(i < 3 ? "\n" : "");
            if (n < m.tdCount) s.append("\n判定の時間 ").append(m.td[n][4]).append(" ms");
            row(c, "タップダンス TD " + n, s.toString());
        }
        if (kc >= 0x7700 && kc <= 0x777F) {
            List<String> steps = macroWords(m, kc & 0xFF);
            if (steps.isEmpty()) steps.add((kc & 0xFF) < m.macroCount ? "（空のマクロです）" : "（このファームからは中身を読めません）");
            row(c, "マクロ M" + (kc & 0x7F), join("\n", steps));
        }
        StringBuilder others = new StringBuilder();
        for (int l = 0; l < Math.min(m.layerCount, 4); l++)
            others.append(hub.layerTitle(l)).append("　").append(codeWords(m, rawCode(m, l, row, col, enc))).append(l < Math.min(m.layerCount, 4) - 1 ? "\n" : "");
        row(c, "他のレイヤー", others.toString());

        // 別名称 (8 文字・2 行まで)
        boolean canAlias = kc != 0x0000 && kc != 0x0001;
        c.addView(text("別名称", 12, ViewerView.C_DIM, false));
        EditText ed = new EditText(this);
        ed.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_MULTI_LINE);
        ed.setMaxLines(2);
        ed.setHint(canAlias ? "別名称なし（8 文字・2 行まで）" : "未設定・透過には付けられません");
        ed.setEnabled(canAlias);
        String cur = hub.aliasOf(kc);
        if (cur != null) ed.setText(cur);
        c.addView(ed, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        TextView note = text("", 12, ViewerView.C_DIM, false);
        c.addView(note);
        final boolean[] busy = {false};
        TextWatcher tw = new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence s, int a, int b, int d) { }
            @Override public void onTextChanged(CharSequence s, int a, int b, int d) { }
            @Override public void afterTextChanged(Editable e) {
                if (busy[0]) return;
                String raw = e.toString();
                String[] err = new String[1];
                // 入力中は末尾の改行を残す (2 行目を打てるように)
                String fixed = Hub.cleanAlias(raw, err);
                if (raw.endsWith("\n") && !fixed.contains("\n") && !fixed.isEmpty()) fixed += "\n";
                if (!fixed.equals(raw) && err[0] != null) {
                    busy[0] = true;
                    e.replace(0, e.length(), fixed);
                    busy[0] = false;
                }
                note.setTextColor(err[0] != null ? ViewerView.C_WARN : ViewerView.C_DIM);
                note.setText((err[0] != null ? err[0] + "　" : "") + Hub.countChars(e.toString()) + " / 8");
            }
        };
        ed.addTextChangedListener(tw);
        tw.afterTextChanged(ed.getText());

        CheckBox hid = new CheckBox(this);
        hid.setText("このキーを隠す（レイヤー" + lay + "）");
        hid.setChecked(hub.isHid(lay, bit));
        c.addView(hid);

        new AlertDialog.Builder(this)
                .setTitle(pos)
                .setView(scroll(c))
                .setPositiveButton("決定", (d, w) -> {
                    if (canAlias) hub.setAlias(kc, Hub.cleanAlias(ed.getText().toString(), null));
                    if (hid.isChecked() != hub.isHid(lay, bit)) hub.setHid(lay, bit, hid.isChecked());
                })
                .setNegativeButton("やめる", null)
                .show();
    }

    // ============================================================ 設定

    private CheckBox check(LinearLayout c, String label, boolean on, java.util.function.Consumer<Boolean> set) {
        CheckBox b = new CheckBox(this);
        b.setText(label);
        b.setChecked(on);
        b.setOnCheckedChangeListener((v, x) -> { set.accept(x); hub.save(); });
        c.addView(b);
        return b;
    }

    private void choice(LinearLayout c, String head, String[] items, int sel, java.util.function.IntConsumer set) {
        c.addView(text(head, 12, ViewerView.C_DIM, false));
        android.widget.RadioGroup g = new android.widget.RadioGroup(this);
        g.setOrientation(LinearLayout.HORIZONTAL);
        for (int i = 0; i < items.length; i++) {
            android.widget.RadioButton r = new android.widget.RadioButton(this);
            r.setText(items[i]);
            r.setId(1000 + i);
            g.addView(r);
        }
        g.check(1000 + sel);
        g.setOnCheckedChangeListener((gr, id) -> { set.accept(id - 1000); hub.save(); });
        c.addView(g);
    }

    private void slider(LinearLayout c, String head, int min, int max, int step, int val, String unit, java.util.function.IntConsumer set) {
        TextView t = text(head + "：" + val + unit, 13, ViewerView.C_TEXT, false);
        c.addView(t);
        SeekBar s = new SeekBar(this);
        s.setMax((max - min) / step);
        s.setProgress((val - min) / step);
        s.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar b, int p, boolean u) {
                int v = min + p * step;
                t.setText(head + "：" + v + unit);
                set.accept(v);
            }
            @Override public void onStartTrackingTouch(SeekBar b) { }
            @Override public void onStopTrackingTouch(SeekBar b) { hub.save(); }
        });
        c.addView(s);
    }

    private AlertDialog settingsDlg; // 開いている設定の窓 (画面の向きが変わったら置き直す)

    private void showSettings() {
        LinearLayout c = column();
        c.addView(text("表示", 15, ViewerView.C_ACC, true));
        check(c, "情報欄を出す", hub.appInfo, v -> hub.appInfo = v);
        check(c, "タップダンスの行（Vial 版のとき）", hub.appTdRow, v -> hub.appTdRow = v);
        check(c, "別名称のキーに元の名前も小さく出す", hub.showOrig, v -> hub.showOrig = v);
        check(c, "隠したキーも名前を薄く出す", hub.showHiddenNormal, v -> hub.showHiddenNormal = v);
        choice(c, "記号キーの刻印", new String[] {"自動", "JIS", "US"}, hub.symbolMode, v -> hub.symbolMode = v);
        check(c, "表示している間は画面を消さない", hub.keepScreenOn, v -> { hub.keepScreenOn = v; applyScreenOn(); });
        c.addView(text("光・ダイヤル・接続", 15, ViewerView.C_ACC, true));
        slider(c, "キーの光が消えるまで", 50, 3000, 50, hub.keyFadeMs, " ms", v -> hub.keyFadeMs = v);
        slider(c, "ダイヤルの色が消えるまで", 50, 3000, 50, hub.dialFadeMs, " ms", v -> hub.dialFadeMs = v);
        choice(c, "読み取りの頻度", new String[] {"高", "中", "低"}, hub.readRate, v -> hub.readRate = v);
        c.addView(text("別名称・レイヤーの名前", 15, ViewerView.C_ACC, true));
        TextView setRow = text("別名称のセット：" + hub.currentSetName() + "（" + hub.aliasCount() + " 件）", 15, ViewerView.C_ACC2, false);
        setRow.setOnClickListener(v -> showSets());
        c.addView(setRow);
        TextView lay = text("レイヤーの名前を付ける", 15, ViewerView.C_ACC2, false);
        lay.setOnClickListener(v -> showLayerNames());
        c.addView(lay);
        TextView imp = text("PC 版の設定を読み込む…", 15, ViewerView.C_ACC2, false);
        imp.setOnClickListener(v -> pickImport());
        c.addView(imp);
        c.addView(text("PC 版の「この EXE について」→「設定を書き出す…」で作ったファイル（.gbc24viewer）か、names.json を選びます。別名称のセット・隠したキー・レイヤーの名前を、読み込んだもので置き換えます。", 12, ViewerView.C_DIM, false));
        c.addView(text("隠したキー", 15, ViewerView.C_ACC, true));
        TextView reset = text("キーごとに隠したものをすべて戻す", 15, ViewerView.C_ACC2, false);
        reset.setOnClickListener(v -> { for (int i = 0; i < 4; i++) hub.hidden[i] = 0; hub.save(); Toast.makeText(this, "戻しました", Toast.LENGTH_SHORT).show(); });
        c.addView(reset);
        dockAside(new AlertDialog.Builder(this).setTitle("設定").setView(scroll(c)).setPositiveButton("閉じる", null).show());
    }

    /** 設定の窓を画面の端に寄せて、残りの所に縮めた本体が見えるようにする (設定を変えるとすぐ見て分かるように)。横に広い画面では右、縦長の画面では下 */
    private void dockAside(AlertDialog d) {
        settingsDlg = d;
        android.view.Window w = d.getWindow();
        if (w == null) return;
        android.util.DisplayMetrics dm = getResources().getDisplayMetrics();
        View body = findViewById(android.R.id.content); // 窓の分だけ余白を空けて、本体を残りの所に収める
        body.setBackgroundColor(ViewerView.C_BG);
        if (dm.widthPixels > dm.heightPixels) {
            int ww = Math.min(Math.round(420 * dm.density), dm.widthPixels / 2);
            w.setGravity(android.view.Gravity.END | android.view.Gravity.CENTER_VERTICAL);
            w.setLayout(ww, WindowManager.LayoutParams.MATCH_PARENT);
            body.setPadding(0, 0, ww, 0);
        } else {
            int hh = Math.round(dm.heightPixels * 0.5f);
            w.setGravity(android.view.Gravity.BOTTOM);
            w.setLayout(WindowManager.LayoutParams.MATCH_PARENT, hh);
            body.setPadding(0, 0, 0, hh);
        }
        w.setDimAmount(0.15f); // 本体の色が分かるように、暗くするのは少しだけ
        d.setOnDismissListener(x -> { settingsDlg = null; body.setPadding(0, 0, 0, 0); });
    }

    @Override public void onConfigurationChanged(android.content.res.Configuration c) {
        super.onConfigurationChanged(c);
        if (settingsDlg != null && settingsDlg.isShowing()) dockAside(settingsDlg);
    }

    // ============================================================ 別名称のセット

    private void showSets() {
        String[] names = hub.setNames();
        String[] items = new String[names.length];
        for (int i = 0; i < names.length; i++) items[i] = names[i] + "（" + hub.setSize(i) + " 件）";
        new AlertDialog.Builder(this).setTitle("使う別名称のセット")
                .setSingleChoiceItems(items, hub.currentSet(), (d, w) -> { hub.useSet(w); d.dismiss(); Toast.makeText(this, "「" + names[w] + "」を使います", Toast.LENGTH_SHORT).show(); })
                .setPositiveButton("追加…", (d, w) -> askSetName("セットを追加", "", -1, n -> hub.addSet(n, false)))
                .setNeutralButton("このセットを…", (d, w) -> setActions())
                .setNegativeButton("閉じる", null).show();
    }

    private void setActions() {
        int cur = hub.currentSet();
        String name = hub.currentSetName();
        String[] acts = {"名前を変える", "複製する", "削除する"};
        new AlertDialog.Builder(this).setTitle("「" + name + "」").setItems(acts, (d, w) -> {
            if (w == 0) askSetName("名前を変える", name, cur, n -> hub.renameSet(cur, n));
            else if (w == 1) hub.addSet(copyName(name), true);
            else {
                if (hub.setNames().length <= 1) { Toast.makeText(this, "最後の 1 つは削除できません", Toast.LENGTH_SHORT).show(); return; }
                new AlertDialog.Builder(this).setMessage("「" + name + "」を削除しますか？ このセットの別名称 " + hub.aliasCount() + " 件も消えます。元に戻せません。")
                        .setPositiveButton("削除する", (d2, w2) -> hub.deleteSet(cur)).setNegativeButton("やめる", null).show();
            }
        }).show();
    }

    /** 複製の名前: 「クリスタ用2」のように空いている番号を付ける (16 文字を超えるときは末尾を削る) */
    private String copyName(String base) {
        for (int n = 2; n < 1000; n++) {
            String suf = String.valueOf(n);
            String b = base;
            while (Hub.countChars(b + suf) > 16 && b.length() > 0) b = b.substring(0, b.offsetByCodePoints(b.length(), -1));
            if (hub.setNameProblem(b + suf, -1) == null) return b + suf;
        }
        return base;
    }

    private void askSetName(String title, String now, int except, java.util.function.Consumer<String> done) {
        LinearLayout c = column();
        EditText ed = new EditText(this);
        ed.setSingleLine(true);
        ed.setText(now);
        ed.setHint("例：クリスタ用（16 文字まで）");
        c.addView(ed);
        TextView note = text("", 12, ViewerView.C_WARN, false);
        c.addView(note);
        AlertDialog dlg = new AlertDialog.Builder(this).setTitle(title).setView(c)
                .setPositiveButton("決定", null).setNegativeButton("やめる", null).create();
        dlg.setOnShowListener(x -> dlg.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(v -> {
            String n = Hub.cleanSetName(ed.getText().toString());
            String bad = hub.setNameProblem(n, except);
            if (bad != null) { note.setText(bad); return; }
            done.accept(n);
            dlg.dismiss();
        }));
        dlg.show();
    }

    private void showLayerNames() {
        LinearLayout c = column();
        c.addView(text("8 文字まで。空にすると「レイヤー0」のように出ます。", 12, ViewerView.C_DIM, false));
        EditText[] eds = new EditText[4];
        for (int i = 0; i < 4; i++) {
            c.addView(text("レイヤー " + i, 12, ViewerView.C_DIM, false));
            EditText ed = new EditText(this);
            ed.setSingleLine(true);
            ed.setText(hub.layerNames[i]);
            ed.setHint("レイヤー" + i);
            c.addView(ed);
            eds[i] = ed;
        }
        new AlertDialog.Builder(this).setTitle("レイヤーの名前").setView(scroll(c))
                .setPositiveButton("決定", (d, w) -> {
                    for (int i = 0; i < 4; i++) hub.layerNames[i] = Hub.cleanName(eds[i].getText().toString(), 8);
                    hub.save();
                })
                .setNegativeButton("やめる", null).show();
    }

    // ============================================================ PC 版の設定を読み込む

    private static final int REQ_IMPORT = 9;

    private void pickImport() {
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*");
        try { startActivityForResult(i, REQ_IMPORT); } catch (Exception e) { Toast.makeText(this, "ファイルを選ぶ画面を開けません", Toast.LENGTH_SHORT).show(); }
    }

    private void doImport(Uri uri) {
        byte[] data;
        try (java.io.InputStream in = getContentResolver().openInputStream(uri)) {
            java.io.ByteArrayOutputStream o = new java.io.ByteArrayOutputStream();
            byte[] buf = new byte[8192];
            int n;
            while ((n = in.read(buf)) > 0) { o.write(buf, 0, n); if (o.size() > 32 * 1024 * 1024) throw new java.io.IOException("too big"); }
            data = o.toByteArray();
        } catch (Exception e) {
            Toast.makeText(this, "ファイルを読めませんでした", Toast.LENGTH_LONG).show();
            return;
        }
        new AlertDialog.Builder(this).setTitle("PC 版の設定を読み込む")
                .setMessage("今の別名称のセット・隠したキー・レイヤーの名前を、読み込んだもので置き換えます。足し合わせはしません。元に戻せません。")
                .setPositiveButton("読み込む", (d, w) -> {
                    Hub.ImportResult r = hub.importPc(data);
                    if (r.error != null) {
                        new AlertDialog.Builder(this).setTitle("読み込めませんでした").setMessage(r.error + "\n今の設定は変えていません。").setPositiveButton("閉じる", null).show();
                        return;
                    }
                    StringBuilder b = new StringBuilder();
                    if (r.sets > 0) b.append("別名称のセット ").append(r.sets).append(" 個（別名称 ").append(r.aliases).append(" 件）\n");
                    if (r.hidden) b.append("隠したキー\n");
                    if (r.layers) b.append("レイヤーの名前\n");
                    new AlertDialog.Builder(this).setTitle("読み込みました").setMessage(b.toString().trim()).setPositiveButton("閉じる", null).show();
                })
                .setNegativeButton("やめる", null).show();
    }

    private void showOverlaySettings() {
        LinearLayout c = column();
        c.addView(new PreviewBox(this), new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));
        c.addView(text("見本（格子の上に重ねたときの見え方。設定を変えるとすぐ変わります。触っても動きません）", 12, ViewerView.C_DIM, false));
        choice(c, "並び", new String[] {"横", "縦", "実際"}, hub.arrOverlay, v -> hub.arrOverlay = v);
        slider(c, "不透明度", 20, 100, 5, hub.ovOpacity, "%", v -> { hub.ovOpacity = v; hub.notifyChanged(); });
        CheckBox tt = new CheckBox(this);
        tt.setText("タッチを通す（窓の下のキャンバスに描ける）");
        tt.setChecked(hub.ovTouchThrough);
        tt.setOnCheckedChangeListener((v, x) -> {
            if (!x) { hub.ovTouchThrough = false; hub.save(); return; }
            if (hub.ovTouchThrough) return;
            v.setChecked(false); // 確認して「オンにする」を押したときだけオン
            if (!OverlayService.notificationsUsable(this)) {
                new AlertDialog.Builder(this).setTitle("通知の許可が要ります")
                        .setMessage("タッチを通すをオフに戻すのは、通知からです。通知が出せないとオフに戻せなくなるため、通知の許可がないとオンにできません。")
                        .setPositiveButton("通知の設定を開く", (d, w) -> openNotifySettings()).setNegativeButton("やめる", null).show();
                return;
            }
            new AlertDialog.Builder(this)
                    .setTitle("タッチを通す をオンにしますか？")
                    .setMessage("オンの間は、オーバーレイの窓を押せません。\n戻すときは、通知の「タッチを通す：オフ」を押します。")
                    .setPositiveButton("オンにする", (d, w) -> { hub.ovTouchThrough = true; hub.save(); v.setChecked(true); })
                    .setNegativeButton("やめる", null)
                    .show();
        });
        c.addView(tt);
        c.addView(text("Android 12 以降は、タッチを通している間は不透明度が 80% 以下になります（Android の決まり）。戻すのは通知の「タッチを通す：オフ」からです。", 12, ViewerView.C_DIM, false));
        check(c, "ロック（窓を動かさない・大きさを変えない・タブでレイヤーを切り替えない）", hub.ovLock, v -> hub.ovLock = v);
        check(c, "情報欄を出す", hub.ovInfo, v -> hub.ovInfo = v);
        check(c, "タップダンスの行（Vial 版のとき）", hub.ovTdRow, v -> hub.ovTdRow = v);
        check(c, "キーとダイヤルに薄い影を付ける", hub.ovShadow, v -> hub.ovShadow = v);
        new AlertDialog.Builder(this).setTitle("オーバーレイの設定").setView(scroll(c)).setPositiveButton("閉じる", null).show();
    }

    private void showAbout() {
        Model m = hub.snapshot(false);
        LinearLayout c = column();
        String ver = "";
        try { ver = getPackageManager().getPackageInfo(getPackageName(), 0).versionName; } catch (Exception ignored) { }
        if (ver != null && ver.endsWith("-android")) ver = ver.substring(0, ver.length() - 8) + "（Android 版）"; // 説明書と同じ書き方
        row(c, "版", ver);
        String fw = "—";
        if (m.info.valid && m.link != Model.Link.DEMO) {
            fw = (m.isVial ? "Vial" : "QMK") + "・" + (m.info.pointing == Proto.PT_TRACKBALL ? "トラックボール" : "ジョイスティック") + "・" + (m.info.mcu == 1 ? "RP2040" : "ATmega32U4")
                    + String.format(Locale.ROOT, "\nビルド 20%02d-%02d-%02d %02d:%02d・取り決め 版 %d", m.info.year, m.info.month, m.info.day, m.info.hour, m.info.minute, m.info.version);
        }
        row(c, "接続中のファーム", fw);
        if (m.link == Model.Link.OK) row(c, "読み取り", String.format(Locale.ROOT, "毎秒 %.0f 回", m.pollHz));
        row(c, "ライセンス", "GBC24 Viewer（PC 版をもとにした Android 版）：CC BY-NC-SA 4.0（GBC24 のリポジトリと同じ）\nNoto Sans JP：SIL Open Font License 1.1");
        licenseLink(c, "ライセンスの全文（CC BY-NC-SA 4.0）", "LICENSE.txt");
        licenseLink(c, "フォントのライセンス（SIL Open Font License 1.1）", "OFL.txt");
        licenseLink(c, "第三者のライセンス", "THIRD-PARTY-NOTICES.txt");
        TextView man = text("説明書を開く", 15, ViewerView.C_ACC2, false);
        man.setOnClickListener(v -> startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse("https://github.com/kushima8/GBC24/blob/main/Viewer/Android/Manual/GBC24Viewer_Android版_説明書.md"))));
        c.addView(man);
        new AlertDialog.Builder(this).setTitle("このアプリについて").setView(scroll(c)).setPositiveButton("閉じる", null).show();
    }

    /** 「GBC24 が見つかりません」をタップしたとき: つなぎ方の確かめ方 */
    private void showConnectHelp() {
        LinearLayout c = column();
        c.addView(text("上から順に確かめてください。", 14, ViewerView.C_CAP, false));
        String[][] items = {
            {"1. ケーブル", "データ転送ができるケーブルですか？ 充電専用のケーブルでは動きません。"},
            {"2. 差し込み口", "端末の差し込み口に合っていますか？ 合わないときは「OTG 変換アダプタ」をあいだにはさみます。"},
            {"3. 端末の設定", "端末の設定に「OTG 接続」があれば、オンにします（ない端末はそのままで大丈夫です）。"},
            {"4. 文字が打てるか", "メモ帳などの文字を入れる所で GBC24 のキーを押してみます。文字が打てれば、つなぎ方は合っています。打てなければ、この端末は USB のキーボードをつなげない（OTG に対応していない）かもしれません。"},
        };
        for (String[] it : items) {
            c.addView(text(it[0], 15, ViewerView.C_TEXT, true));
            c.addView(text(it[1], 14, ViewerView.C_TEXT, false));
        }
        new AlertDialog.Builder(this).setTitle("つなぎ方を確かめる").setView(scroll(c)).setPositiveButton("閉じる", null).show();
    }

    private void maybeFirstGuide() {
        android.content.SharedPreferences p = getSharedPreferences("gbc24viewer", MODE_PRIVATE);
        if (p.getBoolean("guideShown", false)) return;
        LinearLayout c = column();
        c.addView(text("1. GBC24 を USB（OTG アダプタ）でつなぎます。「USB の使用を許可」と出たら OK を押します。", 15, Color.WHITE, false));
        c.addView(text("2. キーを押すと、画面の同じ場所のキーがオレンジに光ります。キーをタップすると詳しい情報と別名称の入力が出ます。", 15, Color.WHITE, false));
        c.addView(text("3. クリスタと一緒に使うときは、右上の「オーバーレイで表示」を押します。クリスタの上に小さな窓で出ます。", 15, Color.WHITE, false));
        c.addView(text("4. 窓をドラッグで動かせます。窓の上の帯で並び・大きさ・タッチを通すを切り替えられます。", 15, Color.WHITE, false));
        new AlertDialog.Builder(this).setTitle("GBC24 Viewer の使い方").setView(scroll(c))
                .setPositiveButton("閉じる", (d, w) -> p.edit().putBoolean("guideShown", true).apply()).show();
    }
}
