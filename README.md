# Overlay for Gamer（Streamlabs用）

Streamlabs Desktop で「Overlay for Gamer」の入力表示・入力履歴を使うための Windows アプリです。

- **入力表示**：キーボード・マウス・ゲームパッドの操作をリアルタイムで画面に表示します
- **入力履歴**：格闘ゲーム向けの方向入力（8 方向の矢印）とボタン入力の履歴を表示します
- **Spout2 連携**：同じ PC のソフト間で映像を渡す仕組み（Spout2）で Streamlabs Desktop に送ります

入力をファイルに記録したり、外部に送ったりすることはありません。インターネットを使うのは、新しい版の確認とダウンロード（GitHub）のときだけです。「アプリの設定」タブの「自動アップデート」をオフにすると、一切通信しません。

> OBS Studio を使っている方は、OBS Studio 用のプラグイン版（[OverlayforGamer_Release](https://github.com/Bansho0000/OverlayforGamer_Release)）をお使いください。

## 動作環境

- Windows 10 / 11（64bit）
- Streamlabs Desktop

## 導入手順

### インストーラーを使う（おすすめ）

1. [Releases ページ](https://github.com/Bansho0000/OverlayforGamer-Streamlabs_Release/releases) から、最新版の `overlay-for-gamer-streamlabs-<バージョン>-setup.exe` をダウンロードします。
   > ページの上のほうにある緑の「Code」ボタンからダウンロードできるのはソースコードです。アプリとしては使えないため、必ず Releases からダウンロードしてください。
2. ダウンロードした `setup.exe` をダブルクリックし、画面の案内どおりに進めます。
   - **「Windows によって PC が保護されました」と表示されたら**：「詳細情報」→「実行」を押してください（電子署名のない個人制作ソフトのため表示されます）。
3. 新しい版が出ると、アプリの画面に案内が出ます。「更新する」を押すとアップデートできます。新しい `setup.exe` を自分で実行してもかまいません（設定は残ります）。
4. アンインストールは Windows の「設定」→「アプリ」から行えます。

### zip から使う（手動）

Releases から `overlay-for-gamer-streamlabs-<バージョン>.zip` をダウンロードして展開し、中の `OverlayForGamerStreamlabs.exe` を起動します。フォルダ内のファイルは動かさないでください。

## 使い方

1. このアプリを起動します。
2. Streamlabs Desktop で「ソースを追加」→「Spout2 のキャプチャ」を追加します（初期設定のままで映ります）。
3. アプリの画面でスキン・カラー・大きさを選ぶと、すぐに反映されます。

配信中は、このアプリを開いたままにしてください（最小化してもかまいません）。画面を閉じると映像も止まります。設定は自動で保存されます。

### 入力履歴（格闘ゲーム向け）を使うとき

1. アプリの「入力履歴」タブで「この入力履歴を Streamlabs に送る」をオンにします。
2. Streamlabs Desktop で「Spout2 のキャプチャ」をもう 1 つ追加し、その設定の「Spout Senders」で `Overlay for Gamer - History` を選びます。

### 言語・画面の色

「アプリの設定」タブで、言語（日本語 / English）と画面の色（ライト / ダーク）を切り替えられます。初期設定ではどちらも Windows の設定に合わせます。

### 大きさの変更について

大きさは Streamlabs 上で枠を引っぱるのではなく、このアプリの「大きさ (%)」で変えると拡大してもぼやけません。

## スキンの追加

OBS Studio 用のスキン（購入スキン・自作スキン）がそのまま使えます。

1. このアプリの「スキンフォルダを開く」を押します（`%APPDATA%\obs-studio\plugin_config\overlay-for-gamer\skins\`）。
2. 開いたフォルダに、スキンのフォルダをフォルダごと入れます。
3. 「スキンを再読み込み」を押すと一覧に追加されます。

OBS Studio 版ですでに使っているスキンがある場合は、同じフォルダを参照するためそのまま一覧に出ます。

## うまくいかないとき

- **Streamlabs に映らない**：このアプリの画面に「送信中」と表示されているか確認してください。GPU を 2 つ搭載している PC では、Windows の「設定」→「ディスプレイ」→「グラフィック」で、このアプリと Streamlabs Desktop を同じ GPU にそろえてください。
- **ゲーム中だけ反応しない**：管理者権限で動いているゲームの入力は、このアプリも右クリック →「管理者として実行」で起動すると受け取れます。
- **ウイルス対策ソフトに警告される**：キーボード・マウスの入力を読み取る仕組みのため警告されることがあります。入力の記録も外部送信も行っていません（「デバッグログ」をオンにした間だけローカルのログに記録されます）。
- **不具合報告**：[Issues](https://github.com/Bansho0000/OverlayforGamer-Streamlabs_Release/issues) にご連絡ください。

## ソースコードからのビルド

先に、本家プラグイン（[OverlayforGamer_Release](https://github.com/Bansho0000/OverlayforGamer_Release)）を同じ親フォルダの `OverlayforGamer` に配置してビルドし、OBS Studio 33 系をインストールしておく必要があります。

```powershell
cmake --preset windows-x64
cmake --build --preset windows-x64
```

生成先：`build_x64\app`

配布物（zip および Inno Setup 6 によるインストーラー）の作成：

```powershell
powershell -ExecutionPolicy Bypass -File packaging\package.ps1
```

## ライセンス

- このアプリのソースコード：GNU General Public License v2.0 or later（[LICENSE](LICENSE)）
- 入力表示本体（`overlay-for-gamer.dll`）のソースコード：https://github.com/Bansho0000/OverlayforGamer_Release
- 配布物全体は同梱する FFmpeg が GPL v3 以降のため GPL v3 の条件で配布します。同梱ライブラリのライセンス一覧は [packaging/THIRD-PARTY.txt](packaging/THIRD-PARTY.txt) をご覧ください。

※ Streamlabs、OBS Studio は各権利者の商標です。このアプリは個人が制作したものであり、各社とは関係ありません。
