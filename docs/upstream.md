# Phase 0 上流基準と採用判断

[候補表示と入力の経路](architecture.md) · [再現手順と Phase 1](build.md)

## 調査基準

| 用途 | リポジトリと調査時の枝 | 固定コミット（コミット日） |
| --- | --- | --- |
| Windows と Linux IBus の開発基準 | google/mozc master | [83e3c2bc7dd937cdfaeefc12dffce68a1e4a58bb](https://github.com/google/mozc/tree/83e3c2bc7dd937cdfaeefc12dffce68a1e4a58bb)（2026-12-25） |
| Fcitx5 の比較基準 | fcitx/mozc fcitx | [785ed3a861dea1ee54ab0bb8964b21737fd5660e](https://github.com/fcitx/mozc/tree/785ed3a861dea1ee54ab0bb8964b21737fd5660e)（2026-12-25） |

google 版を Phase 1 の基準に決定する。Windows TIP、IBus、Qt renderer、両 OS のパッケージ定義と CI を一つのツリーで追える。さらに fcitx 版のマージコミットの第 2 親はこの google 版 SHA と一致する（`git cat-file -p HEAD` の parent 行で確認）。同じ上流時点で比較できる。これは調査用の固定であり、リリース実績や配布互換性は未検証。

mimizc の調査開始点は `32de8deb6d51ab99ecdd02d0e9c3a6eb6e6071b4`。追跡ファイルは PLAN.md のみで、独自ライセンス、AGENTS.md、テスト、ビルド定義はなかった。上流の調査用コピーはリポジトリ外に置いた。Phase 0 の変更は調査文書のみ。

## 採用方式

| 選択肢 | 変更できる範囲 | 保守・検証上の論点 |
| --- | --- | --- |
| 固定版の小差分 fork ＋ 独立プロセスの Qt UI（採用） | 既存 renderer の受信部を保持し、表示と必要最小限の戻り処理を変更できる。設定と辞書も同じ版で扱える。 | 上流追従と OS 別ビルドが必要。描画、通信、パッケージの差分を分け、既存表示に切り戻せるようにする。 |
| 上流無改造で外部 renderer だけを差し替える | 受け取った Output の可視化や単体試作には適する。 | IBus 側で外部クリックの受け手が足りず、TSF の通知先と表示許可も再現が必要。Fcitx5 は独自の InputPanel を使う。任意の導入済み Mozc との相互運用は保証できない。 |

fork はソース管理の方針で、公開 fork の作成や upstream の取り込みは未実施。固定 SHA の無改造版は Linux でビルド・テスト済み。実装は固定版にパッチと共通 UI を適用する形で管理する。

1. 表示モデルと描画の試作。候補 ID、index、注釈、選択、ページ範囲を保持し、入力セッションから独立したテスト用データで検証する。
2. `src/renderer/qt/` と `src/renderer/win32/` の表示部に接続する。Windows は既存の TSF 通知と監視を保持。Linux は `src/unix/ibus/` の返送・障害処理に必要な差分を隔離する。既存の `src/protocol/` を変更する場合は送受信の組と互換性検証を明示する。
3. `src/gui/` の画面と外観設定のみを分離して改修する。`src/engine/`、`src/converter/`、`src/dictionary/`、`src/session/` は維持する。

更新時は旧 SHA と新 SHA の間で protocol、renderer、win32/tip、unix/ibus、gui、依存定義、ライセンスの差分を確認する。クライアント、サーバー、renderer、ツールを同じ検証済み版で再構築し、既存テストと OS 別の表示・選択・障害試験を再実行する。ロールバックも同じ一式で行う。

## Fcitx5 の扱い

[fcitx5/BUILD.bazel](https://github.com/fcitx/mozc/blob/785ed3a861dea1ee54ab0bb8964b21737fd5660e/src/unix/fcitx5/BUILD.bazel) の use_server は既定で true。Mimizc は mozc_ipc_client.cc を使う構成を採用した。false では mozc_direct_client.cc を選ぶ。別ディレクトリの unix/fcitx は旧版用。対象は unix/fcitx5。

- `src/MODULE.bazel` は Fcitx5Core、Fcitx5Module を参照する。`scripts/build_fcitx5_bazel` の既定ターゲットは `//unix/fcitx5:fcitx5-mozc.so`、`//server:mozc_server`、`//gui/tool:mozc_tool`。サーバー方式の選択には `.github/workflows/fcitx.yml` のように `--//unix/fcitx5:use_server=true` を明示する。
- `scripts/install_fcitx5_bazel` と `scripts/install_fcitx5_data` はプラグイン、addon と inputmethod の各 mozc.conf、翻訳、アイコン、メタデータを配置する。サーバーとツールの同梱・依存指定は別途確認する。実際のディストリビューションのプラグインパスにも合わせる。
- 同じ fork で標準パネルを利用し、Xvfb 上で D-Bus 経由の確定を確認した。google 版への移植範囲と配布版の最終 SHA は Phase 7 で再評価する。

## 再配布前の確認事項

| 対象 | 根拠と作業 |
| --- | --- |
| 本体 | [LICENSE](https://github.com/google/mozc/blob/83e3c2bc7dd937cdfaeefc12dffce68a1e4a58bb/LICENSE) は BSD 3-Clause。ソースは著作権表示、条件、免責条項を保持し、バイナリは付属文書等に再掲する。許可なく Google や貢献者名を推薦・宣伝に使用しない。mimizc 自身のライセンスは別途決定する。 |
| 辞書と第三者資料 | 上流 README.md の例外一覧、src/third_party、[辞書の README.txt](https://github.com/google/mozc/blob/83e3c2bc7dd937cdfaeefc12dffce68a1e4a58bb/src/data/dictionary_oss/README.txt) の IPAdic・沖縄辞書等の条件を確認し、実際の同梱物と src/data/installer/credits_en.html の差分を埋める。Fcitx5 側の追加ファイルの個別表示も保持する。 |
| Qt | Linux はディストリビューションの共有ライブラリを利用。Windows の src/win32/installer/installer_64bit.wxs は Qt DLL と platforms/qwindows.dll を含む。利用モジュールとプラグインごとに [Qt のライセンス](https://www.qt.io/licensing/open-source-lgpl-obligations) を確認する。LGPL 適用時の告知、ライセンス文、対応ソースの提供方法、利用者による差替え・デバッグの可否を確認する。ビルド用ツールの静的リンクと配布アプリのリンクを区別する。 |
| 製品識別 | [about_branding.md](https://github.com/google/mozc/blob/83e3c2bc7dd937cdfaeefc12dffce68a1e4a58bb/docs/about_branding.md) に従い OSS 辞書とブランドを区別する。独自配布前に名称・ロゴ、MSI 製品 ID、TSF GUID、IBus/Fcitx 識別子、IPC 名、バイナリとプロファイルの配置先を分離する。既存データ移行は明示操作とバックアップを前提にする。 |

署名、再配布の適合判断、登録・解除の実証は未完了。現段階で配布可能とは判定しない。
