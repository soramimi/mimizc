#pragma once

#include "packet.h"
#include <glib-unix.h>
#include <cstdlib>
#include <functional>

namespace mimizc {
// Only the GLib main loop consumes events. Never retain a stack-allocated
// IbusEngineWrapper or open a second conversion session from the renderer.
class Channel {
 public:
  Channel() {
    char dir[] = "/tmp/mimizc-XXXXXX";
    if (!mkdtemp(dir)) return;
    directory = dir;
    fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) return;
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    std::strcpy(addr.sun_path, (directory + "/input").c_str());
    if (bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr))) return;
    path = addr.sun_path;
    source = g_unix_fd_add(fd, G_IO_IN, [](gint socket, GIOCondition, gpointer data) -> gboolean {
      Packet p{};
      if (recv(socket, &p, sizeof(p), MSG_TRUNC) == sizeof(p))
        static_cast<Channel*>(data)->Receive(p);
      return G_SOURCE_CONTINUE;
    }, this);
  }
  Channel(const Channel&) = delete;
  Channel& operator=(const Channel&) = delete;
  ~Channel() {
    Cancel();
    if (source) g_source_remove(source);
    if (fd >= 0) close(fd);
    if (!path.empty()) unlink(path.c_str());
    if (!directory.empty()) rmdir(directory.c_str());
  }
  const std::string& Path() const { return path; }
  void Cancel() {
    if (timeout) g_source_remove(timeout);
    timeout = 0;
    handler = {};
  }
  uint64_t Begin(std::function<void(Packet)> action) {
    Cancel();
    handler = std::move(action);
    Arm(1500);
    return ++generation;
  }

 private:
  void Arm(unsigned ms) {
    if (timeout) g_source_remove(timeout);
    timeout = g_timeout_add(ms, [](gpointer data) -> gboolean {
      auto* self = static_cast<Channel*>(data);
      self->timeout = 0;
      self->Receive({self->generation, Packet::Fallback, 0});
      return G_SOURCE_REMOVE;
    }, this);
  }
  void Receive(Packet p) {
    if (!handler || generation != p.generation) return;
    if (p.kind == Packet::Shown || p.kind == Packet::Alive) {
      Arm(2500);
    } else if (p.kind == Packet::Select || p.kind == Packet::Fallback) {
      auto callback = handler;
      Cancel();
      callback(p);
    }
  }
  int fd = -1;
  guint source = 0, timeout = 0;
  uint64_t generation = 0;
  std::string directory, path;
  std::function<void(Packet)> handler;
};
}  // namespace mimizc
