//
// Created by dkueh on 19.11.2026.
//

#include <gtest/gtest.h>
#include <gmock/gmock.h>

#include "logwriter/SIPLogWriter.h"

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

TEST_F(SIPLogWriterTest, ThrowExceptionWhenLogpathIsEmpty) {
    LogConfig config = {
        .log_dir = "",
    };

    EXPECT_THROW(SIPLogWriter{config}, std::invalid_argument);
}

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

TEST_F(SIPLogWriterTest, ThrowNoExceptionIfLogfileCreatedSuccessfully) {
    LogConfig config{
        .log_dir = m_dir
    };

    EXPECT_NO_THROW(SIPLogWriter{config});
}

TEST_F(SIPLogWriterTest, CreateCorrectFileName) {
    using namespace std::chrono;
    const auto tp = sys_days{2026y / 12 / 8} + 13h + 1min + 0s + 123ms;

    EXPECT_EQ(SIPLogWriter::create_logfile_name(tp), "sipx_20261208_130100_123.log");
}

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