# GBC24 Viewer Android 版（ソース）

GBC24 の入力とキー配置を Android の画面に出すアプリです。PC 版 GBC24 Viewer（Windows）をもとに作っています。
クリスタなどの上に重ねて出すオーバーレイ表示があります。

## ビルド

- Android Studio で、このフォルダを開いてビルドします（JDK 17、Android SDK 35）。
- コマンドの場合: `gradle assembleRelease`（Gradle 8.14 で確認）
- リリースの署名には `keystore.properties` と `keystore/gbc24viewer-release.jks` が要ります。署名の鍵はこのソースに入れていません。鍵がないときは、署名なしの APK になります（自分でビルドした APK は、配っている APK とは署名が違うので、上書きでは入りません。入れ替えるときは、先に配っている版をアンインストールしてください）。

## ファイル

| ファイル | 中身 |
| --- | --- |
| Proto.java | ファームとの取り決め（PC 版 proto.h の移植） |
| Worker.java / UsbLink.java | USB（Raw HID）での読み取り（PC 版 comm.cpp の移植） |
| Labels.java / KeyNames.java | キーコード → キーの上の文字（PC 版 labels.cpp の移植） |
| Geom.java | 横・縦・実際の配置の位置（PC 版 geom.h の移植） |
| ViewerView.java / Txt.java | 本体の絵（PC 版 main.cpp・text.cpp の移植） |
| MainActivity.java | アプリの画面・ヘッダー・設定 |
| StateIcon.java | ヘッダーのアイコン（PC 版 icons.inc と同じ絵） |
| PreviewBox.java | オーバーレイの設定の見本 |
| Model.java | 表示に使うデータ（PC 版 comm.h の Model） |
| OverlayService.java | オーバーレイ表示 |
| Hub.java | 共有データ・設定・別名称のセット・PC 版の設定の読み込み |

## ライセンス

CC BY-NC-SA 4.0（PC 版 GBC24 Viewer と同じ。LICENSE）。
アプリに入れているフォント Noto Sans JP は SIL Open Font License 1.1（OFL.txt）。
ライセンスの文は APK にも入れています（`app/src/main/assets/licenses`。アプリの「このアプリについて」から開けます）。そのほかは THIRD-PARTY-NOTICES.txt。
