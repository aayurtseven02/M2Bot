#ifndef GMB_MEMORY_READER_H
#define GMB_MEMORY_READER_H

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace gmb {

class MemoryReader {
public:
    MemoryReader() = default;
    ~MemoryReader();

    MemoryReader(const MemoryReader&) = delete;
    MemoryReader& operator=(const MemoryReader&) = delete;

    bool Open(DWORD process_id);
    bool OpenReadWrite(DWORD process_id);
    void Close();
    bool IsOpen() const { return process_ != nullptr; }
    HANDLE Handle() const { return process_; }
    DWORD LastError() const { return last_error_; }

    bool IsReadable(std::uintptr_t address, std::size_t size) const;
    bool ReadBytes(std::uintptr_t address, void* output, std::size_t size) const;
    bool WriteBytes(std::uintptr_t address, const void* input, std::size_t size) const;
    bool ReadPointer(std::uintptr_t address, std::uintptr_t& pointer) const;

    template <typename T>
    bool Read(std::uintptr_t address, T& output) const {
        static_assert(std::is_trivially_copyable<T>::value, "T yalnizca ham veri olabilir");
        return ReadBytes(address, &output, sizeof(T));
    }

    static bool IsReadableProtection(DWORD protection);
    static bool IsWritableProtection(DWORD protection);
    static bool AddOffset(std::uintptr_t base, std::uint32_t offset, std::uintptr_t& result);

private:
    HANDLE process_ = nullptr;
    mutable DWORD last_error_ = ERROR_SUCCESS;
};

} // namespace gmb

#endif