#ifndef NFC_PHONE_TRACKER_APP_CONFIG_H_
#define NFC_PHONE_TRACKER_APP_CONFIG_H_

#include <chrono>
#include <cstdint>

namespace nfc_phone_tracker::app {

// SPI App Level Constants
constexpr const char* kSpiDevicePath = "/dev/spidev0.0";
constexpr uint32_t kSpiDeviceFq = 1'000'000;
constexpr uint8_t kSpiMode = 0;
constexpr uint8_t kSpiBitsPerWord = 8;

// GPIO App Level Contents
constexpr const char* kGpioDevicePath = "/dev/gpiochip0";
constexpr int kIrqPin = 23;
constexpr const char* kIrqPinName = "pn7160-irq";
constexpr int kVenPin = 24;
constexpr const char* kVenPinName = "pn7160-ven";
constexpr int kDwlPin =
    25;  // Download Pin for firmware updates (not using for now)
constexpr const char* kDwlPinName = "pn7160-dwl";

// Socket App Level Constants
constexpr const char* kSocketFileName = "/tmp/nfc-tracker.sock";

// DB App Level Constants (will be appended to the std::getenv("HOME") at
// runtime )
constexpr const char* kDbFileName = "/nfc_tracker/tracker.db";

// PN Driver Level COnstants
constexpr std::chrono::milliseconds kPresenceCheckInterval{200};
constexpr int kPresenceMisses = 5;
constexpr std::chrono::milliseconds kChipCommandTimeout{1000};
constexpr int kMaxTimeouts = 5;
constexpr bool kStandbyDisabled = true;

// App Level Constants
constexpr std::chrono::minutes kStatusUpdateInterval{1};
// Decides when a day starts; web/app.py's TIMEZONE must match.
constexpr const char* kTimezone = "America/New_York";

}  // namespace nfc_phone_tracker::app

#endif  // NFC_PHONE_TRACKER_APP_CONFIG_H_
