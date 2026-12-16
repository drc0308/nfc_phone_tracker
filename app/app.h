#ifndef NFC_PHONE_TRACKER_APP_H_
#define NFC_PHONE_TRACKER_APP_H_

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <exception>
#include <iostream>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>

#include "app/config.h"
#include "app/sqlite3wrapper.h"
#include "hal/gpio.h"
#include "hal/socket.h"
#include "hal/spi.h"
#include "nci/messages.h"
#include "pn7160/driver.h"

namespace nfc_phone_tracker::app {

class PhoneNFCTrackerApp {
 public:
  PhoneNFCTrackerApp();
  ~PhoneNFCTrackerApp();

  // Don't need any move or copy constructors
  PhoneNFCTrackerApp(const PhoneNFCTrackerApp&) = delete;
  PhoneNFCTrackerApp& operator=(const PhoneNFCTrackerApp&) = delete;
  PhoneNFCTrackerApp(PhoneNFCTrackerApp&&) = delete;
  PhoneNFCTrackerApp& operator=(PhoneNFCTrackerApp&&) = delete;

  /**
   * @brief Tracks tags until Exit() is called.
   * @throws std::runtime_error if the chip can't be restarted.
   * @throws std::system_error if an SPI, GPIO or socket call fails.
   */
  void Poll();

  /**
   * @brief Makes Poll() return after its current pass.
   * @note Safe to call from a signal handler.
   */
  void Exit() {
    m_exit = true;
  }

 private:
  // Init Functions
  void InitTimezone();
  void InitSpiDriver();
  void InitGpioPins();
  void InitNfcDriver();
  void InitTagSocket();
  void InitDbConn();

  // Poll Functions
  // On a date change, saves the tag's final total for yesterday.
  void CheckNewDay(const nci::Uid& uid);
  // Saves the tag that left, loads the one that arrived.
  void HandleTagChange(const std::optional<nci::Uid>& tag);
  // Prints and saves the tag's time every kStatusUpdateInterval.
  void UpdateStatus(const nci::Uid& uid);
  // Adds the total saved before a restart, the first time a tag is seen.
  void LoadSavedTime(const nci::Uid& uid);
  void SaveTodayTime(const nci::Uid& uid);

  // Exit variable for main loop
  std::atomic<bool> m_exit{false};

  // Drivers
  std::unique_ptr<nfc_phone_tracker::hal::LinuxSpi> m_spi_driver{nullptr};
  std::unique_ptr<nfc_phone_tracker::hal::LinuxOutputLine> m_ven_line{nullptr};
  std::unique_ptr<nfc_phone_tracker::hal::LinuxOutputLine> m_dwl_line{nullptr};
  std::unique_ptr<nfc_phone_tracker::hal::LinuxIrqLine> m_irq_line{nullptr};
  std::unique_ptr<nfc_phone_tracker::pn7160::Driver> m_nfc_driver{nullptr};
  std::unique_ptr<nfc_phone_tracker::hal::Socket> m_nfc_tag_socket{nullptr};
  std::unique_ptr<nfc_phone_tracker::app::Sqlite3DbConnection> m_db_conn{
      nullptr};

  // Polling state
  std::optional<nci::Uid> m_last_tag;
  std::chrono::steady_clock::time_point m_last_status;
  std::string m_last_date;
  std::set<nci::Uid> m_loaded_tags;
};
}  // namespace nfc_phone_tracker::app

#endif