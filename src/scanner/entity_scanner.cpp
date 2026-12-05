#include "scanner/entity_scanner.h"

#include "math/angle_math.h"
#include "memory/pointer_chain.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <unordered_set>
#include <vector>

namespace ara {
namespace {

constexpr uint64_t kMaxUserAddress = 0x00007FFFFFFF0000ULL;

bool SafeAdd(uint64_t base, uint64_t offset, uint64_t& out) {
    if (base > (UINT64_MAX - offset)) {
        return false;
    }
    out = base + offset;
    return true;
}

bool SafeMulAdd(uint64_t base, uint64_t index, uint64_t stride, uint64_t& out) {
    if (stride != 0 && index > (UINT64_MAX / stride)) {
        return false;
    }
    const uint64_t product = index * stride;
    return SafeAdd(base, product, out);
}

bool SanityAddress(uint64_t address) {
    return address != 0 && address < kMaxUserAddress;
}

bool EqualsIgnoreCase(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t i = 0; i < a.size(); ++i) {
        const auto left = static_cast<unsigned char>(a[i]);
        const auto right = static_cast<unsigned char>(b[i]);
        if (std::tolower(left) != std::tolower(right)) {
            return false;
        }
    }
    return true;
}

// Dogrulama sinirlarini offsets + tarama sinirlarindan uretir.
ValidationLimits BuildValidationLimits(const OffsetsConfig& offsets,
                                       const ScannerLimits& limits) {
    ValidationLimits validation;
    validation.sanityRadius = offsets.capture.sanityRadius;
    validation.maxDistance = std::min(limits.maxDistance, offsets.capture.maxRange);
    validation.maxEntities = std::min<uint32_t>(limits.maxEntities,
                                                static_cast<uint32_t>(kMaxSnapshotEntities));
    validation.aliveLifeState = offsets.layout.aliveLifeState;
    validation.allowDead = false;
    validation.maxSlot = std::min<uint32_t>(
        std::max<uint32_t>(limits.maxSlots, 1u), kHardMaxEntitySlots);
    if (offsets.layout.maxSlots != 0) {
        validation.maxSlot = std::min(validation.maxSlot, offsets.layout.maxSlots);
    }
    return validation;
}

} // namespace

bool ResolveAddresses(IMemoryReader& reader,
                      const std::map<std::string, uint64_t>& moduleBases,
                      const OffsetProfile& profile,
                      ResolvedAddresses& out,
                      std::string& error) {
    out = ResolvedAddresses();
    out.profileLabel = profile.label;
    error.clear();

    if (!reader.IsValid()) {
        error = "bellek okuyucu gecersiz";
        return false;
    }

    auto resolve = [&](const OffsetChain& chain, uint64_t& destination,
                       const char* name) -> bool {
        if (chain.rva == 0 || chain.module.empty()) {
            error = std::string(name) + ": zincir tanimsiz";
            return false;
        }
        auto it = moduleBases.find(chain.module);
        if (it == moduleBases.end()) {
            // Modul adi buyuk/kucuk harf farkiyla yazilmis olabilir.
            for (auto moduleIt = moduleBases.begin(); moduleIt != moduleBases.end(); ++moduleIt) {
                if (EqualsIgnoreCase(moduleIt->first, chain.module)) {
                    it = moduleIt;
                    break;
                }
            }
        }
        if (it == moduleBases.end()) {
            error = std::string(name) + ": modul bulunamadi (" + chain.module + ")";
            return false;
        }
        if (it->second == 0) {
            error = std::string(name) + ": modul tabani sifir (" + chain.module + ")";
            return false;
        }
        uint64_t address = 0;
        std::string resolveError;
        if (!ResolveOffsetChain(reader, it->second, chain, address, resolveError)) {
            error = std::string(name) + ": " + resolveError;
            return false;
        }
        destination = address;
        return true;
    };

    if (!resolve(profile.localPlayer, out.localPlayer, "localPlayer")) {
        return false;
    }
    if (!resolve(profile.entityList, out.entityList, "entityList")) {
        return false;
    }
    if (!resolve(profile.viewAngles, out.viewAngles, "viewAngles")) {
        return false;
    }
    // Görünüm matrisi opsiyonel: radar/aim bunu zorunlu tutmaz.
    if (!resolve(profile.viewMatrix, out.viewMatrix, "viewMatrix")) {
        out.viewMatrix = 0;
        error.clear();
    }
    if (profile.boneCache.HasBase()) {
        uint64_t boneAddress = 0;
        if (!resolve(profile.boneCache, boneAddress, "boneCache")) {
            out.boneCache = 0;
            error.clear(); // opsiyonel zincir, ana hatayi kirletmez
        } else {
            out.boneCache = boneAddress;
        }
    }
    return true;
}

