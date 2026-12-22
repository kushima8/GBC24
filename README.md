# GBC24
Modular Shortcut Keyboard  
<div class="grp">
　<a href="https://cyberdeckarsenal.booth.pm/items/9230948">BOOTH</a>
　<a href="https://shop.yushakobo.jp/products/18707">遊舎工房</a>
</div>

> **🎉 GBC24をすでにお持ちの方へ：2台目割引のご案内**  
> 2台目を2,000円引きでご購入いただけます。  
> 詳しくは「[2台目割引について](Documents/buildguide_pre-soldered.md#2台目割引について)」をご覧ください。

<p>
  <img src="images/gbc24_main.jpg" alt="GBC24 本体。24個のキーと、親指側のジョイスティック、回転ダイヤルが並ぶ" width="58%">
  <img src="images/gbc24_variation.jpg" alt="白いケースにトラックボールユニットを付けた作例" width="40%">
</p>
右の写真は作例です（白いケースと別売りの Reex トラックボールユニットを使用）。<br>
頒布品は黒いケースで、ジョイスティックが付きます。
 
本体の形は、3Dビューアで回したり拡大したりして確認できます。<br>
[GBC24 3Dビューア](https://kushima8.github.io/gbc24_3d_viewer.html)
 
### 保守のしやすさ
 
消耗や故障が起きやすい部分は、交換できる作りにしています。
 
- キースイッチは、ホットスワップで交換できます。
- マイコン（USB端子部）は、コンスルーで接続しています。容易に交換できます（コンスルーのはんだ付けは必要です）。
- ジョイスティックは、ユニット化しています。ドリフトやチャタリングが発生しても、容易に交換できます。
- ジョイスティックユニットは、別売りの Reex トラックボールユニットと交換して、トラックボール仕様にできます。
 
作者が活動を続けている間は、問い合わせや修理などのサポートを続ける予定です。<br>
活動を停止する際、またはGBC24の頒布を終了して後継品がない場合は、基板データを含むすべてのデータをオープンソースとして公開する予定です。
 
### 開発協力
 
本製品の開発にあたり、[すこやかむいむい](https://x.com/sukoyakamuimui)さんにご協力いただきました。ありがとうございます。
 
むいむいさんご本人から、紹介イラストもご提供いただきました。
 
![すこやかむいむいさんによるGBC24紹介イラスト（イラスト：すこやかむいむいさん）](https://github.com/user-attachments/assets/3a695b34-dc03-4c14-abc1-19e77574737c)
  
## GBC24 Document
  
[ビルドガイド（日本語）](Documents/buildguide_pre-soldered.md)<br>
[接続・設定マニュアル（日本語）](Documents/GBC24_接続・設定マニュアル.md)<br>
[接続・設定マニュアル（トラックボールユニット装着版・日本語）](Documents/GBC24_接続・設定マニュアル（トラックボールユニット装着版）.md)<br>
[追加キーコード一覧（日本語）](Documents/addition_keycode.md)<br>
[ファームウェア書き込み（更新）マニュアル（日本語）](Documents/GBC24_ファームウェア書き込みマニュアル.md)

## GBC24 Viewer（入力表示アプリ）

GBC24 の入力（キー・ジョイスティック／トラックボール・ダイヤル）と、今のレイヤーや割り当てを画面に表示するアプリです。<br>
割り当ての確認や、お絵かき配信・ゲーム配信で手元の操作を見せるときに使えます。

- Windows 版：[Releases](https://github.com/kushima8/GBC24/releases) からダウンロード（[説明書](Viewer/Manual/GBC24Viewer_説明書.md)）
- Android 版：[Releases](https://github.com/kushima8/GBC24/releases) からダウンロード（[説明書](Viewer/Android/Manual/GBC24Viewer_Android版_説明書.md)）
- ブラウザ版：[https://kushima8.github.io/gbc24_viewer/](https://kushima8.github.io/gbc24_viewer/)（Chrome・Edge。インストール不要。[説明書](https://kushima8.github.io/gbc24_viewer_manual.html)）

## ライセンス

- PCB・STEP・STL・SVG・ドキュメントなど：CC BY-NC-SA 4.0（[LICENSE](LICENSE)）
- HEX・UF2（ファームウェア）：QMK Firmware / Vial から作ったものなので GPL-2.0-or-later です（CC BY-NC-SA ではありません。[HEX/LICENSE](HEX/LICENSE)・[UF2/LICENSE](UF2/LICENSE)）<br>
  ソース：[kushima8/qmk_firmware](https://github.com/kushima8/qmk_firmware) ・ [kushima8/vial-qmk](https://github.com/kushima8/vial-qmk)
- GBC24 Viewer：CC BY-NC-SA 4.0（同梱のフォントなどは OFL.txt・THIRD-PARTY-NOTICES.txt のとおり）
 
![120px-Cc-by-nc-sa_icon svg](https://user-images.githubusercontent.com/58157342/87903527-24883480-ca97-11ea-86a5-e6abcf258247.png)
  
 
 
 
