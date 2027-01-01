#pragma once

#include "hotkey.h"
#include "input_control.h"
#include "settings_file.h"
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QTimer>
#include <functional>

namespace mimizc {
class InputTab final : public QScrollArea {
 public:
  InputTab(const QString& path, std::function<void()> changed)
      : path_(path), changed_(std::move(changed)) {
    setObjectName("mimizcInput");
    setAccessibleName(tr("Mimizc 入力制御"));
    auto* body = new QWidget;
    auto* form = new QFormLayout(body);
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    auto explain = [&](const QString& text) {
      auto* label = new QLabel(text);
      label->setWordWrap(true);
      form->addRow(label);
    };
    form->addRow(&unified_);
    explain(tr("Mimizc を選んでいる入力先で、アプリを切り替えても IME のオン・オフを引き継ぎます。"));
    form->addRow(&manual_);
    explain(tr("アプリによる自動切り替えを抑え、キー操作で切り替えます。タスクバーのクリックは無効です。IME 禁止欄・パスワード欄では復元せず、Windows API の戻り値は変更しません。"));
    form->addRow(&always_);
    always_.setAccessibleDescription(tr("統一コンテキストモードを有効にすると選択できます。"));
    manual_.setAccessibleDescription(tr("キー操作で切り替えます。IME 禁止欄とパスワード欄では復元しません。"));
    explain(tr("入力欄の外でも次の入力状態を指定できます。統一コンテキストモードが必要です。"));
    const QString labels[] = {tr("オン"), tr("オフ"), tr("反転")};
    for (int i = 0; i < 3; ++i) {
      auto& box = keys_[i];
      box.setAccessibleName(labels[i] + tr("のショートカット"));
      box.setAccessibleDescription(tr("Ctrl+Alt+Shift と英字を選択。先頭の項目で割り当てを解除します。"));
      box.addItem(tr("割り当てなし"), 0);
      for (int c = 'A'; c <= 'Z'; ++c)
        box.addItem(QStringLiteral("Ctrl+Alt+Shift+") + QChar(c), c);
      form->addRow(labels[i], &box);
      connect(&box, &QComboBox::currentIndexChanged, this, [this] { Change(); });
    }
    explain(tr("Ctrl+Alt+Shift と英字のみ対応。反転、またはオンとオフの両方を割り当ててください。"));
    form->addRow(&indicator_);
    for (auto* label : {&validation_, &status_}) {
      label->setWordWrap(true);
      form->addRow(label);
    }
    auto* reset = new QPushButton(tr("入力制御を初期化"));
    reset->setAutoDefault(false);
    form->addRow(reset);
    // Let the tab pane supply the border and background, even when scrolling.
    setFrameShape(QFrame::NoFrame);
    setWidget(body);
    body->setAutoFillBackground(false);
    viewport()->setAutoFillBackground(false);
    setWidgetResizable(true);
    setTabOrder(&unified_, &manual_);
    setTabOrder(&manual_, &always_);
    setTabOrder(&always_, &keys_[0]);
    setTabOrder(&keys_[0], &keys_[1]);
    setTabOrder(&keys_[1], &keys_[2]);
    setTabOrder(&keys_[2], &indicator_);
    setTabOrder(&indicator_, reset);
    for (auto* box : {&unified_, &manual_, &always_, &indicator_})
      connect(box, &QCheckBox::toggled, this, [this] { Change(); });
    connect(reset, &QPushButton::clicked, this, [this] { Reset(); });
    auto* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this] { if (isVisible()) Status(); });
    timer->start(1000);
    Reload();
  }
  InputControl Value() const {
    InputControl c{unified_.isChecked(), manual_.isChecked(),
                   always_.isChecked(), indicator_.isChecked()};
    for (int i = 0; i < 3; ++i) c.keys[i] = static_cast<char>(keys_[i].currentData().toInt());
    return c;
  }
  void Reload() {
    image_ = FileImage::Read(path_);
    bool ok = !image_.exists;
    saved_ = image_.exists ? InputControl::Parse(
        {image_.bytes.constData(), size_t(image_.bytes.size())}, &ok) : InputControl{};
    blocked_ = !ok || !image_.readable;
    recover_ = false;
    Load(saved_);
    Status();
  }
  void Reset() {
    recover_ = blocked_;
    Load({});
    changed_();
  }
  bool Dirty() const { return recover_ || Value() != saved_; }
  QString CheckKeys() const {
    const auto c = Value();
    if (!Dirty() || !c.always_switch) return {};
    if (!c.Valid()) return tr("キーの割り当てを確認してください。");
    DWORD_PTR failed = 0;
    if (HWND broker = FindWindowW(kBrokerWindow, nullptr)) {
      WPARAM packed = c.keys[0] | (c.keys[1] << 8) | (c.keys[2] << 16);
      if (!SendMessageTimeoutW(broker, kTrialKeys, packed, 0,
                               SMTO_ABORTIFHUNG | SMTO_BLOCK, 1000, &failed))
        return tr("常駐プログラムが応答しません。再起動してください。");
    } else {
      // The first enable has no broker yet. Release every trial registration.
      for (char key : c.keys) {
        if (!key) continue;
        if (!RegisterHotKey(nullptr, 0x6721, kModifiers | MOD_NOREPEAT, key)) {
          failed = key;
          break;
        }
        UnregisterHotKey(nullptr, 0x6721);
      }
    }
    if (!failed) return {};
    return tr("Ctrl+Alt+Shift+%1 は登録できません。別のキーを選んでください。")
        .arg(QChar(ushort(failed)));
  }
  bool Prepare(PendingSettings& pending) const {
    if (!Dirty()) return true;
    const auto c = Value();
    return (!blocked_ || recover_) && c.Valid() &&
           pending.Prepare(path_, image_, QByteArray::fromStdString(c.Encode()), recover_);
  }
  bool Commit(PendingSettings& pending) {
    if (!Dirty()) return true;
    if (!pending.Commit()) return false;
    const auto value = Value();
    Reload();
    return !blocked_ && saved_ == value;
  }
 private:
  void Load(const InputControl& c) {
    loading_ = true;
    unified_.setChecked(c.unified);
    manual_.setChecked(c.manual);
    always_.setChecked(c.always_switch);
    indicator_.setChecked(c.show_indicator);
    for (int i = 0; i < 3; ++i) keys_[i].setCurrentIndex(keys_[i].findData(int(c.keys[i])));
    loading_ = false;
    Refresh();
  }
  void Change() {
    if (loading_) return;
    Refresh();
    changed_();
  }
  void Refresh() {
    const bool edit = !blocked_ || recover_;
    unified_.setEnabled(edit);
    manual_.setEnabled(edit);
    always_.setEnabled(edit && unified_.isChecked());
    if (!unified_.isChecked()) always_.setChecked(false);
    indicator_.setEnabled(edit && always_.isChecked());
    for (auto& box : keys_) box.setEnabled(edit);
    validation_.setText(!edit ? tr("設定を読み取れません。初期化して適用すると元ファイルを退避し、復旧します。")
        : !Value().Valid() ? tr("キーの重複または割り当て不足を修正してください。")
        : recover_ ? tr("適用時に元ファイルを退避して復旧します。") : QString());
  }
  void Status() {
    HWND w = FindWindowW(kBrokerWindow, nullptr);
    const auto failed = w ? UINT_PTR(GetPropW(w, kFailedKey)) : 0;
    const auto error = w ? UINT_PTR(GetPropW(w, kKeyError)) : 0;
    status_.setText(!saved_.always_switch ? tr("保存済みの常時切り替えはオフです。")
        : !w ? tr("常駐プログラムが停止しています。")
        : failed ? tr("Ctrl+Alt+Shift+%1 の登録失敗（%2）。%3 別のキーを選んでください。")
                       .arg(QChar(ushort(failed))).arg(uint(error))
                       .arg(GetPropW(w, kRegistered) ? tr("以前のキーで動作中です。")
                                                   : tr("現在は未登録です。"))
        : GetPropW(w, kRegistered) ? tr("常駐中。ショートカットを登録しました。")
        : tr("未登録。前景アプリで Mimizc を確認できるときに登録します。"));
  }
  QString path_;
  std::function<void()> changed_;
  InputControl saved_;
  FileImage image_;
  bool loading_ = false, blocked_ = false, recover_ = false;
  QCheckBox unified_{tr("統一コンテキストモード")};
  QCheckBox manual_{tr("完全手動切替モード")};
  QCheckBox always_{tr("常時切り替え可能モード")};
  QComboBox keys_[3];
  QCheckBox indicator_{tr("切り替え時に状態を短時間表示")};
  QLabel validation_, status_;
};
}  // namespace mimizc
