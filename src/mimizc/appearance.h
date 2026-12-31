#pragma once

#include "settings_file.h"
#include <QColor>
#include <QCheckBox>
#include <QComboBox>
#include <QFontDatabase>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QTemporaryDir>
#include <functional>

namespace mimizc {
struct Appearance {
  int theme = 0;
  QString family;
  int points = 12;
  int spacing = 4;
  bool horizontal = false;
  bool descriptions = true;
  bool standard = false;
  QString accent;

  bool operator==(const Appearance&) const = default;
  static QString Path() {
    return QSettings(QSettings::IniFormat, QSettings::UserScope,
                     "mimizc", "appearance").fileName();
  }
  static Appearance Read(int* version = nullptr) {
    if (version) *version = 1;
    const auto path = Path();
    if (!QFile::exists(path)) return {};
    QSettings s(path, QSettings::IniFormat);
    s.setFallbacksEnabled(false);
    bool ok;
    int v = s.value("version").toInt(&ok);
    if (!ok || (v != 0 && v != 1) || s.status() != QSettings::NoError) {
      if (version) *version = -1;
      return {};
    }
    if (version) *version = v;
    auto number = [&](const char* key, int def, int low, int high) {
      bool valid;
      int value = s.value(key).toInt(&valid);
      return valid ? qBound(low, value, high) : def;
    };
    auto flag = [&](const char* key, bool def) {
      auto value = s.value(key).toString().toLower();
      if (value == "1" || value == "true") return true;
      if (value == "0" || value == "false") return false;
      return def;
    };
    Appearance a;
    a.theme = number("theme", 0, 0, 2);
    a.family = s.value("font").toString();
    a.points = number(v == 0 ? "fontSize" : "points", 12, 8, 32);
    a.spacing = number("spacing", 4, 0, 16);
    a.horizontal = flag("horizontal", false);
    a.descriptions = flag("descriptions", true);
    a.standard = flag("standard", false);
    auto color = s.value("accent").toString();
    if (QColor(color).isValid()) a.accent = color;
    return a;
  }

  QByteArray Encode() const {
    QTemporaryDir temp;
    if (!temp.isValid()) return {};
    auto path = temp.filePath("appearance.ini");
    QSettings s(path, QSettings::IniFormat);
    s.setValue("version", 1);
    s.setValue("theme", theme);
    s.setValue("font", family);
    s.setValue("points", points);
    s.setValue("spacing", spacing);
    s.setValue("horizontal", horizontal);
    s.setValue("descriptions", descriptions);
    s.setValue("standard", standard);
    s.setValue("accent", accent);
    s.sync();
    return s.status() == QSettings::NoError ? FileImage::Read(path).bytes : QByteArray{};
  }
  bool Save() const {
    int version;
    const auto original = FileImage::Read(Path());
    Read(&version);
    PendingSettings pending;
    return version >= 0 && pending.Prepare(Path(), original, Encode(), version == 0) &&
           pending.Commit() && Read() == *this;
  }
};

class AppearanceTab final : public QWidget {
 public:
  explicit AppearanceTab(std::function<void()> changed) {
    setObjectName("mimizcAppearance");
    auto* form = new QFormLayout(this);
    theme.addItems({tr("システム"), tr("ライト"), tr("ダーク")});
    accent.addItem(tr("テーマの色"), QString());
    accent.addItem(tr("藍"), "#324b91");
    accent.addItem(tr("深緑"), "#116454");
    accent.addItem(tr("葡萄"), "#743776");
    family.addItem(tr("システム"), QString());
    for (const auto& name : QFontDatabase::families()) {
      if (!QFontDatabase::isPrivateFamily(name)) family.addItem(name, name);
    }
    points.setRange(8, 32);
    spacing.setRange(0, 16);
    form->addRow(tr("配色"), &theme);
    form->addRow(tr("選択色"), &accent);
    form->addRow(tr("フォント"), &family);
    form->addRow(tr("サイズ (pt)"), &points);
    form->addRow(tr("行の余白 (px)"), &spacing);
    form->addRow(&horizontal);
    form->addRow(&descriptions);
    form->addRow(&standard);
    auto* reset = new QPushButton(tr("外観を初期化"));
    form->addRow(reset);
    form->addRow(new QLabel(tr("変更は次の候補更新から適用。標準パネルでは OS の外観を使用します。")));
    Load(Appearance::Read());
    for (QComboBox* box : {&theme, &accent, &family})
      connect(box, &QComboBox::currentIndexChanged, this, changed);
    for (auto* box : {&points, &spacing})
      connect(box, &QSpinBox::valueChanged, this, changed);
    for (auto* box : {&horizontal, &descriptions, &standard})
      connect(box, &QCheckBox::toggled, this, changed);
    connect(reset, &QPushButton::clicked, this, [this, changed] {
      Load({});
      changed();
    });
  }

  bool Save() const {
    return Appearance{theme.currentIndex(), family.currentData().toString(),
                      points.value(), spacing.value(),
                      horizontal.isChecked(), descriptions.isChecked(),
                      standard.isChecked(), accent.currentData().toString()}.Save();
  }

 private:
  void Load(const Appearance& a) {
    theme.setCurrentIndex(a.theme);
    accent.setCurrentIndex(qMax(0, accent.findData(a.accent)));
    family.setCurrentIndex(qMax(0, family.findData(a.family)));
    points.setValue(a.points);
    spacing.setValue(a.spacing);
    horizontal.setChecked(a.horizontal);
    descriptions.setChecked(a.descriptions);
    standard.setChecked(a.standard);
  }
  QComboBox theme, accent, family;
  QSpinBox points, spacing;
  QCheckBox horizontal{tr("候補を横に並べる")};
  QCheckBox descriptions{tr("候補の説明を表示")};
  QCheckBox standard{tr("標準の候補表示を使う")};
};
}  // namespace mimizc
