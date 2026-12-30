# Phase 0 ビルド調査と Phase 1 の実行手順

現在の Mimizc の手順と結果は [ビルドと検証](mimizc.md) を参照。以下は上流調査時点の記録。

[上流基準と配布条件](upstream.md) · [アーキテクチャ](architecture.md)

## 実施結果

| 項目 | 結果 |
| --- | --- |
| ソース取得 | google/mozc と fcitx/mozc の固定コミットを取得。BUILD.bazel、CI、プロトコル、送受信コード、既存テスト定義を静的に照合した。 |
| この Cloud の Linux 環境 | Debian 13 x86_64、GCC 14.2。下記の pkg-config は Qt 6.8.2、IBus 1.5.32、GLib/GObject 2.84.4 を検出。補助テストは終了コード 0 で `Qt 6.8.2 / X11 / IBus context / Qt commit 日本語 OK` を出力した。 |
| Mozc 本体 | Linux で無改造版の 3 ターゲット、変更版の 12 ターゲットに合格。Xvfb で変換と候補クリックを確認。 |
| Windows | ローカルで Mimizc の x64 MSI を生成し、外観設定の単独テストに合格。Windows runner、署名、TSF 登録、32/64 bit アプリでの入力は未確認。 |

この Cloud に用意した補助テストの再現方法。SDK はリポジトリ外にあり、上流 CI の必須条件には含めない。

```bash
source /workspace/mimizc-sdk/activate
pkg-config --modversion Qt6Core Qt6Gui Qt6Widgets ibus-1.0 glib-2.0 gobject-2.0
bash /workspace/mimizc-sdk/check.sh
```

## 1. ソースとツールを固定する

以下は **無改造版の準備手順**。空の作業場所に調査基準と同じソースを用意する。既存コピーを使う場合は SHA と作業ツリーの状態を確認する。上流の両 CI は submodules: false。

```sh
git clone --no-checkout https://github.com/google/mozc.git mozc
cd mozc
git checkout --detach 83e3c2bc7dd937cdfaeefc12dffce68a1e4a58bb
git rev-parse HEAD
git status --short
cd src
bazelisk version
```

以降すべて **上流の src ディレクトリ** で実行する。リポジトリ直下にある docs、.github、dotnet-tools.json は一階層上。CI では checkout の ref に SHA を明示する。

- `.bazeliskrc` が Bazel 9.0.2 と bazel/bazel_wrapper を指定。`.bazelrc` ではホストとターゲットに C++20 を指定する。GCC/Clang は -std=c++20、MSVC は /std:c++20。補助テストで使った C++17 は上流の設定と異なる。
- `MODULE.bazel` で Abseil C++ 20260107.1、Protobuf 37.0、GoogleTest 1.17.0.bcr.2、rules_python 2.5.2、Python 3.14 ツールチェーン等を宣言。依存取得とビルドを切り分け、実際に解決された版、ネットワークエラー、Bazel のログを保存する。
- `BUILD.bazel` の `//:package` は OS で対象を切り替える。構築した ZIP や MSI のインストールはビルドから分離する。

## 2. Linux x86_64

