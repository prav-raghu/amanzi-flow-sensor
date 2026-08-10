#pragma once

#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "buffer/Reading.hpp"

struct sqlite3;

namespace amanzi::buffer {

class BufferError : public std::runtime_error {
public:
    explicit BufferError(const std::string& msg) : std::runtime_error(msg) {}
};

// SQLite-backed local buffer. This is the agent's source of truth: readings
// and alerts are always written here first (WAL journal, synchronous=FULL),
// independent of MQTT connectivity. Shipped rows are marked, never deleted,
// so the local file retains full history for audit/replay.
class ReadingBuffer {
public:
    explicit ReadingBuffer(const std::string& dbPath);
    ~ReadingBuffer();

    ReadingBuffer(const ReadingBuffer&) = delete;
    ReadingBuffer& operator=(const ReadingBuffer&) = delete;

    // Inserts a row and returns its assigned id. Throws BufferError on failure.
    int64_t insertReading(const Reading& reading);
    int64_t insertAlert(const Alert& alert);

    // Oldest-first (by timestamp then id), for in-order shipping.
    std::vector<Reading> fetchUnshippedReadings(int limit) const;
    std::vector<Alert> fetchUnshippedAlerts(int limit) const;

    void markReadingShipped(int64_t id, util::SystemTimePoint when);
    void markAlertShipped(int64_t id, util::SystemTimePoint when);

    // Inclusive of `since`, exclusive of `until`; oldest-first. Used by the
    // detection engine to look back over the buffered (not raw) history.
    std::vector<Reading> fetchReadingsSince(util::SystemTimePoint since, util::SystemTimePoint until) const;

    std::optional<Reading> lastReading() const;

    size_t unshippedReadingCount() const;
    size_t unshippedAlertCount() const;

    // Small generic key/value store, used to persist agent state across
    // restarts (e.g. last-seen wall-clock time, for tamper detection).
    std::optional<std::string> getState(const std::string& key) const;
    void setState(const std::string& key, const std::string& value);

private:
    sqlite3* db_ = nullptr;
    void initSchema();
};

}  // namespace amanzi::buffer
