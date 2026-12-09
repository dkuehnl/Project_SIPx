//
// Created by dkueh on 19.11.2026.
//

#include <gtest/gtest.h>
#include <gmock/gmock.h>
#include <fstream>

#include "logwriter/SIPLogWriter.h"

/**
 * @brief Fixture providing an empty temporary log directory per test.
 *
 * The directory is removed in TearDown(); every logger must be destroyed before
 * that, otherwise Windows refuses to delete the open log file.
 */
class SIPLogWriterTest : public ::testing::Test {
protected:
    std::filesystem::path m_dir;

    void SetUp() override {
        m_dir = std::filesystem::temp_directory_path() / "sipx_logwriter_test";
        std::filesystem::create_directories(m_dir);
    }

    void TearDown() override {
        std::filesystem::remove_all(m_dir);
    }
};

/// An explicitly empty log_dir is rejected with std::invalid_argument.
TEST_F(SIPLogWriterTest, ThrowExceptionWhenLogpathIsEmpty) {
    LogConfig config = {
        .log_dir = "",
    };

    EXPECT_THROW(SIPLogWriter{config}, std::invalid_argument);
}

/// A non-existing log_dir throws filesystem_error (no_such_file_or_directory).
TEST_F(SIPLogWriterTest, ThrowExceptionWhenLogpathNotFound) {
    LogConfig config{
        .log_dir = R"(C:\Users\dkuehnlein\log)"
    };

    try {
        SIPLogWriter{config};
        FAIL() << "Filesystem_error expected but not reached";
    } catch (const std::filesystem::filesystem_error& e) {
        EXPECT_EQ(e.code(), std::errc::no_such_file_or_directory);
    }
}

/// A log_dir pointing to a file throws filesystem_error (not_a_directory).
TEST_F(SIPLogWriterTest, ThrowExceptionWhenLogpathNotADir) {
    LogConfig config{
        .log_dir = R"(C:\Users\dkueh\testfile.pcap)"
    };

    try {
        SIPLogWriter{config};
        FAIL() << "Filesystem_error expected but not reached";
    } catch (const std::filesystem::filesystem_error& e) {
        EXPECT_EQ(e.code(), std::errc::not_a_directory);
    }
}

/// A writable log_dir constructs without exception.
TEST_F(SIPLogWriterTest, ThrowNoExceptionIfLogfileCreatedSuccessfully) {
    LogConfig config{
        .log_dir = m_dir
    };

    EXPECT_NO_THROW(SIPLogWriter{config});
}

/// File name: prefix, UTC timestamp with milliseconds, .log extension.
TEST_F(SIPLogWriterTest, CreateCorrectFileName) {
    using namespace std::chrono;
    const auto tp = sys_days{2026y / 12 / 8} + 13h + 1min + 0s + 123ms;

    EXPECT_EQ(SIPLogWriter::create_logfile_name(tp), "sipx_20261208_130100_123.log");
}

/// Construction creates exactly one sipx_*.log in log_dir.
TEST_F(SIPLogWriterTest, FileCreatedIfDirAccessable) {
    LogConfig config{
        .log_dir = m_dir
    };
    SIPLogWriter logger{config};

    int count = 0;
    for (const auto& entry : std::filesystem::directory_iterator(m_dir)) {
        const auto name = entry.path().filename().string();
        if (entry.is_regular_file() && name.starts_with("sipx_") && name.ends_with(".log"))
            ++count;
    }

    EXPECT_EQ(count, 1);
}

/// Exact log line format: ISO 8601 UTC, padded level, module, message, newline.
TEST_F(SIPLogWriterTest, FormatLogMessage) {
    using namespace std::chrono;
    const auto tp = sys_days{2026y / 12 / 8} + 13h + 1min + 0s + 123ms;

    const auto log_line = SIPLogWriter::format_line(
        tp,
        LogLevel::Warn,
        "parser",
        "Incomplete SIP-Message received");

    EXPECT_EQ(log_line, "2026-12-08T13:01:00.123Z WARN  [parser]: Incomplete SIP-Message received\n");
}

/// A logged message ends up as formatted line in the log file.
TEST_F(SIPLogWriterTest, WriteFormattedLinesToFile) {
    SIPLogWriter logger{LogConfig{ .log_dir = m_dir, .level = LogLevel::Info }};
    logger.log(LogLevel::Warn, "parser", "test-message");

    logger.flush();
    std::ifstream in(logger.current_logfile());
    std::string line;

    ASSERT_TRUE(std::getline(in, line));
    EXPECT_TRUE(line.ends_with("WARN  [parser]: test-message"));
}

/// Messages below the configured level are not written.
TEST_F(SIPLogWriterTest, WritesNothingBelowConfiguredLevel) {
    SIPLogWriter logger{LogConfig{ .log_dir = m_dir, .level = LogLevel::Warn }};
    logger.log(LogLevel::Info, "parser", "should not be visible");

    logger.flush();
    std::ifstream in(logger.current_logfile());
    std::string line;

    ASSERT_TRUE(in.is_open());
    EXPECT_FALSE(std::getline(in, line));
}

/// Boundary: level below is dropped, configured level itself is written.
TEST_F(SIPLogWriterTest, WriteMinimumConfiguredLevel) {
    SIPLogWriter logger{LogConfig{ .log_dir = m_dir, .level = LogLevel::Warn }};
    logger.log(LogLevel::Info, "parser", "should not be visible");
    logger.log(LogLevel::Warn, "parser", "should be visible");

    logger.flush();
    std::ifstream in(logger.current_logfile());
    std::string line;

    ASSERT_TRUE(std::getline(in, line));
    EXPECT_TRUE(line.ends_with("WARN  [parser]: should be visible"));
    EXPECT_FALSE(std::getline(in, line));
}

/// LogRecord truncates messages longer than its buffer.
TEST_F(SIPLogWriterTest, TruncatesMessageLongerThanCapacity) {
    const std::string long_msg(513, 'x');
    const auto r = LogRecord::make({}, LogLevel::Info, "src", long_msg);

    EXPECT_EQ(r.msg_len, 512);
    EXPECT_EQ(r.msg_view(), std::string_view(long_msg).substr(0, 512));
}

/// Destruction without flush() still writes all queued records.
TEST_F(SIPLogWriterTest, DestructorWritesPendingRecords) {
    std::filesystem::path logfile;

    {
        SIPLogWriter logger{LogConfig{ .log_dir = m_dir, .level = LogLevel::Info }};
        logger.log(LogLevel::Warn, "parser", "written on shutdown");
        logfile = logger.current_logfile();
    }

    std::ifstream in(logfile);
    std::string line;

    ASSERT_TRUE(std::getline(in, line));
    EXPECT_TRUE(line.ends_with("WARN  [parser]: written on shutdown"));
}