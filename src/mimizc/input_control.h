#pragma once

#include <array>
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

  // Virtual keys for Ctrl+Alt+Shift + A..Z. Zero means unassigned.
  std::array<char, 3> keys{};  // on, off, toggle
  bool operator==(const InputControl&) const = default;

  bool Valid() const {
    for (size_t i = 0; i < keys.size(); ++i) {
      if (!keys[i]) continue;
      if (keys[i] < 'A' || keys[i] > 'Z') return false;
      for (size_t j = 0; j < i; ++j)
        if (keys[j] == keys[i]) return false;
    }
    return !always_switch || (unified && (keys[2] || (keys[0] && keys[1])));
  }

  static constexpr std::array<std::string_view, 3> names{
      "hotkey_on", "hotkey_off", "hotkey_toggle"};
  std::string Encode() const {
    if (!Valid()) return {};
    std::string data = "version=1\n";
    auto flag = [&](const char* name, bool value) {
      data += name;
      data += value ? "=true\n" : "=false\n";
    };
    flag("unified", unified);
    flag("manual", manual);
    flag("always_switch", always_switch);
    flag("show_indicator", show_indicator);
    for (size_t i = 0; i < keys.size(); ++i) {
      data += names[i];
      data += '=';
      if (keys[i]) {
        data += "Ctrl+Alt+Shift+";
        data += keys[i];
      }
      data += '\n';
    }
    return data;
  }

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

  static InputControl Parse(std::string_view text, bool* recognized = nullptr) {
    if (recognized) *recognized = false;
    if (text.size() > 4096 || text.find('\0') != text.npos) return {};
    if (text.starts_with("\xef\xbb\xbf")) text.remove_prefix(3);
    InputControl c;
    unsigned seen = 0;
    bool bad_key = false;
    while (!text.empty()) {
      auto line = text.substr(0, text.find('\n'));
      text.remove_prefix(line.size() + (line.size() < text.size()));
      if (line.ends_with('\r')) line.remove_suffix(1);
      if (line.empty() || line.front() == '#' || line.front() == ';') continue;
      auto eq = line.find('=');
      if (eq == line.npos) return {};
      auto name = line.substr(0, eq), value = line.substr(eq + 1);
      unsigned bit = 0;
      if (name == "version" && value == "1") bit = 1;
      if (name == "unified") { bit = 2; c.unified = value == "true"; }
      if (name == "manual") { bit = 4; c.manual = value == "true"; }
      if (name == "always_switch") { bit = 8; c.always_switch = value == "true"; }
      if (name == "show_indicator") { bit = 16; c.show_indicator = value != "false"; }
      for (size_t i = 0; i < names.size(); ++i) {
        if (name != names[i]) continue;
        bit = 32u << i;
        constexpr std::string_view prefix = "Ctrl+Alt+Shift+";
        if (value.empty()) continue;
        if (value.starts_with(prefix) && value.size() == prefix.size() + 1 &&
            value.back() >= 'A' && value.back() <= 'Z') c.keys[i] = value.back();
        else bad_key = true;
      }
      if (!bit || (seen & bit)) return {};
      seen |= bit;
    }
    if (!(seen & 1)) return {};
    if (recognized) *recognized = true;
    if (c.always_switch && !(seen & 224)) c.keys = {'I', 'O', 'J'};
    if (bad_key || !c.Valid()) c.always_switch = false;
    return c;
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
