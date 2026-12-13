#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string_view>

namespace rdm::core {

enum class LogLevel : std::uint8_t {
    Trace = 0,
    Debug = 1,
    Info = 2,
    Warn = 3,
    Error = 4
};

class Logger {
public:
    static Logger& Instance();

    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;
    Logger(Logger&&) = delete;
    Logger& operator=(Logger&&) = delete;

    void SetLevel(LogLevel level) noexcept;
    [[nodiscard]] LogLevel Level() const noexcept;

    void SetConsoleEnabled(bool enabled) noexcept;
    bool SetLogFile(const std::filesystem::path& file_path);

    void Log(LogLevel level, std::string_view component, std::string_view message);

private:
    Logger() = default;
    ~Logger() = default;

    mutable std::mutex mutex_;
    LogLevel level_{LogLevel::Info};
    bool console_enabled_{true};
    std::ofstream file_stream_;
};

}  // namespace rdm::core
