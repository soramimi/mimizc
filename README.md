# Mimizc（みみずく）

Mimizc は Mozc を使う日本語入力メソッドです。パッケージ名と識別名は `mimizc` です。現在は開発版で、Linux と Windows x64 で日本語入力を確認しています。

| 環境 | 候補の表示 | 確認した範囲 |
| --- | --- | --- |
| X11 + IBus | Qt 6 または IBus | Xvfb で候補クリック・キー確定、レンダラー起動失敗時の標準表示 |
| Wayland + IBus | IBus | Weston のヘッドレス環境で候補通知と確定 |
| Fcitx5 | フレームワークのパネル | Xvfb でアドオンの読込と D-Bus 経由の変換・確定 |
| Windows x64 | TSF の表示許可に従い Qt 6 または従来の Win32 描画 | MSI の生成・インストール、TSF 登録、複数アプリでの日本語入力、外観設定の単独テスト。Chrome・Edge では下記の ESET の事例を参照 |

## ビルドと導入

リポジトリ直下から実行します。初回は固定した Mozc のソース、辞書、ビルド用の依存ファイルをダウンロードします。署名と再配布条件の確認、Windows での削除・上書き更新、Linux での導入・削除の実機試験が残っているため、復元できる検証環境を使ってください。

### Windows x64

Git、Windows 版 GNU Make、Python 3.12 以上、CMake、Bazelisk、.NET SDK、Visual Studio 2022 の MSVC v143（x64/x86）と ATL、Windows 11 SDK を用意します。ローカルでは GNU Make 4.4.1、Python 3.13.2、.NET SDK 10、Bazel 9.0.2、Qt 6.9.1 を使用しました。

```powershell
make -f Makefile-win
```

初回は Qt のライセンスを確認してください。再実行時は既存の依存ファイルを再利用し、同じ Mozc リビジョン上でパッチと共通 UI の変更を反映します。シンボリックリンク作成権限がない場合の Bazel 設定も [Makefile-win](Makefile-win) に含まれます。固定リビジョンが変わった場合やローカル編集と競合した場合は、`make -f Makefile-win MOZC_DIR=build/mozc-win` のように新しい作業先を指定してください。

既定の出力は `build/mozc/src/bazel-bin/win32/installer/Mozc64.msi` です。製品の表示名は **Mimizc** です。導入後は日本語キーボードの一覧で登録を確認します。削除時は別の IME に切り替え、Windows の「インストールされているアプリ」から Mimizc を選びます。

### Linux x86_64

Debian 13 系を想定しています。Git、C++20 対応コンパイラ、Python 3、Bazelisk を用意してください。以下は IBus と Fcitx5 の両方を含むパッケージを作成する手順です。

```sh
sudo apt install build-essential pkg-config dpkg-dev gettext qt6-base-dev qt6-qpa-plugins libibus-1.0-dev libfcitx5core-dev fcitx5-modules-dev libxkbcommon-dev
python3 tools/prepare.py --fcitx5
(cd build/mozc/src && bazelisk build --config release_build package //unix/fcitx5:fcitx5-mozc.so)
python3 tools/deb.py --fcitx5
dpkg-deb --info dist/mimizc.deb
dpkg-deb --contents dist/mimizc.deb
```

IBus 専用なら両方の `--fcitx5` と Bazel の `//unix/fcitx5:fcitx5-mozc.so` を省いてください。Fcitx5 は既定の `use_server=true` で同じ変換サーバーを利用します。ライブラリ依存はビルド環境に合わせて記録されるため、別のディストリビューション向けには対象環境で作り直してください。

検証環境で `sudo apt install ./dist/mimizc.deb` を実行して再ログインします。削除時は別の入力ソースに切り替えて Mimizc を一覧から外し、`sudo apt remove mimizc` を実行して再ログインしてください。

## 使い方

