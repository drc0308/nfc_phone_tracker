#include "nci/packet.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <stdexcept>
#include <vector>

#include "nci/messages.h"

namespace nfc_phone_tracker::nci {
namespace {

using Bytes = std::vector<uint8_t>;

// ---------------------------------------------------------------------------
// Encode: the frames we send, proven on hardware
// ---------------------------------------------------------------------------

TEST(EncodeTest, CoreReset) {
  const Packet packet{MessageType::kCommand, kGidCore, kOidCoreReset, {0x01}};
  EXPECT_EQ(Encode(packet), (Bytes{0x20, 0x00, 0x01, 0x01}));
}

TEST(EncodeTest, CoreInit) {
  const Packet packet{
      MessageType::kCommand, kGidCore, kOidCoreInit, {0x00, 0x00}};
  EXPECT_EQ(Encode(packet), (Bytes{0x20, 0x01, 0x02, 0x00, 0x00}));
}

TEST(EncodeTest, NxpPropActEmptyPayload) {
  const Packet packet{MessageType::kCommand, kGidNxp, kOidNxpPropAct, {}};
  EXPECT_EQ(Encode(packet), (Bytes{0x2F, 0x02, 0x00}));
}

TEST(EncodeTest, StandbyOff) {
  const Packet packet{MessageType::kCommand, kGidNxp, kOidNxpStandby, {0x00}};
  EXPECT_EQ(Encode(packet), (Bytes{0x2F, 0x00, 0x01, 0x00}));
}

TEST(EncodeTest, RfDiscoverMap) {
  const Packet packet{
      MessageType::kCommand,
      kGidRf,
      kOidRfDiscoverMap,
      {kRfDiscoverMapPayload.begin(), kRfDiscoverMapPayload.end()}};
  EXPECT_EQ(Encode(packet), (Bytes{0x21, 0x00, 0x04, 0x01, 0x04, 0x01, 0x02}));
}

TEST(EncodeTest, RfDiscover) {
  const Packet packet{MessageType::kCommand,
                      kGidRf,
                      kOidRfDiscover,
                      {kRfDiscoverPayload.begin(), kRfDiscoverPayload.end()}};
  EXPECT_EQ(Encode(packet), (Bytes{0x21, 0x03, 0x03, 0x01, 0x00, 0x01}));
}

TEST(EncodeTest, RfDeactivate) {
  const Packet packet{MessageType::kCommand,
                      kGidRf,
                      kOidRfDeactivate,
                      {static_cast<uint8_t>(DeactivationType::kDiscovery)}};
  EXPECT_EQ(Encode(packet), (Bytes{0x21, 0x06, 0x01, 0x03}));
}

TEST(EncodeTest, IsoDepPresence) {
  const Packet packet{
      MessageType::kCommand, kGidRf, kOidRfIsoDepNakPresence, {}};
  EXPECT_EQ(Encode(packet), (Bytes{0x21, 0x10, 0x00}));
}

TEST(EncodeTest, T2tReadDataPacket) {
  const Packet packet{MessageType::kData, kRfConnId, 0, {0x30, 0x00}};
  EXPECT_EQ(Encode(packet), (Bytes{0x00, 0x00, 0x02, 0x30, 0x00}));
}

// ---------------------------------------------------------------------------
// Encode: edge cases
// ---------------------------------------------------------------------------

TEST(EncodeTest, DataPacketConnId) {
  const Packet packet{MessageType::kData, 1, 0, {0xFF, 0x80, 0x40, 0x20}};
  EXPECT_EQ(Encode(packet), (Bytes{0x01, 0x00, 0x04, 0xFF, 0x80, 0x40, 0x20}));
}

// Byte 1 of a data packet is RFU + CR; the host always sends 0.
TEST(EncodeTest, DataPacketByteOneIsZero) {
  Packet packet{MessageType::kData, kRfConnId, 0x3F, {0x30, 0x00}};
  packet.credits = 3;
  EXPECT_EQ(Encode(packet)[1], 0x00);
}

TEST(EncodeTest, MoreSegmentsSetsPbf) {
  Packet packet{MessageType::kCommand, kGidRf, kOidRfDiscover, {0x01}};
  packet.more_segments = true;
  EXPECT_EQ(Encode(packet), (Bytes{0x31, 0x03, 0x01, 0x01}));
}

TEST(EncodeTest, MaxPayload) {
  const Packet packet{MessageType::kCommand, kGidRf, kOidRfDiscover,
                      Bytes(kMaxPayload, 0xAB)};

  const Bytes bytes = Encode(packet);
  ASSERT_EQ(bytes.size(), kHeaderSize + kMaxPayload);
  EXPECT_EQ(bytes[2], 0xFF);
  EXPECT_EQ(bytes.back(), 0xAB);
}

TEST(EncodeTest, OversizedPayloadThrows) {
  const Packet packet{MessageType::kCommand, kGidRf, kOidRfDiscover,
                      Bytes(kMaxPayload + 1, 0xAB)};
  EXPECT_THROW(Encode(packet), std::invalid_argument);
}

// ---------------------------------------------------------------------------
// Decode: valid packets
// ---------------------------------------------------------------------------

// CORE_RESET_RSP captured on the Pi.
TEST(DecodeTest, Response) {
  const auto packet = Decode({0x40, 0x00, 0x01, 0x00});

  ASSERT_TRUE(packet.has_value());
  EXPECT_EQ(packet->mt, MessageType::kResponse);
  EXPECT_EQ(packet->gid, kGidCore);
  EXPECT_EQ(packet->oid, kOidCoreReset);
  EXPECT_EQ(packet->payload, (Bytes{0x00}));
}

// CORE_RESET_NTF captured on the Pi (firmware 12.50.05).
TEST(DecodeTest, Notification) {
  const auto packet = Decode(
      {0x60, 0x00, 0x09, 0x02, 0x01, 0x20, 0x04, 0x04, 0x71, 0x12, 0x50, 0x05});

  ASSERT_TRUE(packet.has_value());
  EXPECT_EQ(packet->mt, MessageType::kNotification);
  EXPECT_EQ(packet->gid, kGidCore);
  EXPECT_EQ(packet->oid, kOidCoreReset);
  EXPECT_EQ(packet->payload,
            (Bytes{0x02, 0x01, 0x20, 0x04, 0x04, 0x71, 0x12, 0x50, 0x05}));
}

TEST(DecodeTest, Command) {
  const auto packet = Decode({0x21, 0x06, 0x01, 0x03});

  ASSERT_TRUE(packet.has_value());
  EXPECT_EQ(packet->mt, MessageType::kCommand);
  EXPECT_EQ(packet->gid, kGidRf);
  EXPECT_EQ(packet->oid, kOidRfDeactivate);
  EXPECT_EQ(packet->payload, (Bytes{0x03}));
}

TEST(DecodeTest, NxpGroup) {
  const auto packet = Decode({0x4F, 0x00, 0x01, 0x00});

  ASSERT_TRUE(packet.has_value());
  EXPECT_EQ(packet->gid, kGidNxp);
  EXPECT_EQ(packet->oid, kOidNxpStandby);
}

TEST(DecodeTest, EmptyPayload) {
  const auto packet = Decode({0x21, 0x10, 0x00});

  ASSERT_TRUE(packet.has_value());
  EXPECT_EQ(packet->oid, kOidRfIsoDepNakPresence);
  EXPECT_TRUE(packet->payload.empty());
}

// Data packets carry the connection ID where control packets have the GID.
TEST(DecodeTest, DataPacket) {
  const auto packet = Decode({0x01, 0x00, 0x04, 0xFF, 0x80, 0x40, 0x20});

  ASSERT_TRUE(packet.has_value());
  EXPECT_EQ(packet->mt, MessageType::kData);
  EXPECT_EQ(packet->gid, 1);
  EXPECT_EQ(packet->oid, 0);
  EXPECT_EQ(packet->payload, (Bytes{0xFF, 0x80, 0x40, 0x20}));
}

TEST(DecodeTest, MaxPayload) {
  Bytes bytes = {0x61, 0x05, 0xFF};
  bytes.resize(kHeaderSize + kMaxPayload, 0xAB);

  const auto packet = Decode(bytes);
  ASSERT_TRUE(packet.has_value());
  EXPECT_EQ(packet->payload.size(), kMaxPayload);
}

// The top 2 bits of a control packet's byte 1 are RFU: ignored.
TEST(DecodeTest, ControlRfuBitsIgnored) {
  const auto packet = Decode({0x61, 0xC5, 0x00});

  ASSERT_TRUE(packet.has_value());
  EXPECT_EQ(packet->oid, kOidRfIntfActivated);
}

// Data byte 1: RFU (6) | CR (2). CR is read, RFU ignored.
TEST(DecodeTest, DataPacketCredits) {
  const auto packet = Decode({0x00, 0xFE, 0x01, 0xAA});

  ASSERT_TRUE(packet.has_value());
  EXPECT_EQ(packet->credits, 2);
  EXPECT_EQ(packet->oid, 0);
}

// Control packets carry no credits.
TEST(DecodeTest, ControlPacketNoCredits) {
  const auto packet = Decode({0x61, 0x05, 0x00});

  ASSERT_TRUE(packet.has_value());
  EXPECT_EQ(packet->credits, 0);
}

// The chip may segment any message (NCI 2.0 §3.5).
TEST(DecodeTest, PbfSetsMoreSegments) {
  const auto first = Decode({0x71, 0x05, 0x01, 0xAA});
  const auto last = Decode({0x61, 0x05, 0x01, 0xBB});

  ASSERT_TRUE(first.has_value());
  ASSERT_TRUE(last.has_value());
  EXPECT_TRUE(first->more_segments);
  EXPECT_EQ(first->mt, MessageType::kNotification);
  EXPECT_EQ(first->gid, kGidRf);
  EXPECT_FALSE(last->more_segments);
}

TEST(DecodeTest, RoundTrip) {
  const Packet original{
      MessageType::kCommand, kGidRf, kOidRfDeactivate, {0x03}};

  const auto packet = Decode(Encode(original));
  ASSERT_TRUE(packet.has_value());
  EXPECT_EQ(packet->mt, original.mt);
  EXPECT_EQ(packet->gid, original.gid);
  EXPECT_EQ(packet->oid, original.oid);
  EXPECT_EQ(packet->payload, original.payload);
  EXPECT_EQ(packet->more_segments, original.more_segments);
}

// ---------------------------------------------------------------------------
// Decode: malformed input
// ---------------------------------------------------------------------------

TEST(DecodeTest, EmptyInputFails) {
  EXPECT_FALSE(Decode({}).has_value());
}

TEST(DecodeTest, ShortHeaderFails) {
  EXPECT_FALSE(Decode({0x40, 0x00}).has_value());
}

// Length byte says 2, 1 payload byte present.
TEST(DecodeTest, TruncatedPayloadFails) {
  EXPECT_FALSE(Decode({0x40, 0x00, 0x02, 0x00}).has_value());
}

// Length byte says 1, 2 payload bytes present.
TEST(DecodeTest, TrailingBytesFail) {
  EXPECT_FALSE(Decode({0x40, 0x00, 0x01, 0x00, 0x00}).has_value());
}

// MT values 100-111 are undefined.
TEST(DecodeTest, InvalidMessageTypeFails) {
  EXPECT_FALSE(Decode({0x80, 0x00, 0x00}).has_value());
  EXPECT_FALSE(Decode({0xE0, 0x00, 0x00}).has_value());
}

}  // namespace
}  // namespace nfc_phone_tracker::nci
