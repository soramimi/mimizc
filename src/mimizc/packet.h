#pragma once

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <cstdint>
#include <cstring>
#include <string>

namespace mimizc {
struct Packet {
  enum Kind : int32_t { Shown, Select, Fallback, Alive };
  uint64_t generation;
  Kind kind;
  int32_t id;
};

inline bool Reply(const std::string& path, Packet packet) {
  sockaddr_un addr{};
  if (!path.starts_with("/tmp/mimizc-") || !path.ends_with("/input") ||
      path.size() >= sizeof(addr.sun_path) || path.find('/', 5) != path.size()-6 ||
      path.find('\0') != std::string::npos) return false;
  addr.sun_family = AF_UNIX;
  std::memcpy(addr.sun_path, path.c_str(), path.size()+1);
  int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
  if (fd < 0) return false;
  auto size = sendto(fd, &packet, sizeof(packet), 0,
                     reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
  close(fd);
  return size == sizeof(packet);
}
}  // namespace mimizc
