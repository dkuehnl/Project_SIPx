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

#include "SIPLogWriter.h"

#include <fstream>
#include <format>
#include <cerrno>
#include <cstdlib>

#ifdef _WIN32
    #include <io.h>
    #include <fcntl.h>
    #include <sys/stat.h>
#else
    #include <fcntl.h>
    #include <unistd.h>
#endif


static constexpr std::string_view error_names[] = {
    "OK",
    "BAD_REQUEST",
    "FORBIDDEN",
    "NOT_FOUND",
    "METHOD_NOT_ALLOWED",
    "NOT_ACCEPTABLE",
    "REQUEST_TIMEOUT",
    "LENGTH_REQUIRED",
    "UNSUPPORTED_MEDIA_TYPE",
    "UNSUPPORTED_URI_SCHEME",
    "BAD_EXTENSION",
    "SESSION_INTERVAL_TOO_SMALL",
    "INTERVAL_TOO_BRIEF",
    "SERVER_INTERNAL_ERROR",
    "NOT_IMPLEMENTED",
    "SERVICE_UNAVAILABLE"
};

constexpr std::string_view loglvl_to_string(LogLevel lvl) noexcept {
    switch (lvl) {
        case LogLevel::Trace:       return "TRACE";
        case LogLevel::Debug:       return "DEBUG";
        case LogLevel::Info:        return "INFO";
        case LogLevel::Warn:        return "WARN";
        case LogLevel::Error:       return "ERROR";
        case LogLevel::Critical:    return "CRIT";
    }
    return "?";
}

SIPLogWriter::SIPLogWriter(const LogConfig& config) : m_log_level(config.level) {
    std::filesystem::path dir;

    if (config.log_dir) {
        if (config.log_dir->empty()) {
            throw std::invalid_argument("Empty string as log_dir is not allowed");
        }

        dir = *config.log_dir;
    } else {
        dir = resolve_default_log_dir();
        std::filesystem::create_directories(dir);
    }

    std::error_code error_code{};
    const auto status = std::filesystem::status(dir, error_code);

    if (!std::filesystem::exists(status)) {
        throw std::filesystem::filesystem_error(
            "Log directory does not exist or permission denied",
            dir,
            std::make_error_code(std::errc::no_such_file_or_directory)
            );
    }

    if (!std::filesystem::is_directory(status)) {
        throw std::filesystem::filesystem_error(
            "Provided path is not a directory",
            dir,
            std::make_error_code(std::errc::not_a_directory)
            );
    }

    m_log_dir = dir;
    m_current_logfile = m_log_dir / create_logfile_name(std::chrono::system_clock::now());
#ifdef _WIN32
    m_fd = ::_wopen(m_current_logfile.c_str(), _O_WRONLY | _O_CREAT | _O_APPEND | _O_BINARY, _S_IREAD | _S_IWRITE);
#else
    m_fd = ::open(m_current_logfile.c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
#endif

    if (m_fd == -1) {
        throw std::filesystem::filesystem_error(
            "Cannot open log file",
            m_current_logfile,
            std::error_code(errno, std::generic_category())
        );
    }
}

SIPLogWriter::~SIPLogWriter() {
    if (m_fd != -1) {
#ifdef _WIN32
        ::_close(m_fd);
#else
        ::close(m_fd);
#endif
    }
}

std::string SIPLogWriter::create_logfile_name(std::chrono::system_clock::time_point tp) {
    const auto secs = std::chrono::floor<std::chrono::seconds>(tp);
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(tp - secs).count();

    return std::format("sipx_{:%Y%m%d_%H%M%S}_{:03}.log", secs, ms);
}

std::filesystem::path SIPLogWriter::resolve_default_log_dir() {
#ifdef _WIN32
    if (const wchar_t* base = ::_wgetenv(L"LOCALAPPDATA"); base && *base) {
        return std::filesystem::path(base) / "SIPx" / "logs";
    }
#else
    if (const char* state = std::getenv("XDG_STATE_HOME"); state && *state) {
        return std::filesystem::path(state) / "sipx" / "logs";
    }

    if (const char* home = std::getenv("HOME"); home && *home) {
        return std::filesystem::path(home) / ".local" / "state" / "sipx" / "logs";
    }
#endif

    throw std::runtime_error("Cannot resolve default log directory: no suitable environment variable set");
}

std::string SIPLogWriter::format_line(std::chrono::system_clock::time_point tp, LogLevel lvl, std::string_view source, std::string_view msg) {
    const auto secs = std::chrono::floor<std::chrono::seconds>(tp);
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(tp - secs).count();
    const auto timestamp = std::format("{:%Y-%m-%dT%H:%M:%S}.{:03}Z", secs, ms);

    return std::format("{} {:<5} [{}]: {}\n", timestamp, loglvl_to_string(lvl), source, msg);
}


void SIPLogWriter::log(LogLevel lvl, std::string_view source_module, std::string_view msg) {
    if (!is_enabled(lvl)) return;
    write_all(format_line(std::chrono::system_clock::now(), lvl, source_module, msg));
}

void SIPLogWriter::write_all(std::string_view data) noexcept {
    const char* next_bytes = data.data();
    std::size_t remaining_bytes = data.size();

    while (remaining_bytes > 0) {
#ifdef _WIN32
        const auto chunk = static_cast<unsigned int>(std::min<std::size_t>(remaining_bytes, INT_MAX));
        const int bytes_written = ::_write(m_fd, next_bytes, chunk);
#else
        const ssize_t bytes_written = ::write(m_fd, next_bytes, remaining_bytes);
#endif

        if (bytes_written < 0) {
            if (errno == EINTR) continue;
            ++m_write_errors;
            return;
        }

        if (bytes_written == 0) {
            ++m_write_errors;
            return;
        }

        next_bytes      += bytes_written;
        remaining_bytes -= static_cast<std::size_t>(bytes_written);
    }
}

/*
void SIPLogWriter::on_event(Event &evt) {
    if (evt.type == EventType::LOG_MESSAGE) {
        write_log(evt.log_message);
    }
}


bool SIPLogWriter::check_prepare_filepath(const std::string &input) {
    if (!is_valid_path(input)) {
        return false;
    }

    const std::filesystem::path p(input);
    const std::filesystem::path dir = p.has_filename() ? p.parent_path() : p;

    if (dir.empty()) {
        return false;
    }
    if (!dir_exists(dir)) {
        return false;
    }
    if (!can_write_to_dir(dir)) {
        return false;
    }

    m_filepath = dir;
    return true;
}

bool SIPLogWriter::is_valid_path(const std::string &filepath) {
    std::error_code ec;
    std::filesystem::path p(filepath);

    auto st = std::filesystem::status(p, ec);
    return !ec;
}

bool SIPLogWriter::dir_exists(const std::filesystem::path &dir) {
    std::error_code ec;
    return std::filesystem::exists(dir, ec) && std::filesystem::is_directory(dir, ec);
}

bool SIPLogWriter::can_write_to_dir(const std::filesystem::path& dir) {
    const std::filesystem::path test_file = dir / ".__write_test__.tmp";
    std::ofstream ofs(test_file.string(), std::ios::out | std::ios::app);

    if (!ofs.is_open()) {
        return false;
    }

    ofs.close();
    std::filesystem::remove(test_file);
    return true;
}

void SIPLogWriter::write_log(const std::string_view msg) {
    std::cout << msg << std::endl;
}

std::string_view SIPLogWriter::parse_error_code(ErrorCode code) {
    return error_names[static_cast<size_t>(code)];
}
*/
