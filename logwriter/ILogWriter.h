//
// Created by dkueh on 19.11.2026.
//

#ifndef PROJECT_SIPX_ILOGWRITER_H
#define PROJECT_SIPX_ILOGWRITER_H

#include <string_view>

/**
 * @brief Severity of a log message, ordered from least to most severe.
 *
 * The numeric order is used for filtering: a logger configured with level X
 * accepts every message with a level >= X.
 */
enum class LogLevel {
    Trace,      ///< Very detailed tracing, e.g. every processing step.
    Debug,      ///< Information useful while debugging.
    Info,       ///< Normal operational messages.
    Warn,       ///< Unexpected but recoverable situations.
    Error,      ///< Failed operations; processing continues.
    Critical    ///< Severe failures; the engine may not be able to continue.
};

/**
 * @brief Minimal logging interface every SIPx module depends on.
 *
 * Modules only know this interface, never a concrete logger. This keeps every
 * module extractable: copy the module plus this header and plug in any logger
 * (SIPLogWriter, an adapter to another logging library, a test double, ...).
 *
 * Usage pattern in a module:
 * @code
 * if (m_log.is_enabled(LogLevel::Debug))
 *     m_log.log(LogLevel::Debug, "network", "datagram received");
 * @endcode
 *
 * @note Implementations must not keep the passed string_views beyond the call;
 *       the caller may release the underlying memory right after log() returns.
 */
class ILogWriter {
public:
    virtual ~ILogWriter() = default;

    /**
     * @brief Checks whether a message of the given level would be logged.
     *
     * Call this before building expensive messages to avoid the cost when the
     * level is filtered anyway.
     * @param lvl Level of the message.
     * @return true if log() with this level produces output.
     */
    virtual bool is_enabled(LogLevel lvl) const noexcept = 0;

    /**
     * @brief Logs a single message.
     * @param lvl Severity of the message.
     * @param source_module Short name of the emitting module, e.g. "parser".
     * @param msg Message text; only read during the call.
     */
    virtual void log(LogLevel lvl, std::string_view source_module, std::string_view msg) = 0;
};

/**
 * @brief No-op logger used as default when a module gets no logger.
 *
 * Every level is disabled, log() does nothing. Modules can hold an
 * ILogWriter& unconditionally and do not need any null checks.
 *
 * @code
 * explicit SIPNetwork(ILogWriter& log = NullLogger::instance());
 * @endcode
 */
class NullLogger final : public ILogWriter {
public:
    bool is_enabled(LogLevel) const noexcept override { return false; }
    void log(LogLevel, std::string_view, std::string_view) override {}
    /// @brief Shared stateless instance; created on first use, lives until program end.
    static NullLogger& instance() { static NullLogger n; return n; }
};
#endif //PROJECT_SIPX_ILOGWRITER_H
