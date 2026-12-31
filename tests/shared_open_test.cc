#include "mimizc/shared_open.h"
#include "mimizc/input_control.h"
#include <cassert>
#include <iostream>

// An existing name with the wrong ACL must not be trusted, even when this
// process can open the object. Only disposable test names are used here.
void CheckFallback(const std::wstring& suffix) {
  HANDLE token = nullptr;
  assert(OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token));
  DWORD length = 0;
  GetTokenInformation(token, TokenLogonSid, nullptr, 0, &length);
  std::vector<BYTE> buffer(length);
  assert(GetTokenInformation(token, TokenLogonSid, buffer.data(), length, &length));
  CloseHandle(token);
  LPWSTR sid = nullptr;
  assert(ConvertSidToStringSidW(
      reinterpret_cast<TOKEN_GROUPS*>(buffer.data())->Groups[0].Sid, &sid));
  const std::wstring name = std::wstring(L"Local\\Mimizc.Open.v1.") + sid + suffix;
  LocalFree(sid);
  HANDLE other = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE,
                                    0, 8, name.c_str());
  assert(other && GetLastError() != ERROR_ALREADY_EXISTS);
  mimizc::SharedOpen state;
  assert(!state.Connect(suffix));
  assert(!state.Read() && !state.Publish(true));
  CloseHandle(other);
  assert(state.Connect(suffix) && !state.Read());
}

int wmain(int argc, wchar_t** argv) {
  using mimizc::SharedOpen;
  if (argc != 3) return 1;
  const std::wstring suffix = std::wstring(L".test.") + argv[1];
  const std::wstring mode = argv[2];
  if (mode == L"fallback") {
    CheckFallback(suffix);
    return 0;
  }
  SharedOpen state;
  if (!state.Connect(suffix)) return 2;
  if (mode == L"manual") {
    mimizc::ManualOpen a, b;
    SharedOpen* local = nullptr;
    assert(a.Remember(local, false, true));
    assert(a.Remember(local, true, true) && a.Desired(local) == false);
    assert(!b.Desired(local) && !state.Read());
    SharedOpen peer;
    assert(peer.Connect(suffix));
    assert(a.Remember(&state, true));
    assert(b.Desired(&peer) == true);
    assert(b.Remember(&peer, false));
    assert(a.Desired(&state) == false);
    return 0;
  }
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
