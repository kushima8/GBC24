package jp.gbc24.viewer;

import android.content.Context;
import android.content.SharedPreferences;

import org.json.JSONObject;

import java.util.HashMap;
import java.util.Iterator;
import java.util.Locale;
import java.util.Map;
import java.util.concurrent.CopyOnWriteArrayList;

/** アプリ全体で 1 つ: 通信スレッド・共有データ・設定・別名称 */
public final class Hub {
    private static Hub sHub;

    public static synchronized Hub get(Context c) {
        if (sHub == null) sHub = new Hub(c.getApplicationContext());
        return sHub;
    }

    public final Context app;
    public final Object lock = new Object();
    public final Model model = new Model();
    public final int[] press = new int[42];

    // 通信スレッドへの頼みごと
    public volatile boolean reqUnlock, reqReload, demo, demoTrackball, manualOff;
    public volatile int readRate = 0; // 0 高 / 1 中 / 2 低
    /** GBC24 が USB に差さっているか (通信スレッドが見て更新する)。差さっている間はデモを使えない */
    public volatile boolean devicePresent;

    private final CopyOnWriteArrayList<Runnable> listeners = new CopyOnWriteArrayList<>();
    private Worker worker;
    private final android.os.Handler main = new android.os.Handler(android.os.Looper.getMainLooper());
    private int users; // 画面 (アプリの窓・オーバーレイ) の数。0 になったら通信を止める

    // ---- 設定 (両方の画面で共通)
    private final SharedPreferences sp;
    public int arrApp;            // 0 横 / 1 縦 / 2 実際の配置
    public int arrOverlay;        // オーバーレイの並び
    public boolean hideAll;       // 全部隠す
    public boolean showOrig;      // 元の割り当ても小さく出す
    public boolean showHiddenNormal; // アプリの画面では隠したキーも薄く出す
    public int symbolMode;        // 0 自動 / 1 JIS / 2 US
    public boolean keepScreenOn;
    public int keyFadeMs, dialFadeMs;
    public boolean appInfo, appTdRow;
    // オーバーレイ (配信モードに当たる)
    public int ovOpacity;         // 20〜100 (%)
    public boolean ovTouchThrough, ovLock, ovInfo, ovTdRow, ovShadow;
    public int ovX, ovY, ovW;     // 位置と幅 (px)。幅 0 = 初めの大きさ
    public long[] hidden = new long[4]; // キーごとに隠す (レイヤーごと。段*8+列、40 左回転、41 右回転)
    // 別名称のセット (PC 版の names.json と同じ形で持つ。例: クリスタ用・ゲーム用)
    public static final class AliasSet {
        public String name;
        public final Map<Integer, String> a = new HashMap<>();
        AliasSet(String n) { name = n; }
    }
    private final java.util.List<AliasSet> sets = new java.util.ArrayList<>();
    private int curSet;
    public String[] layerNames = {"", "", "", ""}; // レイヤーの名前 (空 = 「レイヤー0」のように出す)

    private Hub(Context app) {
        this.app = app;
        sp = app.getSharedPreferences("gbc24viewer", Context.MODE_PRIVATE);
        load();
    }

