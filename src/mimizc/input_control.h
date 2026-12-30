#pragma once

#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>

namespace mimizc {

// Version 1. Only unified is implemented in PLAN2. Future controls default off.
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
    while (!text.empty()) {
      auto line = text.substr(0, text.find('\n'));
      text.remove_prefix(line.size() + (line.size() < text.size()));
      if (line.ends_with('\r')) line.remove_suffix(1);
      if (line.empty() || line.front() == '#' || line.front() == ';') continue;
      if (line == "version=1" && !version) {
        version = true;
      } else if (!enabled && (line == "unified=true" || line == "unified=false")) {
        enabled = line == "unified=true";
      } else {
        return {};  // Unknown version, duplicate or malformed key.
      }
    }
    return {.unified = version && enabled.value_or(false)};
  }
};

enum class OpenEvent { Focus, KeyCommand, External };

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
