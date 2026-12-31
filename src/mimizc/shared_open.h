#pragma once

#include <windows.h>
#include <aclapi.h>
#include <sddl.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace mimizc {

// One aligned word shared between x86 and x64. No pointers or key data.
// Upper 32 bits: lifetime tag. Lower 32 bits: 31-bit serial and open bit.
// All-zero is uninitialized. The kernel discards the mapping at last close.
class SharedOpen {
 public:
  SharedOpen() = default;
  SharedOpen(const SharedOpen&) = delete;
  SharedOpen& operator=(const SharedOpen&) = delete;
  ~SharedOpen() {
    if (word_) UnmapViewOfFile(word_);
    if (handle_) CloseHandle(handle_);
  }

  bool Connect(const std::wstring& suffix = L"") {
    if (word_) return true;
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    DWORD size = 0;
    GetTokenInformation(token, TokenLogonSid, nullptr, 0, &size);
    std::vector<BYTE> data(size);
    const BOOL ok = GetTokenInformation(token, TokenLogonSid, data.data(), size, &size);
    CloseHandle(token);
    if (!ok) return false;
    auto* groups = reinterpret_cast<TOKEN_GROUPS*>(data.data());
    if (groups->GroupCount != 1) return false;
    LPWSTR sid = nullptr;
    if (!ConvertSidToStringSidW(groups->Groups[0].Sid, &sid)) return false;
    const std::wstring name = std::wstring(L"Local\\Mimizc.Open.v1.") + sid + suffix;
    // Include READ_CONTROL so clients can validate an existing mapping.
    const std::wstring acl = std::wstring(L"D:P(A;;0x20006;;;") + sid + L")";
    LocalFree(sid);
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            acl.c_str(), SDDL_REVISION_1, &descriptor, nullptr)) return false;
    SECURITY_ATTRIBUTES attr{sizeof(attr), descriptor, FALSE};
    HANDLE mapping = OpenFileMappingW(kAccess, FALSE, name.c_str());
    if (!mapping && GetLastError() == ERROR_FILE_NOT_FOUND) {
      mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, &attr, PAGE_READWRITE,
                                   0, sizeof(LONG64), name.c_str());
      // Another process may have created it with limited access meanwhile.
      if (!mapping && GetLastError() == ERROR_ACCESS_DENIED)
        mapping = OpenFileMappingW(kAccess, FALSE, name.c_str());
    }
    LocalFree(descriptor);
    if (!mapping) return false;
    if (!IsLogonOnly(mapping, groups->Groups[0].Sid)) {
      CloseHandle(mapping);
      return false;
    }
    word_ = static_cast<LONG64*>(MapViewOfFile(
        mapping, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, sizeof(LONG64)));
    // A view alone does not keep the name available to later openers.
    if (word_) handle_ = mapping;
    else CloseHandle(mapping);
    return word_ != nullptr;
  }

  uint64_t Read() const {
    return word_ ? InterlockedCompareExchange64(word_, 0, 0) : 0;
  }

  static std::optional<bool> Value(uint64_t snapshot) {
    if (!snapshot) return std::nullopt;
    return (snapshot & 1) != 0;
  }

  // Initial focus races are resolved by first writer wins.
  uint64_t Publish(bool open, bool initial = false) {
    return Update(open, initial);
  }
  // Recompute against the latest snapshot on each compare/exchange retry.
  uint64_t Toggle() { return Update(std::nullopt, false); }

 private:
  uint64_t Update(std::optional<bool> open, bool initial) {
    if (!word_) return 0;
    uint64_t old = Read();
    for (int attempt = 0; attempt < 16; ++attempt) {
      if (old && initial) return old;
      uint64_t tag = old & 0xffffffff00000000ULL;
      if (!old) {
        FILETIME time;
        GetSystemTimeAsFileTime(&time);
        tag = static_cast<uint64_t>(time.dwLowDateTime | 1u) << 32;
      }
      const uint64_t next = tag | ((static_cast<uint32_t>(old) & ~1u) + 2u) |
                            static_cast<unsigned>(open.value_or(!(old & 1)));
      const uint64_t seen = InterlockedCompareExchange64(word_, next, old);
      if (seen == old) return next;
      old = seen;
    }
    return 0;
  }

  static constexpr DWORD kAccess = FILE_MAP_READ | FILE_MAP_WRITE | READ_CONTROL;

  static bool IsLogonOnly(HANDLE mapping, PSID sid) {
    PSECURITY_DESCRIPTOR security = nullptr;
    PACL acl = nullptr;
    if (GetSecurityInfo(mapping, SE_KERNEL_OBJECT, DACL_SECURITY_INFORMATION,
                        nullptr, nullptr, &acl, nullptr, &security) != ERROR_SUCCESS)
      return false;
    void* raw = nullptr;
    bool valid = false;
    if (acl && acl->AceCount == 1 && GetAce(acl, 0, &raw)) {
      auto* ace = static_cast<ACCESS_ALLOWED_ACE*>(raw);
      valid = ace->Header.AceType == ACCESS_ALLOWED_ACE_TYPE &&
              ace->Mask == kAccess &&
              EqualSid(sid, &ace->SidStart);
    }
    LocalFree(security);
    return valid;
  }

  HANDLE handle_ = nullptr;
  LONG64* word_ = nullptr;
};

}  // namespace mimizc