    private void load() {
        arrApp = sp.getInt("arrApp", 1);
        if (arrApp < 0 || arrApp > 2) arrApp = 1; // 前の版の「自動」は「縦」にする
        arrOverlay = sp.getInt("arrOverlay", 0);
        hideAll = sp.getBoolean("hideAll", false);
        showOrig = sp.getBoolean("showOrig", true);
        showHiddenNormal = sp.getBoolean("showHiddenNormal", true);
        symbolMode = sp.getInt("symbolMode", 0);
        keepScreenOn = sp.getBoolean("keepScreenOn", true);
        keyFadeMs = sp.getInt("keyFadeMs", 100);
        dialFadeMs = sp.getInt("dialFadeMs", 100);
        readRate = sp.getInt("readRate", 0);
        appInfo = sp.getBoolean("appInfo", true);
        appTdRow = sp.getBoolean("appTdRow", true);
        ovOpacity = sp.getInt("ovOpacity", 85);
        ovTouchThrough = sp.getBoolean("ovTouchThrough", false);
        ovLock = sp.getBoolean("ovLock", false); // 初めはオフ (初めて出した窓をすぐ動かせるように)
        ovInfo = sp.getBoolean("ovInfo", false);
        ovTdRow = sp.getBoolean("ovTdRow", true);
        ovShadow = sp.getBoolean("ovShadow", true);
        ovX = sp.getInt("ovX", 40);
        ovY = sp.getInt("ovY", 120);
        ovW = sp.getInt("ovW", 0);
        for (int i = 0; i < 4; i++) hidden[i] = sp.getLong("hidden" + i, 0);
        synchronized (sets) {
            sets.clear();
            curSet = 0;
            String nj = sp.getString("names", null);
            if (nj != null) parseNames(nj);
            else { // 前の版 (セットなし) の別名称を「別名称なし」のセットに移す
                AliasSet as = new AliasSet(DEFAULT_SET);
                try {
                    JSONObject o = new JSONObject(sp.getString("aliases", "{}"));
                    for (Iterator<String> it = o.keys(); it.hasNext(); ) {
                        String k = it.next();
                        String v = cleanAlias(o.getString(k), null);
                        if (!v.isEmpty()) as.a.put(Integer.parseInt(k), v);
                    }
                } catch (Exception ignored) { }
                sets.add(as);
            }
            if (sets.isEmpty()) sets.add(new AliasSet(DEFAULT_SET));
        }
        for (int i = 0; i < 4; i++) layerNames[i] = cleanName(sp.getString("layerName" + i, ""), 8);
        applySymbols();
    }

    public void save() {
        SharedPreferences.Editor e = sp.edit();
        e.putInt("arrApp", arrApp).putInt("arrOverlay", arrOverlay).putBoolean("hideAll", hideAll)
                .putBoolean("showOrig", showOrig).putBoolean("showHiddenNormal", showHiddenNormal)
                .putInt("symbolMode", symbolMode).putBoolean("keepScreenOn", keepScreenOn)
                .putInt("keyFadeMs", keyFadeMs).putInt("readRate", readRate).putInt("dialFadeMs", dialFadeMs)
                .putBoolean("appInfo", appInfo).putBoolean("appTdRow", appTdRow)
                .putInt("ovOpacity", ovOpacity).putBoolean("ovTouchThrough", ovTouchThrough)
                .putBoolean("ovLock", ovLock).putBoolean("ovInfo", ovInfo).putBoolean("ovTdRow", ovTdRow)
                .putBoolean("ovShadow", ovShadow)
                .putInt("ovX", ovX).putInt("ovY", ovY).putInt("ovW", ovW);
        for (int i = 0; i < 4; i++) e.putLong("hidden" + i, hidden[i]);
        e.putString("names", namesJson());
        for (int i = 0; i < 4; i++) e.putString("layerName" + i, layerNames[i]);
        e.apply();
        applySymbols();
        notifyChanged();
    }

    public void applySymbols() {
        if (symbolMode == 1) Labels.jis = true;
        else if (symbolMode == 2) Labels.jis = false;
        else Labels.jis = "ja".equals(Locale.getDefault().getLanguage()); // 自動: 端末の言語が日本語なら JIS
    }

    // ---- 別名称 (割り当てごと。仕様書「別名称」)
    public static final String DEFAULT_SET = "別名称なし";

    private AliasSet cur() { return sets.get(Math.max(0, Math.min(curSet, sets.size() - 1))); }

    public String aliasOf(int kc) { synchronized (sets) { return cur().a.get(kc); } }

