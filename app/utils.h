#ifndef NFC_PHONE_TRACKER_APP_UTILS_H_
#define NFC_PHONE_TRACKER_APP_UTILS_H_

#include <string>

#include "nci/messages.h"
#include "pn7160/driver.h"

namespace nfc_phone_tracker::app {

/**
 * @brief Formats a UID as hex without spaces, e.g. "04A1B2C3D4E5F6".
 * @param uid The tag's UID.
 * @return The hex string, as used for the database and the socket.
 */
std::string UidHex(const nci::Uid& uid);

/**
 * @brief Current local time of day, for log lines.
 * @return "HH:MM:SS".
 */
std::string TimeOfDay();

/**
 * @brief Formats a duration for log lines.
 * @param duration The time to format.
 * @return e.g. "1h 02m 03s".
 */
std::string FormatDuration(pn7160::TagDuration duration);

/**
 * @brief Converts a duration to the database's unit.
 * @param duration The time to convert.
 * @return Whole seconds.
 */
int FormatDurationForDb(pn7160::TagDuration duration);

}  // namespace nfc_phone_tracker::app

#endif  // NFC_PHONE_TRACKER_APP_UTILS_H_
