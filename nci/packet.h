#ifndef NFC_PHONE_TRACKER_NCI_PACKET_H_
#define NFC_PHONE_TRACKER_NCI_PACKET_H_

/**
 * @file
 * @brief NCI packet framing: bytes <-> Packet.
 * Source: NFC Forum NCI 2.0, §3.4 Packet Formats (Figures 7 and 8).
 * Knows nothing about what a message means; see nci/messages.h.
 */

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace nfc_phone_tracker::nci {

// ---------------------------------------------------------------------------
// Definitions
// ---------------------------------------------------------------------------

/**
 * @brief Header size: MT|PBF|GID, RFU|OID, payload length.
 */
inline constexpr size_t kHeaderSize = 3;

/**
 * @brief Largest payload one packet can carry (the length byte's range).
 */
inline constexpr size_t kMaxPayload = 255;

/**
 * @brief Message type: the top 3 bits of header byte 0.
 */
enum class MessageType : uint8_t {
  kData = 0b000,         /**< data to/from a tag on a connection */
  kCommand = 0b001,      /**< host -> chip */
  kResponse = 0b010,     /**< chip -> host, answers a command */
  kNotification = 0b011, /**< chip -> host, unsolicited */
};

/**
 * @brief One NCI packet, which may be one segment of a longer message.
 * @note The chip may segment any message it sends (NCI 2.0 §3.5), so the
 *       transport must join packets while more_segments is set.
 */
struct Packet {
  MessageType mt = MessageType::kCommand; /**< message type */
  uint8_t gid = 0; /**< group; the connection ID for data packets */
  uint8_t oid = 0; /**< message within the group; 0 for data packets */
  std::vector<uint8_t> payload; /**< kMaxPayload max; more once joined */
  bool more_segments = false;   /**< PBF: another segment follows */
  uint8_t credits = 0; /**< CR (0-3): credits the chip returned, data only */
};

// ---------------------------------------------------------------------------
// Encoding and decoding
// ---------------------------------------------------------------------------

/**
 * @brief Encodes a packet into header + payload bytes.
 * @param packet The packet to encode. RFU bits are written as 0, and so is
 *        CR (the host must not send credits).
 * @return The bytes to send, without any SPI framing.
 * @throws std::invalid_argument if the payload is over kMaxPayload.
 */
std::vector<uint8_t> Encode(const Packet& packet);

/**
 * @brief Decodes header + payload bytes into a packet.
 * @param bytes Exactly one packet, without any SPI framing.
 * @return The packet, or nullopt if the length byte doesn't match the size
 *         or the MT is undefined. RFU bits are ignored; for data packets,
 *         CR is read into credits.
 */
std::optional<Packet> Decode(const std::vector<uint8_t>& bytes);

}  // namespace nfc_phone_tracker::nci

#endif  // NFC_PHONE_TRACKER_NCI_PACKET_H_
