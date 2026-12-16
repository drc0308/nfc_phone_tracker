#ifndef NFC_PHONE_TRACKER_PN7160_TRANSPORT_H_
#define NFC_PHONE_TRACKER_PN7160_TRANSPORT_H_

/**
 * @file
 * @brief PN7160 SPI framing: 0x7F + packet to write, 0xFF to read while IRQ
 *        is high.
 * The chip answers each 0xFF read prefix with 0xFF before the data.
 * Proven on hardware; not found in the PN7160 datasheet (Rev. 4.2), whose
 * §11.2.2.3 only describes generic full-duplex SPI.
 * TODO(dcuomo56): confirm the 0x7F/0xFF framing in UM11495.
 */

#include <chrono>
#include <optional>
#include <vector>

#include "hal/gpio.h"
#include "hal/spi.h"
#include "nci/packet.h"

namespace nfc_phone_tracker::pn7160 {

/**
 * @brief Sends and receives NCI packets over the PN7160's SPI interface.
 */
class Transport {
 public:
  /**
   * @brief Wraps the chip's SPI bus and IRQ line.
   * @param spi SPI bus; must outlive this object.
   * @param irq IRQ line; must outlive this object.
   * @throws std::invalid_argument if either is null.
   */
  Transport(hal::Spi* spi, hal::IrqLine* irq);

  Transport(const Transport&) = delete;
  Transport& operator=(const Transport&) = delete;
  Transport(Transport&&) = default;
  Transport& operator=(Transport&&) = default;

  /**
   * @brief Writes one packet to the chip.
   * @param packet The packet to send; its answer arrives later via IRQ.
   * @throws std::invalid_argument if the payload is over nci::kMaxPayload.
   * @throws std::system_error if the SPI transfer fails.
   */
  void Send(const nci::Packet& packet);

  /**
   * @brief Reads one message if IRQ is high, without waiting otherwise.
   * @return The message with segments joined, or nullopt if IRQ is low.
   * @throws std::runtime_error on an invalid header, a read prefix not
   *         answered with 0xFF, a missing segment or a segment whose header
   *         doesn't match the first.
   * @throws std::system_error if the HAL fails.
   * @note Waits briefly for further segments once a message is half read.
   */
  std::optional<nci::Packet> TryReceive();

  /**
   * @brief Waits for IRQ, then reads one message as TryReceive() does.
   * @param timeout How long to wait for IRQ.
   * @return The message, or nullopt on timeout.
   * @throws std::runtime_error as TryReceive().
   * @throws std::system_error if the HAL fails.
   */
  std::optional<nci::Packet> Receive(std::chrono::milliseconds timeout);

  /**
   * @brief The IRQ line's fd, for an event loop's poll().
   * @return Readable after a rising edge. Do not close.
   */
  int irq_fd() const;

 private:
  // Reads one packet (header, then payload); may be one segment of a
  // message. Throws std::runtime_error on an invalid header or a read
  // prefix not answered with 0xFF.
  nci::Packet ReadPacket();

  hal::Spi* m_Spi;
  hal::IrqLine* m_Irq;
};

}  // namespace nfc_phone_tracker::pn7160

#endif  // NFC_PHONE_TRACKER_PN7160_TRANSPORT_H_