    public void setAlias(int kc, String name) {
        synchronized (sets) {
            if (name == null || name.isEmpty()) cur().a.remove(kc);
            else cur().a.put(kc, name);
        }
        save();
    }

    public int aliasCount() { synchronized (sets) { return cur().a.size(); } }

    public void clearAliases() { synchronized (sets) { cur().a.clear(); } save(); }

    public String[] setNames() {
        synchronized (sets) {
            String[] r = new String[sets.size()];
            for (int i = 0; i < r.length; i++) r[i] = sets.get(i).name;
            return r;
        }
    }

    public int currentSet() { synchronized (sets) { return curSet; } }

    public String currentSetName() { synchronized (sets) { return cur().name; } }

    public int setSize(int i) { synchronized (sets) { return sets.get(i).a.size(); } }

    public void useSet(int i) {
        synchronized (sets) { if (i >= 0 && i < sets.size()) curSet = i; }
        save();
    }

    /** セットの名前の問題 (なければ null)。16 文字まで・空はだめ・同じ名前 (大文字小文字は同じとみなす) はだめ */
    public String setNameProblem(String name, int except) {
        if (name.isEmpty()) return "名前を入れてください";
        if (countChars(name) > 16) return "16 文字までです";
        synchronized (sets) {
            for (int i = 0; i < sets.size(); i++)
                if (i != except && sets.get(i).name.equalsIgnoreCase(name)) return "同じ名前のセットがあります";
        }
        return null;
    }

    /** セットの名前に使えない文字を除く (ファイル名に使えない記号も除く。末尾の「.」は消す) */
    public static String cleanSetName(String s) {
        StringBuilder b = new StringBuilder();
        for (int i = 0; i < s.length(); ) {
            int cp = s.codePointAt(i);
            i += Character.charCount(cp);
            if (badChar(cp) != null || "\\/:*?\"<>|\n\r\t".indexOf(cp) >= 0) continue;
            b.appendCodePoint(cp);
        }
        String r = b.toString().trim();
        while (r.endsWith(".")) r = r.substring(0, r.length() - 1);
        return r;
    }

    public void addSet(String name, boolean copyCurrent) {
        synchronized (sets) {
            AliasSet n = new AliasSet(name);
            if (copyCurrent) n.a.putAll(cur().a);
            sets.add(n);
            curSet = sets.size() - 1;
        }
        save();
    }

    public void renameSet(int i, String name) {
        synchronized (sets) { if (i >= 0 && i < sets.size()) sets.get(i).name = name; }
        save();
    }

    /** セットを消す (最後の 1 つは消せない)。使っているセットを消したら、いちばん上のセットにする */
    public boolean deleteSet(int i) {
        synchronized (sets) {
            if (sets.size() <= 1 || i < 0 || i >= sets.size()) return false;
            sets.remove(i);
            if (curSet == i) curSet = 0;
            else if (curSet > i) curSet--;
        }
        save();
        return true;
    }

    /** レイヤーのタブに出す名前 (「1：ブラシ」。名前がなければ「1：レイヤー1」) */
    public String layerTitle(int l) {
        String n = l >= 0 && l < 4 ? layerNames[l] : "";
        return l + "：" + (n.isEmpty() ? "レイヤー" + l : n);
    }

    /** 名前を直す: 使えない文字を除き、max 文字まで。改行は使わない */
    public static String cleanName(String s, int max) {
        String r = cleanAlias(s == null ? "" : s.replace('\n', ' '), null);
        StringBuilder b = new StringBuilder();
        int n = 0;
        for (int i = 0; i < r.length() && n < max; ) {
            int cp = r.codePointAt(i);
            i += Character.charCount(cp);
            if (cp == '\n') continue;
            b.appendCodePoint(cp);
            n++;
        }
        return b.toString().trim();
    }

