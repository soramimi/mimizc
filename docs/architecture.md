# Phase 0 方式設計と候補選択の経路

[固定した上流と採用方針](upstream.md) · [ビルドと検証計画](build.md)

以下のパスは各リポジトリの `src/` 起点。固定 SHA の無改造版を調べた時点の記録。変更後の動作と検証範囲は [Mimizc のビルドと検証](mimizc.md) を参照。

**共用する範囲は候補モデル、Qt の描画、文字計測までとする。** 表示更新には既存の RendererCommand を使える。Windows は TSF の表示許可とコールバック、Linux は IBus の入力コンテキストと座標系をそれぞれ維持する。特に Linux の外部 Qt ウィンドウではクリックの戻り経路に追加実装が要る。

## 入力と表示を分けて追う

```mermaid
flowchart LR
  A["入力先"] <--> B["TSF TIP / IBus engine"]
  B <-->|"Command / Output"| S["mozc_server"]
  B -->|"RendererCommand UPDATE"| R["mozc_renderer"]
  R -->|"Windows の登録メッセージ"| B
  B <-->|"LookupTable / CandidateClicked"| I["IBus 標準パネル"]
```

1. `win32/tip/tip_keyevent_handler.cc` と `unix/ibus/mozc_engine.cc` が OS 側の入口。クライアントの実装は `client/client_impl.cc` の ClientImpl。キーと操作を SendKeyWithContext / SendCommandWithContext などから送り、`session/session_server.cc` の SessionServer::Process が `session/session_handler.cc` の SessionHandler::EvalCommand に渡す。サーバー起動は `client/server_launcher.cc`、本体は `server/mozc_server.cc`。変換、学習、文節処理はここから先の既存処理に任せる。
2. 入力側が `protocol/commands.proto` の Output を受けて確定文字列と preedit を入力先へ反映する。外部表示では同じ Output を `protocol/renderer_command.proto` の RendererCommand に載せる。入力 IPC と描画 IPC は別サービス。輸送層は `ipc/win32_ipc.cc` の名前付きパイプと `ipc/unix_ipc.cc` の AF_UNIX。
3. `renderer/renderer_client.cc` の RendererClient::ExecCommand は接続、必要時の起動、バージョン照合を担当する。RendererLauncher は起動通知を待ち、保留したコマンドを送る。UPDATE の visible=false で全表示を隠す。visible=true でも候補を出す条件は OS ごとに確認する。
4. `protocol/candidate_window.proto` の candidate 配列は表示中の行。選択強調は focused_index と各 index を照合し、操作には **id** を使う。ページ内の行番号や文字列では一意に選べない。ID のない階層の親は選択対象外。SELECT_CANDIDATE の結果は `session/session.cc` の Session::SelectCandidate が生成する。UI から候補文字列を直接確定すると文節や学習状態を壊す。

## Windows TSF

| 段階 | 固定版での処理 |
| --- | --- |
| 表示許可 | `win32/tip/tip_ui_element_manager.cc` の TipUiElementManager が ITfUIElementMgr::BeginUIElement と IsShown を扱う。`win32/tip/tip_ui_handler_conventional.cc` の FillVisibility が候補とサジェストを分ける。モード表示だけでも visible は真になり得る。スレッドが非フォーカスなら非表示。レイアウト未取得時は表示更新を保留する。 |
| 座標と送信 | 同ファイルで TSF、PID/TID、receiver_handle、対象 HWND、composition_target を組み立てる。`renderer/win32/win32_renderer_client.cc` の Win32RendererClient::OnUpdated から RendererClient へ渡す。起動時の WinSandbox::SpawnSandboxedProcess は低整合性、制限付きジョブ、UI 操作許可を指定する。 |
| 描画 | `renderer/win32/win32_renderer_main.cc` で Win32Server 自身を SetRendererInterface に登録。`renderer/renderer_server.cc` は受信 HWND の更新と親プロセス・スレッドの監視を担当。`renderer/win32/win32_server.cc` の ExecCommand は TSF 更新を `renderer/win32/window_manager.cc` の WindowManager::UpdateLayout に渡す。主候補、階層候補、情報、モード表示を区別する。 |
| クリック | `renderer/win32/candidate_window.cc` の CandidateWindow::HandleMouseEvent が行の矩形から id を引き、選択または HIGHLIGHT_CANDIDATE を送る。RendererServerSendCommand は登録メッセージで receiver_handle 宛てに PostMessage する。WPARAM が種別、LPARAM が ID。 |
| 入力側への復帰 | `win32/tip/tip_text_service.cc` の InitRendererCallbackWindow はメッセージフィルターを設定。OnRendererCallback がその時点のフォーカスと基底コンテキストを取得し、`win32/tip/tip_edit_session.cc` の TipEditSession::OnRendererCallbackAsync → OnSessionCommandAsync → 当該コンテキストのクライアントへ戻す。 |

**調査時の変更案**　最初は Win32Server の受信、監視、コールバックを残し、WindowManager の主候補表示だけを切替可能にする。Qt のイベントループと Win32 メッセージ処理の共存、低整合性での Qt プラグイン読み込みを先に試す。TSF DLL に Qt をリンクしない。フォーカス非取得、混在 DPI、縦書きの配置には既存の `renderer/win32/win32_dpi_util.cc` と TSF 座標を使う。既存の戻りメッセージには表示世代がない。フォーカス移動後の古いクリックを ID 一致だけで許可しない。送信元と受信側で同じ表示を識別できるか検証し、不十分なら対になる通知の拡張まで独自クリックを無効にする。

## Linux IBus と Qt

