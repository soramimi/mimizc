#pragma once

#include <QCheckBox>
#include <QComboBox>
#include <QFontDatabase>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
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

  static Appearance Read() {
    QSettings s(QSettings::IniFormat, QSettings::UserScope, "mimizc", "appearance");
    if (s.value("version").toInt() != 1) return {};
    Appearance a;
    a.theme = qBound(0, s.value("theme").toInt(), 2);
    a.family = s.value("font").toString();
    a.points = qBound(8, s.value("points", 12).toInt(), 32);
    a.spacing = qBound(0, s.value("spacing", 4).toInt(), 16);
    a.horizontal = s.value("horizontal").toBool();
    a.descriptions = s.value("descriptions", true).toBool();
    a.standard = s.value("standard").toBool();
    a.accent = s.value("accent").toString();
    return a;
  }

  bool Save() const {
    QSettings s(QSettings::IniFormat, QSettings::UserScope, "mimizc", "appearance");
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
    return s.status() == QSettings::NoError;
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
