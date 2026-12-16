#include "app/app.h"

#include "app/utils.h"

namespace nfc_phone_tracker::app {

PhoneNFCTrackerApp::PhoneNFCTrackerApp() {
  InitTimezone();  // first: the NFC driver reads the local date
  InitSpiDriver();
  InitGpioPins();
  InitNfcDriver();
  InitTagSocket();
  InitDbConn();

  // Enter RF Discover Mode after everything has been created
  // This allows us to start the polling loop
  if (!m_nfc_driver->EnterRfDiscovery()) {
    throw std::runtime_error(
        "Failed to enter RF Discovery mode, aborting program");
  }
}

PhoneNFCTrackerApp::~PhoneNFCTrackerApp() = default;

void PhoneNFCTrackerApp::Poll() {
  std::cout << "Starting Tag Tracking Program" << std::endl;
  while (!m_exit) {
    if (!m_nfc_driver->TagPollFunction()) {
      if (!m_nfc_driver->RestartChip()) {
        throw std::runtime_error("Chip restart failed, aborting program");
      }
      continue;
    }

    const auto& tag = m_nfc_driver->GetActiveTag();
    m_nfc_tag_socket->WriteStringToSocket(tag.has_value() ? UidHex(*tag) : "");
    if (tag.has_value()) {
      CheckNewDay(*tag);
    }
    if (tag != m_last_tag) {
      HandleTagChange(tag);
    } else if (tag.has_value()) {
      UpdateStatus(*tag);
    }
  }

  if (m_last_tag.has_value()) {
    SaveTodayTime(*m_last_tag);
  }
  std::cout << "Stopping" << std::endl;
}

void PhoneNFCTrackerApp::CheckNewDay(const nci::Uid& uid) {
  auto info = m_nfc_driver->GetTagDuration(uid);
  if (info.today_date == m_last_date) {
    return;
  }
  // yesterday_date is empty if this tag wasn't seen before today.
  if (!m_last_date.empty() && !info.yesterday_date.empty()) {
    std::cout << TimeOfDay() << " New day " << info.today_date << ", tag "
              << UidHex(uid) << " yesterday (" << info.yesterday_date
              << "): " << FormatDuration(info.yesterday) << std::endl;
    m_db_conn->UpdateTagIdDuration(UidHex(uid), info.yesterday_date,
                                   FormatDurationForDb(info.yesterday));
  }
  m_last_date = info.today_date;
}

void PhoneNFCTrackerApp::HandleTagChange(const std::optional<nci::Uid>& tag) {
  if (m_last_tag.has_value()) {
    auto info = m_nfc_driver->GetTagDuration(*m_last_tag);
    std::cout << TimeOfDay() << " Tag " << UidHex(*m_last_tag)
              << " left, today: " << FormatDuration(info.today) << std::endl;
    SaveTodayTime(*m_last_tag);
  }
  if (tag.has_value()) {
    LoadSavedTime(*tag);
    auto info = m_nfc_driver->GetTagDuration(*tag);
    std::cout << TimeOfDay() << " Tag " << UidHex(*tag)
              << " on reader, today: " << FormatDuration(info.today)
              << std::endl;
  }
  m_last_tag = tag;
  m_last_status = std::chrono::steady_clock::now();
}

void PhoneNFCTrackerApp::UpdateStatus(const nci::Uid& uid) {
  auto now = std::chrono::steady_clock::now();
  if (now - m_last_status < kStatusUpdateInterval) {
    return;
  }
  auto info = m_nfc_driver->GetTagDuration(uid);
  std::cout << TimeOfDay() << " Tag " << UidHex(uid)
            << " still on reader, today: " << FormatDuration(info.today)
            << std::endl;
  SaveTodayTime(uid);
  m_last_status = now;
}

void PhoneNFCTrackerApp::LoadSavedTime(const nci::Uid& uid) {
  if (!m_loaded_tags.insert(uid).second) {
    return;  // already loaded this run
  }
  auto info = m_nfc_driver->GetTagDuration(uid);
  int saved_s = m_db_conn->GetTagIdDuration(UidHex(uid), info.today_date);
  m_nfc_driver->AddTagTime(uid, std::chrono::seconds(saved_s));
}

void PhoneNFCTrackerApp::SaveTodayTime(const nci::Uid& uid) {
  auto info = m_nfc_driver->GetTagDuration(uid);
  m_db_conn->UpdateTagIdDuration(UidHex(uid), info.today_date,
                                 FormatDurationForDb(info.today));
}

void PhoneNFCTrackerApp::InitTimezone() {
  setenv("TZ", kTimezone, 1);
  tzset();
}

void PhoneNFCTrackerApp::InitSpiDriver() {
  nfc_phone_tracker::hal::SpiConfig spi_driver_config{
      kSpiDevicePath, kSpiDeviceFq, kSpiMode, kSpiBitsPerWord};

  m_spi_driver =
      std::make_unique<nfc_phone_tracker::hal::LinuxSpi>(spi_driver_config);

  if (m_spi_driver == nullptr) {
    throw std::runtime_error("Failure to make Spi Driver");
  }
}

void PhoneNFCTrackerApp::InitGpioPins() {
  using namespace nfc_phone_tracker::hal;

  m_ven_line = std::make_unique<LinuxOutputLine>(kGpioDevicePath, kVenPin,
                                                 false, kVenPinName);
  if (m_ven_line == nullptr) {
    throw std::runtime_error("failure to make ven pin driver");
  }

  m_dwl_line = std::make_unique<LinuxOutputLine>(kGpioDevicePath, kDwlPin,
                                                 false, kDwlPinName);
  if (m_dwl_line == nullptr) {
    throw std::runtime_error("failure to make dwl pin driver");
  }

  m_irq_line =
      std::make_unique<LinuxIrqLine>(kGpioDevicePath, kIrqPin, kIrqPinName);
  if (m_irq_line == nullptr) {
    throw std::runtime_error("failure to make irq line driver");
  }
}

void PhoneNFCTrackerApp::InitNfcDriver() {
  using namespace nfc_phone_tracker::pn7160;
  DriverConfig nfc_driver_config{kPresenceCheckInterval, kPresenceMisses,
                                 kChipCommandTimeout, kMaxTimeouts,
                                 kStandbyDisabled};
  m_nfc_driver = std::make_unique<Driver>(nfc_driver_config, m_spi_driver.get(),
                                          m_ven_line.get(), m_dwl_line.get(),
                                          m_irq_line.get());
  if (m_nfc_driver == nullptr) {
    throw std::runtime_error("failure to make nfc chip driver");
  }
}

void PhoneNFCTrackerApp::InitTagSocket() {
  m_nfc_tag_socket =
      std::make_unique<nfc_phone_tracker::hal::Socket>(kSocketFileName);
  if (m_nfc_tag_socket == nullptr) {
    throw std::runtime_error("failure to make the tag comms socket");
  }
}

void PhoneNFCTrackerApp::InitDbConn() {
  const char* home = std::getenv("HOME");
  if (home == nullptr) {
    throw std::runtime_error("HOME is not set, aborting program");
  }
  m_db_conn = std::make_unique<nfc_phone_tracker::app::Sqlite3DbConnection>(
      std::string(home) + kDbFileName);
  if (m_db_conn == nullptr) {
    throw std::runtime_error("failure to make the sqlite3 db connection");
  }
}

}  // namespace nfc_phone_tracker::app