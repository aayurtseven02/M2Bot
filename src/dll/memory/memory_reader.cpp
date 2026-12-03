#include "memory_reader.h"

#include <algorithm>
#include <cstdint>
#include <limits>

namespace gmb {

static_assert(sizeof(void*) == 4, "GameMemoryBridge yalnizca x86 (Win32) hedefler");
static_assert(sizeof(std::uintptr_t) == 4, "uintptr_t dort bayt olmalidir");
static_assert(sizeof(DWORD) == 4, "DWORD dort bayt olmalidir");

MemoryReader::~MemoryReader() {
    Close();
}

bool MemoryReader::Open(DWORD process_id) {
    Close();
    if (process_id == 0) {
        last_error_ = ERROR_INVALID_PARAMETER;
        return false;
    }
    process_ = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, FALSE, process_id);
    if (process_ == nullptr) {
        last_error_ = GetLastError();
        return false;
    }
    last_error_ = ERROR_SUCCESS;
    return true;
}

bool MemoryReader::OpenReadWrite(DWORD process_id) {
    Close();
    if (process_id == 0) {
        last_error_ = ERROR_INVALID_PARAMETER;
        return false;
    }
    process_ = OpenProcess(PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION |
                               PROCESS_QUERY_INFORMATION,
                           FALSE, process_id);
    if (process_ == nullptr) {
        last_error_ = GetLastError();
        return false;
    }
    last_error_ = ERROR_SUCCESS;
    return true;
}

void MemoryReader::Close() {
    if (process_ != nullptr) {
        CloseHandle(process_);
        process_ = nullptr;
    }
}

bool MemoryReader::IsWritableProtection(DWORD protection) {
    if ((protection & (PAGE_NOACCESS | PAGE_GUARD | PAGE_READONLY | PAGE_EXECUTE_READ)) != 0) {
        return false;
    }
    switch (protection & 0xFFu) {
    case PAGE_READWRITE:
    case PAGE_WRITECOPY:
    case PAGE_EXECUTE_READWRITE:
    case PAGE_EXECUTE_WRITECOPY:
        return true;
    default:
        return false;
    }
}

bool MemoryReader::IsReadableProtection(DWORD protection) {
    if ((protection & (PAGE_NOACCESS | PAGE_GUARD)) != 0) {
        return false;
    }
    switch (protection & 0xFFu) {
    case PAGE_READONLY:
    case PAGE_READWRITE:
    case PAGE_WRITECOPY:
    case PAGE_EXECUTE_READ:
    case PAGE_EXECUTE_READWRITE:
    case PAGE_EXECUTE_WRITECOPY:
        return true;
    default:
        return false;
    }
}

bool MemoryReader::AddOffset(std::uintptr_t base, std::uint32_t offset, std::uintptr_t& result) {
    const std::uintptr_t value = static_cast<std::uintptr_t>(offset);
    if (base > std::numeric_limits<std::uintptr_t>::max() - value) {
        return false;
    }
    result = base + value;
    return result >= base;
}

bool MemoryReader::IsReadable(std::uintptr_t address, std::size_t size) const {
    if (process_ == nullptr || address == 0 || size == 0) {
        last_error_ = address == 0 ? ERROR_INVALID_ADDRESS : ERROR_INVALID_PARAMETER;
        return false;
    }
    if (size > std::numeric_limits<std::size_t>::max() - address) {
        last_error_ = ERROR_ARITHMETIC_OVERFLOW;
        return false;
    }

    std::uintptr_t current = address;
    std::size_t remaining = size;
    while (remaining > 0) {
        MEMORY_BASIC_INFORMATION information{};
        const SIZE_T queried = VirtualQueryEx(process_, reinterpret_cast<LPCVOID>(current),
                                              &information, sizeof(information));
        if (queried != sizeof(information)) {
            last_error_ = GetLastError();
            if (last_error_ == ERROR_SUCCESS) last_error_ = ERROR_INVALID_ADDRESS;
            return false;
        }
        if (information.State != MEM_COMMIT ||
            !IsReadableProtection(information.Protect)) {
            last_error_ = ERROR_NOACCESS;
            return false;
        }

        const std::uintptr_t region_base = reinterpret_cast<std::uintptr_t>(information.BaseAddress);
        if (current < region_base || information.RegionSize > std::numeric_limits<std::size_t>::max()) {
            last_error_ = ERROR_INVALID_ADDRESS;
            return false;
        }
        const std::size_t region_offset = static_cast<std::size_t>(current - region_base);
        if (region_offset >= information.RegionSize) {
            last_error_ = ERROR_INVALID_ADDRESS;
            return false;
        }
        const std::size_t available = static_cast<std::size_t>(information.RegionSize) - region_offset;
        const std::size_t step = std::min(remaining, available);
        current += step;
        remaining -= step;
    }
    last_error_ = ERROR_SUCCESS;
    return true;
}

