#include "app/sqlite3wrapper.h"

#include <sqlite3.h>

#include <iostream>
#include <stdexcept>
#include <string>

namespace nfc_phone_tracker::app {

Sqlite3DbConnection::Sqlite3DbConnection(const std::string& db_file_name) {
  int ret = sqlite3_open(db_file_name.c_str(), &m_Db);
  if (ret != SQLITE_OK) {
    std::string error = sqlite3_errmsg(m_Db);
    sqlite3_close(m_Db);
    throw std::runtime_error("Issue opening database " + db_file_name + ": " +
                             error);
  }
  // Set timeout to wait on busy
  sqlite3_busy_timeout(m_Db, 1000);

  const char* setup =
      "CREATE TABLE IF NOT EXISTS tag_table ("
      "  tag_id TEXT NOT NULL,"
      "  date TEXT NOT NULL,"
      "  time_s INTEGER NOT NULL,"
      "  PRIMARY KEY (tag_id, date));";
  char* setup_error = nullptr;
  ret = sqlite3_exec(m_Db, setup, nullptr, nullptr, &setup_error);
  if (ret != SQLITE_OK) {
    std::string error = setup_error;
    sqlite3_free(setup_error);
    sqlite3_close(m_Db);
    throw std::runtime_error("Issue setting up database " + db_file_name +
                             ": " + error);
  }
}

Sqlite3DbConnection::~Sqlite3DbConnection() {
  sqlite3_close(m_Db);
}

bool Sqlite3DbConnection::UpdateTagIdDuration(const std::string& tag_id,
                                              const std::string& date,
                                              const int time_s) {
  // Insert the row, or update time_s if this tag already has one for date.
  const char* upsert =
      "INSERT INTO tag_table (tag_id, date, time_s) VALUES (?, ?, ?) "
      "ON CONFLICT (tag_id, date) DO UPDATE SET time_s = excluded.time_s;";
  sqlite3_stmt* statement = nullptr;
  int ret = sqlite3_prepare_v2(m_Db, upsert, -1, &statement, nullptr);
  if (ret == SQLITE_OK) {
    sqlite3_bind_text(statement, 1, tag_id.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 2, date.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(statement, 3, time_s);
    ret = sqlite3_step(statement);
  }
  sqlite3_finalize(statement);

  if (ret != SQLITE_DONE) {
    std::cerr << "Issue updating " << tag_id << " for " << date << ": "
              << sqlite3_errmsg(m_Db) << std::endl;
    return false;
  }
  return true;
}

int Sqlite3DbConnection::GetTagIdDuration(const std::string& tag_id,
                                          const std::string& date) {
  const char* select =
      "SELECT time_s FROM tag_table WHERE tag_id = ? AND date = ?;";
  sqlite3_stmt* statement = nullptr;
  int time_s = 0;
  int ret = sqlite3_prepare_v2(m_Db, select, -1, &statement, nullptr);
  if (ret == SQLITE_OK) {
    sqlite3_bind_text(statement, 1, tag_id.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 2, date.c_str(), -1, SQLITE_TRANSIENT);
    ret = sqlite3_step(statement);
    // SQLITE_ROW: found it; SQLITE_DONE: no row, so 0.
    if (ret == SQLITE_ROW) {
      time_s = sqlite3_column_int(statement, 0);
    }
  }
  sqlite3_finalize(statement);

  if (ret != SQLITE_ROW && ret != SQLITE_DONE) {
    throw std::runtime_error("Issue reading " + tag_id + " for " + date + ": " +
                             sqlite3_errmsg(m_Db));
  }
  return time_s;
}

}  // namespace nfc_phone_tracker::app
