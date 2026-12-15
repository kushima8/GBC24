package jp.gbc24.viewer;

import android.app.Application;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.view.View;

import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.RuntimeEnvironment;
import org.robolectric.annotation.Config;
import org.robolectric.annotation.GraphicsMode;

import java.io.File;
import java.io.FileOutputStream;

/** 画面を PNG に描いて、見た目を確かめる (デモ表示のデータを使う) */
@RunWith(RobolectricTestRunner.class)
@Config(sdk = 34)
@GraphicsMode(GraphicsMode.Mode.NATIVE)
public class RenderTest {
    private static void save(View v, int w, int h, String name, boolean checker) throws Exception {
        v.measure(View.MeasureSpec.makeMeasureSpec(w, View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(h, View.MeasureSpec.EXACTLY));
        v.layout(0, 0, w, h);
        Bitmap b = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888);
        Canvas c = new Canvas(b);
        if (checker) { // オーバーレイは透明なので、絵の上に重ねたように見せる
            Paint p = new Paint();
            for (int y = 0; y < h; y += 24)
                for (int x = 0; x < w; x += 24) {
                    p.setColor(((x + y) / 24) % 2 == 0 ? 0xFFF4EFE6 : 0xFFE3DACB);
                    c.drawRect(x, y, x + 24, y + 24, p);
                }
        }
        v.draw(c);
        new File("/tmp/render").mkdirs();
        try (FileOutputStream o = new FileOutputStream("/tmp/render/" + name + ".png")) { b.compress(Bitmap.CompressFormat.PNG, 100, o); }
    }

    private static void runDemo(Hub hub, boolean tb, long ms) throws Exception {
        hub.demoTrackball = tb;
        hub.demo = true;
        hub.acquire();
        Thread.sleep(ms);
    }

    @Test public void render() throws Exception {
        Application app = RuntimeEnvironment.getApplication();
        Hub hub = Hub.get(app);
        hub.setAlias(0x011D, "戻る");
        hub.setAlias(0x0819, "ブラシ\n切替");
        runDemo(hub, false, 2600);
        for (int arr = 0; arr < 3; arr++) {
            hub.arrApp = arr;
            ViewerView v = new ViewerView(app, false);
            int w = arr == 0 ? 1600 : 1000;
            int h = Math.round(w * v.aspect()) + 40;
            save(v, w, h, "app_arr" + arr, false);
        }
        hub.arrOverlay = 0;
        hub.ovInfo = false;
        ViewerView ov = new ViewerView(app, true);
        save(ov, 1200, Math.round(1200 * ov.aspect()), "overlay_h", true);
        hub.arrOverlay = 2;
        ViewerView ov2 = new ViewerView(app, true);
        save(ov2, 900, Math.round(900 * ov2.aspect()), "overlay_real", true);
        hub.hideAll = true;
        hub.arrApp = 0;
        ViewerView hv = new ViewerView(app, false);
        save(hv, 1600, Math.round(1600 * hv.aspect()) + 40, "app_hideall", false);
        hub.hideAll = false;
        hub.demo = false;
        Thread.sleep(100);
        hub.demoTrackball = true;
        hub.demo = true;
        Thread.sleep(1500);
        hub.arrApp = 0;
        ViewerView tv = new ViewerView(app, false);
        save(tv, 1600, Math.round(1600 * tv.aspect()) + 40, "app_trackball", false);
        // 未接続の知らせ
        hub.demo = false;
        Thread.sleep(300);
        synchronized (hub.lock) { hub.model.link = Model.Link.DISCONNECTED; }
        hub.arrApp = 1;
        ViewerView dv = new ViewerView(app, false);
        save(dv, 1000, Math.round(1000 * dv.aspect()) + 40, "app_disconnected", false);
        hub.release();
    }
}