EntityScanner::EntityScanner(IMemoryReader& reader, FileLogger* logger)
    : m_reader(reader), m_logger(logger) {}

void EntityScanner::Reset() {
    m_frameId = 0;
}

bool EntityScanner::ReadLocalPlayer(const ResolvedAddresses& addresses,
                                    const OffsetsConfig& offsets,
                                    const ValidationLimits& limits,
                                    LocalPlayerSnapshot& out,
                                    std::string& error) {
    out = LocalPlayerSnapshot();
    error.clear();

    if (!SanityAddress(addresses.localPlayer)) {
        error = "local player adresi gecersiz";
        return false;
    }

    const EntityFieldOffsets& fields = offsets.layout.fields;
    LocalPlayerSnapshot local;
    local.address = addresses.localPlayer;

    uint64_t positionAddress = 0;
    if (!SafeAdd(local.address, fields.position, positionAddress)) {
        error = "local player konum adresi tasiyor";
        return false;
    }
    if (!m_reader.ReadVector3(positionAddress, local.position)) {
        error = "local player konumu okunamadi";
        return false;
    }

    local.eyePosition = local.position;
    if (offsets.layout.eyePosition != 0) {
        uint64_t eyeAddress = 0;
        if (SafeAdd(local.address, offsets.layout.eyePosition, eyeAddress)) {
            Vector3 eye;
            if (m_reader.ReadVector3(eyeAddress, eye)) {
                // Goz konumu mantikli olmali: konumdan cok uzak olamaz.
                const float delta = eye.DistanceTo(local.position);
                if (std::isfinite(delta) && delta < 5.0f) {
                    local.eyePosition = eye;
                }
            }
        }
    }

    int32_t team = 0;
    uint64_t teamAddress = 0;
    if (fields.team != 0 && SafeAdd(local.address, fields.team, teamAddress) &&
        m_reader.Read<int32_t>(teamAddress, team)) {
        local.team = team;
    }

    // Kamera acilari global viewAngles zincirinden okunur.
    if (SanityAddress(addresses.viewAngles)) {
        ViewAngles angles;
        if (m_reader.ReadViewAngles(addresses.viewAngles,
                                    offsets.layout.viewPitchOffset,
                                    offsets.layout.viewYawOffset,
                                    angles)) {
            local.viewAngles = angles;
        }
    }

    RejectReason reason = RejectReason::None;
    local.valid = m_validator.ValidateLocalPlayer(local, limits, reason);
    if (!local.valid) {
        error = std::string("local player dogrulanamadi: ") + ToString(reason);
        return false;
    }

    out = local;
    return true;
}

