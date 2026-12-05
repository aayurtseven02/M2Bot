#include "memory/process_handle.h"

#include <algorithm>
#include <cctype>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <tlhelp32.h>

// Bu paket yalnizca x64 icindir; 32-bit derleme sessizce yanlis pointer
// boyutlariyla calismasin diye derleme zamani durdurulur.
static_assert(sizeof(void*) == 8, "ApexRadarAim Suite x64 derlemesi gerektirir");
static_assert(sizeof(uintptr_t) == 8, "uintptr_t 64-bit olmalidir");

#include <psapi.h>
#endif

namespace ara {
namespace {

#ifdef _WIN32

std::string ToLowerAscii(std::string text) {
    for (char& c : text) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return text;
}

std::string WideToUtf8(const std::wstring& wide) {
    if (wide.empty()) {
        return {};
    }
    const int needed = WideCharToMultiByte(CP_UTF8, 0, wide.data(),
                                           static_cast<int>(wide.size()),
                                           nullptr, 0, nullptr, nullptr);
    if (needed <= 0) {
        return {};
    }
    std::string result(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()),
                        result.data(), needed, nullptr, nullptr);
    return result;
}

std::wstring Utf8ToWide(const std::string& text) {
    if (text.empty()) {
        return {};
    }
    const int needed = MultiByteToWideChar(CP_UTF8, 0, text.data(),
                                           static_cast<int>(text.size()), nullptr, 0);
    if (needed <= 0) {
        return {};
    }
    std::wstring result(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                        result.data(), needed);
    return result;
}

bool TryGetProcessName(HANDLE handle, std::string& name) {
    wchar_t buffer[MAX_PATH * 2] = {};
    DWORD size = static_cast<DWORD>(sizeof(buffer) / sizeof(buffer[0]));
    if (QueryFullProcessImageNameW(handle, 0, buffer, &size) == FALSE) {
        return false;
    }
    const std::wstring fullPath(buffer, size);
    const size_t slash = fullPath.find_last_of(L"\\/");
    const std::wstring file = (slash == std::wstring::npos) ? fullPath : fullPath.substr(slash + 1);
    name = WideToUtf8(file);
    return !name.empty();
}

#endif // _WIN32

} // namespace

const char* ToString(ProcessOpenError error) {
    switch (error) {
        case ProcessOpenError::None: return "basarili";
        case ProcessOpenError::UnsupportedPlatform: return "platform desteklenmiyor (yalnizca Windows x64)";
        case ProcessOpenError::InvalidPid: return "gecersiz PID";
        case ProcessOpenError::NotFound: return "surec bulunamadi";
        case ProcessOpenError::MultipleInstances: return "birden fazla surec eslesti";
        case ProcessOpenError::AccessDenied: return "erisim reddedildi (yonetici olarak calistirin)";
        case ProcessOpenError::Not64Bit: return "hedef surec 64-bit degil";
        case ProcessOpenError::AlreadyOpen: return "zaten acik bir surec var";
        case ProcessOpenError::QueryFailed: return "surec bilgisi alinamadi";
    }
    return "bilinmeyen hata";
}

ProcessHandle::~ProcessHandle() {
    Close();
}

bool ProcessHandle::IsPlatformSupported() {
#ifdef _WIN32
    return true;
#else
    return false;
#endif
}

void ProcessHandle::Close() {
#ifdef _WIN32
    if (m_handle != nullptr) {
        ::CloseHandle(static_cast<HANDLE>(m_handle));
    }
#endif
    m_handle = nullptr;
    m_pid = 0;
    m_exeName.clear();
    m_is64Bit = false;
    m_lastError = ProcessOpenError::None;
}

bool ProcessHandle::IsOpen() const {
    return m_handle != nullptr;
}

uint32_t ProcessHandle::Pid() const {
    return m_pid;
}

void* ProcessHandle::NativeHandle() const {
    return m_handle;
}

bool ProcessHandle::IsAlive() const {
#ifdef _WIN32
    if (m_handle == nullptr) {
        return false;
    }
    DWORD exitCode = 0;
    if (::GetExitCodeProcess(static_cast<HANDLE>(m_handle), &exitCode) == FALSE) {
        return false;
    }
    return exitCode == STILL_ACTIVE;
#else
    return false;
#endif
}

