#pragma once
#include "Offsets.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

namespace M2BotLogic {

enum class InputMethod {
    BackgroundPostMessage = 0,
    ForegroundSendInput = 1
};

enum class EntityCategory {
    Monster = 0,
    Metin = 1,
    Boss = 2
};

enum class TargetPriority {
    Nearest = 0,
    MetinFirst = 1,
    BossFirst = 2,
    MetinAndBossFirst = 3
};

enum class DeathRecoveryPhase {
    Alive = 0,
    DeadWaiting = 1,
    RecoveringHP = 2
};

struct SkillSlotSettings {
    bool enabled = false;
    int keyIndex = 1;
    uint32_t cooldownMs = 5000;
};

struct EntityInfo {
    uint64_t address = 0;
    uint32_t vid = 0;
    uint32_t hp = 0;
    uint32_t maxHp = 0;
    uint32_t type = 0;
    EntityCategory category = EntityCategory::Monster;
    float posX = 0.0f;
    float posY = 0.0f;
    float distance = 0.0f;
    bool pulledThisTick = false;
};

struct BotSettings {
    // Temel otomasyon & oto kasma
    bool autoFarm = false;
    bool autoPot = false;
    bool autoManaPot = false;
    bool autoAttack = false;
    bool autoPickup = false;
    bool autoSkill = false;
    bool mobPull = false;
    bool attackWithoutTarget = false;
    bool lockTargetVID = true;

    // Hedef secimi (Canavar / Metin / Boss) & Alan ici toplu vurus
    bool targetMonsters = true;
    bool targetMetins = true;
    bool targetBosses = true;
    bool excludeMetinFromPull = true;
    bool aoeMultiTarget = false;
    bool moveToPriorityTarget = false;
    TargetPriority targetPriority = TargetPriority::MetinAndBossFirst;

    // Pot bitince guvenli durdurma
    bool stopAttackWhenOutOfPots = true;
    int maxPotRetriesWithoutHeal = 5;

    // Olunce yeniden kalkma & HP dolunca devam etme
    bool autoRespawn = false;
    int respawnKeyIndex = 0;
    uint32_t respawnDelayMs = 2000;
    uint32_t respawnRetryMs = 2500;
    float resumeAttackHpThreshold = 85.0f;

    // Vurus hizi arttirma & Wallhack (Ofset tabanli)
    bool attackSpeedBoost = false;
    float attackSpeedValue = 2.0f;
    float attackSpeedBaseline = 1.0f;
    bool wallhack = false;

    // Harita uzerinde tiklanan yere teleport
    bool clickMapToTeleport = true;
    float mapRadarRange = 4000.0f;

    // Oto mesaj makrosu
    bool autoChat = false;
    uint32_t chatIntervalMs = 15000;
    std::string chatMessage = "!M2Bot aktif - Iyi oyunlar!";

    // Esikler, mesafeler ve zamanlayicilar
    float potThreshold = 50.0f;
    float manaThreshold = 40.0f;
    float pullDistance = 2500.0f;
    float pullOffsetX = 45.0f;
    float pullOffsetY = 0.0f;
    float aoeAttackRadius = 320.0f;
    float meleeApproachRange = 180.0f;
    float teleportStepSize = 350.0f;
    int maxPullPerTick = 64;

    uint32_t potCooldownMs = 500;
    uint32_t manaPotCooldownMs = 700;
    uint32_t attackCooldownMs = 150;
    uint32_t pickupCooldownMs = 250;
    uint32_t pullIntervalMs = 100;
    uint32_t scanIntervalMs = 40;

    int potKeyIndex = 0;
    int manaPotKeyIndex = 1;
    int attackKeyIndex = 0;
    int pickupKeyIndex = 0;

    std::array<SkillSlotSettings, 4> skillSlots = {{
        { true, 2, 12000 },
        { false, 3, 25000 },
        { false, 4, 45000 },
        { false, 5, 60000 }
    }};

    InputMethod inputMethod = InputMethod::BackgroundPostMessage;
};

struct BotTelemetry {
    uint32_t currentHP = 0;
    uint32_t maxHP = 0;
    float hpPercent = 0.0f;
    uint32_t currentMP = 0;
    uint32_t maxMP = 0;
    float mpPercent = 0.0f;
    bool manaValid = false;

    float posX = 0.0f;
    float posY = 0.0f;
    bool hpValid = false;
    bool coordsValid = false;
    bool playerValid = false;
    bool isDead = false;
    bool combatPaused = false;
    bool outOfPots = false;
    DeathRecoveryPhase recoveryPhase = DeathRecoveryPhase::Alive;
    std::string diagnosticMessage;

    uint32_t nearestVID = 0;
    EntityCategory nearestCategory = EntityCategory::Monster;
    float nearestDistance = 0.0f;
    int visibleEntityCount = 0;
    int inRangeCount = 0;
    int aoeCount = 0;
    int pulledCount = 0;

    std::vector<EntityInfo> nearbyEntities;

    void Clear() {
        currentHP = 0;
        maxHP = 0;
        hpPercent = 0.0f;
        currentMP = 0;
        maxMP = 0;
        mpPercent = 0.0f;
        manaValid = false;
        posX = 0.0f;
        posY = 0.0f;
        hpValid = false;
        coordsValid = false;
        playerValid = false;
        isDead = false;
        combatPaused = false;
        outOfPots = false;
        recoveryPhase = DeathRecoveryPhase::Alive;
        diagnosticMessage.clear();
        nearestVID = 0;
        nearestCategory = EntityCategory::Monster;
        nearestDistance = 0.0f;
        visibleEntityCount = 0;
        inRangeCount = 0;
        aoeCount = 0;
        pulledCount = 0;
        nearbyEntities.clear();
    }
};

struct CooldownTimer {
    uint64_t lastTriggerMs = 0;
    bool hasTriggered = false;

    bool Ready(uint64_t nowMs, uint32_t cooldownMs) const noexcept {
        if (!hasTriggered) {
            return true;
        }
        if (nowMs < lastTriggerMs) {
            return true;
        }
        return (nowMs - lastTriggerMs) >= static_cast<uint64_t>(cooldownMs);
    }

    bool TryConsume(uint64_t nowMs, uint32_t cooldownMs) noexcept {
        if (!Ready(nowMs, cooldownMs)) {
            return false;
        }
        lastTriggerMs = nowMs;
        hasTriggered = true;
        return true;
    }

    void Reset() noexcept {
        lastTriggerMs = 0;
        hasTriggered = false;
    }
};

struct PotionDepletionTracker {
    bool tracking = false;
    uint32_t lastHpAtPot = 0;
    int consecutiveNoHeal = 0;
    bool depleted = false;

    void Reset() noexcept {
        tracking = false;
        lastHpAtPot = 0;
        consecutiveNoHeal = 0;
        depleted = false;
    }
};

struct DeathRecoveryTracker {
    DeathRecoveryPhase phase = DeathRecoveryPhase::Alive;
    uint64_t deathDetectedAtMs = 0;
    uint64_t lastRespawnAttemptMs = 0;

    void Reset() noexcept {
        phase = DeathRecoveryPhase::Alive;
        deathDetectedAtMs = 0;
        lastRespawnAttemptMs = 0;
    }
};

struct DeathRecoveryStepResult {
    bool shouldPressRespawn = false;
    bool combatPaused = false;
    bool justDied = false;
    bool justStartedRecovering = false;
    bool justRecovered = false;
};

inline float ComputeHpPercent(uint32_t hp, uint32_t maxHp) noexcept {
    if (maxHp == 0) {
        return 0.0f;
    }
    const double pct = (static_cast<double>(hp) / static_cast<double>(maxHp)) * 100.0;
    return static_cast<float>(std::clamp(pct, 0.0, 100.0));
}

inline bool IsValidCoordinate(float x, float y) noexcept {
    constexpr float kMaxReasonableCoord = 10000000.0f;
    return std::isfinite(x) && std::isfinite(y) &&
           std::abs(x) <= kMaxReasonableCoord && std::abs(y) <= kMaxReasonableCoord;
}

inline float Distance2D(float x1, float y1, float x2, float y2) noexcept {
    const double dx = static_cast<double>(x2) - static_cast<double>(x1);
    const double dy = static_cast<double>(y2) - static_cast<double>(y1);
    return static_cast<float>(std::sqrt(dx * dx + dy * dy));
}

inline void ComputeMagnetTarget(float playerX, float playerY, float offsetX, float offsetY,
                                float& outX, float& outY) noexcept {
    outX = playerX + offsetX;
    outY = playerY + offsetY;
}

inline EntityCategory ClassifyEntityCategory(const Metin2::OffsetConfig& cfg,
                                              uint32_t type,
                                              uint32_t maxHp) noexcept {
    if (cfg.offType != 0 && type == cfg.metinTypeId) {
        return EntityCategory::Metin;
    }
    if ((cfg.offType != 0 && type == cfg.bossTypeId) ||
        (cfg.bossMinMaxHp > 0 && maxHp >= cfg.bossMinMaxHp)) {
        return EntityCategory::Boss;
    }
    return EntityCategory::Monster;
}

inline bool IsEntityCategoryEnabled(const BotSettings& settings, EntityCategory cat) noexcept {
    switch (cat) {
    case EntityCategory::Monster: return settings.targetMonsters;
    case EntityCategory::Metin:   return settings.targetMetins;
    case EntityCategory::Boss:    return settings.targetBosses;
    default: return true;
    }
}

inline bool ShouldPullEntity(const BotSettings& settings, const EntityInfo& ent) noexcept {
    if (ent.distance > settings.pullDistance) {
        return false;
    }
    if (!IsEntityCategoryEnabled(settings, ent.category)) {
        return false;
    }
    if (settings.excludeMetinFromPull && ent.category == EntityCategory::Metin) {
        return false;
    }
    return true;
}

inline int GetCategoryPriorityRank(TargetPriority priority, EntityCategory cat) noexcept {
    switch (priority) {
    case TargetPriority::MetinFirst:
        if (cat == EntityCategory::Metin) return 0;
        if (cat == EntityCategory::Boss)  return 1;
        return 2;
    case TargetPriority::BossFirst:
        if (cat == EntityCategory::Boss)  return 0;
        if (cat == EntityCategory::Metin) return 1;
        return 2;
    case TargetPriority::MetinAndBossFirst:
        if (cat == EntityCategory::Boss || cat == EntityCategory::Metin) return 0;
        return 1;
    case TargetPriority::Nearest:
    default:
        return 0;
    }
}

inline int SelectPrimaryTargetIndex(const std::vector<EntityInfo>& entities,
                                    const BotSettings& settings) noexcept {
    int bestIdx = -1;
    int bestRank = 99;
    float bestDist = (std::numeric_limits<float>::max)();

    for (size_t i = 0; i < entities.size(); ++i) {
        const auto& ent = entities[i];
        if (!IsEntityCategoryEnabled(settings, ent.category)) {
            continue;
        }
        const int rank = GetCategoryPriorityRank(settings.targetPriority, ent.category);
        if (rank < bestRank || (rank == bestRank && ent.distance < bestDist)) {
            bestIdx = static_cast<int>(i);
            bestRank = rank;
            bestDist = ent.distance;
        }
    }
    return bestIdx;
}

inline int SelectNextAoeTargetIndex(const std::vector<EntityInfo>& entities,
                                    const BotSettings& settings,
                                    size_t& ioCursor) noexcept {
    std::vector<int> aoeIndices;
    aoeIndices.reserve(entities.size());
    for (size_t i = 0; i < entities.size(); ++i) {
        const auto& ent = entities[i];
        if (!IsEntityCategoryEnabled(settings, ent.category)) {
            continue;
        }
        if (ent.distance <= std::max(50.0f, settings.aoeAttackRadius)) {
            aoeIndices.push_back(static_cast<int>(i));
        }
    }
    if (aoeIndices.empty()) {
        return SelectPrimaryTargetIndex(entities, settings);
    }
    const size_t pick = ioCursor % aoeIndices.size();
    ioCursor = (ioCursor + 1) % aoeIndices.size();
    return aoeIndices[pick];
}

inline void RadarPixelToWorld(float mouseX, float mouseY,
                              float centerX, float centerY,
                              float radarRadius,
                              float playerX, float playerY,
                              float radarRange,
                              float& outWorldX, float& outWorldY) noexcept {
    const float safeRadius = std::max(1.0f, radarRadius);
    const float safeRange = std::max(100.0f, radarRange);
    const float relX = std::clamp((mouseX - centerX) / safeRadius, -1.0f, 1.0f);
    const float relY = std::clamp(-(mouseY - centerY) / safeRadius, -1.0f, 1.0f);
    outWorldX = playerX + relX * safeRange;
    outWorldY = playerY + relY * safeRange;
}

inline void RadarProject3D(float relX, float relY,
                           float centerX, float centerY,
                           float radarRadius,
                           float yawRad, float pitchRad,
                           float& outScreenX, float& outScreenY,
                           float& outDepthScale) noexcept {
    const float cosY = std::cos(yawRad);
    const float sinY = std::sin(yawRad);
    const float x1 = relX * cosY - relY * sinY;
    const float y1 = relX * sinY + relY * cosY;

    const float pClamped = std::clamp(pitchRad, 0.25f, 1.25f);
    const float pSin = std::sin(pClamped);
    const float pCos = std::cos(pClamped);
    const float k = 0.36f * pSin;
    const float denom = std::max(0.35f, 1.0f + y1 * k);
    const float scale = 0.96f * std::max(1.0f, radarRadius);

    outScreenX = centerX + (x1 / denom) * scale;
    outScreenY = centerY - ((y1 * pCos) / denom) * scale;
    outDepthScale = 1.0f / denom;
}

inline void RadarUnproject3DToWorld(float mouseX, float mouseY,
                                    float centerX, float centerY,
                                    float radarRadius,
                                    float yawRad, float pitchRad,
                                    float playerX, float playerY,
                                    float radarRange,
                                    float& outWorldX, float& outWorldY) noexcept {
    const float scale = 0.96f * std::max(1.0f, radarRadius);
    const float safeRange = std::max(100.0f, radarRange);
    const float nx = (mouseX - centerX) / scale;
    const float ny = -(mouseY - centerY) / scale;

    const float pClamped = std::clamp(pitchRad, 0.25f, 1.25f);
    const float pSin = std::sin(pClamped);
    const float pCos = std::cos(pClamped);
    const float k = 0.36f * pSin;

    const float y1 = ny / std::max(0.15f, pCos - ny * k);
    const float denom = std::max(0.35f, 1.0f + y1 * k);
    const float x1 = nx * denom;

    const float cosY = std::cos(yawRad);
    const float sinY = std::sin(yawRad);
    const float relX = std::clamp(x1 * cosY + y1 * sinY, -1.0f, 1.0f);
    const float relY = std::clamp(-x1 * sinY + y1 * cosY, -1.0f, 1.0f);

    outWorldX = playerX + relX * safeRange;
    outWorldY = playerY + relY * safeRange;
}

inline bool ComputeApproachStep(float playerX, float playerY,
                                float targetX, float targetY,
                                float stopDistance, float maxStep,
                                float& outNextX, float& outNextY) noexcept {
    const float dist = Distance2D(playerX, playerY, targetX, targetY);
    if (!std::isfinite(dist) || dist <= std::max(10.0f, stopDistance)) {
        return false;
    }
    const float step = std::min(std::max(10.0f, maxStep), dist - stopDistance);
    const float ratio = step / dist;
    outNextX = playerX + (targetX - playerX) * ratio;
    outNextY = playerY + (targetY - playerY) * ratio;
    return IsValidCoordinate(outNextX, outNextY);
}

inline bool ShouldTriggerAutoPot(const BotSettings& settings, const BotTelemetry& telemetry) noexcept {
    if (!telemetry.hpValid) {
        return false;
    }
    if (telemetry.maxHP == 0 || telemetry.currentHP == 0 || telemetry.isDead) {
        return false;
    }
    if (telemetry.recoveryPhase == DeathRecoveryPhase::RecoveringHP && settings.autoRespawn) {
        return telemetry.hpPercent < settings.resumeAttackHpThreshold;
    }
    if (!settings.autoPot) {
        return false;
    }
    return telemetry.hpPercent < settings.potThreshold;
}

inline bool ShouldTriggerAutoManaPot(const BotSettings& settings, const BotTelemetry& telemetry) noexcept {
    if (!settings.autoManaPot || !telemetry.manaValid) {
        return false;
    }
    if (telemetry.maxMP == 0 || telemetry.isDead || (telemetry.hpValid && telemetry.currentHP == 0)) {
        return false;
    }
    return telemetry.mpPercent < settings.manaThreshold;
}

inline bool ShouldTriggerAutoAttack(const BotSettings& settings, const BotTelemetry& telemetry) noexcept {
    if (!(settings.autoAttack || settings.autoFarm)) {
        return false;
    }
    if (telemetry.isDead || telemetry.combatPaused || telemetry.outOfPots) {
        return false;
    }
    return telemetry.nearestVID != 0 || settings.attackWithoutTarget;
}

inline void OnPotionAttempted(uint32_t currentHP,
                              int maxRetriesWithoutHeal,
                              PotionDepletionTracker& tracker) noexcept {
    if (!tracker.tracking) {
        tracker.tracking = true;
        tracker.lastHpAtPot = currentHP;
        tracker.consecutiveNoHeal = 0;
        return;
    }
    if (currentHP > tracker.lastHpAtPot) {
        tracker.consecutiveNoHeal = 0;
        tracker.depleted = false;
    } else {
        ++tracker.consecutiveNoHeal;
        if (tracker.consecutiveNoHeal >= std::max(1, maxRetriesWithoutHeal)) {
            tracker.depleted = true;
        }
    }
    tracker.lastHpAtPot = currentHP;
}

inline void SyncPotionTrackerWithTelemetry(const BotSettings& settings,
                                           const BotTelemetry& telemetry,
                                           PotionDepletionTracker& tracker) noexcept {
    if (!telemetry.hpValid || telemetry.currentHP == 0 || telemetry.isDead) {
        tracker.tracking = false;
        tracker.consecutiveNoHeal = 0;
        return;
    }
    const float neededThreshold = (telemetry.recoveryPhase == DeathRecoveryPhase::RecoveringHP)
        ? settings.resumeAttackHpThreshold
        : settings.potThreshold;
    if (telemetry.hpPercent >= neededThreshold) {
        tracker.tracking = false;
        tracker.consecutiveNoHeal = 0;
        if (tracker.depleted && telemetry.hpPercent >= std::min(99.0f, neededThreshold + 5.0f)) {
            tracker.depleted = false;
        }
    }
}

inline DeathRecoveryStepResult StepDeathRecovery(uint64_t nowMs,
                                                 bool playerValid,
                                                 uint32_t currentHP,
                                                 float hpPercent,
                                                 bool isDeadFlag,
                                                 const BotSettings& settings,
                                                 DeathRecoveryTracker& tracker) noexcept {
    DeathRecoveryStepResult res{};
    if (!settings.autoRespawn || !playerValid) {
        tracker.Reset();
        return res;
    }

    const bool currentlyDead = (currentHP == 0) || isDeadFlag;

    switch (tracker.phase) {
    case DeathRecoveryPhase::Alive:
        if (currentlyDead) {
            tracker.phase = DeathRecoveryPhase::DeadWaiting;
            tracker.deathDetectedAtMs = nowMs;
            tracker.lastRespawnAttemptMs = 0;
            res.justDied = true;
            res.combatPaused = true;
        }
        break;

    case DeathRecoveryPhase::DeadWaiting:
        if (!currentlyDead) {
            tracker.phase = DeathRecoveryPhase::RecoveringHP;
            res.justStartedRecovering = true;
            if (hpPercent >= settings.resumeAttackHpThreshold) {
                tracker.phase = DeathRecoveryPhase::Alive;
                res.justRecovered = true;
                res.combatPaused = false;
            } else {
                res.combatPaused = true;
            }
            break;
        }
        res.combatPaused = true;
        if (nowMs >= tracker.deathDetectedAtMs &&
            (nowMs - tracker.deathDetectedAtMs) >= static_cast<uint64_t>(settings.respawnDelayMs)) {
            if (tracker.lastRespawnAttemptMs == 0 ||
                (nowMs >= tracker.lastRespawnAttemptMs &&
                 (nowMs - tracker.lastRespawnAttemptMs) >= static_cast<uint64_t>(settings.respawnRetryMs))) {
                tracker.lastRespawnAttemptMs = nowMs;
                res.shouldPressRespawn = true;
            }
        }
        break;

    case DeathRecoveryPhase::RecoveringHP:
        if (currentlyDead) {
            tracker.phase = DeathRecoveryPhase::DeadWaiting;
            tracker.deathDetectedAtMs = nowMs;
            tracker.lastRespawnAttemptMs = 0;
            res.justDied = true;
            res.combatPaused = true;
            break;
        }
        if (hpPercent >= settings.resumeAttackHpThreshold) {
            tracker.phase = DeathRecoveryPhase::Alive;
            res.justRecovered = true;
            res.combatPaused = false;
        } else {
            res.combatPaused = true;
        }
        break;
    }

    return res;
}

inline bool ShouldIncludeEntity(const Metin2::OffsetConfig& cfg,
                                uint64_t entityPtr,
                                uint64_t playerBase,
                                uint32_t hp,
                                uint32_t maxHp,
                                uint32_t vid,
                                float x,
                                float y,
                                uint32_t type,
                                uint8_t isDead) noexcept {
    if (entityPtr == 0 || entityPtr == playerBase) {
        return false;
    }
    if (vid == 0) {
        return false;
    }
    if (cfg.coordBase == 0 && hp == 0) {
        return false;
    }
    if (cfg.offIsDead != 0 && isDead != 0) {
        return false;
    }
    if (cfg.coordBase == 0 && cfg.offMaxHP != 0 && maxHp > 0 &&
        static_cast<uint64_t>(hp) > static_cast<uint64_t>(maxHp) * 2ULL) {
        return false;
    }
    if (!IsValidCoordinate(x, y)) {
        return false;
    }
    if (cfg.filterByType && cfg.offType != 0) {
        if (type != cfg.monsterTypeId && type != cfg.metinTypeId && type != cfg.bossTypeId) {
            return false;
        }
    }
    return true;
}

inline size_t HpEncodingByteSize(int hpEncoding) noexcept;
inline bool DecodeHpFromBytes(const uint8_t* data, size_t size, int hpEncoding, uint32_t& outHp) noexcept;

struct EntitySliceLayout {
    uint64_t minOffset = 0;
    size_t spanSize = 0;
    bool canBatch = false;