`unix/ibus/mozc_engine.cc` の MozcEngine::UpdateAll は確定、preedit、候補表示、候補 ID 対応表等を更新する。UseMozcCandidateWindow はフラグ、実行ファイルの存在を確認し、CanUseMozcCandidateWindow は設定と環境を判定する。さらに GetCandidateWindowHandler は IBUS_CAP_PREEDIT_TEXT を要求する。

- **標準表示**　`unix/ibus/ibus_candidate_window_handler.cc` の IBusCandidateWindowHandler が UpdateLookupTable を呼ぶ。CandidateClicked は index を UpdateCandidateIDMapping で作った unique_candidate_ids_ に照合し、範囲外と無効 ID を除外。SELECT_CANDIDATE → client の SendCommand → UpdateAll で応答を反映する。
- **外部表示**　`unix/ibus/candidate_window_handler.cc` の CandidateWindowHandler::SendUpdateCommand は preedit_rectangle、PID、IBus 種別、フォント等を送る。`renderer/qt/` の qt_renderer_main.cc → qt_server.cc の QtServer::StartServer が QApplication を起動。qt_ipc_server.cc の QtIpcServer::Process → qt_ipc_thread.cc の QtIpcThread::EmitUpdated → QtServer::Update でデシリアライズし、GUI スレッドの QtWindowManager::ExecCommand に渡す。受信時の応答は空で、後日のクリックを返す経路には使えない。
- **再利用できる部分**　`renderer/qt/qt_window_manager.cc` の QTableWidget、CandidateTableDelegate、セル描画、スクロールバー、情報表示、テーマ処理。GetWindowPosition は IBus の物理座標を Qt の仮想座標に変換し、`renderer/window_util.cc` で位置を調整する。横書きを前提とするため Windows の composition_target を直接渡せない。
- **無改造版の未接続部分**　同ファイルの OnClicked は cellClicked から呼ばれるが、送信先が null なら即時終了する。`qt_window_manager.h` で初期値は null。固定版の `git grep -n SetSendCommandInterface -- renderer/qt` は宣言と定義だけ。QtServer は QObject で Windows の RendererServer 登録処理を通らず、共通 RendererServerSendCommand の送信本体も _WIN32 内にある。Qt 側の SHUTDOWN も未実装。

**調査時の変更案**　まず標準表示でクリックを保証する。外部表示には IBus engine 所有のローカルな返送口を試作する。送信相手を検証し、入力コンテキスト、表示世代、候補 ID を突き合わせ、受信後は IBus のイベントループで既存の SendCommand と UpdateAll に合流する。ページ変更、非表示、フォーカス喪失、再起動で旧世代を破棄する。ID 欠落、遅延、重複、別アプリへの切替をテストする。描画側に別の変換セッションを作らない。

## 表示を退避する条件

| 条件 | 採る経路と検証点 |
| --- | --- |
| TSF が描画を引き受ける、フォーカス喪失 | UIElement 通知を維持し該当する独自表示を抑制する。標準 renderer でも強制表示しない。 |
| Windows の Qt 初期化失敗、座標を安全に変換できない | 描画許可があれば既存 Win32 表示に戻す案。状態不明なら隠し、キーによる入力を継続する。 |
| X11 で外部表示無効、実行ファイルなし、必要な能力なし | 既存の IBus 標準表示。比較用に engine 起動前に MOZC_IBUS_CANDIDATE_WINDOW=ibus を指定できる。 |
| 表示中の IPC 障害、renderer 終了 | 現行 IBus の Update は送信結果を呼出元へ返さない。自動切替は要実装。旧表示を破棄し標準パネルへ最新 Output を再送、復旧は次の入力開始時に限定して二重表示を防ぐ。 |
| native Wayland / XWayland | `unix/ibus/ibus_config.textproto` の許可リスト初期値は GNOME。WAYLAND_DISPLAY と XDG_CURRENT_DESKTOP による判定で、QtServer は Linux で xcb を強制する。GNOME でも native 対応の証明にはならない。GNOME、KDE、その他で実際の入力経路と配置可否を確認するまで標準パネル優先。 |
| Fcitx5 | [別 fork](upstream.md) の `unix/fcitx5/mozc_response_parser.cc` で MozcResponseParser::ParseCandidates が MozcCandidateList を InputPanel に設定。`mozc_state.cc` で表示更新。MozcCandidateWord::select → 入力先ごとの MozcState::SelectCandidate → TrySendClick → SELECT_CANDIDATE → ParseResponse。標準 UI を維持し、他の IM に影響するパネル交換は行わない。 |

## 設定と辞書の変更境界

`gui/tool/mozc_tool_libmain.cc` が RunConfigDialog、RunDictionaryTool、RunWordRegisterDialog に振り分ける。各 `gui/<名前>/BUILD.bazel` の config_dialog、dictionary_tool、word_register_dialog を入口とする。

- `gui/config_dialog/config_dialog.ui` と同名の .cc が設定画面。ConfigDialog::Reload → GetConfig、base_config_ を基に編集 → SetConfig のクライアント経路を残し、未編集項目を保存する。独自の外観設定だけはバージョン付き別領域とし、破損時の既定値と更新通知を設計する。
- `gui/dictionary_tool/dictionary_tool.cc` と `gui/word_register_dialog/word_register_dialog.cc` は UserDictionaryStorage の Load、Lock、Save、クライアントの Reload を使用する。既存の user_dictionary::ImportFromTextLineIterator、ImportFromIterator、ExportDictionary を再利用する。ロック競合、保存失敗、再読込失敗を別々に扱い、既存形式を維持する。