導入後、利用する入力メソッドの一覧に Mimizc を追加します。IBus でひらがなから開始するには **Mimizc:あ**（`mimizc-on`）を選択します。Fcitx5 の入力メソッド名は **Mimizc** です。

ローマ字入力で `nihongo` を打ち、スペースで変換します。スペースを再度押すと候補を移動できます。矢印や Page Up / Page Down、数字選択、文節操作はキーマップに従います。Enter で確定します。

設定の「Mimizc 外観」で、システム配色・ライト・ダーク、選択色、フォント、行の余白、縦横配置、候補説明を変更できます。適用後の次の候補更新で反映します。標準パネルの外観は各フレームワークで設定します。

入力方式、学習、変換、キー割り当ては設定ツールで変更できます。辞書ツールでは辞書を選び、読み・単語・品詞・コメントの編集、検索、削除、取り込み、書き出しを行います。既存の Mozc から移行する場合はユーザー辞書をエクスポートし、Mimizc の新しい辞書にインポートしてください。自動移行は行いません。

### 設定と辞書ツールの起動

| 用途 | Linux のコマンド |
| --- | --- |
| 設定・カスタムキーマップ | `/usr/lib/mimizc/mimizc_tool --mode=config_dialog` |
| 単語登録 | `/usr/lib/mimizc/mimizc_tool --mode=word_register_dialog` |
| 辞書の管理・検索・インポート・エクスポート | `/usr/lib/mimizc/mimizc_tool --mode=dictionary_tool` |
| バージョン | `/usr/lib/mimizc/mimizc_tool --mode=about_dialog` |

Windows ではインストール先の `mimizc_tool.exe` に同じ引数を渡します。変換用プロファイルは通常、Linux では `~/.config/mimizc`、Windows では `%USERPROFILE%\AppData\LocalLow\Mimizc` に保存されます。移行前に辞書をバックアップしてください。

### 候補表示の切り替え

- X11 で標準パネルを使う場合は、IBus の起動前に `MOZC_IBUS_CANDIDATE_WINDOW=ibus` を設定します。Qt レンダラーが応答しない場合も IBus の表示に戻ります。
- Wayland と Fcitx5 では各フレームワークのパネルを使います。GNOME・KDE Plasma や個別アプリでの表示は未検証です。
- Windows で従来の描画を使う場合は、レンダラーの起動前に `MIMIZC_NATIVE_RENDERER=1` を設定します。縦書きや階層候補でも従来の描画を使う設計です。

## Windows の統一コンテキストモード（試験機能）

Mimizc を選択しているアプリ間で、キーボードや言語バーで切り替えた IME のオン・オフを引き継ぎます。文字種や変換中の文字列は共有しません。アプリによる開閉要求はその入力先で受け入れ、次のフォーカス取得時に共有状態を読み直します。入力欄の属性による制限は維持します。

既定は無効です。[PLAN2](PLAN2.md) 対応版では、エクスプローラーで `%USERPROFILE%\AppData\LocalLow\Mimizc` を開き、`input_control.ini` に次の 2 行を UTF-8 で保存します。以前の手順で `%LOCALAPPDATA%\Mimizc` に保存した場合は、ファイルを `LocalLow\Mimizc` にコピーしてください。保存後、Windows からサインアウトして再度サインインします。設定 GUI は今後の対応です。

```ini
version=1
unified=true
```

無効に戻すには `unified=false` に変更してサインインし直します。不明なキーや重複、未対応の版がある場合は通常動作になります。実際のアプリでの動作確認状況は PLAN2 を参照してください。

## Windows の完全手動切替モード（試験機能）

上記の `input_control.ini` に `manual=true` を追加し、Windows にサインインし直します。以下は手動モード単独の例です。

```ini
version=1
unified=false
manual=true
```

キーマップで IME オン・オフに割り当てたキーで希望状態を変更します。手動単独では入力スレッドごとに保持し、`unified=true` と併用すると同じログオン内で共有します。タスクバーのクリックによる切り替えは無効です。

