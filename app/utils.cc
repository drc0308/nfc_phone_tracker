#include "app/utils.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <string>

namespace nfc_phone_tracker::app {

std::string UidHex(const nci::Uid& uid) {
  std::string out;
  char byte[4];
  for (uint8_t b : uid) {
    std::snprintf(byte, sizeof(byte), "%02X", b);
    out += byte;
  }
  return out;
}

std::string TimeOfDay() {
  std::time_t now = std::time(nullptr);
  char text[16];
  std::strftime(text, sizeof(text), "%H:%M:%S", std::localtime(&now));
  return text;
}

std::string FormatDuration(pn7160::TagDuration duration) {
  auto total = std::chrono::duration_cast<std::chrono::seconds>(duration);
  char text[32];
  std::snprintf(text, sizeof(text), "%ldh %02ldm %02lds",
                static_cast<long>(total.count() / 3600),
                static_cast<long>(total.count() / 60 % 60),
                static_cast<long>(total.count() % 60));
  return text;
}

int FormatDurationForDb(pn7160::TagDuration duration) {
  return std::chrono::duration_cast<std::chrono::seconds>(duration).count();
}

}  // namespace nfc_phone_tracker::app
