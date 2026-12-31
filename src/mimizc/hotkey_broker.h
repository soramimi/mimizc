#pragma once
#include "hotkey.h"
#include "input_control.h"
#include "shared_open.h"

namespace mimizc {
class HotkeySet {
 public:
  HotkeySet() = default;
  HotkeySet(const HotkeySet&) = delete;
  HotkeySet& operator=(const HotkeySet&) = delete;
  ~HotkeySet() { Clear(); }

  void Clear() {
    while (count_) UnregisterHotKey(window_, first_ + --count_);
    target_ = {};
  }
  bool Register(HWND window, ForegroundTip target) {
    Clear();
    failed_key_ = 0;
    if (!target.window) return false;
    window_ = window;
    first_ = first_ >= 0xbff8 ? 1 : first_ + 3;
    for (UINT key : kKeys) {
      if (!RegisterHotKey(window, first_ + count_, kModifiers | MOD_NOREPEAT, key)) {
        const DWORD error = GetLastError();
        failed_key_ = key;
        Clear();
        SetLastError(error);
        return false;
      }
      ++count_;
    }
    target_ = target;
    return true;
  }
  ForegroundTip target() const { return target_; }
  UINT failed_key() const { return failed_key_; }
  uint64_t Handle(SharedOpen& shared, ForegroundTip current, WPARAM id, LPARAM key) {
    if (!count_ || current != target_ || id < first_ || id >= first_ + count_ ||
        LOWORD(key) != kModifiers || HIWORD(key) != kKeys[id - first_]) return 0;
    if (id == first_ + 2) return shared.Toggle();
    return shared.Publish(id == first_);
  }

 private:
  ForegroundTip target_;
  HWND window_ = nullptr;
  UINT first_ = 0;
  UINT count_ = 0;
  UINT failed_key_ = 0;
};

// One owner on the prelauncher's message thread per interactive logon.
class HotkeyBroker {
 public:
  HotkeyBroker() = default;
  HotkeyBroker(const HotkeyBroker&) = delete;
  HotkeyBroker& operator=(const HotkeyBroker&) = delete;
  ~HotkeyBroker() {
    if (hook_) UnhookWinEvent(hook_);
    keys_.Clear();
    if (window_) {
      RemovePropW(window_, kFailedKey);
      RemovePropW(window_, kKeyError);
      DestroyWindow(window_);
    }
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
    RefreshBroker(kReloadKeys);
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
    if (!SetTimer(window_, 1, 2000, nullptr)) return 1;
    Reload(true);
    MSG msg{};
    int status;
    while ((status = GetMessageW(&msg, nullptr, 0, 0)) > 0) {
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
    return status < 0 ? 1 : 0;
  }

 private:
  static void CALLBACK ForegroundChanged(HWINEVENTHOOK, DWORD, HWND, LONG,
                                         LONG, DWORD, DWORD) {
    RefreshBroker();
  }
  void Reload(bool force) {
    const bool enabled = InputControl::FromProfile(profile_).always_switch;
    if (!force && enabled == enabled_) return;
    enabled_ = enabled;
    keys_.Clear();
    failed_ = false;
    RemovePropW(window_, kFailedKey);
    RemovePropW(window_, kKeyError);
    if (hook_) UnhookWinEvent(hook_);
    hook_ = nullptr;
    KillTimer(window_, 2);
    if (!enabled_) return;
    hook_ = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND,
                            nullptr, ForegroundChanged, 0, 0, WINEVENT_OUTOFCONTEXT);
    // The timer also covers missed activation notices and hung clients.
    if (!SetTimer(window_, 2, 250, nullptr)) {
      failed_ = true;
      return;
    }
    Refresh();
  }
  void Refresh() {
    if (!enabled_ || failed_) return;
    const auto tip = QueryForegroundTip();
    if (tip == keys_.target()) return;
    keys_.Clear();
    if (tip.window && !keys_.Register(window_, tip)) {
      const DWORD error = GetLastError();
      failed_ = true;
      SetPropW(window_, kFailedKey, reinterpret_cast<HANDLE>(UINT_PTR(keys_.failed_key())));
      SetPropW(window_, kKeyError, reinterpret_cast<HANDLE>(UINT_PTR(error)));
    }
  }
  void OnHotkey(WPARAM id, LPARAM key) {
    Reload(false);
    if (!enabled_ || failed_) return;
    auto tip = QueryForegroundTip();
    if (tip != keys_.target()) {
      keys_.Clear();
      return;
    }
    const auto snapshot = keys_.Handle(shared_, tip, id, key);
    if (snapshot)
      PostMessageW(tip.window, kApplyOpen, tip.revision, static_cast<DWORD>(snapshot));
  }
  static LRESULT CALLBACK WindowProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
      auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
      SetWindowLongPtrW(w, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
    }
    auto* self = reinterpret_cast<HotkeyBroker*>(GetWindowLongPtrW(w, GWLP_USERDATA));
    if (self && self->window_ == w) {
      if (msg == kReloadKeys || (msg == WM_TIMER && wp == 1)) {
        self->Reload(msg == kReloadKeys);
        return 0;
      }
      if ((msg == WM_TIMER && wp == 2) || msg == kRefreshKeys) {
        self->Refresh();
        return 0;
      }
      if (msg == WM_HOTKEY) {
        self->OnHotkey(wp, lp);
        return 0;
      }
    }
    if (msg == WM_CLOSE || (msg == WM_ENDSESSION && wp)) {
      PostQuitMessage(0);
      return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
  }

  SharedOpen shared_;
  HotkeySet keys_;
  bool enabled_ = false;
  bool failed_ = false;
  HWINEVENTHOOK hook_ = nullptr;
  std::string profile_;
  HANDLE mutex_ = nullptr;
  ATOM atom_ = 0;
  HWND window_ = nullptr;
};
}  // namespace mimizc
