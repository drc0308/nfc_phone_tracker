#ifndef NFC_PHONE_TRACKER_HAL_SOCKET_H_
#define NFC_PHONE_TRACKER_HAL_SOCKET_H_

#include <string>

#include "hal/unique_fd.h"

namespace nfc_phone_tracker::hal {

/**
 * @brief Unix stream socket that sends a string to each client that connects.
 */
class Socket {
 public:
  /**
   * @brief Creates the socket file and starts listening.
   * @param socket_name Path of the socket file; an existing one is replaced.
   * @throws std::invalid_argument if the path is too long.
   * @throws std::system_error if a socket call fails.
   */
  explicit Socket(const std::string& socket_name);

  Socket(const Socket&) = delete;
  Socket& operator=(const Socket&) = delete;
  Socket(Socket&&) = delete;
  Socket& operator=(Socket&&) = delete;

  /**
   * @brief Closes the socket and removes its file.
   */
  ~Socket();

  /**
   * @brief Sends message to one waiting client, then disconnects it.
   * @param message Text to send; a newline is added.
   * @return true if a client got it, false if none was waiting.
   * @throws std::system_error if accepting a client fails.
   * @note Never blocks, so it can be called every loop.
   */
  bool WriteStringToSocket(const std::string& message);

 private:
  std::string m_SocketName;
  UniqueFd m_Fd;
};

}  // namespace nfc_phone_tracker::hal

#endif  // NFC_PHONE_TRACKER_HAL_SOCKET_H_
