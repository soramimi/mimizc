#include "mimizc/appearance.h"
#include "mimizc/input_tab.h"
#include <QApplication>
#include <QAccessible>
#include <QKeyEvent>
#include <QScrollBar>
#include <QProcess>
#include <QTemporaryDir>
#include <cassert>
#include <cstdio>

using namespace mimizc;
// Run two independent consumers without notifying the user's installed TIP.
LRESULT CALLBACK Receive(HWND w, UINT message, WPARAM wp, LPARAM lp) {
  if (message == kReloadInput && wp) {
    PostQuitMessage(0);
    return 0;
  }
  if (message == WM_TIMER) PostQuitMessage(1);
  return DefWindowProcW(w, message, wp, lp);
}
int Listen(const QString& path, const std::wstring& name) {
  WNDCLASSW wc{};
  wc.hInstance = GetModuleHandleW(nullptr);
  wc.lpszClassName = name.c_str();
  wc.lpfnWndProc = Receive;
  if (!RegisterClassW(&wc)) return 1;
  HWND w = CreateWindowW(name.c_str(), L"", 0, 0, 0, 0, 0, HWND_MESSAGE,
                         nullptr, wc.hInstance, nullptr);
  if (!w || !SetTimer(w, 1, 10000, nullptr)) return 1;
  puts("ready");
  fflush(stdout);
  MSG msg{};
  while (GetMessageW(&msg, nullptr, 0, 0) > 0) DispatchMessageW(&msg);
  return msg.wParam || !InputTab(path, [] {}).Value().manual;
}
void Write(const QString& path, const QByteArray& bytes) {
  QFile file(path);
  assert(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size());
}

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  if (argc == 3) return Listen(app.arguments()[1], app.arguments()[2].toStdWString());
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
  assert(input.frameShape() == QFrame::NoFrame);
  assert(!input.widget()->autoFillBackground() && !input.viewport()->autoFillBackground());
  input.setAttribute(Qt::WA_DontShowOnScreen);
  input.resize(460, 360);
  input.show();
  app.processEvents();
  assert(input.horizontalScrollBar()->maximum() == 0);
  assert(!input.Dirty() && !QFile::exists(ini));
  auto boxes = input.findChildren<QCheckBox*>();
  assert(boxes.size() == 4 && !boxes[2]->isEnabled());
  assert(boxes[0]->nextInFocusChain() == boxes[1] ||
         boxes[0]->nextInFocusChain()->focusPolicy() == Qt::NoFocus);
  QKeyEvent press(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier);
  QKeyEvent release(QEvent::KeyRelease, Qt::Key_Space, Qt::NoModifier);
  QApplication::sendEvent(boxes[0], &press);
  QApplication::sendEvent(boxes[0], &release);
  assert(boxes[0]->isChecked() && boxes[2]->isEnabled());
  boxes[2]->click();
  assert(!input.Value().Valid());
  auto keys = input.findChildren<QComboBox*>();
  for (auto* box : keys) {
    auto* a = QAccessible::queryAccessibleInterface(box);
    assert(a && !a->text(QAccessible::Name).isEmpty());
    assert(box->width() >= box->minimumSizeHint().width());
  }
  for (auto* box : boxes) {
    auto* a = QAccessible::queryAccessibleInterface(box);
    assert(a && !a->text(QAccessible::Name).isEmpty());
  }
  keys[2]->setCurrentIndex(10);
  assert(input.Value().Valid());
  boxes[0]->click();
  assert(!input.Value().always_switch && input.Value().keys[2] == 'J');
  boxes[0]->click();
  boxes[1]->click();
  boxes[2]->click();
  boxes[3]->click();
  const auto name = QString("Mimizc.Settings.Test.%1").arg(GetCurrentProcessId());
  QProcess clients[2];
  for (auto& client : clients) {
    client.start(app.applicationFilePath(), {ini, name});
    assert(client.waitForReadyRead(10000));
  }
  {
    PendingSettings pending;
    assert(input.Prepare(pending) && input.Commit(pending));
    assert(!input.Dirty());
  }
  const auto applied = FileImage::Read(ini);
  NotifyInputChange(name.toStdWString().c_str());
  for (auto& client : clients) {
    assert(client.waitForFinished(10000) || client.state() == QProcess::NotRunning);
    assert(client.exitStatus() == QProcess::NormalExit && !client.exitCode());
  }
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
