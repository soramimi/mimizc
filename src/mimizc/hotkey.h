#pragma once
#include <windows.h>

namespace mimizc {
inline constexpr wchar_t kTipWindow[] = L"Mimizc.Tip.v1";
inline constexpr wchar_t kBrokerWindow[] = L"Mimizc.Hotkeys.v1";
inline constexpr UINT kQueryTip = WM_APP + 40;
inline constexpr UINT kApplyOpen = WM_APP + 41;
inline constexpr UINT kRefreshKeys = WM_APP + 42;
inline constexpr UINT kReloadKeys = WM_APP + 43;
inline constexpr UINT kReloadInput = WM_APP + 44;
inline constexpr UINT kTrialKeys = WM_APP + 45;
inline constexpr wchar_t kRegistered[] = L"Mimizc.Registered";
inline constexpr wchar_t kFailedKey[] = L"Mimizc.FailedKey";
inline constexpr wchar_t kKeyError[] = L"Mimizc.KeyError";
inline constexpr UINT kModifiers = MOD_CONTROL | MOD_ALT | MOD_SHIFT;
inline void NotifyInputChange(const wchar_t* target_class = kTipWindow) {
  HWND w = nullptr;
  const DWORD revision = GetTickCount() | 1u;
  while ((w = FindWindowExW(HWND_MESSAGE, w, target_class, nullptr)))
    PostMessageW(w, kReloadInput, revision, 0);
}

inline void RefreshBroker(UINT message = kRefreshKeys) {
  if (HWND broker = FindWindowW(kBrokerWindow, nullptr))
    PostMessageW(broker, message, 0, 0);
}

// No document or caret is required. Ask the foreground thread's own TIP,
// never the broker's active profile. Zero means unknown or another IME.
struct ForegroundTip {
  HWND window = nullptr;
  DWORD revision = 0;
  bool operator==(const ForegroundTip&) const = default;
};

inline ForegroundTip QueryForegroundTip() {
  HDESK desktop = OpenInputDesktop(0, FALSE, DESKTOP_READOBJECTS);
  if (!desktop) return {};
  wchar_t name[64]{};
  DWORD size = 0;
  const BOOL ok = GetUserObjectInformationW(desktop, UOI_NAME, name, sizeof(name), &size);
  CloseDesktop(desktop);
  if (!ok || _wcsicmp(name, L"Default")) return {};
  HWND foreground = GetForegroundWindow();
  const DWORD tid = GetWindowThreadProcessId(foreground, nullptr);
  if (!tid) return {};
  HWND w = nullptr;
  while ((w = FindWindowExW(HWND_MESSAGE, w, kTipWindow, nullptr))) {
    if (GetWindowThreadProcessId(w, nullptr) != tid) continue;
    DWORD_PTR reply = 0;
    if (SendMessageTimeoutW(w, kQueryTip, 0, 0,
                            SMTO_ABORTIFHUNG | SMTO_BLOCK | SMTO_ERRORONEXIT,
                            50, &reply) && reply && GetForegroundWindow() == foreground)
      return {w, static_cast<DWORD>(reply)};
    return {};
  }
  return {};
}
}  // namespace mimizc
