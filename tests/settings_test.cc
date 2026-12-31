#include "mimizc/appearance.h"
#include "mimizc/input_tab.h"
#include <QApplication>
#include <QTemporaryDir>
#include <cassert>

using namespace mimizc;
void Write(const QString& path, const QByteArray& bytes) {
  QFile file(path);
  assert(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size());
}

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  QTemporaryDir dir;
  assert(dir.isValid());
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
  const auto ini = dir.filePath("input_control.ini");
  InputTab input(ini, [] {});
  assert(!input.Dirty() && !QFile::exists(ini));
  auto boxes = input.findChildren<QCheckBox*>();
  assert(boxes.size() == 4 && !boxes[2]->isEnabled());
  boxes[0]->click();
  boxes[2]->click();
  assert(!input.Value().Valid());
  auto keys = input.findChildren<QComboBox*>();
  keys[2]->setCurrentIndex(10);
  assert(input.Value().Valid());
  boxes[0]->click();
  assert(!input.Value().always_switch && input.Value().keys[2] == 'J');
  const auto path = Appearance::Path();
  assert(QDir().mkpath(QFileInfo(path).path()));
  assert(Appearance::Read() == Appearance{} && !QFile::exists(path));
  assert(QFile::copy("tests/appearance_v1.ini", path));
  auto v1 = Appearance::Read();
  assert(v1.theme == 2 && v1.points == 14 && v1.spacing == 8 && v1.horizontal &&
         !v1.descriptions && v1.standard && v1.family == "Test Font" && v1.accent == "#324b91");
  Write(path, "[General]\nversion=0\nfontSize=20\nspacing=99\ndescriptions=bad\n");
  int version;
  auto old = Appearance::Read(&version);
  assert(version == 0 && old.points == 20 && old.spacing == 16 && old.descriptions);
  assert(old.Save() && Appearance::Read(&version) == old && version == 1);
  assert(QDir(QFileInfo(path).path()).entryList({"*.bak.*"}).size() == 1);
  for (auto data : {"[General]\nversion=23\n", "broken"}) {
    Write(path, data);
    Appearance::Read(&version);
    assert(version == -1 && !old.Save() && FileImage::Read(path).bytes == data);
  }
}
