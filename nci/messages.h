#ifndef NFC_PHONE_TRACKER_NCI_MESSAGES_H_
#define NFC_PHONE_TRACKER_NCI_MESSAGES_H_

/**
 * @file
 * @brief The NCI messages this project sends and receives: IDs, payloads,
 * builders and parsers. Covers only the subset the PN7160 driver needs.
 * Layouts follow NCI 2.0; kGidNxp messages follow NXP UM11495.
 */

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "nci/packet.h"

namespace nfc_phone_tracker::nci {

// ---------------------------------------------------------------------------
// Message IDs
// ---------------------------------------------------------------------------

/**
 * @brief Group IDs (GID).
 */
inline constexpr uint8_t kGidCore = 0x0; /**< CORE_* messages */
inline constexpr uint8_t kGidRf = 0x1;   /**< RF_* messages */
inline constexpr uint8_t kGidNxp = 0xF;  /**< NXP proprietary */

/**
 * @brief Opcode IDs (OID), per group. A message's CMD/RSP/NTF share one OID.
 * @note Only the messages this project uses are listed.
 */
inline constexpr uint8_t kOidCoreReset = 0x00;           /**< kGidCore */
inline constexpr uint8_t kOidCoreInit = 0x01;            /**< kGidCore */
inline constexpr uint8_t kOidCoreConnCredits = 0x06;     /**< kGidCore */
inline constexpr uint8_t kOidRfDiscoverMap = 0x00;       /**< kGidRf */
inline constexpr uint8_t kOidRfDiscover = 0x03;          /**< kGidRf */
inline constexpr uint8_t kOidRfDiscoverSelect = 0x04;    /**< kGidRf */
inline constexpr uint8_t kOidRfIntfActivated = 0x05;     /**< kGidRf */
inline constexpr uint8_t kOidRfDeactivate = 0x06;        /**< kGidRf */
inline constexpr uint8_t kOidRfIsoDepNakPresence = 0x10; /**< kGidRf */
inline constexpr uint8_t kOidNxpStandby = 0x00;          /**< kGidNxp */
inline constexpr uint8_t kOidNxpPropAct = 0x02;          /**< kGidNxp */

/**
 * @brief Static RF connection: data packets to the activated tag.
 * Source: NFC Forum NCI 2.0, §3.6, Table 4.
 */
inline constexpr uint8_t kRfConnId = 0;

/**
 * @brief One exact message (MT + GID + OID) in a single value, for switch().
 * Ours, never sent on the wire; not the same as the OID.
 */
using MessageId = uint16_t;

/**
 * @brief Packs MT, GID and OID into a MessageId.
 * @param mt Message type.
 * @param gid Group ID (low 4 bits used).
 * @param oid Opcode ID (low 6 bits used).
 * @return The MessageId, usable as a case label:
 *         switch (MakeMessageId(p.mt, p.gid, p.oid)) { case kCoreResetNtf: }
 */
constexpr MessageId MakeMessageId(MessageType mt, uint8_t gid, uint8_t oid) {
  return static_cast<MessageId>((static_cast<uint16_t>(mt) << 12) |
                                ((gid & 0x0F) << 8) | (oid & 0x3F));
}

/**
 * @brief Notifications the driver dispatches on.
 * @note Responses aren't listed: they're matched to their command by GID/OID.
 */
inline constexpr MessageId kCoreResetNtf = MakeMessageId(
    MessageType::kNotification, kGidCore, kOidCoreReset); /**< 60 00 */
inline constexpr MessageId kCoreConnCreditsNtf = MakeMessageId(
    MessageType::kNotification, kGidCore, kOidCoreConnCredits); /**< 60 06 */
inline constexpr MessageId kRfDiscoverNtf = MakeMessageId(
    MessageType::kNotification, kGidRf, kOidRfDiscover); /**< 61 03 */
inline constexpr MessageId kRfIntfActivatedNtf = MakeMessageId(
    MessageType::kNotification, kGidRf, kOidRfIntfActivated); /**< 61 05 */
inline constexpr MessageId kRfDeactivateNtf = MakeMessageId(
    MessageType::kNotification, kGidRf, kOidRfDeactivate); /**< 61 06 */
inline constexpr MessageId kRfIsoDepPresenceNtf = MakeMessageId(
    MessageType::kNotification, kGidRf, kOidRfIsoDepNakPresence); /**< 61 10 */

// ---------------------------------------------------------------------------
// Message contents
// ---------------------------------------------------------------------------

/**
 * @brief A tag's UID (NFCID1): 4, 7 or 10 bytes.
 */
using Uid = std::vector<uint8_t>;

/**
 * @brief RF technology and mode.
 * Source: NFC Forum NCI 2.0, Table 131.
 * @note Poll modes only; listen modes (card emulation) are not used.
 */
enum class TechMode : uint8_t {
  kNfcAPassivePoll = 0x00,
  kNfcBPassivePoll = 0x01,
  kNfcFPassivePoll = 0x02,
  kNfcVPassivePoll = 0x06,
};

/**
 * @brief RF protocol of an activated tag.
 * Source: NFC Forum NCI 2.0, Table 133.
 */
enum class RfProtocol : uint8_t {
  kUndetermined = 0x00,
  kT1T = 0x01,
  kT2T = 0x02, /**< NTAG / MIFARE Ultralight */
  kT3T = 0x03,
  kIsoDep = 0x04, /**< phones, payment cards */
  kNfcDep = 0x05,
  kT5T = 0x06,
};

/**
 * @brief Target state for RF_DEACTIVATE_CMD.
 * Source: NFC Forum NCI 2.0, Table 80.
 * @note Sleep modes are not used.
 */
enum class DeactivationType : uint8_t {
  kIdle = 0x00,      /**< stop polling */
  kDiscovery = 0x03, /**< drop the tag, resume polling */
};

/**
 * @brief Fields the driver uses from RF_INTF_ACTIVATED_NTF (61 05).
 * @note Interface, bit rates and activation params (e.g. ATS) are skipped.
 */
struct IntfActivatedNtf {
  RfProtocol protocol = RfProtocol::kUndetermined; /**< tag protocol */
  TechMode tech_mode = TechMode::kNfcAPassivePoll; /**< how it was activated */
  int initial_credits = 0; /**< data packets allowed before a credits NTF */
  Uid uid;                 /**< NFCID1; empty for non NFC-A tags */
};

/**
 * @brief Fields from one RF_DISCOVER_NTF (61 03): one card of several.
 */
struct DiscoverNtf {
  uint8_t discovery_id = 0;                        /**< for SELECT */
  RfProtocol protocol = RfProtocol::kUndetermined; /**< card protocol */
  TechMode tech_mode = TechMode::kNfcAPassivePoll; /**< how it was found */
  Uid uid;          /**< NFCID1; empty for non NFC-A cards */
  bool last = true; /**< no more RF_DISCOVER_NTFs follow */
};

/**
 * @brief RF_DISCOVER_MAP_CMD payload: ISO-DEP in poll mode -> ISO-DEP
 * interface.
 * Source: NFC Forum NCI 2.0, §6.2, Tables 48 and 49.
 * @note T2T has no entry; it defaults to the Frame interface.
 */
inline constexpr std::array<uint8_t, 4> kRfDiscoverMapPayload = {
    1,     // number of mappings
    0x04,  // protocol: ISO-DEP
    0x01,  // mode: poll
    0x02   // RF interface: ISO-DEP
};

/**
 * @brief RF_DISCOVER_CMD payload: poll NFC-A only, every cycle.
 * Source: NFC Forum NCI 2.0, §7.1, Tables 66 and 131.
 */
inline constexpr std::array<uint8_t, 3> kRfDiscoverPayload = {
    1,          // number of (tech mode, frequency) entries
    0x00, 0x01  // NFC-A poll, every cycle
};

/**
 * @brief Phone-style random UID: 4 bytes starting 0x08, new on every tap.
 * Source: ISO/IEC 14443-3, single-size UID with UID0 = 0x08 is a random ID.
 * @param uid The UID to check.
 * @return True if the UID is random.
 */
bool IsRandomUid(const Uid& uid);

// ---------------------------------------------------------------------------
// Building packets to send
// ---------------------------------------------------------------------------

/**
 * @brief Builds CORE_RESET_CMD, also resetting the configuration.
 * Command contents: 20 00 01 01
 * Source: NFC Forum NCI 2.0, §4.1, Table 5.
 * @return The command packet.
 */
Packet CoreResetCmd();

/**
 * @brief Builds CORE_INIT_CMD with no features requested.
 * Command contents: 20 01 02 00 00
 * Source: NFC Forum NCI 2.0, §4.2, Table 8 (2-byte Feature Enable, all 0).
 * @return The command packet.
 */
Packet CoreInitCmd();

/**
 * @brief Builds the NXP command that enables NXP extensions.
 * Command contents: 2F 02 00
 * Source: NXP UM11495, NCI_PROPRIETARY_ACT_CMD.
 * @return The command packet.
 */
Packet NxpPropActCmd();

/**
 * @brief Builds the NXP command that disables standby, so the chip never
 * sleeps.
 * Command contents: 2F 00 01 00
 * Source: NXP UM11495, standby control (payload 00 = disable).
 * @return The command packet.
 */
Packet StandbyOffCmd();

/**
 * @brief Builds RF_DISCOVER_MAP_CMD with kRfDiscoverMapPayload.
 * Command contents: 21 00 04 01 04 01 02
 * Source: NFC Forum NCI 2.0, §6.2, Table 48.
 * @return The command packet.
 */
Packet RfDiscoverMapCmd();

/**
 * @brief Builds RF_DISCOVER_CMD with kRfDiscoverPayload.
 * Command contents: 21 03 03 01 00 01
 * Source: NFC Forum NCI 2.0, §7.1, Table 66.
 * @return The command packet.
 */
Packet RfDiscoverCmd();

/**
 * @brief Builds RF_DISCOVER_SELECT_CMD for a T2T on the Frame RF interface.
 * Command contents: 21 04 03 <discovery ID> 02 01
 * Source: NFC Forum NCI 2.0, §7.2, Table 77.
 * @param discovery_id From the card's RF_DISCOVER_NTF.
 * @return The command packet.
 */
Packet RfDiscoverSelectCmd(uint8_t discovery_id);

/**
 * @brief Builds RF_DEACTIVATE_CMD.
 * Command contents: 21 06 01 <type>
 * Source: NFC Forum NCI 2.0, §7.3.2, Tables 79 and 80.
 * @param type State to go to after deactivating.
 * @return The command packet.
 */
Packet RfDeactivateCmd(DeactivationType type);

/**
 * @brief Builds RF_ISO_DEP_NAK_PRESENCE_CMD, the presence check for ISO-DEP
 * tags.
 * Command contents: 21 10 00
 * Source: NFC Forum NCI 2.0, §8.3.2.5, Table 97.
 * @return The command packet.
 */
Packet IsoDepPresenceCmd();

/**
 * @brief Builds a T2T READ data packet, the presence check for T2T tags.
 * Command contents: 00 00 02 30 <page>
 * Source: NFC Forum Type 2 Tag spec, READ command (0x30); sent on the Frame
 * RF interface, NFC Forum NCI 2.0 §8.2.1.1.
 * @param page First of the 4 pages to read.
 * @return The data packet.
 */
Packet T2tReadData(uint8_t page);

// ---------------------------------------------------------------------------
// Parsing received packets
// ---------------------------------------------------------------------------

/**
 * @brief Checks a response's status byte.
 * Response contents: 4X <oid> <len> <status> ...
 * Source: NFC Forum NCI 2.0, Table 129 (status codes); every response
 * payload starts with a status.
 * @param response Any response packet.
 * @return True if the status is OK (0x00); false if not, or no payload.
 */
bool IsStatusOk(const Packet& response);

/**
 * @brief Firmware version from CORE_RESET_NTF (60 00).
 * Notification contents: 60 00 <len> <trigger> <config status>
 * <NCI version> <manufacturer ID> <info len> <info>
 * Source: NFC Forum NCI 2.0, §4.1, Table 5; NXP info (hardware version,
 * then 3 firmware bytes) from the PN7160 datasheet.
 * @param packet A received packet.
 * @return e.g. "12.50.05", or nullopt if malformed or another message.
 * @note NXP chips only: other manufacturers return nullopt.
 */
std::optional<std::string> ParseFirmwareVersion(const Packet& packet);

/**
 * @brief Parses RF_INTF_ACTIVATED_NTF (61 05).
 * Notification contents: 61 05 <len> <discovery ID> <interface> <protocol>
 * <tech mode> <max payload> <credits> <N> <N tech params> <exchange mode>
 * <TX rate> <RX rate> <M> <M activation params>
 * NFC-A poll tech params: <SENS_RES x2> <UID len> <UID> <SEL_RES len> <SAK>
 * <HRx len> <HRx>
 * Source: NFC Forum NCI 2.0, §7.3.1, Table 78; NFC-A poll params §7.1,
 * Table 68.
 * @param packet A received packet.
 * @return The fields in IntfActivatedNtf, or nullopt if malformed or
 *         another message.
 * @note The UID is extracted for NFC-A poll only; other techs get an empty
 *       UID.
 */
std::optional<IntfActivatedNtf> ParseIntfActivatedNtf(const Packet& packet);

/**
 * @brief Parses one RF_DISCOVER_NTF (61 03).
 * Notification contents: 61 03 <len> <discovery ID> <protocol> <tech mode>
 * <N> <N tech params> <notification type>
 * Source: NFC Forum NCI 2.0, §7.1, Table 66; NFC-A poll params Table 68.
 * @param packet A received packet.
 * @return The fields in DiscoverNtf, or nullopt if malformed or another
 *         message.
 * @note The UID is extracted for NFC-A poll only.
 */
std::optional<DiscoverNtf> ParseDiscoverNtf(const Packet& packet);

/**
 * @brief Credits returned by CORE_CONN_CREDITS_NTF (60 06).
 * Notification contents: 60 06 <len> <n> n x (<conn ID> <credits>)
 * Source: NFC Forum NCI 2.0, §4.4.4, Table 18.
 * @param packet A received packet.
 * @return Credits for kRfConnId, or nullopt if malformed, another message,
 *         or kRfConnId isn't listed.
 * @note Other connections' credits are ignored.
 */
std::optional<int> ParseCredits(const Packet& packet);

/**
 * @brief Presence result from RF_ISO_DEP_NAK_PRESENCE_NTF (61 10).
 * Notification contents: 61 10 01 <status>
 * Source: NFC Forum NCI 2.0, §8.3.2.5, Table 97.
 * @param packet A received packet.
 * @return True if the tag answered (STATUS_OK), false if not
 *         (STATUS_FAILED), or nullopt if malformed or another message.
 * @note The chip only sends this NTF after an OK RSP to IsoDepPresenceCmd.
 */
std::optional<bool> ParseIsoDepPresence(const Packet& packet);

/**
 * @brief Checks the reply to T2tReadData.
 * Data contents: 00 00 11 <16 bytes read> <status>
 * Source: NFC Forum Type 2 Tag spec, READ response (16 bytes); the
 * trailing status octet is NFC Forum NCI 2.0 §8.2.1.2, Figure 15.
 * @param packet A received packet.
 * @return True for a data packet on kRfConnId with 16 bytes read and status
 *         OK; false otherwise, including a tag NAK.
 */
bool IsT2tReadOk(const Packet& packet);

}  // namespace nfc_phone_tracker::nci

#endif  // NFC_PHONE_TRACKER_NCI_MESSAGES_H_
