#ifndef NFC_PHONE_TRACKER_HAL_GPIO_H_
#define NFC_PHONE_TRACKER_HAL_GPIO_H_

#include <chrono>
#include <string>

#include "hal/unique_fd.h"

namespace nfc_phone_tracker::hal {

// Interfaces so tests can substitute the emulators in hal/test/.
// All methods throw std::system_error.

// GPIO output (VEN, DWL_REQ).
class OutputLine {
 public:
  virtual ~OutputLine() = default;

  virtual void Set(bool high) = 0;
};

// IRQ input. Level-signalled: stays high while packets are queued, so after
// a rising edge wakes poll(), read until Level() is false.
class IrqLine {
 public:
  virtual ~IrqLine() = default;

  // Readable (POLLIN|POLLPRI) after a rising edge. Do not close.
  virtual int fd() const = 0;

  virtual bool Level() = 0;

  // Waits up to `timeout` for the line to be high; returns at once if it
  // already is. Returns false on timeout. For waiting on IRQ alone; an event
  // loop waiting on several sources polls fd() instead.
  virtual bool WaitHigh(std::chrono::milliseconds timeout) = 0;

  // Discards queued edge events.
  virtual void ClearEvents() = 0;
};

// Linux implementations: GPIO character device ABI v1 (kernel 5.4 has no v2).
// `string_id` is the owner name shown by `gpioinfo`. Constructors throw
// std::system_error (e.g. EACCES, EBUSY).

class LinuxOutputLine : public OutputLine {
 public:
  // The line starts high if `starting_state` is true, with no glitch.
  LinuxOutputLine(const std::string& bus_name, int pin_number,
                  bool starting_state, const std::string& string_id);

  LinuxOutputLine(const LinuxOutputLine&) = delete;
  LinuxOutputLine& operator=(const LinuxOutputLine&) = delete;
  LinuxOutputLine(LinuxOutputLine&&) = default;
  LinuxOutputLine& operator=(LinuxOutputLine&&) = default;

  void Set(bool high) override;

 private:
  UniqueFd m_Fd;
};

class LinuxIrqLine : public IrqLine {
 public:
  LinuxIrqLine(const std::string& bus_name, int pin_number,
               const std::string& string_id);

  LinuxIrqLine(const LinuxIrqLine&) = delete;
  LinuxIrqLine& operator=(const LinuxIrqLine&) = delete;
  LinuxIrqLine(LinuxIrqLine&&) = default;
  LinuxIrqLine& operator=(LinuxIrqLine&&) = default;

  int fd() const override {
    return m_Fd.get();
  }
  bool Level() override;
  bool WaitHigh(std::chrono::milliseconds timeout) override;
  void ClearEvents() override;

 private:
  UniqueFd m_Fd;
};

}  // namespace nfc_phone_tracker::hal

#endif  // NFC_PHONE_TRACKER_HAL_GPIO_H_
