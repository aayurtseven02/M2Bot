#include "logging/file_logger.h"

#include <algorithm>
#include <cctype>
#include <cstdarg>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace ara {
namespace {

constexpr size_t kLineBufferSize = 2048;
constexpr long kMaxLogBytes = 8L * 1024L * 1024L; // 8 MiB sonrasi rotasyon
constexpr size_t kMaxTailBytes = 4u * 1024u * 1024u;

const char* LevelTag(LogLevel level) {
    switch (level) {
        case LogLevel::Trace: return "TRACE";
        case LogLevel::Debug: return "DEBUG";
        case LogLevel::Info: return "INFO ";
        case LogLevel::Warn: return "WARN ";
        case LogLevel::Error: return "ERROR";
        case LogLevel::Critical: return "CRIT ";
        case LogLevel::Off: break;
    }
    return "?????";
}

// Yerel saatle milisaniye hassasiyetli zaman damgasi.
std::string FormatLocalTimestamp() {
    char buffer[64] = {};
#ifdef _WIN32
    SYSTEMTIME st;
    GetLocalTime(&st);
    std::snprintf(buffer, sizeof(buffer), "%04u-%02u-%02u %02u:%02u:%02u.%03u",
                  static_cast<unsigned>(st.wYear),
                  static_cast<unsigned>(st.wMonth),
                  static_cast<unsigned>(st.wDay),
                  static_cast<unsigned>(st.wHour),
                  static_cast<unsigned>(st.wMinute),
                  static_cast<unsigned>(st.wSecond),
                  static_cast<unsigned>(st.wMilliseconds));
#else
    const std::time_t now = std::time(nullptr);
    std::tm localTime {};
#if defined(_MSC_VER)
    localtime_s(&localTime, &now);
#else
    localtime_r(&now, &localTime);
#endif
    std::snprintf(buffer, sizeof(buffer), "%04d-%02d-%02d %02d:%02d:%02d.000",
                  localTime.tm_year + 1900, localTime.tm_mon + 1, localTime.tm_mday,
                  localTime.tm_hour, localTime.tm_min, localTime.tm_sec);
#endif
    return std::string(buffer);
}

std::FILE* OpenFileSafe(const std::string& path, const char* mode) {
    std::FILE* file = nullptr;
#if defined(_MSC_VER)
    if (fopen_s(&file, path.c_str(), mode) != 0) {
        return nullptr;
    }
#else
    file = std::fopen(path.c_str(), mode);
#endif
    return file;
}

std::string TrimTrailingNewline(std::string text) {
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
        text.pop_back();
    }
    return text;
}

} // namespace

const char* ToString(LogLevel level) {
    switch (level) {
        case LogLevel::Trace: return "trace";
        case LogLevel::Debug: return "debug";
        case LogLevel::Info: return "info";
        case LogLevel::Warn: return "warn";
        case LogLevel::Error: return "error";
        case LogLevel::Critical: return "critical";
        case LogLevel::Off: return "off";
    }
    return "info";
}

bool ParseLogLevel(const std::string& text, LogLevel& out) {
    std::string lower;
    lower.reserve(text.size());
    for (char c : text) {
        lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    if (lower == "trace") { out = LogLevel::Trace; return true; }
    if (lower == "debug") { out = LogLevel::Debug; return true; }
    if (lower == "info") { out = LogLevel::Info; return true; }
    if (lower == "warn" || lower == "warning") { out = LogLevel::Warn; return true; }
    if (lower == "error") { out = LogLevel::Error; return true; }
    if (lower == "critical") { out = LogLevel::Critical; return true; }
    if (lower == "off") { out = LogLevel::Off; return true; }
    return false;
}

FileLogger::~FileLogger() {
    Close();
}

bool FileLogger::Open(const std::string& path, bool append, LogLevel minLevel) {
    std::lock_guard<std::mutex> lock(m_mutex);

    if (m_file != nullptr) {
        std::fclose(m_file);
        m_file = nullptr;
    }

    m_lastError.clear();
    if (path.empty()) {
        m_lastError = "log yolu bos";
        return false;
    }

    std::error_code ec;
    const std::filesystem::path fsPath(path);
    if (fsPath.has_parent_path()) {
        std::filesystem::create_directories(fsPath.parent_path(), ec);
        if (ec) {
            m_lastError = "log klasoru olusturulamadi: " + ec.message();
            return false;
        }
    }

    m_file = OpenFileSafe(path, append ? "ab" : "wb");
    if (m_file == nullptr) {
        m_lastError = "log dosyasi acilamadi: " + path;
        return false;
    }

    m_path = path;
    m_minLevel = minLevel;
    m_writtenLines = 0;
    m_dirty = false;
    return true;
}

void FileLogger::Close() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_file != nullptr) {
        std::fflush(m_file);
        std::fclose(m_file);
        m_file = nullptr;
    }
}

bool FileLogger::IsOpen() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_file != nullptr;
}

void FileLogger::SetMinLevel(LogLevel level) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_minLevel = level;
}

LogLevel FileLogger::MinLevel() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_minLevel;
}

const std::string& FileLogger::Path() const {
    return m_path;
}

