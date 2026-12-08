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

TEST_F(SIPLogWriterTest, FileCreatedIfDirAccessable) {
    LogConfig config{
        .log_dir = m_dir
    };
    SIPLogWriter logger{config};

    EXPECT_TRUE(std::filesystem::is_regular_file(m_dir / "sipx.log"));
}