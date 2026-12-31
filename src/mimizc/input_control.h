#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>

namespace mimizc {

// Only used when TSF fails to supply input scopes. Never override an
// explicit private/password scope or accept an arbitrary RichEdit field.
inline bool IsNotepadBody(std::wstring_view root, std::wstring_view parent,
                          std::wstring_view field, bool multiline,
                          bool password) {
  return root == L"Notepad" && parent == L"NotepadTextBox" &&
         field == L"RichEditD2DPT" && multiline && !password;
}

// Version 1. Omitted switches default off.
struct InputControl {
  bool unified = false;
  bool manual = false;
  bool always_switch = false;
  bool show_indicator = true;

  static InputControl FromProfile(const std::string& utf8) {
    return Read(std::filesystem::path(std::u8string(utf8.begin(), utf8.end())));
  }

  static InputControl Read(const std::filesystem::path& profile) {
    if (profile.empty()) return {};
    std::ifstream file(profile / "input_control.ini", std::ios::binary);
    if (!file) return {};
    std::string data(4097, '\0');
    file.read(data.data(), data.size());
    if (file.bad() || file.gcount() == data.size()) return {};
    return Parse(std::string_view(data.data(), file.gcount()));
  }

  static InputControl Parse(std::string_view text) {
    if (text.starts_with("\xef\xbb\xbf")) text.remove_prefix(3);
    bool version = false;
    std::optional<bool> enabled;
    std::optional<bool> manual_mode;
    std::optional<bool> always;
    while (!text.empty()) {
      auto line = text.substr(0, text.find('\n'));
      text.remove_prefix(line.size() + (line.size() < text.size()));
      if (line.ends_with('\r')) line.remove_suffix(1);
      if (line.empty() || line.front() == '#' || line.front() == ';') continue;
      if (line == "version=1" && !version) {
        version = true;
      } else if (!enabled && (line == "unified=true" || line == "unified=false")) {
        enabled = line == "unified=true";
      } else if (!manual_mode && (line == "manual=true" || line == "manual=false")) {
        manual_mode = line == "manual=true";
      } else if (!always && (line == "always_switch=true" || line == "always_switch=false")) {
        always = line == "always_switch=true";
      } else {
        return {};  // Unknown version, duplicate or malformed key.
      }
    }
    return {.unified = version && enabled.value_or(false),
            .manual = version && manual_mode.value_or(false),
            .always_switch = version && enabled.value_or(false) && always.value_or(false)};
  }
};

enum class OpenEvent { Focus, KeyCommand, External };

// Only the successful edit session consumes a resolved key command.
class ManualOpen {
 public:
  uint64_t Issue() { return ++issued_; }
  bool Consume(uint64_t id) {
    if (!id || id <= consumed_ || id > issued_) return false;
    consumed_ = id;
    return true;
  }
  // The caller supplies a mapping only in unified mode.
  template <class Mapping>
  std::optional<bool> Desired(const Mapping* shared) const {
    return shared ? Mapping::Value(shared->Read()) : desired_;
  }
  template <class Mapping>
  bool Remember(Mapping* shared, bool open, bool initial = false) {
    if (shared) return shared->Publish(open, initial) != 0;
    if (!initial || !desired_) desired_ = open;
    return true;
  }
  // One correction per focus generation or successful explicit operation.
  void ResetConflict() { attempted_ = false; }
  bool RequestRestore(bool current, std::optional<bool> wanted) {
    if (attempted_ || !wanted || current == *wanted) return false;
    attempted_ = true;
    return true;
  }
  bool writing_key = false;

 private:
  uint64_t issued_ = 0;
  uint64_t consumed_ = 0;
  std::optional<bool> desired_;
  bool attempted_ = false;
};

// Bound to a TIP thread, never shared between input contexts. Delayed work
// carries a focus revision, not a copy of the shared open value.
class FocusSync {
 public:
  bool pending() const { return state_ == Pending; }
  bool deferred() const { return state_ == Deferred; }
  void Move(int32_t revision) {
    revision_ = revision;
    state_ = Pending;
  }
  bool Begin(int32_t revision, bool composing) {
    if (revision != revision_ || !pending()) return false;
    state_ = composing ? Deferred : Complete;
    return !composing;
  }
  bool Resume(int32_t revision) {
    if (revision != revision_ || !deferred()) return false;
    state_ = Pending;
    return true;
  }

 private:
  enum State { Pending, Deferred, Complete } state_ = Pending;
  int32_t revision_ = 0;
};

struct OpenDecision {
  bool effective;
  bool publish = false;
  bool set_windows = false;
  bool defer = false;
};

// "local" is the result of the upstream mode and scope policy.
inline OpenDecision DecideOpen(OpenEvent event, bool enabled, bool eligible,
                               bool composing, bool windows, bool local,
                               std::optional<bool> desired) {
  if (!enabled || !eligible || event == OpenEvent::External) return {local};
  if (event == OpenEvent::KeyCommand) return {local, true};
  if (composing) return {local, false, false, true};
  const bool next = desired.value_or(windows);
  return {next, !desired.has_value(), next != windows};
}

}  // namespace mimizc
