#pragma once
#include <Windows.h>
#include <TlHelp32.h>
#include <cstdint>
#include <vector>

class MemoryManager {
public:
    MemoryManager() = default;
    ~MemoryManager() { Close(); }

    bool Attach(const wchar_t* processName) {
        Close();
        m_pid = GetProcessIdByName(processName);
        if (m_pid == 0) return false;

        m_process = OpenProcess(
            PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION | PROCESS_QUERY_INFORMATION,
            FALSE,
            m_pid
        );
        if (!m_process) return false;

        m_moduleBase = GetModuleBaseAddress(m_pid, processName);
        return (m_moduleBase != 0);
    }

    void Close() {
        if (m_process) {
            CloseHandle(m_process);
            m_process = nullptr;
        }
        m_pid = 0;
        m_moduleBase = 0;
    }

    bool IsAttached() const {
        if (!m_process) return false;
        DWORD exitCode = 0;
        return GetExitCodeProcess(m_process, &exitCode) && exitCode == STILL_ACTIVE;
    }

    uintptr_t GetModuleBase() const { return m_moduleBase; }
    DWORD GetPid() const { return m_pid; }

    template <typename T>
    bool ReadMemory(uintptr_t address, T& outValue) const {
        if (!m_process || address == 0) return false;
        SIZE_T bytesRead = 0;
        return ReadProcessMemory(
            m_process,
            reinterpret_cast<LPCVOID>(address),
            &outValue,
            sizeof(T),
            &bytesRead
        ) && bytesRead == sizeof(T);
    }

    template <typename T>
    bool WriteMemory(uintptr_t address, const T& value) const {
        if (!m_process || address == 0) return false;
        SIZE_T bytesWritten = 0;
        return WriteProcessMemory(
            m_process,
            reinterpret_cast<LPVOID>(address),
            &value,
            sizeof(T),
            &bytesWritten
        ) && bytesWritten == sizeof(T);
    }

    template <typename T>
    bool ReadPointerChain(uintptr_t baseAddress, const std::vector<uintptr_t>& offsets, T& outValue) const {
        uintptr_t current = 0;
        if (!ReadMemory<uintptr_t>(baseAddress, current) || current == 0) {
            return false;
        }

        for (size_t i = 0; i < offsets.size(); ++i) {
            if (i + 1 < offsets.size()) {
                if (!ReadMemory<uintptr_t>(current + offsets[i], current) || current == 0) {
                    return false;
                }
            }
            else {
                return ReadMemory<T>(current + offsets[i], outValue);
            }
        }
        return false;
    }

private:
    static DWORD GetProcessIdByName(const wchar_t* processName) {
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snap == INVALID_HANDLE_VALUE) return 0;

        PROCESSENTRY32W entry{};
        entry.dwSize = sizeof(entry);
        DWORD pid = 0;

        if (Process32FirstW(snap, &entry)) {
            do {
                if (_wcsicmp(entry.szExeFile, processName) == 0) {
                    pid = entry.th32ProcessID;
                    break;
                }
            } while (Process32NextW(snap, &entry));
        }
        CloseHandle(snap);
        return pid;
    }

    static uintptr_t GetModuleBaseAddress(DWORD pid, const wchar_t* moduleName) {
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
        if (snap == INVALID_HANDLE_VALUE) return 0;

        MODULEENTRY32W entry{};
        entry.dwSize = sizeof(entry);
        uintptr_t baseAddr = 0;

        if (Module32FirstW(snap, &entry)) {
            do {
                if (_wcsicmp(entry.szModule, moduleName) == 0) {
                    baseAddr = reinterpret_cast<uintptr_t>(entry.modBaseAddr);
                    break;
                }
            } while (Module32NextW(snap, &entry));
        }
        CloseHandle(snap);
        return baseAddr;
    }

    HANDLE m_process = nullptr;
    DWORD m_pid = 0;
    uintptr_t m_moduleBase = 0;
};
