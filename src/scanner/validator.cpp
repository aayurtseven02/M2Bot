#include "scanner/validator.h"

#include "math/angle_math.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ara {
namespace {

constexpr uint64_t kMaxUserAddress = 0x00007FFFFFFF0000ULL;

void AddError(OffsetValidation& result, const std::string& message) {
    if (result.errors.size() < 256) {
        result.errors.push_back(message);
    }
}

void AddWarning(OffsetValidation& result, const std::string& message) {
    if (result.warnings.size() < 256) {
        result.warnings.push_back(message);
    }
}

void ValidateChain(OffsetValidation& result, const OffsetChain& chain,
                   const char* path, bool required) {
    if (chain.module.empty()) {
        AddError(result, std::string(path) + ".module bos olamaz");
    }
    if (chain.rva == 0) {
        AddError(result, std::string(path) + ".rva sifir olamaz");
    }
    if (chain.offsets.size() > kMaxPointerDepth) {
        AddError(result, std::string(path) + ".offsets en fazla " +
                           std::to_string(kMaxPointerDepth) + " adim olabilir");
    }
    if (!required && !chain.HasBase() && chain.offsets.empty()) {
        AddWarning(result, std::string(path) + " tanimsiz (opsiyonel)");
    }
    if (required && !chain.HasBase()) {
        AddError(result, std::string(path) + " zorunlu ve eksik");
    }
}

bool IsPowerOfTwo(uint32_t value) {
    return value != 0 && (value & (value - 1)) == 0;
}

} // namespace

const char* ToString(RejectReason reason) {
    switch (reason) {
        case RejectReason::None: return "gecti";
        case RejectReason::NullAddress: return "null isaretci";
        case RejectReason::AddressOutOfRange: return "adres araligi disi";
        case RejectReason::ReadFailed: return "okuma basarisiz";
        case RejectReason::NotFinite: return "NaN/Inf deger";
        case RejectReason::TeamInvalid: return "takim gecersiz";
        case RejectReason::HealthInvalid: return "saglik gecersiz";
        case RejectReason::DeadEntity: return "olu varlik";
        case RejectReason::SlotInvalid: return "yuva gecersiz";
        case RejectReason::OutOfRange: return "mesafe siniri disi";
        case RejectReason::Duplicate: return "yinelenen isaretci";
        case RejectReason::StaleSnapshot: return "eski anlik goruntu";
        case RejectReason::Count: break;
    }
    return "bilinmeyen";
}

bool EntityValidator::ValidateEntity(const EntitySnapshot& entity,
                                     const LocalPlayerSnapshot& local,
                                     const ValidationLimits& limits,
                                     RejectReason& reason) const {
    reason = RejectReason::None;

    if (entity.address == 0) {
        reason = RejectReason::NullAddress;
        return false;
    }
    if (entity.address >= kMaxUserAddress) {
        reason = RejectReason::AddressOutOfRange;
        return false;
    }
    if (entity.slot >= limits.maxSlot) {
        // Yuva indeksi taranan araligin disinda: bozuk okuma isareti.
        reason = RejectReason::SlotInvalid;
        return false;
    }
    if (!entity.position.IsFinite() || !entity.velocity.IsFinite()) {
        reason = RejectReason::NotFinite;
        return false;
    }

    const float magnitude = entity.position.Length();
    if (!std::isfinite(magnitude) || magnitude > limits.sanityRadius) {
        reason = RejectReason::OutOfRange;
        return false;
    }

    if (entity.team < limits.minTeam || entity.team > limits.maxTeam) {
        reason = RejectReason::TeamInvalid;
        return false;
    }

    if (entity.health < limits.minHealth || entity.health > limits.maxHealth) {
        reason = RejectReason::HealthInvalid;
        return false;
    }

    const bool alive = (entity.lifeState == limits.aliveLifeState) && entity.health > 0;
    if (!alive && !limits.allowDead) {
        reason = RejectReason::DeadEntity;
        return false;
    }

    if (local.valid) {
        float distance = 0.0f;
        if (!TryDistance(local.position, entity.position, distance)) {
            reason = RejectReason::NotFinite;
            return false;
        }
        if (distance > limits.maxDistance) {
            reason = RejectReason::OutOfRange;
            return false;
        }
    }

    return true;
}

