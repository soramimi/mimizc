#pragma once

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QSaveFile>
#include <QTemporaryFile>
#include <memory>

namespace mimizc {
struct FileImage {
  bool exists = false;
  bool readable = true;
  QByteArray bytes;
  bool operator==(const FileImage&) const = default;

  static FileImage Read(const QString& path) {
    QFile f(path);
    if (path.isEmpty()) return {false, false, {}};
    if (!f.exists()) return {};
    if (f.size() > 1024 * 1024 || !f.open(QIODevice::ReadOnly)) return {true, false, {}};
    auto bytes = f.readAll();
    return {true, f.error() == QFileDevice::NoError, bytes};
  }
};

// Keep the lock and the staged file alive across validation of all tabs.
class PendingSettings {
 public:
  bool Prepare(const QString& path, const FileImage& original,
               const QByteArray& bytes, bool backup) {
    if (path.isEmpty() || !original.readable || bytes.isEmpty() ||
        !QDir().mkpath(QFileInfo(path).absolutePath())) return false;
    lock_ = std::make_unique<QLockFile>(path + ".mimizc.lock");
    if (!lock_->tryLock() || FileImage::Read(path) != original) return false;
    file_ = std::make_unique<QSaveFile>(path);
    if (!file_->open(QIODevice::WriteOnly) || file_->write(bytes) != bytes.size())
      return false;
    original_ = original;
    bytes_ = bytes;
    backup_ = backup;
    return true;
  }
  bool Commit() {
    if (!file_) return true;
    const auto path = file_->fileName();
    if (FileImage::Read(path) != original_) return false;
    if (backup_ && original_.exists) {
      QTemporaryFile copy(path + ".bak.XXXXXX");
      if (!copy.open() || copy.write(original_.bytes) != original_.bytes.size() ||
          !copy.flush()) return false;
      copy.setAutoRemove(false);
    }
    if (!file_->commit()) return false;
    const auto saved = FileImage::Read(path);
    return saved.readable && saved.bytes == bytes_;
  }
 private:
  FileImage original_;
  QByteArray bytes_;
  bool backup_ = false;
  std::unique_ptr<QLockFile> lock_;
  std::unique_ptr<QSaveFile> file_;
};
}  // namespace mimizc
