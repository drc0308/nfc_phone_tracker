#include "hal/gpio.h"

#include <fcntl.h>
#include <linux/gpio.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstring>
#include <string>
#include <system_error>

namespace nfc_phone_tracker::hal {
namespace {

[[noreturn]] void ThrowErrno(const std::string& what) {
  throw std::system_error(errno, std::generic_category(), what);
}

void CopyLabel(char (&dst)[32], const std::string& string_id) {
  std::strncpy(dst, string_id.c_str(), sizeof(dst) - 1);
  dst[sizeof(dst) - 1] = '\0';
}

UniqueFd OpenChip(const std::string& bus_name) {
  UniqueFd fd(::open(bus_name.c_str(), O_RDWR | O_CLOEXEC));
  if (!fd.valid()) {
    ThrowErrno("open " + bus_name);
  }
  return fd;
}

}  // namespace

LinuxOutputLine::LinuxOutputLine(const std::string& bus_name, int pin_number,
                                 bool starting_state,
                                 const std::string& string_id) {
  UniqueFd chip_fd = OpenChip(bus_name);

  gpiohandle_request req{};
  req.lineoffsets[0] = static_cast<__u32>(pin_number);
  req.lines = 1;
  req.flags = GPIOHANDLE_REQUEST_OUTPUT;
  req.default_values[0] = starting_state ? 1 : 0;
  CopyLabel(req.consumer_label, string_id);

  if (::ioctl(chip_fd.get(), GPIO_GET_LINEHANDLE_IOCTL, &req) < 0) {
    ThrowErrno("request output line " + std::to_string(pin_number) + " on " +
               bus_name);
  }
  m_Fd = UniqueFd(req.fd);
}

void LinuxOutputLine::Set(bool high) {
  gpiohandle_data data{};
  data.values[0] = high ? 1 : 0;
  if (::ioctl(m_Fd.get(), GPIOHANDLE_SET_LINE_VALUES_IOCTL, &data) < 0) {
    ThrowErrno("GPIOHANDLE_SET_LINE_VALUES_IOCTL");
  }
}

LinuxIrqLine::LinuxIrqLine(const std::string& bus_name, int pin_number,
                           const std::string& string_id) {
  UniqueFd chip_fd = OpenChip(bus_name);

  gpioevent_request req{};
  req.lineoffset = static_cast<__u32>(pin_number);
  req.handleflags = GPIOHANDLE_REQUEST_INPUT;
  req.eventflags = GPIOEVENT_REQUEST_RISING_EDGE;
  CopyLabel(req.consumer_label, string_id);

  if (::ioctl(chip_fd.get(), GPIO_GET_LINEEVENT_IOCTL, &req) < 0) {
    ThrowErrno("request IRQ line " + std::to_string(pin_number) + " on " +
               bus_name);
  }
  m_Fd = UniqueFd(req.fd);

  // Non-blocking so ClearEvents() never sleeps.
  int flags = ::fcntl(m_Fd.get(), F_GETFL);
  if (flags < 0 || ::fcntl(m_Fd.get(), F_SETFL, flags | O_NONBLOCK) < 0) {
    ThrowErrno("fcntl O_NONBLOCK on IRQ line");
  }
}

bool LinuxIrqLine::Level() {
  gpiohandle_data data{};
  if (::ioctl(m_Fd.get(), GPIOHANDLE_GET_LINE_VALUES_IOCTL, &data) < 0) {
    ThrowErrno("GPIOHANDLE_GET_LINE_VALUES_IOCTL");
  }
  return data.values[0] != 0;
}

bool LinuxIrqLine::WaitHigh(std::chrono::milliseconds timeout) {
  auto deadline = std::chrono::steady_clock::now() + timeout;
  // An edge can be left over from a packet already read, so check the level
  // after each wake-up rather than trusting the edge.
  while (!Level()) {
    auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
        deadline - std::chrono::steady_clock::now());
    if (left.count() <= 0) {
      return false;
    }
    pollfd p{m_Fd.get(), POLLIN | POLLPRI, 0};
    int n = ::poll(&p, 1, static_cast<int>(left.count()));
    if (n < 0 && errno != EINTR) {
      ThrowErrno("poll IRQ line");
    }
    if (n > 0) {
      ClearEvents();
    }
  }
  return true;
}

void LinuxIrqLine::ClearEvents() {
  gpioevent_data event{};
  while (true) {
    ssize_t n = ::read(m_Fd.get(), &event, sizeof(event));
    if (n == static_cast<ssize_t>(sizeof(event))) {
      continue;
    }
    if (n < 0 && errno == EINTR) {
      continue;
    }
    if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
      return;
    }
    if (n < 0) {
      ThrowErrno("read IRQ events");
    }
    return;
  }
}

}  // namespace nfc_phone_tracker::hal
