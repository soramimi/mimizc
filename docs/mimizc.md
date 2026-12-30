# Mimizc のビルドと検証

## ソース構成

`tools/prepare.py` は新規ディレクトリに次のいずれかを取得し、SHA を指定してチェックアウトする。既存ディレクトリは上書きしない。別の作業ツリーには `--dest build/別名` を指定する。

| オプション | 基準 | 適用内容 |
| --- | --- | --- |
| `--baseline` | google/mozc `83e3c2bc7dd937cdfaeefc12dffce68a1e4a58bb` | 無改造の比較用 |
| なし | 同上 | `patches/mimizc.patch` と `src/mimizc` |
| `--fcitx5` | fcitx/mozc `785ed3a861dea1ee54ab0bb8964b21737fd5660e` | 共通変更と `patches/fcitx5.patch`。上記 google/mozc が親であることを検査 |

上流のターゲット名・コード内の名前空間は保ち、配置時に製品名を変更する。バイナリ、登録名、プロファイル、IPC 名を分離した。上流更新時は [Phase 0 の調査](architecture.md) と照合し、両方のパッチ適用、既存の Mozc との共存、プロトコル、辞書の往復、各プラットフォームの入力を再検証する。

## Linux x86_64

Debian 13 系を想定。Git、C++20、Python 3、Bazelisk を用意する。上流指定は Bazel 9.0.2。以下のコマンドはリポジトリ直下から実行する。Bazel の外部依存を取得するため初回はネットワークが必要。

```sh
sudo apt install build-essential pkg-config dpkg-dev gettext qt6-base-dev qt6-qpa-plugins libibus-1.0-dev libfcitx5core-dev fcitx5-modules-dev libxkbcommon-dev
python3 tools/prepare.py --fcitx5
(cd build/mozc/src && bazelisk build --config release_build package //unix/fcitx5:fcitx5-mozc.so)
python3 tools/deb.py --fcitx5
dpkg-deb --info dist/mimizc.deb
dpkg-deb --contents dist/mimizc.deb
```

IBus 専用なら両方の `--fcitx5` と Bazel の `//unix/fcitx5:fcitx5-mozc.so` を省く。Fcitx5 は既定の `use_server=true` で同じ変換サーバーを利用する。パッケージはビルドした環境のライブラリ依存を記録する。別配布版では対象環境で作り直す。

導入は検証用の環境で `sudo apt install ./dist/mimizc.deb` を実行し、再ログイン後にデスクトップの入力ソース設定または Fcitx5 設定から手動で追加する。IBus と Fcitx5 のどちらを使うかは既存のデスクトップ設定に合わせる。削除前に別の入力ソースへ切り替えて Mimizc を一覧から外し、`sudo apt remove mimizc` を実行して再ログインする。パッケージには既定 IME の変更やユーザー辞書の削除を行うスクリプトを含めていない。

| 用途 | Linux のコマンド |
| --- | --- |
| 設定・カスタムキーマップ | `/usr/lib/mimizc/mimizc_tool --mode=config_dialog` |
| 単語登録 | `/usr/lib/mimizc/mimizc_tool --mode=word_register_dialog` |
| 辞書の管理・検索・インポート・エクスポート | `/usr/lib/mimizc/mimizc_tool --mode=dictionary_tool` |
| バージョン | `/usr/lib/mimizc/mimizc_tool --mode=about_dialog` |

## Windows x64

[上流の前提](build.md) に従い Visual Studio 2022 の C++ と Windows SDK、Python、Bazelisk、.NET を準備する。PowerShell で以下を順に実行し、Qt のライセンスを確認する。

```powershell
python tools/prepare.py
Set-Location build/mozc/src
python build_tools/update_deps.py
python build_tools/build_qt.py --release --target_arch=x64
bazelisk build package --config release_build --platforms=//:windows-x86_64
Get-Item bazel-bin/win32/installer/Mozc64.msi
```