    static constexpr size_t kMaxBatchSpan = 4096;

    static EntitySliceLayout FromOffsets(const Metin2::OffsetConfig& cfg) noexcept {
        EntitySliceLayout layout;
        if (!cfg.HasEntityOffsets()) {
            return layout;
        }

        uint64_t minOff = (std::numeric_limits<uint64_t>::max)();
        uint64_t maxEnd = 0;

        auto includeField = [&](uint64_t offset, size_t size) {
            if (offset == 0) {
                return;
            }
            if (offset < minOff) {
                minOff = offset;
            }
            const uint64_t end = offset + size;
            if (end > maxEnd) {
                maxEnd = end;
            }
        };

        if (cfg.coordBase == 0) {
            const size_t hpBytes = HpEncodingByteSize(cfg.hpValueType);
            includeField(cfg.offHP, hpBytes);
            includeField(cfg.offMaxHP, hpBytes);
        }
        includeField(cfg.offVID, sizeof(uint32_t));
        includeField(cfg.offPosX, sizeof(float));
        includeField(cfg.offPosY, sizeof(float));
        includeField(cfg.offType, sizeof(uint32_t));
        includeField(cfg.offIsDead, sizeof(uint8_t));

        if (minOff >= maxEnd) {
            return layout;
        }

        const uint64_t span = maxEnd - minOff;
        if (span <= kMaxBatchSpan) {
            layout.minOffset = minOff;
            layout.spanSize = static_cast<size_t>(span);
            layout.canBatch = true;
        }
        return layout;
    }

    template <typename T>
    bool Extract(const std::vector<uint8_t>& buffer, uint64_t fieldOffset, T& outValue) const noexcept {
        if (!canBatch || fieldOffset == 0 || fieldOffset < minOffset) {
            return false;
        }
        const uint64_t rel = fieldOffset - minOffset;
        if (rel + sizeof(T) > buffer.size()) {
            return false;
        }
        std::memcpy(&outValue, buffer.data() + static_cast<size_t>(rel), sizeof(T));
        return true;
    }

    bool ExtractHp(const std::vector<uint8_t>& buffer,
                   uint64_t fieldOffset,
                   int hpValueType,
                   uint32_t& outValue) const noexcept {
        if (!canBatch || fieldOffset == 0 || fieldOffset < minOffset) {
            return false;
        }
        const size_t byteLen = HpEncodingByteSize(hpValueType);
        const uint64_t rel = fieldOffset - minOffset;
        if (rel + byteLen > buffer.size()) {
            return false;
        }
        return DecodeHpFromBytes(buffer.data() + static_cast<size_t>(rel), byteLen, hpValueType, outValue);
    }
};

enum class ScanValueType {
    UInt32 = 0,
    Float32 = 1,
    AutoIntAndFloat = 2,
    UInt16 = 3,
    Float64 = 4,
    AutoAll = 5,
    AsciiText = 6
};

inline int ScanValueTypeToHpEncoding(ScanValueType t) noexcept {
    switch (t) {
    case ScanValueType::Float32:   return 1;
    case ScanValueType::UInt16:    return 2;
    case ScanValueType::Float64:   return 3;
    case ScanValueType::AsciiText: return 4;
    case ScanValueType::UInt32:
    default:                       return 0;
    }
}

inline size_t HpEncodingByteSize(int hpEncoding) noexcept {
    switch (hpEncoding) {
    case 2: return 2u;   // UInt16
    case 3: return 8u;   // Float64
    case 4: return 16u;  // ASCII metin ("3258")
    case 0:              // UInt32
    case 1:              // Float32
    default: return 4u;
    }
}

inline bool DecodeHpFromBytes(const uint8_t* data, size_t size, int hpEncoding, uint32_t& outHp) noexcept {
    outHp = 0;
    if (!data) {
        return false;
    }
    if (hpEncoding == 1) {
        if (size < 4) return false;
        float f = 0.0f;
        std::memcpy(&f, data, sizeof(f));
        if (!std::isfinite(f) || f < 0.0f || f > 200000000.0f) return false;
        outHp = static_cast<uint32_t>(std::lround(f));
        return true;
    }
    if (hpEncoding == 2) {
        if (size < 2) return false;
        uint16_t u16 = 0;
        std::memcpy(&u16, data, sizeof(u16));
        outHp = static_cast<uint32_t>(u16);
        return true;
    }
    if (hpEncoding == 3) {
        if (size < 8) return false;
        double d = 0.0;
        std::memcpy(&d, data, sizeof(d));
        if (!std::isfinite(d) || d < 0.0 || d > 200000000.0) return false;
        outHp = static_cast<uint32_t>(std::llround(d));
        return true;
    }
    if (hpEncoding == 4) {
        if (size == 0) return false;
        size_t pos = 0;
        while (pos < size && pos < 2u && data[pos] == ' ') {
            ++pos;
        }
        if (pos >= size || data[pos] < '0' || data[pos] > '9') {
            return false;
        }
        uint64_t val = 0;
        while (pos < size && data[pos] >= '0' && data[pos] <= '9') {
            val = val * 10ULL + static_cast<uint64_t>(data[pos] - '0');
            if (val > 200000000ULL) {
                return false;
            }
            ++pos;
        }
        if (pos < size) {
            const uint8_t term = data[pos];
            const bool validTerm =
                (term == 0u || term == ' ' || term == '/' || term == '\r' ||
                 term == '\n' || term == '\t' || term == '%' || term == '.');
            if (!validTerm) {
                return false;
            }
        }
        outHp = static_cast<uint32_t>(val);
        return true;
    }
    if (size < 4) return false;
    std::memcpy(&outHp, data, sizeof(outHp));
    return true;
}

enum class ScanCompareMode {
    Exact = 0,
    Changed = 1,
    Unchanged = 2,
    Increased = 3,
    Decreased = 4,
    BelowTarget = 5
};

struct ScanCandidate {
    uint64_t address = 0;
    uint32_t rawUInt32 = 0;
    float rawFloat = 0.0f;
    double rawDouble = 0.0;
    bool isModuleStatic = false;
    uint64_t moduleRva = 0;
    ScanValueType detectedType = ScanValueType::UInt32;
};

struct StructInspectRow {
    uint64_t offset = 0;
    uint32_t u32Value = 0;
    float f32Value = 0.0f;
    uint32_t prevU32Value = 0;
    float prevF32Value = 0.0f;
    bool hasSnapshot = false;
    bool changedFromSnapshot = false;
    bool looksLikeCoordChange = false;
};

struct PointerMatch {
    uint64_t pointerAddress = 0;
    uint64_t pointedBase = 0;
    size_t targetIndex = 0;
    uint64_t offset = 0;
};

struct PointerFrontierNode {
    uint64_t ptrAddress = 0;
    uint64_t pointedBase = 0;
    uint64_t offsetToChild = 0;
    int32_t childIndex = -1;
    int32_t rootTargetIdx = 0;
    uint16_t refCount = 1;
    uint16_t objectScore = 0;
    bool hasVtable = false;
};

struct PointerChainCandidate {
    uint64_t moduleRva = 0;
    std::vector<uint64_t> chainOffsets;
    uint64_t structOffset = 0;
    uint64_t resolvedBase = 0;
    uint32_t liveUInt32 = 0;
    float liveFloat = 0.0f;
    bool verified = false;
    bool hasCoordPair = false;
    bool hasSiblingMaxHp = false;
    bool baseStable = true;
    bool valueStable = true;
    uint16_t stabilityHits = 0;
    uint16_t valueChanges = 0;
    std::string moduleName; // Bos = ana .exe modulu, dolu = ikincil oyun DLL'i (or. GameLib.dll)
    uint64_t targetAddress = 0;
    int valueType = 0;
    uint16_t refCount = 1;
    bool hasVtable = false;
};

struct CandidateAnalyticalProfile {
    uint64_t address = 0;
    bool probed = false;
    bool readable = true;
    bool selfVolatile = false;
    bool hasSiblingMaxHp = false;
    bool matchedUserMaxHp = false;
    bool matchedUserSp = false;
    bool hasCoordPair = false;
    bool hasVtableBase = false;
    bool hasStaticOrHeapPtr = false;
    uint64_t siblingMaxHpAddr = 0;
    uint64_t siblingSpAddr = 0;
    uint64_t siblingMaxSpAddr = 0;
    uint32_t liveVal = 0;
    int analyticScore = 0;
};

struct PlayerStructSuggestion {
    bool foundXY = false;
    uint64_t offPosX = 0;
    uint64_t offPosY = 0;
    float sampleX = 0.0f;
    float sampleY = 0.0f;

    bool foundMaxHp = false;
    uint64_t offMaxHP = 0;
    uint32_t sampleMaxHp = 0;

