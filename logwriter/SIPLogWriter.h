#ifndef SIP_PARSER_SIPLOGWRITER_H
#define SIP_PARSER_SIPLOGWRITER_H

#include <atomic>
#include <string>
#include <filesystem>
#include <optional>
#include <chrono>

#include "ILogWriter.h"


struct LogConfig {
    std::optional<std::filesystem::path> log_dir;
    LogLevel level = LogLevel::Warn;
    std::uint8_t max_log_files = 10;
    std::uint64_t max_logfile_size = 50ull * 1024 * 1024;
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

private:
    std::atomic<LogLevel>   m_log_level{};
    int                     m_fd{-1};
    std::filesystem::path   m_log_dir{};
    std::filesystem::path   m_current_logfile{};
    std::uint64_t           m_write_errors{0};

    static std::filesystem::path resolve_default_log_dir();
    void write_all(std::string_view data) noexcept;
};


#endif //SIP_PARSER_SIPLOGWRITER_H