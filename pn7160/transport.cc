#include "pn7160/transport.h"

#include <chrono>
#include <cstdio>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "nci/packet.h"

namespace {

constexpr uint8_t kWritePrefix = 0x7F;
constexpr uint8_t kReadPrefix = 0xFF;
// How long to wait for the next segment of a message.
constexpr std::chrono::milliseconds kSegmentTimeout(10);

// FF then one dummy byte per byte to read. The chip answers the FF prefix
// with FF (captured on hardware), then the data.
std::vector<uint8_t> ReadTx(size_t n) {
  std::vector<uint8_t> tx(1 + n, 0x00);
  tx[0] = kReadPrefix;
  return tx;
}

std::string Hex(const std::vector<uint8_t>& bytes) {
  std::string out;
  char byte[4];
  for (uint8_t b : bytes) {
    std::snprintf(byte, sizeof(byte), "%02X ", b);
    out += byte;
  }
  return out;
}

}  // namespace

namespace nfc_phone_tracker::pn7160 {

Transport::Transport(hal::Spi* spi, hal::IrqLine* irq)
    : m_Spi(spi), m_Irq(irq) {
  if (m_Spi == nullptr || m_Irq == nullptr) {
    throw std::invalid_argument("Transport: null spi or irq");
  }
}

void Transport::Send(const nci::Packet& packet) {
  auto tx = nci::Encode(packet);
  tx.insert(tx.begin(), kWritePrefix);
  // MISO during a write carries no data; the response arrives later via IRQ.
  m_Spi->Transfer(tx);
}

std::optional<nci::Packet> Transport::TryReceive() {
  if (m_Irq->Level() == false) {
    return std::nullopt;
  }
  // Drain the queued edge for this packet so the next poll() on irq_fd()
  // doesn't wake for a packet already read.
  m_Irq->ClearEvents();

  auto recv_message = ReadPacket();

  // Packets can come across in segments
  // Each segment has a header, so it should match the first one
  // or we have some sort of corruption on the bus
  while (recv_message.more_segments) {
    if (!m_Irq->WaitHigh(kSegmentTimeout)) {
      throw std::runtime_error("Did not receive additional segments");
    }
    m_Irq->ClearEvents();

    auto segment = ReadPacket();
    if (segment.mt != recv_message.mt || segment.gid != recv_message.gid ||
        segment.oid != recv_message.oid) {
      throw std::runtime_error("Segment does not match message header");
    }
    recv_message.payload.insert(recv_message.payload.end(),
                                segment.payload.begin(), segment.payload.end());
    recv_message.more_segments = segment.more_segments;
  }
  return recv_message;
}

std::optional<nci::Packet> Transport::Receive(
    std::chrono::milliseconds timeout) {
  if (!m_Irq->WaitHigh(timeout)) {
    return std::nullopt;
  }
  return TryReceive();
}

int Transport::irq_fd() const {
  return m_Irq->fd();
}

nci::Packet Transport::ReadPacket() {
  auto packet_bytes = m_Spi->Transfer(ReadTx(nci::kHeaderSize));
  if (packet_bytes[0] != kReadPrefix) {
    throw std::runtime_error("Unexpected byte during header read prefix");
  }
  // Drop the prefix byte; now just the header.
  packet_bytes.erase(packet_bytes.begin());
  // MT 4-7 is undefined; FF FF FF means the chip had nothing to send. Stop
  // before reading a bogus payload length.
  if ((packet_bytes[0] >> 5) > 3) {
    throw std::runtime_error("Invalid NCI packet header: " + Hex(packet_bytes));
  }

  auto payload_size = packet_bytes[2];
  if (payload_size > 0) {
    auto payload_read = m_Spi->Transfer(ReadTx(payload_size));
    if (payload_read[0] != kReadPrefix) {
      throw std::runtime_error("Unexpected byte during payload read prefix");
    }
    packet_bytes.insert(packet_bytes.end(), payload_read.begin() + 1,
                        payload_read.end());  // skip the prefix byte
  }

  auto packet = nci::Decode(packet_bytes);
  if (!packet.has_value()) {
    throw std::runtime_error("Invalid NCI packet header: " + Hex(packet_bytes));
  }
  return packet.value();
}

}  // namespace nfc_phone_tracker::pn7160
