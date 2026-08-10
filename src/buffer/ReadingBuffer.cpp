#include "buffer/ReadingBuffer.hpp"

#include <sqlite3.h>

#include "util/Clock.hpp"

namespace amanzi::buffer {
namespace {

using amanzi::util::fromEpochMs;
using amanzi::util::toEpochMs;

// RAII wrapper around a prepared statement so every early-return path still
// finalizes it.
class Stmt {
public:
    Stmt(sqlite3* db, const std::string& sql) : db_(db) {
        if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt_, nullptr) != SQLITE_OK) {
            throw BufferError(std::string("failed to prepare statement: ") + sqlite3_errmsg(db_));
        }
    }
    ~Stmt() {
        if (stmt_) sqlite3_finalize(stmt_);
    }
    Stmt(const Stmt&) = delete;
    Stmt& operator=(const Stmt&) = delete;

    sqlite3_stmt* get() const { return stmt_; }

    void bindInt64(int idx, int64_t v) { sqlite3_bind_int64(stmt_, idx, v); }
    void bindDouble(int idx, double v) { sqlite3_bind_double(stmt_, idx, v); }
    void bindText(int idx, const std::string& v) {
        sqlite3_bind_text(stmt_, idx, v.c_str(), -1, SQLITE_TRANSIENT);
    }
    void bindNull(int idx) { sqlite3_bind_null(stmt_, idx); }

    // Steps once; returns true if a row is available (SQLITE_ROW).
    bool step() {
        int rc = sqlite3_step(stmt_);
        if (rc == SQLITE_ROW) return true;
        if (rc == SQLITE_DONE) return false;
        throw BufferError(std::string("failed to execute statement: ") + sqlite3_errmsg(db_));
    }

private:
    sqlite3* db_;
    sqlite3_stmt* stmt_ = nullptr;
};

void execOrThrow(sqlite3* db, const std::string& sql) {
    char* errMsg = nullptr;
    if (sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &errMsg) != SQLITE_OK) {
        std::string msg = errMsg ? errMsg : "unknown error";
        sqlite3_free(errMsg);
        throw BufferError("failed to execute '" + sql + "': " + msg);
    }
}

Reading readingFromRow(sqlite3_stmt* stmt) {
    Reading r;
    r.id = sqlite3_column_int64(stmt, 0);
    r.timestamp = fromEpochMs(sqlite3_column_int64(stmt, 1));
    r.flow_lpm = sqlite3_column_double(stmt, 2);
    r.pulse_count = static_cast<uint64_t>(sqlite3_column_int64(stmt, 3));
    r.shipped = sqlite3_column_int(stmt, 4) != 0;
    if (sqlite3_column_type(stmt, 5) != SQLITE_NULL) {
        r.shipped_at = fromEpochMs(sqlite3_column_int64(stmt, 5));
    }
    return r;
}

Alert alertFromRow(sqlite3_stmt* stmt) {
    Alert a;
    a.id = sqlite3_column_int64(stmt, 0);
    a.timestamp = fromEpochMs(sqlite3_column_int64(stmt, 1));
    a.type = alertTypeFromString(reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2)));
    a.subtype = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));
    a.severity = severityFromString(reinterpret_cast<const char*>(sqlite3_column_text(stmt, 4)));
    a.message = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 5));
    a.value = sqlite3_column_double(stmt, 6);
    a.threshold = sqlite3_column_double(stmt, 7);
    a.shipped = sqlite3_column_int(stmt, 8) != 0;
    if (sqlite3_column_type(stmt, 9) != SQLITE_NULL) {
        a.shipped_at = fromEpochMs(sqlite3_column_int64(stmt, 9));
    }
    return a;
}

constexpr const char* kReadingColumns =
    "id, ts_ms, flow_lpm, pulse_count, shipped, shipped_ts_ms";
constexpr const char* kAlertColumns =
    "id, ts_ms, type, subtype, severity, message, value, threshold, shipped, shipped_ts_ms";

}  // namespace

