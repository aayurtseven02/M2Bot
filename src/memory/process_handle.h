// ApexRadarAim Suite - Hedef surec tanitici (RAII)
// ---------------------------------------------------------------------------
// Windows x64 hedef sureci (r5apex_dx12.exe) icin PROCESS_QUERY_LIMITED_INFORMATION
// + PROCESS_VM_READ yetkileriyle tanitici acar. 32-bit surecler reddedilir
// (bu paket yalnizca x64 icindir).
//
// Baslik bilincli olarak <windows.h> icermez: tanitici `void*` olarak tutulur,
// boylece ayni arayuz tasima edilebilir testlerde de derlenebilir.
// ---------------------------------------------------------------------------
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ara {

enum class ProcessOpenError : uint32_t {
    None = 0,
    UnsupportedPlatform,
    InvalidPid,
    NotFound,
    MultipleInstances,
    AccessDenied,
    Not64Bit,
    AlreadyOpen,
    QueryFailed
};

const char* ToString(ProcessOpenError error);

struct ProcessInfo {
    uint32_t pid = 0;
    std::string exeName;
    bool valid = false;
};

class ProcessHandle {
public:
    ProcessHandle() = default;
    ~ProcessHandle();

    ProcessHandle(const ProcessHandle&) = delete;
    ProcessHandle& operator=(const ProcessHandle&) = delete;

    // Ada gore acar. Birden fazla eslesme varsa `MultipleInstances` doner ve
    // `matches` doldurulur; kullanici PID secmelidir.
    ProcessOpenError OpenByName(const std::string& exeName, std::vector<ProcessInfo>& matches);

    // PID ile acar.
    ProcessOpenError OpenByPid(uint32_t pid);

    void Close();
    bool IsOpen() const;
    uint32_t Pid() const;

    // Windows HANDLE degerini opak bicimde dondurur (yoksa nullptr).
    void* NativeHandle() const;

    // Surec hala calisiyor mu? (WaitForSingleObject(0) tabanli)
    bool IsAlive() const;

    // Hedefin 64-bit olup olmadigini denetler (IsWow64Process2 / IsWow64Process).
    bool IsTarget64Bit(bool& is64Bit) const;

    const std::string& ExeName() const { return m_exeName; }
    bool Is64BitTarget() const { return m_is64Bit; }
    ProcessOpenError LastError() const { return m_lastError; }

    // Calisan surecleri ada gore listeler (buyuk/kucuk harf duyarsiz).
    static bool EnumerateByName(const std::string& exeName, std::vector<ProcessInfo>& out);

    static bool IsPlatformSupported();

private:
    void* m_handle = nullptr; // Windows: HANDLE
    uint32_t m_pid = 0;
    std::string m_exeName;
    ProcessOpenError m_lastError = ProcessOpenError::None;
    bool m_is64Bit = false;
};

} // namespace ara
