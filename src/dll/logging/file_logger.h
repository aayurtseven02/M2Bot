#ifndef GMB_FILE_LOGGER_H
#define GMB_FILE_LOGGER_H

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>

namespace gmb {

enum class LogLevel : std::uint32_t {
    Debug = 0,
    Info = 1,
    Warning = 2,
    Error = 3
};

class FileLogger {
public:
    FileLogger() = default;
    ~FileLogger();

    FileLogger(const FileLogger&) = delete;
    FileLogger& operator=(const FileLogger&) = delete;

    bool Open(const std::string& path, std::string& error);
    void Close();
    bool Clear(std::string& error);
    bool IsOpen() const;
    std::string Path() const;

    void Log(LogLevel level, const std::string& message);
    void Debug(const std::string& message) { Log(LogLevel::Debug, message); }
    void Info(const std::string& message) { Log(LogLevel::Info, message); }
    void Warning(const std::string& message) { Log(LogLevel::Warning, message); }
    void Error(const std::string& message) { Log(LogLevel::Error, message); }

private:
    mutable std::mutex mutex_;
    std::FILE* file_ = nullptr;
    std::string path_;
};

} // namespace gmb

#endif