ReadingBuffer::ReadingBuffer(const std::string& dbPath) {
    if (sqlite3_open_v2(dbPath.c_str(), &db_,
                         SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX,
                         nullptr) != SQLITE_OK) {
        std::string msg = db_ ? sqlite3_errmsg(db_) : "unknown error";
        if (db_) sqlite3_close(db_);
        db_ = nullptr;
        throw BufferError("failed to open database '" + dbPath + "': " + msg);
    }
    // WAL + synchronous=FULL: survives a power loss without corrupting the
    // file or losing an fsync'd commit - important since this buffer is the
    // agent's only record of what happened while the network was down.
    execOrThrow(db_, "PRAGMA journal_mode=WAL;");
    execOrThrow(db_, "PRAGMA synchronous=FULL;");
    execOrThrow(db_, "PRAGMA foreign_keys=ON;");
    initSchema();
}

ReadingBuffer::~ReadingBuffer() {
    if (db_) sqlite3_close(db_);
}

void ReadingBuffer::initSchema() {
    execOrThrow(db_, R"sql(
        CREATE TABLE IF NOT EXISTS readings (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            ts_ms INTEGER NOT NULL,
            flow_lpm REAL NOT NULL,
            pulse_count INTEGER NOT NULL,
            shipped INTEGER NOT NULL DEFAULT 0,
            shipped_ts_ms INTEGER
        );
    )sql");
    execOrThrow(db_, "CREATE INDEX IF NOT EXISTS idx_readings_shipped ON readings(shipped, ts_ms, id);");
    execOrThrow(db_, "CREATE INDEX IF NOT EXISTS idx_readings_ts ON readings(ts_ms);");

    execOrThrow(db_, R"sql(
        CREATE TABLE IF NOT EXISTS alerts (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            ts_ms INTEGER NOT NULL,
            type TEXT NOT NULL,
            subtype TEXT NOT NULL,
            severity TEXT NOT NULL,
            message TEXT NOT NULL,
            value REAL NOT NULL DEFAULT 0,
            threshold REAL NOT NULL DEFAULT 0,
            shipped INTEGER NOT NULL DEFAULT 0,
            shipped_ts_ms INTEGER
        );
    )sql");
    execOrThrow(db_, "CREATE INDEX IF NOT EXISTS idx_alerts_shipped ON alerts(shipped, ts_ms, id);");

    execOrThrow(db_, R"sql(
        CREATE TABLE IF NOT EXISTS agent_state (
            key TEXT PRIMARY KEY,
            value TEXT NOT NULL
        );
    )sql");
}

int64_t ReadingBuffer::insertReading(const Reading& reading) {
    Stmt stmt(db_, "INSERT INTO readings (ts_ms, flow_lpm, pulse_count, shipped) VALUES (?, ?, ?, 0);");
    stmt.bindInt64(1, toEpochMs(reading.timestamp));
    stmt.bindDouble(2, reading.flow_lpm);
    stmt.bindInt64(3, static_cast<int64_t>(reading.pulse_count));
    stmt.step();
    return sqlite3_last_insert_rowid(db_);
}

int64_t ReadingBuffer::insertAlert(const Alert& alert) {
    Stmt stmt(db_, "INSERT INTO alerts (ts_ms, type, subtype, severity, message, value, threshold, shipped) "
                   "VALUES (?, ?, ?, ?, ?, ?, ?, 0);");
    stmt.bindInt64(1, toEpochMs(alert.timestamp));
    stmt.bindText(2, toString(alert.type));
    stmt.bindText(3, alert.subtype);
    stmt.bindText(4, toString(alert.severity));
    stmt.bindText(5, alert.message);
    stmt.bindDouble(6, alert.value);
    stmt.bindDouble(7, alert.threshold);
    stmt.step();
    return sqlite3_last_insert_rowid(db_);
}

