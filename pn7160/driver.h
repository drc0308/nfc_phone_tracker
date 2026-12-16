#ifndef NFC_PHONE_TRACKER_PN7160_DRIVER_H_
#define NFC_PHONE_TRACKER_PN7160_DRIVER_H_

/**
 * @file
 * @brief PN7160 driver: init, NFC-A discovery and presence checks, timing how
 *        long each Ultralight (T2T) tag stays on the reader.
 */

#include <chrono>
#include <cstdint>
#include <map>
#include <optional>
#include <string>

#include "hal/gpio.h"
#include "hal/spi.h"
#include "nci/messages.h"
#include "pn7160/transport.h"

namespace nfc_phone_tracker::pn7160 {

/**
 * @brief Timing and recovery settings for the driver.
 */
struct DriverConfig {
  std::chrono::milliseconds presence_interval; /**< between checks */
  int presence_misses; /**< failed checks before the tag is removed */
  std::chrono::milliseconds command_timeout; /**< wait for a RSP */
  int max_consecutive_timeouts; /**< before power-cycling the chip */
  bool disable_standby;         /**< send the NXP standby-off command */
};

/**
 * @brief Driver states, as in the state diagram.
 */
enum class DriverState : uint8_t {
  kChipOff = 0,   /**< VEN low */
  kInit = 1,      /**< reset and init done, not polling */
  kDiscovery = 2, /**< polling NFC-A */
  kTagActive = 3  /**< one T2T activated, presence-checking it */
};

/**
 * @brief One card the chip reported during discovery.
 */
struct TagInfo {
  uint8_t discovery_id = 0; /**< chip's handle, for RF_DISCOVER_SELECT_CMD */
  nci::RfProtocol protocol =
      nci::RfProtocol::kUndetermined; /**< T2T = Ultralight */
  nci::Uid uid;                       /**< NFCID1 */
};

/**
 * @brief Time a tag has spent on the reader.
 * @note steady_clock's own duration, so time_point differences add without a
 *       duration_cast; convert to milliseconds or seconds only to print.
 */
using TagDuration = std::chrono::steady_clock::duration;

/**
 * @brief A tag's time today and yesterday, with the local dates they belong to.
 */
struct TagDurationInfo {
  std::string today_date;     /**< local date, "YYYY-MM-DD" */
  TagDuration today{};        /**< includes the current visit if active */
  std::string yesterday_date; /**< "" before the first rollover */
  TagDuration yesterday{};    /**< zero if the tag wasn't seen yesterday */
};

/**
 * @brief Drives the PN7160 and times Ultralight tags placed on it.
 */
class Driver {
 public:
  /**
   * @brief Powers up and initialises the chip (see SetupNfcChip()).
   * @param config Timing settings.
   * @param spi SPI bus; must outlive this object.
   * @param ven VEN output; must outlive this object.
   * @param dwl DWL_REQ output; must outlive this object.
   * @param irq IRQ line; must outlive this object.
   * @throws std::invalid_argument if any pointer is null.
   * @throws std::runtime_error if SetupNfcChip() fails, or if the system
   *         clock isn't set (local date before 2025; the Pi has no RTC).
   */
  Driver(const DriverConfig& config, hal::Spi* spi, hal::OutputLine* ven,
         hal::OutputLine* dwl, hal::IrqLine* irq);

  // Not movable: a moved-from Driver would still drive VEN low on
  // destruction, powering off the chip under the new owner.
  Driver(const Driver&) = delete;
  Driver& operator=(const Driver&) = delete;
  Driver(Driver&&) = delete;
  Driver& operator=(Driver&&) = delete;

  /**
   * @brief Drives VEN low.
   */
  ~Driver();

  /**
   * @brief Starts RF polling.
   *
   * Checks that the chip is in kInit, then sends RF_DISCOVER_CMD polling
   * NFC-A (passive poll) only. On success moves to kDiscovery, otherwise
   * brings the chip back to kChipOff.
   *
   * @return true if the response was STATUS_OK.
   */
  bool EnterRfDiscovery();

  /**
   * @brief Checks for tags in discovery, or presence-checks the active tag.
   *
   *  Sequence:
   *  1. Checks if we are in discovery or tag monitoring (move to 4).
   *  2. If in discovery, checks if there is a message.
   *  2a. Dispatch to the handler that determines if it's an Ultralight tag.
   *      If several cards were listed, SelectTag on the first T2T.
   *  2b. If an Ultralight tag, HandleTagPresenceTransition.
   *  2c. If no Ultralight tag, SkipTag.
   *  3. If tag monitoring and a check is due, PresenceCheck; on success
   *     UpdateActiveTagTime.
   *  4. After presence_misses failed checks, HandleTagRemoved.
   *
   * Waits up to presence_interval for a message, so callers just loop on it.
   *
   * @return false on a protocol error (bad packet, unexpected chip reset);
   *         the caller should then RestartChip().
   * @throws std::system_error if an SPI or GPIO call fails.
   */
  bool TagPollFunction();

  /**
   * @brief Power-cycles the chip and re-enters discovery.
   *
   * Clears the active tag; its time up to the last good check is kept.
   *
   * @return false if setup or discovery failed; the chip is left off.
   * @throws std::system_error if an SPI or GPIO call fails.
   * @throws std::runtime_error on a protocol error during setup.
   */
  bool RestartChip();

  /**
   * @brief Disables the chip by bringing VEN low.
   * @note Use RestartChip() to power back up.
   */
  void ShutDownChip();