bool EntityValidator::ValidateLocalPlayer(const LocalPlayerSnapshot& local,
                                          const ValidationLimits& limits,
                                          RejectReason& reason) const {
    reason = RejectReason::None;

    if (local.address == 0) {
        reason = RejectReason::NullAddress;
        return false;
    }
    if (local.address >= kMaxUserAddress) {
        reason = RejectReason::AddressOutOfRange;
        return false;
    }
    if (!local.position.IsFinite() || !local.eyePosition.IsFinite()) {
        reason = RejectReason::NotFinite;
        return false;
    }
    const float magnitude = local.position.Length();
    if (!std::isfinite(magnitude) || magnitude > limits.sanityRadius) {
        reason = RejectReason::OutOfRange;
        return false;
    }
    if (local.team < limits.minTeam || local.team > limits.maxTeam) {
        reason = RejectReason::TeamInvalid;
        return false;
    }
    if (!ValidateViewAngles(local.viewAngles)) {
        reason = RejectReason::NotFinite;
        return false;
    }
    return true;
}

bool EntityValidator::ValidateViewAngles(const ViewAngles& angles) const {
    return math::IsValidAngles(angles);
}

ValidationLimits EntityValidator::MakeLimits(const OffsetsConfig& offsets,
                                             const AppSettings& settings) {
    ValidationLimits limits;
    limits.sanityRadius = offsets.capture.sanityRadius;
    limits.maxDistance = std::min(offsets.capture.maxRange, settings.aim.maxDistance);
    limits.aliveLifeState = offsets.layout.aliveLifeState;
    limits.allowDead = settings.radar.showDead;
    limits.maxEntities = std::min<uint32_t>(settings.runtime.maxEntities,
                                            static_cast<uint32_t>(kMaxSnapshotEntities));
    limits.maxSlot = std::min<uint32_t>(offsets.layout.maxSlots, kHardMaxEntitySlots);
    return limits;
}

