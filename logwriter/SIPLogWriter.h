//
// Created by dkueh on 05.11.2025.
//

#ifndef SIP_PARSER_SIPLOGWRITER_H
#define SIP_PARSER_SIPLOGWRITER_H

#include <atomic>
#include <string>
#include <filesystem>
#include <optional>
#include <chrono>
#include <cstring>
#include <algorithm>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <deque>

#include "ILogWriter.h"


/**
 * @brief Configuration for SIPLogWriter.
 */
struct LogConfig {
    /// Directory for the log files. std::nullopt selects the platform default
    /// (see SIPLogWriter::resolve_default_log_dir()); an empty path is rejected.
    std::optional<std::filesystem::path> log_dir;
    LogLevel level = LogLevel::Warn;                        ///< Minimum level written.
    std::uint8_t max_log_files = 10;                        ///< Retention limit. Not used yet (rotation pending).
    std::uint64_t max_logfile_size = 50ull * 1024 * 1024;   ///< Rotation threshold in bytes. Not used yet.
};

/**
 * @brief Owned, fixed-size copy of a single log call.
 *
 * log() runs in the caller's thread and must not keep the passed string_views,
 * so all data is copied into this record before it is queued for the backend
 * thread. Fixed-size buffers avoid heap allocation and allow the record to be
 * stored in ring-buffer slots later on.
 *
 * Texts are not null-terminated; their length is stored separately. Texts longer
 * than the buffer are truncated without marker.
 */
struct LogRecord {
    std::chrono::system_clock::time_point timestamp{};  ///< Time of the log() call.
    LogLevel level{};                                   ///< Severity.
    std::uint8_t source_len{};                          ///< Used bytes in source.
    std::uint16_t msg_len{};                            ///< Used bytes in msg.
    char source[32]{};                                  ///< Module name, truncated to 32 bytes.
    char msg[512]{};                                    ///< Message text, truncated to 512 bytes.

    /**
     * @brief Builds a record by copying source and message, truncating if necessary.
     * @param tp Timestamp of the log call.
     * @param lvl Severity.
     * @param src Module name; at most sizeof(source) bytes are copied.
     * @param text Message; at most sizeof(msg) bytes are copied.
     */
    static LogRecord make(std::chrono::system_clock::time_point tp, LogLevel lvl, std::string_view src, std::string_view text) noexcept {
        LogRecord r;
        r.timestamp = tp;
        r.level     = lvl;

        const auto s = std::min(src.size(), sizeof(r.source));
        std::memcpy(r.source, src.data(), s);
        r.source_len = static_cast<std::uint8_t>(s);

        const auto m = std::min(text.size(), sizeof(r.msg));
        std::memcpy(r.msg, text.data(), m);
        r.msg_len = static_cast<std::uint16_t>(m);

        return r;
    }

    /// @brief View on the used part of source; valid as long as the record lives.
    std::string_view source_view() const noexcept { return {source, source_len }; }
    /// @brief View on the used part of msg; valid as long as the record lives.
    std::string_view msg_view() const noexcept { return {msg, msg_len }; }
};

/**
 * @brief Asynchronous file logger implementing ILogWriter.
 *
 * On construction the log directory is validated, a new log file named
 * sipx_YYYYMMDD_HHMMSS_mmm.log (UTC) is created and kept open, and a backend
 * thread is started.
 *
 * log() filters by level, copies the call into a LogRecord and queues it; it
 * never touches the file. The backend thread takes all queued records at once,
 * formats them with format_line() and writes them to the file without holding
 * the lock.
 *
 * Line format:
 * @code
 * 2026-12-08T13:01:00.123Z WARN  [parser]: Incomplete SIP-Message received
 * @endcode
 *
 * @note log() and flush() are thread-safe.
 * @note The logger must outlive every module using it. Destruction writes all
 *       pending records, stops the backend thread and closes the file.
 * @note Write errors are counted, never thrown.
 * @todo Lock-free per-thread ring buffers instead of the mutex-protected queue.
 * @todo Write buffer with flush on full buffer / every second / immediately for Error+.
 * @todo Overload handling, size-based rotation and retention, syslog sink, signal handling.
 */