[上流の Linux 手順](https://github.com/google/mozc/blob/83e3c2bc7dd937cdfaeefc12dffce68a1e4a58bb/docs/build_mozc_for_linux.md) と `.github/workflows/linux.yaml` が基準。CI は ubuntu-26.04。GCC または Clang、Bazelisk、pkg-config と下記開発パッケージを用意する。最初の 2 行は管理権限のある Ubuntu runner 用。この Cloud では sudo がなく、前記 SDK を使う場合は `bazel/pkg_config_repository.bzl` からローカルのヘッダー、ライブラリ、Qt ツールを解決できるかを最初に検証する。

```bash
sudo apt-get update
sudo apt-get install -y libibus-1.0-dev qt6-base-dev
pkg-config --modversion glib-2.0 gobject-2.0 ibus-1.0 Qt6Core Qt6Gui Qt6Widgets
bazelisk build package --config release_build
unzip -l bazel-bin/unix/mozc.zip
```

`unix/BUILD.bazel` の `//unix:package` は `//server:mozc_server`、`//gui/tool:mozc_tool`、**`//renderer/qt:mozc_renderer`**、`//unix/ibus:ibus_mozc`、`//unix/ibus:gen_mozc_xml`、アイコンと Emacs 用ファイルを集める。上流ガイドの配置表にある renderer と IBus のラベル表記は実際の依存定義と異なる。失敗時はこの一覧から個別ビルドする。既定配置は /usr/lib/mozc/、/usr/lib/ibus-mozc/ibus-engine-mozc、/usr/share/ibus/component/mozc.xml。ZIP を展開しただけで既定パスのサービスが起動するとは限らない。

## 3. Windows x64

[上流の Windows 手順](https://github.com/google/mozc/blob/83e3c2bc7dd937cdfaeefc12dffce68a1e4a58bb/docs/build_mozc_in_windows.md) と `.github/workflows/windows.yaml` を参照。Windows 10 以降の 64 bit、VS 2022、MSVC v143 x64/x86、対応する ATL、Windows 11 SDK、CMake、.NET 6 以上、Bazelisk を用意する。Python は文書上 3.12 以上、CI は windows-2025 と Python 3.14。ARM64/ARM64EC 用ツールは別構成。

```powershell
python build_tools/update_deps.py
python build_tools/build_qt.py --release --target_arch=x64
bazelisk --nowindows_enable_symlinks build package --config release_build --platforms=//:windows-x86_64 --noenable_runfiles --host_copt=/Ithird_party/llvm/lib/clang/23/include --copt=/Ithird_party/llvm/lib/clang/23/include
Get-Item bazel-bin/win32/installer/Mozc64.msi
```

各コマンドの終了コードを確認してから次に進む。`build_tools/update_deps.py` に Qt Base 6.9.1 と Ninja 1.13.2、`../dotnet-tools.json` に WiX 5.0.2 の指定がある。上の手順では Qt のライセンスを対話確認する。上流 CI の `--confirm_license` は条件を確認・承諾済みの場合のみ使う。

`//win32/installer:installer` は `//server:mozc_server_win`、`//gui/tool:mozc_tool_win`、`//renderer/win32:win32_renderer_main`、`//win32/tip:mozc_tip32` と `//win32/tip:mozc_tip64`、broker、cache service、custom action 等を集める。`win32/tip/BUILD.bazel` と `win32/installer/installer_64bit.wxs` で x86 と x64 の DLL および登録処理を確認した。x64 OS 上でも 32 bit アプリ向け DLL を残す。

[Microsoft の IME 要件](https://learn.microsoft.com/ja-jp/windows/apps/develop/input/input-method-editor-requirements) は調査環境から HTTP 403。現行の署名条件は未確認。配布前に公式資料を参照できる環境で DLL・実行ファイル・MSI ごとの要件と対象アプリの制約を照合し、署名状態を検証する。MSI 生成だけでは登録や利用可能性を判断しない。

## 4. 既存テストと CI

両 OS でまず実行する対象。下記は固定版の BUILD 定義に基づく。実行結果は Phase 1 に記録する。

```sh
bazelisk test -c dbg --test_output=errors //converter:converter_test //session:session_test //session:session_handler_test
bazelisk test -c dbg --test_output=errors //renderer:renderer_client_test //renderer:renderer_server_test //renderer:table_layout_test //renderer:window_util_test
bazelisk test -c dbg --test_output=errors //config:config_handler_test //client/user_dictionary:user_dictionary_storage_test //client/user_dictionary:user_dictionary_importer_test
```

Linux 専用。ibus_mozc_test は mozc_engine_test.cc、キー処理、周辺テキスト等を含む。qt_build_test はコンパイル検査であり、表示・クリックの動作試験は別に行う。

```sh
bazelisk test -c dbg --test_output=errors //unix/ibus:ibus_mozc_test //unix/ibus:ibus_config_test //unix/ibus:candidate_window_handler_test //renderer/qt:qt_build_test
```

Windows 専用。

```powershell
bazelisk test -c dbg --test_output=errors //win32/tip:tip_candidate_list_test //win32/tip:tip_input_mode_manager_test //renderer/win32:win32_renderer_util_test
```

最後に上流 CI と同様に全体を検査する。ジョブごとに新しい出力先を使い、失敗時は build_tools/collect_test_logs.py を実行して元の失敗ステータスを維持する。

```sh
bazelisk test ... -c dbg --build_tests_only --test_output=errors --build_event_json_file=bep.jsonl
python build_tools/collect_test_logs.py --bep bep.jsonl --out test_logs
```

Linux で python コマンドがない場合は python3 を使う。OS、SHA、ツール版、実行コマンド、BEP、失敗ログ、成果物を保存する。成功、失敗、スキップ、対象外、未実行を区別し、テスト数ゼロを合格に含めない。

## 5. Phase 1 の実機判定

1. 隔離した検証環境で上流無改造版の起動を確認する。既定 IME は変更しない。テスト用の入力とプロファイルを使用し、個人の入力履歴をログに残さない。
2. 両 OS で「にほんご」の入力、変換、候補移動、ページ切替、クリック、確定、取消、文節移動を確認する。キー選択とクリックの結果を別々に記録し、フォーカス移動後に他の入力欄へ確定しないことを見る。
3. Linux は X11 上の Qt・GTK・Electron で標準 IBus と外部 Qt 表示を比較する。Wayland と XWayland は区別する。外部表示のクリックは [未接続箇所](architecture.md) の再現確認を行う。
4. Windows は x86/x64 アプリ、通常・昇格プロセス、TSF による描画抑制、混在 DPI、複数画面、フォーカス、renderer 終了時の挙動を記録する。登録・解除は許可された検証機で別途確認する。
5. ツールの --mode=config_dialog、--mode=dictionary_tool、--mode=word_register_dialog を確認し、設定再読込と一時辞書の登録・再表示を試す。OS ごとにビルド、テスト、実機確認の結果と残る制約を報告してから UI 試作に移る。
