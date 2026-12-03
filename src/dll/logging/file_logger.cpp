#include "file_logger.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <system_error>

namespace gmb {
namespace {

const char* LevelName(LogLevel level) {
    switch (level) {
    case LogLevel::Debug: return "DEBUG";
    case LogLevel::Info: return "INFO";
    case LogLevel::Warning: return "WARN";
    case LogLevel::Error: return "ERROR";
    default: return "LOG";
    }
}

} // namespace

FileLogger::~FileLogger() {
    Close();
}

bool FileLogger::Open(const std::string& path, std::string& error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (file_ != nullptr) {
        std::fclose(file_);
        file_ = nullptr;
    }
    path_ = path;
    std::error_code ec;
    const std::filesystem::path file_path(path);
    const std::filesystem::path parent = file_path.parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, ec);
        if (ec) {
            error = "Log klasoru olusturulamadi: " + parent.string();
            return false;
        }
    }
    if (fopen_s(&file_, path.c_str(), "ab") != 0 || file_ == nullptr) {
        error = "Log dosyasi acilamadi: " + path;
        file_ = nullptr;
        return false;
    }
    return true;
}

void FileLogger::Close() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (file_ != nullptr) {
        std::fflush(file_);
        std::fclose(file_);
        file_ = nullptr;
    }
}

bool FileLogger::Clear(std::string& error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (path_.empty()) {
        error = "Log yolu tanimli degil";
        return false;
    }
    if (file_ != nullptr) {
        std::fclose(file_);
        file_ = nullptr;
    }
    if (fopen_s(&file_, path_.c_str(), "wb") != 0 || file_ == nullptr) {
        error = "Log dosyasi temizlenemedi: " + path_;
        file_ = nullptr;
        return false;
    }
    std::fflush(file_);
    return true;
}

bool FileLogger::IsOpen() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return file_ != nullptr;
}

std::string FileLogger::Path() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return path_;
}

void FileLogger::Log(LogLevel level, const std::string& message) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (file_ == nullptr) return;

    SYSTEMTIME time{};
    GetLocalTime(&time);
    char timestamp[64] = {};
    std::snprintf(timestamp, sizeof(timestamp),
                  "%04u-%02u-%02u %02u:%02u:%02u.%03u",
                  static_cast<unsigned int>(time.wYear),
                  static_cast<unsigned int>(time.wMonth),
                  static_cast<unsigned int>(time.wDay),
                  static_cast<unsigned int>(time.wHour),
                  static_cast<unsigned int>(time.wMinute),
                  static_cast<unsigned int>(time.wSecond),
                  static_cast<unsigned int>(time.wMilliseconds));

    char line[1024] = {};
    std::snprintf(line, sizeof(line), "[%s] [%-5s] %s\n",
                  timestamp, LevelName(level), message.c_str());
    std::fputs(line, file_);
    std::fflush(file_);
}

} // namespace gmb