    bool foundSP = false;
    uint64_t offMP = 0;
    uint64_t offMaxMP = 0;
    uint32_t sampleMP = 0;
    uint32_t sampleMaxMP = 0;
};

struct EntityListCandidate {
    uint64_t moduleRva = 0;
    std::vector<uint64_t> chainOffsets;
    uint64_t listAddress = 0;
    bool containsPlayer = false;
    int validEntityCount = 0;
    float nearestEntityDist = 0.0f;
};

inline bool IsInsideModule(uint64_t address, uint64_t moduleBase, uint32_t moduleSize) noexcept {
    if (moduleBase == 0 || moduleSize == 0) {
        return false;
    }
    return address >= moduleBase && address < (moduleBase + static_cast<uint64_t>(moduleSize));
}

inline bool MatchesExactScanValue(ScanValueType type,
                                  uint32_t u32Val,
                                  float f32Val,
                                  uint32_t targetU32,
                                  float targetF32,
                                  float floatTolerance,
                                  ScanValueType* outMatchedType = nullptr,
                                  double f64Val = 0.0,
                                  uint16_t u16Val = 0,
                                  bool allowUInt16Auto = false,
                                  bool targetHasInt = true) noexcept {
    if (type == ScanValueType::UInt32 || type == ScanValueType::AsciiText) {
        if (targetHasInt && u32Val == targetU32) {
            if (outMatchedType) *outMatchedType = type;
            return true;
        }
        return false;
    }
    if (type == ScanValueType::UInt16) {
        if (targetHasInt && targetU32 <= 65535u && u16Val == static_cast<uint16_t>(targetU32)) {
            if (outMatchedType) *outMatchedType = ScanValueType::UInt16;
            return true;
        }
        return false;
    }
    if (type == ScanValueType::Float32) {
        if (std::isfinite(f32Val) && std::isfinite(targetF32) &&
            std::abs(f32Val - targetF32) <= std::max(0.0f, floatTolerance)) {
            if (outMatchedType) *outMatchedType = ScanValueType::Float32;
            return true;
        }
        return false;
    }
    if (type == ScanValueType::Float64) {
        const double targetF64 = static_cast<double>(targetF32);
        if (std::isfinite(f64Val) && std::isfinite(targetF64) &&
            std::abs(f64Val - targetF64) <= static_cast<double>(std::max(0.0f, floatTolerance))) {
            if (outMatchedType) *outMatchedType = ScanValueType::Float64;
            return true;
        }
        return false;
    }
    // AutoIntAndFloat / AutoAll
    if (targetHasInt && u32Val == targetU32) {
        if (outMatchedType) *outMatchedType = ScanValueType::UInt32;
        return true;
    }
    if (std::isfinite(f32Val) && std::isfinite(targetF32) &&
        std::abs(f32Val - targetF32) <= std::max(0.0f, floatTolerance)) {
        if (outMatchedType) *outMatchedType = ScanValueType::Float32;
        return true;
    }
    if (type == ScanValueType::AutoAll) {
        const double targetF64 = static_cast<double>(targetF32);
        if (std::isfinite(f64Val) && std::isfinite(targetF64) &&
            std::abs(f64Val - targetF64) <= static_cast<double>(std::max(0.0f, floatTolerance))) {
            if (outMatchedType) *outMatchedType = ScanValueType::Float64;
            return true;
        }
        if (allowUInt16Auto && targetHasInt && targetU32 >= 20u && targetU32 <= 65535u &&
            u16Val == static_cast<uint16_t>(targetU32)) {
            if (outMatchedType) *outMatchedType = ScanValueType::UInt16;
            return true;
        }
    }
    return false;
}

inline bool EvaluateScanCandidate(const ScanCandidate& prev,
                                  ScanValueType type,
                                  ScanCompareMode mode,
                                  uint32_t newU32,
                                  float newF32,
                                  uint32_t targetU32,
                                  float targetF32,
                                  float floatTolerance,
                                  double newF64 = 0.0,
                                  bool targetHasInt = true) noexcept {
    const ScanValueType effectiveType =
        (type == ScanValueType::AutoIntAndFloat || type == ScanValueType::AutoAll)
            ? prev.detectedType
            : type;

    if (mode == ScanCompareMode::Exact) {
        return MatchesExactScanValue(
            effectiveType, newU32, newF32, targetU32, targetF32, floatTolerance,
            nullptr, newF64, static_cast<uint16_t>(newU32 & 0xFFFFu), true, targetHasInt);
    }

    if (effectiveType == ScanValueType::UInt32 || effectiveType == ScanValueType::AsciiText) {
        switch (mode) {
        case ScanCompareMode::Changed:     return newU32 != prev.rawUInt32;
        case ScanCompareMode::Unchanged:   return newU32 == prev.rawUInt32;
        case ScanCompareMode::Increased:   return newU32 > prev.rawUInt32;
        case ScanCompareMode::Decreased:   return newU32 < prev.rawUInt32;
        case ScanCompareMode::BelowTarget: return targetHasInt && newU32 > 0u && newU32 < targetU32;
        default: return false;
        }
    }

    if (effectiveType == ScanValueType::UInt16) {
        const uint16_t prev16 = static_cast<uint16_t>(prev.rawUInt32 & 0xFFFFu);
        const uint16_t new16 = static_cast<uint16_t>(newU32 & 0xFFFFu);
        switch (mode) {
        case ScanCompareMode::Changed:     return new16 != prev16;
        case ScanCompareMode::Unchanged:   return new16 == prev16;
        case ScanCompareMode::Increased:   return new16 > prev16;
        case ScanCompareMode::Decreased:   return new16 < prev16;
        case ScanCompareMode::BelowTarget: return targetHasInt && new16 > 0u && new16 < static_cast<uint16_t>(std::min<uint32_t>(targetU32, 65535u));
        default: return false;
        }
    }

    if (effectiveType == ScanValueType::Float64) {
        if (!std::isfinite(newF64) || !std::isfinite(prev.rawDouble)) {
            return false;
        }
        constexpr double kEpsilon64 = 1e-4;
        switch (mode) {
        case ScanCompareMode::Changed:     return std::abs(newF64 - prev.rawDouble) > kEpsilon64;
        case ScanCompareMode::Unchanged:   return std::abs(newF64 - prev.rawDouble) <= kEpsilon64;
        case ScanCompareMode::Increased:   return newF64 > (prev.rawDouble + kEpsilon64);
        case ScanCompareMode::Decreased:   return newF64 < (prev.rawDouble - kEpsilon64);
        case ScanCompareMode::BelowTarget: {
            const double targetD = static_cast<double>(targetF32);
            if (!std::isfinite(targetF32) || newF64 <= 0.5 || newF64 >= (targetD - 0.05)) {
                return false;
            }
            const double margin = std::max(0.05, std::min(0.5, targetD * 0.1));
            return (newF64 < (prev.rawDouble - kEpsilon64)) || (prev.rawDouble < (targetD - margin));
        }
        default: return false;
        }
    }

    if (!std::isfinite(newF32) || !std::isfinite(prev.rawFloat)) {
        return false;
    }
    constexpr float kEpsilon = 1e-4f;
    switch (mode) {
    case ScanCompareMode::Changed:     return std::abs(newF32 - prev.rawFloat) > kEpsilon;
    case ScanCompareMode::Unchanged:   return std::abs(newF32 - prev.rawFloat) <= kEpsilon;
    case ScanCompareMode::Increased:   return newF32 > (prev.rawFloat + kEpsilon);
    case ScanCompareMode::Decreased:   return newF32 < (prev.rawFloat - kEpsilon);
    case ScanCompareMode::BelowTarget: {
        if (!std::isfinite(targetF32) || newF32 <= 0.5f || newF32 >= (targetF32 - 0.05f)) {
            return false;
        }
        const float margin = std::max(0.05f, std::min(0.5f, targetF32 * 0.1f));
        return (newF32 < (prev.rawFloat - kEpsilon)) || (prev.rawFloat < (targetF32 - margin));
    }
    default: return false;
    }
}

inline float ComputeExactScanFloatTolerance(ScanValueType valType,
                                          float configuredTolerance,
                                          bool targetHasInt,
                                          bool strictWizardMode,
                                          bool autoHpWatchMode = false,
                                          uint32_t targetU32 = 1u) noexcept {
    const float baseTol = std::max(0.0f, configuredTolerance);
    const bool isAutoComposite =
        (valType == ScanValueType::AutoIntAndFloat ||
         valType == ScanValueType::AutoAll);
    if (targetHasInt) {
        if (valType == ScanValueType::AutoAll && !strictWizardMode) {
            return std::min(baseTol, 0.55f);
        }
        if (isAutoComposite) {
            return std::min(baseTol, 0.01f);
        }
        if (targetU32 == 0u) {
            return std::min(baseTol, 0.05f);
        }
        if (autoHpWatchMode) {
            return std::min(baseTol, 0.99f);
        }
        return baseTol;
    }
    if (strictWizardMode) {
        return std::min(baseTol, 0.1f);
    }
    return baseTol;
}

inline uint64_t ExtractCandidateScalar(const ScanCandidate& c, ScanValueType effectiveType) noexcept {
    switch (effectiveType) {
    case ScanValueType::UInt32:
        return static_cast<uint64_t>(c.rawUInt32);
    case ScanValueType::UInt16:
        return static_cast<uint64_t>(c.rawUInt32 & 0xFFFFu);
    case ScanValueType::Float32:
        if (!std::isfinite(c.rawFloat) || c.rawFloat < 0.0f || c.rawFloat > 200000000.0f) {
            return (std::numeric_limits<uint64_t>::max)();
        }
        return static_cast<uint64_t>(std::llround(c.rawFloat));
    case ScanValueType::Float64:
        if (!std::isfinite(c.rawDouble) || c.rawDouble < 0.0 || c.rawDouble > 200000000.0) {
            return (std::numeric_limits<uint64_t>::max)();
        }
        return static_cast<uint64_t>(std::llround(c.rawDouble));
    default:
        return static_cast<uint64_t>(c.rawUInt32);
    }
}

inline void SortScanCandidatesForDisplay(std::vector<ScanCandidate>& candidates, bool preferInt) {
    auto tierOf = [preferInt](const ScanCandidate& c) noexcept -> int {
        const bool aligned4 = ((c.address & 0x3ULL) == 0ULL);
        if (preferInt) {
            if (c.detectedType == ScanValueType::UInt32) {
                if (!aligned4) return 4;
                return c.isModuleStatic ? 1 : 0;
            }
            if (c.detectedType == ScanValueType::Float32) {
                if (!aligned4) return 4;
                const bool exactWhole = std::isfinite(c.rawFloat) &&
                    std::abs(c.rawFloat - std::round(c.rawFloat)) <= 0.02f;
                if (exactWhole) {
                    return c.isModuleStatic ? 3 : 2;
                }
                return 4;
            }
            if (c.detectedType == ScanValueType::Float64) {
                if (!aligned4) return 4;
                const bool exactWhole = std::isfinite(c.rawDouble) &&
                    std::abs(c.rawDouble - std::round(c.rawDouble)) <= 0.02;
                if (exactWhole) {
                    return c.isModuleStatic ? 3 : 2;
                }
                return 4;
            }
            return 5; // UInt16
        }
        if (c.detectedType == ScanValueType::Float32 || c.detectedType == ScanValueType::Float64) {
            if (!aligned4) return 2;
            return c.isModuleStatic ? 1 : 0;
        }
        return 3;
    };
    std::stable_sort(candidates.begin(), candidates.end(),
                     [&](const ScanCandidate& a, const ScanCandidate& b) {
                         return tierOf(a) < tierOf(b);
                     });
}

inline ScanValueType ComboIndexToScanValueType(int idx) noexcept {
    switch (idx) {
    case 0: return ScanValueType::UInt32;
    case 1: return ScanValueType::Float32;
    case 3: return ScanValueType::UInt16;
    case 4: return ScanValueType::Float64;
    case 5: return ScanValueType::AutoIntAndFloat;
    case 6: return ScanValueType::AsciiText;
    case 2:
    default: return ScanValueType::AutoAll;
    }
}

inline void ScanBufferForCandidates(uint64_t bufferBaseAddress,
                                    const uint8_t* data,
                                    size_t size,
                                    ScanValueType type,
                                    uint32_t targetU32,
                                    float targetF32,
                                    float floatTolerance,
                                    uint64_t moduleBase,
                                    uint32_t moduleSize,
                                    size_t maxCandidates,
                                    std::vector<ScanCandidate>& outCandidates,
                                    bool targetHasInt = true,
                                    bool alignedAutoOnly = false) {
    if (type == ScanValueType::AsciiText) {
        if (!data || !targetHasInt || outCandidates.size() >= maxCandidates) {
            return;
        }
        char targetStr[16]{};
        size_t targetLen = 0;
        {
            uint32_t v = targetU32;
            char rev[16]{};
            size_t rLen = 0;
            do {
                rev[rLen++] = static_cast<char>('0' + (v % 10u));
                v /= 10u;
            } while (v > 0u && rLen < sizeof(rev));
            while (rLen > 0) {
                targetStr[targetLen++] = rev[--rLen];
            }
        }
        if (targetLen == 0 || size < targetLen) {
            return;
        }
        const size_t limit = size - targetLen + 1u;
        const char firstCh = targetStr[0];
        for (size_t off = 0; off < limit; ++off) {
            if (static_cast<char>(data[off]) != firstCh) {
                continue;
            }
            if (off > 0 && data[off - 1] >= '0' && data[off - 1] <= '9') {
                continue;
            }
            if (targetLen > 1u && std::memcmp(data + off, targetStr, targetLen) != 0) {
                continue;
            }
            const size_t after = off + targetLen;
            if (after < size) {
                const uint8_t term = data[after];
                const bool validTerm =
                    (term == 0u || term == ' ' || term == '/' || term == '\r' ||
                     term == '\n' || term == '\t' || term == '%' || term == '.');
                if (!validTerm) {
                    continue;
                }
            }
            const uint64_t addr = bufferBaseAddress + off;
            const bool isStatic = IsInsideModule(addr, moduleBase, moduleSize);
            ScanCandidate cand{};
            cand.address = addr;
            cand.rawUInt32 = targetU32;
            cand.rawFloat = static_cast<float>(targetU32);
            cand.isModuleStatic = isStatic;
            cand.moduleRva = isStatic ? (addr - moduleBase) : 0;
            cand.detectedType = ScanValueType::AsciiText;
            outCandidates.push_back(cand);
            if (outCandidates.size() >= maxCandidates) {
                break;
            }
        }
        return;
    }

    const size_t minRequired = (type == ScanValueType::Float64) ? 8u : ((type == ScanValueType::UInt16) ? 2u : 4u);
    if (!data || size < minRequired || outCandidates.size() >= maxCandidates) {
        return;
    }

    const size_t step = (type == ScanValueType::AutoAll)
        ? (alignedAutoOnly ? 2u : 1u)
        : ((type == ScanValueType::AutoIntAndFloat)
            ? (alignedAutoOnly ? 4u : 1u)
            : ((type == ScanValueType::UInt16) ? 2u : 4u));
    const size_t minTail = (type == ScanValueType::Float64)
        ? 7u
        : ((type == ScanValueType::UInt16 || type == ScanValueType::AutoAll) ? 1u : 3u);
    if (size <= minTail) {
        return;
    }
    const size_t startOff = (step == 2u && (bufferBaseAddress & 1ULL) != 0ULL) ? 1u : 0u;
    const size_t limit = size - minTail;
    for (size_t off = startOff; off < limit; off += step) {
        const uint64_t addr = bufferBaseAddress + off;
        const bool canRead4 = (off + 4u <= size);
        if (type == ScanValueType::UInt16 ||
            !canRead4 ||
            (alignedAutoOnly && type == ScanValueType::AutoAll && ((addr & 0x3ULL) != 0ULL))) {
            if (type == ScanValueType::UInt16 ||
                (type == ScanValueType::AutoAll && targetHasInt && targetU32 >= 20u && targetU32 <= 65535u)) {
                uint16_t u16 = 0;
                std::memcpy(&u16, data + off, sizeof(u16));
                if (targetHasInt && u16 == static_cast<uint16_t>(targetU32)) {
                    const bool isStatic = IsInsideModule(addr, moduleBase, moduleSize);
                    ScanCandidate cand{};
                    cand.address = addr;
                    cand.rawUInt32 = static_cast<uint32_t>(u16);
                    cand.isModuleStatic = isStatic;
                    cand.moduleRva = isStatic ? (addr - moduleBase) : 0;
                    cand.detectedType = ScanValueType::UInt16;
                    outCandidates.push_back(cand);
                    if (outCandidates.size() >= maxCandidates) {
                        break;
                    }
                }
            }
            continue;
        }
        uint32_t u32 = 0;
        uint16_t u16 = 0;
        float f32 = 0.0f;
        double f64 = 0.0;
        std::memcpy(&u32, data + off, sizeof(u32));
        std::memcpy(&u16, data + off, sizeof(u16));
        std::memcpy(&f32, data + off, sizeof(f32));
        const bool hasF64 = (type == ScanValueType::Float64 || type == ScanValueType::AutoAll) && (off + 8 <= size);
        if (hasF64) {
            std::memcpy(&f64, data + off, sizeof(f64));
        }

        ScanValueType matchedType = type;
        if (!MatchesExactScanValue(
                type,
                u32,
                f32,
                targetU32,
                targetF32,
                floatTolerance,
                &matchedType,
                hasF64 ? f64 : std::numeric_limits<double>::quiet_NaN(),
                u16,
                true,
                targetHasInt)) {
            continue;
        }

        const bool isStatic = IsInsideModule(addr, moduleBase, moduleSize);

        ScanCandidate cand{};
        cand.address = addr;
        cand.rawUInt32 = (matchedType == ScanValueType::UInt16) ? static_cast<uint32_t>(u16) : u32;
        cand.rawFloat = f32;
        cand.rawDouble = hasF64 ? f64 : 0.0;
        cand.isModuleStatic = isStatic;
        cand.moduleRva = isStatic ? (addr - moduleBase) : 0;
        cand.detectedType = matchedType;
        outCandidates.push_back(cand);

        if (outCandidates.size() >= maxCandidates) {
            break;
        }
    }
}

inline void ScanBufferUnknownDiff(uint64_t bufferBaseAddress,
                                  const uint8_t* prevData,
                                  const uint8_t* currData,
                                  size_t size,
                                  ScanValueType type,
                                  ScanCompareMode mode,
                                  uint32_t targetU32,
                                  float targetF32,
                                  float floatTolerance,
                                  uint64_t moduleBase,
                                  uint32_t moduleSize,
                                  size_t maxCandidates,
                                  std::vector<ScanCandidate>& outCandidates,
                                  const uint8_t* stableMask = nullptr,
                                  size_t blockBaseOff = 0) {
    if (type == ScanValueType::AsciiText) {
        return;
    }
    const ScanValueType diffType =
        (type == ScanValueType::AutoIntAndFloat || type == ScanValueType::AutoAll)
            ? ScanValueType::UInt32
            : type;
    const size_t minRequired = (diffType == ScanValueType::Float64) ? 8u : ((diffType == ScanValueType::UInt16 || type == ScanValueType::AutoAll) ? 2u : 4u);
    if (!prevData || !currData || size < minRequired || outCandidates.size() >= maxCandidates) {
        return;
    }

    const size_t step = (type == ScanValueType::AutoAll || diffType == ScanValueType::UInt16) ? 2u : 4u;
    const size_t minTail = (diffType == ScanValueType::Float64)
        ? 7u
        : ((diffType == ScanValueType::UInt16 || type == ScanValueType::AutoAll) ? 1u : 3u);
    if (size <= minTail) {
        return;
    }
    const size_t limit = size - minTail;
    for (size_t off = 0; off < limit; off += step) {
        if (stableMask != nullptr) {
            const size_t slotIdx = (blockBaseOff + off) >> 1;
            if ((stableMask[slotIdx >> 3] & (1u << (slotIdx & 7u))) == 0u) {
                continue;
            }
        }
        uint32_t prevU32 = 0;
        uint32_t currU32 = 0;
        float prevF32 = 0.0f;
        float currF32 = 0.0f;
        double prevF64 = 0.0;
        double currF64 = 0.0;
        bool autoAllPure16 = false;
        const bool canRead4 = (off + 4u <= size);
        if (diffType == ScanValueType::UInt16 || (type == ScanValueType::AutoAll && ((off & 3u) != 0u || !canRead4))) {
            if (type == ScanValueType::AutoAll && (off & 3u) != 0u && off >= 2u && canRead4) {
                uint32_t baseP32 = 0, baseC32 = 0;
                std::memcpy(&baseP32, prevData + off - 2u, sizeof(baseP32));
                std::memcpy(&baseC32, currData + off - 2u, sizeof(baseC32));
                if (baseP32 >= 0x3C23D70Au && baseP32 <= 0x4B189680u &&
                    baseC32 >= 0x3C23D70Au && baseC32 <= 0x4B189680u) {
                    continue;
                }
            }
            uint16_t p16 = 0, c16 = 0;
            std::memcpy(&p16, prevData + off, sizeof(p16));
            std::memcpy(&c16, currData + off, sizeof(c16));
            prevU32 = p16;
            currU32 = c16;
            autoAllPure16 = true;
        } else {
            std::memcpy(&prevU32, prevData + off, sizeof(prevU32));
            std::memcpy(&currU32, currData + off, sizeof(currU32));
            std::memcpy(&prevF32, prevData + off, sizeof(prevF32));
            std::memcpy(&currF32, currData + off, sizeof(currF32));
            if (diffType == ScanValueType::Float64) {
                std::memcpy(&prevF64, prevData + off, sizeof(prevF64));
                std::memcpy(&currF64, currData + off, sizeof(currF64));
            } else if (type == ScanValueType::AutoAll &&
                       (prevU32 >> 16) == (currU32 >> 16) && (prevU32 & 0xFFFFu) != (currU32 & 0xFFFFu) &&
                       !(prevU32 >= 0x3C23D70Au && prevU32 <= 0x4B189680u &&
                         currU32 >= 0x3C23D70Au && currU32 <= 0x4B189680u)) {
                const uint16_t p16 = static_cast<uint16_t>(prevU32 & 0xFFFFu);
                if (p16 >= 20u) {
                    autoAllPure16 = true;
                }
            }
        }

        ScanValueType candType = autoAllPure16 ? ScanValueType::UInt16 : diffType;
        if (candType != ScanValueType::UInt16 &&
            (type == ScanValueType::AutoIntAndFloat || type == ScanValueType::AutoAll) &&
            prevU32 >= 0x3C23D70Au && prevU32 <= 0x4B189680u &&
            currU32 >= 0x3C23D70Au && currU32 <= 0x4B189680u &&
            std::isfinite(prevF32) && std::isfinite(currF32) &&
            prevF32 >= 0.01f && prevF32 <= 10000000.0f &&
            currF32 >= 0.01f && currF32 <= 10000000.0f) {
            candType = ScanValueType::Float32;
        }
        if (candType == ScanValueType::UInt16) {
            prevU32 &= 0xFFFFu;
            currU32 &= 0xFFFFu;
        }

        ScanCandidate prevDummy{};
        prevDummy.rawUInt32 = prevU32;
        prevDummy.rawFloat = prevF32;
        prevDummy.rawDouble = prevF64;
        prevDummy.detectedType = candType;

        bool matched = EvaluateScanCandidate(
            prevDummy, candType, mode, currU32, currF32, targetU32, targetF32, floatTolerance, currF64);
        if (!matched &&
            (type == ScanValueType::AutoIntAndFloat || type == ScanValueType::AutoAll) &&
            !autoAllPure16 && (off & 3u) == 0u && (off + 8u) <= size) {
            uint32_t prevHi = 0, currHi = 0;
            std::memcpy(&prevHi, prevData + off + 4u, sizeof(prevHi));
            std::memcpy(&currHi, currData + off + 4u, sizeof(currHi));
            if (prevHi >= 0x3F847AE1u && prevHi <= 0x416312D0u &&
                currHi >= 0x3F847AE1u && currHi <= 0x416312D0u) {
                std::memcpy(&prevF64, prevData + off, sizeof(prevF64));
                std::memcpy(&currF64, currData + off, sizeof(currF64));
                if (std::isfinite(prevF64) && std::isfinite(currF64) &&
                    prevF64 >= 0.01 && prevF64 <= 10000000.0 &&
                    currF64 >= 0.01 && currF64 <= 10000000.0) {
                    prevDummy.rawDouble = prevF64;
                    prevDummy.detectedType = ScanValueType::Float64;
                    if (EvaluateScanCandidate(
                            prevDummy, ScanValueType::Float64, mode, currU32, currF32,
                            targetU32, targetF32, floatTolerance, currF64)) {
                        candType = ScanValueType::Float64;
                        matched = true;
                    }
                }
            }
        }
        if (!matched) {
            continue;
        }

        const uint64_t addr = bufferBaseAddress + off;
        const bool isStatic = IsInsideModule(addr, moduleBase, moduleSize);

        ScanCandidate cand{};
        cand.address = addr;
        cand.rawUInt32 = currU32;
        cand.rawFloat = currF32;
        cand.rawDouble = currF64;
        cand.isModuleStatic = isStatic;
        cand.moduleRva = isStatic ? (addr - moduleBase) : 0;
        cand.detectedType = candType;
        outCandidates.push_back(cand);

        if (outCandidates.size() >= maxCandidates) {
            break;
        }
    }
}

inline size_t PruneUnknownStableMask(const uint8_t* prevData,
                                     const uint8_t* currData,
                                     size_t size,
                                     ScanValueType type,
                                     uint8_t* stableMask,
                                     size_t blockBaseOff) noexcept {
    if (type == ScanValueType::AsciiText) {
        return 0;
    }
    const size_t minRequired = (type == ScanValueType::Float64) ? 8u : ((type == ScanValueType::UInt16 || type == ScanValueType::AutoAll) ? 2u : 4u);
    if (!prevData || !currData || !stableMask || size < minRequired) {
        return 0;
    }
    const size_t step = (type == ScanValueType::AutoAll || type == ScanValueType::UInt16) ? 2u : 4u;
    const size_t minTail = (type == ScanValueType::Float64)
        ? 7u
        : ((type == ScanValueType::UInt16 || type == ScanValueType::AutoAll) ? 1u : 3u);
    if (size <= minTail) {
        return 0;
    }
    const size_t limit = size - minTail;
    size_t kept = 0;
    for (size_t off = 0; off < limit; off += step) {
        const size_t slotIdx = (blockBaseOff + off) >> 1;
        uint8_t& byteRef = stableMask[slotIdx >> 3];
        const uint8_t bit = static_cast<uint8_t>(1u << (slotIdx & 7u));
        if ((byteRef & bit) == 0u) {
            continue;
        }
        bool same = false;
        if (type == ScanValueType::Float64) {
            uint64_t p64 = 0, c64 = 0;
            std::memcpy(&p64, prevData + off, sizeof(p64));
            std::memcpy(&c64, currData + off, sizeof(c64));
            same = (p64 == c64);
        } else if (type == ScanValueType::AutoAll && (off & 3u) == 0u && (off + 4u) <= size) {
            uint32_t p32 = 0, c32 = 0;
            std::memcpy(&p32, prevData + off, sizeof(p32));
            std::memcpy(&c32, currData + off, sizeof(c32));
            same = (p32 == c32);
            if (same && (off + 8u) <= size && (p32 == 0u || p32 > 10000000u)) {
                uint32_t pHi = 0, cHi = 0;
                std::memcpy(&pHi, prevData + off + 4u, sizeof(pHi));
                std::memcpy(&cHi, currData + off + 4u, sizeof(cHi));
                if ((pHi >= 0x3F847AE1u && pHi <= 0x416312D0u) ||
                    (cHi >= 0x3F847AE1u && cHi <= 0x416312D0u)) {
                    same = (pHi == cHi);
                }
            }
        } else if (step == 2u) {
            uint16_t p16 = 0, c16 = 0;
            std::memcpy(&p16, prevData + off, sizeof(p16));
            std::memcpy(&c16, currData + off, sizeof(c16));
            same = (p16 == c16);
        } else {
            uint32_t p32 = 0, c32 = 0;
            std::memcpy(&p32, prevData + off, sizeof(p32));
            std::memcpy(&c32, currData + off, sizeof(c32));
            same = (p32 == c32);
        }
        if (same) {
            ++kept;
        } else {
            byteRef &= static_cast<uint8_t>(~bit);
        }
    }
    return kept;
}

inline size_t PruneUnknownDiffMask(const uint8_t* prevData,
                                   const uint8_t* currData,
                                   size_t size,
                                   ScanValueType type,
                                   ScanCompareMode mode,
                                   uint32_t targetU32,
                                   float targetF32,
                                   float floatTolerance,
                                   uint8_t* stableMask,
                                   size_t blockBaseOff) noexcept {
    if (type == ScanValueType::AsciiText) {
        return 0;
    }
    const ScanValueType diffType =
        (type == ScanValueType::AutoIntAndFloat || type == ScanValueType::AutoAll)
            ? ScanValueType::UInt32
            : type;
    const size_t minRequired = (diffType == ScanValueType::Float64) ? 8u : ((diffType == ScanValueType::UInt16 || type == ScanValueType::AutoAll) ? 2u : 4u);
    if (!prevData || !currData || !stableMask || size < minRequired) {
        return 0;
    }
    const size_t step = (type == ScanValueType::AutoAll || diffType == ScanValueType::UInt16) ? 2u : 4u;
    const size_t minTail = (diffType == ScanValueType::Float64)
        ? 7u
        : ((diffType == ScanValueType::UInt16 || type == ScanValueType::AutoAll) ? 1u : 3u);
    if (size <= minTail) {
        return 0;
    }
    const size_t limit = size - minTail;
    size_t kept = 0;
    for (size_t off = 0; off < limit; off += step) {
        const size_t slotIdx = (blockBaseOff + off) >> 1;
        uint8_t& byteRef = stableMask[slotIdx >> 3];
        const uint8_t bit = static_cast<uint8_t>(1u << (slotIdx & 7u));
        if ((byteRef & bit) == 0u) {
            continue;
        }
        uint32_t prevU32 = 0, currU32 = 0;
        float prevF32 = 0.0f, currF32 = 0.0f;
        double prevF64 = 0.0, currF64 = 0.0;
        bool autoAllPure16 = false;
        const bool canRead4 = (off + 4u <= size);
        if (diffType == ScanValueType::UInt16 || (type == ScanValueType::AutoAll && ((off & 3u) != 0u || !canRead4))) {
            if (type == ScanValueType::AutoAll && (off & 3u) != 0u && off >= 2u && canRead4) {
                uint32_t baseP32 = 0, baseC32 = 0;
                std::memcpy(&baseP32, prevData + off - 2u, sizeof(baseP32));
                std::memcpy(&baseC32, currData + off - 2u, sizeof(baseC32));
                if (baseP32 >= 0x3C23D70Au && baseP32 <= 0x4B189680u &&
                    baseC32 >= 0x3C23D70Au && baseC32 <= 0x4B189680u) {
                    byteRef &= static_cast<uint8_t>(~bit);
                    continue;
                }
            }
            uint16_t p16 = 0, c16 = 0;
            std::memcpy(&p16, prevData + off, sizeof(p16));
            std::memcpy(&c16, currData + off, sizeof(c16));
            prevU32 = p16;
            currU32 = c16;
            autoAllPure16 = true;
        } else {
            std::memcpy(&prevU32, prevData + off, sizeof(prevU32));
            std::memcpy(&currU32, currData + off, sizeof(currU32));
            std::memcpy(&prevF32, prevData + off, sizeof(prevF32));
            std::memcpy(&currF32, currData + off, sizeof(currF32));
            if (diffType == ScanValueType::Float64) {
                std::memcpy(&prevF64, prevData + off, sizeof(prevF64));
                std::memcpy(&currF64, currData + off, sizeof(currF64));
            } else if (type == ScanValueType::AutoAll &&
                       (prevU32 >> 16) == (currU32 >> 16) && (prevU32 & 0xFFFFu) != (currU32 & 0xFFFFu) &&
                       !(prevU32 >= 0x3C23D70Au && prevU32 <= 0x4B189680u &&
                         currU32 >= 0x3C23D70Au && currU32 <= 0x4B189680u)) {
                const uint16_t p16 = static_cast<uint16_t>(prevU32 & 0xFFFFu);
                if (p16 >= 20u) {
                    autoAllPure16 = true;
                }
            }
        }
        ScanValueType candType = autoAllPure16 ? ScanValueType::UInt16 : diffType;
        if (candType != ScanValueType::UInt16 &&
            (type == ScanValueType::AutoIntAndFloat || type == ScanValueType::AutoAll) &&
            prevU32 >= 0x3C23D70Au && prevU32 <= 0x4B189680u &&
            currU32 >= 0x3C23D70Au && currU32 <= 0x4B189680u &&
            std::isfinite(prevF32) && std::isfinite(currF32) &&
            prevF32 >= 0.01f && prevF32 <= 10000000.0f &&
            currF32 >= 0.01f && currF32 <= 10000000.0f) {
            candType = ScanValueType::Float32;
        }
        if (candType == ScanValueType::UInt16) {
            prevU32 &= 0xFFFFu;
            currU32 &= 0xFFFFu;
        }
        ScanCandidate prevDummy{};
        prevDummy.rawUInt32 = prevU32;
        prevDummy.rawFloat = prevF32;
        prevDummy.rawDouble = prevF64;
        prevDummy.detectedType = candType;
        bool matched = EvaluateScanCandidate(
            prevDummy, candType, mode, currU32, currF32, targetU32, targetF32, floatTolerance, currF64);
        if (!matched &&
            (type == ScanValueType::AutoIntAndFloat || type == ScanValueType::AutoAll) &&
            !autoAllPure16 && (off & 3u) == 0u && (off + 8u) <= size) {
            uint32_t prevHi = 0, currHi = 0;
            std::memcpy(&prevHi, prevData + off + 4u, sizeof(prevHi));
            std::memcpy(&currHi, currData + off + 4u, sizeof(currHi));
            if (prevHi >= 0x3F847AE1u && prevHi <= 0x416312D0u &&
                currHi >= 0x3F847AE1u && currHi <= 0x416312D0u) {
                std::memcpy(&prevF64, prevData + off, sizeof(prevF64));
                std::memcpy(&currF64, currData + off, sizeof(currF64));
                if (std::isfinite(prevF64) && std::isfinite(currF64) &&
                    prevF64 >= 0.01 && prevF64 <= 10000000.0 &&
                    currF64 >= 0.01 && currF64 <= 10000000.0) {
                    prevDummy.rawDouble = prevF64;
                    prevDummy.detectedType = ScanValueType::Float64;
                    matched = EvaluateScanCandidate(
                        prevDummy, ScanValueType::Float64, mode, currU32, currF32,
                        targetU32, targetF32, floatTolerance, currF64);
                }
            }
        }
        if (matched) {
            ++kept;
        } else {
            byteRef &= static_cast<uint8_t>(~bit);
        }
    }
    return kept;
}

inline void ExtractCandidatesFromStableMask(uint64_t bufferBaseAddress,
                                            const uint8_t* data,
                                            size_t size,
                                            const uint8_t* stableMask,
                                            ScanValueType type,
                                            uint64_t moduleBase,
                                            uint32_t moduleSize,
                                            size_t maxCandidates,
                                            std::vector<ScanCandidate>& outCandidates) {
    if (type == ScanValueType::AsciiText) {
        return;
    }
    const ScanValueType diffType =
        (type == ScanValueType::AutoIntAndFloat || type == ScanValueType::AutoAll)
            ? ScanValueType::UInt32
            : type;
    const size_t minRequired = (diffType == ScanValueType::Float64) ? 8u : ((diffType == ScanValueType::UInt16 || type == ScanValueType::AutoAll) ? 2u : 4u);
    if (!data || !stableMask || size < minRequired || outCandidates.size() >= maxCandidates) {
        return;
    }
    const size_t step = (type == ScanValueType::AutoAll || diffType == ScanValueType::UInt16) ? 2u : 4u;
    const size_t minTail = (diffType == ScanValueType::Float64)
        ? 7u
        : ((diffType == ScanValueType::UInt16 || type == ScanValueType::AutoAll) ? 1u : 3u);
    if (size <= minTail) {
        return;
    }
    const size_t limit = size - minTail;
    for (size_t off = 0; off < limit; off += step) {
        const size_t slotIdx = off >> 1;
        if ((stableMask[slotIdx >> 3] & (1u << (slotIdx & 7u))) == 0u) {
            continue;
        }
        uint32_t u32 = 0;
        float f32 = 0.0f;
        double f64 = 0.0;
        ScanValueType candType = diffType;
        const bool canRead4 = (off + 4u <= size);
        if (diffType == ScanValueType::UInt16 || (type == ScanValueType::AutoAll && ((off & 3u) != 0u || !canRead4))) {
            uint16_t u16 = 0;
            std::memcpy(&u16, data + off, sizeof(u16));
            u32 = u16;
            candType = ScanValueType::UInt16;
        } else {
            std::memcpy(&u32, data + off, sizeof(u32));
            std::memcpy(&f32, data + off, sizeof(f32));
            if (diffType == ScanValueType::Float64) {
                std::memcpy(&f64, data + off, sizeof(f64));
            } else if ((type == ScanValueType::AutoIntAndFloat || type == ScanValueType::AutoAll) &&
                       u32 >= 0x3C23D70Au && u32 <= 0x4B189680u &&
                       std::isfinite(f32) && f32 >= 0.01f && f32 <= 10000000.0f) {
                candType = ScanValueType::Float32;
            } else if ((type == ScanValueType::AutoIntAndFloat || type == ScanValueType::AutoAll) &&
                       (off & 3u) == 0u && (off + 8u) <= size &&
                       (u32 == 0u || u32 > 10000000u)) {
                uint32_t hi32 = 0;
                std::memcpy(&hi32, data + off + 4u, sizeof(hi32));
                if (hi32 >= 0x3F847AE1u && hi32 <= 0x416312D0u) {
                    std::memcpy(&f64, data + off, sizeof(f64));
                    if (std::isfinite(f64) && f64 >= 0.01 && f64 <= 10000000.0) {
                        candType = ScanValueType::Float64;
                    }
                }
            }
        }
        const uint64_t addr = bufferBaseAddress + off;
        const bool isStatic = IsInsideModule(addr, moduleBase, moduleSize);
        ScanCandidate cand{};
        cand.address = addr;
        cand.rawUInt32 = u32;
        cand.rawFloat = f32;
        cand.rawDouble = f64;
        cand.isModuleStatic = isStatic;
        cand.moduleRva = isStatic ? (addr - moduleBase) : 0;
        cand.detectedType = candType;
        outCandidates.push_back(cand);
        if (outCandidates.size() >= maxCandidates) {
            break;
        }
    }
}

inline void FindPointerMatchesInBuffer(uint64_t bufferBaseAddress,
                                       const uint8_t* data,
                                       size_t size,
                                       size_t pointerSize,
                                       const std::vector<uint64_t>& sortedTargets,
                                       uint64_t maxOffset,
                                       size_t maxMatches,
                                       std::vector<PointerMatch>& outMatches,
                                       size_t stride = 4,
                                       uint64_t pointedBaseAlignMask = 3ULL) {
    if (!data || (pointerSize != 4 && pointerSize != 8) || size < pointerSize ||
        sortedTargets.empty() || outMatches.size() >= maxMatches) {
        return;
    }

    const size_t step = (stride == 4 || stride == 8) ? stride : 4u;
    const uint64_t minTarget = sortedTargets.front();
    const uint64_t maxTarget = sortedTargets.back();
    const size_t limit = size - pointerSize + 1;

    for (size_t off = 0; off < limit; off += step) {
        uint64_t val = 0;
        if (pointerSize == 4) {
            uint32_t v32 = 0;
            std::memcpy(&v32, data + off, sizeof(v32));
            val = static_cast<uint64_t>(v32);
        } else {
            std::memcpy(&val, data + off, sizeof(val));
        }

        if (val < 0x10000ULL || val > maxTarget || (val & pointedBaseAlignMask) != 0ULL) {
            continue;
        }
        if (minTarget >= val && (minTarget - val) > maxOffset) {
            continue;
        }

        auto it = std::lower_bound(sortedTargets.begin(), sortedTargets.end(), val);
        for (; it != sortedTargets.end(); ++it) {
            const uint64_t diff = *it - val;
            if (diff > maxOffset) {
                break;
            }
            PointerMatch m{};
            m.pointerAddress = bufferBaseAddress + off;
            m.pointedBase = val;
            m.targetIndex = static_cast<size_t>(it - sortedTargets.begin());
            m.offset = diff;
            outMatches.push_back(m);
            if (outMatches.size() >= maxMatches) {
                return;
            }
        }
    }
}

inline bool IsPrintableAsciiQuad(uint32_t raw) noexcept {
    for (int i = 0; i < 4; ++i) {
        const uint8_t b = static_cast<uint8_t>((raw >> (i * 8)) & 0xFFu);
        if (b < 0x20u || b > 0x7Eu) {
            return false;
        }
    }
    return true;
}

inline bool IsLikelyValidCoordFloatPair(float fx, float fy, uint32_t rawX, uint32_t rawY) noexcept {
    if (!std::isfinite(fx) || !std::isfinite(fy)) {
        return false;
    }
    if (IsPrintableAsciiQuad(rawX) || IsPrintableAsciiQuad(rawY)) {
        return false;
    }
    // Metin2 dunya X koordinati pozitif [1500..2000000], Y ise +y veya -y olabilir (800x600 / 1024x768 UI cozunurlukleri elenir)
    return fx >= 1500.0f && fx <= 2000000.0f &&
           std::abs(fy) >= 1500.0f && std::abs(fy) <= 2000000.0f &&
           std::abs(fx - fy) > 1.0f;
}

inline uint64_t ComputePointerChainComplexityScore(const PointerChainCandidate& cand) noexcept {
    uint64_t score = static_cast<uint64_t>(cand.chainOffsets.size()) * 1000000ULL;
    score += cand.structOffset * 10ULL;
    for (uint64_t off : cand.chainOffsets) {
        score += off;
    }
    if (!cand.moduleName.empty()) {
        score += 2500000ULL;
    }
    if (cand.structOffset > 0 && cand.valueType != 2 && cand.valueType != 4 && (cand.structOffset & 3ULL) != 0ULL) {
        score += 30000000ULL;
    }
    if (cand.structOffset > 0 && !cand.hasVtable) {
        score += 900000ULL;
    }
    if (cand.refCount <= 1u) {
        score += 80000ULL;
    }
    if (!cand.hasSiblingMaxHp) {
        score += 2500000ULL;
    }
    if (!cand.hasCoordPair) {
        score += 5000000ULL;
    }
    if (!cand.valueStable) {
        score += 25000000ULL;
    } else if (cand.valueChanges > 0) {
        score += static_cast<uint64_t>(cand.valueChanges) * 1000ULL;
    }
    if (!cand.baseStable) {
        score += 50000000ULL;
    }
    if (!cand.verified) {
        score += 100000000ULL;
    }
    return score;
}

inline bool IsWildHpStepJump(uint64_t prevVal, uint64_t newVal) noexcept {
    const uint64_t lo = std::min(prevVal, newVal);
    const uint64_t hi = std::max(prevVal, newVal);
    if (lo == 0) {
        return hi > 500000ULL;
    }
    return hi > std::max<uint64_t>(lo * 8ULL, 1500ULL);
}

inline bool ShouldMarkVerifyValueVolatile(uint16_t reversals,
                                          uint16_t valueChanges,
                                          bool sawWildJump,
                                          bool isHpOrSp,
                                          bool isCoord,
                                          bool hasStructEvidence = false) noexcept {
    if (isHpOrSp) {
        if (hasStructEvidence) {
            return sawWildJump;
        }
        return reversals >= 4u || (reversals >= 3u && sawWildJump);
    }
    if (isCoord) {
        return false;
    }
    return valueChanges >= 3u;
}

inline uint16_t ScorePass1ObjectBase(uint64_t baseAddr,
                                     uint64_t structOffset,
                                     size_t pointerSize,
                                     uint16_t refCount,
                                     bool hasVtable,
                                     bool hasCoordPair,
                                     bool hasSiblingMaxHp) noexcept {
    uint32_t score = 100u;
    const uint64_t alignMask = (pointerSize == 8) ? 7ULL : 3ULL;
    if ((baseAddr & alignMask) == 0ULL) {
        score += 120u;
    }
    if ((structOffset & 3ULL) == 0ULL) {
        score += 80u;
    }
    if (structOffset <= 0x200ULL) {
        score += 320u;
    } else if (structOffset <= 0x1000ULL) {
        score += 220u;
    } else if (structOffset <= 0x2000ULL) {
        score += 120u;
    } else if (structOffset <= 0x4000ULL) {
        score += 40u;
    }
    if (hasVtable) {
        score += 650u;
    }
    if (refCount >= 2u) {
        score += static_cast<uint32_t>(std::min<uint16_t>(refCount, 8u)) * 120u;
    }
    if (hasCoordPair) {
        score += 550u;
    }
    if (hasSiblingMaxHp) {
        score += 450u;
    }
    if (structOffset > 0x2000ULL && !hasVtable && refCount < 2u && !hasCoordPair && !hasSiblingMaxHp) {
        score = (score > 80u) ? (score - 80u) : 10u;
    }
    return static_cast<uint16_t>(std::min<uint32_t>(score, 65000u));
}

inline bool HasValidCoordPairInBuffer(const uint8_t* data, size_t size) noexcept {
    if (!data || size < 8) {
        return false;
    }
    for (size_t off = 0; off + 8 <= size; off += 4) {
        float fx = 0.0f;
        float fy = 0.0f;
        uint32_t rx = 0;
        uint32_t ry = 0;
        std::memcpy(&fx, data + off, sizeof(fx));
        std::memcpy(&fy, data + off + 4, sizeof(fy));
        std::memcpy(&rx, data + off, sizeof(rx));
        std::memcpy(&ry, data + off + 4, sizeof(ry));
        if (IsLikelyValidCoordFloatPair(fx, fy, rx, ry)) {
            return true;
        }
        if (off + 12 <= size) {
            float fz = fy;
            float fy8 = 0.0f;
            uint32_t ry8 = 0;
            std::memcpy(&fy8, data + off + 8, sizeof(fy8));
            std::memcpy(&ry8, data + off + 8, sizeof(ry8));
            if (std::isfinite(fz) && std::abs(fz) <= 100000.0f &&
                IsLikelyValidCoordFloatPair(fx, fy8, rx, ry8)) {
                return true;
            }
        }
    }
    return false;
}

inline CandidateAnalyticalProfile ScoreValueCandidateNeighborhood(
    uint64_t candidateAddr,
    uint32_t liveVal,
    int hpValueType,
    uint64_t bufBase,
    const uint8_t* bufData,
    size_t bufSize,
    uint32_t userMaxHp = 0,
    uint32_t userSp = 0,
    bool selfVolatile = false,
    bool hasStaticOrHeapPtr = false) noexcept {
    CandidateAnalyticalProfile prof{};
    prof.address = candidateAddr;
    prof.probed = true;
    prof.readable = (bufData != nullptr && bufSize >= 4);
    prof.liveVal = liveVal;
    prof.selfVolatile = selfVolatile;
    prof.hasStaticOrHeapPtr = hasStaticOrHeapPtr;

    int score = 100;
    if ((candidateAddr & 0x3ULL) == 0ULL) {
        score += 120;
    } else {
        score -= 220;
    }
    if (hpValueType == 2) {
        score -= 350;
    }
    if (userMaxHp >= 200u && liveVal < std::max<uint32_t>(10u, userMaxHp / 20u)) {
        score -= 250;
    }
    if (selfVolatile) {
        score -= 900;
    } else {
        score += 280;
    }
    if (hasStaticOrHeapPtr) {
        score += 350;
    }

    if (bufData && bufSize >= 4 && candidateAddr >= bufBase && candidateAddr < (bufBase + bufSize)) {
        const size_t valBytes = HpEncodingByteSize(hpValueType);
        const size_t stepBytes = (hpValueType == 4) ? 1u : ((hpValueType == 2) ? 2u : 4u);
        const size_t selfOff = static_cast<size_t>(candidateAddr - bufBase);

        // 1. ±128 bayt icinde MaxHP / SP eslesmesi ara
        size_t nearStart = (selfOff > 128u) ? (selfOff - 128u) : 0u;
        nearStart = (nearStart + stepBytes - 1u) & ~(stepBytes - 1u);
        const size_t nearEnd = std::min(bufSize, selfOff + 128u + valBytes);
        uint64_t bestMaxDist = 9999u;
        uint64_t bestSpDist = 9999u;
        for (size_t off = nearStart; off + valBytes <= nearEnd; off += stepBytes) {
            if (hpValueType == 4) {
                if (off == selfOff) continue;
                if (off > 0 && bufData[off - 1] >= '0' && bufData[off - 1] <= '9') continue;
            } else if (off + valBytes > selfOff && off < selfOff + valBytes) {
                continue;
            }
            uint32_t sib = 0;
            if (!DecodeHpFromBytes(bufData + off, valBytes, hpValueType, sib)) {
                continue;
            }
            const uint64_t dist = (off > selfOff) ? (off - selfOff) : (selfOff - off);
            if (userMaxHp > 0 && sib == userMaxHp && sib >= liveVal &&
                liveVal >= std::max<uint32_t>(20u, userMaxHp / 20u)) {
                if (!prof.matchedUserMaxHp || dist < bestMaxDist) {
                    prof.matchedUserMaxHp = true;
                    prof.hasSiblingMaxHp = true;
                    prof.siblingMaxHpAddr = bufBase + off;
                    bestMaxDist = dist;
                }
            } else if (userMaxHp == 0 && liveVal >= 30u &&
                       sib >= liveVal &&
                       sib <= std::min<uint32_t>(liveVal + std::max<uint32_t>(liveVal / 2u, 300u), 5000000u) &&
                       (dist <= 0x20ULL || (sib == liveVal && dist <= 0x40ULL))) {
                if (!prof.hasSiblingMaxHp || dist < bestMaxDist) {
                    prof.hasSiblingMaxHp = true;
                    prof.siblingMaxHpAddr = bufBase + off;
                    bestMaxDist = dist;
                }
            }
            if (userSp > 0 && sib == userSp && (bufBase + off) != prof.siblingMaxHpAddr) {
                if (!prof.matchedUserSp || dist < bestSpDist) {
                    prof.matchedUserSp = true;
                    prof.siblingSpAddr = bufBase + off;
                    bestSpDist = dist;
                }
            }
        }

        // ±256 bayt icinde SP aramasi (eger ±128 icinde bulunamadiysa)
        if (userSp > 0 && !prof.matchedUserSp) {
            const size_t spStart = (selfOff > 256u) ? (selfOff - 256u) : 0u;
            const size_t spEnd = std::min(bufSize, selfOff + 256u + valBytes);
            for (size_t off = spStart; off + valBytes <= spEnd; off += stepBytes) {
                if (off == selfOff || (bufBase + off) == prof.siblingMaxHpAddr) {
                    continue;
                }
                uint32_t sib = 0;
                if (DecodeHpFromBytes(bufData + off, valBytes, hpValueType, sib) && sib == userSp) {
                    prof.matchedUserSp = true;
                    prof.siblingSpAddr = bufBase + off;
                    break;
                }
            }
        }

        if (prof.matchedUserMaxHp) {
            score += (bestMaxDist <= 16u) ? 720 : 620;
        } else if (prof.hasSiblingMaxHp) {
            score += (bestMaxDist <= 16u) ? 400 : 320;
        }
        if (prof.matchedUserSp) {
            score += 560;
        }

        // 2. Genis cevrede gecerli (X, Y) koordinat cifti var mi?
        if (HasValidCoordPairInBuffer(bufData, bufSize)) {
            prof.hasCoordPair = true;
            score += 450;
        }
    }

    prof.analyticScore = score;
    return prof;
}

inline PlayerStructSuggestion DetectAutoStructHintsInBuffer(
    const uint8_t* data,
    size_t size,
    uint64_t knownOffHp,
    int hpValueType,
    uint32_t knownHpVal,
    uint32_t hintMaxHp = 0,
    uint32_t hintSp = 0) noexcept {
    PlayerStructSuggestion out{};
    if (!data || size < 16) {
        return out;
    }

    // 1. Tek temiz (X, Y) koordinat ciftini ara
    int coordCount = 0;
    uint64_t bestCoordOff = 0;
    float bestX = 0.0f;
    float bestY = 0.0f;
    int bestCoordScore = -1;
    for (size_t off = 0; off + 8 <= size && off <= 0x4000u; off += 4) {
        float fx = 0.0f;
        float fy = 0.0f;
        uint32_t rx = 0;
        uint32_t ry = 0;
        std::memcpy(&fx, data + off, sizeof(fx));
        std::memcpy(&fy, data + off + 4, sizeof(fy));
        std::memcpy(&rx, data + off, sizeof(rx));
        std::memcpy(&ry, data + off + 4, sizeof(ry));
        if (!IsLikelyValidCoordFloatPair(fx, fy, rx, ry)) {
            continue;
        }
        ++coordCount;
        int sc = 100;
        if (off >= 0x40u && off <= 0x1000u) sc += 120;
        if (std::abs(fx) >= 5000.0f && std::abs(fy) >= 5000.0f) sc += 80;
        if (sc > bestCoordScore) {
            bestCoordScore = sc;
            bestCoordOff = static_cast<uint64_t>(off);
            bestX = fx;
            bestY = fy;
        }
    }
    if (coordCount >= 1 && coordCount <= 8) {
        out.foundXY = true;
        out.offPosX = bestCoordOff;
        out.offPosY = bestCoordOff + 4ULL;
        out.sampleX = bestX;
        out.sampleY = bestY;
    }

    // 2. OffMaxHP (knownOffHp +/- 0x80 icinde - yalnizca gecerli HP ve cakismayan hizali ofset)
    const size_t alignReq = (hpValueType == 4) ? 1u : ((hpValueType == 2) ? 2u : 4u);
    if (knownOffHp < size &&
        (knownOffHp % alignReq) == 0 &&
        knownHpVal >= 20u &&
        knownHpVal <= 20000000u) {
        const size_t valBytes = HpEncodingByteSize(hpValueType);
        const size_t stepBytes = alignReq;
        const size_t hpOff = static_cast<size_t>(knownOffHp);
        size_t lo = (hpOff > 0x80u) ? (hpOff - 0x80u) : 0u;
        lo = (lo + stepBytes - 1u) & ~(stepBytes - 1u);
        const size_t hi = std::min(size, hpOff + 0x80u + valBytes);
        const uint32_t maxReasonableHp = (hintMaxHp > 0)
            ? hintMaxHp
            : std::min<uint32_t>(knownHpVal + std::max<uint32_t>(knownHpVal / 2u, 300u), 5000000u);
        int bestMaxSc = -1;
        for (size_t off = lo; off + valBytes <= hi; off += stepBytes) {
            if (hpValueType == 4) {
                if (off == hpOff) continue;
                if (off > 0 && data[off - 1] >= '0' && data[off - 1] <= '9') continue;
                if (out.foundXY && (off == out.offPosX || off == out.offPosY)) continue;
            } else if ((off + valBytes > hpOff && off < hpOff + valBytes) ||
                (out.foundXY && (off == out.offPosX || off == out.offPosY))) {
                continue;
            }
            uint32_t v = 0;
            if (!DecodeHpFromBytes(data + off, valBytes, hpValueType, v) ||
                v < knownHpVal || v > maxReasonableHp) {
                continue;
            }
            const size_t dist = (off > hpOff) ? (off - hpOff) : (hpOff - off);
            if (hintMaxHp == 0 && dist > 0x20u && !(v == knownHpVal && dist <= 0x40u)) {
                continue;
            }
            int sc = (dist <= 8u) ? 300 : ((dist <= 24u) ? 200 : 100);
            if (hintMaxHp > 0) {
                if (v != hintMaxHp) {
                    continue;
                }
                sc += 600;
            } else if (v == knownHpVal && dist <= 16u) {
                sc += 180;
            } else if (v == knownHpVal) {
                sc += 90;
            }
            if (sc > bestMaxSc) {
                bestMaxSc = sc;
                out.foundMaxHp = true;
                out.offMaxHP = static_cast<uint64_t>(off);
                out.sampleMaxHp = v;
            }
        }

        // 3. Eger kullanici SP ipucu verdiyse OffMP + OffMaxMP bul
        if (hintSp > 0) {
            size_t spLo = (hpOff > 0x100u) ? (hpOff - 0x100u) : 0u;
            spLo = (spLo + stepBytes - 1u) & ~(stepBytes - 1u);
            const size_t spHi = std::min(size, hpOff + 0x100u + valBytes);
            int bestSpSc = -1;
            for (size_t off = spLo; off + valBytes <= spHi; off += stepBytes) {
                if ((off + valBytes > hpOff && off < hpOff + valBytes) ||
                    (out.foundMaxHp && off == out.offMaxHP) ||
                    (out.foundXY && (off == out.offPosX || off == out.offPosY))) {
                    continue;
                }
                uint32_t v = 0;
                if (!DecodeHpFromBytes(data + off, valBytes, hpValueType, v) || v != hintSp) {
                    continue;
                }
                const size_t dist = (off > hpOff) ? (off - hpOff) : (hpOff - off);
                int sc = (dist <= 32u) ? 300 : 150;
                uint64_t maxMpOff = 0;
                uint32_t maxMpVal = 0;
                size_t sibLo = (off > 0x20u) ? (off - 0x20u) : 0u;
                sibLo = (sibLo + stepBytes - 1u) & ~(stepBytes - 1u);
                const size_t sibHi = std::min(size, off + 0x20u + valBytes);
                for (size_t sOff = sibLo; sOff + valBytes <= sibHi; sOff += stepBytes) {
                    if (sOff == off || (sOff + valBytes > hpOff && sOff < hpOff + valBytes) ||
                        (out.foundMaxHp && sOff == out.offMaxHP)) {
                        continue;
                    }
                    uint32_t sv = 0;
                    if (DecodeHpFromBytes(data + sOff, valBytes, hpValueType, sv) &&
                        sv >= v && sv <= std::max<uint32_t>(v * 5u, 100000u)) {
                        maxMpOff = static_cast<uint64_t>(sOff);
                        maxMpVal = sv;
                        sc += 250;
                        break;
                    }
                }
                if (sc > bestSpSc) {
                    bestSpSc = sc;
                    out.foundSP = true;
                    out.offMP = static_cast<uint64_t>(off);
                    out.offMaxMP = maxMpOff;
                    out.sampleMP = v;
                    out.sampleMaxMP = maxMpVal;
                }
            }
        }
    }
    return out;
}

inline PlayerStructSuggestion DetectPlayerStructFields(const std::vector<StructInspectRow>& rows,
                                                       uint64_t knownOffHp,
                                                       uint32_t knownHpValue = 0) noexcept {
    PlayerStructSuggestion out{};
    if (rows.size() < 2) {
        return out;
    }

    uint32_t refHp = knownHpValue;
    if (refHp == 0 && knownOffHp != 0) {
        for (const auto& r : rows) {
            if (r.offset == knownOffHp) {
                refHp = r.u32Value;
                break;
            }
        }
    }

    // 1. Genuine (X, Y) coordinate pair (+4 adjacent or +8 for X,Z,Y)
    int bestXyScore = -1;
    for (size_t i = 0; i + 1 < rows.size(); ++i) {
        const auto& rx = rows[i];
        const float ax = rx.f32Value;
        if (!std::isfinite(ax) || ax < 1500.0f || ax > 2000000.0f) {
            continue;
        }
        const float dx = rx.hasSnapshot ? std::abs(rx.f32Value - rx.prevF32Value) : 0.0f;
        if (dx > 25000.0f) {
            continue;
        }

        for (size_t j = i + 1; j < rows.size() && j <= i + 2; ++j) {
            const auto& ry = rows[j];
            const uint64_t diffOff = ry.offset - rx.offset;
            if (diffOff != 4ULL && diffOff != 8ULL) {
                continue;
            }
            const float ay = std::abs(ry.f32Value);
            if (!std::isfinite(ay) || ay < 1500.0f || ay > 2000000.0f) {
                continue;
            }
            if (std::abs(rx.f32Value - ry.f32Value) <= 1.0f) {
                continue;
            }
            const float dy = ry.hasSnapshot ? std::abs(ry.f32Value - ry.prevF32Value) : 0.0f;
            if (dy > 25000.0f) {
                continue;
            }
            const float moveDist = std::hypot(dx, dy);
            if (moveDist < 15.0f) {
                continue;
            }

            const float minMove = std::min(dx, dy);
            const float sumMove = std::min(dx + dy, 5000.0f);
            int sc = 100 + static_cast<int>(std::min(moveDist, 2000.0f)) + static_cast<int>(sumMove / 10.0f);
            if (minMove >= 10.0f) {
                sc += 300;
            }
            if (diffOff == 4ULL) {
                sc += 600;
            }
            if (ax >= 1500.0f && ay >= 1500.0f) {
                sc += 200;
            }
            if (rx.offset >= 0x40ULL && rx.offset <= 0x1000ULL) {
                sc += 50;
            }
            if (sc > bestXyScore) {
                bestXyScore = sc;
                out.foundXY = true;
                out.offPosX = rx.offset;
                out.offPosY = ry.offset;
                out.sampleX = rx.f32Value;
                out.sampleY = ry.f32Value;
            }
        }
    }

    // 2. MaxHP integer candidate near OffHP (yalnizca gecerli HP varsa ve gercekci araliktaysa tahmin et)
    if (knownOffHp == 0 || (refHp >= 20u && refHp <= 20000000u)) {
        int bestMaxScore = -1;
        const uint32_t maxReasonableHp = (refHp > 0)
            ? std::min<uint32_t>(refHp + std::max<uint32_t>(refHp / 2u, 300u), 5000000u)
            : 2000000u;
        for (const auto& r : rows) {
            if (r.offset == knownOffHp) {
                continue;
            }
            if (out.foundXY && (r.offset == out.offPosX || r.offset == out.offPosY)) {
                continue;
            }
            if (r.u32Value < 50u || r.u32Value > maxReasonableHp) {
                continue;
            }
            if (refHp > 0 && r.u32Value < refHp) {
                continue;
            }

            const uint64_t dist = (knownOffHp != 0)
                ? ((r.offset > knownOffHp) ? (r.offset - knownOffHp) : (knownOffHp - r.offset))
                : 9999ULL;
            if (knownOffHp != 0 && (dist < 4ULL || dist > 0x40ULL)) {
                continue;
            }
            if (knownOffHp != 0 && refHp > 0 && dist > 0x20ULL && r.u32Value != refHp) {
                continue;
            }

            int sc = 0;
            if (dist <= 0x08ULL) sc += 200;
            else if (dist <= 0x20ULL) sc += 140;
            else sc += 60;
            if (!r.hasSnapshot || !r.changedFromSnapshot) {
                sc += 100;
            }
            if (refHp > 0 && r.u32Value == refHp) {
                sc += 80;
            }
            if (sc > bestMaxScore) {
                bestMaxScore = sc;
                out.foundMaxHp = true;
                out.offMaxHP = r.offset;
                out.sampleMaxHp = r.u32Value;
            }
        }
    }

    return out;
}

inline void DetectPlayerSpFields(const std::vector<StructInspectRow>& rows,
                                 uint64_t knownOffHp,
                                 uint64_t knownOffMaxHp,
                                 uint64_t knownOffPosX,
                                 uint64_t knownOffPosY,
                                 uint64_t knownOffVID,
                                 PlayerStructSuggestion& inOut) noexcept {
    inOut.foundSP = false;
    inOut.offMP = 0;
    inOut.offMaxMP = 0;
    inOut.sampleMP = 0;
    inOut.sampleMaxMP = 0;

    int bestScore = -1;
    for (const auto& r : rows) {
        if (!r.hasSnapshot || !r.changedFromSnapshot || r.looksLikeCoordChange) {
            continue;
        }
        if (r.offset == knownOffHp || r.offset == knownOffMaxHp ||
            r.offset == knownOffPosX || r.offset == knownOffPosY || r.offset == knownOffVID ||
            (inOut.foundXY && (r.offset == inOut.offPosX || r.offset == inOut.offPosY)) ||
            (inOut.foundMaxHp && r.offset == inOut.offMaxHP)) {
            continue;
        }
        if (r.prevU32Value < 20u || r.prevU32Value > 1000000u || r.u32Value >= r.prevU32Value) {
            continue;
        }
        const uint32_t drop = r.prevU32Value - r.u32Value;
        if (drop < 5u || drop > std::max<uint32_t>(r.prevU32Value / 2u, 2000u)) {
            continue;
        }

        int sc = 100;
        if (knownOffHp != 0) {
            const uint64_t distHp = (r.offset > knownOffHp) ? (r.offset - knownOffHp) : (knownOffHp - r.offset);
            if (distHp <= 0x20ULL) sc += 250;
            else if (distHp <= 0x80ULL) sc += 150;
            else if (distHp <= 0x200ULL) sc += 60;
        }
        if (r.prevU32Value <= 100000u) {
            sc += 80;
        }

        uint64_t bestSibOff = 0;
        uint32_t bestSibVal = 0;
        uint64_t bestSibDist = 0x24ULL;
        for (const auto& sib : rows) {
            if (sib.offset == r.offset || sib.offset == knownOffHp || sib.offset == knownOffMaxHp ||
                sib.offset == knownOffPosX || sib.offset == knownOffPosY || sib.offset == knownOffVID) {
                continue;
            }
            if (sib.hasSnapshot && sib.changedFromSnapshot) {
                continue;
            }
            if (sib.u32Value < r.prevU32Value || sib.u32Value > 1000000u ||
                static_cast<uint64_t>(sib.u32Value) > static_cast<uint64_t>(r.prevU32Value) * 5ULL) {
                continue;
            }
            const uint64_t dist = (sib.offset > r.offset) ? (sib.offset - r.offset) : (r.offset - sib.offset);
            if (dist > 0 && dist < bestSibDist) {
                bestSibDist = dist;
                bestSibOff = sib.offset;
                bestSibVal = sib.u32Value;
            }
        }
        if (bestSibOff != 0) {
            sc += 400;
            if (bestSibVal == r.prevU32Value) {
                sc += 80;
            }
        }

        if (sc > bestScore) {
            bestScore = sc;
            inOut.foundSP = true;
            inOut.offMP = r.offset;
            inOut.sampleMP = r.u32Value;
            inOut.offMaxMP = bestSibOff;
            inOut.sampleMaxMP = bestSibVal;
        }
    }
}

struct CoordPairCandidate {
    uint64_t address = 0;
    float initialX = 0.0f;
    float initialY = 0.0f;
    float lastX = 0.0f;
    float lastY = 0.0f;
    uint32_t pairGap = 4; // 4=(X,Y), 8=(X,Z,Y)
    bool isStatic = true;
};

inline void ScanBufferForCoordPairs(uint64_t bufferBaseAddress,
                                    const uint8_t* data,
                                    size_t size,
                                    size_t maxCandidates,
                                    std::vector<CoordPairCandidate>& outCandidates) {
    if (!data || size < 8 || outCandidates.size() >= maxCandidates) {
        return;
    }
    const size_t limit = size - 7;
    for (size_t off = 0; off < limit; off += 4) {
        float fx = 0.0f;
        float fy = 0.0f;
        uint32_t rx = 0;
        uint32_t ry = 0;
        std::memcpy(&fx, data + off, sizeof(fx));
        std::memcpy(&fy, data + off + 4, sizeof(fy));
        std::memcpy(&rx, data + off, sizeof(rx));
        std::memcpy(&ry, data + off + 4, sizeof(ry));
        if (IsLikelyValidCoordFloatPair(fx, fy, rx, ry)) {
            outCandidates.push_back({ bufferBaseAddress + off, fx, fy, fx, fy, 4, true });
            if (outCandidates.size() >= maxCandidates) {
                return;
            }
            continue;
        }
        // (X, Z, Y) 3D vektor duzeni (+8 aralik)
        if (off + 12 <= size) {
            float fz = fy;
            float fy8 = 0.0f;
            uint32_t ry8 = 0;
            std::memcpy(&fy8, data + off + 8, sizeof(fy8));
            std::memcpy(&ry8, data + off + 8, sizeof(ry8));
            if (std::isfinite(fz) && std::abs(fz) <= 100000.0f &&
                IsLikelyValidCoordFloatPair(fx, fy8, rx, ry8)) {
                outCandidates.push_back({ bufferBaseAddress + off, fx, fy8, fx, fy8, 8, true });
                if (outCandidates.size() >= maxCandidates) {
                    return;
                }
            }
        }
    }
}

inline bool EvaluateCoordPairMovement(float prevX,
                                      float prevY,
                                      float currX,
                                      float currY) noexcept {
    if (!std::isfinite(currX) || !std::isfinite(currY)) {
        return false;
    }
    if (currX < 1500.0f || currX > 2000000.0f ||
        std::abs(currY) < 1500.0f || std::abs(currY) > 2000000.0f ||
        std::abs(currX - currY) <= 1.0f) {
        return false;
    }
    const float dx = std::abs(currX - prevX);
    const float dy = std::abs(currY - prevY);
    const float moveDist = std::hypot(dx, dy);
    return moveDist >= 15.0f && dx <= 30000.0f && dy <= 30000.0f;
}

inline bool IsCoordPairStatic(float prevX,
                              float prevY,
                              float currX,
                              float currY,
                              float maxJitter = 0.05f) noexcept {
    if (!std::isfinite(currX) || !std::isfinite(currY)) {
        return false;
    }
    if (currX < 1500.0f || currX > 2000000.0f ||
        std::abs(currY) < 1500.0f || std::abs(currY) > 2000000.0f ||
        std::abs(currX - currY) <= 1.0f) {
        return false;
    }
    return std::abs(currX - prevX) <= maxJitter && std::abs(currY - prevY) <= maxJitter;
}

inline bool IsPlausibleEntityRecord(uint32_t hp,
                                    uint32_t maxHp,
                                    uint32_t vid,
                                    bool checkVid,
                                    float posX,
                                    float posY,
                                    float playerX,
                                    float playerY,
                                    float maxWorldDistance) noexcept {
    if (hp == 0 || hp > 100000000U) {
        return false;
    }
    if (maxHp > 0 && static_cast<uint64_t>(hp) > static_cast<uint64_t>(maxHp) * 2ULL) {
        return false;
    }
    if (checkVid && vid == 0) {
        return false;
    }
    if (!IsValidCoordinate(posX, posY)) {
        return false;
    }
    const float dist = Distance2D(playerX, playerY, posX, posY);
    return std::isfinite(dist) && dist <= std::max(100.0f, maxWorldDistance);
}

inline std::vector<StructInspectRow> DecodeStructRows(const uint8_t* data,
                                                      size_t size,
                                                      const uint8_t* snapshotData = nullptr,
                                                      size_t snapshotSize = 0) {
    std::vector<StructInspectRow> rows;
    if (!data || size < 4) {
        return rows;
    }
    rows.reserve(size / 4);
    for (size_t off = 0; off + 4 <= size; off += 4) {
        StructInspectRow row{};
        row.offset = static_cast<uint64_t>(off);
        std::memcpy(&row.u32Value, data + off, sizeof(row.u32Value));
        std::memcpy(&row.f32Value, data + off, sizeof(row.f32Value));

        if (snapshotData && off + 4 <= snapshotSize) {
            row.hasSnapshot = true;
            std::memcpy(&row.prevU32Value, snapshotData + off, sizeof(row.prevU32Value));
            std::memcpy(&row.prevF32Value, snapshotData + off, sizeof(row.prevF32Value));
            row.changedFromSnapshot = (row.u32Value != row.prevU32Value);

            if (row.changedFromSnapshot &&
                std::isfinite(row.f32Value) &&
                std::isfinite(row.prevF32Value) &&
                std::abs(row.f32Value) <= 5000000.0f &&
                std::abs(row.prevF32Value) <= 5000000.0f) {
                const float delta = std::abs(row.f32Value - row.prevF32Value);
                row.looksLikeCoordChange = (delta >= 5.0f && delta <= 50000.0f);
            }
        }
        rows.push_back(row);
    }
    return rows;
}

struct AutoHpTrack {
    uint64_t address = 0;
    uint64_t moduleRva = 0;
    ScanValueType detectedType = ScanValueType::UInt32;
    bool isModuleStatic = false;
    bool eliminated = false;