std::string FileLogger::LastErrorLocked() const {
    return m_lastError;
}

const std::string& FileLogger::LastError() const {
    return m_lastError;
}

uint64_t FileLogger::WrittenLines() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_writtenLines;
}

bool FileLogger::LiveTailAvailable() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_file != nullptr && !m_path.empty();
}

bool FileLogger::RotateIfNeededLocked() {
    if (m_file == nullptr) {
        return false;
    }
    if (std::ftell(m_file) < kMaxLogBytes) {
        return true;
    }

    std::fflush(m_file);
    std::fclose(m_file);
    m_file = nullptr;

    const std::string backup = m_path + ".1";
    std::remove(backup.c_str());
    std::rename(m_path.c_str(), backup.c_str());

    m_file = OpenFileSafe(m_path, "wb");
    if (m_file == nullptr) {
        m_lastError = "log rotasyonu sonrasi dosya yeniden acilamadi";
        return false;
    }
    return true;
}

void FileLogger::Log(LogLevel level, const std::string& category, const std::string& message) {
    if (level == LogLevel::Off) {
        return;
    }

    const std::string timestamp = FormatLocalTimestamp();

    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_file == nullptr || level < m_minLevel) {
        return;
    }

    if (!RotateIfNeededLocked()) {
        return;
    }

    // Mesaj icindeki satir sonlari tek satir log formatini bozmasin.
    std::string flat;
    flat.reserve(message.size());
    for (char c : message) {
        flat.push_back((c == '\n' || c == '\r') ? ' ' : c);
    }

    char buffer[kLineBufferSize];
    const int written = std::snprintf(buffer, sizeof(buffer), "[%s] [%s] [%s] %s\n",
                                      timestamp.c_str(), LevelTag(level),
                                      category.c_str(), flat.c_str());
    if (written <= 0) {
        return;
    }

    const size_t length = (static_cast<size_t>(written) < sizeof(buffer))
                              ? static_cast<size_t>(written)
                              : sizeof(buffer) - 1;
    const size_t stored = std::fwrite(buffer, 1, length, m_file);
    if (stored == length) {
        ++m_writtenLines;
    }

    // Hata ve uzeri kayitlarda aninda diske yaz (crash durumunda kayip olmasin).
    if (level >= LogLevel::Warn) {
        std::fflush(m_file);
        m_dirty = false;
    } else {
        m_dirty = true;
    }
}

void FileLogger::Logf(LogLevel level, const std::string& category, const char* format, ...) {
    if (format == nullptr) {
        return;
    }
    char buffer[kLineBufferSize];
    va_list args;
    va_start(args, format);
    const int written = std::vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    if (written < 0) {
        return;
    }
    Log(level, category, std::string(buffer));
}

void FileLogger::Flush() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_file != nullptr) {
        std::fflush(m_file);
        m_dirty = false;
    }
}

bool FileLogger::Clear() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_file == nullptr) {
        m_lastError = "log dosyasi acik degil";
        return false;
    }
    std::fflush(m_file);
    std::fclose(m_file);
    m_file = nullptr;

    m_file = OpenFileSafe(m_path, "wb");
    if (m_file == nullptr) {
        m_lastError = "log dosyasi temizlenemedi";
        return false;
    }
    m_writtenLines = 0;
    return true;
}

bool FileLogger::ReadTail(size_t maxLines, std::string& out) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    out.clear();
    if (m_path.empty() || maxLines == 0) {
        return false;
    }
    if (m_file != nullptr) {
        std::fflush(m_file);
    }

    std::FILE* file = OpenFileSafe(m_path, "rb");
    if (file == nullptr) {
        return false;
    }

    if (std::fseek(file, 0, SEEK_END) != 0) {
        std::fclose(file);
        return false;
    }
    const long size = std::ftell(file);
    if (size <= 0) {
        std::fclose(file);
        out = "(log bos)";
        return true;
    }

    const long start = (static_cast<size_t>(size) > kMaxTailBytes)
                           ? size - static_cast<long>(kMaxTailBytes)
                           : 0L;
    if (std::fseek(file, start, SEEK_SET) != 0) {
        std::fclose(file);
        return false;
    }

    std::vector<char> buffer(static_cast<size_t>(size - start) + 1, '\0');
    const size_t read = std::fread(buffer.data(), 1, buffer.size() - 1, file);
    std::fclose(file);
    buffer[read] = '\0';

    std::vector<std::string> lines;
    std::string current;
    for (size_t i = 0; i < read; ++i) {
        const char c = buffer[i];
        if (c == '\n') {
            lines.push_back(TrimTrailingNewline(current));
            current.clear();
        } else {
            current.push_back(c);
        }
    }
    if (!current.empty()) {
        lines.push_back(TrimTrailingNewline(current));
    }

    if (lines.empty()) {
        out = "(log bos)";
        return true;
    }

    const size_t begin = (lines.size() > maxLines) ? lines.size() - maxLines : 0;
    for (size_t i = begin; i < lines.size(); ++i) {
        out.append(lines[i]);
        out.push_back('\n');
    }
    return true;
}

} // namespace ara
