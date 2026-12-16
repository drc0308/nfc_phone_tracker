#include "nci/messages.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <vector>

#include "nci/packet.h"

namespace nfc_phone_tracker::nci {
namespace {

using Bytes = std::vector<uint8_t>;

// Decodes a frame, failing the test if it's malformed.
Packet Frame(const Bytes& bytes) {
  std::optional<Packet> packet = Decode(bytes);
  EXPECT_TRUE(packet.has_value());
  return packet.value_or(Packet{});
}

// ---------------------------------------------------------------------------
// Builders: frames proven on hardware
// ---------------------------------------------------------------------------

TEST(BuilderTest, CoreReset) {
  EXPECT_EQ(Encode(CoreResetCmd()), (Bytes{0x20, 0x00, 0x01, 0x01}));
}

TEST(BuilderTest, CoreInit) {
  EXPECT_EQ(Encode(CoreInitCmd()), (Bytes{0x20, 0x01, 0x02, 0x00, 0x00}));
}

TEST(BuilderTest, NxpPropAct) {
  EXPECT_EQ(Encode(NxpPropActCmd()), (Bytes{0x2F, 0x02, 0x00}));
}

TEST(BuilderTest, StandbyOff) {
  EXPECT_EQ(Encode(StandbyOffCmd()), (Bytes{0x2F, 0x00, 0x01, 0x00}));
}

TEST(BuilderTest, RfDiscoverMap) {
  EXPECT_EQ(Encode(RfDiscoverMapCmd()),
            (Bytes{0x21, 0x00, 0x04, 0x01, 0x04, 0x01, 0x02}));
}

TEST(BuilderTest, RfDiscover) {
  EXPECT_EQ(Encode(RfDiscoverCmd()),
            (Bytes{0x21, 0x03, 0x03, 0x01, 0x00, 0x01}));
}

TEST(BuilderTest, RfDiscoverSelect) {
  EXPECT_EQ(Encode(RfDiscoverSelectCmd(0x02)),
            (Bytes{0x21, 0x04, 0x03, 0x02, 0x02, 0x01}));
}

TEST(BuilderTest, RfDeactivate) {
  EXPECT_EQ(Encode(RfDeactivateCmd(DeactivationType::kDiscovery)),
            (Bytes{0x21, 0x06, 0x01, 0x03}));
  EXPECT_EQ(Encode(RfDeactivateCmd(DeactivationType::kIdle)),
            (Bytes{0x21, 0x06, 0x01, 0x00}));
}

TEST(BuilderTest, IsoDepPresence) {
  EXPECT_EQ(Encode(IsoDepPresenceCmd()), (Bytes{0x21, 0x10, 0x00}));
}

TEST(BuilderTest, T2tRead) {
  EXPECT_EQ(Encode(T2tReadData(0)), (Bytes{0x00, 0x00, 0x02, 0x30, 0x00}));
  EXPECT_EQ(Encode(T2tReadData(4)), (Bytes{0x00, 0x00, 0x02, 0x30, 0x04}));
}

// ---------------------------------------------------------------------------
// IsStatusOk
// ---------------------------------------------------------------------------

TEST(IsStatusOkTest, Ok) {
  EXPECT_TRUE(IsStatusOk(Frame({0x40, 0x00, 0x01, 0x00})));
}

TEST(IsStatusOkTest, Failed) {
  EXPECT_FALSE(IsStatusOk(Frame({0x40, 0x00, 0x01, 0x03})));
}

TEST(IsStatusOkTest, EmptyPayload) {
  EXPECT_FALSE(IsStatusOk(Frame({0x40, 0x00, 0x00})));
}

// ---------------------------------------------------------------------------
// ParseFirmwareVersion
// ---------------------------------------------------------------------------

// Captured on the Pi.
TEST(ParseFirmwareVersionTest, Nxp) {
  EXPECT_EQ(ParseFirmwareVersion(Frame({0x60, 0x00, 0x09, 0x02, 0x01, 0x20,
                                        0x04, 0x04, 0x71, 0x12, 0x50, 0x05})),
            "12.50.05");
}

TEST(ParseFirmwareVersionTest, NotNxp) {
  EXPECT_FALSE(ParseFirmwareVersion(Frame({0x60, 0x00, 0x09, 0x02, 0x01, 0x20,
                                           0x05, 0x04, 0x71, 0x12, 0x50, 0x05}))
                   .has_value());
}

// Info length says 4, only 3 bytes follow.
TEST(ParseFirmwareVersionTest, Truncated) {
  EXPECT_FALSE(ParseFirmwareVersion(Frame({0x60, 0x00, 0x08, 0x02, 0x01, 0x20,
                                           0x04, 0x04, 0x71, 0x12, 0x50}))
                   .has_value());
}

TEST(ParseFirmwareVersionTest, WrongMessage) {
  EXPECT_FALSE(
      ParseFirmwareVersion(Frame({0x40, 0x00, 0x01, 0x00})).has_value());
}

// ---------------------------------------------------------------------------
// ParseIntfActivatedNtf
// ---------------------------------------------------------------------------

// Captured from a phone on the Pi.
const Bytes kPhoneActivation = {0x61, 0x05, 0x1A, 0x01, 0x02, 0x04, 0x00, 0xFF,
                                0x01, 0x0A, 0x04, 0x00, 0x04, 0x08, 0x85, 0x19,
                                0x47, 0x01, 0x20, 0x00, 0x00, 0x00, 0x00, 0x05,
                                0x04, 0x78, 0x80, 0x70, 0x02};

// Synthetic NTAG: T2T on the Frame interface, 7-byte UID, SAK 00, no
// activation params. TODO: replace with a capture from hardware.
const Bytes kNtagActivation = {
    0x61, 0x05, 0x18,                    // header, 24 payload bytes
    0x01, 0x01, 0x02, 0x00, 0xFF, 0x01,  // id, intf, proto, mode, max, credits
    0x0D,                                // tech params length
    0x44, 0x00,                          // SENS_RES
    0x07, 0x04, 0xA1, 0xB2, 0xC3, 0xD4, 0xE5, 0x80,  // NFCID1
    0x01, 0x00,                                      // SEL_RES (SAK)
    0x00,                                            // HRx length
    0x00, 0x00, 0x00,  // data-exchange mode, bit rates
    0x00,              // activation params length
};

TEST(ParseIntfActivatedNtfTest, Phone) {
  const auto ntf = ParseIntfActivatedNtf(Frame(kPhoneActivation));

  ASSERT_TRUE(ntf.has_value());
  EXPECT_EQ(ntf->protocol, RfProtocol::kIsoDep);
  EXPECT_EQ(ntf->tech_mode, TechMode::kNfcAPassivePoll);
  EXPECT_EQ(ntf->initial_credits, 1);
  EXPECT_EQ(ntf->uid, (Uid{0x08, 0x85, 0x19, 0x47}));
}

TEST(ParseIntfActivatedNtfTest, Ntag) {
  const auto ntf = ParseIntfActivatedNtf(Frame(kNtagActivation));

  ASSERT_TRUE(ntf.has_value());
  EXPECT_EQ(ntf->protocol, RfProtocol::kT2T);
  EXPECT_EQ(ntf->uid, (Uid{0x04, 0xA1, 0xB2, 0xC3, 0xD4, 0xE5, 0x80}));
}

// Cut off in the middle of the UID.
TEST(ParseIntfActivatedNtfTest, Truncated) {
  const Bytes cut = {0x61, 0x05, 0x0C, 0x01, 0x02, 0x04, 0x00, 0xFF,
                     0x01, 0x0A, 0x04, 0x00, 0x04, 0x08, 0x85};
  EXPECT_FALSE(ParseIntfActivatedNtf(Frame(cut)).has_value());
}

TEST(ParseIntfActivatedNtfTest, WrongMessage) {
  EXPECT_FALSE(
      ParseIntfActivatedNtf(Frame({0x41, 0x05, 0x01, 0x00})).has_value());
}

// ---------------------------------------------------------------------------
// ParseDiscoverNtf
// ---------------------------------------------------------------------------

// Synthetic: the phone's entry from a two-card list, more to follow.
const Bytes kPhoneDiscover = {0x61, 0x03, 0x0F, 0x01, 0x04, 0x00,
                              0x0A, 0x04, 0x00, 0x04, 0x08, 0x85,
                              0x19, 0x47, 0x01, 0x20, 0x00, 0x02};

// Synthetic: the NTAG's entry, last in the list.
const Bytes kNtagDiscover = {0x61, 0x03, 0x12, 0x02, 0x02, 0x00, 0x0D,
                             0x44, 0x00, 0x07, 0x04, 0xA1, 0xB2, 0xC3,
                             0xD4, 0xE5, 0x80, 0x01, 0x00, 0x00, 0x00};

TEST(ParseDiscoverNtfTest, PhoneMoreToFollow) {
  const auto ntf = ParseDiscoverNtf(Frame(kPhoneDiscover));

  ASSERT_TRUE(ntf.has_value());
  EXPECT_EQ(ntf->discovery_id, 1);
  EXPECT_EQ(ntf->protocol, RfProtocol::kIsoDep);
  EXPECT_EQ(ntf->uid, (Uid{0x08, 0x85, 0x19, 0x47}));
  EXPECT_FALSE(ntf->last);
}

TEST(ParseDiscoverNtfTest, NtagLast) {
  const auto ntf = ParseDiscoverNtf(Frame(kNtagDiscover));

  ASSERT_TRUE(ntf.has_value());
  EXPECT_EQ(ntf->discovery_id, 2);
  EXPECT_EQ(ntf->protocol, RfProtocol::kT2T);
  EXPECT_EQ(ntf->uid, (Uid{0x04, 0xA1, 0xB2, 0xC3, 0xD4, 0xE5, 0x80}));
  EXPECT_TRUE(ntf->last);
}

TEST(ParseDiscoverNtfTest, WrongMessage) {
  EXPECT_FALSE(ParseDiscoverNtf(Frame(kNtagActivation)).has_value());
}

// ---------------------------------------------------------------------------
// ParseCredits
// ---------------------------------------------------------------------------

TEST(ParseCreditsTest, OneEntry) {
  EXPECT_EQ(ParseCredits(Frame({0x60, 0x06, 0x03, 0x01, 0x00, 0x01})), 1);
}

TEST(ParseCreditsTest, RfConnNotFirst) {
  EXPECT_EQ(
      ParseCredits(Frame({0x60, 0x06, 0x05, 0x02, 0x01, 0x02, 0x00, 0x03})), 3);
}

// The upper 4 bits of the Conn ID octet are RFU.
TEST(ParseCreditsTest, ConnIdRfuBitsIgnored) {
  EXPECT_EQ(ParseCredits(Frame({0x60, 0x06, 0x03, 0x01, 0xF0, 0x02})), 2);
}

TEST(ParseCreditsTest, NoRfConn) {
  EXPECT_FALSE(
      ParseCredits(Frame({0x60, 0x06, 0x03, 0x01, 0x01, 0x02})).has_value());
}

// Count says 2 entries, only 1 present.
TEST(ParseCreditsTest, Truncated) {
  EXPECT_FALSE(
      ParseCredits(Frame({0x60, 0x06, 0x03, 0x02, 0x00, 0x01})).has_value());
}

TEST(ParseCreditsTest, WrongMessage) {
  EXPECT_FALSE(ParseCredits(Frame({0x40, 0x00, 0x01, 0x00})).has_value());
}

// ---------------------------------------------------------------------------
// ParseIsoDepPresence (TODO: verify the status meaning on hardware)
// ---------------------------------------------------------------------------

TEST(ParseIsoDepPresenceTest, Present) {
  EXPECT_EQ(ParseIsoDepPresence(Frame({0x61, 0x10, 0x01, 0x00})), true);
}

TEST(ParseIsoDepPresenceTest, Absent) {
  EXPECT_EQ(ParseIsoDepPresence(Frame({0x61, 0x10, 0x01, 0x01})), false);
}

TEST(ParseIsoDepPresenceTest, Malformed) {
  EXPECT_FALSE(ParseIsoDepPresence(Frame({0x61, 0x10, 0x00})).has_value());
}

// The command's response is not the notification.
TEST(ParseIsoDepPresenceTest, WrongMessage) {
  EXPECT_FALSE(
      ParseIsoDepPresence(Frame({0x41, 0x10, 0x01, 0x00})).has_value());
}

// ---------------------------------------------------------------------------
// IsT2tReadOk (TODO: verify the layout on hardware)
// ---------------------------------------------------------------------------

// 16 data bytes + status.
Packet T2tReply(uint8_t status) {
  Packet packet{MessageType::kData, kRfConnId, 0, Bytes(16, 0xAB)};
  packet.payload.push_back(status);
  return packet;
}

TEST(IsT2tReadOkTest, Ok) {
  EXPECT_TRUE(IsT2tReadOk(T2tReply(0x00)));
}

TEST(IsT2tReadOkTest, BadStatus) {
  EXPECT_FALSE(IsT2tReadOk(T2tReply(0x02)));
}

// A 4-bit NAK from the tag + status OK.
TEST(IsT2tReadOkTest, TagNak) {
  EXPECT_FALSE(IsT2tReadOk(Frame({0x00, 0x00, 0x02, 0x00, 0x00})));
}

TEST(IsT2tReadOkTest, NotDataPacket) {
  Packet packet = T2tReply(0x00);
  packet.mt = MessageType::kNotification;
  EXPECT_FALSE(IsT2tReadOk(packet));
}

// ---------------------------------------------------------------------------
// IsRandomUid
// ---------------------------------------------------------------------------

// The UID of a phone captured on the Pi.
TEST(IsRandomUidTest, Phone) {
  EXPECT_TRUE(IsRandomUid({0x08, 0x85, 0x19, 0x47}));
}

TEST(IsRandomUidTest, FixedFourByte) {
  EXPECT_FALSE(IsRandomUid({0x04, 0x85, 0x19, 0x47}));
}

// NTAG UIDs are 7 bytes.
TEST(IsRandomUidTest, SevenByte) {
  EXPECT_FALSE(IsRandomUid({0x08, 0xA1, 0xB2, 0xC3, 0xD4, 0xE5, 0x80}));
}

}  // namespace
}  // namespace nfc_phone_tracker::nci
