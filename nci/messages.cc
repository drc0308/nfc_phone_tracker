#include "nci/messages.h"

#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <vector>

#include "nci/packet.h"

namespace nfc_phone_tracker::nci {
namespace {

constexpr uint8_t kStatusOk = 0x00;
constexpr uint8_t kManufacturerNxp = 0x04;
constexpr uint8_t kT2tRead = 0x30;  // T2T READ: returns 4 pages (16 bytes)
constexpr size_t kT2tReadSize = 16;
constexpr uint8_t kRfInterfaceFrame = 0x01;
constexpr uint8_t kDiscoverMoreToFollow = 0x02;  // RF_DISCOVER_NTF type

bool IsMessage(const Packet& packet, MessageId id) {
  return MakeMessageId(packet.mt, packet.gid, packet.oid) == id;
}

// NFCID1 from NFC-A poll tech params (SENS_RES x2, UID len, UID, ...)
// starting at p[start] with params_len bytes. nullopt if they're too short.
std::optional<Uid> NfcAUid(const std::vector<uint8_t>& p, size_t start,
                           size_t params_len) {
  if (params_len < 3) {
    return std::nullopt;
  }
  const size_t uid_len = p[start + 2];
  if (3 + uid_len > params_len) {
    return std::nullopt;
  }
  const auto uid_start = p.begin() + start + 3;
  return Uid(uid_start, uid_start + uid_len);
}

}  // namespace

bool IsRandomUid(const Uid& uid) {
  return uid.size() == 4 && uid[0] == 0x08;
}

// ---------------------------------------------------------------------------
// Building packets to send
// ---------------------------------------------------------------------------

Packet CoreResetCmd() {
  return Packet{MessageType::kCommand, kGidCore, kOidCoreReset, {0x01}};
}

Packet CoreInitCmd() {
  return Packet{MessageType::kCommand, kGidCore, kOidCoreInit, {0x00, 0x00}};
}

Packet NxpPropActCmd() {
  return Packet{MessageType::kCommand, kGidNxp, kOidNxpPropAct, {}};
}

Packet StandbyOffCmd() {
  return Packet{MessageType::kCommand, kGidNxp, kOidNxpStandby, {0x00}};
}

Packet RfDiscoverMapCmd() {
  return Packet{MessageType::kCommand,
                kGidRf,
                kOidRfDiscoverMap,
                {kRfDiscoverMapPayload.begin(), kRfDiscoverMapPayload.end()}};
}

Packet RfDiscoverCmd() {
  return Packet{MessageType::kCommand,
                kGidRf,
                kOidRfDiscover,
                {kRfDiscoverPayload.begin(), kRfDiscoverPayload.end()}};
}

Packet RfDiscoverSelectCmd(uint8_t discovery_id) {
  return Packet{MessageType::kCommand,
                kGidRf,
                kOidRfDiscoverSelect,
                {discovery_id, static_cast<uint8_t>(RfProtocol::kT2T),
                 kRfInterfaceFrame}};
}

Packet RfDeactivateCmd(DeactivationType type) {
  return Packet{MessageType::kCommand,
                kGidRf,
                kOidRfDeactivate,
                {static_cast<uint8_t>(type)}};
}

Packet IsoDepPresenceCmd() {
  return Packet{MessageType::kCommand, kGidRf, kOidRfIsoDepNakPresence, {}};
}

Packet T2tReadData(uint8_t page) {
  return Packet{MessageType::kData, kRfConnId, 0, {kT2tRead, page}};
}

// ---------------------------------------------------------------------------
// Parsing received packets
// ---------------------------------------------------------------------------

bool IsStatusOk(const Packet& response) {
  return !response.payload.empty() && response.payload[0] == kStatusOk;
}

std::optional<std::string> ParseFirmwareVersion(const Packet& packet) {
  if (!IsMessage(packet, kCoreResetNtf)) {
    return std::nullopt;
  }
  const std::vector<uint8_t>& p = packet.payload;
  if (p.size() < 5 || p[3] != kManufacturerNxp || p[4] < 4 ||
      p.size() != 5u + p[4]) {
    return std::nullopt;
  }
  char version[9];
  std::snprintf(version, sizeof(version), "%02X.%02X.%02X", p[6], p[7], p[8]);
  return std::string(version);
}

std::optional<IntfActivatedNtf> ParseIntfActivatedNtf(const Packet& packet) {
  if (!IsMessage(packet, kRfIntfActivatedNtf)) {
    return std::nullopt;
  }
  const std::vector<uint8_t>& p = packet.payload;
  constexpr size_t kParamsStart = 7;
  if (p.size() < kParamsStart) {
    return std::nullopt;
  }
  const size_t params_len = p[6];
  const size_t tail = kParamsStart + params_len;  // data-exchange mode
  if (p.size() < tail + 4 || p.size() != tail + 4 + p[tail + 3]) {
    return std::nullopt;
  }

  IntfActivatedNtf ntf;
  ntf.protocol = static_cast<RfProtocol>(p[2]);
  ntf.tech_mode = static_cast<TechMode>(p[3]);
  ntf.initial_credits = p[5];

  if (ntf.tech_mode == TechMode::kNfcAPassivePoll) {
    auto uid = NfcAUid(p, kParamsStart, params_len);
    if (!uid.has_value()) {
      return std::nullopt;
    }
    ntf.uid = *uid;
  }
  return ntf;
}

std::optional<DiscoverNtf> ParseDiscoverNtf(const Packet& packet) {
  if (!IsMessage(packet, kRfDiscoverNtf)) {
    return std::nullopt;
  }
  const std::vector<uint8_t>& p = packet.payload;
  constexpr size_t kParamsStart = 4;
  if (p.size() < kParamsStart) {
    return std::nullopt;
  }
  const size_t params_len = p[3];
  if (p.size() != kParamsStart + params_len + 1) {
    return std::nullopt;
  }

  DiscoverNtf ntf;
  ntf.discovery_id = p[0];
  ntf.protocol = static_cast<RfProtocol>(p[1]);
  ntf.tech_mode = static_cast<TechMode>(p[2]);
  ntf.last = p.back() != kDiscoverMoreToFollow;

  if (ntf.tech_mode == TechMode::kNfcAPassivePoll) {
    auto uid = NfcAUid(p, kParamsStart, params_len);
    if (!uid.has_value()) {
      return std::nullopt;
    }
    ntf.uid = *uid;
  }
  return ntf;
}

std::optional<int> ParseCredits(const Packet& packet) {
  if (!IsMessage(packet, kCoreConnCreditsNtf)) {
    return std::nullopt;
  }
  const std::vector<uint8_t>& p = packet.payload;
  if (p.empty() || p.size() != 1u + 2u * p[0]) {
    return std::nullopt;
  }
  for (size_t i = 1; i < p.size(); i += 2) {
    if ((p[i] & 0x0F) == kRfConnId) {  // upper 4 bits are RFU
      return p[i + 1];
    }
  }
  return std::nullopt;
}

std::optional<bool> ParseIsoDepPresence(const Packet& packet) {
  if (!IsMessage(packet, kRfIsoDepPresenceNtf) || packet.payload.size() != 1) {
    return std::nullopt;
  }
  return packet.payload[0] == kStatusOk;
}

// A tag NAK is a single 4-bit reply, so the size is checked too.
bool IsT2tReadOk(const Packet& packet) {
  return packet.mt == MessageType::kData && packet.gid == kRfConnId &&
         packet.payload.size() == kT2tReadSize + 1 &&
         packet.payload.back() == kStatusOk;
}

}  // namespace nfc_phone_tracker::nci