MSI の内部ビルド名は Mozc64.msi。表示名は Mimizc。TSF の CLSID と言語プロファイル GUID、サービス名、MSI の UpgradeCode を独立させた。検証用 Windows で復元できる状態を用意し、MSI 導入後に日本語キーボード一覧で登録を確認する。設定はインストール先の `mimizc_tool.exe` に上記と同じ引数を渡す。削除は別の IME に切り替え、設定の「インストールされているアプリ」で Mimizc をアンインストールする。これらの操作と、32 bit アプリからの利用、既存 IME との共存は未検証。

## 入力と設定の流れ

- 変換、文節操作、確定、学習、キー設定、辞書編集は Mozc のセッションと既存の Qt ツールを使う。辞書ファイルを独自に書き換えない。変換用プロファイルは Linux で通常 `~/.config/mimizc`、Windows で `%LOCALAPPDATA%\Mimizc`。外観は QSettings のユーザー別 INI（組織 `mimizc`、アプリ `appearance`、版 1）へ適用時に保存する。
- `src/mimizc/page.h` はエンジンの候補順・ID・選択位置・モード・説明を共通モデルに移す。`popup.h` は非アクティブな Qt ウィンドウを画面内に収め、読み上げ用テキストを設定する。キー操作はエンジンが担当する。
- X11 の IBus では候補の更新ごとに世代番号を割り当てる。レンダラーは専用の一時ディレクトリ内の Unix ソケットへ応答する。エンジンが世代と現在の ID を確認して元のセッションへ選択を送る。フォーカス喪失・リセットで古い応答を無効にする。起動時は最新の更新を保持し、最初の応答が 1.5 秒、以後の応答が 2.5 秒途絶えると IBus に戻す。標準表示を固定するには IBus 起動前に `MOZC_IBUS_CANDIDATE_WINDOW=ibus` を指定する。
- Wayland または DISPLAY がない IBus セッションと Fcitx5 では各標準パネルを利用する。外観設定は独自候補だけに適用する。
- Windows では Qt をレンダラープロセス側で起動する。TSF の表示制限を維持し、縦書きや階層候補では既存の描画を使用する。選択時と非同期編集時に世代とフォーカスを確認する。従来の描画を使うにはレンダラー起動時に `MIMIZC_NATIVE_RENDERER=1` を設定する。

## 再検証

```sh
sudo apt install xvfb xauth x11-utils libxtst-dev dbus-x11 weston python3-gi ibus fcitx5 fonts-noto-cjk
bash tests/run.sh
(cd build/mozc/src && bazelisk build -c dbg package //unix/fcitx5:fcitx5-mozc.so)
python3 tools/deb.py --fcitx5
bash tests/ibus.sh
bash tests/fcitx5.sh
```

テスト用パッケージは `dist/mimizc.deb` を上書きする。デバッグ版だけが `MIMIZC_TEST_BINDIR` による実行先指定を受け付ける。テストは一時 HOME と専用 D-Bus を使う。配布用の検討時には release_build からパッケージを作り直す。

Cloud での確認環境は Debian 13 x86_64、GCC 14.2、Bazel 9.0.2、Qt 6.8.2、IBus 1.5.32、Fcitx5 5.1.12、Weston 14.0.2。管理者権限を使わず Debian パッケージを作業領域に展開した。SDK の共有ライブラリ用に各パッケージの shlibs を連結して `tools/deb.py --shlibs` に渡した。

- 無改造版で変換・セッションの 3 ターゲット、変更版で CI 定義の Linux 回帰テスト 12 ターゲットに合格。辞書の保存・再読込、エクスポートと再インポートを含む。
- Qt 単体テストで外観保存・初期化、画面端、縦横、負の ID、ID なし、古いクリック、タイムアウトを確認。
- IBus で `nihongo` から「日本語」への確定を Xvfb の標準候補、Qt のマウス選択、レンダラー起動失敗、X11 を無効にした Weston 上で確認。設定・単語登録・辞書編集の各ウィンドウも起動。Fcitx5 は展開した deb のプラグインをロードし D-Bus の確定通知を確認。
- Windows のビルドと実機試験、実際のインストールと削除、GNOME・KDE や個別アプリの組み合わせ、読み上げソフト、高 DPI 実機、性能測定、署名、配布条件の最終確認は残っている。CI は定義のみ。これらを検証済みのサポート対象には含めない。
