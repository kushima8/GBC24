package jp.gbc24.viewer;

/** geom.h (デザイン案から書き出した配置。単位は U) の移植。0 横 / 1 縦 / 2 実際の配置 */
final class Geom {
    private Geom() {}
    static final class K {
        final int r, c;
        final float x, y, w, h;
        K(int r, int c, float x, float y, float w, float h) { this.r = r; this.c = c; this.x = x; this.y = y; this.w = w; this.h = h; }
    }
    static final class Arr {
        K[] keys, cross;
        float dialX, dialY, dialR, stickX, stickY, pushX, pushY, lw, infoY, lh, pad, infoScale;
        int infoCols, caseN;
        float[][] casePts;
        float[] mcu;
    }
    static final Arr[] ARR = new Arr[3];
    static {
        {
            Arr a = new Arr();
            a.keys = new K[] {new K(0, 0, 0.0f, 0.0f, 1.0f, 1.0f), new K(0, 1, 1.0f, 0.0f, 1.0f, 1.0f), new K(0, 2, 2.0f, 0.0f, 1.0f, 1.0f), new K(0, 3, 3.0f, 0.0f, 1.0f, 1.0f), new K(1, 0, 4.0f, 0.0f, 1.0f, 1.0f), new K(1, 1, 5.0f, 0.0f, 1.0f, 1.0f), new K(1, 2, 6.0f, 0.0f, 1.0f, 1.0f), new K(1, 3, 0.0f, 1.0f, 1.0f, 1.0f), new K(2, 0, 1.0f, 1.0f, 1.0f, 1.0f), new K(2, 1, 2.0f, 1.0f, 1.0f, 1.0f), new K(2, 2, 3.0f, 1.0f, 1.0f, 1.0f), new K(2, 3, 4.0f, 1.0f, 1.0f, 1.0f), new K(3, 0, 5.0f, 1.0f, 1.0f, 1.0f), new K(3, 1, 6.0f, 1.0f, 1.0f, 1.0f), new K(3, 2, 0.5f, 2.0f, 1.5f, 1.0f), new K(3, 3, 2.0f, 2.0f, 1.0f, 1.0f), new K(0, 4, 3.0f, 2.0f, 1.0f, 1.0f), new K(0, 5, 4.0f, 2.0f, 1.0f, 1.0f), new K(0, 6, 5.0f, 2.0f, 1.5f, 1.0f), new K(0, 7, 1.5f, 3.0f, 1.5f, 1.0f), new K(1, 4, 3.0f, 3.0f, 1.0f, 1.0f), new K(1, 5, 4.0f, 3.0f, 1.5f, 1.0f), new K(4, 0, 7.15f, 1.6f, 1.0f, 1.5f), new K(4, 1, 8.15f, 3.0f, 1.0f, 1.0f)};
            a.cross = new K[] {new K(1, 7, 9.3f, 0.5f, 1.0f, 1.0f), new K(2, 6, 10.3f, 1.5f, 1.0f, 1.0f), new K(3, 4, 9.3f, 2.5f, 1.0f, 1.0f), new K(2, 5, 8.3f, 1.5f, 1.0f, 1.0f)};
            a.dialX = 13.2f; a.dialY = 2.0f; a.dialR = 1.7f; a.stickX = 9.8f; a.stickY = 2.0f; a.pushX = 11.07f; a.pushY = 3.4f;
            a.lw = 14.9f; a.infoY = 4.35f; a.lh = 5.67f; a.pad = 0.3f; a.infoScale = 1.25f; a.infoCols = 3; a.caseN = 0;
            a.casePts = new float[][] {{0.0f, 0.0f}};
            a.mcu = new float[] {0.0f, 0.0f, 0.0f, 0.0f};
            ARR[0] = a;
        }
        {
            Arr a = new Arr();
            a.keys = new K[] {new K(0, 0, 0.375f, 0.0f, 1.0f, 1.0f), new K(0, 1, 1.375f, 0.0f, 1.0f, 1.0f), new K(0, 2, 2.375f, 0.0f, 1.0f, 1.0f), new K(0, 3, 3.375f, 0.0f, 1.0f, 1.0f), new K(1, 0, 4.375f, 0.0f, 1.0f, 1.0f), new K(1, 1, 5.375f, 0.0f, 1.0f, 1.0f), new K(1, 2, 6.375f, 0.0f, 1.0f, 1.0f), new K(1, 3, 0.375f, 1.0f, 1.0f, 1.0f), new K(2, 0, 1.375f, 1.0f, 1.0f, 1.0f), new K(2, 1, 2.375f, 1.0f, 1.0f, 1.0f), new K(2, 2, 3.375f, 1.0f, 1.0f, 1.0f), new K(2, 3, 4.375f, 1.0f, 1.0f, 1.0f), new K(3, 0, 5.375f, 1.0f, 1.0f, 1.0f), new K(3, 1, 6.375f, 1.0f, 1.0f, 1.0f), new K(3, 2, 0.875f, 2.0f, 1.5f, 1.0f), new K(3, 3, 2.375f, 2.0f, 1.0f, 1.0f), new K(0, 4, 3.375f, 2.0f, 1.0f, 1.0f), new K(0, 5, 4.375f, 2.0f, 1.0f, 1.0f), new K(0, 6, 5.375f, 2.0f, 1.5f, 1.0f), new K(0, 7, 1.875f, 3.0f, 1.5f, 1.0f), new K(1, 4, 3.375f, 3.0f, 1.0f, 1.0f), new K(1, 5, 4.375f, 3.0f, 1.5f, 1.0f), new K(4, 0, 0.0f, 5.65f, 1.0f, 1.5f), new K(4, 1, 1.0f, 7.05f, 1.0f, 1.0f)};
            a.cross = new K[] {new K(1, 7, 2.15f, 4.55f, 1.0f, 1.0f), new K(2, 6, 3.15f, 5.55f, 1.0f, 1.0f), new K(3, 4, 2.15f, 6.55f, 1.0f, 1.0f), new K(2, 5, 1.15f, 5.55f, 1.0f, 1.0f)};
            a.dialX = 6.05f; a.dialY = 6.05f; a.dialR = 1.7f; a.stickX = 2.65f; a.stickY = 6.05f; a.pushX = 3.92f; a.pushY = 7.45f;
            a.lw = 7.75f; a.infoY = 8.5f; a.lh = 10.48f; a.pad = 0.3f; a.infoScale = 0.92f; a.infoCols = 2; a.caseN = 0;
            a.casePts = new float[][] {{0.0f, 0.0f}};
            a.mcu = new float[] {0.0f, 0.0f, 0.0f, 0.0f};
            ARR[1] = a;
        }
        {
            Arr a = new Arr();
            a.keys = new K[] {new K(0, 0, 0.0f, 0.0f, 1.0f, 1.0f), new K(0, 1, 1.0f, 0.0f, 1.0f, 1.0f), new K(0, 2, 2.0f, 0.0f, 1.0f, 1.0f), new K(0, 3, 3.0f, 0.0f, 1.0f, 1.0f), new K(1, 0, 4.0f, 0.0f, 1.0f, 1.0f), new K(1, 1, 5.0f, 0.0f, 1.0f, 1.0f), new K(1, 2, 6.0f, 0.0f, 1.0f, 1.0f), new K(1, 3, 0.0f, 1.0f, 1.0f, 1.0f), new K(2, 0, 1.0f, 1.0f, 1.0f, 1.0f), new K(2, 1, 2.0f, 1.0f, 1.0f, 1.0f), new K(2, 2, 3.0f, 1.0f, 1.0f, 1.0f), new K(2, 3, 4.0f, 1.0f, 1.0f, 1.0f), new K(3, 0, 5.0f, 1.0f, 1.0f, 1.0f), new K(3, 1, 6.0f, 1.0f, 1.0f, 1.0f), new K(3, 2, 0.5001f, 2.0f, 1.5f, 1.0f), new K(3, 3, 2.0f, 2.0f, 1.0f, 1.0f), new K(0, 4, 3.0f, 2.0f, 1.0f, 1.0f), new K(0, 5, 4.0f, 2.0f, 1.0f, 1.0f), new K(0, 6, 5.0004f, 2.0f, 1.5f, 1.0f), new K(0, 7, 1.5001f, 3.0f, 1.5f, 1.0f), new K(1, 4, 3.0f, 3.0f, 1.0f, 1.0f), new K(1, 5, 3.9999f, 3.0f, 1.5f, 1.0f), new K(4, 0, 4.4071f, 4.3065f, 1.0f, 1.5f), new K(4, 1, 5.5071f, 5.9165f, 1.0f, 1.0f)};
            a.cross = new K[] {new K(1, 7, 6.6071f, 3.5465f, 1.0f, 1.0f), new K(2, 6, 7.6071f, 4.5465f, 1.0f, 1.0f), new K(3, 4, 6.6071f, 5.5465f, 1.0f, 1.0f), new K(2, 5, 5.6071f, 4.5465f, 1.0f, 1.0f)};
            a.dialX = 9.2571f; a.dialY = 7.3465f; a.dialR = 1.7f; a.stickX = 7.1071f; a.stickY = 5.0465f; a.pushX = 8.3771f; a.pushY = 3.6465f;
            a.lw = 10.9571f; a.infoY = 9.7965f; a.lh = 11.7765f; a.pad = 0.62f; a.infoScale = 1.15f; a.infoCols = 2; a.caseN = 7;
            a.casePts = new float[][] {{-0.32f, -0.32f}, {10.1921f, -0.32f}, {10.1921f, 8.2815f}, {7.4448f, 8.2815f}, {4.0871f, 7.8315f}, {4.0871f, 4.32f}, {-0.32f, 4.32f}};
            a.mcu = new float[] {7.25f, -0.22f, 2.8421f, 2.2f};
            ARR[2] = a;
        }
    }
}
