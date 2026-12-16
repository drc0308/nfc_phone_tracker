#include "hal/socket.h"

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <stdexcept>
#include <string>
#include <system_error>

namespace nfc_phone_tracker::hal {
namespace {

constexpr int kBacklog = 8;

// Helper function so I don't lose the error numbers
[[noreturn]] void ThrowErrno(const std::string& what) {
  throw std::system_error(errno, std::generic_category(), what);
}

}  // namespace

Socket::Socket(const std::string& socket_name)
    : m_SocketName(socket_name),
      m_Fd(::socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0)) {
  if (!m_Fd.valid()) {
    ThrowErrno("socket " + m_SocketName);
  }

  sockaddr_un addr{};
  addr.sun_family = AF_UNIX;
  if (m_SocketName.size() >= sizeof(addr.sun_path)) {
    throw std::invalid_argument("Socket: path too long: " + m_SocketName);
  }
  std::strncpy(addr.sun_path, m_SocketName.c_str(), sizeof(addr.sun_path) - 1);

  // Note to self, since my C in C++ is a bit rusty 
  // :: is the proper way to properly call a "global function" with this name
  // prevents any namespace collision if we ever wrote any of our own functions
  // with this name
  // A file left by an earlier run would make bind fail with EADDRINUSE.
  if (::unlink(m_SocketName.c_str()) < 0 && errno != ENOENT) {
    ThrowErrno("unlink " + m_SocketName);
  }
  if (::bind(m_Fd.get(), reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) <
      0) {
    ThrowErrno("bind " + m_SocketName);
  }
  if (::listen(m_Fd.get(), kBacklog) < 0) {
    ThrowErrno("listen " + m_SocketName);
  }
}

Socket::~Socket() {
  ::unlink(m_SocketName.c_str());
}

bool Socket::WriteStringToSocket(const std::string& message) {
  UniqueFd client(
      ::accept4(m_Fd.get(), nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC));
  if (!client.valid()) {
    // Nobody is waiting, or the client left before we got to it.
    if (errno == EAGAIN || errno == EINTR || errno == ECONNABORTED) {
      return false;
    }
    ThrowErrno("accept " + m_SocketName);
  }

  // Add a new line, to help distinguish empty vs no send on the client side
  // Otherwise clients will not know if the socket is dead vs no tag
  const std::string socket_message = message + "\n";
  auto bytes_sent =
      ::send(client.get(), socket_message.data(), socket_message.size(), MSG_NOSIGNAL);

  if (bytes_sent != socket_message.size()){
    return false;
  } 
  return true;
}

}  // namespace nfc_phone_tracker::hal