OffsetValidation EntityValidator::ValidateOffsets(const OffsetsConfig& offsets) {
    OffsetValidation result;

    if (offsets.schemaVersion != 2) {
        AddWarning(result, "bilinmeyen offsets semasi (beklenen: 2)");
    }
    if (offsets.profileName.empty()) {
        AddError(result, "profileName bos olamaz");
    }
    if (offsets.processName.empty()) {
        AddError(result, "processName bos olamaz");
    } else if (offsets.processName.size() < 5 ||
               offsets.processName.compare(offsets.processName.size() - 4, 4, ".exe") != 0) {
        AddWarning(result, "processName '.exe' ile bitmiyor: " + offsets.processName);
    }
    if (offsets.mainModule.empty()) {
        AddError(result, "mainModule bos olamaz");
    }
    if (offsets.clientModule.empty()) {
        AddError(result, "clientModule bos olamaz");
    }

    // --- Birincil profil (zorunlu) ---
    ValidateChain(result, offsets.primary.localPlayer, "primary.localPlayer", true);
    ValidateChain(result, offsets.primary.entityList, "primary.entityList", true);
    ValidateChain(result, offsets.primary.viewAngles, "primary.viewAngles", true);
    ValidateChain(result, offsets.primary.viewMatrix, "primary.viewMatrix", false);
    ValidateChain(result, offsets.primary.boneCache, "primary.boneCache", false);

    // --- Yedek profil (opsiyonel ama tutarli olmali) ---
    const bool fallbackAny = offsets.fallback.localPlayer.HasBase() ||
                             offsets.fallback.entityList.HasBase() ||
                             offsets.fallback.viewAngles.HasBase();
    if (fallbackAny) {
        ValidateChain(result, offsets.fallback.localPlayer, "fallback.localPlayer", true);
        ValidateChain(result, offsets.fallback.entityList, "fallback.entityList", true);
        ValidateChain(result, offsets.fallback.viewAngles, "fallback.viewAngles", true);
    } else {
        AddWarning(result, "fallback profili tanimsiz: offset gecisi devre disi");
    }

    // --- Entity yerlesimi ---
    const EntityLayout& layout = offsets.layout;
    if (layout.listStride == 0) {
        AddError(result, "entityLayout.listStride sifir olamaz");
    }
    if (layout.entityStride != 8) {
        AddError(result, "entityLayout.entityStride x64 icin 8 olmalidir (bulunan: " +
                             std::to_string(layout.entityStride) + ")");
    }
    if (layout.maxSlots == 0 || layout.maxSlots > kHardMaxEntitySlots) {
        AddError(result, "entityLayout.maxSlots 1.." + std::to_string(kHardMaxEntitySlots) +
                             " araliginda olmali");
    }
    if (layout.slotsPerChunk != 0 && !IsPowerOfTwo(layout.slotsPerChunk)) {
        AddWarning(result, "entityLayout.slotsPerChunk 2'nin kuvveti olmali");
    }
    if (layout.fields.position == 0) {
        AddError(result, "entityLayout.fields.position sifir olamaz");
    } else if (layout.fields.position % 4 != 0) {
        AddWarning(result, "fields.position 4 bayt hizali degil");
    }
    if (layout.fields.team == 0) {
        AddError(result, "entityLayout.fields.team sifir olamaz");
    }
    if (layout.fields.health == 0) {
        AddError(result, "entityLayout.fields.health sifir olamaz");
    }
    if (layout.fields.lifeState == 0) {
        AddError(result, "entityLayout.fields.lifeState sifir olamaz");
    }
    if (layout.fields.maxHealth == 0) {
        AddWarning(result, "fields.maxHealth tanimsiz (saglik ust siniri varsayilan)");
    }
    if (layout.viewPitchOffset == layout.viewYawOffset) {
        AddError(result, "viewPitchOffset ve viewYawOffset ayni olamaz");
    }
    if (layout.fields.boneCache == 0) {
        AddWarning(result, "fields.boneCache tanimsiz: kemik hedefleme kullanilamaz");
    }

    const BoneFieldOffsets& bones = layout.bones;
    if (bones.boneStride < 16 || bones.boneStride > 1024 || bones.boneStride % 4 != 0) {
        AddError(result, "bones.boneStride 16..1024 ve 4'un kati olmali");
    }
    if (bones.headBoneId >= bones.maxBoneId) {
        AddError(result, "bones.headBoneId, maxBoneId'den kucuk olmali");
    }
    if (bones.chestBoneId >= bones.maxBoneId) {
        AddError(result, "bones.chestBoneId, maxBoneId'den kucuk olmali");
    }
    if (bones.maxBoneId == 0 || bones.maxBoneId > 1024) {
        AddError(result, "bones.maxBoneId 1..1024 araliginda olmali");
    }

    // --- Yakalama sinirlari ---
    if (offsets.capture.maxReadBytes < 64 ||
        offsets.capture.maxReadBytes > kMaxSingleReadBytes) {
        AddError(result, "capture.maxReadBytes 64.." +
                             std::to_string(kMaxSingleReadBytes) + " araliginda olmali");
    }
    if (!std::isfinite(offsets.capture.sanityRadius) || offsets.capture.sanityRadius <= 0.0f ||
        offsets.capture.sanityRadius > 2.0e6f) {
        AddError(result, "capture.sanityRadius 0..2000000 araliginda olmali");
    }
    if (!std::isfinite(offsets.capture.maxRange) || offsets.capture.maxRange <= 0.0f ||
        offsets.capture.maxRange > 10000.0f) {
        AddError(result, "capture.maxRange 0..10000 araliginda olmali");
    }

    // Tipik hata: birincil ve yedek profil ayni RVA'yi gosteriyor. Bu durumda
    // fallback gecisi ise yaramaz.
    if (fallbackAny && offsets.primary.entityList.rva == offsets.fallback.entityList.rva &&
        offsets.primary.localPlayer.rva == offsets.fallback.localPlayer.rva) {
        AddWarning(result, "fallback profili primary ile ayni RVA'lari kullaniyor");
    }

    result.ok = result.errors.empty();
    return result;
}

} // namespace ara