アプリの `ImmSetOpenStatus` の戻り値は変更しません。開閉要求が一時的に反映されることがあります。変換中は復元を保留し、同じ入力先で競合が続くと、次の明示操作かフォーカス移動まで再試行を止めます。パスワード欄などでは復元を行いません。

解除するには `manual=false` にするか、設定の「Mimizc 外観」で「完全手動切替を使用する」のチェックを外して適用し、Windows にサインインし直してください。詳細は [PLAN3](PLAN3.md) を参照してください。

## Windows の常時切り替え可能モード（試験機能）

入力欄にフォーカスがないときも、Mimizc が選択中と確認できる画面で、次の入力時のオン・オフを予約できます。初回は `%USERPROFILE%\AppData\LocalLow\Mimizc\input_control.ini` を次のように設定し、Windows にサインインし直してください。完全手動切替モードと併用する場合は `manual=true` も指定します。

```ini
version=1
unified=true
always_switch=true
```

| ショートカット | 動作 |
| --- | --- |
| Ctrl + Alt + Shift + I | オン |
| Ctrl + Alt + Shift + O | オフ |
| Ctrl + Alt + Shift + J | 反転（未初期化ならオン） |

既定は無効です。`unified=true` が必要です。通常の変換・無変換キーの割り当ては変わりません。前景アプリに Mimizc の TIP が読み込まれていない場合や、選択中の IME を確認できない場合は利用できません。入力欄がないときの状態表示は未実装です。

`always_switch=false` にすると、常駐中の broker が通常 2 秒以内に登録を解除します。いずれかのキーが競合した場合は 3 つとも登録を解除し、通常の IME 操作を維持します。設定の「Mimizc 外観」を開き直すと、競合したキーとエラー番号を確認できます。競合解消後は設定を適用するか、以下を実行して再登録します。broker が停止した場合も同じコマンドで起動できます。

```bat
"%ProgramFiles(x86)%\Mimizc\mimizc_broker.exe" --mode=input_control
```

## Windows でのほかの IME との共存

Windows x64 の検証環境で、ATOK、Google 日本語入力、Mozc、Mimizc の共存を確認しました。Windows キーとスペースキーを同時に押すと、4 製品がそれぞれ独立した入力方式として一覧に表示されます。

## ESET のブラウザー保護

Chrome と Edge だけで「あ」と表示されても英字が入力される場合は、ESET の「ツール」→「ログファイル」→「ブラウザーの保護」で、入力を試した時刻に次の DLL がブロックされていないか確認してください。

```text
C:\Program Files (x86)\Mimizc\mimizc_tip64.dll
```

ESET Security 20.0.7.0 の検証環境では、この未署名の DLL が「信頼できないファイル」としてブロックされていました。該当する DLL をブラウザー保護の許可リストに追加すると、Chrome と Edge で日本語を入力できるようになりました。

同じ環境では Mozc もブロックされたため、Mozc 側のファイルも個別に許可リストに登録しました。

許可リストへの追加は、ログのパスが導入した IME のファイルと一致し、出所を確認できる場合に限ってください。手順は [ESET のブラウザー保護の許可リスト](https://help.eset.com/essp/20/ja-JP/idh_config_sb_allowlist.html) を参照してください。

## 開発

- [開発手順・テスト・上流更新時の注意点](AGENTS.md)
- [実装、ビルド、検証記録](docs/mimizc.md)
- [開発計画](PLAN.md)
- 上流調査時点の [構成](docs/architecture.md)・[リビジョンと配布条件](docs/upstream.md)・[ビルド資料](docs/build.md)

上流の C++ ソースと辞書はビルド準備時に取得します。`src/mimizc` に共通 UI、`patches` に上流との接続部分があります。製品アイコンの原画は [mimizc.png](mimizc.png) です。原画を変更したら Windows PowerShell で `./tools/export_icons.ps1` を実行し、`assets/` の ICO と PNG も一緒に更新してください。
