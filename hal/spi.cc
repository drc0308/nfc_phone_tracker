#include "hal/spi.h"

#include <fcntl.h>
#include <linux/spi/spidev.h>
#include <sys/ioctl.h>

#include <cerrno>
#include <cstdint>
#include <string>
#include <system_error>
#include <vector>

namespace nfc_phone_tracker::hal {
namespace {

[[noreturn]] void ThrowErrno(const std::string& what) {
  throw std::system_error(errno, std::generic_category(), what);
}

}  // namespace

LinuxSpi::LinuxSpi(const SpiConfig& config)
    : m_Config(config),
      m_Fd(::open(m_Config.device.c_str(), O_RDWR | O_CLOEXEC)) {
  if (!m_Fd.valid()) {
    ThrowErrno("open " + m_Config.device);
  }

  uint8_t mode = m_Config.mode;
  if (::ioctl(m_Fd.get(), SPI_IOC_WR_MODE, &mode) < 0) {
    ThrowErrno("SPI_IOC_WR_MODE");
  }
  uint8_t bits = m_Config.bits_per_word;
  if (::ioctl(m_Fd.get(), SPI_IOC_WR_BITS_PER_WORD, &bits) < 0) {
    ThrowErrno("SPI_IOC_WR_BITS_PER_WORD");
  }
  uint32_t speed = m_Config.speed_hz;
  if (::ioctl(m_Fd.get(), SPI_IOC_WR_MAX_SPEED_HZ, &speed) < 0) {
    ThrowErrno("SPI_IOC_WR_MAX_SPEED_HZ");
  }
}

std::vector<uint8_t> LinuxSpi::Transfer(const std::vector<uint8_t>& tx) {
  std::vector<uint8_t> rx(tx.size());
  spi_ioc_transfer xfer{};
  xfer.tx_buf = reinterpret_cast<uintptr_t>(tx.data());
  xfer.rx_buf = reinterpret_cast<uintptr_t>(rx.data());
  xfer.len = static_cast<uint32_t>(tx.size());
  xfer.speed_hz = m_Config.speed_hz;
  xfer.bits_per_word = m_Config.bits_per_word;

  if (::ioctl(m_Fd.get(), SPI_IOC_MESSAGE(1), &xfer) < 0) {
    ThrowErrno("SPI_IOC_MESSAGE");
  }
  return rx;
}

}  // namespace nfc_phone_tracker::hal