bool EntityScanner::ReadEntityFields(uint64_t entityAddress,
                                     uint32_t slot,
                                     const OffsetsConfig& offsets,
                                     const LocalPlayerSnapshot& local,
                                     const ValidationLimits& limits,
                                     const ScannerLimits& scanLimits,
                                     EntitySnapshot& out,
                                     RejectReason& reason) {
    reason = RejectReason::None;
    EntitySnapshot entity;
    entity.address = entityAddress;
    entity.slot = slot;

    const EntityFieldOffsets& fields = offsets.layout.fields;

    uint64_t address = 0;
    if (!SafeAdd(entityAddress, fields.position, address) ||
        !m_reader.ReadVector3(address, entity.position)) {
        reason = RejectReason::ReadFailed;
        return false;
    }

    if (fields.team == 0 || !SafeAdd(entityAddress, fields.team, address) ||
        !m_reader.Read<int32_t>(address, entity.team)) {
        reason = RejectReason::ReadFailed;
        return false;
    }

    if (fields.health == 0 || !SafeAdd(entityAddress, fields.health, address) ||
        !m_reader.Read<int32_t>(address, entity.health)) {
        reason = RejectReason::ReadFailed;
        return false;
    }

    entity.maxHealth = 100; // bilinmiyorsa makul varsayilan
    if (fields.maxHealth != 0 && SafeAdd(entityAddress, fields.maxHealth, address)) {
        int32_t maxHealth = 0;
        if (m_reader.Read<int32_t>(address, maxHealth) && maxHealth > 0 && maxHealth <= 10000) {
            entity.maxHealth = maxHealth;
        }
    }

    uint8_t lifeState = limits.aliveLifeState;
    if (fields.lifeState != 0 && SafeAdd(entityAddress, fields.lifeState, address)) {
        if (!m_reader.Read<uint8_t>(address, lifeState)) {
            reason = RejectReason::ReadFailed;
            return false;
        }
    }
    entity.lifeState = lifeState;

    if (scanLimits.readVelocity && fields.velocity != 0 &&
        SafeAdd(entityAddress, fields.velocity, address)) {
        Vector3 velocity;
        if (m_reader.ReadVector3(address, velocity)) {
            entity.velocity = velocity;
        }
    }

    if (scanLimits.readIndex && fields.index != 0 &&
        SafeAdd(entityAddress, fields.index, address)) {
        int32_t index = -1;
        if (m_reader.Read<int32_t>(address, index) && index > 0) {
            // Yuva numarasi tarama araliginin disina cikamaz.
            if (static_cast<uint32_t>(index) < limits.maxSlot) {
                entity.slot = static_cast<uint32_t>(index);
            }
        }
    }

    entity.alive = (entity.lifeState == limits.aliveLifeState) && entity.health > 0;

    if (local.valid) {
        float distance = 0.0f;
        if (TryDistance(local.position, entity.position, distance)) {
            entity.distance = distance;
        }
    }

    if (!m_validator.ValidateEntity(entity, local, limits, reason)) {
        return false;
    }

    entity.enemy = (entity.team != local.team);
    entity.valid = true;
    out = entity;
    return true;
}