    // ---- names.json (PC 版と同じ形)
    private String namesJson() {
        try {
            JSONObject root = new JSONObject();
            root.put("app", "GBC24 Viewer");
            root.put("version", "1.0.0"); // ファイルの形式の版 (PC 版・ブラウザ版と同じ)
            org.json.JSONArray arr = new org.json.JSONArray();
            synchronized (sets) {
                root.put("current", cur().name);
                for (AliasSet as : sets) {
                    JSONObject so = new JSONObject();
                    so.put("name", as.name);
                    JSONObject al = new JSONObject();
                    for (Map.Entry<Integer, String> a : as.a.entrySet())
                        al.put(String.format(Locale.ROOT, "0x%04X", a.getKey()), a.getValue());
                    so.put("aliases", al);
                    arr.put(so);
                }
            }
            root.put("sets", arr);
            return root.toString();
        } catch (Exception e) {
            return "{}";
        }
    }

    /** names.json を読む (sets の中身を置き換える。呼ぶ側で sets をロックしておく)。読めたセットの数 */
    private int parseNames(String text) {
        try {
            JSONObject root = new JSONObject(text);
            org.json.JSONArray arr = root.getJSONArray("sets");
            java.util.List<AliasSet> got = new java.util.ArrayList<>();
            for (int i = 0; i < arr.length(); i++) {
                JSONObject so = arr.getJSONObject(i);
                String name = cleanSetName(so.optString("name", ""));
                if (name.isEmpty()) continue;
                AliasSet as = new AliasSet(name);
                JSONObject al = so.optJSONObject("aliases");
                if (al != null)
                    for (Iterator<String> it = al.keys(); it.hasNext(); ) {
                        String k = it.next();
                        try {
                            int code = Integer.parseInt(k.startsWith("0x") || k.startsWith("0X") ? k.substring(2) : k, 16) & 0xFFFF;
                            String v = cleanAlias(al.getString(k), null);
                            if (!v.isEmpty()) as.a.put(code, v);
                        } catch (Exception ignored) { }
                    }
                got.add(as);
            }
            if (got.isEmpty()) return 0;
            sets.clear();
            sets.addAll(got);
            curSet = 0;
            String c = root.optString("current", "");
            for (int i = 0; i < sets.size(); i++) if (sets.get(i).name.equals(c)) curSet = i;
            return got.size();
        } catch (Exception e) {
            return 0;
        }
    }

    /** 読み込みの結果 */
    public static final class ImportResult { public int sets, aliases; public boolean hidden, layers; public String error; }

    /**
     * PC 版の「設定を書き出す…」のファイル (.gbc24viewer = zip) か names.json を読み込む。
     * 今の別名称のセット・隠したキー・レイヤーの名前を、読み込んだもので置き換える (足し合わせない。PC 版と同じ)
     */
    public ImportResult importPc(byte[] data) {
        ImportResult r = new ImportResult();
        String names = null, ini = null;
        if (data.length >= 2 && data[0] == 'P' && data[1] == 'K') {
            try (java.util.zip.ZipInputStream z = new java.util.zip.ZipInputStream(new java.io.ByteArrayInputStream(data))) {
                java.util.zip.ZipEntry en;
                while ((en = z.getNextEntry()) != null) {
                    java.io.ByteArrayOutputStream o = new java.io.ByteArrayOutputStream();
                    byte[] buf = new byte[8192];
                    int n;
                    while ((n = z.read(buf)) > 0) o.write(buf, 0, n);
                    if (en.getName().equals("names.json")) names = text(o.toByteArray());
                    else if (en.getName().equals("GBC24Viewer.ini")) ini = text(o.toByteArray());
                }
            } catch (Exception e) {
                r.error = "ファイルが壊れています";
                return r;
            }
        } else {
            names = text(data); // names.json だけを選んだとき
        }
        if (names == null && ini == null) { r.error = "GBC24 Viewer の設定のファイルではありません"; return r; }
        // まず全部読んでから、まとめて置き換える (途中で失敗しても今の設定を壊さない)
        java.util.List<AliasSet> keep;
        int keepCur;
        synchronized (sets) {
            keep = new java.util.ArrayList<>(sets);
            keepCur = curSet;
            if (names != null) {
                r.sets = parseNames(names);
                if (r.sets == 0) { sets.clear(); sets.addAll(keep); curSet = keepCur; }
                else for (AliasSet as : sets) r.aliases += as.a.size();
            }
        }
        if (names != null && r.sets == 0 && ini == null) { r.error = "別名称のセットが入っていません"; return r; }
        if (ini != null) {
            Map<String, Map<String, String>> m = parseIni(ini);
            Map<String, String> hid = m.get("hidden");
            if (hid != null) {
                for (int i = 0; i < 4; i++) {
                    String v = hid.get("layer" + i);
                    long bits = 0;
                    try { if (v != null) bits = Long.parseLong(v.trim(), 16) & ((1L << 42) - 1); } catch (Exception ignored) { }
                    hidden[i] = bits;
                }
                r.hidden = true;
            }
            Map<String, String> lay = m.get("layers");
            if (lay != null) {
                // PC 版は [Layers] の Name0〜3 に持つ (Layer0〜3 は前の版の読み違い。念のため読む)
                for (int i = 0; i < 4; i++) {
                    String v = lay.get("name" + i);
                    if (v == null) v = lay.getOrDefault("layer" + i, "");
                    layerNames[i] = cleanName(v, 8);
                }
                r.layers = true;
            }
        }
        save();
        return r;
    }