class SIPLogWriter final : public ILogWriter {
public:
    /**
     * @brief Validates the log directory, creates the log file and starts the backend thread.
     *
     * A given log_dir must exist. Without log_dir the platform default is used
     * and created if missing.
     *
     * @param config Logger configuration.
     * @throws std::invalid_argument log_dir is set but empty.
     * @throws std::runtime_error No default directory could be resolved.
     * @throws std::filesystem::filesystem_error Directory missing/inaccessible, not a
     *         directory, or the log file cannot be opened (error code from the OS).
     */
    explicit SIPLogWriter(const LogConfig& config);

    /// @brief Writes all pending records, joins the backend thread and closes the file.
    ~SIPLogWriter() override;
    SIPLogWriter(const SIPLogWriter&) = delete;
    SIPLogWriter& operator=(const SIPLogWriter&) = delete;

    /// @brief true if lvl is at or above the configured level.
    [[nodiscard]] bool is_enabled(const LogLevel lvl) const noexcept override { return lvl >= m_log_level; }

    /**
     * @brief Queues a message for the backend thread.
     *
     * Messages below the configured level are dropped immediately. The timestamp
     * is taken here, not when the record is written.
     */
    void log(LogLevel lvl, std::string_view source_module, std::string_view msg) override;

    /// @brief Full path of the log file currently written to.
    [[nodiscard]] const std::filesystem::path& current_logfile() const noexcept { return m_current_logfile; }

    /**
     * @brief Builds the log file name for the given point in time.
     * @param tp Point in time, formatted as UTC.
     * @return e.g. "sipx_20261208_130100_123.log"; sortable, millisecond resolution.
     */
    static std::string create_logfile_name(std::chrono::system_clock::time_point tp);

    /**
     * @brief Formats a single log line incl. trailing '\n'.
     * @return e.g. "2026-12-08T13:01:00.123Z WARN  [parser]: text\n" (ISO 8601, UTC,
     *         level left-aligned to 5 characters).
     */
    static std::string format_line(std::chrono::system_clock::time_point tp, LogLevel lvl, std::string_view source, std::string_view msg);

    /**
     * @brief Blocks until every record queued before this call has been written.
     *
     * Records logged by other threads after the call are not waited for.
     */
    void flush();
private:
    std::atomic<LogLevel>   m_log_level{};          ///< Minimum level written.
    int                     m_fd{-1};               ///< Open log file; -1 if not open.
    std::filesystem::path   m_log_dir{};            ///< Directory of the log files (needed for rotation).
    std::filesystem::path   m_current_logfile{};    ///< Log file currently written to.
    std::uint64_t           m_write_errors{0};      ///< Failed writes; only touched by the backend thread.

    std::mutex              m_mutex;                ///< Guards queue, counters and m_stop.
    std::condition_variable m_cv_work;              ///< Wakes the backend thread.
    std::condition_variable m_cv_flushed;           ///< Wakes threads waiting in flush().
    std::deque<LogRecord>   m_queue;                ///< Records waiting for the backend thread.
    std::uint64_t           m_enqueued{0};          ///< Records queued so far.
    std::uint64_t           m_written{0};           ///< Records written so far.
    bool                    m_stop{false};          ///< Set by the destructor to end the backend loop.

    std::thread             m_backend;              ///< Declared last: started after all other members exist.

    /**
     * @brief Resolves the platform default log directory (not created here).
     *
     * Windows: %LOCALAPPDATA%\SIPx\logs.
     * Linux: $XDG_STATE_HOME/sipx/logs, fallback $HOME/.local/state/sipx/logs.
     * Empty variables count as unset.
     * @throws std::runtime_error No suitable environment variable is set.
     */
    static std::filesystem::path resolve_default_log_dir();

    /**
     * @brief Writes data completely to m_fd.
     *
     * Retries on partial writes and EINTR. Other errors increment m_write_errors
     * and abort the write; nothing is thrown.
     */
    void write_all(std::string_view data) noexcept;

    /**
     * @brief Backend thread: waits for records, writes them, wakes flush() callers.
     *
     * Takes the whole queue at once and writes without holding the lock. Ends
     * only when m_stop is set and the queue is empty, so nothing is lost on shutdown.
     */
    void backend_loop();
};


#endif //SIP_PARSER_SIPLOGWRITER_H