bool EntityScanner::Scan(const ResolvedAddresses& addresses,
                         const OffsetsConfig& offsets,
                         const ScannerLimits& limits,
                         WorldSnapshot& out,
                         std::string& error) {
    out = WorldSnapshot();
    error.clear();

    if (!m_reader.IsValid()) {
        error = "bellek okuyucu gecersiz";
        return false;
    }

    ValidationLimits validation = BuildValidationLimits(offsets, limits);
    if (!std::isfinite(validation.maxDistance) || validation.maxDistance <= 0.0f) {
        error = "mesafe siniri gecersiz";
        return false;
    }

    LocalPlayerSnapshot local;
    if (!ReadLocalPlayer(addresses, offsets, validation, local, error)) {
        return false;
    }
    out.local = local;

    if (!SanityAddress(addresses.entityList)) {
        error = "entity list adresi gecersiz";
        return false;
    }

    const EntityLayout& layout = offsets.layout;
    if (layout.entityStride == 0 || layout.listStride == 0) {
        error = "entity yerlesimi gecersiz (stride sifir)";
        return false;
    }

    const uint32_t maxSlots = std::min<uint32_t>(
        std::min<uint32_t>(limits.maxSlots, layout.maxSlots),
        kHardMaxEntitySlots);
    if (maxSlots == 0) {
        error = "taranacak yuva sayisi sifir";
        return false;
    }

    std::unordered_set<uint64_t> seenAddresses;
    seenAddresses.reserve(std::min<uint32_t>(maxSlots, 2048));

    uint32_t readFailures = 0;
    const uint32_t maxEntityCount = std::min<uint32_t>(
        std::min<uint32_t>(limits.maxEntities, validation.maxEntities),
        static_cast<uint32_t>(kMaxSnapshotEntities));

    for (uint32_t slot = 0; slot < maxSlots; ++slot) {
        uint64_t entryAddress = 0;

        if (layout.slotsPerChunk != 0) {
            const uint64_t chunkIndex = slot / layout.slotsPerChunk;
            uint64_t chunkPointerAddress = 0;
            if (!SafeMulAdd(addresses.entityList, chunkIndex, layout.listStride,
                            chunkPointerAddress)) {
                ++readFailures;
                continue;
            }
            uint64_t chunk = 0;
            if (!m_reader.Read<uint64_t>(chunkPointerAddress, chunk) || chunk == 0) {
                ++readFailures;
                continue;
            }
            if (!SanityAddress(chunk)) {
                ++readFailures;
                continue;
            }
            const uint64_t withinChunk = slot % layout.slotsPerChunk;
            if (!SafeMulAdd(chunk, withinChunk, layout.entityStride, entryAddress)) {
                ++readFailures;
                continue;
            }
        } else {
            if (!SafeMulAdd(addresses.entityList, slot, layout.entityStride, entryAddress)) {
                ++readFailures;
                continue;
            }
        }

        uint64_t entityAddress = 0;
        if (!m_reader.Read<uint64_t>(entryAddress, entityAddress) ||
            !SanityAddress(entityAddress)) {
            continue;
        }

        if (!seenAddresses.insert(entityAddress).second) {
            ++out.rejected;
            ++out.rejectionByReason[static_cast<size_t>(RejectReason::Duplicate)];
            continue;
        }

        EntitySnapshot entity;
        RejectReason reason = RejectReason::None;
        if (!ReadEntityFields(entityAddress, slot, offsets, local, validation, limits,
                              entity, reason)) {
            ++out.rejected;
            ++out.rejectionByReason[static_cast<size_t>(reason)];
            continue;
        }

        if (out.count >= maxEntityCount) {
            break;
        }

        out.entities[out.count++] = entity;
    }

    if (out.count == 0) {
        error = "gecerli entity bulunamadi (slot=" + std::to_string(maxSlots) +
                ", okuma hatasi=" + std::to_string(readFailures) +
                ")";
        if (m_logger != nullptr) {
            m_logger->Logf(LogLevel::Warn, "scanner", "%s", error.c_str());
        }
        return false;
    }

    out.frameId = ++m_frameId;
    return true;
}

bool EntityScanner::ReadBonePosition(uint64_t entityAddress,
                                     BoneTarget bone,
                                     const OffsetsConfig& offsets,
                                     Vector3& out) {
    if (!SanityAddress(entityAddress)) {
        return false;
    }

    const uint64_t cacheOffset = offsets.layout.fields.boneCache;
    if (cacheOffset == 0) {
        return false;
    }

    uint64_t cacheAddress = 0;
    if (!SafeAdd(entityAddress, cacheOffset, cacheAddress)) {
        return false;
    }

    // boneCache alani bir isaretcidir; null ise kemik verisi yok.
    uint64_t boneArray = 0;
    if (!m_reader.Read<uint64_t>(cacheAddress, boneArray) || !SanityAddress(boneArray)) {
        return false;
    }

    const BoneFieldOffsets& bones = offsets.layout.bones;
    uint32_t boneId = bones.headBoneId;
    switch (bone) {
        case BoneTarget::Head: boneId = bones.headBoneId; break;
        case BoneTarget::Chest: boneId = bones.chestBoneId; break;
        case BoneTarget::Pelvis: boneId = bones.chestBoneId + 1; break;
    }
    if (boneId >= bones.maxBoneId || bones.boneStride == 0) {
        return false;
    }

    uint64_t boneAddress = 0;
    if (!SafeMulAdd(boneArray, boneId, bones.boneStride, boneAddress)) {
        return false;
    }

    Vector3 position;
    if (!m_reader.ReadVector3(boneAddress, position)) {
        return false;
    }
    if (!std::isfinite(position.x) || !std::isfinite(position.y) ||
        !std::isfinite(position.z)) {
        return false;
    }
    if (position.Length() > offsets.capture.sanityRadius) {
        return false;
    }

    out = position;
    return true;
}

} // namespace ara