  /**
   * @brief Time a tag has been on the reader today and yesterday.
   * @param uid The tag's UID.
   * @return Its totals, including the current visit if it is active; zero
   *         times with the current dates if the tag hasn't been seen.
   */
  TagDurationInfo GetTagDuration(const nci::Uid& uid) const;

  /**
   * @brief Adds time to a tag's total for today.
   * @param uid The tag's UID.
   * @param time Time to add, e.g. today's total saved before a restart.
   */
  void AddTagTime(const nci::Uid& uid, TagDuration time);

  /**
   * @brief The tag currently on the reader.
   * @return Its UID, or nullopt if no tag is active.
   */
  const std::optional<nci::Uid>& GetActiveTag() const {
    return m_ActiveUid;
  }

 private:
  // TagPollFunction steps 2 (discovery) and 3-4 (tag monitoring).
  void TagPollFunctionDiscovery();
  void TagPollFunctionActive();

  // Waits for a packet with this MT/GID/OID; the timeout restarts on each
  // packet. Others are logged and skipped, but credits on the way are counted.
  // Throws std::runtime_error on an unexpected CORE_RESET_NTF.
  std::optional<nci::Packet> WaitFor(nci::MessageType mt, uint8_t gid,
                                     uint8_t oid,
                                     std::chrono::milliseconds timeout);

  // Reads anything the chip has queued, then sends packet.
  void SendPacket(const nci::Packet& packet);

  // Adds credits returned by a data packet's CR bits or a
  // CORE_CONN_CREDITS_NTF.
  void CountCredits(const nci::Packet& packet);

  // For a packet nobody was waiting for: logs it, unless it's a credits NTF.
  // Throws std::runtime_error on CORE_RESET_NTF.
  void SkipPacket(const nci::Packet& packet, const std::string& context);

  // Sends a command and waits for its response. Returns true if STATUS_OK.
  bool SendCommand(const nci::Packet& command);

  // Brings the chip to kInit; performed on construction.
  //  1. Drive DWL low (high boots download mode), then raise VEN.
  //  2. Reset: CORE_RESET_CMD, CORE_RESET_RSP, CORE_RESET_NTF.
  //  3. Init: CORE_INIT_CMD, CORE_INIT_RSP.
  //  4. Use NXP commands to disable standby mode.
  //  5. Set the chip as kInit.
  bool SetupNfcChip();

  // Parses the response to RF_DISCOVER_CMD. Returns true if STATUS_OK.
  bool HandleRfDiscoveryResponse();

  // In discovery, handles RF_INTF_ACTIVATED_NTF: extracts the tag's
  // protocol and UID.
  TagInfo HandleRfIntfActivatedNtf(const nci::Packet& packet);

  // Handles the RF_DISCOVER_NTF list sent when several cards answer.
  // Reads the rest of the list after first and returns the T2T to select,
  // preferring one already in m_TagDurationMap; nullopt if there's none.
  std::optional<TagInfo> HandleRfDiscoverNtf(const nci::Packet& first);

  // Sends RF_DISCOVER_SELECT_CMD for discovery_id (T2T, Frame RF), then
  // waits for RF_INTF_ACTIVATED_NTF. Returns false on a bad status or timeout.
  bool SelectTag(uint8_t discovery_id);

  // For a card that isn't an Ultralight: RF_DEACTIVATE_CMD (Idle), set
  // kInit, wait ~1 s, then EnterRfDiscovery.
  void SkipTag();

  // Sends a T2T READ of page 0 and waits for the reply. Uses one credit;
  // returns false with no credits, on a timeout or on a bad status.
  bool PresenceCheck();

  // Sends RF_DEACTIVATE_CMD (Discovery), then waits for the RSP and
  // RF_DEACTIVATE_NTF; polling restarts by itself.
  bool DeactivateToDiscovery();

  // Takes an Ultralight tag's UID and makes it the active tag. Adds it to
  // m_TagDurationMap if it's new; if already there, its time keeps
  // accumulating from the existing total.
  void HandleTagPresenceTransition(const nci::Uid& uid);

  // Adds the time since the last update to the active tag's duration.
  // Only call after a successful presence check, so misses aren't counted.
  void UpdateActiveTagTime();

  // On a new local date, moves every tag's today to yesterday and starts
  // today at zero.
  void CheckDayRollover();

  // DeactivateToDiscovery, then clears m_ActiveUid and moves to kDiscovery.
  void HandleTagRemoved();

  DriverConfig m_Config;
  Transport m_Transport;
  hal::OutputLine* m_Ven;
  hal::OutputLine* m_Dwl;

  // The chip has one RF connection, so at most one tag is active at a time.
  // TODO(dcuomo56): add a setup routine (button press) that registers which
  // tag UIDs to track; for now any T2T that shows up gets a duration entry.
  std::optional<nci::Uid> m_ActiveUid{};
  std::map<nci::Uid, TagDurationInfo> m_TagDurationMap{};
  DriverState m_State{DriverState::kChipOff};
  std::chrono::steady_clock::time_point m_LastPollTime{};
  std::string m_Today{};  // local "YYYY-MM-DD"

  // From RF_INTF_ACTIVATED_NTF; -1 per READ, + CR bits / CORE_CONN_CREDITS_NTF.
  int m_Credits{0};
  int m_Misses{0};  // consecutive failed presence checks
};

}  // namespace nfc_phone_tracker::pn7160

#endif  // NFC_PHONE_TRACKER_PN7160_DRIVER_H_