std::vector<Reading> ReadingBuffer::fetchUnshippedReadings(int limit) const {
    Stmt stmt(db_, std::string("SELECT ") + kReadingColumns +
                       " FROM readings WHERE shipped = 0 ORDER BY ts_ms ASC, id ASC LIMIT ?;");
    stmt.bindInt64(1, limit);
    std::vector<Reading> out;
    while (stmt.step()) out.push_back(readingFromRow(stmt.get()));
    return out;
}

std::vector<Alert> ReadingBuffer::fetchUnshippedAlerts(int limit) const {
    Stmt stmt(db_, std::string("SELECT ") + kAlertColumns +
                       " FROM alerts WHERE shipped = 0 ORDER BY ts_ms ASC, id ASC LIMIT ?;");
    stmt.bindInt64(1, limit);
    std::vector<Alert> out;
    while (stmt.step()) out.push_back(alertFromRow(stmt.get()));
    return out;
}

void ReadingBuffer::markReadingShipped(int64_t id, util::SystemTimePoint when) {
    Stmt stmt(db_, "UPDATE readings SET shipped = 1, shipped_ts_ms = ? WHERE id = ?;");
    stmt.bindInt64(1, toEpochMs(when));
    stmt.bindInt64(2, id);
    stmt.step();
}

void ReadingBuffer::markAlertShipped(int64_t id, util::SystemTimePoint when) {
    Stmt stmt(db_, "UPDATE alerts SET shipped = 1, shipped_ts_ms = ? WHERE id = ?;");
    stmt.bindInt64(1, toEpochMs(when));
    stmt.bindInt64(2, id);
    stmt.step();
}

std::vector<Reading> ReadingBuffer::fetchReadingsSince(util::SystemTimePoint since,
                                                        util::SystemTimePoint until) const {
    Stmt stmt(db_, std::string("SELECT ") + kReadingColumns +
                       " FROM readings WHERE ts_ms >= ? AND ts_ms < ? ORDER BY ts_ms ASC, id ASC;");
    stmt.bindInt64(1, toEpochMs(since));
    stmt.bindInt64(2, toEpochMs(until));
    std::vector<Reading> out;
    while (stmt.step()) out.push_back(readingFromRow(stmt.get()));
    return out;
}

std::optional<Reading> ReadingBuffer::lastReading() const {
    Stmt stmt(db_, std::string("SELECT ") + kReadingColumns +
                       " FROM readings ORDER BY ts_ms DESC, id DESC LIMIT 1;");
    if (stmt.step()) return readingFromRow(stmt.get());
    return std::nullopt;
}

size_t ReadingBuffer::unshippedReadingCount() const {
    Stmt stmt(db_, "SELECT COUNT(*) FROM readings WHERE shipped = 0;");
    stmt.step();
    return static_cast<size_t>(sqlite3_column_int64(stmt.get(), 0));
}

size_t ReadingBuffer::unshippedAlertCount() const {
    Stmt stmt(db_, "SELECT COUNT(*) FROM alerts WHERE shipped = 0;");
    stmt.step();
    return static_cast<size_t>(sqlite3_column_int64(stmt.get(), 0));
}

std::optional<std::string> ReadingBuffer::getState(const std::string& key) const {
    Stmt stmt(db_, "SELECT value FROM agent_state WHERE key = ?;");
    stmt.bindText(1, key);
    if (stmt.step()) {
        return std::string(reinterpret_cast<const char*>(sqlite3_column_text(stmt.get(), 0)));
    }
    return std::nullopt;
}

void ReadingBuffer::setState(const std::string& key, const std::string& value) {
    Stmt stmt(db_, "INSERT INTO agent_state (key, value) VALUES (?, ?) "
                   "ON CONFLICT(key) DO UPDATE SET value = excluded.value;");
    stmt.bindText(1, key);
    stmt.bindText(2, value);
    stmt.step();
}

}  // namespace amanzi::buffer
