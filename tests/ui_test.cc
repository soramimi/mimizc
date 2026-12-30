#include "mimizc/popup.h"
#include "mimizc/channel.h"
#include <QTest>
#include <QTemporaryDir>
#include <cassert>

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  QTemporaryDir dir;
  assert(dir.isValid());
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
  using namespace mimizc;
  Appearance a;
  a.theme = 2;
  a.spacing = 10;
  a.accent = "#324b91";
  for (const auto& name : QFontDatabase::families()) {
    if (!QFontDatabase::isPrivateFamily(name)) {
      a.family = name;
      break;
    }
  }
  assert(!a.family.isEmpty());
  assert(a.Save());
  AppearanceTab tab([] {});
  assert(tab.Save());
  assert(Appearance::Read().family == a.family);
  assert(Appearance::Read().spacing == 10 && Appearance::Read().accent == a.accent);
  tab.findChild<QPushButton*>()->click();
  assert(Appearance::Read().theme == 2);
  assert(tab.Save() && Appearance::Read().theme == 0);
  assert(Appearance::Read().family.isEmpty());

  Popup popup;
  Page page{{{-8, "1", "日本語", "名詞", "にほんご", true},
             {42, "2", "二本", "", "", false},
             {std::nullopt, "", "その他", "", "", false}}, "あ", 9, 32};
  auto* table = popup.findChild<QTableWidget*>();
  QRect area(0, 0, 500, 300);
  int id = 0;
  for (bool horizontal : {false, true}) {
    a.horizontal = horizontal;
    auto update = [&] {
      popup.Present(page, QRect(498,280,1,12), area, a, [&](int value){ id = value; });
      app.processEvents();
    };
    update();
    assert(area.contains(popup.geometry()));
    assert(table->rowCount() == (horizontal ? 1 : 3));
    assert(table->item(0,0)->text().contains("日本語"));
    assert(popup.windowFlags().testFlag(Qt::WindowDoesNotAcceptFocus));
    auto center = table->visualItemRect(table->item(0,0)).center();
    id = 0;
    QTest::mousePress(table->viewport(), Qt::LeftButton, {}, center);
    update();
    QTest::mouseRelease(table->viewport(), Qt::LeftButton, {}, center);
    assert(id == 0);
    QTest::mouseClick(table->viewport(), Qt::LeftButton, {}, center);
    assert(id == -8);
    auto* parent = table->item(horizontal ? 0 : 2, horizontal ? 2 : 0);
    QTest::mouseClick(table->viewport(), Qt::LeftButton, {}, table->visualItemRect(parent).center());
    assert(id == -8);
    popup.Clear();
    assert(!popup.isVisible());
  }

  Channel channel;
  assert(!channel.Path().empty());
  id = 0;
  auto handler = [&](Packet p) { id = p.id; };
  auto old = channel.Begin(handler);
  auto gen = channel.Begin(handler);
  auto send = [&](Packet p) {
    assert(Reply(channel.Path(), p));
    g_main_context_iteration(nullptr, true);
  };
  send({old, Packet::Select, 6});
  send({gen, Packet::Shown, 0});
  assert(id == 0);
  send({gen, Packet::Select, -8});
  send({gen, Packet::Select, 9});
  assert(id == -8);
  assert(!Reply("/tmp/foreign", {gen, Packet::Alive, 0}));
  bool fallback = false;
  channel.Begin([&](Packet p) { fallback = p.kind == Packet::Fallback; });
  while (!fallback) g_main_context_iteration(nullptr, true);
  puts("PASS appearance / layouts / click IDs / stale events / renderer timeout");
}
