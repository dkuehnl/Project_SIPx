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


struct LogConfig {
    std::optional<std::filesystem::path> log_dir;
    LogLevel level = LogLevel::Warn;
    std::uint8_t max_log_files = 10;
    std::uint64_t max_logfile_size = 50ull * 1024 * 1024;
};

struct LogRecord {
    std::chrono::system_clock::time_point timestamp{};
    LogLevel level{};
    std::uint8_t source_len{};
    std::uint16_t msg_len{};
    char source[32]{};
    char msg[512]{};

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

    std::string_view source_view() const noexcept { return {source, source_len }; }
    std::string_view msg_view() const noexcept { return {msg, msg_len }; }
};

class SIPLogWriter final : public ILogWriter {
public:
    explicit SIPLogWriter(const LogConfig& config);
    ~SIPLogWriter() override;
    SIPLogWriter(const SIPLogWriter&) = delete;
    SIPLogWriter& operator=(const SIPLogWriter&) = delete;

    [[nodiscard]] bool is_enabled(const LogLevel lvl) const noexcept override { return lvl >= m_log_level; }
    void log(LogLevel lvl, std::string_view source_module, std::string_view msg) override;
    [[nodiscard]] const std::filesystem::path& current_logfile() const noexcept { return m_current_logfile; }

    static std::string create_logfile_name(std::chrono::system_clock::time_point tp);
    static std::string format_line(std::chrono::system_clock::time_point tp, LogLevel lvl, std::string_view source, std::string_view msg);

    void flush();
private:
    std::atomic<LogLevel>   m_log_level{};
    int                     m_fd{-1};
    std::filesystem::path   m_log_dir{};
    std::filesystem::path   m_current_logfile{};
    std::uint64_t           m_write_errors{0};

    std::mutex              m_mutex;
    std::condition_variable m_cv_work;
    std::condition_variable m_cv_flushed;
    std::deque<LogRecord>   m_queue;
    std::uint64_t           m_enqueued{0};
    std::uint64_t           m_written{0};
    bool                    m_stop{false};

    std::thread             m_backend;

    static std::filesystem::path resolve_default_log_dir();
    void write_all(std::string_view data) noexcept;
    void backend_loop();
};


#endif //SIP_PARSER_SIPLOGWRITER_H