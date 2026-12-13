#include "rdm/core/logger.hpp"

#include <chrono>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace rdm::core {

namespace {

std::string_view LevelLabel(LogLevel level) noexcept {
    switch (level) {
        case LogLevel::Trace:
            return "TRACE";
        case LogLevel::Debug:
            return "DEBUG";
        case LogLevel::Info:
            return "INFO";
        case LogLevel::Warn:
            return "WARN";
        case LogLevel::Error:
            return "ERROR";
    }
    return "INFO";
}

std::string CurrentTimestamp() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t raw_time = std::chrono::system_clock::to_time_t(now);
    std::tm tm_buf{};
#if defined(_WIN32)
    localtime_s(&tm_buf, &raw_time);
#else
    localtime_r(&raw_time, &tm_buf);
#endif
    std::ostringstream oss;
    oss << std::put_time(&tm_buf, "%Y-%m-%d %H:%M:%S");
    return oss.str();
}

}  // namespace

Logger& Logger::Instance() {
    static Logger instance;
    return instance;
}

void Logger::SetLevel(LogLevel level) noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    level_ = level;
}

LogLevel Logger::Level() const noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    return level_;
}

void Logger::SetConsoleEnabled(bool enabled) noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    console_enabled_ = enabled;
}

bool Logger::SetLogFile(const std::filesystem::path& file_path) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::error_code ec;
    if (file_path.has_parent_path()) {
        std::filesystem::create_directories(file_path.parent_path(), ec);
        if (ec) {
            return false;
        }
    }
    std::ofstream opened(file_path, std::ios::app);
    if (!opened.is_open()) {
        return false;
    }
    file_stream_ = std::move(opened);
    return true;
}

void Logger::Log(LogLevel level, std::string_view component, std::string_view message) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (static_cast<std::uint8_t>(level) < static_cast<std::uint8_t>(level_)) {
        return;
    }

    const std::string line = "[" + CurrentTimestamp() + "] [" +
                             std::string(LevelLabel(level)) + "] [" +
                             std::string(component) + "] " +
                             std::string(message) + "\n";

    if (console_enabled_) {
        std::clog << line;
    }
    if (file_stream_.is_open()) {
        file_stream_ << line;
        file_stream_.flush();
    }
}

}  // namespace rdm::core