bool MemoryReader::ReadBytes(std::uintptr_t address, void* output, std::size_t size) const {
    if (output == nullptr || size == 0) {
        last_error_ = ERROR_INVALID_PARAMETER;
        return false;
    }
    if (!IsReadable(address, size)) {
        return false;
    }

    SIZE_T bytes_read = 0;
    const BOOL ok = ReadProcessMemory(process_, reinterpret_cast<LPCVOID>(address),
                                      output, static_cast<SIZE_T>(size), &bytes_read);
    if (!ok || bytes_read != static_cast<SIZE_T>(size)) {
        last_error_ = GetLastError();
        if (last_error_ == ERROR_SUCCESS) last_error_ = ERROR_PARTIAL_COPY;
        return false;
    }
    last_error_ = ERROR_SUCCESS;
    return true;
}

bool MemoryReader::WriteBytes(std::uintptr_t address, const void* input, std::size_t size) const {
    if (input == nullptr || size == 0 || process_ == nullptr || address == 0) {
        last_error_ = ERROR_INVALID_PARAMETER;
        return false;
    }
    if (size > std::numeric_limits<std::size_t>::max() - address) {
        last_error_ = ERROR_ARITHMETIC_OVERFLOW;
        return false;
    }

    std::uintptr_t current = address;
    std::size_t remaining = size;
    while (remaining > 0) {
        MEMORY_BASIC_INFORMATION information{};
        const SIZE_T queried = VirtualQueryEx(process_, reinterpret_cast<LPCVOID>(current),
                                              &information, sizeof(information));
        if (queried != sizeof(information)) {
            last_error_ = GetLastError();
            if (last_error_ == ERROR_SUCCESS) last_error_ = ERROR_INVALID_ADDRESS;
            return false;
        }
        if (information.State != MEM_COMMIT ||
            !IsWritableProtection(information.Protect)) {
            last_error_ = ERROR_NOACCESS;
            return false;
        }
        const std::uintptr_t region_base =
            reinterpret_cast<std::uintptr_t>(information.BaseAddress);
        if (current < region_base || information.RegionSize >
                                        std::numeric_limits<std::size_t>::max()) {
            last_error_ = ERROR_INVALID_ADDRESS;
            return false;
        }
        const std::size_t region_offset = static_cast<std::size_t>(current - region_base);
        if (region_offset >= information.RegionSize) {
            last_error_ = ERROR_INVALID_ADDRESS;
            return false;
        }
        const std::size_t available =
            static_cast<std::size_t>(information.RegionSize) - region_offset;
        const std::size_t step = std::min(remaining, available);
        current += step;
        remaining -= step;
    }

    SIZE_T written = 0;
    const BOOL ok = WriteProcessMemory(process_, reinterpret_cast<LPVOID>(address),
                                       input, static_cast<SIZE_T>(size), &written);
    if (!ok || written != static_cast<SIZE_T>(size)) {
        last_error_ = GetLastError();
        if (last_error_ == ERROR_SUCCESS) last_error_ = ERROR_PARTIAL_COPY;
        return false;
    }
    last_error_ = ERROR_SUCCESS;
    return true;
}

bool MemoryReader::ReadPointer(std::uintptr_t address, std::uintptr_t& pointer) const {
    std::uint32_t value = 0;
    if (!Read(address, value)) {
        return false;
    }
    if (value == 0) {
        last_error_ = ERROR_INVALID_ADDRESS;
        return false;
    }
    pointer = static_cast<std::uintptr_t>(value);
    return true;
}

} // namespace gmb