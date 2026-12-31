// cl /EHsc /std:c++20 tests/manual_ime.cc user32.lib imm32.lib
#include <windows.h>
#include <imm.h>
#include <cstdio>

namespace {
HWND target, status;
int requested = -1, result = -1, immediate = -1, later = -1;

int Read() {
  HIMC imc = ImmGetContext(target);
  if (!imc) return -1;
  int open = !!ImmGetOpenStatus(imc);
  ImmReleaseContext(target, imc);
  return open;
}

void Request(HWND window, bool open) {
  requested = open;
  HIMC imc = ImmGetContext(target);
  result = imc ? !!ImmSetOpenStatus(imc, open) : -1;
  if (imc) ImmReleaseContext(target, imc);
  immediate = Read();
  later = -1;
  SetTimer(window, 2, 300, nullptr);
}

LRESULT CALLBACK Window(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_CREATE) {
    auto add = [w](LPCWSTR type, LPCWSTR label, int id, int x, int y, int width,
                   DWORD style = 0) {
      return CreateWindowW(type, label, WS_CHILD | WS_VISIBLE | style,
          x, y, width, 30, w, reinterpret_cast<HMENU>(INT_PTR(id)),
          GetModuleHandleW(nullptr), nullptr);
    };
    for (int i = 0; i < 4; ++i) {
      const wchar_t* labels[] = {L"Normal", L"Focus ON", L"Focus OFF", L"Password"};
      add(L"STATIC", labels[i], 0, 10, 10 + i * 40, 120);
      add(L"EDIT", L"", 10 + i, 140, 10 + i * 40, 480,
          WS_BORDER | ES_AUTOHSCROLL | (i == 3 ? ES_PASSWORD : 0));
    }
    add(L"BUTTON", L"Request ON", 20, 10, 175, 160);
    add(L"BUTTON", L"Request OFF", 21, 180, 175, 160);
    status = add(L"STATIC", L"", 0, 10, 220, 700);
    target = GetDlgItem(w, 10);
    SetTimer(w, 1, 100, nullptr);
    return 0;
  }
  if (msg == WM_COMMAND) {
    int id = LOWORD(wp);
    if (HIWORD(wp) == EN_SETFOCUS) {
      target = reinterpret_cast<HWND>(lp);
      KillTimer(w, 2);
      requested = result = immediate = later = -1;
      if (id == 11 || id == 12) Request(w, id == 11);
    } else if (id == 20 || id == 21) {
      SetFocus(target);
      Request(w, id == 20);
    }
    return 0;
  }
  if (msg == WM_TIMER) {
    if (wp == 2) {
      KillTimer(w, 2);
      later = Read();
    }
    wchar_t text[256];
    int state = static_cast<int>(INT_PTR(GetPropW(w, L"Mimizc.Probe")));
    swprintf_s(text, L"Request %d  API %d  Immediate %d  300ms %d  Now %d  Desired %d  Effective %d",
        requested, result, immediate, later, Read(), (state & 3) - 1, (state >> 2) - 1);
    SetWindowTextW(status, text);
    return 0;
  }
  if (msg == WM_DESTROY) {
    RemovePropW(w, L"Mimizc.Probe");
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProcW(w, msg, wp, lp);
}
}  // namespace

int main() {
  WNDCLASSW wc{};
  wc.lpfnWndProc = Window;
  wc.lpszClassName = L"MimizcManualProbe";
  wc.hInstance = GetModuleHandleW(nullptr);
  wc.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
  if (!RegisterClassW(&wc)) return 1;
  HWND w = CreateWindowW(wc.lpszClassName, L"Mimizc IMM32 (-1 = unknown)",
      WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT,
      760, 320, nullptr, nullptr, wc.hInstance, nullptr);
  if (!w) return 1;
  SetFocus(target);
  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
}
