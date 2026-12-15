# GBC24 Viewer Android 版

GBC24 で押したキーを、Android のスマホやタブレットの画面に映すアプリです。PC 版の [GBC24 Viewer](../README.md)（Windows）をもとに作っています。  
キーを押すと、画面の同じ場所のキーが光ります。クリスタ（CLIP STUDIO PAINT）などの上に小さな窓で重ねて出せる「オーバーレイ」もあります。

## 対応環境

- Android 7.0 以降
- USB のキーボードなどをつないで使える端末（OTG 対応）
- 画面は日本語のみ
- GBC24 のファームウェアは、PC 版と同じく入力表示に対応したもの（QMK 版・Vial 版）

## ダウンロードとインストール

1. [Releases](https://github.com/kushima8/GBC24/releases) か、このフォルダの [`GBC24Viewer-android-1.0.0.apk`](GBC24Viewer-android-1.0.0.apk) を端末に入れて、ファイルを開きます。
2. 「提供元不明のアプリ」と出たら、そのアプリからのインストールを許可します。
3. 「インストール」を押します。

Google Play には出していません。新しい版にするときも、新しい APK を開いて上書きでインストールします（設定と別名称はそのまま残ります）。

## 使い方

[説明書（Markdown）](Manual/GBC24Viewer_Android版_説明書.md) か [説明書（PDF）](Manual/GBC24Viewer_Android版_説明書.pdf) を見てください。

## フォルダの中身

| ファイル・フォルダ | 中身 |
|---|---|
| `GBC24Viewer-android-1.0.0.apk` | アプリ（版 1.0.0） |
| [Manual](Manual) | 説明書（Markdown と PDF。画像は `Manual/images`） |
| [Source](Source) | ソース一式（Android Studio のプロジェクト） |

## ビルド（ソースから作る場合）

Android Studio で `Source` フォルダを開いてビルドします（JDK 17、Android SDK 35）。  
コマンドの場合は、`Source` フォルダで次のようにします（Gradle 8.14 で確認）。

```sh
cd Source
gradle assembleRelease
```

署名の鍵はソースに入れていないので、自分でビルドすると署名なしの APK になります。詳しくは [Source/README.md](Source/README.md) を見てください。

## ライセンス

- GBC24 Viewer Android 版とそのソース：CC BY-NC-SA 4.0（PC 版 GBC24 Viewer と同じ。[Source/LICENSE](Source/LICENSE)）
- Noto Sans JP（アプリに入れているフォント）：SIL Open Font License 1.1（[Source/OFL.txt](Source/OFL.txt)）
