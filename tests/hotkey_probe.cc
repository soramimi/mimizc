// Run without arguments for a registration probe, or pass a duration in
// seconds to count real WM_HOTKEY messages. Never inject input.
#include <windows.h>
#include <cstdio>
#include <cstdlib>

int main(int argc, char** argv) {
  const int seconds = argc > 1 ? atoi(argv[1]) : 0;
  if (seconds < 0 || seconds > 60) return 1;
  constexpr UINT mods = MOD_CONTROL | MOD_ALT | MOD_SHIFT;
  struct Key {
    const char* action;
    UINT vk, modifiers;
    bool active = false;
    int count = 0;
  } keys[] = {
      {"toggle/JIS", VK_OEM_3, 0}, {"toggle/Kanji", VK_KANJI, 0},
      {"on/convert", VK_CONVERT, 0}, {"off/nonconvert", VK_NONCONVERT, 0},
      {"on/IME", VK_IME_ON, 0}, {"off/IME", VK_IME_OFF, 0},
      {"on/I", 'I', mods}, {"off/O", 'O', mods}, {"toggle/J", 'J', mods}};
  printf("keyboard type=%d subtype=%d\n", GetKeyboardType(0), GetKeyboardType(1));
  int id = 0;
  for (auto& k : keys) {
    k.active = RegisterHotKey(nullptr, ++id, k.modifiers | MOD_NOREPEAT, k.vk);
    const DWORD error = k.active ? 0 : GetLastError();
    DWORD duplicate = 0;
    if (k.active) {
      if (RegisterHotKey(nullptr, 100, k.modifiers | MOD_NOREPEAT, k.vk))
        UnregisterHotKey(nullptr, 100);
      else duplicate = GetLastError();
    }
    printf("%s vk=%02x error=%lu conflict=%lu\n", k.action, k.vk, error, duplicate);
  }
  const auto until = GetTickCount64() + 1000 * seconds;
  while (GetTickCount64() < until) {
    MSG msg;
    while (PeekMessageW(&msg, nullptr, WM_HOTKEY, WM_HOTKEY, PM_REMOVE)) {
      if (msg.wParam > 0 && msg.wParam <= ARRAYSIZE(keys))
        ++keys[msg.wParam - 1].count;
    }
    MsgWaitForMultipleObjects(0, nullptr, FALSE, 50, QS_HOTKEY);
  }
  id = 0;
  for (auto& k : keys) {
    ++id;
    if (k.active) UnregisterHotKey(nullptr, id);
    if (seconds) printf("%s received=%d\n", k.action, k.count);
  }
}
