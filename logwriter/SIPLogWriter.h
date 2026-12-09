/*
 *  Project SIPx
 *  -------------
 *  SIPx is a flexible and extensible SIP engine designed primarily for
 *  troubleshooting, edge-case testing, and IMS-related scenarios. Its main goal
 *  is to give developers and DevOps engineers the ability to inspect,
 *  manipulate, and stress-test SIP/SDP/RTP flows in detail, including realistic
 *  failure and corner-case simulations.
 *
 *
 *  Description of SIPLogWriter:
 *  --------------------------
 *  The SIPLogWriter is responsible to provide the error-codes used by the other
 *  parts of this software.
 *  It is also responsible to log all errors into a specific file which have to be
 *  defined while initiating an instance. Additionally, there is a helper-function to
 *  map the ENUM-values to the appropriate error-codes.
 *
 *  Main responsibilities:
 *    • Receive log-messages from other objects
 *    • Log these log-messages to a defined file-location
 *    • Mapping ENUM-values to printable error-codes
 *
 *
 *  Author:  Dennis Kühnlein
 *  Version: v0.1
 *  Created: 05.11.2025
 *  Updated: 15.11.2025
 *
 *  License:
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 */


#ifndef SIP_PARSER_SIPLOGWRITER_H
#define SIP_PARSER_SIPLOGWRITER_H

#include <atomic>
#include <string>
#include <filesystem>
#include <optional>
#include <chrono>

#include "ILogWriter.h"
#include "../eventhandler/EventHandler.h"
#include "../eventhandler/EventDispatcher.h"

struct LogConfig {
    std::optional<std::filesystem::path> log_dir;
    LogLevel level = LogLevel::Warn;
    std::uint8_t max_log_files = 10;
    std::uint64_t max_logfile_size = 50ull * 1024 * 1024;
};

enum class ErrorCode {
    OK,
    BAD_REQUEST,
    FORBIDDEN,
    NOT_FOUND,
    METHOD_NOT_ALLOWED,
    NOT_ACCEPTABLE,
    REQUEST_TIMEOUT,
    LENGTH_REQUIRED,
    UNSUPPORTED_MEDIA_TYPE,
    UNSUPPORTED_URI_SCHEME,
    BAD_EXTENSION,
    SESSION_INTERVAL_TOO_SMALL,
    INTERVAL_TOO_BRIEF,
    SERVER_INTERNAL_ERROR,
    NOT_IMPLEMENTED,
    SERVICE_UNAVAILABLE
};



class SIPLogWriter final : public ILogWriter {
public:
    explicit SIPLogWriter(const LogConfig& config);
    ~SIPLogWriter() override;
    SIPLogWriter(const SIPLogWriter&) = delete;
    SIPLogWriter& operator=(const SIPLogWriter&) = delete;

    bool is_enabled(const LogLevel lvl) const noexcept override { return lvl >= m_log_level; }
    void log(LogLevel lvl, std::string_view source_module, std::string_view msg) override;
    const std::filesystem::path& current_logfile() const noexcept { return m_current_logfile; }

    static std::string create_logfile_name(std::chrono::system_clock::time_point tp);
    static std::string format_line(std::chrono::system_clock::time_point tp, LogLevel lvl, std::string_view source, std::string_view msg);

private:
    std::atomic<LogLevel>   m_log_level{};
    int                     m_fd{-1};
    std::filesystem::path   m_log_dir{};
    std::filesystem::path   m_current_logfile{};
    std::uint64_t           m_write_errors{0};

    std::filesystem::path resolve_default_log_dir();
    void write_all(std::string_view data) noexcept;
};


#endif //SIP_PARSER_SIPLOGWRITER_H