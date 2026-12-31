#include "mimizc/appearance.h"
#include "mimizc/input_tab.h"
#include <QApplication>
#include <QProcess>
#include <QTemporaryDir>
#include <cassert>

using namespace mimizc;
void Write(const QString& path, const QByteArray& bytes) {
  QFile file(path);
  assert(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size());
}

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  if (argc == 2) {
    InputTab restored(app.arguments().at(1), [] {});
    const auto v = restored.Value();
    return v.unified && v.manual && v.always_switch && v.keys[2] == 'J' &&
                   !v.show_indicator && !restored.Dirty() ? 0 : 1;
  }
  int valid = 0;
  for (unsigned mask = 0; mask < 8; ++mask) {
    InputControl c{bool(mask & 1), bool(mask & 2), bool(mask & 4), false, {'I', 'O', 'J'}};
    assert(c.Valid() == (!(mask & 4) || (mask & 1)));
    if (!c.Valid()) { assert(c.Encode().empty()); continue; }
    ++valid;
    assert(InputControl::Parse(c.Encode()) == c);
  }
  assert(valid == 6);
  auto legacy = InputControl::Parse("version=1\nunified=true\nalways_switch=true");
  assert(legacy.keys[0] == 'I' && legacy.keys[1] == 'O' && legacy.keys[2] == 'J');
  legacy.keys[2] = 'I';
  assert(!legacy.Valid());
  legacy.keys = {'I', 0, 0};
  assert(!legacy.Valid());
  legacy.keys = {'I', 'O', 0};
  assert(legacy.Valid());
  assert(!InputControl::Parse("version=1\nunified=true\nalways_switch=true\nhotkey_on=Enter").always_switch);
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
  boxes[0]->click();
  boxes[1]->click();
  boxes[2]->click();
  boxes[3]->click();
  {
    PendingSettings pending;
    assert(input.Prepare(pending) && input.Commit(pending));
    assert(!input.Dirty());
  }
  const auto applied = FileImage::Read(ini);
  {
    InputTab cancelled(ini, [] {});
    cancelled.Reset();
    assert(cancelled.Dirty() && !cancelled.Value().unified);
  }
  assert(applied == FileImage::Read(ini));
  assert(QProcess::execute(app.applicationFilePath(), {ini}) == 0);
  input.Reset();
  {
    PendingSettings pending;
    assert(input.Prepare(pending));
    Write(ini, "version=1\nmanual=true\n");
    assert(!input.Commit(pending) && input.Dirty());
  }
  {
    PendingSettings conflict;
    assert(!input.Prepare(conflict));
  }
  assert(FileImage::Read(ini).bytes == "version=1\nmanual=true\n");
  input.Reload();
  input.Reset();
  assert(SetFileAttributesW(reinterpret_cast<LPCWSTR>(ini.utf16()), FILE_ATTRIBUTE_READONLY));
  {
    PendingSettings locked;
    assert(!input.Prepare(locked) || !input.Commit(locked));
    assert(input.Dirty() && FileImage::Read(ini).bytes == "version=1\nmanual=true\n");
  }
  assert(SetFileAttributesW(reinterpret_cast<LPCWSTR>(ini.utf16()), FILE_ATTRIBUTE_NORMAL));
  Write(ini, "version=55\nmanual=true\n");
  input.Reload();
  assert(!input.Dirty() && !boxes[0]->isEnabled());
  input.Reset();
  {
    PendingSettings recover;
    assert(input.Prepare(recover) && input.Commit(recover));
  }
  const auto backups = QDir(dir.path()).entryList({"input_control.ini.bak.*"});
  assert(backups.size() == 1 && FileImage::Read(dir.filePath(backups[0])).bytes.startsWith("version=55"));
  const auto path = Appearance::Path();
  assert(QDir().mkpath(QFileInfo(path).path()));
  assert(Appearance::Read() == Appearance{} && !QFile::exists(path));
  assert(QFile::copy("tests/appearance_v1.ini", path));
  auto v1 = Appearance::Read();
  {
    AppearanceTab appearance([] {});
    assert(!appearance.Dirty() && appearance.Value() == v1);
    appearance.Reset();
    assert(appearance.Dirty() && Appearance::Read() == v1);
  }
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
