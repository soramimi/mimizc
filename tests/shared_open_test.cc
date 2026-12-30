#include "mimizc/shared_open.h"
#include <cassert>
#include <iostream>

int wmain(int argc, wchar_t** argv) {
  using mimizc::SharedOpen;
  if (argc != 3) return 1;
  const std::wstring suffix = std::wstring(L".test.") + argv[1];
  const std::wstring mode = argv[2];
  SharedOpen state;
  if (!state.Connect(suffix)) return 2;
  if (mode == L"hold") {
    assert(!state.Read());
    assert(state.Publish(true, true));
    std::cout << "ready" << std::endl;
    std::string line;
    std::getline(std::cin, line);
    assert(SharedOpen::Value(state.Read()) == false);
    assert((static_cast<uint32_t>(state.Read()) >> 1) == 20002);
  } else if (mode == L"owner") {
    assert(state.Publish(true, true));
    std::cout << "ready" << std::endl;
    std::string line;
    std::getline(std::cin, line);
  } else if (mode == L"survivor") {
    const auto snapshot = state.Read();
    assert(SharedOpen::Value(snapshot) == true);
    std::cout << "ready" << std::endl;
    std::string line;
    std::getline(std::cin, line);
    assert(state.Read() == snapshot);
    assert(state.Publish(false));
    assert(SharedOpen::Value(state.Read()) == false);
  } else if (mode == L"write") {
    for (int i = 0; i < 10000; ++i)
      if (!state.Publish(i % 2 == 0)) return 3;
  } else if (mode == L"check") {
    assert(SharedOpen::Value(state.Publish(false, true)) == true);
    assert(state.Publish(false));
  } else if (mode == L"empty") {
    assert(!state.Read());
  } else {
    return 4;
  }
}
