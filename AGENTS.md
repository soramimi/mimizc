# Mimizc の開発ガイド

着手前に [工程チェックリスト](PLAN.md) と [ビルド手順](README.md)、対象のテストと上流の実装を確認する。変更範囲は依頼された機能に絞り、変換・学習・文節処理・辞書形式は Mozc の既存 API を利用する。

## ソースとパッチ

`tools/prepare.py` は新規ディレクトリに次のいずれかを取得し、SHA を指定してチェックアウトする。既存ディレクトリは上書きしない。別の作業ツリーには `--dest build/別名` を指定する。

| オプション | 基準 | 適用内容 |
| --- | --- | --- |
| `--baseline` | google/mozc `83e3c2bc7dd937cdfaeefc12dffce68a1e4a58bb` | 無改造の比較用 |
| なし | 同上 | `patches/mimizc.patch` と `src/mimizc` |
| `--fcitx5` | fcitx/mozc `785ed3a861dea1ee54ab0bb8964b21737fd5660e` | 共通変更と `patches/fcitx5.patch`。上記 google/mozc が親であることを検査 |

- 共通 UI は `src/mimizc/`、上流との接続は `patches/mimizc.patch`、Fcitx5 固有の差分は `patches/fcitx5.patch` に置く。`build/` は再生成されるため、ここだけに修正を残さない。
- 上流のターゲット名や名前空間は維持する。配布時のバイナリ名、TSF GUID、サービス、MSI UpgradeCode、IBus・Fcitx5 の登録名、IPC、プロファイルは既存 Mozc と分ける。
- 上流更新時は `tools/prepare.py` の両 SHA、親コミット、プロトコル、依存関係、各 OS の接続部、ライセンスの変更を確認する。両パッチを新しい作業ツリーで検証し、クライアント、サーバー、レンダラー、ツールを同じ版で更新・切り戻しする。

## 入力と描画

- `page.h` は Mozc の Output を共通モデルに変換し、`popup.h` はフォーカスを取らずに表示する。強調表示は index、選択は候補 ID を使う。負の ID は有効で、ID のない親は選択しない。クリックは元の入力セッションへ SELECT_CANDIDATE として返し、表示文字列を直接確定しない。
- X11 / IBus では `channel.h` と `packet.h` の Unix ソケットで選択を返す。表示世代と候補 ID を照合し、フォーカス喪失やリセット後の応答を破棄する。初回 1.5 秒、以後 2.5 秒応答がなければ標準表示に戻す。Wayland、DISPLAY がない場合、Fcitx5 は標準パネルを使う。
- Windows はレンダラー側で Qt を動かす。TSF の表示許可、非同期編集時の世代・フォーカス確認、Win32 描画の経路、32 bit アプリ用 TIP を保つ。
- `appearance.h` の外観設定は QSettings のユーザー別 INI（組織 `mimizc`、アプリ `appearance`、版 1）に保存する。Windows 用 Qt は QFontComboBox 無効のため、QComboBox と QFontDatabase を使う。変換設定は GetConfig / SetConfig、辞書は UserDictionaryStorage のロック・保存・再読込と既存の入出力処理を使う。

## ビルドとテスト

**実装後の必須確認**　リポジトリ直下で `make -f Makefile-win` を実行し、ビルドが正常に終了して、今回の実装を含む `Mimizc64.msi` がリポジトリ直下に生成されたことを確認する。

[README](README.md) の手順を基準にする。Windows は同じユーザーで依存ファイルの展開からビルドまで行う。`make -f Makefile-win` は prepare → deps → qt → sync → package の順で実行し、各段階をターゲットとして指定できる。prepare は同じ固定 SHA 上で適用済みパッチとの差分を反映し、sync は共通 UI の変更をコピーする。固定 SHA の変更時、競合時、パッチの新規適用試験では新しい MOZC_DIR を指定する。

手動で Bazel を実行する場合、`--nowindows_enable_symlinks` は build の前、`--noenable_runfiles` は後に置く。SSE2 のリンクエラーでは LLVM の `lib/clang/23/include/emmintrin.h` の読み取り権限と Makefile-win のホスト・ターゲット両方の include 指定を確認する。

Linux の UI テストは `bash tests/run.sh` で単独実行できる。IBus と Fcitx5 の結合テストは `--fcitx5` で準備したツリーを使い、リポジトリ直下で次を実行する。

```sh
sudo apt install xvfb xauth x11-utils libxtst-dev dbus-x11 weston python3-gi ibus fcitx5 fonts-noto-cjk
bash tests/run.sh
(cd build/mozc/src && bazelisk build -c dbg package //unix/fcitx5:fcitx5-mozc.so)
python3 tools/deb.py --fcitx5
bash tests/ibus.sh
bash tests/fcitx5.sh
```

テスト用パッケージは `dist/mimizc.deb` を上書きする。デバッグ版だけが `MIMIZC_TEST_BINDIR` による実行先指定を受け付ける。テストは一時 HOME と専用 D-Bus を使う。配布用の検討時には release_build からパッケージを作り直す。

[CI 定義](.github/workflows/mimizc.yml) に変換、セッション、IPC、設定、辞書と OS 別の Bazel テストがある。変更箇所に応じて実行し、環境・コマンド・結果・未検証範囲を記録する。Linux では無改造版 3 件、変更版 12 件の合格記録がある。Windows で確認したのは MSI 生成、GNU Make による差分ビルド、外観設定の単独テストまで。CI の定義と実行結果は区別する。

## Windows のメモ帳と統一コンテキストモード

修正前はサクラエディタ同士で IME のオン・オフを共有できたが、メモ帳同士とメモ帳・サクラエディタ間では双方向とも共有できなかった。メモ帳は broker と同じ共有メモリを開いていたが、本文欄で TSF の入力スコープ取得に失敗し（`scope_error`）、共有値の読み書きを見送っていた。

入力スコープの取得に失敗した場合に限り、`IsNotepadBody` で実機のウィンドウ構造（`Notepad` → `NotepadTextBox` → `RichEditD2DPT`）に一致する複数行・非パスワードの本文欄を共有対象にする。明示的な `IS_PASSWORD`・`IS_PRIVATE`、無効・空コンテキストは引き続き除外する。メモ帳の更新後に再発した場合は、本文欄のクラス名と親子関係を再確認する。

代替判定の単体テストは合格。修正後、メモ帳で IME のオン・オフが期待どおり共有されることをユーザーが実機で確認した。再発時は [PLAN2](PLAN2.md) の診断手順で `tools/watch_unified.ps1` を使い、本文判定時の `notepad_body`、切り替え時の `published`、復帰時の `applied` または `matched` を確認する。上記の各組み合わせでオン・オフ両方向を試し、切り替え直後の最初の文字から意図した入力になることを確認する。

## 実機確認と配布

- 一時プロファイルとテスト用辞書で入力、候補移動、クリック、取消、フォーカス移動、レンダラー終了時の挙動、設定復元、辞書の往復を確認する。個人の入力履歴をログに残さない。
- Windows は TSF 登録・解除、x86/x64 アプリ、混在 DPI、既存 IME との共存を確認する。Linux は X11、Wayland、XWayland を区別し、Qt・GTK・Electron で候補位置と確定を確認する。
- 配布前に [上流の確認事項](docs/upstream.md) に沿って Mozc の BSD 3-Clause 表示、辞書・第三者資料、Qt DLL とプラグインの条件、製品名、署名を照合する。Mimizc 自身のライセンスと配布条件は未確定。公開、署名鍵の使用、既存製品の削除は明示の依頼がある場合に限る。
