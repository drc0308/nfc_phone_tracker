#ifndef NFC_PHONE_TRACKER_HAL_UNIQUE_FD_H_
#define NFC_PHONE_TRACKER_HAL_UNIQUE_FD_H_

#include <unistd.h>

#include <utility>

namespace nfc_phone_tracker::hal {

// Owns a POSIX file descriptor and closes it on destruction.
class UniqueFd {
 public:
  UniqueFd() = default;
  explicit UniqueFd(int fd) : m_Fd(fd) {}

  UniqueFd(const UniqueFd&) = delete;
  UniqueFd& operator=(const UniqueFd&) = delete;

  UniqueFd(UniqueFd&& other) noexcept : m_Fd(std::exchange(other.m_Fd, -1)) {}
  UniqueFd& operator=(UniqueFd&& other) noexcept {
    if (this != &other) {
      Reset();
      m_Fd = std::exchange(other.m_Fd, -1);
    }
    return *this;
  }

  ~UniqueFd() {
    Reset();
  }

  int get() const {
    return m_Fd;
  }
  bool valid() const {
    return m_Fd >= 0;
  }

  // Closes the descriptor, if any.
  void Reset() {
    if (m_Fd >= 0) {
      ::close(m_Fd);
    }
    m_Fd = -1;
  }

 private:
  int m_Fd = -1;
};

}  // namespace nfc_phone_tracker::hal

#endif  // NFC_PHONE_TRACKER_HAL_UNIQUE_FD_H_
