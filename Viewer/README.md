# GBC24 Viewer

GBC24 の入力（キー・ジョイスティック／トラックボール・ダイヤル）と、今のレイヤーやキー配置を画面に出す Windows 用アプリです。  
押したキーが光るので、配信の画面に載せたり、自分でキー配置を確かめたりするのに使えます。

Android のスマホやタブレットで使う Android 版は、[Android](Android) フォルダにあります。  
インストールなしで使えるブラウザ版（Chrome・Edge）は、[https://kushima8.github.io/gbc24_viewer/](https://kushima8.github.io/gbc24_viewer/) で開けます（[説明書](https://kushima8.github.io/gbc24_viewer_manual.html)）。

## 対応環境

- Windows 10・11（64 ビット）
- 画面は日本語のみ
- GBC24 のファームウェアは、入力表示に対応したもの（QMK 版・Vial 版）
  - 対応していないファームにつないだときは、アプリにファームウェアの更新先が出ます

## ダウンロード

[Releases](https://github.com/kushima8/GBC24/releases) から `GBC24Viewer_1.4.1.zip` をダウンロードして、好きなフォルダに展開してください。  
インストールはいりません。`GBC24Viewer.exe` を起動するだけで使えます。

## 使い方

[説明書（Manual）](Manual/GBC24Viewer_説明書.md) を見てください。

## フォルダの中身

| フォルダ | 中身 |
|---|---|
| [Manual](Manual) | 説明書（画像は `Manual/images`） |
| [Source](Source) | ソース一式 |
| [Android](Android) | Android 版（APK・説明書・ソース） |

## ビルド（ソースから作る場合）

Linux 上の mingw-w64 でクロスコンパイルします。

```sh
cd Source
./build.sh
```

`Source/GBC24Viewer.exe` ができます。

## ライセンス

GBC24 Viewer（EXE とソース）は、GBC24 と同じ [CC BY-NC-SA 4.0](Source/LICENSE) です。  
EXE に埋め込んでいるフォント（Noto Sans JP）は SIL Open Font License 1.1 です（[OFL.txt](Source/OFL.txt)）。  
そのほかの第三者のソフトウェアについては [THIRD-PARTY-NOTICES.txt](Source/THIRD-PARTY-NOTICES.txt) を見てください。
