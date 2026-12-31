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
    while (count_) {
      --count_;
      if (keys_[count_]) UnregisterHotKey(window_, first_ + count_);
    }
    target_ = {};
  }
  bool Register(HWND window, ForegroundTip target,
                std::array<char, 3> keys = {'I', 'O', 'J'}) {
    Clear();
    failed_key_ = 0;
    InputControl check{true, false, true, false, keys};
    if (!target.window || !check.Valid()) return false;
    keys_ = keys;
    window_ = window;
    first_ = first_ >= 0xbff8 ? 1 : first_ + 3;
    for (UINT key : keys_) {
      if (key && !RegisterHotKey(window, first_ + count_, kModifiers | MOD_NOREPEAT, key)) {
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
        LOWORD(key) != kModifiers || !keys_[id - first_] ||
        HIWORD(key) != keys_[id - first_]) return 0;
    if (id == first_ + 2) return shared.Toggle();
    return shared.Publish(id == first_);
  }

 private:
  ForegroundTip target_;
  HWND window_ = nullptr;
  UINT first_ = 0;
  UINT count_ = 0;
  UINT failed_key_ = 0;
  std::array<char, 3> keys_{};
};

// One owner on the prelauncher's message thread per interactive logon.
class HotkeyBroker {
 public:
  HotkeyBroker() = default;
  HotkeyBroker(const HotkeyBroker&) = delete;
  HotkeyBroker& operator=(const HotkeyBroker&) = delete;
  ~HotkeyBroker() {
    if (indicator_) DestroyWindow(indicator_);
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
    const auto next = InputControl::FromProfile(profile_);
    if (!force && next == config_) return;
    config_ = next;
    enabled_ = config_.always_switch;
    if (!enabled_) previous_ = {};
    fallback_ = false;
    if (indicator_) ShowWindow(indicator_, SW_HIDE);
    RemovePropW(window_, kRegistered);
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
  void Register(ForegroundTip tip) {
    RemovePropW(window_, kRegistered);
    if (keys_.Register(window_, tip, fallback_ ? previous_.keys : config_.keys)) {
      if (!fallback_) previous_ = config_;
      SetPropW(window_, kRegistered, reinterpret_cast<HANDLE>(1));
      return;
    }
    const DWORD error = GetLastError();
    SetPropW(window_, kFailedKey, reinterpret_cast<HANDLE>(UINT_PTR(keys_.failed_key())));
    SetPropW(window_, kKeyError, reinterpret_cast<HANDLE>(UINT_PTR(error)));
    // A competing program may have taken a shortcut since the dialog's trial.
    if (!fallback_ && previous_.always_switch && previous_.keys != config_.keys &&
        keys_.Register(window_, tip, previous_.keys)) {
      fallback_ = true;
      SetPropW(window_, kRegistered, reinterpret_cast<HANDLE>(1));
    } else {
      failed_ = true;
    }
  }
  LRESULT Trial(WPARAM packed) {
    InputControl test{true, false, true};
    for (auto& key : test.keys) {
      key = static_cast<char>(packed & 255);
      packed >>= 8;
    }
    if (!test.Valid()) return -1;
    const auto previous = keys_.target();
    const bool ok = keys_.Register(window_, {window_, 1}, test.keys);
    const auto failed = keys_.failed_key();
    keys_.Clear();
    if (previous.window && QueryForegroundTip() == previous) Register(previous);
    else RemovePropW(window_, kRegistered);
    return ok ? 0 : failed;
  }
  void Refresh() {
    if (!enabled_ || failed_) return;
    const auto tip = QueryForegroundTip();
    if (tip == keys_.target()) return;
    keys_.Clear();
    RemovePropW(window_, kRegistered);
    if (tip.window) Register(tip);
  }
  void Indicate(bool open) {
    if (!config_.show_indicator) return;
    if (!indicator_)
      indicator_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT,
          L"STATIC", L"", WS_POPUP | WS_BORDER | SS_CENTER | SS_CENTERIMAGE,
          0, 0, 0, 0, window_, nullptr, GetModuleHandleW(nullptr), nullptr);
    MONITORINFO info{sizeof(info)};
    if (!indicator_ || !GetMonitorInfoW(MonitorFromWindow(GetForegroundWindow(),
                                    MONITOR_DEFAULTTONEAREST), &info)) return;
    SetWindowTextW(indicator_, open ? L"次の入力：オン" : L"次の入力：オフ");
    const auto r = info.rcWork;
    if (SetTimer(window_, 3, 900, nullptr))
      SetWindowPos(indicator_, HWND_TOPMOST, r.right - 216, r.bottom - 72,
                   192, 48, SWP_NOACTIVATE | SWP_SHOWWINDOW);
  }
  void OnHotkey(WPARAM id, LPARAM key) {
    if (!enabled_ || failed_) return;
    auto tip = QueryForegroundTip();
    if (tip != keys_.target()) {
      keys_.Clear();
      RemovePropW(window_, kRegistered);
      return;
    }
    const auto snapshot = keys_.Handle(shared_, tip, id, key);
    if (snapshot) {
      PostMessageW(tip.window, kApplyOpen, tip.revision, static_cast<DWORD>(snapshot));
      Indicate(snapshot & 1);
    }
  }
  static LRESULT CALLBACK WindowProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
      auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
      SetWindowLongPtrW(w, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
    }
    auto* self = reinterpret_cast<HotkeyBroker*>(GetWindowLongPtrW(w, GWLP_USERDATA));
    if (self && self->window_ == w) {
      if (msg == kTrialKeys) return self->Trial(wp);
      if (msg == WM_TIMER && wp == 3) {
        KillTimer(w, 3);
        if (self->indicator_) ShowWindow(self->indicator_, SW_HIDE);
        return 0;
      }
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
  InputControl config_;
  InputControl previous_;
  bool fallback_ = false;
  HWND indicator_ = nullptr;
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
