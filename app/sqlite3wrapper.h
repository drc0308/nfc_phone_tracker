#ifndef NFC_PHONE_TRACKER_APP_SQLITE3WRAPPER_H_
#define NFC_PHONE_TRACKER_APP_SQLITE3WRAPPER_H_

#include <string>

// Forward declaration to reduce namespace literring
struct sqlite3;

namespace nfc_phone_tracker::app {

/**
 * @brief An open SQLite database; closed on destruction.
 */
class Sqlite3DbConnection {
 public:
  /**
   * @brief Opens the database, creating the file if it doesn't exist.
   * @param db_file_name Path to the database file; its folder must exist.
   */
  explicit Sqlite3DbConnection(const std::string& db_file_name);

  /**
   * @brief Closes the database.
   */
  ~Sqlite3DbConnection();

  /**
   * @brief Inserts or updates a tag's total for one day.
   * @param tag_id Id of the tag to insert/update for
   * @param date date for that tag to insert/update for, "YYYY-MM-DD"
   * @param time_s the time in seconds to be updated
   * @return false if the write failed (the error is logged).
   */
  bool UpdateTagIdDuration(const std::string& tag_id, const std::string& date,
                           const int time_s);

  /**
   * @brief Reads a tag's saved total for one day.
   * @param tag_id Id of the tag
   * @param date "YYYY-MM-DD"
   * @return The saved seconds, or 0 if there's no row.
   * @throws std::runtime_error if the read fails, so a failed read can't let
   *         the next write overwrite the saved total.
   */
  int GetTagIdDuration(const std::string& tag_id, const std::string& date);

  // Don't want to allow copying or moving
  Sqlite3DbConnection(const Sqlite3DbConnection&) = delete;
  Sqlite3DbConnection& operator=(const Sqlite3DbConnection&) = delete;
  Sqlite3DbConnection(Sqlite3DbConnection&&) = delete;
  Sqlite3DbConnection& operator=(Sqlite3DbConnection&&) = delete;

 private:
  sqlite3* m_Db = nullptr;
};

}  // namespace nfc_phone_tracker::app

#endif  // NFC_PHONE_TRACKER_APP_SQLITE3WRAPPER_H_
