#pragma once
#include "hotkey.h"
#include "input_control.h"
#include "shared_open.h"

namespace mimizc {
// One owner on the prelauncher's message thread per interactive logon.
class HotkeyBroker {
 public:
  HotkeyBroker() = default;
  HotkeyBroker(const HotkeyBroker&) = delete;
  HotkeyBroker& operator=(const HotkeyBroker&) = delete;
  ~HotkeyBroker() {
    if (window_) DestroyWindow(window_);
    if (atom_) UnregisterClassW(kBrokerWindow, GetModuleHandleW(nullptr));
    if (mutex_) CloseHandle(mutex_);
  }

  bool Acquire() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    TOKEN_STATISTICS stats{};
    DWORD bytes = 0;
    BOOL ok = GetTokenInformation(token, TokenStatistics, &stats, sizeof(stats), &bytes);
    CloseHandle(token);
    if (!ok) return false;
    wchar_t name[96];
    swprintf_s(name, L"Local\\Mimizc.Broker.%08lx.%08lx",
               static_cast<DWORD>(stats.AuthenticationId.HighPart),
               stats.AuthenticationId.LowPart);
    mutex_ = CreateMutexW(nullptr, FALSE, name);
    if (!mutex_) return false;
    if (GetLastError() != ERROR_ALREADY_EXISTS) return true;
    CloseHandle(mutex_);
    mutex_ = nullptr;
    RefreshBroker();
    return false;
  }

  int Run(const std::string& profile) {
    if (!mutex_ || !shared_.Connect()) return 1;
    profile_ = profile;
    WNDCLASSW wc{};
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = kBrokerWindow;
    wc.lpfnWndProc = WindowProc;
    atom_ = RegisterClassW(&wc);
    if (!atom_) return 1;
    // Hidden top-level window also receives logoff and shutdown messages.
    window_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        kBrokerWindow, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, wc.hInstance, this);
    if (!window_) return 1;
    MSG msg{};
    int status;
    while ((status = GetMessageW(&msg, nullptr, 0, 0)) > 0) {
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
    return status < 0 ? 1 : 0;
  }

 private:
  static LRESULT CALLBACK WindowProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
      auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
      SetWindowLongPtrW(w, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
    }
    if (msg == WM_CLOSE || (msg == WM_ENDSESSION && wp)) {
      PostQuitMessage(0);
      return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
  }

  SharedOpen shared_;
  std::string profile_;
  HANDLE mutex_ = nullptr;
  ATOM atom_ = 0;
  HWND window_ = nullptr;
};
}  // namespace mimizc