    /** ini は UTF-16 (BOM 付き) のことが多い。UTF-8 も読む */
    private static String text(byte[] b) {
        java.nio.charset.Charset cs = java.nio.charset.StandardCharsets.UTF_8;
        int off = 0;
        if (b.length >= 2 && (b[0] & 0xFF) == 0xFF && (b[1] & 0xFF) == 0xFE) { cs = java.nio.charset.StandardCharsets.UTF_16LE; off = 2; }
        else if (b.length >= 2 && (b[0] & 0xFF) == 0xFE && (b[1] & 0xFF) == 0xFF) { cs = java.nio.charset.StandardCharsets.UTF_16BE; off = 2; }
        else if (b.length >= 3 && (b[0] & 0xFF) == 0xEF && (b[1] & 0xFF) == 0xBB && (b[2] & 0xFF) == 0xBF) off = 3;
        return new String(b, off, b.length - off, cs);
    }

    /** ini を [節] → (キー → 値) に。節とキーは小文字にそろえる */
    private static Map<String, Map<String, String>> parseIni(String t) {
        Map<String, Map<String, String>> m = new HashMap<>();
        Map<String, String> cur = null;
        for (String line : t.split("\r?\n")) {
            String l = line.trim();
            if (l.startsWith("[") && l.endsWith("]")) {
                cur = new HashMap<>();
                m.put(l.substring(1, l.length() - 1).trim().toLowerCase(Locale.ROOT), cur);
            } else if (cur != null) {
                int eq = l.indexOf('=');
                if (eq > 0) cur.put(l.substring(0, eq).trim().toLowerCase(Locale.ROOT), l.substring(eq + 1));
            }
        }
        return m;
    }

    public static boolean isEmojiCp(int cp) {
        return (cp >= 0x1F000 && cp <= 0x1FAFF) || cp == 0xFE0F || cp == 0x200D || cp == 0x20E3 || (cp >= 0x1F1E6 && cp <= 0x1F1FF)
                || (cp >= 0x2600 && cp <= 0x26FF && Character.getType(cp) == Character.OTHER_SYMBOL && cp != 0x2605 && cp != 0x2606);
    }