    uint32_t initialU32 = 0;
    uint32_t lastU32 = 0;
    uint32_t minU32 = 0;
    uint32_t maxU32 = 0;

    float initialF32 = 0.0f;
    float lastF32 = 0.0f;
    float minF32 = 0.0f;
    float maxF32 = 0.0f;

    double initialF64 = 0.0;
    double lastF64 = 0.0;
    double minF64 = 0.0;
    double maxF64 = 0.0;

    uint16_t decreaseCount = 0;
    uint16_t increaseCount = 0;
};

struct AutoHpScoredCandidate {
    AutoHpTrack track{};
    uint64_t siblingMaxHpAddress = 0;
    int score = 0;
};

inline AutoHpTrack MakeAutoHpTrack(const ScanCandidate& cand) noexcept {
    AutoHpTrack t{};
    t.address = cand.address;
    t.moduleRva = cand.moduleRva;
    t.detectedType = cand.detectedType;
    t.isModuleStatic = cand.isModuleStatic;
    t.initialU32 = cand.rawUInt32;
    t.lastU32 = cand.rawUInt32;
    t.minU32 = cand.rawUInt32;
    t.maxU32 = cand.rawUInt32;
    t.initialF32 = cand.rawFloat;
    t.lastF32 = cand.rawFloat;
    t.minF32 = cand.rawFloat;
    t.maxF32 = cand.rawFloat;
    t.initialF64 = cand.rawDouble;
    t.lastF64 = cand.rawDouble;
    t.minF64 = cand.rawDouble;
    t.maxF64 = cand.rawDouble;
    return t;
}

inline void UpdateAutoHpTrackSample(AutoHpTrack& track,
                                    uint32_t newU32,
                                    float newF32,
                                    double newF64 = 0.0,
                                    bool allowEncryptedChanges = false) noexcept {
    if (track.eliminated) {
        return;
    }

    if (track.detectedType == ScanValueType::UInt32 || track.detectedType == ScanValueType::UInt16) {
        const uint32_t sampleVal =
            (track.detectedType == ScanValueType::UInt16) ? (newU32 & 0xFFFFu) : newU32;
        if (allowEncryptedChanges) {
            if (sampleVal != track.lastU32) {
                if (track.decreaseCount < 0xFFFFu) {
                    ++track.decreaseCount;
                }
                if (sampleVal < track.minU32) {
                    track.minU32 = sampleVal;
                }
                if (sampleVal > track.maxU32) {
                    track.maxU32 = sampleVal;
                }
            }
            track.lastU32 = sampleVal;
            return;
        }
        const uint64_t maxAllowed = std::max<uint64_t>(
            static_cast<uint64_t>(track.initialU32) * 2ULL + 500ULL,
            static_cast<uint64_t>(track.initialU32) + 1000ULL);
        if (static_cast<uint64_t>(sampleVal) > maxAllowed) {
            track.eliminated = true;
            return;
        }
        // Yalnizca 8x+ ani sacma sicramalari veya UInt16 / 10k+ -> 1..2 bayrak sifirlamalarini ele;
        // gercek buyuk hasarlari (olum -> 0 veya 2908 -> 3 HP) koru!
        const bool tinyFlagReset =
            (track.detectedType == ScanValueType::UInt16 && track.lastU32 >= 500u && sampleVal >= 1u && sampleVal <= 5u) ||
            (track.lastU32 >= 10000u && sampleVal >= 1u && sampleVal <= 2u);
        if (tinyFlagReset ||
            (sampleVal > track.lastU32 && track.lastU32 >= 100u && IsWildHpStepJump(track.lastU32, sampleVal))) {
            track.eliminated = true;
            return;
        }
        if (sampleVal < track.lastU32) {
            if (track.decreaseCount < 0xFFFFu) {
                ++track.decreaseCount;
            }
            if (sampleVal < track.minU32) {
                track.minU32 = sampleVal;
            }
        } else if (sampleVal > track.lastU32) {
            if (track.increaseCount < 0xFFFFu) {
                ++track.increaseCount;
            }
            if (sampleVal > track.maxU32) {
                track.maxU32 = sampleVal;
            }
        }
        track.lastU32 = sampleVal;
        return;
    }

    if (track.detectedType == ScanValueType::Float64) {
        if (allowEncryptedChanges) {
            uint64_t prevBits = 0, newBits = 0;
            std::memcpy(&prevBits, &track.lastF64, sizeof(prevBits));
            std::memcpy(&newBits, &newF64, sizeof(newBits));
            if (newBits != prevBits) {
                if (track.decreaseCount < 0xFFFFu) {
                    ++track.decreaseCount;
                }
                track.lastU32 = newU32;
                track.lastF32 = newF32;
                track.lastF64 = newF64;
            }
            return;
        }
        const double maxAllowedD = std::max(track.initialF64 * 2.0 + 500.0, track.initialF64 + 1000.0);
        if (!std::isfinite(newF64) || newF64 < -1.0 || newF64 > maxAllowedD) {
            track.eliminated = true;
            return;
        }
        if (newF64 > track.lastF64 + 0.5 && track.lastF64 >= 100.0 &&
            IsWildHpStepJump(static_cast<uint64_t>(track.lastF64), static_cast<uint64_t>(newF64))) {
            track.eliminated = true;
            return;
        }
        const double epsD = (track.initialF64 <= 2.0) ? 0.0005 : 0.05;
        if (newF64 + epsD < track.lastF64) {
            if (track.decreaseCount < 0xFFFFu) {
                ++track.decreaseCount;
            }
            if (newF64 < track.minF64) {
                track.minF64 = newF64;
            }
        } else if (newF64 > track.lastF64 + epsD) {
            if (track.increaseCount < 0xFFFFu) {
                ++track.increaseCount;
            }
            if (newF64 > track.maxF64) {
                track.maxF64 = newF64;
            }
        }
        track.lastF64 = newF64;
        return;
    }

    if (allowEncryptedChanges) {
        if (newU32 != track.lastU32) {
            if (track.decreaseCount < 0xFFFFu) {
                ++track.decreaseCount;
            }
            if (newU32 < track.minU32) {
                track.minU32 = newU32;
            }
            if (newU32 > track.maxU32) {
                track.maxU32 = newU32;
            }
        }
        track.lastU32 = newU32;
        track.lastF32 = newF32;
        return;
    }

    const float maxAllowedF = std::max(track.initialF32 * 2.0f + 500.0f, track.initialF32 + 1000.0f);
    if (!std::isfinite(newF32) || newF32 < -1.0f || newF32 > maxAllowedF) {
        track.eliminated = true;
        return;
    }
    if (newF32 > track.lastF32 + 0.5f && track.lastF32 >= 100.0f &&
        IsWildHpStepJump(static_cast<uint64_t>(track.lastF32), static_cast<uint64_t>(newF32))) {
        track.eliminated = true;
        return;
    }
    const float eps = (track.initialF32 <= 2.0f) ? 0.0005f : 0.05f;
    if (newF32 + eps < track.lastF32) {
        if (track.decreaseCount < 0xFFFFu) {
            ++track.decreaseCount;
        }
        if (newF32 < track.minF32) {
            track.minF32 = newF32;
        }
    } else if (newF32 > track.lastF32 + eps) {
        if (track.increaseCount < 0xFFFFu) {
            ++track.increaseCount;
        }
        if (newF32 > track.maxF32) {
            track.maxF32 = newF32;
        }
    }
    track.lastF32 = newF32;
}

inline uint64_t FindUnchangedSiblingMaxHp(const std::vector<AutoHpTrack>& sortedTracks,
                                          const AutoHpTrack& target,
                                          uint64_t maxByteDistance = 128) noexcept {
    if (sortedTracks.empty()) {
        return 0;
    }
    const size_t valBytes = (target.detectedType == ScanValueType::UInt16)
        ? 2u
        : ((target.detectedType == ScanValueType::Float64) ? 8u : 4u);
    const uint64_t lowAddr = (target.address > maxByteDistance) ? (target.address - maxByteDistance) : 0;
    const uint64_t highAddr = target.address + maxByteDistance;
    auto it = std::lower_bound(
        sortedTracks.begin(),
        sortedTracks.end(),
        lowAddr,
        [](const AutoHpTrack& item, uint64_t addr) { return item.address < addr; });

    uint64_t bestAddr = 0;
    uint64_t bestDist = maxByteDistance + 1;
    for (; it != sortedTracks.end() && it->address <= highAddr; ++it) {
        if ((it->address + valBytes > target.address && it->address < target.address + valBytes) ||
            it->eliminated ||
            it->decreaseCount != 0 ||
            it->increaseCount != 0 ||
            it->detectedType != target.detectedType) {
            continue;
        }
        if (target.detectedType == ScanValueType::UInt32 || target.detectedType == ScanValueType::UInt16) {
            if (it->initialU32 < target.initialU32 ||
                static_cast<uint64_t>(it->initialU32) > static_cast<uint64_t>(target.initialU32) * 4ULL + 1000ULL) {
                continue;
            }
        } else if (target.detectedType == ScanValueType::Float64) {
            if (it->initialF64 + 0.5 < target.initialF64 ||
                it->initialF64 > target.initialF64 * 4.0 + 1000.0) {
                continue;
            }
        } else {
            if (it->initialF32 + 0.5f < target.initialF32 ||
                it->initialF32 > target.initialF32 * 4.0f + 1000.0f) {
                continue;
            }
        }
        const uint64_t dist = (it->address > target.address)
            ? (it->address - target.address)
            : (target.address - it->address);
        if (dist <= maxByteDistance && dist < bestDist) {
            bestDist = dist;
            bestAddr = it->address;
        }
    }
    return bestAddr;
}

inline std::vector<AutoHpScoredCandidate> RankAutoHpTracks(const std::vector<AutoHpTrack>& sortedTracks,
                                                           size_t maxResults = 16,
                                                           bool allowAnyChange = false) {
    const std::vector<AutoHpTrack>* orderedPtr = &sortedTracks;
    std::vector<AutoHpTrack> sortedCopy;
    if (!std::is_sorted(sortedTracks.begin(), sortedTracks.end(),
                        [](const AutoHpTrack& a, const AutoHpTrack& b) { return a.address < b.address; })) {
        sortedCopy = sortedTracks;
        std::sort(sortedCopy.begin(), sortedCopy.end(),
                  [](const AutoHpTrack& a, const AutoHpTrack& b) { return a.address < b.address; });
        orderedPtr = &sortedCopy;
    }
    const auto& orderedTracks = *orderedPtr;

    std::vector<AutoHpScoredCandidate> ranked;
    for (const auto& t : orderedTracks) {
        if (t.eliminated || (t.decreaseCount == 0 && t.increaseCount == 0)) {
            continue;
        }

        const bool isIntType =
            (t.detectedType == ScanValueType::UInt32 || t.detectedType == ScanValueType::UInt16);
        const bool isF64Type = (t.detectedType == ScanValueType::Float64);
        const double epsD = (t.initialF64 <= 2.0) ? 0.0005 : 0.05;
        const float epsF = (t.initialF32 <= 2.0f) ? 0.0005f : 0.05f;
        const bool droppedBelowInitial = allowAnyChange
            ? (t.decreaseCount > 0)
            : (isIntType
                ? (t.minU32 < t.initialU32)
                : (isF64Type ? (t.minF64 + epsD < t.initialF64) : (t.minF32 + epsF < t.initialF32)));
        const bool nonZeroMin = isIntType
            ? (t.minU32 > 0u)
            : (isF64Type ? (t.minF64 > (t.initialF64 <= 2.0 ? 0.001 : 0.5))
                         : (t.minF32 > (t.initialF32 <= 2.0f ? 0.001f : 0.5f)));
        const bool droppedToTiny = !allowAnyChange && (isIntType
            ? (t.initialU32 >= 100u && t.lastU32 < std::max<uint32_t>(10u, t.initialU32 / 20u))
            : (isF64Type
                ? (t.initialF64 >= 100.0 && t.lastF64 < std::max(10.0, t.initialF64 * 0.05))
                : (t.initialF32 >= 100.0f && t.lastF32 < std::max(10.0f, t.initialF32 * 0.05f))));
        const bool cappedAtInitial = allowAnyChange || (isIntType
            ? (t.maxU32 <= t.initialU32)
            : (isF64Type ? (t.maxF64 <= t.initialF64 + epsD) : (t.maxF32 <= t.initialF32 + epsF)));

        int score = 0;
        if (droppedBelowInitial) {
            score += 350;
            const bool tinyDropJitter = !allowAnyChange && (isIntType
                ? ((t.initialU32 >= 200u) && (t.initialU32 - t.minU32) < 5u)
                : (isF64Type
                    ? ((t.initialF64 >= 200.0) && (t.initialF64 - t.minF64) < 5.0)
                    : ((t.initialF32 >= 200.0f) && (t.initialF32 - t.minF32) < 5.0f)));
            if (tinyDropJitter) {
                score -= 180;
            }
            if (nonZeroMin) {
                score += 80;
            }
            if (droppedToTiny) {
                score -= nonZeroMin ? 150 : 600;
            }
        }
        score += std::min<int>(t.decreaseCount, 4) * 40;
        if (allowAnyChange) {
            if (t.decreaseCount >= 2u && t.decreaseCount <= 8u) {
                score += 350;
            } else if (t.decreaseCount >= 15u) {
                score -= 500;
            }
        } else {
            if (t.decreaseCount > 0 && t.increaseCount > 0) {
                score += 300;
                if (cappedAtInitial) {
                    score += 100;
                }
            } else if (t.increaseCount > 0) {
                score += 120 + std::min<int>(t.increaseCount, 3) * 20;
            }
        }

        const uint64_t siblingAddr = FindUnchangedSiblingMaxHp(orderedTracks, t, 128);
        if (siblingAddr != 0) {
            const uint64_t dist = (siblingAddr > t.address) ? (siblingAddr - t.address) : (t.address - siblingAddr);
            score += (dist <= 16) ? 410 : 350;
        }
        if (!t.isModuleStatic) {
            score += 25;
        }
        if ((t.address & 0x3ULL) == 0ULL) {
            score += 60;
            if (t.detectedType == ScanValueType::UInt32 || t.detectedType == ScanValueType::Float32) {
                score += 120;
            }
        } else if ((t.address & 0x1ULL) != 0ULL) {
            score -= 300;
        }
        if (t.detectedType == ScanValueType::UInt16) {
            if (t.initialU32 >= 100u) {
                score -= 350;
            }
            if (siblingAddr == 0) {
                score -= 280;
            }
        }
        if (!allowAnyChange && !cappedAtInitial) {
            const bool slightRegenAbove = isIntType
                ? (t.maxU32 <= t.initialU32 + std::max(t.initialU32 / 100u, 10u))
                : (isF64Type
                    ? (t.maxF64 <= t.initialF64 + std::max(t.initialF64 * 0.01, 10.0))
                    : (t.maxF32 <= t.initialF32 + std::max(t.initialF32 * 0.01f, 10.0f)));
            score -= slightRegenAbove ? 80 : 400;
            const bool roseFarAbove = isIntType
                ? (t.maxU32 > t.initialU32 + std::max(t.initialU32 / 10u, 50u))
                : (isF64Type
                    ? (t.maxF64 > t.initialF64 + std::max(t.initialF64 * 0.10, 50.0))
                    : (t.maxF32 > t.initialF32 + std::max(t.initialF32 * 0.10f, 50.0f)));
            if (roseFarAbove) {
                score -= 450;
            }
        }
        const uint32_t totalFlips =
            static_cast<uint32_t>(t.decreaseCount) + static_cast<uint32_t>(t.increaseCount);
        const uint32_t oscillatingPairs = std::min<uint32_t>(t.decreaseCount, t.increaseCount);
        if ((siblingAddr == 0 && oscillatingPairs >= 5u && totalFlips >= 15u) || totalFlips >= 80u) {
            score -= 500;
        }

        AutoHpScoredCandidate item{};
        item.track = t;
        item.siblingMaxHpAddress = siblingAddr;
        item.score = score;
        ranked.push_back(item);
    }

    std::sort(ranked.begin(), ranked.end(), [](const AutoHpScoredCandidate& a, const AutoHpScoredCandidate& b) {
        if (a.score != b.score) {
            return a.score > b.score;
        }
        if ((a.siblingMaxHpAddress != 0) != (b.siblingMaxHpAddress != 0)) {
            return a.siblingMaxHpAddress != 0;
        }
        return a.track.address < b.track.address;
    });

    if (ranked.size() > maxResults) {
        ranked.resize(maxResults);
    }
    return ranked;
}

inline bool IsSignificantAutoHpDrop(const AutoHpTrack& track) noexcept {
    const bool isIntType =
        (track.detectedType == ScanValueType::UInt32 || track.detectedType == ScanValueType::UInt16);
    const bool isF64Type = (track.detectedType == ScanValueType::Float64);
    if (isIntType) {
        if (track.initialU32 == 0u) {
            return true;
        }
        if (track.initialU32 <= track.minU32) {
            return false;
        }
        const uint32_t diff = track.initialU32 - track.minU32;
        const uint32_t minDrop = (track.initialU32 < 200u)
            ? std::max<uint32_t>(1u, track.initialU32 / 25u)
            : std::min<uint32_t>(std::max<uint32_t>(track.initialU32 / 1000u, 8u), 12u);
        return diff >= minDrop;
    }

    const double initV = isF64Type ? track.initialF64 : static_cast<double>(track.initialF32);
    const double minV  = isF64Type ? track.minF64     : static_cast<double>(track.minF32);
    if (initV <= 0.0) {
        return true;
    }
    if (initV <= minV) {
        return false;
    }
    const double diff = initV - minV;
    if (initV <= 2.0) {
        return diff >= 0.005;
    }
    if (initV < 200.0) {
        return diff >= std::max(0.5, initV / 25.0);
    }
    return diff >= std::min(std::max(initV * 0.001, 8.0), 12.0);
}

inline bool ShouldAutoLockHpCandidate(const AutoHpScoredCandidate& item) noexcept {
    const uint32_t totalFlips =
        static_cast<uint32_t>(item.track.decreaseCount) + static_cast<uint32_t>(item.track.increaseCount);
    const bool oddUnaligned = ((item.track.address & 0x1ULL) != 0ULL) && item.siblingMaxHpAddress == 0;
    const bool u16NoSibling = (item.track.detectedType == ScanValueType::UInt16 && item.siblingMaxHpAddress == 0);
    const bool isIntType =
        (item.track.detectedType == ScanValueType::UInt32 || item.track.detectedType == ScanValueType::UInt16);
    const bool isF64Type = (item.track.detectedType == ScanValueType::Float64);
    const bool droppedToTiny = isIntType
        ? (item.track.initialU32 >= 100u &&
           item.track.lastU32 < std::max<uint32_t>(10u, item.track.initialU32 / 20u))
        : (isF64Type
            ? (item.track.initialF64 >= 100.0 &&
               item.track.lastF64 < std::max(10.0, item.track.initialF64 * 0.05))
            : (item.track.initialF32 >= 100.0f &&
               item.track.lastF32 < std::max(10.0f, item.track.initialF32 * 0.05f)));
    const bool exceededMaxHp = isIntType
        ? (item.track.maxU32 > item.track.initialU32 + std::max<uint32_t>(item.track.initialU32 / 50u, 25u))
        : (isF64Type
            ? (item.track.maxF64 > item.track.initialF64 + std::max(item.track.initialF64 * 0.02, 25.0))
            : (item.track.maxF32 > item.track.initialF32 + std::max(item.track.initialF32 * 0.02f, 25.0f)));
    const bool roseFarAbove = isIntType
        ? (item.track.maxU32 > item.track.initialU32 + std::max(item.track.initialU32 / 10u, 50u))
        : (isF64Type
            ? (item.track.maxF64 > item.track.initialF64 + std::max(item.track.initialF64 * 0.10, 50.0))
            : (item.track.maxF32 > item.track.initialF32 + std::max(item.track.initialF32 * 0.10f, 50.0f)));
    const bool droppedSignificant = IsSignificantAutoHpDrop(item.track);
    // Kardeş MaxHP yoksa tek basina asagi sayan sayaclara (decreaseCount>=2, increaseCount==0) asla erken kilitlenme;
    // gercek HP'de ya kardes MaxHP, ya yenilenme (increaseCount>0), ya da XY/MaxHP komsuluk kaniti (+820 skor) bulunur
    const bool enoughDrops = (item.siblingMaxHpAddress != 0)
        ? (item.track.decreaseCount >= 1 && !exceededMaxHp)
        : ((item.track.decreaseCount >= 1 && item.track.increaseCount >= 1 && !exceededMaxHp) ||
           (item.track.decreaseCount >= 2 && item.score >= 820));
    const int minScoreReq = (item.siblingMaxHpAddress != 0) ? 430 : 620;
    return !item.track.eliminated &&
           !droppedToTiny &&
           !oddUnaligned &&
           !u16NoSibling &&
           !roseFarAbove &&
           droppedSignificant &&
           item.track.increaseCount <= (item.track.decreaseCount * 5u + 8u) &&
           totalFlips < 16u &&
           enoughDrops &&
           (item.track.decreaseCount >= 2 || item.track.increaseCount > 0 || item.siblingMaxHpAddress != 0) &&
           item.score >= minScoreReq;
}

inline bool ShouldCommitAutoHpFallback(const AutoHpScoredCandidate& item) noexcept {
    const uint32_t totalFlips =
        static_cast<uint32_t>(item.track.decreaseCount) + static_cast<uint32_t>(item.track.increaseCount);
    const bool aligned32 = ((item.track.address & 0x3ULL) == 0ULL) &&
                           (item.track.detectedType != ScanValueType::UInt16);
    const bool isIntType =
        (item.track.detectedType == ScanValueType::UInt32 || item.track.detectedType == ScanValueType::UInt16);
    const bool isF64Type = (item.track.detectedType == ScanValueType::Float64);
    const bool droppedToTiny = isIntType
        ? (item.track.initialU32 >= 100u &&
           item.track.lastU32 < std::max<uint32_t>(10u, item.track.initialU32 / 20u))
        : (isF64Type
            ? (item.track.initialF64 >= 100.0 &&
               item.track.lastF64 < std::max(10.0, item.track.initialF64 * 0.05))
            : (item.track.initialF32 >= 100.0f &&
               item.track.lastF32 < std::max(10.0f, item.track.initialF32 * 0.05f)));
    const bool roseFarAbove = isIntType
        ? (item.track.maxU32 > item.track.initialU32 + std::max(item.track.initialU32 / 10u, 50u))
        : (isF64Type
            ? (item.track.maxF64 > item.track.initialF64 + std::max(item.track.initialF64 * 0.10, 50.0))
            : (item.track.maxF32 > item.track.initialF32 + std::max(item.track.initialF32 * 0.10f, 50.0f)));
    const bool droppedSignificant = IsSignificantAutoHpDrop(item.track);
    // Kardeş MaxHP veya yenilenme yokken surekli asagi sayan zamanlayicilari (decreaseCount >= 8, increaseCount == 0)
    // veya toplam dususu < %1 olan ufak arka plan titremelerini ele; gercek 1..7 mob vurusunu koru!
    const bool looksLikeDownCounter =
        (item.siblingMaxHpAddress == 0 && item.track.increaseCount == 0 && item.track.decreaseCount >= 8u);
    const bool multiTickTinyJitter = isIntType &&
        (item.siblingMaxHpAddress == 0 && item.track.increaseCount == 0 && item.track.decreaseCount >= 2u &&
         item.track.initialU32 >= 200u &&
         (item.track.initialU32 - item.track.minU32) < std::max<uint32_t>(item.track.initialU32 / 100u, 15u));
    return !item.track.eliminated &&
           !droppedToTiny &&
           aligned32 &&
           !roseFarAbove &&
           !looksLikeDownCounter &&
           !multiTickTinyJitter &&
           item.track.decreaseCount >= 1 &&
           item.track.increaseCount <= (item.track.decreaseCount * 6u + 10u) &&
           droppedSignificant &&
           totalFlips < 36u &&
           item.score >= 480;
}

struct StepWatchStats {
    size_t total = 0;
    size_t droppedCount = 0;
    size_t recoveredCount = 0;
    size_t eliminatedCount = 0;
};

inline bool IsTrackDroppedBelowInitial(const AutoHpTrack& t, bool allowAnyChange = false) noexcept {
    if (t.eliminated || t.decreaseCount == 0) {
        return false;
    }
    if (allowAnyChange) {
        return true;
    }
    if (t.detectedType == ScanValueType::UInt32 || t.detectedType == ScanValueType::UInt16) {
        return t.minU32 < t.initialU32;
    }
    if (t.detectedType == ScanValueType::Float64) {
        const double epsD = (t.initialF64 <= 2.0) ? 0.0005 : 0.05;
        return t.minF64 + epsD < t.initialF64;
    }
    const float epsF = (t.initialF32 <= 2.0f) ? 0.0005f : 0.05f;
    return t.minF32 + epsF < t.initialF32;
}

inline StepWatchStats ComputeStepWatchStats(const std::vector<AutoHpTrack>& tracks,
                                            bool allowAnyChange = false) noexcept {
    StepWatchStats st{};
    st.total = tracks.size();
    for (const auto& t : tracks) {
        if (t.eliminated) {
            ++st.eliminatedCount;
            continue;
        }
        if (IsTrackDroppedBelowInitial(t, allowAnyChange)) {
            ++st.droppedCount;
            if (t.increaseCount > 0) {
                ++st.recoveredCount;
            }
        }
    }
    return st;
}

inline std::vector<ScanCandidate> FilterAndRankStepWatchTracks(const std::vector<AutoHpTrack>& sortedTracks,
                                                               size_t maxResults = 500,
                                                               bool allowAnyChange = false) {
    std::vector<ScanCandidate> out;
    if (sortedTracks.empty()) {
        return out;
    }

    // Tam liste uzerinde puanla ki degismeyen kardes MaxHP (+410) bulunabilsin,
    // ardindan yalnizca gercekten dusmus olanlari al.
    auto ranked = RankAutoHpTracks(sortedTracks, std::max<size_t>(maxResults * 4u, 2000u), allowAnyChange);
    out.reserve(std::min(ranked.size(), maxResults));
    for (const auto& item : ranked) {
        if (!IsTrackDroppedBelowInitial(item.track, allowAnyChange)) {
            continue;
        }
        ScanCandidate c{};
        c.address = item.track.address;
        c.rawUInt32 = item.track.lastU32;
        c.rawFloat = item.track.lastF32;
        c.rawDouble = item.track.lastF64;
        c.isModuleStatic = item.track.isModuleStatic;
        c.moduleRva = item.track.moduleRva;
        c.detectedType = item.track.detectedType;
        out.push_back(c);
        if (out.size() >= maxResults) {
            break;
        }
    }
    return out;
}

inline bool SaveSettingsIni(const std::string& filePath, const BotSettings& settings) {
    std::ofstream out(Metin2::PathFromUtf8(filePath), std::ios::out | std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }

    auto b = [](bool v) { return v ? 1 : 0; };
    out << "# M2Bot Kullanici Ayarlari (Otomatik Kayit)\n\n"
        << "[Automation]\n"
        << "AutoFarm=" << b(settings.autoFarm) << "\n"
        << "AutoPot=" << b(settings.autoPot) << "\n"
        << "AutoManaPot=" << b(settings.autoManaPot) << "\n"
        << "AutoAttack=" << b(settings.autoAttack) << "\n"
        << "AutoPickup=" << b(settings.autoPickup) << "\n"
        << "AutoSkill=" << b(settings.autoSkill) << "\n"
        << "MobPull=" << b(settings.mobPull) << "\n"
        << "AttackWithoutTarget=" << b(settings.attackWithoutTarget) << "\n"
        << "LockTargetVID=" << b(settings.lockTargetVID) << "\n"
        << "InputMethod=" << static_cast<int>(settings.inputMethod) << "\n\n"
        << "[Targets]\n"
        << "TargetMonsters=" << b(settings.targetMonsters) << "\n"
        << "TargetMetins=" << b(settings.targetMetins) << "\n"
        << "TargetBosses=" << b(settings.targetBosses) << "\n"
        << "ExcludeMetinFromPull=" << b(settings.excludeMetinFromPull) << "\n"
        << "AoeMultiTarget=" << b(settings.aoeMultiTarget) << "\n"
        << "MoveToPriorityTarget=" << b(settings.moveToPriorityTarget) << "\n"
        << "TargetPriority=" << static_cast<int>(settings.targetPriority) << "\n\n"
        << "[PotionsAndRecovery]\n"
        << "PotThreshold=" << settings.potThreshold << "\n"
        << "ManaThreshold=" << settings.manaThreshold << "\n"
        << "StopAttackWhenOutOfPots=" << b(settings.stopAttackWhenOutOfPots) << "\n"
        << "MaxPotRetriesWithoutHeal=" << settings.maxPotRetriesWithoutHeal << "\n"
        << "AutoRespawn=" << b(settings.autoRespawn) << "\n"
        << "RespawnKeyIndex=" << settings.respawnKeyIndex << "\n"
        << "RespawnDelayMs=" << settings.respawnDelayMs << "\n"
        << "RespawnRetryMs=" << settings.respawnRetryMs << "\n"
        << "ResumeAttackHpThreshold=" << settings.resumeAttackHpThreshold << "\n\n"
        << "[MovementAndRadar]\n"
        << "AttackSpeedBoost=" << b(settings.attackSpeedBoost) << "\n"
        << "AttackSpeedValue=" << settings.attackSpeedValue << "\n"
        << "AttackSpeedBaseline=" << settings.attackSpeedBaseline << "\n"
        << "Wallhack=" << b(settings.wallhack) << "\n"
        << "ClickMapToTeleport=" << b(settings.clickMapToTeleport) << "\n"
        << "MapRadarRange=" << settings.mapRadarRange << "\n"
        << "PullDistance=" << settings.pullDistance << "\n"
        << "PullOffsetX=" << settings.pullOffsetX << "\n"
        << "PullOffsetY=" << settings.pullOffsetY << "\n"
        << "AoeAttackRadius=" << settings.aoeAttackRadius << "\n"
        << "MeleeApproachRange=" << settings.meleeApproachRange << "\n"
        << "TeleportStepSize=" << settings.teleportStepSize << "\n"
        << "MaxPullPerTick=" << settings.maxPullPerTick << "\n\n"
        << "[TimersAndKeys]\n"
        << "PotCooldownMs=" << settings.potCooldownMs << "\n"
        << "ManaPotCooldownMs=" << settings.manaPotCooldownMs << "\n"
        << "AttackCooldownMs=" << settings.attackCooldownMs << "\n"
        << "PickupCooldownMs=" << settings.pickupCooldownMs << "\n"
        << "PullIntervalMs=" << settings.pullIntervalMs << "\n"
        << "ScanIntervalMs=" << settings.scanIntervalMs << "\n"
        << "PotKeyIndex=" << settings.potKeyIndex << "\n"
        << "ManaPotKeyIndex=" << settings.manaPotKeyIndex << "\n"
        << "AttackKeyIndex=" << settings.attackKeyIndex << "\n"
        << "PickupKeyIndex=" << settings.pickupKeyIndex << "\n\n"
        << "[Skills]\n";

    for (size_t i = 0; i < settings.skillSlots.size(); ++i) {
        const auto& sl = settings.skillSlots[i];
        out << "Skill" << (i + 1) << "Enabled=" << b(sl.enabled) << "\n"
            << "Skill" << (i + 1) << "KeyIndex=" << sl.keyIndex << "\n"
            << "Skill" << (i + 1) << "CooldownMs=" << sl.cooldownMs << "\n";
    }

    std::string sanitizedMsg = settings.chatMessage;
    std::replace(sanitizedMsg.begin(), sanitizedMsg.end(), '\r', ' ');
    std::replace(sanitizedMsg.begin(), sanitizedMsg.end(), '\n', ' ');
    out << "\n[ChatMacro]\n"
        << "AutoChat=" << b(settings.autoChat) << "\n"
        << "ChatIntervalMs=" << settings.chatIntervalMs << "\n"
        << "ChatMessage=" << sanitizedMsg << "\n";

    return out.good();
}

inline bool LoadSettingsIni(const std::string& filePath, BotSettings& settings, std::string* outError = nullptr) {
    std::ifstream in(Metin2::PathFromUtf8(filePath), std::ios::in);
    if (!in.is_open()) {
        if (outError) *outError = "Ayar dosyasi acilamadi: " + filePath;
        return false;
    }

    BotSettings loaded{};
    std::string line;
    auto parseBool = [](const std::string& v) {
        return (v == "1" || v == "true" || v == "TRUE" || v == "True");
    };
    auto parseFloat = [](const std::string& v, float& dst, float minV, float maxV) {
        char* endPtr = nullptr;
        const float parsed = std::strtof(v.c_str(), &endPtr);
        if (endPtr != v.c_str() && std::isfinite(parsed)) {
            dst = std::clamp(parsed, minV, maxV);
        }
    };
    auto parseInt = [](const std::string& v, int& dst, int minV, int maxV) {
        char* endPtr = nullptr;
        const long parsed = std::strtol(v.c_str(), &endPtr, 10);
        if (endPtr != v.c_str()) {
            dst = std::clamp(static_cast<int>(parsed), minV, maxV);
        }
    };
    auto parseU32 = [](const std::string& v, uint32_t& dst, uint32_t minV, uint32_t maxV) {
        size_t parsed = 0;
        if (Metin2::ParseDecSize(v, parsed)) {
            dst = static_cast<uint32_t>(std::clamp<size_t>(parsed, minV, maxV));
        }
    };

    while (std::getline(in, line)) {
        std::string trimmed = Metin2::TrimCopy(line);
        if (trimmed.empty() || trimmed[0] == '#' || trimmed[0] == ';' || trimmed[0] == '[') {
            continue;
        }
        const size_t eqPos = trimmed.find('=');
        if (eqPos == std::string::npos) {
            continue;
        }
        const std::string key = Metin2::TrimCopy(std::string_view(trimmed).substr(0, eqPos));
        const std::string val = Metin2::TrimCopy(std::string_view(trimmed).substr(eqPos + 1));

        if (key == "AutoFarm") loaded.autoFarm = parseBool(val);
        else if (key == "AutoPot") loaded.autoPot = parseBool(val);
        else if (key == "AutoManaPot") loaded.autoManaPot = parseBool(val);
        else if (key == "AutoAttack") loaded.autoAttack = parseBool(val);
        else if (key == "AutoPickup") loaded.autoPickup = parseBool(val);
        else if (key == "AutoSkill") loaded.autoSkill = parseBool(val);
        else if (key == "MobPull") loaded.mobPull = parseBool(val);
        else if (key == "AttackWithoutTarget") loaded.attackWithoutTarget = parseBool(val);
        else if (key == "LockTargetVID") loaded.lockTargetVID = parseBool(val);
        else if (key == "InputMethod") {
            int im = 0;
            parseInt(val, im, 0, 1);
            loaded.inputMethod = static_cast<InputMethod>(im);
        } else if (key == "TargetMonsters") loaded.targetMonsters = parseBool(val);
        else if (key == "TargetMetins") loaded.targetMetins = parseBool(val);
        else if (key == "TargetBosses") loaded.targetBosses = parseBool(val);
        else if (key == "ExcludeMetinFromPull") loaded.excludeMetinFromPull = parseBool(val);
        else if (key == "AoeMultiTarget") loaded.aoeMultiTarget = parseBool(val);
        else if (key == "MoveToPriorityTarget") loaded.moveToPriorityTarget = parseBool(val);
        else if (key == "TargetPriority") {
            int tp = 0;
            parseInt(val, tp, 0, 3);
            loaded.targetPriority = static_cast<TargetPriority>(tp);
        } else if (key == "PotThreshold") parseFloat(val, loaded.potThreshold, 1.0f, 99.0f);
        else if (key == "ManaThreshold") parseFloat(val, loaded.manaThreshold, 1.0f, 99.0f);
        else if (key == "StopAttackWhenOutOfPots") loaded.stopAttackWhenOutOfPots = parseBool(val);
        else if (key == "MaxPotRetriesWithoutHeal") parseInt(val, loaded.maxPotRetriesWithoutHeal, 1, 20);
        else if (key == "AutoRespawn") loaded.autoRespawn = parseBool(val);
        else if (key == "RespawnKeyIndex") parseInt(val, loaded.respawnKeyIndex, 0, 32);
        else if (key == "RespawnDelayMs") parseU32(val, loaded.respawnDelayMs, 200u, 30000u);
        else if (key == "RespawnRetryMs") parseU32(val, loaded.respawnRetryMs, 500u, 30000u);
        else if (key == "ResumeAttackHpThreshold") parseFloat(val, loaded.resumeAttackHpThreshold, 5.0f, 99.0f);
        else if (key == "AttackSpeedBoost") loaded.attackSpeedBoost = parseBool(val);
        else if (key == "AttackSpeedValue") parseFloat(val, loaded.attackSpeedValue, 0.5f, 10.0f);
        else if (key == "AttackSpeedBaseline") parseFloat(val, loaded.attackSpeedBaseline, 0.2f, 5.0f);
        else if (key == "Wallhack") loaded.wallhack = parseBool(val);
        else if (key == "ClickMapToTeleport") loaded.clickMapToTeleport = parseBool(val);
        else if (key == "MapRadarRange") parseFloat(val, loaded.mapRadarRange, 500.0f, 20000.0f);
        else if (key == "PullDistance") parseFloat(val, loaded.pullDistance, 100.0f, 15000.0f);
        else if (key == "PullOffsetX") parseFloat(val, loaded.pullOffsetX, -500.0f, 500.0f);
        else if (key == "PullOffsetY") parseFloat(val, loaded.pullOffsetY, -500.0f, 500.0f);
        else if (key == "AoeAttackRadius") parseFloat(val, loaded.aoeAttackRadius, 50.0f, 3000.0f);
        else if (key == "MeleeApproachRange") parseFloat(val, loaded.meleeApproachRange, 30.0f, 1500.0f);
        else if (key == "TeleportStepSize") parseFloat(val, loaded.teleportStepSize, 50.0f, 2500.0f);
        else if (key == "MaxPullPerTick") parseInt(val, loaded.maxPullPerTick, 1, 256);
        else if (key == "PotCooldownMs") parseU32(val, loaded.potCooldownMs, 50u, 60000u);
        else if (key == "ManaPotCooldownMs") parseU32(val, loaded.manaPotCooldownMs, 50u, 60000u);
        else if (key == "AttackCooldownMs") parseU32(val, loaded.attackCooldownMs, 20u, 10000u);
        else if (key == "PickupCooldownMs") parseU32(val, loaded.pickupCooldownMs, 20u, 10000u);
        else if (key == "PullIntervalMs") parseU32(val, loaded.pullIntervalMs, 20u, 10000u);
        else if (key == "ScanIntervalMs") parseU32(val, loaded.scanIntervalMs, 10u, 2000u);
        else if (key == "PotKeyIndex") parseInt(val, loaded.potKeyIndex, 0, 32);
        else if (key == "ManaPotKeyIndex") parseInt(val, loaded.manaPotKeyIndex, 0, 32);
        else if (key == "AttackKeyIndex") parseInt(val, loaded.attackKeyIndex, 0, 32);
        else if (key == "PickupKeyIndex") parseInt(val, loaded.pickupKeyIndex, 0, 32);
        else if (key == "AutoChat") loaded.autoChat = parseBool(val);
        else if (key == "ChatIntervalMs") parseU32(val, loaded.chatIntervalMs, 1000u, 600000u);
        else if (key == "ChatMessage") {
            if (!val.empty()) {
                loaded.chatMessage = val;
            }
        } else {
            for (size_t i = 0; i < loaded.skillSlots.size(); ++i) {
                const std::string pfx = "Skill" + std::to_string(i + 1);
                if (key == pfx + "Enabled") loaded.skillSlots[i].enabled = parseBool(val);
                else if (key == pfx + "KeyIndex") parseInt(val, loaded.skillSlots[i].keyIndex, 0, 32);
                else if (key == pfx + "CooldownMs") parseU32(val, loaded.skillSlots[i].cooldownMs, 100u, 600000u);
            }
        }
    }

    settings = std::move(loaded);
    return true;
}

} // namespace M2BotLogic
