#include "nci/packet.h"

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <vector>

namespace nfc_phone_tracker::nci {

std::vector<uint8_t> Encode(const Packet& packet) {
  if (packet.payload.size() > kMaxPayload) {
    throw std::invalid_argument("NCI payload over 255 bytes");
  }
  const bool is_data = packet.mt == MessageType::kData;

  std::vector<uint8_t> wire_message;
  wire_message.reserve(kHeaderSize + packet.payload.size());
  // MT (3) | PBF (1) | GID or Conn ID (4)
  wire_message.push_back(static_cast<uint8_t>(
      (static_cast<uint8_t>(packet.mt) << 5) |
      (packet.more_segments ? 0x10 : 0x00) | (packet.gid & 0x0F)));
  // Control: RFU (2) | OID (6). Data: RFU (6) | CR (2), CR always 0 from
  // the host.
  wire_message.push_back(is_data ? 0 : packet.oid & 0x3F);
  wire_message.push_back(static_cast<uint8_t>(packet.payload.size()));
  wire_message.insert(wire_message.end(), packet.payload.begin(),
                      packet.payload.end());
  return wire_message;
}

std::optional<Packet> Decode(const std::vector<uint8_t>& bytes) {
  if (bytes.size() < kHeaderSize) {
    return std::nullopt;
  }
  // Header + payload must match the length byte exactly.
  if (kHeaderSize + bytes[2] != bytes.size()) {
    return std::nullopt;
  }

  Packet packet;
  // MT is the top 3 bits of byte 0; 100-111 are undefined.
  switch (bytes[0] >> 5) {
    case static_cast<uint8_t>(MessageType::kData):
      packet.mt = MessageType::kData;
      break;
    case static_cast<uint8_t>(MessageType::kCommand):
      packet.mt = MessageType::kCommand;
      break;
    case static_cast<uint8_t>(MessageType::kResponse):
      packet.mt = MessageType::kResponse;
      break;
    case static_cast<uint8_t>(MessageType::kNotification):
      packet.mt = MessageType::kNotification;
      break;
    default:
      return std::nullopt;
  }
  packet.more_segments = (bytes[0] & 0x10) != 0;
  packet.gid = bytes[0] & 0x0F;
  // Control: RFU (2) | OID (6). Data: RFU (6) | CR (2).
  if (packet.mt == MessageType::kData) {
    packet.credits = bytes[1] & 0x03;
  } else {
    packet.oid = bytes[1] & 0x3F;
  }
  packet.payload.assign(bytes.begin() + kHeaderSize, bytes.end());
  return packet;
}

}  // namespace nfc_phone_tracker::nci
