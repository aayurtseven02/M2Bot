// ApexRadarAim Suite - Canli validasyon katmani
// ---------------------------------------------------------------------------
// Bellekten okunan her deger kullanilmadan once buradan gecer:
//   * null / adres araligi
//   * NaN / Inf
//   * takim, saglik, lifeState araligi
//   * dunya koordinat akil kontrolu (sanity radius)
//   * yuva indeksi ve yinelenen isaretci
// Offset konfigurasyonu da (EntityValidator::ValidateOffsets) yukleme
// sirasinda yapisal olarak dogrulanir.
// ---------------------------------------------------------------------------
#pragma once

#include "config/offsets.h"
#include "config/settings.h"
#include "math/vector3.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace ara {

constexpr size_t kMaxSnapshotEntities = 512;
constexpr uint32_t kRejectReasonCount = 16;

enum class RejectReason : uint32_t {
    None = 0,
    NullAddress,
    AddressOutOfRange,
    ReadFailed,
    NotFinite,
    TeamInvalid,
    HealthInvalid,
    DeadEntity,
    SlotInvalid,
    OutOfRange,
    Duplicate,
    StaleSnapshot,
    Count
};

const char* ToString(RejectReason reason);

struct EntitySnapshot {
    uint32_t slot = 0;
    uint64_t address = 0;
    int32_t team = 0;
    int32_t health = 0;
    int32_t maxHealth = 0;
    uint8_t lifeState = 0;
    Vector3 position;
    Vector3 velocity;
    float distance = 0.0f;
    bool alive = false;
    bool enemy = false;
    bool valid = false;
};

struct LocalPlayerSnapshot {
    uint64_t address = 0;
    Vector3 position;
    Vector3 eyePosition;
    ViewAngles viewAngles;
    int32_t team = 0;
    bool valid = false;
};

struct WorldSnapshot {
    LocalPlayerSnapshot local;
    std::array<EntitySnapshot, kMaxSnapshotEntities> entities = {};
    size_t count = 0;
    uint64_t rejected = 0;
    uint64_t frameId = 0;
    std::array<uint32_t, kRejectReasonCount> rejectionByReason = {};
};

// Dogrulama sinirlari; OffsetsConfig + AppSettings'ten turetilir.
struct ValidationLimits {
    float sanityRadius = 200000.0f;
    float maxDistance = 1000.0f;
    int32_t minTeam = 0;
    int32_t maxTeam = 64;
    int32_t minHealth = 0;
    int32_t maxHealth = 5000;
    uint8_t aliveLifeState = 0;
    bool allowDead = false;
    uint32_t maxEntities = 512;
    uint32_t maxSlot = kHardMaxEntitySlots;
};

class EntityValidator {
public:
    // Tek bir entity'yi dogrular. Basarisizlikta `reason` doldurulur.
    bool ValidateEntity(const EntitySnapshot& entity,
                        const LocalPlayerSnapshot& local,
                        const ValidationLimits& limits,
                        RejectReason& reason) const;

    bool ValidateLocalPlayer(const LocalPlayerSnapshot& local,
                             const ValidationLimits& limits,
                             RejectReason& reason) const;

    // Radar/aim icin kullanilacak bakis acisi gecerli mi?
    bool ValidateViewAngles(const ViewAngles& angles) const;

    // Offsets dosyasini yapisal olarak dogrular (derinlemesine, oyun
    // bilgisi gerektirmeyen kontroller).
    static OffsetValidation ValidateOffsets(const OffsetsConfig& offsets);

    static ValidationLimits MakeLimits(const OffsetsConfig& offsets,
                                       const AppSettings& settings);
};

} // namespace ara
