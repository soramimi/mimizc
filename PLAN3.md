# PLAN3　完全手動切替モード

## 実装チェックリスト（全体優先順位 2 / 4）

P0 は切り替えの規則と入力保護、P1 は互換性検証、P2 は追加の操作方法。前提は [PLAN2](PLAN2.md) の状態遷移と設定読み取り。

- [x] P0-1　通常動作と要望の差を再現する Windows テストアプリを用意する。
- [x] P0-2　明示的なオン・オフ操作をキーマップ解決後に判定し、変更元を分類する。
- [x] P0-3　入力属性と外部の開閉通知による自動変更を分けて抑制する。
- [x] P0-4　機密欄・IME 無効欄の保護、自己通知の抑制、競合時の停止条件を実装する。
- [x] P0-5　手動モード単独、統一モード併用、両方オフの回帰試験を通す。
- [x] P1-1　アプリ別の互換性を確認する（実機で試した範囲では概ね合格。詳細は末尾）。
- [ ] P2-1　クリックや支援機器による切り替えを別設定で認めるか判断する。

## 要望と初版の達成範囲

[原要望](FEATURES.md) は、アプリの `ImmSetOpenStatus` を常に成功扱いにして開閉を一切行わせず、キーボードの明示操作だけを有効にすること。通常の TSF DLL には [ImmSetOpenStatus](https://learn.microsoft.com/en-us/windows/win32/api/imm/nf-imm-immsetopenstatus) の戻り値を決める機能がない。[OnChange](https://learn.microsoft.com/en-us/windows/win32/api/msctf/nf-msctf-itfcompartmenteventsink-onchange) は変更後の通知で、発生元も通知されない。

初版では Mimizc が記憶する希望状態を保ち、入力可能な範囲で実効状態を復元する。アプリから一時的に異なる値が見える場合がある。API の差し替えや他プロセスの改変は行わない。[設定 GUI](PLAN5.md) でもこの制約を明示する。

## P0-1～2　操作の識別

1. 通常の編集欄と、フォーカス取得時・ボタン操作時に開閉を要求する欄を持つテストアプリを作る。要求値、API 戻り値、直後と通知処理後の ImmGetOpenStatus、Mimizc の希望状態・実効状態を別々に観測する。入力文字列は記録しない。
2. `win32/tip/tip_keyevent_handler.cc`、`tip_text_service.cc` の OnPreservedKey、`tip_edit_session_impl.cc` の OnReceiveCommand 呼び出しを追う。キー割り当てと変換中の動作を調べ、開閉を意味するコマンドにだけ操作番号を付ける。キーコードや通知の時刻だけで発生元を推測しない。
3. キー判定段階では希望状態を書き換えない。処理が成立した時点で操作番号を一度だけ消費する。候補移動、変換確定、通常の英数字入力で変換モードが変わっても開閉要求にしない。
4. 手動モード単独では既存の TipThreadContext の寿命で希望状態を保持する。統一モード併用時だけ PLAN2 の共有先を使う。[PLAN4](PLAN4.md) のホットキーも同じ明示操作として扱う。

## P0-3～4　判定の優先順

| 順位 | 条件 | 処理 |
| --- | --- | --- |
| 1 | Mimizc が未選択、コンテキストが空・無効 | TSF に開閉要求を送らない。希望状態を維持 |
| 2 | パスワードなど保護対象 | 既存の直接入力・保護処理を優先。通常欄へ戻った時点で再評価 |
| 3 | 未確定文字列がある | 外部変更に対する復元を保留。本人の明示操作は既存の変換処理に従う |
| 4 | 明示的なキーボード操作 | 希望状態を更新し、許可された入力先へ適用 |
| 5 | 入力属性、外部変更、フォーカス復帰 | 希望状態を維持し、必要な場合だけ再同期 |

- `tip_input_mode_manager.cc` の GetOverriddenState、OnSetFocus、OnChangeInputScope、OnChangeOpenClose に共通の判定を適用する。URL、メール、数値などの自動オフを抑える。開閉と文字種を分け、かな・全半角の固定は対象外とする。
- `tip_status.cc` の無効・空コンテキスト判定を維持する。IS_PRIVATE によるプライバシー処理を残し、通常のパスワード欄と同一視しない。複数属性がある場合は保護を優先する。
- 自分が反映した値と入力先・世代が一致する通知を再送しない。食い違いがあれば現在値を読み直し、非同期で一度だけ復元を試す。同じ入力先で再び競合したら次の明示操作またはフォーカス移動まで再試行しない。古い非同期要求は破棄する。
- キーボード限定時のタスクバー操作は希望状態の更新元に含めない。表示は実効状態に合わせる。設定画面から手動モードを解除できるようにする。

## P0-5～P1　合格条件

| 操作 | 確認結果の基準 |
| --- | --- |
| 全機能オフ | 既存の HonorOpenCloseModeFromApps_Issue8661096、InputScopeOnSetFocus_GitHubIssue826、HasPrivateInputScope が合格する |
| オンからアプリがオフを要求、逆方向も実施 | 希望状態が変わらず、通常欄で復元する。API 戻り値の固定を合格条件に含めない |
| 通常 → URL → 数値 → パスワード → 通常 | 許可された欄では希望を維持し、保護対象で入力を強制せず、復帰後に元の状態へ戻る |
| 連続した開閉要求とフォーカス移動 | 通知ループ・点滅・誤確定・別欄への書き戻しが起きない |
| 手動単独と統一併用 | 別スレッドへの希望状態の伝播は統一併用時だけ起きる |

Mimizc の DLL 自体が保護ソフトにブロックされたケースは、状態制御の失敗と区別して記録する。

## P0 の実装・検証記録（2026-12-31）

Windows x64 で `make -f Makefile-win` による MSI 生成と自動テストを確認した。設定は [README](README.md) を参照。既定は無効。サーバーがキー割り当てを解決した結果を `Output.mimizc_key_open` で TIP に返すため、サーバーと TIP は同じ版を使用する。TSF の予約キーも通常の OnKeyDown 経由で処理し、タスクバー操作やテストキーでは希望状態を更新しない。

- `bazelisk --nowindows_enable_symlinks test //win32/tip:tip_input_mode_manager_test //session:session_test --config release_build --platforms=//:windows-x86_64 --noenable_runfiles --host_copt=/Ithird_party/llvm/lib/clang/23/include --copt=/Ithird_party/llvm/lib/clang/23/include` を `build/mozc/src` で実行し、両ターゲット合格。既存の通常動作、手動時の入力属性と保護、明示的な開閉と通常入力・確定の区別を確認した。
- [PLAN2](PLAN2.md) と同じ手順で `build\input_control_test.exe` と `python tests/shared_open_test.py` が合格。設定、操作番号の重複排除、自己通知、競合時の停止と再開、手動単独の分離、統一併用時の共有、x86/x64 相互接続を検証した。
- VS 2022 の x64 開発者コマンドプロンプトで `cl /EHsc /std:c++20 /Fo:build/manual_ime.obj /Fe:build/manual_ime.exe tests/manual_ime.cc user32.lib imm32.lib` のコンパイルに成功した。

### 実機での確認手順

新しい MSI のインストール後に各設定でサインインし直し、`build\manual_ime.exe` を 2 つ起動する。`Normal` 欄でキー操作後、`Focus ON` と `Focus OFF` の欄を順に選ぶ。ボタンからも逆方向の開閉を要求する。`Request` は要求値、`API` は戻り値、`Immediate` と `300ms` は要求直後と 300 ミリ秒後の IMM32 の値、`Now` は現在値。`Desired` と `Effective` は TIP がこのテストウィンドウに通知した直近の希望状態と実効状態で、未取得は -1。入力文字列は記録しない。

## P1-1 の実機確認結果（2026-12-31）

ユーザーが `manual_ime.exe` で比較したところ、ATOK ではアプリの要求に応じて IME が自動的に切り替わり、完全手動切替モードを有効にした Mimizc では自動切り替えが起きなかった。検証したアプリは少数だが、確認した範囲では概ね合格とした。

ブラウザー、Office、Electron、従来の IMM32 アプリについては、製品別の検証結果は未記録。IMM32 通知の順序、変換中の連続要求、フォーカス移動直後の最初の文字、設定画面での解除も未確認。