    /** 使えない理由 (使えるときは null) */
    public static String badChar(int cp) {
        if (isEmojiCp(cp)) return "絵文字は使えません";
        int t = Character.getType(cp);
        if (t == Character.CONTROL) return "使えない文字です（制御文字）";
        if (t == Character.FORMAT) return "使えない文字です（見えない文字）";
        if (t == Character.PRIVATE_USE) return "使えない文字です（外字）";
        if (t == Character.NON_SPACING_MARK || t == Character.ENCLOSING_MARK) return "使えない文字です（重ねる印）";
        if (t == Character.SURROGATE || t == Character.UNASSIGNED) return "使えない文字です（壊れた文字）";
        return null;
    }

    /** 別名称を直す: 使えない文字を除き、8 文字・2 行まで。err に最後の理由を入れる */
    public static String cleanAlias(String s, String[] err) {
        StringBuilder out = new StringBuilder();
        int count = 0, lines = 1;
        String why = null;
        for (int i = 0; i < s.length(); ) {
            int cp = s.codePointAt(i);
            i += Character.charCount(cp);
            if (cp == '\r') continue;
            if (cp == '\n') {
                if (lines >= 2) { why = "2 行までです"; continue; }
                lines++;
                out.append('\n');
                continue;
            }
            String b = badChar(cp);
            if (b != null) { why = b; continue; }
            if (count >= 8) { why = "8 文字までです"; continue; }
            out.appendCodePoint(cp);
            count++;
        }
        String r = out.toString();
        // 先頭と末尾の空白・行の前後の空白を消す
        String[] parts = r.split("\n", -1);
        StringBuilder t = new StringBuilder();
        for (String p : parts) {
            String q = p.trim();
            if (q.isEmpty()) continue;
            if (t.length() > 0) t.append('\n');
            t.append(q);
        }
        if (err != null) err[0] = why;
        return t.toString();
    }

    public static int countChars(String s) {
        int n = 0;
        for (int i = 0; i < s.length(); ) {
            int cp = s.codePointAt(i);
            i += Character.charCount(cp);
            if (cp != '\n' && cp != '\r') n++;
        }
        return n;
    }

    // ---- 隠すキー
    public static int hidBit(int r, int c) { return r * 8 + c; }

    public boolean isHid(int layer, int bit) { return layer >= 0 && layer < 4 && ((hidden[layer] >> bit) & 1) != 0; }

    public void setHid(int layer, int bit, boolean on) {
        if (layer < 0 || layer >= 4) return;
        if (on) hidden[layer] |= 1L << bit;
        else hidden[layer] &= ~(1L << bit);
        save();
    }

    // ---- 画面との行き来
    public void addListener(Runnable r) { listeners.add(r); }

    public void removeListener(Runnable r) { listeners.remove(r); }

    public void notifyChanged() {
        for (Runnable r : listeners) r.run();
    }

    /** どの画面からでも短い知らせを出す (通信スレッドからも呼べる) */
    public void toast(String s) {
        main.post(() -> android.widget.Toast.makeText(app, s, android.widget.Toast.LENGTH_LONG).show());
    }

    /** 画面が 1 つ増えた (通信を始める) */
    public synchronized void acquire() {
        users++;
        if (worker == null) {
            worker = new Worker(this);
            worker.start();
        }
    }

    /** 画面が 1 つ減った (0 になったら通信を止める) */
    public synchronized void release() {
        users = Math.max(0, users - 1);
        if (users == 0) main.postDelayed(this::stopIfUnused, 3000);
    }

    private synchronized void stopIfUnused() {
        if (users == 0 && worker != null) {
            worker.quit();
            worker = null;
        }
    }

    /** USB の抜き差しや許可を受けたとき: すぐ探し直す */
    public void kick() {
        Worker w;
        synchronized (this) { w = worker; }
        if (w != null) w.kick();
    }

    public Model snapshot(boolean clearLatch) {
        synchronized (lock) {
            Model m = model.copy();
            if (clearLatch) {
                java.util.Arrays.fill(model.latch, 0);
                model.dirLatch = 0;
            }
            return m;
        }
    }
}
