// ApexRadarAim Suite - Zaman damgali dosya loglayicisi
// ---------------------------------------------------------------------------
// * Zaman damgasi `GetLocalTime` (Windows) / `localtime_s|localtime_r` ile
//   uretilir; `__TIME__` gibi derleme zamani sabitleri ASLA kullanilmaz.
// * Dosya acma `fopen_s` (MSVC) ile guvenli sekilde yapilir.
// * Her satir `snprintf` ile bicimlendirilir, kritik kayitlarda `fflush`.
// * Tum erisim bir mutex ile korunur (worker thread + UI thread).
// ---------------------------------------------------------------------------
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>

namespace ara {

enum class LogLevel : uint32_t {
    Trace = 0,
    Debug = 1,
    Info = 2,
    Warn = 3,
    Error = 4,
    Critical = 5,
    Off = 6
};

const char* ToString(LogLevel level);
bool ParseLogLevel(const std::string& text, LogLevel& out);

class FileLogger {
public:
    FileLogger() = default;
    ~FileLogger();

    FileLogger(const FileLogger&) = delete;
    FileLogger& operator=(const FileLogger&) = delete;

    // Dosyayi acar. `append` false ise icerik sifirlanir.
    bool Open(const std::string& path, bool append, LogLevel minLevel);
    void Close();

    bool IsOpen() const;
    void SetMinLevel(LogLevel level);
    LogLevel MinLevel() const;
    const std::string& Path() const;

    void Log(LogLevel level, const std::string& category, const std::string& message);

    // printf benzeri yardimci; 1024 bayti asan mesajlar kirpilir.
    void Logf(LogLevel level, const std::string& category, const char* format, ...);

    void Flush();

    // Dosyayi kapatip sifirlar (Log Temizle).
    bool Clear();

    // Son `maxLines` satiri okur (Canli Takip / tail).
    bool ReadTail(size_t maxLines, std::string& out) const;

    // Baska bir thread'in log yazip yazmadigini kaba bicimde bildirir.
    bool LiveTailAvailable() const;

    const std::string& LastError() const;

    // Test/teshis icin: kac satir yazildigi.
    uint64_t WrittenLines() const;

private:
    bool RotateIfNeededLocked();
    std::string LastErrorLocked() const;

    mutable std::mutex m_mutex;
    std::FILE* m_file = nullptr;
    std::string m_path;
    std::string m_lastError;
    LogLevel m_minLevel = LogLevel::Info;
    uint64_t m_writtenLines = 0;
    bool m_dirty = false;
};

} // namespace ara
