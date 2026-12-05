// ApexRadarAim Suite - Sinir kontrollu bellek okuyucu
// ---------------------------------------------------------------------------
// * Adres/ofset hesaplamasi (pointer_chain) ile gercek okuma islemi ayridir.
// * Her okuma VirtualQueryEx ile MEM_COMMIT + okunabilir koruma + PAGE_GUARD
//   denetiminden gecer.
// * ReadProcessMemory sonrasi `bytesRead == sizeof(T)` dogrulanir.
// * Tum istatistikler atomiktir; worker thread ve UI ayni okuyucuyu kullanir.
//
// Arayuz (`IMemoryReader`) sayesinde scanner katmani testlerde sahte bir
// okuyucu ile calistirilabilir.
// ---------------------------------------------------------------------------
#pragma once

#include "config/offsets.h"
#include "math/vector3.h"
#include "memory/process_handle.h"

#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <type_traits>

namespace ara {

struct ReadStats {
    uint64_t attempts = 0;
    uint64_t successes = 0;
    uint64_t failures = 0;
    uint64_t rejections = 0; // VirtualQueryEx / sinir reddi
    uint64_t bytesRead = 0;

    double SuccessRate() const {
        if (attempts == 0) {
            return 0.0;
        }
        return (static_cast<double>(successes) / static_cast<double>(attempts)) * 100.0;
    }
};

class IMemoryReader {
public:
    virtual ~IMemoryReader() = default;

    virtual bool IsValid() const = 0;
    virtual bool ReadRaw(uint64_t address, void* buffer, std::size_t size) = 0;
    virtual bool IsReadable(uint64_t address, std::size_t size) const = 0;
    virtual ReadStats Stats() const = 0;
    virtual void ResetStats() = 0;

    // Tur guvenli tek okuma.
    template <typename T>
    bool Read(uint64_t address, T& out) {
        static_assert(std::is_trivially_copyable<T>::value,
                      "Read<T>: T trivially copyable olmali");
        static_assert(sizeof(T) <= kMaxSingleReadBytes,
                      "Read<T>: T tek okuma sinirini asiyor");
        return ReadRaw(address, &out, sizeof(T));
    }

    // Dizi okuma; eleman sayisi ve toplam bayt tasmasi denetlenir.
    bool ReadArray(uint64_t address, void* buffer, std::size_t elementSize,
                   std::size_t count) {
        if (buffer == nullptr || elementSize == 0 || count == 0) {
            return false;
        }
        if (count > (SIZE_MAX / elementSize)) {
            return false;
        }
        const std::size_t total = elementSize * count;
        if (total > kMaxSingleReadBytes) {
            return false;
        }
        return ReadRaw(address, buffer, total);
    }

    // Vector3 okur ve finite dogrulamasi yapar.
    bool ReadVector3(uint64_t address, Vector3& out) {
        Vector3 value;
        if (!Read(address, value)) {
            return false;
        }
        if (!value.IsFinite()) {
            return false;
        }
        out = value;
        return true;
    }

    // ViewAngles (pitch + yaw) okur. Ofsetler ayri olabilir.
    bool ReadViewAngles(uint64_t address, uint64_t pitchOffset, uint64_t yawOffset,
                        ViewAngles& out) {
        if (pitchOffset > (UINT64_MAX - address) || yawOffset > (UINT64_MAX - address)) {
            return false;
        }
        float pitch = 0.0f;
        float yaw = 0.0f;
        if (!Read(address + pitchOffset, pitch)) {
            return false;
        }
        if (!Read(address + yawOffset, yaw)) {
            return false;
        }
        if (!std::isfinite(pitch) || !std::isfinite(yaw)) {
            return false;
        }
        ViewAngles value;
        value.pitch = pitch;
        value.yaw = yaw;
        out = value;
        return true;
    }

    // Sinirli uzunlukta, null ile biten ASCII dizge okur.
    bool ReadCString(uint64_t address, std::string& out, std::size_t maxLength = 32) {
        if (maxLength == 0 || maxLength > 256) {
            return false;
        }
        char buffer[257] = {};
        if (!ReadArray(address, buffer, sizeof(char), maxLength)) {
            return false;
        }
        buffer[maxLength] = '\0';
        std::size_t length = 0;
        while (length < maxLength && buffer[length] != '\0') {
            ++length;
        }
        std::string value(buffer, length);
        for (char c : value) {
            // Kontrol karakterleri log/UI bozmasin.
            if (static_cast<unsigned char>(c) < 0x20u || static_cast<unsigned char>(c) > 0x7Eu) {
                return false;
            }
        }
        out = value;
        return true;
    }
};

// Windows x64 gercek okuyucu. Desteklenmeyen platformda tum okumalar
// guvenli bicimde false doner (uygulama cokmez).
class MemoryReader final : public IMemoryReader {
public:
    MemoryReader() = default;
    explicit MemoryReader(const ProcessHandle& process);
    ~MemoryReader() override = default;

    MemoryReader(const MemoryReader&) = delete;
    MemoryReader& operator=(const MemoryReader&) = delete;

    bool Attach(const ProcessHandle& process);
    void Detach();

    bool IsValid() const override;
    bool ReadRaw(uint64_t address, void* buffer, std::size_t size) override;
    bool IsReadable(uint64_t address, std::size_t size) const override;
    ReadStats Stats() const override;
    void ResetStats() override;

    uint32_t Pid() const { return m_pid; }

private:
    void* m_handle = nullptr; // Windows: HANDLE
    uint32_t m_pid = 0;
    mutable std::atomic<uint64_t> m_attempts { 0 };
    mutable std::atomic<uint64_t> m_successes { 0 };
    mutable std::atomic<uint64_t> m_failures { 0 };
    mutable std::atomic<uint64_t> m_rejections { 0 };
    mutable std::atomic<uint64_t> m_bytes { 0 };
};

} // namespace ara
