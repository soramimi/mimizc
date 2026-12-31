#include "mimizc/hotkey_broker.h"
#include <cassert>
#include <cstdlib>

int main(int argc, char** argv) {
  using namespace mimizc;
  SharedOpen shared;
  assert(shared.Connect(L".test.hotkey." + std::to_wstring(GetCurrentProcessId())));
  // A thread registration requires no visible window. Supply a stand-in
  // identity; no messages are sent to that window and no keys are injected.
  ForegroundTip tip{GetDesktopWindow(), 1};
  HotkeySet keys;
  if (argc == 2 && std::string_view(argv[1]) == "--abandon") {
    HWND window = CreateWindowW(L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE,
                                nullptr, GetModuleHandleW(nullptr), nullptr);
    assert(window && keys.Register(window, tip));
    // Simulate loss of the message thread without running the RAII cleanup.
    std::_Exit(0);
  }
  assert(!keys.Register(nullptr, {}));
  assert(keys.Register(nullptr, tip));
  const LPARAM toggle = MAKELPARAM(kModifiers, 'J');
  assert(!keys.Handle(shared, {}, 5, toggle));
  assert(!keys.Handle(shared, {tip.window, 2}, 5, toggle));
  assert(!keys.Handle(shared, tip, 5, MAKELPARAM(0, 'J')));
  assert(!shared.Read());
  assert(keys.Handle(shared, tip, 5, toggle));
  assert(SharedOpen::Value(shared.Read()) == true);
  assert(keys.Handle(shared, tip, 5, toggle));
  assert(SharedOpen::Value(shared.Read()) == false);
  assert(keys.Handle(shared, tip, 3, MAKELPARAM(kModifiers, 'I')));
  assert(SharedOpen::Value(shared.Read()) == true);
  assert(keys.Handle(shared, tip, 4, MAKELPARAM(kModifiers, 'O')));
  assert(SharedOpen::Value(shared.Read()) == false);
  assert(static_cast<DWORD>(shared.Read()) == 8);
  keys.Clear();
  assert(!keys.Handle(shared, tip, 5, toggle));
  assert(keys.Register(nullptr, tip));
  assert(!keys.Handle(shared, tip, 5, toggle));
  keys.Clear();
  // Conflict on the second key must also release the first one.
  assert(RegisterHotKey(nullptr, 100, kModifiers, 'O'));
  assert(!keys.Register(nullptr, tip));
  assert(GetLastError() == ERROR_HOTKEY_ALREADY_REGISTERED);
  assert(keys.failed_key() == 'O');
  assert(RegisterHotKey(nullptr, 101, kModifiers, 'I'));
  assert(UnregisterHotKey(nullptr, 101));
  assert(UnregisterHotKey(nullptr, 100));
  assert(keys.Register(nullptr, tip, {0, 0, 'X'}));
  assert(!keys.Register(nullptr, tip, {'A', 'A', 0}));
  assert(!keys.Register(nullptr, tip, {0, 'A', 0}));
  assert(keys.Register(nullptr, tip, {'A', 'B', 0}));
  keys.Clear();
  assert(keys.Register(nullptr, tip));
}