bool ProcessHandle::IsTarget64Bit(bool& is64Bit) const {
    is64Bit = false;
#ifdef _WIN32
    if (m_handle == nullptr) {
        return false;
    }
    HANDLE handle = static_cast<HANDLE>(m_handle);

    // Windows 10+: IsWow64Process2 hem hedef hem de isletim sistemi mimarisini
    // kesin olarak bildirir. Eski sistemlerde IsWow64Process'a dusulur.
    using IsWow64Process2Fn = BOOL(WINAPI*)(HANDLE, USHORT*, USHORT*);
    const HMODULE kernel32 = ::GetModuleHandleW(L"kernel32.dll");
    if (kernel32 != nullptr) {
        const auto isWow64Process2 =
            reinterpret_cast<IsWow64Process2Fn>(
                ::GetProcAddress(kernel32, "IsWow64Process2"));
        if (isWow64Process2 != nullptr) {
            USHORT processMachine = IMAGE_FILE_MACHINE_UNKNOWN;
            USHORT nativeMachine = IMAGE_FILE_MACHINE_UNKNOWN;
            if (isWow64Process2(handle, &processMachine, &nativeMachine) != FALSE) {
                is64Bit = (processMachine == IMAGE_FILE_MACHINE_UNKNOWN);
                return true;
            }
        }
    }

    BOOL wow64 = FALSE;
    if (::IsWow64Process(handle, &wow64) == FALSE) {
        return false;
    }
    // Bu surec x64 oldugu icin hedefin Wow64 olmamasi hedefin 64-bit oldugu
    // anlamina gelir.
    is64Bit = (wow64 == FALSE);
    return true;
#else
    (void)is64Bit;
    return false;
#endif
}

bool ProcessHandle::EnumerateByName(const std::string& exeName, std::vector<ProcessInfo>& out) {
    out.clear();
    if (exeName.empty()) {
        return false;
    }
#ifdef _WIN32
    const std::string wanted = ToLowerAscii(exeName);
    const HANDLE snapshot = ::CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
        return false;
    }

    PROCESSENTRY32W entry {};
    entry.dwSize = sizeof(entry);
    bool ok = false;
    if (::Process32FirstW(snapshot, &entry) != FALSE) {
        do {
            const std::string name = WideToUtf8(entry.szExeFile);
            if (name.empty()) {
                continue;
            }
            if (ToLowerAscii(name) == wanted) {
                ProcessInfo info;
                info.pid = static_cast<uint32_t>(entry.th32ProcessID);
                info.exeName = name;
                info.valid = info.pid != 0;
                if (info.valid) {
                    out.push_back(info);
                }
            }
        } while (::Process32NextW(snapshot, &entry) != FALSE);
        ok = true;
    }
    ::CloseHandle(snapshot);
    return ok;
#else
    (void)out;
    return false;
#endif
}

ProcessOpenError ProcessHandle::OpenByName(const std::string& exeName,
                                           std::vector<ProcessInfo>& matches) {
    matches.clear();
    if (IsOpen()) {
        m_lastError = ProcessOpenError::AlreadyOpen;
        return m_lastError;
    }
    if (exeName.empty()) {
        m_lastError = ProcessOpenError::NotFound;
        return m_lastError;
    }
    if (!IsPlatformSupported()) {
        m_lastError = ProcessOpenError::UnsupportedPlatform;
        return m_lastError;
    }

    if (!EnumerateByName(exeName, matches)) {
        m_lastError = ProcessOpenError::QueryFailed;
        return m_lastError;
    }
    if (matches.empty()) {
        m_lastError = ProcessOpenError::NotFound;
        return m_lastError;
    }
    if (matches.size() > 1) {
        m_lastError = ProcessOpenError::MultipleInstances;
        return m_lastError;
    }

    const ProcessOpenError result = OpenByPid(matches.front().pid);
    if (result == ProcessOpenError::None) {
        m_exeName = matches.front().exeName;
    }
    return result;
}

ProcessOpenError ProcessHandle::OpenByPid(uint32_t pid) {
    if (IsOpen()) {
        m_lastError = ProcessOpenError::AlreadyOpen;
        return m_lastError;
    }
    // PID 0 ve 4 sistem surecleridir; hedef olamaz.
    if (pid == 0 || pid == 4) {
        m_lastError = ProcessOpenError::InvalidPid;
        return m_lastError;
    }
#ifdef _WIN32
    const DWORD access = PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ;
    HANDLE handle = ::OpenProcess(access, FALSE, static_cast<DWORD>(pid));
    if (handle == nullptr) {
        const DWORD code = ::GetLastError();
        m_lastError = (code == ERROR_ACCESS_DENIED)
                          ? ProcessOpenError::AccessDenied
                          : ProcessOpenError::NotFound;
        return m_lastError;
    }

    DWORD exitCode = 0;
    if (::GetExitCodeProcess(handle, &exitCode) == FALSE || exitCode != STILL_ACTIVE) {
        ::CloseHandle(handle);
        m_lastError = ProcessOpenError::NotFound;
        return m_lastError;
    }

    m_handle = handle;
    m_pid = pid;
    m_lastError = ProcessOpenError::None;

    bool is64 = false;
    if (IsTarget64Bit(is64)) {
        m_is64Bit = is64;
        if (!is64) {
            Close();
            m_lastError = ProcessOpenError::Not64Bit;
            return m_lastError;
        }
    }

    std::string exeName;
    if (TryGetProcessName(handle, exeName)) {
        m_exeName = exeName;
    }
    return ProcessOpenError::None;
#else
    (void)pid;
    m_lastError = ProcessOpenError::UnsupportedPlatform;
    return m_lastError;
#endif
}

} // namespace ara
