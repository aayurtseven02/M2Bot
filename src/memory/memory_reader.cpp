#include "memory/memory_reader.h"

#include <algorithm>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#ifndef PAGE_TARGETS_INVALID
#define PAGE_TARGETS_INVALID 0x40000000
#endif
#endif

namespace ara {
namespace {

// x64 kullanici modu adres ust siniri.
constexpr uint64_t kMaxUserAddress = 0x00007FFFFFFF0000ULL;

bool RangeIsSane(uint64_t address, std::size_t size) {
    if (address == 0 || size == 0 || size > kMaxSingleReadBytes) {
        return false;
    }
    if (address >= kMaxUserAddress) {
        return false;
    }
    if (size > static_cast<std::size_t>(kMaxUserAddress - address)) {
        return false;
    }
    return true;
}

#ifdef _WIN32

bool IsProtectionReadable(DWORD protect) {
    if ((protect & PAGE_NOACCESS) != 0 || (protect & PAGE_GUARD) != 0 ||
        (protect & PAGE_TARGETS_INVALID) != 0) {
        return false;
    }
    const DWORD readable = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY |
                           PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    return (protect & readable) != 0;
}

#endif

} // namespace

MemoryReader::MemoryReader(const ProcessHandle& process) {
    Attach(process);
}

bool MemoryReader::Attach(const ProcessHandle& process) {
    Detach();
    if (!process.IsOpen() || process.NativeHandle() == nullptr) {
        return false;
    }
    m_handle = process.NativeHandle();
    m_pid = process.Pid();
    ResetStats();
    return true;
}

void MemoryReader::Detach() {
    // Tanitici sahibi ProcessHandle'dir; burada yalnizca referans birakilir.
    m_handle = nullptr;
    m_pid = 0;
    ResetStats();
}

bool MemoryReader::IsValid() const {
#ifdef _WIN32
    return m_handle != nullptr && m_pid != 0;
#else
    return false;
#endif
}

ReadStats MemoryReader::Stats() const {
    ReadStats stats;
    stats.attempts = m_attempts.load(std::memory_order_relaxed);
    stats.successes = m_successes.load(std::memory_order_relaxed);
    stats.failures = m_failures.load(std::memory_order_relaxed);
    stats.rejections = m_rejections.load(std::memory_order_relaxed);
    stats.bytesRead = m_bytes.load(std::memory_order_relaxed);
    return stats;
}

void MemoryReader::ResetStats() {
    m_attempts.store(0, std::memory_order_relaxed);
    m_successes.store(0, std::memory_order_relaxed);
    m_failures.store(0, std::memory_order_relaxed);
    m_rejections.store(0, std::memory_order_relaxed);
    m_bytes.store(0, std::memory_order_relaxed);
}

bool MemoryReader::IsReadable(uint64_t address, std::size_t size) const {
    if (!RangeIsSane(address, size)) {
        return false;
    }
#ifdef _WIN32
    if (m_handle == nullptr) {
        return false;
    }
    HANDLE handle = static_cast<HANDLE>(m_handle);
    const uint64_t end = address + static_cast<uint64_t>(size);
    uint64_t cursor = address;

    // Okuma araligi birden fazla bolgeye yayilabilir; her parcayi dogrula.
    while (cursor < end) {
        MEMORY_BASIC_INFORMATION info {};
        const SIZE_T queried = ::VirtualQueryEx(handle,
                                                reinterpret_cast<LPCVOID>(static_cast<uintptr_t>(cursor)),
                                                &info, sizeof(info));
        if (queried != sizeof(info)) {
            return false;
        }
        if (info.State != MEM_COMMIT) {
            return false;
        }
        if (!IsProtectionReadable(info.Protect)) {
            return false;
        }
        const uint64_t regionBase = reinterpret_cast<uint64_t>(info.BaseAddress);
        if (info.RegionSize == 0) {
            return false;
        }
        const uint64_t regionEnd = regionBase + static_cast<uint64_t>(info.RegionSize);
        if (regionEnd <= cursor) {
            return false;
        }
        cursor = regionEnd;
    }
    return true;
#else
    (void)address;
    (void)size;
    return false;
#endif
}

bool MemoryReader::ReadRaw(uint64_t address, void* buffer, std::size_t size) {
    m_attempts.fetch_add(1, std::memory_order_relaxed);

    if (buffer == nullptr || !IsValid() || !RangeIsSane(address, size)) {
        m_rejections.fetch_add(1, std::memory_order_relaxed);
        m_failures.fetch_add(1, std::memory_order_relaxed);
        return false;
    }

    if (!IsReadable(address, size)) {
        m_rejections.fetch_add(1, std::memory_order_relaxed);
        m_failures.fetch_add(1, std::memory_order_relaxed);
        return false;
    }

#ifdef _WIN32
    SIZE_T bytesRead = 0;
    const BOOL ok = ::ReadProcessMemory(static_cast<HANDLE>(m_handle),
                                        reinterpret_cast<LPCVOID>(static_cast<uintptr_t>(address)),
                                        buffer, size, &bytesRead);
    if (ok == FALSE || bytesRead != size) {
        m_failures.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    m_successes.fetch_add(1, std::memory_order_relaxed);
    m_bytes.fetch_add(static_cast<uint64_t>(size), std::memory_order_relaxed);
    return true;
#else
    // Desteklenmeyen platform: okuma yapilmaz, cokme de olmaz.
    m_failures.fetch_add(1, std::memory_order_relaxed);
    return false;
#endif
}

} // namespace ara
