#include "pn7160/driver.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <exception>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include "nci/messages.h"
#include "nci/packet.h"

namespace nfc_phone_tracker::pn7160 {
namespace {

using std::chrono::milliseconds;
using Clock = std::chrono::steady_clock;

constexpr milliseconds kVenOffTime{20};  // VEN low long enough to reset
constexpr milliseconds kBootTime{50};    // VEN high to first command
constexpr std::chrono::seconds kSkipBackoff{1};

// Normal events (arrivals, removals, skips) go to stdout; failures to
// stderr.
void LogInfo(const std::string& message) {
  std::cout << "pn7160: " << message << '\n';
}

void LogError(const std::string& message) {
  std::cerr << "pn7160 error: " << message << '\n';
}

// "04 A1 B2" style, for UIDs and message headers in logs.
std::string Hex(const std::vector<uint8_t>& bytes) {
  std::string out;
  char byte[4];
  for (auto b : bytes) {
    std::snprintf(byte, sizeof(byte), "%02X ", b);
    out += byte;
  }
  if (!out.empty()) {
    out.pop_back();
  }
  return out;
}

// The first two header bytes, e.g. "41 03" for RF_DISCOVER_RSP.
std::string HeaderHex(nci::MessageType mt, uint8_t gid, uint8_t oid) {
  return Hex(
      {static_cast<uint8_t>((static_cast<uint8_t>(mt) << 5) | gid), oid});
}

// Logs why a response is missing or not OK; true if it's OK.
bool CheckResponse(const std::optional<nci::Packet>& response,
                   const std::string& expected) {
  if (!response.has_value()) {
    LogError("no response " + expected);
    return false;
  }
  if (!nci::IsStatusOk(*response)) {
    LogError("response " + expected + " failed: " + Hex(response->payload));
    return false;
  }
  return true;
}

// Today's local date as "YYYY-MM-DD", or "" if the clock isn't set yet (the
// Pi has no RTC, so it boots with an old date until NTP syncs).
std::string LocalDate() {
  std::time_t now = std::time(nullptr);
  std::tm* local = std::localtime(&now);
  if (local == nullptr || local->tm_year + 1900 < 2025) {
    return "";
  }
  char text[16];
  std::strftime(text, sizeof(text), "%F", local);
  return text;
}

}  // namespace

Driver::Driver(const DriverConfig& config, hal::Spi* spi, hal::OutputLine* ven,
               hal::OutputLine* dwl, hal::IrqLine* irq)
    : m_Config(config), m_Transport(spi, irq), m_Ven(ven), m_Dwl(dwl) {
  if (m_Ven == nullptr || m_Dwl == nullptr) {
    throw std::invalid_argument("Driver: null ven or dwl");
  }
  m_Today = LocalDate();
  if (m_Today.empty()) {
    throw std::runtime_error("Driver: system clock not set (date before 2025)");
  }
  // Whatever goes wrong, leave the chip off.
  try {
    if (!SetupNfcChip()) {
      throw std::runtime_error("PN7160 setup failed");
    }
  } catch (const std::exception& e) {
    LogError(std::string("setup failed: ") + e.what());
    ShutDownChip();
    throw;
  }
}

Driver::~Driver() {
  try {
    ShutDownChip();
  } catch (...) {
    // Destructors must not throw; the chip powers off with the process.
  }
}

bool Driver::EnterRfDiscovery() {
  if (m_State != DriverState::kInit) {
    return false;
  }
  SendPacket(nci::RfDiscoverCmd());
  if (!HandleRfDiscoveryResponse()) {
    ShutDownChip();
    return false;
  }
  m_State = DriverState::kDiscovery;
  return true;
}

bool Driver::TagPollFunction() {
  if (m_State == DriverState::kChipOff || m_State == DriverState::kInit) {
    return true;  // not polling
  }
  CheckDayRollover();
  try {
    if (m_State == DriverState::kDiscovery) {
      TagPollFunctionDiscovery();
    } else {
      TagPollFunctionActive();
    }
  } catch (const std::system_error&) {
    throw;  // SPI/GPIO failure: restarting the chip won't fix it
  } catch (const std::runtime_error& e) {
    LogError(e.what());
    return false;
  }
  return true;
}

bool Driver::RestartChip() {
  LogInfo("restarting the chip");
  m_ActiveUid.reset();
  m_State = DriverState::kChipOff;
  if (!SetupNfcChip() || !EnterRfDiscovery()) {
    ShutDownChip();
    return false;
  }
  return true;
}

void Driver::ShutDownChip() {
  LogInfo("shutting down");
  m_Ven->Set(false);
  m_ActiveUid.reset();
  m_State = DriverState::kChipOff;
}

TagDurationInfo Driver::GetTagDuration(const nci::Uid& uid) const {
  auto it = m_TagDurationMap.find(uid);
  if (it == m_TagDurationMap.end()) {
    return TagDurationInfo{m_Today, TagDuration::zero(), "",
                           TagDuration::zero()};
  }

  auto info = it->second;
  // Live time is only added while checks pass; time since the last good
  // check isn't counted until the next one confirms the tag is still there.
  if (m_ActiveUid == uid && m_Misses == 0) {
    info.today += Clock::now() - m_LastPollTime;
  }
  return info;
}

void Driver::AddTagTime(const nci::Uid& uid, TagDuration time) {
  if (m_TagDurationMap.find(uid) == m_TagDurationMap.end()) {
    m_TagDurationMap[uid] =
        TagDurationInfo{m_Today, TagDuration::zero(), "", TagDuration::zero()};
  }
  m_TagDurationMap[uid].today += time;
}

void Driver::TagPollFunctionDiscovery() {
  auto packet = m_Transport.Receive(m_Config.presence_interval);
  if (!packet.has_value()) {
    return;
  }
  switch (nci::MakeMessageId(packet->mt, packet->gid, packet->oid)) {
    case nci::kRfIntfActivatedNtf: {
      // Only one card answered.
      auto tag = HandleRfIntfActivatedNtf(*packet);
      if (tag.protocol == nci::RfProtocol::kT2T) {
        HandleTagPresenceTransition(tag.uid);
      } else {
        LogInfo("skipping card with protocol " +
                Hex({static_cast<uint8_t>(tag.protocol)}));
        SkipTag();
      }
      break;
    }
    case nci::kRfDiscoverNtf: {
      // Several cards answered; the chip waits for us to pick one.
      auto tag = HandleRfDiscoverNtf(*packet);
      if (tag.has_value() && SelectTag(tag->discovery_id)) {
        HandleTagPresenceTransition(tag->uid);
      } else {
        LogInfo("no Ultralight selected from the card list");
        SkipTag();
      }
      break;
    }
    case nci::kCoreResetNtf:
      throw std::runtime_error("PN7160 reset unexpectedly");
    default:
      LogInfo("ignored " + HeaderHex(packet->mt, packet->gid, packet->oid) +
              ": " + Hex(packet->payload));
      break;
  }
}

void Driver::TagPollFunctionActive() {
  std::this_thread::sleep_for(m_Config.presence_interval);
  if (PresenceCheck()) {
    m_Misses = 0;
    UpdateActiveTagTime();
    return;
  }
  ++m_Misses;
  LogInfo("presence check missed (" + std::to_string(m_Misses) + "/" +
          std::to_string(m_Config.presence_misses) + ")");
  if (m_Misses >= m_Config.presence_misses) {
    HandleTagRemoved();
  }
}

std::optional<nci::Packet> Driver::WaitFor(nci::MessageType mt, uint8_t gid,
                                           uint8_t oid, milliseconds timeout) {
  while (true) {
    auto packet = m_Transport.Receive(timeout);
    if (!packet.has_value()) {
      return std::nullopt;
    }
    CountCredits(*packet);
    if (packet->mt == mt && packet->gid == gid && packet->oid == oid) {
      return packet;
    }
    SkipPacket(*packet, " while waiting for " + HeaderHex(mt, gid, oid));
  }
}

void Driver::SendPacket(const nci::Packet& packet) {
  // IRQ high means the chip has a packet waiting; read it before writing so
  // the write doesn't collide with it.
  while (auto pending = m_Transport.TryReceive()) {
    CountCredits(*pending);
    SkipPacket(*pending, " before sending");
  }
  m_Transport.Send(packet);
}

void Driver::CountCredits(const nci::Packet& packet) {
  // Credits come back in one of two ways: CR bits on a data packet, or a
  // CORE_CONN_CREDITS_NTF. A packet is never both.
  if (packet.mt == nci::MessageType::kData) {
    m_Credits += packet.credits;
  } else if (auto credits = nci::ParseCredits(packet)) {
    m_Credits += *credits;
  }
}

void Driver::SkipPacket(const nci::Packet& packet, const std::string& context) {
  auto id = nci::MakeMessageId(packet.mt, packet.gid, packet.oid);
  if (id == nci::kCoreResetNtf) {
    throw std::runtime_error("PN7160 reset unexpectedly");
  }
  if (id != nci::kCoreConnCreditsNtf) {
    LogInfo("ignored " + HeaderHex(packet.mt, packet.gid, packet.oid) + ": " +
            Hex(packet.payload) + context);
  }
}

bool Driver::SendCommand(const nci::Packet& command) {
  SendPacket(command);
  auto response = WaitFor(nci::MessageType::kResponse, command.gid, command.oid,
                          m_Config.command_timeout);
  return CheckResponse(response, HeaderHex(nci::MessageType::kResponse,
                                           command.gid, command.oid));
}

bool Driver::SetupNfcChip() {
  m_Dwl->Set(false);
  m_Ven->Set(false);
  std::this_thread::sleep_for(kVenOffTime);
  m_Ven->Set(true);
  std::this_thread::sleep_for(kBootTime);

  // Drop anything the chip sent while booting.
  while (m_Transport.TryReceive().has_value()) {
  }

  if (!SendCommand(nci::CoreResetCmd())) {
    return false;
  }
  if (!WaitFor(nci::MessageType::kNotification, nci::kGidCore,
               nci::kOidCoreReset, m_Config.command_timeout)) {
    LogError("no CORE_RESET_NTF");
    return false;
  }
  if (!SendCommand(nci::CoreInitCmd())) {
    return false;
  }
  if (!SendCommand(nci::NxpPropActCmd())) {
    return false;
  }
  if (m_Config.disable_standby && !SendCommand(nci::StandbyOffCmd())) {
    return false;
  }
  m_State = DriverState::kInit;
  return true;
}

bool Driver::HandleRfDiscoveryResponse() {
  auto response = WaitFor(nci::MessageType::kResponse, nci::kGidRf,
                          nci::kOidRfDiscover, m_Config.command_timeout);
  return CheckResponse(response, "41 03 (RF_DISCOVER)");
}

TagInfo Driver::HandleRfIntfActivatedNtf(const nci::Packet& packet) {
  TagInfo tag;
  auto ntf = nci::ParseIntfActivatedNtf(packet);
  if (!ntf.has_value()) {
    LogError("malformed RF_INTF_ACTIVATED_NTF: " + Hex(packet.payload));
    return tag;  // kUndetermined, so it gets skipped
  }
  tag.protocol = ntf->protocol;
  tag.uid = ntf->uid;
  m_Credits = ntf->initial_credits;
  return tag;
}

std::optional<TagInfo> Driver::HandleRfDiscoverNtf(const nci::Packet& first) {
  std::optional<TagInfo> chosen;
  bool chosen_is_known = false;
  auto ntf = nci::ParseDiscoverNtf(first);
  // Read the whole list: the chip only accepts a select after the last one.
  while (ntf.has_value()) {
    if (ntf->protocol == nci::RfProtocol::kT2T) {
      bool known = m_TagDurationMap.find(ntf->uid) != m_TagDurationMap.end();
      if (!chosen.has_value() || (known && !chosen_is_known)) {
        chosen = TagInfo{ntf->discovery_id, ntf->protocol, ntf->uid};
        chosen_is_known = known;
      }
    }
    if (ntf->last) {
      break;
    }
    auto next = WaitFor(nci::MessageType::kNotification, nci::kGidRf,
                        nci::kOidRfDiscover, m_Config.command_timeout);
    if (!next.has_value()) {
      LogError("card list ended without a last RF_DISCOVER_NTF");
      break;
    }
    ntf = nci::ParseDiscoverNtf(*next);
  }
  return chosen;
}

bool Driver::SelectTag(uint8_t discovery_id) {
  if (!SendCommand(nci::RfDiscoverSelectCmd(discovery_id))) {
    return false;
  }
  auto ntf = WaitFor(nci::MessageType::kNotification, nci::kGidRf,
                     nci::kOidRfIntfActivated, m_Config.command_timeout);
  if (!ntf.has_value()) {
    LogError("no RF_INTF_ACTIVATED_NTF after select");
    return false;
  }
  return HandleRfIntfActivatedNtf(*ntf).protocol == nci::RfProtocol::kT2T;
}

void Driver::SkipTag() {
  // Works from Poll Active and from waiting for a select. A 61 06 that
  // follows is skipped by the next WaitFor.
  SendCommand(nci::RfDeactivateCmd(nci::DeactivationType::kIdle));
  m_State = DriverState::kInit;
  std::this_thread::sleep_for(kSkipBackoff);
  EnterRfDiscovery();
}

bool Driver::PresenceCheck() {
  if (m_Credits <= 0) {
    // A credit may still be on its way from the last READ.
    WaitFor(nci::MessageType::kNotification, nci::kGidCore,
            nci::kOidCoreConnCredits, m_Config.presence_interval);
    if (m_Credits <= 0) {
      LogError("no credits for a presence check");
      return false;
    }
  }
  SendPacket(nci::T2tReadData(0));
  --m_Credits;
  auto reply = WaitFor(nci::MessageType::kData, nci::kRfConnId, 0,
                       m_Config.presence_interval);
  if (!reply.has_value()) {
    LogInfo("no READ reply");  // tag gone, or out of range for this check
    return false;
  }
  if (!nci::IsT2tReadOk(*reply)) {
    LogInfo("READ failed: " + Hex(reply->payload));
    return false;
  }
  return true;
}

bool Driver::DeactivateToDiscovery() {
  if (!SendCommand(nci::RfDeactivateCmd(nci::DeactivationType::kDiscovery))) {
    return false;
  }
  auto ntf = WaitFor(nci::MessageType::kNotification, nci::kGidRf,
                     nci::kOidRfDeactivate, m_Config.command_timeout);
  if (!ntf.has_value()) {
    LogError("no RF_DEACTIVATE_NTF");
    return false;
  }
  return true;
}

void Driver::HandleTagPresenceTransition(const nci::Uid& uid) {
  if (m_TagDurationMap.find(uid) == m_TagDurationMap.end()) {
    m_TagDurationMap[uid] =
        TagDurationInfo{m_Today, TagDuration::zero(), "", TagDuration::zero()};
  }
  LogInfo("tag arrived: " + Hex(uid));
  m_ActiveUid = uid;
  m_LastPollTime = Clock::now();
  m_Misses = 0;
  m_State = DriverState::kTagActive;
}

void Driver::UpdateActiveTagTime() {
  if (!m_ActiveUid.has_value()) {
    return;
  }
  auto now = Clock::now();
  m_TagDurationMap[*m_ActiveUid].today += now - m_LastPollTime;
  m_LastPollTime = now;
}

void Driver::CheckDayRollover() {
  auto date = LocalDate();
  if (date.empty() || date == m_Today) {
    return;  // "": clock jumped back before 2025; keep the current day
  }
  // Credit the active visit up to now, so it lands on the old day. Skipped
  // during misses, matching GetTagDuration.
  if (m_ActiveUid.has_value() && m_Misses == 0) {
    UpdateActiveTagTime();
  }
  for (auto& [uid, info] : m_TagDurationMap) {
    info.yesterday_date = info.today_date;
    info.yesterday = info.today;
    info.today_date = date;
    info.today = TagDuration::zero();
  }
  m_Today = date;
  LogInfo("new day: " + date);
}

void Driver::HandleTagRemoved() {
  LogInfo("tag removed: " + Hex(*m_ActiveUid));
  m_ActiveUid.reset();
  m_State = DriverState::kDiscovery;
  if (!DeactivateToDiscovery()) {
    SkipTag();  // chip state unknown: restart discovery from Idle
  }
}

}  // namespace nfc_phone_tracker::pn7160
