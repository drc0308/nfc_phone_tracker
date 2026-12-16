#ifndef NFC_PHONE_TRACKER_HAL_SPI_H_
#define NFC_PHONE_TRACKER_HAL_SPI_H_

#include <cstdint>
#include <string>
#include <vector>

#include "hal/unique_fd.h"

namespace nfc_phone_tracker::hal {

// Full-duplex SPI bus. Interface so tests can substitute SpiEmulator.
class Spi {
 public:
  virtual ~Spi() = default;

  // One transaction: sends `tx`, returns the bytes received.
  // Throws std::system_error.
  virtual std::vector<uint8_t> Transfer(const std::vector<uint8_t>& tx) = 0;
};

struct SpiConfig {
  std::string device;
  uint32_t speed_hz;  // PN7160 max 1 MHz: datasheet §15.2.6
  uint8_t mode;       // PN7160 uses mode 0 (CPOL=0, CPHA=0), MSB first
  uint8_t bits_per_word;
};

// Spi over Linux spidev.
class LinuxSpi : public Spi {
 public:
  // Throws std::system_error (e.g. EACCES, ENOENT).
  explicit LinuxSpi(const SpiConfig& config);

  LinuxSpi(const LinuxSpi&) = delete;
  LinuxSpi& operator=(const LinuxSpi&) = delete;
  LinuxSpi(LinuxSpi&&) = default;
  LinuxSpi& operator=(LinuxSpi&&) = default;

  std::vector<uint8_t> Transfer(const std::vector<uint8_t>& tx) override;

 private:
  SpiConfig m_Config;
  UniqueFd m_Fd;
};

}  // namespace nfc_phone_tracker::hal

#endif  // NFC_PHONE_TRACKER_HAL_SPI_H_
