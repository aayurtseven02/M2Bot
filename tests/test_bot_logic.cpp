#include "../Bot/Bot/BotLogic.h"
#include "../Bot/Bot/Offsets.h"
#include "../Bot/Bot/Version.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <limits>
#include <string>
#include <vector>

namespace {

void TestHexAndChainParsing() {
    uint64_t val = 0;
    assert(Metin2::ParseHexUint64("0x1A2B3C", val) && val == 0x1A2B3CULL);
    assert(Metin2::ParseHexUint64("  0XdeadBEEF ", val) && val == 0xDEADBEEFULL);
    assert(Metin2::ParseHexUint64("ff00", val) && val == 0xFF00ULL);
    assert(Metin2::ParseHexUint64("0", val) && val == 0ULL);
    assert(!Metin2::ParseHexUint64("", val));
    assert(!Metin2::ParseHexUint64("0x", val));
    assert(!Metin2::ParseHexUint64("0x12G4", val));

    std::vector<uint64_t> chain;
    assert(Metin2::ParsePointerChain("", chain) && chain.empty());
    assert(Metin2::ParsePointerChain("0x10, 0x24, 8", chain));
    assert(chain.size() == 3 && chain[0] == 0x10 && chain[1] == 0x24 && chain[2] == 0x8);
    assert(Metin2::FormatPointerChain(chain) == "0x10, 0x24, 0x8");
    assert(!Metin2::ParsePointerChain("0x10, xyz", chain));
}

void TestOffsetsIniRoundTripAndValidation() {
    Metin2::OffsetConfig cfg;
    assert(!cfg.IsConfigured());
    assert(!cfg.HasPlayerOffsets());
    assert(!cfg.HasEntityOffsets());

    cfg.processName = "custom_client.bin";
    cfg.localPlayer = 0x123456;
    cfg.playerChain = { 0x10, 0x4 };
    cfg.entityListBase = 0x654321;
    cfg.targetVIDOffset = 0x777777;
    cfg.targetVIDChain = { 0x18 };
    cfg.offHP = 0x100;
    cfg.offMaxHP = 0x104;
    cfg.offMP = 0x108;
    cfg.offMaxMP = 0x10C;
    cfg.offVID = 0x200;
    cfg.offPosX = 0x300;
    cfg.offPosY = 0x304;
    cfg.offType = 0x150;
    cfg.offIsDead = 0x160;
    cfg.offAttackSpeed = 0x240;
    cfg.offWallhack = 0x244;
    cfg.filterByType = true;
    cfg.monsterTypeId = 0x0;
    cfg.metinTypeId = 0x2;
    cfg.bossTypeId = 0x3;
    cfg.bossMinMaxHp = 50000;
    cfg.wallhackOnValue = 1;
    cfg.wallhackOffValue = 0;
    cfg.entityCount = 1024;

    assert(cfg.IsConfigured());
    assert(cfg.HasPlayerOffsets());
    assert(cfg.HasManaOffsets());
    assert(cfg.HasEntityOffsets());
    assert(cfg.HasPullOffsets());
    assert(cfg.HasTargetLockOffset());

    const auto tempFile = (std::filesystem::temp_directory_path() / "m2bot_test_offsets.ini").string();
    assert(Metin2::SaveOffsetsIni(tempFile, cfg));

    Metin2::OffsetConfig reloaded;
    std::string err;
    assert(Metin2::LoadOffsetsIni(tempFile, reloaded, &err));
    assert(reloaded.processName == cfg.processName);
    assert(reloaded.localPlayer == cfg.localPlayer);
    assert(reloaded.playerChain == cfg.playerChain);
    assert(reloaded.entityListBase == cfg.entityListBase);
    assert(reloaded.targetVIDOffset == cfg.targetVIDOffset);
    assert(reloaded.targetVIDChain == cfg.targetVIDChain);
    assert(reloaded.offHP == cfg.offHP);
    assert(reloaded.offMaxHP == cfg.offMaxHP);
    assert(reloaded.offMP == cfg.offMP);
    assert(reloaded.offMaxMP == cfg.offMaxMP);
    assert(reloaded.offVID == cfg.offVID);
    assert(reloaded.offPosX == cfg.offPosX);
    assert(reloaded.offPosY == cfg.offPosY);
    assert(reloaded.offType == cfg.offType);
    assert(reloaded.offIsDead == cfg.offIsDead);
    assert(reloaded.offAttackSpeed == cfg.offAttackSpeed);
    assert(reloaded.offWallhack == cfg.offWallhack);
    assert(reloaded.filterByType == cfg.filterByType);
    assert(reloaded.monsterTypeId == cfg.monsterTypeId);
    assert(reloaded.metinTypeId == cfg.metinTypeId);
    assert(reloaded.bossTypeId == cfg.bossTypeId);
    assert(reloaded.bossMinMaxHp == cfg.bossMinMaxHp);
    assert(reloaded.wallhackOnValue == cfg.wallhackOnValue);
    assert(reloaded.wallhackOffValue == cfg.wallhackOffValue);
    assert(reloaded.entityCount == cfg.entityCount);

    std::filesystem::remove(tempFile);

    // Unicode Turkish path (e.g. Masaüstü) round-trip via PathFromUtf8
    const auto unicodeDir = std::filesystem::temp_directory_path() /
        std::filesystem::path(std::u8string(u8"m2bot_Masaüstü_test"));
    std::filesystem::create_directories(unicodeDir);
    const auto u8File = (unicodeDir / "offsets.ini").u8string();
    const std::string utf8FileStr(reinterpret_cast<const char*>(u8File.data()), u8File.size());
    assert(Metin2::SaveOffsetsIni(utf8FileStr, cfg));
    Metin2::OffsetConfig unicodeReloaded;
    assert(Metin2::LoadOffsetsIni(utf8FileStr, unicodeReloaded, &err));
    assert(unicodeReloaded.localPlayer == cfg.localPlayer);
    std::filesystem::remove_all(unicodeDir);

    // Example template file shipped in Bot/Bot/offsets.example.ini must parse cleanly
    Metin2::OffsetConfig exampleCfg;
    std::string exampleErr;
    assert(Metin2::LoadOffsetsIni("Bot/Bot/offsets.example.ini", exampleCfg, &exampleErr));
    assert(exampleCfg.processName == "metin2client.bin");
    assert(exampleCfg.entityCount == 512);
    assert(!exampleCfg.IsConfigured());
}

void TestCooldownAndAutomationRules() {
    M2BotLogic::CooldownTimer timer;
    assert(timer.Ready(0, 500));
    assert(timer.TryConsume(0, 500));
    assert(!timer.TryConsume(100, 500));
    assert(!timer.TryConsume(499, 500));
    assert(timer.TryConsume(500, 500));
    timer.Reset();
    assert(timer.Ready(10, 500));

    M2BotLogic::BotSettings settings;
    M2BotLogic::BotTelemetry telemetry;

    // Dead player (currentHP == 0) must NOT trigger AutoPot
    settings.autoPot = true;
    settings.potThreshold = 50.0f;
    telemetry.playerValid = true;
    telemetry.currentHP = 0;
    telemetry.maxHP = 10000;
    telemetry.hpPercent = M2BotLogic::ComputeHpPercent(telemetry.currentHP, telemetry.maxHP);
    assert(!M2BotLogic::ShouldTriggerAutoPot(settings, telemetry));

    // Injured alive player triggers AutoPot
    telemetry.currentHP = 4000;
    telemetry.hpPercent = M2BotLogic::ComputeHpPercent(telemetry.currentHP, telemetry.maxHP);
    assert(std::abs(telemetry.hpPercent - 40.0f) < 0.01f);
    assert(M2BotLogic::ShouldTriggerAutoPot(settings, telemetry));

    // Clamps overflowed HP > MaxHP cleanly to 100%
    assert(M2BotLogic::ComputeHpPercent(12000, 10000) == 100.0f);
    assert(M2BotLogic::ComputeHpPercent(500, 0) == 0.0f);

    // AutoAttack requires target unless attackWithoutTarget is true
    settings.autoAttack = true;
    settings.mobPull = true;
    telemetry.nearestVID = 0;
    assert(!M2BotLogic::ShouldTriggerAutoAttack(settings, telemetry));
    settings.attackWithoutTarget = true;
    assert(M2BotLogic::ShouldTriggerAutoAttack(settings, telemetry));
    settings.attackWithoutTarget = false;
    telemetry.nearestVID = 42;
    assert(M2BotLogic::ShouldTriggerAutoAttack(settings, telemetry));
}

void TestEntityFilteringAndSliceLayout() {
    Metin2::OffsetConfig cfg;
    cfg.localPlayer = 0x1000;
    cfg.entityListBase = 0x2000;
    cfg.offHP = 0x10;
    cfg.offMaxHP = 0x14;
    cfg.offVID = 0x20;
    cfg.offPosX = 0x30;
    cfg.offPosY = 0x34;
    cfg.offType = 0x40;
    cfg.offIsDead = 0x44;
    cfg.filterByType = true;
    cfg.monsterTypeId = 0;
    cfg.metinTypeId = 2;

    const uint64_t playerPtr = 0xAAAA0000ULL;
    const uint64_t mobPtr = 0xBBBB0000ULL;

    // Self pointer rejected
    assert(!M2BotLogic::ShouldIncludeEntity(cfg, playerPtr, playerPtr, 100, 100, 1, 10.0f, 10.0f, 0, 0));
    // Dead or zero HP rejected
    assert(!M2BotLogic::ShouldIncludeEntity(cfg, mobPtr, playerPtr, 0, 100, 1, 10.0f, 10.0f, 0, 0));
    assert(!M2BotLogic::ShouldIncludeEntity(cfg, mobPtr, playerPtr, 100, 100, 1, 10.0f, 10.0f, 0, 1));
    // NaN coordinate rejected
    const float nanVal = std::numeric_limits<float>::quiet_NaN();
    assert(!M2BotLogic::ShouldIncludeEntity(cfg, mobPtr, playerPtr, 100, 100, 1, nanVal, 10.0f, 0, 0));
    // Player/NPC type (e.g. type=6) rejected when filterByType=true
    assert(!M2BotLogic::ShouldIncludeEntity(cfg, mobPtr, playerPtr, 100, 100, 1, 10.0f, 10.0f, 6, 0));
    // Valid monster & metin stone accepted
    assert(M2BotLogic::ShouldIncludeEntity(cfg, mobPtr, playerPtr, 100, 100, 1, 10.0f, 10.0f, 0, 0));
    assert(M2BotLogic::ShouldIncludeEntity(cfg, mobPtr, playerPtr, 100, 100, 2, 10.0f, 10.0f, 2, 0));

    // EntitySliceLayout batch extraction
    const auto layout = M2BotLogic::EntitySliceLayout::FromOffsets(cfg);
    assert(layout.canBatch);
    assert(layout.minOffset == 0x10);
    assert(layout.spanSize == (0x45 - 0x10));

    std::vector<uint8_t> buf(layout.spanSize, 0);
    const uint32_t expectedHP = 850;
    const uint32_t expectedVID = 9912;
    const float expectedX = 1234.5f;
    const float expectedY = 5678.25f;
    const uint8_t expectedDead = 0;

    std::memcpy(buf.data() + (cfg.offHP - layout.minOffset), &expectedHP, sizeof(expectedHP));
    std::memcpy(buf.data() + (cfg.offVID - layout.minOffset), &expectedVID, sizeof(expectedVID));
    std::memcpy(buf.data() + (cfg.offPosX - layout.minOffset), &expectedX, sizeof(expectedX));
    std::memcpy(buf.data() + (cfg.offPosY - layout.minOffset), &expectedY, sizeof(expectedY));
    std::memcpy(buf.data() + (cfg.offIsDead - layout.minOffset), &expectedDead, sizeof(expectedDead));

    uint32_t hp = 0, vid = 0;
    float x = 0.0f, y = 0.0f;
    uint8_t dead = 1;
    assert(layout.Extract(buf, cfg.offHP, hp) && hp == expectedHP);
    assert(layout.Extract(buf, cfg.offVID, vid) && vid == expectedVID);
    assert(layout.Extract(buf, cfg.offPosX, x) && x == expectedX);
    assert(layout.Extract(buf, cfg.offPosY, y) && y == expectedY);
    assert(layout.Extract(buf, cfg.offIsDead, dead) && dead == expectedDead);
}

void TestClientProfilesAndScannerLogic() {
    // 1. Fingerprint formatting & safe filename building
    assert(Metin2::FormatFingerprintId(0x65A1B2C3u, 0x01234000u) == "65A1B2C3_01234000");
    assert(Metin2::SanitizeProfileStem("metin2client.bin") == "metin2client");
    assert(Metin2::SanitizeProfileStem("../bad:name?.exe") == "bad_name_");
    assert(Metin2::SanitizeProfileStem("Server Client.exe") == "server_client");
    assert(Metin2::BuildProfileFilename("metin2client.exe", 0x1234u, 0xABCDE000u) ==
           "metin2client_00001234_ABCDE000.ini");

    const auto profileTempDir = std::filesystem::temp_directory_path() / "m2bot_profiles_unit_test";
    std::filesystem::remove_all(profileTempDir);
    const std::string profilePath = Metin2::BuildProfileFilePath(
        profileTempDir.string(), "Server Client.exe", 0xABCDEF01u, 0x00450000u);
    assert(!profilePath.empty());

    Metin2::OffsetConfig profileCfg;
    profileCfg.processName = "Server Client.exe";
    profileCfg.localPlayer = 0x1A2B3C;
    profileCfg.offHP = 0x540;
    assert(Metin2::SaveOffsetsIni(profilePath, profileCfg));
    assert(std::filesystem::exists(Metin2::PathFromUtf8(profilePath)));

    Metin2::OffsetConfig loadedProfile;
    std::string err;
    assert(Metin2::LoadOffsetsIni(profilePath, loadedProfile, &err));
    assert(loadedProfile.localPlayer == 0x1A2B3C && loadedProfile.offHP == 0x540);
    std::filesystem::remove_all(profileTempDir);

    // 2. Module boundary & RVA checks
    assert(M2BotLogic::IsInsideModule(0x401234ULL, 0x400000ULL, 0x50000u));
    assert(!M2BotLogic::IsInsideModule(0x3FFFFFULL, 0x400000ULL, 0x50000u));
    assert(!M2BotLogic::IsInsideModule(0x450000ULL, 0x400000ULL, 0x50000u));

    // 3. UInt32 & Float32 buffer scanning + narrowing modes
    std::vector<uint8_t> memBuf(64, 0);
    const uint32_t targetHp = 4321u;
    const uint32_t nonMatch = 9999u;
    const float targetX = 2450.25f;
    std::memcpy(memBuf.data() + 0x08, &targetHp, sizeof(targetHp));
    std::memcpy(memBuf.data() + 0x10, &nonMatch, sizeof(nonMatch));
    std::memcpy(memBuf.data() + 0x24, &targetX, sizeof(targetX));

    std::vector<M2BotLogic::ScanCandidate> cands;
    M2BotLogic::ScanBufferForCandidates(
        0x401000ULL,
        memBuf.data(),
        memBuf.size(),
        M2BotLogic::ScanValueType::UInt32,
        targetHp,
        0.0f,
        0.0f,
        0x400000ULL,
        0x10000u,
        100,
        cands);
    assert(cands.size() == 1);
    assert(cands[0].address == 0x401008ULL);
    assert(cands[0].isModuleStatic);
    assert(cands[0].moduleRva == 0x1008ULL);
    assert(cands[0].rawUInt32 == targetHp);

    // Narrowing evaluation modes
    assert(M2BotLogic::EvaluateScanCandidate(cands[0], M2BotLogic::ScanValueType::UInt32, M2BotLogic::ScanCompareMode::Decreased, 4100u, 0.0f, 0u, 0.0f, 0.0f));
    assert(!M2BotLogic::EvaluateScanCandidate(cands[0], M2BotLogic::ScanValueType::UInt32, M2BotLogic::ScanCompareMode::Increased, 4100u, 0.0f, 0u, 0.0f, 0.0f));
    assert(M2BotLogic::EvaluateScanCandidate(cands[0], M2BotLogic::ScanValueType::UInt32, M2BotLogic::ScanCompareMode::Changed, 4100u, 0.0f, 0u, 0.0f, 0.0f));
    assert(M2BotLogic::EvaluateScanCandidate(cands[0], M2BotLogic::ScanValueType::UInt32, M2BotLogic::ScanCompareMode::Unchanged, targetHp, 0.0f, 0u, 0.0f, 0.0f));
    assert(M2BotLogic::EvaluateScanCandidate(cands[0], M2BotLogic::ScanValueType::UInt32, M2BotLogic::ScanCompareMode::Exact, 5000u, 0.0f, 5000u, 0.0f, 0.0f));

    // Float32 tolerance match
    std::vector<M2BotLogic::ScanCandidate> floatCands;
    M2BotLogic::ScanBufferForCandidates(
        0x20000000ULL,
        memBuf.data(),
        memBuf.size(),
        M2BotLogic::ScanValueType::Float32,
        0u,
        2450.0f,
        0.5f,
        0x400000ULL,
        0x10000u,
        100,
        floatCands);
    assert(floatCands.size() == 1);
    assert(floatCands[0].address == 0x20000024ULL);
    assert(!floatCands[0].isModuleStatic);

    // 4. Struct dissector row decoding
    const auto rows = M2BotLogic::DecodeStructRows(memBuf.data(), memBuf.size());
    assert(rows.size() == 16);
    assert(rows[2].offset == 0x08 && rows[2].u32Value == targetHp);
    assert(rows[9].offset == 0x24 && std::abs(rows[9].f32Value - targetX) < 0.01f);
}

void TestAdvancedCombatRecoveryAndMapLogic() {
    // 1. Entity classification (Monster / Metin / Boss by type & maxHP)
    Metin2::OffsetConfig cfg;
    cfg.offType = 0x140;
    cfg.monsterTypeId = 0;
    cfg.metinTypeId = 2;
    cfg.bossTypeId = 1;
    cfg.bossMinMaxHp = 50000;

    assert(M2BotLogic::ClassifyEntityCategory(cfg, 0, 2000) == M2BotLogic::EntityCategory::Monster);
    assert(M2BotLogic::ClassifyEntityCategory(cfg, 2, 12000) == M2BotLogic::EntityCategory::Metin);
    assert(M2BotLogic::ClassifyEntityCategory(cfg, 1, 15000) == M2BotLogic::EntityCategory::Boss);
    assert(M2BotLogic::ClassifyEntityCategory(cfg, 0, 80000) == M2BotLogic::EntityCategory::Boss);

    // 2. Target priority & category filter
    std::vector<M2BotLogic::EntityInfo> ents = {
        { 0x1, 100, 1000, 1000, 0, M2BotLogic::EntityCategory::Monster, 10.f, 0.f, 80.f, false, "" },
        { 0x2, 200, 5000, 5000, 2, M2BotLogic::EntityCategory::Metin, 200.f, 0.f, 200.f, false, "" },
        { 0x3, 300, 50000, 50000, 1, M2BotLogic::EntityCategory::Boss, 450.f, 0.f, 450.f, false, "" },
    };

    M2BotLogic::BotSettings settings;
    settings.targetPriority = M2BotLogic::TargetPriority::Nearest;
    assert(M2BotLogic::SelectPrimaryTargetIndex(ents, settings) == 0);

    settings.targetPriority = M2BotLogic::TargetPriority::MetinFirst;
    assert(M2BotLogic::SelectPrimaryTargetIndex(ents, settings) == 1);

    settings.targetPriority = M2BotLogic::TargetPriority::BossFirst;
    assert(M2BotLogic::SelectPrimaryTargetIndex(ents, settings) == 2);

    settings.targetMetins = false;
    settings.targetPriority = M2BotLogic::TargetPriority::MetinFirst;
    assert(M2BotLogic::SelectPrimaryTargetIndex(ents, settings) == 2); // Boss next best!

    // 3. AoE multi-target round-robin within aoeAttackRadius
    settings.targetMetins = true;
    settings.aoeAttackRadius = 250.0f; // includes index 0 (80) & 1 (200), excludes 2 (450)
    size_t cursor = 0;
    assert(M2BotLogic::SelectNextAoeTargetIndex(ents, settings, cursor) == 0);
    assert(M2BotLogic::SelectNextAoeTargetIndex(ents, settings, cursor) == 1);
    assert(M2BotLogic::SelectNextAoeTargetIndex(ents, settings, cursor) == 0);

    // 4. Mana pot triggering
    M2BotLogic::BotTelemetry tel;
    tel.playerValid = true;
    tel.currentHP = 8000;
    tel.maxHP = 10000;
    tel.hpPercent = 80.0f;
    tel.manaValid = true;
    tel.currentMP = 300;
    tel.maxMP = 1000;
    tel.mpPercent = 30.0f;
    settings.autoManaPot = true;
    settings.manaThreshold = 40.0f;
    assert(M2BotLogic::ShouldTriggerAutoManaPot(settings, tel));
    tel.mpPercent = 50.0f;
    assert(!M2BotLogic::ShouldTriggerAutoManaPot(settings, tel));

    // 5. Potion depletion guard
    M2BotLogic::PotionDepletionTracker potTracker;
    settings.maxPotRetriesWithoutHeal = 3;
    M2BotLogic::OnPotionAttempted(2000, 3, potTracker);
    assert(!potTracker.depleted);
    M2BotLogic::OnPotionAttempted(1900, 3, potTracker); // attempt 1 no heal
    M2BotLogic::OnPotionAttempted(1800, 3, potTracker); // attempt 2 no heal
    assert(!potTracker.depleted);
    M2BotLogic::OnPotionAttempted(1800, 3, potTracker); // attempt 3 no heal -> depleted!
    assert(potTracker.depleted);

    tel.outOfPots = true;
    settings.autoFarm = true;
    tel.nearestVID = 100;
    assert(!M2BotLogic::ShouldTriggerAutoAttack(settings, tel)); // stopped when out of pots!

    // Refilling HP clears depletion once above threshold + 5%
    tel.outOfPots = false;
    tel.hpPercent = 70.0f;
    settings.potThreshold = 50.0f;
    M2BotLogic::SyncPotionTrackerWithTelemetry(settings, tel, potTracker);
    assert(!potTracker.depleted);

    // 6. Death -> Respawn -> Heal to threshold -> Resume attack state machine
    M2BotLogic::DeathRecoveryTracker deathTracker;
    settings.autoRespawn = true;
    settings.respawnDelayMs = 2000;
    settings.respawnRetryMs = 2500;
    settings.resumeAttackHpThreshold = 85.0f;

    auto s1 = M2BotLogic::StepDeathRecovery(1000, true, 0, 0.0f, true, settings, deathTracker);
    assert(s1.justDied && s1.combatPaused && !s1.shouldPressRespawn);
    assert(deathTracker.phase == M2BotLogic::DeathRecoveryPhase::DeadWaiting);

    auto s2 = M2BotLogic::StepDeathRecovery(2500, true, 0, 0.0f, true, settings, deathTracker);
    assert(s2.combatPaused && !s2.shouldPressRespawn); // waiting for 2000ms

    auto s3 = M2BotLogic::StepDeathRecovery(3000, true, 0, 0.0f, true, settings, deathTracker);
    assert(s3.shouldPressRespawn && s3.combatPaused);

    // Revived at 30% HP -> enters RecoveringHP (combat remains paused, autoPot heals!)
    auto s4 = M2BotLogic::StepDeathRecovery(3500, true, 3000, 30.0f, false, settings, deathTracker);
    assert(s4.justStartedRecovering && s4.combatPaused);
    assert(deathTracker.phase == M2BotLogic::DeathRecoveryPhase::RecoveringHP);
    tel.recoveryPhase = deathTracker.phase;
    tel.currentHP = 3000;
    tel.hpPercent = 30.0f;
    settings.autoPot = false;
    assert(M2BotLogic::ShouldTriggerAutoPot(settings, tel)); // autoRespawn heals up even if autoPot was off!

    // Healed to 90% HP -> Alive & resumes combat!
    auto s5 = M2BotLogic::StepDeathRecovery(5000, true, 9000, 90.0f, false, settings, deathTracker);
    assert(s5.justRecovered && !s5.combatPaused);
    assert(deathTracker.phase == M2BotLogic::DeathRecoveryPhase::Alive);

    // 7. Click-to-teleport radar pixel -> world & approach step
    float wx = 0.0f, wy = 0.0f;
    M2BotLogic::RadarPixelToWorld(150.0f, 50.0f, 100.0f, 100.0f, 100.0f, 4000.0f, 3000.0f, 2000.0f, wx, wy);
    // relX = +0.5 -> 4000 + 1000 = 5000, relY = +0.5 -> 3000 + 1000 = 4000
    assert(std::abs(wx - 5000.0f) < 0.01f && std::abs(wy - 4000.0f) < 0.01f);

    float nx = 0.0f, ny = 0.0f;
    assert(M2BotLogic::ComputeApproachStep(0.0f, 0.0f, 1000.0f, 0.0f, 180.0f, 300.0f, nx, ny));
    assert(std::abs(nx - 300.0f) < 0.01f && std::abs(ny) < 0.01f);
}

void TestBeginnerOffsetDiscoveryTools() {
    // 1. EntityListChain INI roundtrip
    {
        Metin2::OffsetConfig cfg;
        cfg.entityListBase = 0x1A2B3CULL;
        cfg.entityListChain = { 0x18ULL, 0x20ULL };
        const auto tempFile = (std::filesystem::temp_directory_path() / "m2bot_test_elchain.ini").string();
        assert(Metin2::SaveOffsetsIni(tempFile, cfg));
        Metin2::OffsetConfig parsed;
        std::string err;
        assert(Metin2::LoadOffsetsIni(tempFile, parsed, &err));
        std::filesystem::remove(tempFile);
        assert(parsed.entityListBase == 0x1A2B3CULL);
        assert(parsed.entityListChain.size() == 2);
        assert(parsed.entityListChain[0] == 0x18ULL && parsed.entityListChain[1] == 0x20ULL);
    }

    // 2. ScanBufferUnknownDiff (Decreased / Increased / Changed for UInt32 & Float32)
    {
        std::vector<uint8_t> prev(32, 0);
        std::vector<uint8_t> curr(32, 0);
        const uint32_t hpBefore = 8000, hpAfter = 7650;
        const float xBefore = 1200.0f, xAfter = 1480.0f;
        const uint32_t unchanged = 42;
        std::memcpy(prev.data() + 0x04, &hpBefore, 4);
        std::memcpy(curr.data() + 0x04, &hpAfter, 4);
        std::memcpy(prev.data() + 0x0C, &unchanged, 4);
        std::memcpy(curr.data() + 0x0C, &unchanged, 4);
        std::memcpy(prev.data() + 0x14, &xBefore, 4);
        std::memcpy(curr.data() + 0x14, &xAfter, 4);

        std::vector<M2BotLogic::ScanCandidate> decCands;
        M2BotLogic::ScanBufferUnknownDiff(
            0x401000ULL, prev.data(), curr.data(), prev.size(),
            M2BotLogic::ScanValueType::UInt32, M2BotLogic::ScanCompareMode::Decreased,
            0, 0.0f, 0.0f, 0x400000ULL, 0x10000u, 100, decCands);
        assert(decCands.size() == 1);
        assert(decCands[0].address == 0x401004ULL);
        assert(decCands[0].isModuleStatic && decCands[0].moduleRva == 0x1004ULL);
        assert(decCands[0].rawUInt32 == hpAfter);

        std::vector<M2BotLogic::ScanCandidate> incFloatCands;
        M2BotLogic::ScanBufferUnknownDiff(
            0x20000000ULL, prev.data(), curr.data(), prev.size(),
            M2BotLogic::ScanValueType::Float32, M2BotLogic::ScanCompareMode::Increased,
            0, 0.0f, 0.0f, 0x400000ULL, 0x10000u, 100, incFloatCands);
        bool foundX = false;
        for (const auto& c : incFloatCands) {
            if (c.address == 0x20000014ULL) {
                foundX = true;
                assert(std::abs(c.rawFloat - xAfter) < 0.01f);
            }
        }
        assert(foundX);
    }

    // 3. FindPointerMatchesInBuffer (x86 4-byte & x64 8-byte reverse BFS step)
    {
        // 32-bit pointers: target at 0x12340118 -> pointer value 0x12340000 gives offset 0x118
        std::vector<uint8_t> buf32(32, 0);
        const uint32_t ptrValid = 0x12340000u;
        const uint32_t ptrTooFar = 0x12300000u;
        const uint32_t ptrNull = 0x00001000u;
        std::memcpy(buf32.data() + 0x04, &ptrNull, 4);
        std::memcpy(buf32.data() + 0x08, &ptrTooFar, 4);
        std::memcpy(buf32.data() + 0x10, &ptrValid, 4);

        const std::vector<uint64_t> targets = { 0x12340118ULL, 0x12340200ULL };
        std::vector<M2BotLogic::PointerMatch> matches32;
        M2BotLogic::FindPointerMatchesInBuffer(
            0x00500000ULL, buf32.data(), buf32.size(), 4, targets, 0x400ULL, 64, matches32);
        assert(matches32.size() == 2);
        assert(matches32[0].pointerAddress == 0x00500010ULL && matches32[0].offset == 0x118ULL);
        assert(matches32[1].pointerAddress == 0x00500010ULL && matches32[1].offset == 0x200ULL);

        // 64-bit pointers
        std::vector<uint8_t> buf64(32, 0);
        const uint64_t ptr64 = 0x7FF610000000ULL;
        std::memcpy(buf64.data() + 0x08, &ptr64, 8);
        const std::vector<uint64_t> targets64 = { 0x7FF610000380ULL };
        std::vector<M2BotLogic::PointerMatch> matches64;
        M2BotLogic::FindPointerMatchesInBuffer(
            0x7FF700100000ULL, buf64.data(), buf64.size(), 8, targets64, 0x400ULL, 64, matches64);
        assert(matches64.size() == 1);
        assert(matches64[0].pointerAddress == 0x7FF700100008ULL && matches64[0].offset == 0x380ULL);
    }

    // 4. ComputePointerChainComplexityScore ordering
    {
        M2BotLogic::PointerChainCandidate directVerified{ 0x1234, {}, 0x100, 0x5000, 5000, 0.f, true, false, false, true, true, 0, 0, {} };
        M2BotLogic::PointerChainCandidate deepVerified{ 0x2234, { 0x10, 0x20 }, 0x80, 0x5000, 5000, 0.f, true, false, false, true, true, 0, 0, {} };
        M2BotLogic::PointerChainCandidate directUnverified{ 0x3234, {}, 0x40, 0, 0, 0.f, false, false, false, true, true, 0, 0, {} };
        assert(M2BotLogic::ComputePointerChainComplexityScore(directVerified) <
               M2BotLogic::ComputePointerChainComplexityScore(deepVerified));
        assert(M2BotLogic::ComputePointerChainComplexityScore(deepVerified) <
               M2BotLogic::ComputePointerChainComplexityScore(directUnverified));
    }

    // 5. DecodeStructRows with snapshot diffing (detecting walking X/Y coord change)
    {
        std::vector<uint8_t> snap(64, 0);
        std::vector<uint8_t> live(64, 0);
        const uint32_t hp = 6000;
        const float x0 = 42000.0f, x1 = 42350.0f;
        const float tinyNoise0 = 1.0f, tinyNoise1 = 1.5f;
        std::memcpy(snap.data() + 0x08, &hp, 4);
        std::memcpy(live.data() + 0x08, &hp, 4);
        std::memcpy(snap.data() + 0x10, &x0, 4);
        std::memcpy(live.data() + 0x10, &x1, 4);
        std::memcpy(snap.data() + 0x18, &tinyNoise0, 4);
        std::memcpy(live.data() + 0x18, &tinyNoise1, 4);

        const auto rows = M2BotLogic::DecodeStructRows(live.data(), live.size(), snap.data(), snap.size());
        assert(rows.size() == 16);
        assert(!rows[2].changedFromSnapshot);
        assert(rows[4].changedFromSnapshot && rows[4].looksLikeCoordChange);
        assert(rows[6].changedFromSnapshot && !rows[6].looksLikeCoordChange);
    }

    // 6. IsPlausibleEntityRecord filtering for EntityListBase auto-finder
    {
        assert(M2BotLogic::IsPlausibleEntityRecord(4500, 5000, 12345, true, 42100.f, 38100.f, 42000.f, 38000.f, 50000.f));
        assert(!M2BotLogic::IsPlausibleEntityRecord(0, 5000, 12345, true, 42100.f, 38100.f, 42000.f, 38000.f, 50000.f));
        assert(!M2BotLogic::IsPlausibleEntityRecord(4500, 5000, 0, true, 42100.f, 38100.f, 42000.f, 38000.f, 50000.f));
        assert(!M2BotLogic::IsPlausibleEntityRecord(4500, 5000, 12345, true, 142100.f, 38100.f, 42000.f, 38000.f, 50000.f));
        assert(!M2BotLogic::IsPlausibleEntityRecord(20000, 5000, 12345, true, 42100.f, 38100.f, 42000.f, 38000.f, 50000.f));
    }

    // 7. AutoIntAndFloat scan & regenerating HP narrowing (e.g. 2872 -> hit -> regen)
    {
        std::vector<uint8_t> mem(32, 0);
        const uint32_t hpInt = 2872u;
        const float hpFloat = 2872.0f;
        const uint32_t maxHpFixed = 2872u;
        std::memcpy(mem.data() + 0x04, &hpInt, 4);
        std::memcpy(mem.data() + 0x08, &maxHpFixed, 4);
        std::memcpy(mem.data() + 0x10, &hpFloat, 4);

        std::vector<M2BotLogic::ScanCandidate> autoCands;
        M2BotLogic::ScanBufferForCandidates(
            0x10000000ULL, mem.data(), mem.size(),
            M2BotLogic::ScanValueType::AutoIntAndFloat,
            2872u, 2872.0f, 1.0f,
            0x400000ULL, 0x10000u, 100, autoCands);
        assert(autoCands.size() == 3);
        assert(autoCands[0].address == 0x10000004ULL && autoCands[0].detectedType == M2BotLogic::ScanValueType::UInt32);
        assert(autoCands[1].address == 0x10000008ULL && autoCands[1].detectedType == M2BotLogic::ScanValueType::UInt32);
        assert(autoCands[2].address == 0x10000010ULL && autoCands[2].detectedType == M2BotLogic::ScanValueType::Float32);

        // Hasar alindi (2540 / 2540.0f) -> Azaldi ile hem UInt32 hem Float32 daralir, sabit MaxHP elenir
        assert(M2BotLogic::EvaluateScanCandidate(autoCands[0], M2BotLogic::ScanValueType::AutoIntAndFloat, M2BotLogic::ScanCompareMode::Decreased, 2540u, 0.0f, 0u, 0.0f, 1.0f));
        assert(!M2BotLogic::EvaluateScanCandidate(autoCands[1], M2BotLogic::ScanValueType::AutoIntAndFloat, M2BotLogic::ScanCompareMode::Decreased, 2872u, 0.0f, 0u, 0.0f, 1.0f));
        assert(M2BotLogic::EvaluateScanCandidate(autoCands[1], M2BotLogic::ScanValueType::AutoIntAndFloat, M2BotLogic::ScanCompareMode::Unchanged, 2872u, 0.0f, 0u, 0.0f, 1.0f));
        assert(M2BotLogic::EvaluateScanCandidate(autoCands[2], M2BotLogic::ScanValueType::AutoIntAndFloat, M2BotLogic::ScanCompareMode::Decreased, 0u, 2540.0f, 0u, 0.0f, 1.0f));

        // Can kendi yenileniyor (2540 -> 2695) -> Artti daraltmasi iki tipte de gecer
        autoCands[0].rawUInt32 = 2540u;
        autoCands[2].rawFloat = 2540.0f;
        assert(M2BotLogic::EvaluateScanCandidate(autoCands[0], M2BotLogic::ScanValueType::AutoIntAndFloat, M2BotLogic::ScanCompareMode::Increased, 2695u, 0.0f, 0u, 0.0f, 1.0f));
        assert(M2BotLogic::EvaluateScanCandidate(autoCands[2], M2BotLogic::ScanValueType::AutoIntAndFloat, M2BotLogic::ScanCompareMode::Increased, 0u, 2695.0f, 0u, 0.0f, 1.0f));
    }

    // 8. One-click AutoHpTrack watching & ranking (initial 2872 -> take hit -> regen)
    {
        auto makeU32 = [](uint64_t addr, uint32_t v) {
            M2BotLogic::ScanCandidate c{};
            c.address = addr;
            c.rawUInt32 = v;
            c.detectedType = M2BotLogic::ScanValueType::UInt32;
            return M2BotLogic::MakeAutoHpTrack(c);
        };
        auto makeF32 = [](uint64_t addr, float v) {
            M2BotLogic::ScanCandidate c{};
            c.address = addr;
            c.rawFloat = v;
            c.detectedType = M2BotLogic::ScanValueType::Float32;
            return M2BotLogic::MakeAutoHpTrack(c);
        };

        std::vector<M2BotLogic::AutoHpTrack> tracks = {
            makeU32(0x10001100ULL, 2872u), // Real HP
            makeU32(0x10001104ULL, 2872u), // Real MaxHP (+4 neighbor, stays 2872)
            makeU32(0x20004000ULL, 2872u), // UI copy without MaxHP neighbor
            makeU32(0x30001000ULL, 2872u), // Unrelated value jumping out of bounds
            makeU32(0x30002000ULL, 2872u), // Monotonic counter climbing up only
            makeF32(0x40005000ULL, 2872.0f) // Float32 HP candidate
        };

        // Tick 1: Hasar alindi (2872 -> 2510), MaxHP sabit kaldi
        M2BotLogic::UpdateAutoHpTrackSample(tracks[0], 2510u, 0.0f);
        M2BotLogic::UpdateAutoHpTrackSample(tracks[1], 2872u, 0.0f);
        M2BotLogic::UpdateAutoHpTrackSample(tracks[2], 2510u, 0.0f);
        M2BotLogic::UpdateAutoHpTrackSample(tracks[3], 99999999u, 0.0f); // Elenecek
        M2BotLogic::UpdateAutoHpTrackSample(tracks[4], 2873u, 0.0f);
        M2BotLogic::UpdateAutoHpTrackSample(tracks[5], 0u, 2510.0f);

        // Tick 2: Can kendi yenileniyor (2510 -> 2685)
        M2BotLogic::UpdateAutoHpTrackSample(tracks[0], 2685u, 0.0f);
        M2BotLogic::UpdateAutoHpTrackSample(tracks[1], 2872u, 0.0f);
        M2BotLogic::UpdateAutoHpTrackSample(tracks[2], 2685u, 0.0f);
        M2BotLogic::UpdateAutoHpTrackSample(tracks[4], 2874u, 0.0f);
        M2BotLogic::UpdateAutoHpTrackSample(tracks[5], 0u, 2685.0f);

        assert(tracks[3].eliminated);
        assert(!tracks[0].eliminated);

        const auto ranked = M2BotLogic::RankAutoHpTracks(tracks, 8);
        assert(ranked.size() == 4); // MaxHP (unchanged) and eliminated junk excluded
        assert(ranked[0].track.address == 0x10001100ULL);
        assert(ranked[0].siblingMaxHpAddress == 0x10001104ULL);
        assert(ranked[0].score > ranked[1].score);
        assert(M2BotLogic::ShouldAutoLockHpCandidate(ranked[0]));
        assert(ranked.back().track.address == 0x30002000ULL); // Monotonic up-only counter ranks lowest
        assert(!M2BotLogic::ShouldAutoLockHpCandidate(ranked.back())); // Never auto-locks on S:165 noise
    }

    // 9. AutoAll unaligned 1-byte scan (UInt16, unaligned UInt32, Float64) & decimal-only guard
    {
        std::vector<uint8_t> mem(40, 0);
        const uint16_t hpU16 = 2872u;
        const uint16_t mpNeighbor = 1200u;
        const uint32_t hpUnalignedU32 = 2872u;
        const double hpF64 = 2872.0;
        const float hpDecF32 = 2872.5f;
        const double hpDecF64 = 2872.5;
        std::memcpy(mem.data() + 0x01, &hpU16, sizeof(hpU16));                 // 0x01 -> UInt16
        std::memcpy(mem.data() + 0x03, &mpNeighbor, sizeof(mpNeighbor));       // 0x03 -> neighbor MP != 0
        std::memcpy(mem.data() + 0x05, &hpUnalignedU32, sizeof(hpUnalignedU32)); // 0x05 -> unaligned UInt32
        std::memcpy(mem.data() + 0x10, &hpF64, sizeof(hpF64));           // 0x10 -> Float64
        std::memcpy(mem.data() + 0x1B, &hpDecF32, sizeof(hpDecF32));     // 0x1B -> unaligned Float32 2872.5
        std::memcpy(mem.data() + 0x20, &hpDecF64, sizeof(hpDecF64));     // 0x20 -> Float64 2872.5

        std::vector<M2BotLogic::ScanCandidate> hits;
        M2BotLogic::ScanBufferForCandidates(
            0x20000000ULL, mem.data(), mem.size(),
            M2BotLogic::ScanValueType::AutoAll,
            2872u, 2872.0f, 0.25f,
            0x400000ULL, 0x10000u, 100, hits, true);

        bool foundU16 = false, foundU32 = false, foundF64 = false;
        for (const auto& c : hits) {
            if (c.address == 0x20000001ULL && c.detectedType == M2BotLogic::ScanValueType::UInt16) foundU16 = true;
            if (c.address == 0x20000005ULL && c.detectedType == M2BotLogic::ScanValueType::UInt32) foundU32 = true;
            if (c.address == 0x20000010ULL && c.detectedType == M2BotLogic::ScanValueType::Float64) foundF64 = true;
        }
        assert(foundU16 && foundU32 && foundF64);

        // Narrowing Decreased/Increased for UInt16 and Float64
        M2BotLogic::ScanCandidate u16Cand{};
        u16Cand.rawUInt32 = 2872u;
        u16Cand.detectedType = M2BotLogic::ScanValueType::UInt16;
        assert(M2BotLogic::EvaluateScanCandidate(
            u16Cand, M2BotLogic::ScanValueType::AutoAll, M2BotLogic::ScanCompareMode::Decreased,
            2500u, 0.0f, 0u, 0.0f, 1.0f));

        M2BotLogic::ScanCandidate f64Cand{};
        f64Cand.rawDouble = 2872.0;
        f64Cand.detectedType = M2BotLogic::ScanValueType::Float64;
        assert(M2BotLogic::EvaluateScanCandidate(
            f64Cand, M2BotLogic::ScanValueType::AutoAll, M2BotLogic::ScanCompareMode::Decreased,
            0u, 0.0f, 0u, 0.0f, 1.0f, 2500.0));

        // Decimal target (targetHasInt = false) skips zero integers and matches Float32 + Float64
        std::vector<M2BotLogic::ScanCandidate> decHits;
        M2BotLogic::ScanBufferForCandidates(
            0x20000000ULL, mem.data(), mem.size(),
            M2BotLogic::ScanValueType::AutoAll,
            0u, 2872.5f, 0.1f,
            0x400000ULL, 0x10000u, 100, decHits, false);
        assert(decHits.size() == 2);
        assert(decHits[0].address == 0x2000001BULL && decHits[0].detectedType == M2BotLogic::ScanValueType::Float32);
        assert(decHits[1].address == 0x20000020ULL && decHits[1].detectedType == M2BotLogic::ScanValueType::Float64);

        // AutoHpTrack supports UInt16 & Float64
        M2BotLogic::ScanCandidate tr16Cand{};
        tr16Cand.address = 0x50001000ULL;
        tr16Cand.rawUInt32 = 2872u;
        tr16Cand.detectedType = M2BotLogic::ScanValueType::UInt16;
        auto tr16 = M2BotLogic::MakeAutoHpTrack(tr16Cand);
        M2BotLogic::UpdateAutoHpTrackSample(tr16, 0xABCD09C4u, 0.0f); // Low 16-bit = 2500
        assert(!tr16.eliminated && tr16.decreaseCount == 1 && tr16.minU32 == 2500u);
    }

    // 10. HasValidCoordPairInBuffer, [+XY] pointer ranking, & DetectPlayerStructFields
    {
        std::vector<uint8_t> snap(128, 0);
        std::vector<uint8_t> live(128, 0);
        const uint32_t hp0 = 2872u, hp1 = 2640u, maxHp = 2872u;
        const float x0 = 42150.0f, y0 = 38420.0f;
        const float x1 = 42490.0f, y1 = 38710.0f;
        const float animNoise0 = 0.5f, animNoise1 = 8.2f; // Small <100 non-coord float change
        std::memcpy(snap.data() + 0x10, &hp0, 4);
        std::memcpy(live.data() + 0x10, &hp1, 4);
        std::memcpy(snap.data() + 0x14, &maxHp, 4);
        std::memcpy(live.data() + 0x14, &maxHp, 4);
        std::memcpy(snap.data() + 0x30, &animNoise0, 4);
        std::memcpy(live.data() + 0x30, &animNoise1, 4);
        std::memcpy(snap.data() + 0x48, &x0, 4);
        std::memcpy(snap.data() + 0x4C, &y0, 4);
        std::memcpy(live.data() + 0x48, &x1, 4);
        std::memcpy(live.data() + 0x4C, &y1, 4);

        assert(M2BotLogic::HasValidCoordPairInBuffer(live.data(), live.size()));
        std::vector<uint8_t> emptyBuf(128, 0);
        assert(!M2BotLogic::HasValidCoordPairInBuffer(emptyBuf.data(), emptyBuf.size()));

        const auto rows = M2BotLogic::DecodeStructRows(live.data(), live.size(), snap.data(), snap.size());
        const auto sugg = M2BotLogic::DetectPlayerStructFields(rows, 0x10ULL);
        assert(sugg.foundXY && sugg.offPosX == 0x48ULL && sugg.offPosY == 0x4CULL);
        assert(sugg.foundMaxHp && sugg.offMaxHP == 0x14ULL && sugg.sampleMaxHp == 2872u);

        M2BotLogic::PointerChainCandidate uiNoCoords{ 0x1111, { 0x10 }, 0x20, 0x6000, 2872, 0.f, true, false, false, true, true, 0, 0, {} };
        M2BotLogic::PointerChainCandidate realPlayer{ 0x2222, { 0x10, 0x20 }, 0x10, 0x7000, 2872, 0.f, true, true, false, true, true, 0, 0, {} };
        assert(M2BotLogic::ComputePointerChainComplexityScore(realPlayer) <
               M2BotLogic::ComputePointerChainComplexityScore(uiNoCoords));
    }

    // 11. Split CoordBase, HpValueType decoding, false-positive coord rejection, & CoordPair walk scan
    {
        // Offsets INI round-trip for CoordBase, CoordChain, HpValueType + split HasEntityOffsets
        Metin2::OffsetConfig splitCfg;
        splitCfg.processName = "split.exe";
        splitCfg.localPlayer = 0x112233;
        splitCfg.playerChain = { 0x10, 0x4 };
        splitCfg.coordBase = 0x445566;
        splitCfg.coordChain = { 0x14 };
        splitCfg.hpValueType = 2; // UInt16
        splitCfg.offHP = 0x20;
        splitCfg.offPosX = 0x240;
        splitCfg.offPosY = 0x244;
        splitCfg.entityListBase = 0x778899;
        splitCfg.entityListMode = 1;
        splitCfg.offVID = 0x10;
        assert(splitCfg.HasHpOffsets());
        assert(splitCfg.HasCoordOffsets());
        assert(!splitCfg.HasPlayerOffsets()); // legacy strict combined check untouched
        assert(splitCfg.HasEntityOffsets());  // allowed via split coordBase != 0

        const std::string iniPath = Metin2::Utf8FromPath(
            std::filesystem::temp_directory_path() / "m2bot_test_split_offsets.ini");
        assert(Metin2::SaveOffsetsIni(iniPath, splitCfg));
        Metin2::OffsetConfig loadedSplit;
        std::string errMsg;
        assert(Metin2::LoadOffsetsIni(iniPath, loadedSplit, &errMsg));
        assert(loadedSplit.coordBase == 0x445566ULL);
        assert(loadedSplit.coordChain == std::vector<uint64_t>{ 0x14ULL });
        assert(loadedSplit.entityListMode == 1);
        assert(loadedSplit.hpValueType == 2);
        std::filesystem::remove(Metin2::PathFromUtf8(iniPath));

        // Split entity slice skips offHP/offMaxHP checks
        const auto splitSlice = M2BotLogic::EntitySliceLayout::FromOffsets(loadedSplit);
        assert(splitSlice.canBatch);
        assert(M2BotLogic::ShouldIncludeEntity(loadedSplit, 0x9000, 0x8000, 0, 0, 500, 42000.0f, 38000.0f, 0, 0));
        assert(!M2BotLogic::ShouldIncludeEntity(loadedSplit, 0x9000, 0x8000, 0, 0, 0, 42000.0f, 38000.0f, 0, 0));

        // Encrypted-HP mode (coordBase + offPosX/Y + entityListBase without offVID or offHP)
        Metin2::OffsetConfig coordOnlyCfg;
        coordOnlyCfg.coordBase = 0x445566;
        coordOnlyCfg.offPosX = 0x1704;
        coordOnlyCfg.offPosY = 0x1708;
        coordOnlyCfg.entityListBase = 0x778899;
        coordOnlyCfg.entityListMode = 1;
        assert(coordOnlyCfg.EffectiveEntityOffPosX() == 0x1704ULL);
        assert(coordOnlyCfg.EffectiveEntityOffPosY() == 0x1708ULL);
        coordOnlyCfg.entityOffPosX = 0x8F8;
        coordOnlyCfg.entityOffPosY = 0x8FC;
        coordOnlyCfg.entityListMode = 2; // MSVC std::unordered_map
        assert(coordOnlyCfg.EffectiveEntityOffPosX() == 0x8F8ULL);
        assert(coordOnlyCfg.EffectiveEntityOffPosY() == 0x8FCULL);
        assert(coordOnlyCfg.HasEntityOffsets());
        assert(coordOnlyCfg.HasPullOffsets());
        const auto coordOnlySlice = M2BotLogic::EntitySliceLayout::FromOffsets(coordOnlyCfg);
        assert(coordOnlySlice.canBatch);
        assert(coordOnlySlice.minOffset == 0x8F8ULL);
        assert(M2BotLogic::ShouldIncludeEntity(coordOnlyCfg, 0x9000, 0x8000, 0, 0, 0, 121730.0f, -49921.0f, 0, 0));

        const std::string entOffIni = Metin2::Utf8FromPath(
            std::filesystem::temp_directory_path() / "m2bot_test_entity_off_pos.ini");
        assert(Metin2::SaveOffsetsIni(entOffIni, coordOnlyCfg));
        Metin2::OffsetConfig loadedEntOff;
        assert(Metin2::LoadOffsetsIni(entOffIni, loadedEntOff, &errMsg));
        assert(loadedEntOff.entityListMode == 2);
        assert(loadedEntOff.entityOffPosX == 0x8F8ULL);
        assert(loadedEntOff.entityOffPosY == 0x8FCULL);
        assert(loadedEntOff.EffectiveEntityOffPosX() == 0x8F8ULL);
        assert(loadedEntOff.EffectiveEntityOffPosY() == 0x8FCULL);
        std::filesystem::remove(Metin2::PathFromUtf8(entOffIni));

        // DecodeHpFromBytes for UInt32(0), Float32(1), UInt16(2), Float64(3)
        uint32_t outHp = 0;
        uint32_t u32Raw = 3150u;
        assert(M2BotLogic::DecodeHpFromBytes(reinterpret_cast<const uint8_t*>(&u32Raw), 4, 0, outHp) && outHp == 3150u);
        float f32Raw = 2872.4f;
        assert(M2BotLogic::DecodeHpFromBytes(reinterpret_cast<const uint8_t*>(&f32Raw), 4, 1, outHp) && outHp == 2872u);
        float negFloat = -10.0f;
        assert(!M2BotLogic::DecodeHpFromBytes(reinterpret_cast<const uint8_t*>(&negFloat), 4, 1, outHp));
        uint16_t u16Raw = 4120u;
        assert(M2BotLogic::DecodeHpFromBytes(reinterpret_cast<const uint8_t*>(&u16Raw), 2, 2, outHp) && outHp == 4120u);
        double f64Raw = 5432.8;
        assert(M2BotLogic::DecodeHpFromBytes(reinterpret_cast<const uint8_t*>(&f64Raw), 8, 3, outHp) && outHp == 5433u);

        // False-positive UI viewport dimensions (< 1500) must NOT trigger HasValidCoordPairInBuffer or DetectPlayerStructFields
        std::vector<uint8_t> uiSnap(128, 0);
        std::vector<uint8_t> uiLive(128, 0);
        const float uiW0 = 800.0f, uiH0 = 600.0f;
        const float uiW1 = 1024.0f, uiH1 = 768.0f;
        std::memcpy(uiSnap.data() + 0x20, &uiW0, 4);
        std::memcpy(uiSnap.data() + 0x24, &uiH0, 4);
        std::memcpy(uiLive.data() + 0x20, &uiW1, 4);
        std::memcpy(uiLive.data() + 0x24, &uiH1, 4);
        // Non-adjacent unrelated big floats far apart
        const float bigA0 = 5000.0f, bigB0 = 9000.0f;
        const float bigA1 = 5200.0f, bigB1 = 9200.0f;
        std::memcpy(uiSnap.data() + 0x10, &bigA0, 4);
        std::memcpy(uiSnap.data() + 0x50, &bigB0, 4);
        std::memcpy(uiLive.data() + 0x10, &bigA1, 4);
        std::memcpy(uiLive.data() + 0x50, &bigB1, 4);
        assert(!M2BotLogic::HasValidCoordPairInBuffer(uiLive.data(), uiLive.size()));
        const auto uiRows = M2BotLogic::DecodeStructRows(uiLive.data(), uiLive.size(), uiSnap.data(), uiSnap.size());
        const auto uiSugg = M2BotLogic::DetectPlayerStructFields(uiRows, 0x08ULL);
        assert(!uiSugg.foundXY); // no false-positive non-adjacent or <1500 fallback!

        // X, Z, Y (+8 gap) detection
        std::vector<uint8_t> xzySnap(128, 0);
        std::vector<uint8_t> xzyLive(128, 0);
        const float px0 = 42150.0f, pz0 = 120.0f, py0 = 38420.0f;
        const float px1 = 42400.0f, pz1 = 122.0f, py1 = 38680.0f;
        std::memcpy(xzySnap.data() + 0x30, &px0, 4);
        std::memcpy(xzySnap.data() + 0x34, &pz0, 4);
        std::memcpy(xzySnap.data() + 0x38, &py0, 4);
        std::memcpy(xzyLive.data() + 0x30, &px1, 4);
        std::memcpy(xzyLive.data() + 0x34, &pz1, 4);
        std::memcpy(xzyLive.data() + 0x38, &py1, 4);
        const auto xzyRows = M2BotLogic::DecodeStructRows(xzyLive.data(), xzyLive.size(), xzySnap.data(), xzySnap.size());
        const auto xzySugg = M2BotLogic::DetectPlayerStructFields(xzyRows, 0x10ULL);
        assert(xzySugg.foundXY && xzySugg.offPosX == 0x30ULL && xzySugg.offPosY == 0x38ULL);

        // ScanBufferForCoordPairs & EvaluateCoordPairMovement
        std::vector<uint8_t> coordMem(64, 0);
        std::memcpy(coordMem.data() + 0x18, &px0, 4);
        std::memcpy(coordMem.data() + 0x1C, &py0, 4);
        std::vector<M2BotLogic::CoordPairCandidate> coordCands;
        M2BotLogic::ScanBufferForCoordPairs(0x30000000ULL, coordMem.data(), coordMem.size(), 100, coordCands);
        assert(coordCands.size() == 1 && coordCands[0].address == 0x30000018ULL);
        assert(M2BotLogic::EvaluateCoordPairMovement(px0, py0, px1, py1));
        assert(!M2BotLogic::EvaluateCoordPairMovement(px0, py0, px0, py0)); // stationary rejected

        // ShouldAutoLockHpCandidate requires >=2 decreases OR increase OR sibling MaxHP & score >= 430
        M2BotLogic::AutoHpScoredCandidate singleHit{};
        singleHit.track.decreaseCount = 1;
        singleHit.score = 400;
        assert(!M2BotLogic::ShouldAutoLockHpCandidate(singleHit));

        M2BotLogic::AutoHpScoredCandidate verifiedTrack{};
        verifiedTrack.track.address = 0x10001000ULL;
        verifiedTrack.track.decreaseCount = 2;
        verifiedTrack.siblingMaxHpAddress = 0x10001004ULL;
        verifiedTrack.score = 520;
        assert(M2BotLogic::ShouldAutoLockHpCandidate(verifiedTrack));
    }

    // 12. Pointer stability scoring, ASCII coord string rejection, IsCoordPairStatic, & noisy AutoWatch filtering
    {
        // Depth-3 fully stable chain must beat depth-1 unstable-base and volatile-value chains
        M2BotLogic::PointerChainCandidate unstableBase{ 0x1000, { 0x10 }, 0x20, 0x7000, 2872, 0.f, true, false, false, false, false, 1, 0, {} };
        M2BotLogic::PointerChainCandidate volatileVal{ 0x1010, { 0x10 }, 0x20, 0x7100, 2872, 0.f, true, false, false, true, false, 5, 4, {} };
        M2BotLogic::PointerChainCandidate stableDeep{ 0x2000, { 0x10, 0x20 }, 0x30, 0x8000, 2872, 0.f, true, true, true, true, true, 5, 0, {} };

        assert(M2BotLogic::ComputePointerChainComplexityScore(stableDeep) <
               M2BotLogic::ComputePointerChainComplexityScore(volatileVal));
        assert(M2BotLogic::ComputePointerChainComplexityScore(volatileVal) <
               M2BotLogic::ComputePointerChainComplexityScore(unstableBase));

        // 4-byte printable ASCII strings whose float bits fall in [1500..2000000] (e.g. "AAAF" = 12368.31f) must be rejected
        assert(M2BotLogic::IsPrintableAsciiQuad(0x46414141u)); // "AAAF"
        assert(!M2BotLogic::IsPrintableAsciiQuad(0x4724AE00u)); // 42158.0f -> 0x00 is NUL

        std::vector<uint8_t> asciiMem(64, 0);
        const char* fakeText = "AAAFBBBF"; // 2 adjacent ASCII quads both decoding to ~12368f & ~16466f!
        std::memcpy(asciiMem.data() + 0x10, fakeText, 8);
        assert(!M2BotLogic::HasValidCoordPairInBuffer(asciiMem.data(), asciiMem.size()));
        std::vector<M2BotLogic::CoordPairCandidate> asciiCoords;
        M2BotLogic::ScanBufferForCoordPairs(0x40000000ULL, asciiMem.data(), asciiMem.size(), 100, asciiCoords);
        assert(asciiCoords.empty());

        // IsCoordPairStatic rejects jittering timers/cameras and accepts stationary coordinates
        assert(M2BotLogic::IsCoordPairStatic(42150.0f, 38420.0f, 42150.01f, 38420.00f, 0.05f));
        assert(!M2BotLogic::IsCoordPairStatic(42150.0f, 38420.0f, 42152.5f, 38420.0f, 0.05f));
        assert(!M2BotLogic::IsCoordPairStatic(42150.0f, 38420.0f, 42150.0f, 38900.0f, 0.05f));

        // Noisy / rapidly flipping AutoWatch track (>= 16 flips) and unaligned non-sibling track must be rejected
        M2BotLogic::ScanCandidate noisyCand{};
        noisyCand.address = 0x50002000ULL;
        noisyCand.rawUInt32 = 2872u;
        noisyCand.detectedType = M2BotLogic::ScanValueType::UInt32;
        auto noisyTrack = M2BotLogic::MakeAutoHpTrack(noisyCand);
        for (int k = 0; k < 9; ++k) {
            M2BotLogic::UpdateAutoHpTrackSample(noisyTrack, 2700u, 0.0f);
            M2BotLogic::UpdateAutoHpTrackSample(noisyTrack, 2872u, 0.0f);
        }
        assert(noisyTrack.decreaseCount >= 9 && noisyTrack.increaseCount >= 8);

        M2BotLogic::ScanCandidate cleanCand{};
        cleanCand.address = 0x50003000ULL;
        cleanCand.rawUInt32 = 2872u;
        cleanCand.detectedType = M2BotLogic::ScanValueType::UInt32;
        auto cleanTrack = M2BotLogic::MakeAutoHpTrack(cleanCand);
        M2BotLogic::UpdateAutoHpTrackSample(cleanTrack, 2650u, 0.0f);
        M2BotLogic::UpdateAutoHpTrackSample(cleanTrack, 2410u, 0.0f);

        const auto ranked = M2BotLogic::RankAutoHpTracks({ noisyTrack, cleanTrack }, 8);
        assert(ranked.size() == 2 && ranked[0].track.address == cleanCand.address);

        M2BotLogic::AutoHpScoredCandidate noisyScored = ranked[1];
        noisyScored.score = 650;
        assert(!M2BotLogic::ShouldAutoLockHpCandidate(noisyScored));

        M2BotLogic::AutoHpScoredCandidate oddUnaligned{};
        oddUnaligned.track.address = 0x50003001ULL;
        oddUnaligned.track.decreaseCount = 2;
        oddUnaligned.score = 600;
        assert(!M2BotLogic::ShouldAutoLockHpCandidate(oddUnaligned));

        // 2782 -> 17440 wild spike must be eliminated; 2782 -> 2700 -> 2784 must lose to 2782 -> 2700 -> 2782;
        // single-tick drop without MaxHP sibling & UInt16 without sibling must NOT auto-lock
        M2BotLogic::ScanCandidate cSpike{};
        cSpike.address = 0x50004000ULL;
        cSpike.rawUInt32 = 2782u;
        cSpike.detectedType = M2BotLogic::ScanValueType::UInt32;
        auto tSpike = M2BotLogic::MakeAutoHpTrack(cSpike);
        M2BotLogic::UpdateAutoHpTrackSample(tSpike, 17440u, 0.0f);
        assert(tSpike.eliminated);

        M2BotLogic::ScanCandidate cOver{};
        cOver.address = 0x50005000ULL;
        cOver.rawUInt32 = 2782u;
        cOver.detectedType = M2BotLogic::ScanValueType::UInt32;
        auto tOver = M2BotLogic::MakeAutoHpTrack(cOver);
        M2BotLogic::UpdateAutoHpTrackSample(tOver, 2700u, 0.0f);
        M2BotLogic::UpdateAutoHpTrackSample(tOver, 2650u, 0.0f);
        M2BotLogic::UpdateAutoHpTrackSample(tOver, 2784u, 0.0f);

        M2BotLogic::ScanCandidate cReal{};
        cReal.address = 0x50006000ULL;
        cReal.rawUInt32 = 2782u;
        cReal.detectedType = M2BotLogic::ScanValueType::UInt32;
        auto tReal = M2BotLogic::MakeAutoHpTrack(cReal);
        M2BotLogic::UpdateAutoHpTrackSample(tReal, 2700u, 0.0f);
        M2BotLogic::UpdateAutoHpTrackSample(tReal, 2650u, 0.0f);
        M2BotLogic::UpdateAutoHpTrackSample(tReal, 2782u, 0.0f);

        const auto hpRank = M2BotLogic::RankAutoHpTracks({ tSpike, tOver, tReal }, 8);
        assert(hpRank.size() == 2 && hpRank[0].track.address == cReal.address);
        assert(M2BotLogic::ShouldAutoLockHpCandidate(hpRank[0]));

        M2BotLogic::AutoHpScoredCandidate oneDropNoSib{};
        oneDropNoSib.track.address = 0x50007000ULL;
        oneDropNoSib.track.detectedType = M2BotLogic::ScanValueType::UInt32;
        oneDropNoSib.track.initialU32 = 2782u;
        oneDropNoSib.track.minU32 = 2781u; // 1-HP jitter only, not a real damage hit
        oneDropNoSib.track.maxU32 = 2782u;
        oneDropNoSib.track.decreaseCount = 1;
        oneDropNoSib.track.increaseCount = 1;
        oneDropNoSib.score = 700;
        assert(!M2BotLogic::ShouldAutoLockHpCandidate(oneDropNoSib));

        // Significant drop + regeneration (2872 -> 2510 -> 2680) without MaxHP sibling SHOULD auto-lock
        M2BotLogic::ScanCandidate cSingleHitRegen{};
        cSingleHitRegen.address = 0x50007500ULL;
        cSingleHitRegen.rawUInt32 = 2872u;
        cSingleHitRegen.detectedType = M2BotLogic::ScanValueType::UInt32;
        auto tSingleHitRegen = M2BotLogic::MakeAutoHpTrack(cSingleHitRegen);
        M2BotLogic::UpdateAutoHpTrackSample(tSingleHitRegen, 2510u, 0.0f);
        M2BotLogic::UpdateAutoHpTrackSample(tSingleHitRegen, 2680u, 0.0f);
        const auto singleHitRank = M2BotLogic::RankAutoHpTracks({ tSingleHitRegen }, 4);
        assert(singleHitRank.size() == 1 && M2BotLogic::ShouldAutoLockHpCandidate(singleHitRank[0]));

        // Manual 2872 -> die (0) narrowing with tight float tolerance (0.05f)
        M2BotLogic::ScanCandidate deadInt{ 0x50007600ULL, 2872u, 0.0f, 0.0, false, 0, M2BotLogic::ScanValueType::UInt32 };
        M2BotLogic::ScanCandidate deadU16{ 0x50007610ULL, 2872u, 0.0f, 0.0, false, 0, M2BotLogic::ScanValueType::UInt16 };
        M2BotLogic::ScanCandidate deadF32{ 0x50007620ULL, 0u, 2872.0f, 0.0, false, 0, M2BotLogic::ScanValueType::Float32 };
        assert(M2BotLogic::EvaluateScanCandidate(deadInt, M2BotLogic::ScanValueType::AutoAll, M2BotLogic::ScanCompareMode::Exact, 0u, 0.0f, 0u, 0.0f, 0.05f));
        assert(M2BotLogic::EvaluateScanCandidate(deadU16, M2BotLogic::ScanValueType::AutoAll, M2BotLogic::ScanCompareMode::Exact, 0u, 0.0f, 0u, 0.0f, 0.05f));
        assert(M2BotLogic::EvaluateScanCandidate(deadF32, M2BotLogic::ScanValueType::AutoAll, M2BotLogic::ScanCompareMode::Exact, 0u, 0.0f, 0u, 0.0f, 0.05f));
        assert(!M2BotLogic::EvaluateScanCandidate(deadF32, M2BotLogic::ScanValueType::AutoAll, M2BotLogic::ScanCompareMode::Exact, 0u, 0.45f, 0u, 0.0f, 0.05f));

        // Smooth regenerating [SABIT] pointer chain (valueStable=true, valueChanges=4) must still outrank volatile chain
        M2BotLogic::PointerChainCandidate regenStable{ 0x3000, { 0x10 }, 0x40, 0x9000, 2680, 0.f, true, false, false, true, true, 5, 4, {} };
        assert(M2BotLogic::ComputePointerChainComplexityScore(regenStable) <
               M2BotLogic::ComputePointerChainComplexityScore(volatileVal));

        M2BotLogic::AutoHpScoredCandidate u16NoSib{};
        u16NoSib.track.address = 0x50008000ULL;
        u16NoSib.track.detectedType = M2BotLogic::ScanValueType::UInt16;
        u16NoSib.track.initialU32 = 2782u;
        u16NoSib.track.maxU32 = 2782u;
        u16NoSib.track.decreaseCount = 2;
        u16NoSib.score = 600;
        assert(!M2BotLogic::ShouldAutoLockHpCandidate(u16NoSib));
    }
}

void TestSpManaDetectionAndOffsets() {
    // 1. HasManaOffsets allows OffMP without OffMaxMP and supports split ManaBase
    Metin2::OffsetConfig cfg{};
    assert(!cfg.HasManaOffsets());
    cfg.localPlayer = 0x12340ULL;
    cfg.offMP = 0x58ULL;
    assert(cfg.HasManaOffsets());

    Metin2::OffsetConfig splitCfg{};
    splitCfg.manaBase = 0x22000ULL;
    splitCfg.manaChain = { 0x10ULL, 0x24ULL };
    splitCfg.offMP = 0x4CULL;
    splitCfg.offMaxMP = 0x50ULL;
    assert(splitCfg.HasManaOffsets());

    // 2. INI round-trip for ManaBase & ManaChain
    const std::string iniPath = Metin2::Utf8FromPath(
        std::filesystem::temp_directory_path() / "test_m2bot_mana.ini");
    assert(Metin2::SaveOffsetsIni(iniPath, splitCfg));
    Metin2::OffsetConfig loaded{};
    std::string err;
    assert(Metin2::LoadOffsetsIni(iniPath, loaded, &err));
    assert(loaded.manaBase == splitCfg.manaBase);
    assert(loaded.manaChain == splitCfg.manaChain);
    assert(loaded.offMP == splitCfg.offMP);
    assert(loaded.offMaxMP == splitCfg.offMaxMP);
    std::filesystem::remove(Metin2::PathFromUtf8(iniPath));

    // 3. DetectPlayerSpFields skips HP/MaxHP/XY/VID and picks SP drop + unchanged MaxSP sibling
    std::vector<uint8_t> spSnap(128, 0);
    std::vector<uint8_t> spLive(128, 0);
    const uint32_t hp0 = 2872u, hp1 = 2750u, maxHp = 2872u;
    const uint32_t sp0 = 1240u, sp1 = 1090u, maxSp = 1240u;
    std::memcpy(spSnap.data() + 0x10, &hp0, 4);
    std::memcpy(spSnap.data() + 0x14, &maxHp, 4);
    std::memcpy(spSnap.data() + 0x18, &sp0, 4);
    std::memcpy(spSnap.data() + 0x1C, &maxSp, 4);

    std::memcpy(spLive.data() + 0x10, &hp1, 4);
    std::memcpy(spLive.data() + 0x14, &maxHp, 4);
    std::memcpy(spLive.data() + 0x18, &sp1, 4);
    std::memcpy(spLive.data() + 0x1C, &maxSp, 4);

    const auto rows = M2BotLogic::DecodeStructRows(spLive.data(), spLive.size(), spSnap.data(), spSnap.size());
    M2BotLogic::PlayerStructSuggestion sugg{};
    M2BotLogic::DetectPlayerSpFields(rows, 0x10ULL, 0x14ULL, 0ULL, 0ULL, 0ULL, sugg);
    assert(sugg.foundSP);
    assert(sugg.offMP == 0x18ULL && sugg.sampleMP == 1090u);
    assert(sugg.offMaxMP == 0x1CULL && sugg.sampleMaxMP == 1240u);

    // 4. AutoManaPot rule checks manaValid & threshold
    M2BotLogic::BotSettings settings{};
    settings.autoManaPot = true;
    settings.manaThreshold = 45.0f;
    M2BotLogic::BotTelemetry tel{};
    tel.playerValid = true;
    tel.currentHP = 2872u;
    tel.manaValid = false;
    assert(!M2BotLogic::ShouldTriggerAutoManaPot(settings, tel));

    tel.manaValid = true;
    tel.currentMP = 400u;
    tel.maxMP = 1240u;
    tel.mpPercent = M2BotLogic::ComputeHpPercent(tel.currentMP, tel.maxMP);
    assert(M2BotLogic::ShouldTriggerAutoManaPot(settings, tel));
    tel.isDead = true;
    assert(!M2BotLogic::ShouldTriggerAutoManaPot(settings, tel));
}

void TestAutoHpAlignedScanAndSingleDropFallback() {
    // 1. alignedAutoOnly=true finds UInt32, Float32, Float64 at 4-byte offsets and UInt16 at even offsets,
    // while skipping odd-byte unaligned artifacts.
    std::vector<uint8_t> mem(48, 0);
    const uint32_t hpU32 = 2872u;
    const float hpF32 = 2872.0f;
    const double hpF64 = 2872.0;
    const uint16_t hpU16 = 2872u;
    std::memcpy(mem.data() + 0x04, &hpU32, 4);
    std::memcpy(mem.data() + 0x0C, &hpF32, 4);
    std::memcpy(mem.data() + 0x12, &hpU16, 2); // 2-byte aligned UInt16
    std::memcpy(mem.data() + 0x18, &hpF64, 8);
    std::memcpy(mem.data() + 0x21, &hpU32, 4); // odd unaligned: must be skipped

    std::vector<M2BotLogic::ScanCandidate> cands;
    M2BotLogic::ScanBufferForCandidates(
        0x20000000ULL, mem.data(), mem.size(),
        M2BotLogic::ScanValueType::AutoAll,
        2872u, 2872.0f, 1.0f,
        0x400000ULL, 0x10000u, 100, cands, true, true);
    bool sawU32 = false, sawF32 = false, sawU16 = false, sawF64 = false, sawOdd = false;
    for (const auto& c : cands) {
        if (c.address == 0x20000004ULL && c.detectedType == M2BotLogic::ScanValueType::UInt32) sawU32 = true;
        if (c.address == 0x20000021ULL) sawOdd = true;
        if (c.address == 0x2000000CULL && c.detectedType == M2BotLogic::ScanValueType::Float32) sawF32 = true;
        if (c.address == 0x20000012ULL && c.detectedType == M2BotLogic::ScanValueType::UInt16) sawU16 = true;
        if (c.address == 0x20000018ULL && c.detectedType == M2BotLogic::ScanValueType::Float64) sawF64 = true;
    }
    assert(sawU32 && sawF32 && sawU16 && sawF64 && !sawOdd);

    // 2. Sibling MaxHP up to 128 bytes away is detected (e.g. +96 bytes in large player struct)
    M2BotLogic::ScanCandidate hpCand{};
    hpCand.address = 0x30001000ULL;
    hpCand.rawUInt32 = 2872u;
    hpCand.detectedType = M2BotLogic::ScanValueType::UInt32;
    M2BotLogic::ScanCandidate maxCand{};
    maxCand.address = 0x30001060ULL; // +96 bytes away
    maxCand.rawUInt32 = 2872u;
    maxCand.detectedType = M2BotLogic::ScanValueType::UInt32;

    std::vector<M2BotLogic::AutoHpTrack> wideSiblingTracks = {
        M2BotLogic::MakeAutoHpTrack(hpCand),
        M2BotLogic::MakeAutoHpTrack(maxCand)
    };
    M2BotLogic::UpdateAutoHpTrackSample(wideSiblingTracks[0], 2700u, 0.0f);
    M2BotLogic::UpdateAutoHpTrackSample(wideSiblingTracks[1], 2872u, 0.0f);
    const auto rankedWide = M2BotLogic::RankAutoHpTracks(wideSiblingTracks, 8);
    assert(rankedWide.size() == 1);
    assert(rankedWide[0].siblingMaxHpAddress == 0x30001060ULL);
    assert(M2BotLogic::ShouldAutoLockHpCandidate(rankedWide[0]));

    // 3. Single real drop without sibling (MaxHP encrypted/distant, no regen yet):
    // ShouldAutoLockHpCandidate stays strict, while ShouldCommitAutoHpFallback accepts the drop.
    M2BotLogic::ScanCandidate singleDropCand{};
    singleDropCand.address = 0x40002000ULL;
    singleDropCand.rawUInt32 = 2872u;
    singleDropCand.detectedType = M2BotLogic::ScanValueType::UInt32;
    std::vector<M2BotLogic::AutoHpTrack> singleDropTracks = {
        M2BotLogic::MakeAutoHpTrack(singleDropCand)
    };
    M2BotLogic::UpdateAutoHpTrackSample(singleDropTracks[0], 2720u, 0.0f); // -152 HP single hit
    const auto rankedSingle = M2BotLogic::RankAutoHpTracks(singleDropTracks, 8);
    assert(rankedSingle.size() == 1);
    assert(!M2BotLogic::ShouldAutoLockHpCandidate(rankedSingle[0]));
    assert(M2BotLogic::ShouldCommitAutoHpFallback(rankedSingle[0]));

    // 4. Tiny 1-HP jitter without sibling must NOT pass fallback
    std::vector<M2BotLogic::AutoHpTrack> jitterTracks = {
        M2BotLogic::MakeAutoHpTrack(singleDropCand)
    };
    M2BotLogic::UpdateAutoHpTrackSample(jitterTracks[0], 2871u, 0.0f);
    const auto rankedJitter = M2BotLogic::RankAutoHpTracks(jitterTracks, 8);
    assert(rankedJitter.size() == 1);
    assert(!M2BotLogic::ShouldCommitAutoHpFallback(rankedJitter[0]));
}

void TestPointerChainMultiModuleAndVolatilityRules() {
    // 1. Main EXE chain outranks secondary DLL chain at identical depth/offset
    M2BotLogic::PointerChainCandidate exeCand{};
    exeCand.moduleRva = 0x123400ULL;
    exeCand.chainOffsets = { 0x10ULL, 0x18ULL };
    exeCand.structOffset = 0x540ULL;
    exeCand.verified = true;
    exeCand.baseStable = true;
    exeCand.valueStable = true;

    M2BotLogic::PointerChainCandidate dllCand = exeCand;
    dllCand.moduleName = "GameLib.dll";

    assert(M2BotLogic::ComputePointerChainComplexityScore(exeCand) <
           M2BotLogic::ComputePointerChainComplexityScore(dllCand));

    // 2. Normal HP combat fluctuations (3 reversals under hit+pot) stay [SABIT],
    // while wild multi-entity jumps or >=4 reversals mark [OYNAK]
    assert(!M2BotLogic::IsWildHpStepJump(2872ULL, 2510ULL));
    assert(M2BotLogic::IsWildHpStepJump(2872ULL, 999999ULL));
    assert(!M2BotLogic::ShouldMarkVerifyValueVolatile(3u, 4u, false, true, false));
    assert(M2BotLogic::ShouldMarkVerifyValueVolatile(3u, 4u, true, true, false));
    assert(M2BotLogic::ShouldMarkVerifyValueVolatile(4u, 4u, false, true, false));

    // 3. INI round-trip preserves optional *Module fields when set, and keeps default empty when unset
    Metin2::OffsetConfig modCfg{};
    modCfg.localPlayer = 0x45600ULL;
    modCfg.localPlayerModule = "GameLib.dll";
    modCfg.coordBase = 0x12000ULL;
    modCfg.coordBaseModule = "ClientCore.dll";
    modCfg.manaBase = 0x77880ULL;
    modCfg.manaBaseModule = "python27.dll";
    modCfg.offHP = 0x540ULL;
    modCfg.offMP = 0x544ULL;

    const std::string modIniPath = Metin2::Utf8FromPath(
        std::filesystem::temp_directory_path() / "test_m2bot_mod_offsets.ini");
    assert(Metin2::SaveOffsetsIni(modIniPath, modCfg));
    Metin2::OffsetConfig loadedMod{};
    std::string err;
    assert(Metin2::LoadOffsetsIni(modIniPath, loadedMod, &err));
    assert(loadedMod.localPlayerModule == "GameLib.dll");
    assert(loadedMod.coordBaseModule == "ClientCore.dll");
    assert(loadedMod.manaBaseModule == "python27.dll");
    std::filesystem::remove(Metin2::PathFromUtf8(modIniPath));
}

void TestAnalyticalOneShotDiscoveryEngine() {
    // 1. FindPointerMatchesInBuffer with stride=4 catches 4-byte aligned 64-bit pointers + 0x8000 offsets
    {
        std::vector<uint8_t> buf(32, 0);
        const uint64_t baseObj = 0x7FF620000000ULL;
        // Place 64-bit pointer at +0x04 (4-byte aligned, NOT 8-byte aligned!) and at +0x0D (unaligned noise)
        std::memcpy(buf.data() + 0x04, &baseObj, 8);
        std::memcpy(buf.data() + 0x0D, &baseObj, 8);

        const std::vector<uint64_t> targets = { baseObj + 0x6200ULL };
        std::vector<M2BotLogic::PointerMatch> matches;
        M2BotLogic::FindPointerMatchesInBuffer(
            0x7FF610000000ULL, buf.data(), buf.size(), 8, targets, 0x8000ULL, 32, matches, 4);
        assert(matches.size() == 1);
        assert(matches[0].pointerAddress == 0x7FF610000004ULL);
        assert(matches[0].offset == 0x6200ULL);
    }

    // 2. ScoreValueCandidateNeighborhood prefers real player struct (MaxHP + SP + X/Y) over bare value
    {
        std::vector<uint8_t> playerBuf(0x1000, 0);
        const uint64_t bufBase = 0x20000000ULL;
        const uint64_t hpAddr = bufBase + 0x500ULL;
        const uint32_t hpVal = 2450u;
        const uint32_t maxHpVal = 2872u;
        const uint32_t spVal = 1140u;
        const float px = 42150.0f;
        const float py = 38420.0f;
        std::memcpy(playerBuf.data() + 0x500, &hpVal, 4);
        std::memcpy(playerBuf.data() + 0x504, &maxHpVal, 4);
        std::memcpy(playerBuf.data() + 0x518, &spVal, 4);
        std::memcpy(playerBuf.data() + 0x640, &px, 4);
        std::memcpy(playerBuf.data() + 0x644, &py, 4);

        const auto playerProf = M2BotLogic::ScoreValueCandidateNeighborhood(
            hpAddr, hpVal, 0, bufBase, playerBuf.data(), playerBuf.size(), maxHpVal, spVal, false, true);
        assert(playerProf.matchedUserMaxHp);
        assert(playerProf.siblingMaxHpAddr == bufBase + 0x504ULL);
        assert(playerProf.matchedUserSp);
        assert(playerProf.siblingSpAddr == bufBase + 0x518ULL);
        assert(playerProf.hasCoordPair);

        std::vector<uint8_t> dummyBuf(0x200, 0);
        std::memcpy(dummyBuf.data() + 0x100, &hpVal, 4);
        const auto dummyProf = M2BotLogic::ScoreValueCandidateNeighborhood(
            0x30000100ULL, hpVal, 0, 0x30000000ULL, dummyBuf.data(), dummyBuf.size(), maxHpVal, spVal, false, false);
        assert(!dummyProf.matchedUserMaxHp && !dummyProf.matchedUserSp && !dummyProf.hasCoordPair);
        assert(playerProf.analyticScore > dummyProf.analyticScore + 1500);
    }

    // 3. ScorePass1ObjectBase & ComputePointerChainComplexityScore prioritize Vtable + Multi-Ref + XY + MaxHP
    {
        const uint16_t vtableObjScore = M2BotLogic::ScorePass1ObjectBase(
            0x20000100ULL, 0x500ULL, 4, 3, true, true, true);
        const uint16_t strayOffsetScore = M2BotLogic::ScorePass1ObjectBase(
            0x20000104ULL, 0x3800ULL, 4, 1, false, false, false);
        assert(vtableObjScore > strayOffsetScore + 1500u);

        M2BotLogic::PointerChainCandidate vtableCand{};
        vtableCand.moduleRva = 0x123400ULL;
        vtableCand.chainOffsets = { 0x10ULL };
        vtableCand.structOffset = 0x500ULL;
        vtableCand.verified = true;
        vtableCand.baseStable = true;
        vtableCand.valueStable = true;
        vtableCand.hasVtable = true;
        vtableCand.refCount = 3;
        vtableCand.hasCoordPair = true;
        vtableCand.hasSiblingMaxHp = true;

        M2BotLogic::PointerChainCandidate noVtableCand = vtableCand;
        noVtableCand.hasVtable = false;
        noVtableCand.refCount = 1;
        assert(M2BotLogic::ComputePointerChainComplexityScore(vtableCand) <
               M2BotLogic::ComputePointerChainComplexityScore(noVtableCand));
    }

    // 4. DetectAutoStructHintsInBuffer immediately discovers MaxHP, SP, and X/Y around OffHP
    {
        std::vector<uint8_t> structBuf(0x1000, 0);
        const uint32_t hp = 2450u;
        const uint32_t maxHp = 2872u;
        const uint32_t sp = 1140u;
        const uint32_t maxSp = 1240u;
        const float px = 42150.0f;
        const float py = 38420.0f;
        std::memcpy(structBuf.data() + 0x500, &hp, 4);
        std::memcpy(structBuf.data() + 0x504, &maxHp, 4);
        std::memcpy(structBuf.data() + 0x508, &sp, 4);
        std::memcpy(structBuf.data() + 0x50C, &maxSp, 4);
        std::memcpy(structBuf.data() + 0x620, &px, 4);
        std::memcpy(structBuf.data() + 0x624, &py, 4);

        const auto hints = M2BotLogic::DetectAutoStructHintsInBuffer(
            structBuf.data(), structBuf.size(), 0x500ULL, 0, hp, maxHp, sp);
        assert(hints.foundXY && hints.offPosX == 0x620ULL && hints.offPosY == 0x624ULL);
        assert(hints.foundMaxHp && hints.offMaxHP == 0x504ULL && hints.sampleMaxHp == maxHp);
        assert(hints.foundSP && hints.offMP == 0x508ULL && hints.sampleMP == sp);
    }

    // 5. ShouldMarkVerifyValueVolatile allows rapid combat changes when struct evidence (XY/MaxHP) exists,
    // while still rejecting wild multi-entity jumps
    {
        assert(!M2BotLogic::ShouldMarkVerifyValueVolatile(4u, 5u, false, true, false, true));
        assert(M2BotLogic::ShouldMarkVerifyValueVolatile(4u, 5u, false, true, false, false));
        assert(M2BotLogic::ShouldMarkVerifyValueVolatile(2u, 3u, true, true, false, true));
    }
}

void TestImage2RegressionFixes() {
    // 1. FindPointerMatchesInBuffer rejects unaligned pointedBase (e.g. 0x0D22E9C1)
    {
        std::vector<uint8_t> buf(32, 0);
        const uint32_t oddPtr = 0x0D22E9C1u;
        const uint32_t goodPtr = 0x0A302000u;
        std::memcpy(buf.data() + 0x00, &oddPtr, 4);
        std::memcpy(buf.data() + 0x08, &goodPtr, 4);

        const std::vector<uint64_t> targets = { 0x0A302100ULL, 0x0D22F18CULL };
        std::vector<M2BotLogic::PointerMatch> matches;
        M2BotLogic::FindPointerMatchesInBuffer(
            0x00800000ULL, buf.data(), buf.size(), 4, targets, 0x1000ULL, 64, matches);
        assert(matches.size() == 1);
        assert(matches[0].pointedBase == goodPtr);
        assert(matches[0].offset == 0x100ULL);
    }

    // 2. IsLikelyValidCoordFloatPair rejects negative X (-6996, -564509) while allowing Metin2 -Y
    {
        uint32_t rxBad = 0, ryBad = 0;
        const float fxBad = -6996.0f, fyBad = -564509.0f;
        std::memcpy(&rxBad, &fxBad, 4);
        std::memcpy(&ryBad, &fyBad, 4);
        assert(!M2BotLogic::IsLikelyValidCoordFloatPair(fxBad, fyBad, rxBad, ryBad));

        uint32_t rxOk = 0, ryOk = 0;
        const float fxOk = 475123.0f, fyOk = -920456.0f;
        std::memcpy(&rxOk, &fxOk, 4);
        std::memcpy(&ryOk, &fyOk, 4);
        assert(M2BotLogic::IsLikelyValidCoordFloatPair(fxOk, fyOk, rxOk, ryOk));
    }

    // 3. DetectAutoStructHintsInBuffer never infers MaxHP when knownHpVal == 0, odd OffHP, or overlapping bytes
    {
        std::vector<uint8_t> buf(0x1000, 0);
        const uint32_t bogusMax = 33554431u; // 0x01FFFFFF overlapping 0x7CB/0x7CC
        std::memcpy(buf.data() + 0x7CC, &bogusMax, 4);
        const float negX = -6996.0f, negY = -564509.0f;
        std::memcpy(buf.data() + 0x100, &negX, 4);
        std::memcpy(buf.data() + 0x104, &negY, 4);

        const auto h1 = M2BotLogic::DetectAutoStructHintsInBuffer(
            buf.data(), buf.size(), 0x7CBULL, 0, 0u, 0u, 0u);
        assert(!h1.foundMaxHp);
        assert(!h1.foundXY);

        // Even with valid aligned HP=1392, bogus 33554431 must be rejected as MaxHP
        const uint32_t hp = 1392u;
        std::memcpy(buf.data() + 0x500, &hp, 4);
        std::memcpy(buf.data() + 0x504, &bogusMax, 4);
        const auto h2 = M2BotLogic::DetectAutoStructHintsInBuffer(
            buf.data(), buf.size(), 0x500ULL, 0, hp, 0u, 0u);
        assert(!h2.foundMaxHp);
    }

    // 4. DetectPlayerStructFields & DetectPlayerSpFields reject bogus 16.7M SP & negative-X coords
    {
        std::vector<M2BotLogic::StructInspectRow> rows;
        M2BotLogic::StructInspectRow rx{};
        rx.offset = 0x100ULL;
        rx.hasSnapshot = true;
        rx.changedFromSnapshot = true;
        rx.looksLikeCoordChange = true;
        rx.f32Value = -6996.0f;
        rx.prevF32Value = -6850.0f;
        M2BotLogic::StructInspectRow ry{};
        ry.offset = 0x104ULL;
        ry.hasSnapshot = true;
        ry.changedFromSnapshot = true;
        ry.looksLikeCoordChange = true;
        ry.f32Value = -564509.0f;
        ry.prevF32Value = -564200.0f;
        M2BotLogic::StructInspectRow spBogus{};
        spBogus.offset = 0x7C0ULL;
        spBogus.hasSnapshot = true;
        spBogus.changedFromSnapshot = true;
        spBogus.prevU32Value = 16777227u;
        spBogus.u32Value = 2u;
        M2BotLogic::StructInspectRow maxSpBogus{};
        maxSpBogus.offset = 0x7D8ULL;
        maxSpBogus.hasSnapshot = true;
        maxSpBogus.changedFromSnapshot = false;
        maxSpBogus.u32Value = 19486295u;
        rows = { rx, ry, spBogus, maxSpBogus };

        auto sugg = M2BotLogic::DetectPlayerStructFields(rows, 0x500ULL, 0u);
        assert(!sugg.foundXY);
        assert(!sugg.foundMaxHp);
        M2BotLogic::DetectPlayerSpFields(rows, 0x500ULL, 0ULL, 0ULL, 0ULL, 0ULL, sugg);
        assert(!sugg.foundSP);
    }

    // 5. RankAutoHpTracks + ShouldAutoLockHpCandidate reject lastU32==0 timers in favor of live non-zero HP
    {
        M2BotLogic::AutoHpTrack deadZero{};
        deadZero.address = 0x2E42E600ULL;
        deadZero.detectedType = M2BotLogic::ScanValueType::UInt32;
        deadZero.initialU32 = 1392u;
        deadZero.lastU32 = 0u;
        deadZero.minU32 = 0u;
        deadZero.maxU32 = 1392u;
        deadZero.decreaseCount = 2;

        M2BotLogic::AutoHpTrack realHp{};
        realHp.address = 0x0A302058ULL;
        realHp.detectedType = M2BotLogic::ScanValueType::UInt32;
        realHp.initialU32 = 1392u;
        realHp.lastU32 = 1340u;
        realHp.minU32 = 1280u;
        realHp.maxU32 = 1392u;
        realHp.decreaseCount = 2;
        realHp.increaseCount = 1;

        M2BotLogic::AutoHpTrack realMaxHp{};
        realMaxHp.address = 0x0A30205CULL;
        realMaxHp.detectedType = M2BotLogic::ScanValueType::UInt32;
        realMaxHp.initialU32 = 1392u;
        realMaxHp.lastU32 = 1392u;
        realMaxHp.minU32 = 1392u;
        realMaxHp.maxU32 = 1392u;

        const auto ranked = M2BotLogic::RankAutoHpTracks({ deadZero, realHp, realMaxHp }, 10);
        assert(!ranked.empty());
        assert(ranked[0].track.address == realHp.address);
        assert(M2BotLogic::ShouldAutoLockHpCandidate(ranked[0]));
        for (const auto& r : ranked) {
            if (r.track.address == deadZero.address) {
                assert(!M2BotLogic::ShouldAutoLockHpCandidate(r));
            }
        }
    }

    // 6. ComputePointerChainComplexityScore strictly favors main EXE & aligned OffHP over DLL + odd offset
    {
        M2BotLogic::PointerChainCandidate exeCand{};
        exeCand.moduleRva = 0x384998ULL;
        exeCand.chainOffsets = { 0x10ULL };
        exeCand.structOffset = 0x500ULL;
        exeCand.verified = true;
        exeCand.baseStable = true;
        exeCand.valueStable = true;

        M2BotLogic::PointerChainCandidate dllOddCand = exeCand;
        dllOddCand.moduleName = "helper.dll";
        dllOddCand.structOffset = 0x7CBULL;
        assert(M2BotLogic::ComputePointerChainComplexityScore(exeCand) <
               M2BotLogic::ComputePointerChainComplexityScore(dllOddCand));
    }
}

void TestImage3RegressionFixes() {
    // 1. UInt16 wild crash (29333 -> 1 as in image-3.png 0xDB2F374) is eliminated & never chosen over real Int HP
    {
        assert(M2BotLogic::IsWildHpStepJump(29333ULL, 1ULL));
        assert(!M2BotLogic::IsWildHpStepJump(29333ULL, 25000ULL));

        M2BotLogic::ScanCandidate u16CrashCand{};
        u16CrashCand.address = 0x0DB2F374ULL;
        u16CrashCand.rawUInt32 = 29333u;
        u16CrashCand.detectedType = M2BotLogic::ScanValueType::UInt16;
        auto u16Crash = M2BotLogic::MakeAutoHpTrack(u16CrashCand);
        M2BotLogic::UpdateAutoHpTrackSample(u16Crash, 1u, 0.0f);
        assert(u16Crash.eliminated);

        // Even if constructed manually without UpdateAutoHpTrackSample, ranking + lock/fallback must reject tiny crash
        M2BotLogic::AutoHpTrack u16Tiny = M2BotLogic::MakeAutoHpTrack(u16CrashCand);
        u16Tiny.lastU32 = 1u;
        u16Tiny.minU32 = 1u;
        u16Tiny.decreaseCount = 1;

        M2BotLogic::ScanCandidate u32HpCand{};
        u32HpCand.address = 0x0D971000ULL;
        u32HpCand.rawUInt32 = 29333u;
        u32HpCand.detectedType = M2BotLogic::ScanValueType::UInt32;
        auto realHp = M2BotLogic::MakeAutoHpTrack(u32HpCand);
        M2BotLogic::UpdateAutoHpTrackSample(realHp, 29320u, 0.0f); // -13 HP drop (realistic partial hit on 29,333 HP)

        M2BotLogic::ScanCandidate u32MaxCand{};
        u32MaxCand.address = 0x0D971004ULL;
        u32MaxCand.rawUInt32 = 29333u;
        u32MaxCand.detectedType = M2BotLogic::ScanValueType::UInt32;
        auto realMax = M2BotLogic::MakeAutoHpTrack(u32MaxCand);
        M2BotLogic::UpdateAutoHpTrackSample(realMax, 29333u, 0.0f);

        // Unrelated nearby UInt16 neighbor overlapping 0x0DB2F374 + 2 (must NOT match as sibling MaxHP)
        M2BotLogic::ScanCandidate overlapSibCand{};
        overlapSibCand.address = 0x0DB2F376ULL;
        overlapSibCand.rawUInt32 = 29333u;
        overlapSibCand.detectedType = M2BotLogic::ScanValueType::UInt16;
        auto overlapSib = M2BotLogic::MakeAutoHpTrack(overlapSibCand);
        M2BotLogic::UpdateAutoHpTrackSample(overlapSib, 29333u, 0.0f);

        const auto ranked = M2BotLogic::RankAutoHpTracks({ u16Tiny, overlapSib, realHp, realMax }, 10);
        assert(!ranked.empty());
        assert(ranked[0].track.address == realHp.address);
        assert(ranked[0].siblingMaxHpAddress == realMax.address);
        assert(M2BotLogic::ShouldAutoLockHpCandidate(ranked[0]));
        assert(M2BotLogic::ShouldCommitAutoHpFallback(ranked[0]));
        for (const auto& r : ranked) {
            if (r.track.address == u16Tiny.address) {
                assert(!M2BotLogic::ShouldAutoLockHpCandidate(r));
                assert(!M2BotLogic::ShouldCommitAutoHpFallback(r));
            }
        }
    }

    // 2. ScoreValueCandidateNeighborhood must NOT let live=1 claim userMaxHp=16370 and must penalize UInt16
    {
        std::vector<uint8_t> buf(256, 0);
        const uint16_t tinyHp = 1u;
        const uint16_t maxHp = 16370u;
        std::memcpy(buf.data() + 0x40, &tinyHp, 2);
        std::memcpy(buf.data() + 0x4A, &maxHp, 2);
        const auto prof = M2BotLogic::ScoreValueCandidateNeighborhood(
            0x0DB2F374ULL, 1u, 2, 0x0DB2F334ULL, buf.data(), buf.size(), 16370u, 0u, false, false);
        assert(!prof.matchedUserMaxHp);
        assert(prof.analyticScore < 100);
    }

    // 3. Single-axis movement (North/South or East/West) & (X, Z, Y) +8 coord pairs
    {
        assert(M2BotLogic::EvaluateCoordPairMovement(42150.0f, 38420.0f, 42380.0f, 38420.0f));
        assert(M2BotLogic::EvaluateCoordPairMovement(42150.0f, 38420.0f, 42150.0f, 38640.0f));
        assert(!M2BotLogic::EvaluateCoordPairMovement(42150.0f, 38420.0f, 42155.0f, 38422.0f));

        std::vector<uint8_t> mem(64, 0);
        const float px = 51200.0f, pz = 215.0f, py = 64800.0f;
        std::memcpy(mem.data() + 0x10, &px, 4);
        std::memcpy(mem.data() + 0x14, &pz, 4);
        std::memcpy(mem.data() + 0x18, &py, 4);
        assert(M2BotLogic::HasValidCoordPairInBuffer(mem.data(), mem.size()));

        std::vector<M2BotLogic::CoordPairCandidate> pairs;
        M2BotLogic::ScanBufferForCoordPairs(0x20001000ULL, mem.data(), mem.size(), 32, pairs);
        bool foundXzy = false;
        for (const auto& p : pairs) {
            if (p.address == 0x20001010ULL && p.pairGap == 8u &&
                std::abs(p.initialX - px) < 0.1f && std::abs(p.initialY - py) < 0.1f) {
                foundXzy = true;
            }
        }
        assert(foundXzy);

        // Single-axis movement inside LocalPlayer struct snapshot
        std::vector<uint8_t> snap(128, 0), live(128, 0);
        const float pyMoved = 65120.0f;
        std::memcpy(snap.data() + 0x20, &px, 4);
        std::memcpy(snap.data() + 0x24, &pz, 4);
        std::memcpy(snap.data() + 0x28, &py, 4);
        std::memcpy(live.data() + 0x20, &px, 4);
        std::memcpy(live.data() + 0x24, &pz, 4);
        std::memcpy(live.data() + 0x28, &pyMoved, 4);
        const auto rows = M2BotLogic::DecodeStructRows(live.data(), live.size(), snap.data(), snap.size());
        const auto sugg = M2BotLogic::DetectPlayerStructFields(rows, 0ULL, 0u);
        assert(sugg.foundXY && sugg.offPosX == 0x20ULL && sugg.offPosY == 0x28ULL);
    }
}

void TestAutoHpDamageAndFallbackImprovements() {
    // 1. Large genuine hit (29333 -> 2500, >8x drop) and death (29333 -> 0 -> 15000) must NOT be eliminated
    M2BotLogic::ScanCandidate cBig{};
    cBig.address = 0x1780301CULL;
    cBig.rawUInt32 = 29333u;
    cBig.detectedType = M2BotLogic::ScanValueType::UInt32;
    auto bigTrack = M2BotLogic::MakeAutoHpTrack(cBig);
    M2BotLogic::UpdateAutoHpTrackSample(bigTrack, 2500u, 0.0f);
    assert(!bigTrack.eliminated);
    assert(bigTrack.decreaseCount == 1u);
    assert(bigTrack.lastU32 == 2500u);
    M2BotLogic::UpdateAutoHpTrackSample(bigTrack, 0u, 0.0f);
    assert(!bigTrack.eliminated);
    assert(bigTrack.decreaseCount == 2u);
    M2BotLogic::UpdateAutoHpTrackSample(bigTrack, 15000u, 0.0f);
    assert(!bigTrack.eliminated);
    assert(bigTrack.increaseCount == 1u);

    M2BotLogic::ScanCandidate cSibMax{};
    cSibMax.address = 0x17803020ULL;
    cSibMax.rawUInt32 = 29333u;
    cSibMax.detectedType = M2BotLogic::ScanValueType::UInt32;
    auto sibMaxTrack = M2BotLogic::MakeAutoHpTrack(cSibMax);

    std::vector<M2BotLogic::AutoHpTrack> tracks = { bigTrack, sibMaxTrack };
    const auto ranked = M2BotLogic::RankAutoHpTracks(tracks, 8);
    assert(!ranked.empty());
    assert(ranked[0].track.address == cBig.address);
    assert(ranked[0].siblingMaxHpAddress == cSibMax.address);
    assert(M2BotLogic::ShouldAutoLockHpCandidate(ranked[0]));
    assert(M2BotLogic::ShouldCommitAutoHpFallback(ranked[0]));

    // 2. Starting scan slightly below MaxHP (29000 -> 29333 regen -> 28500 -> 28600) must still lock
    M2BotLogic::ScanCandidate cSlightlyLow{};
    cSlightlyLow.address = 0x18004010ULL;
    cSlightlyLow.rawUInt32 = 29000u;
    cSlightlyLow.detectedType = M2BotLogic::ScanValueType::UInt32;
    auto tRegen = M2BotLogic::MakeAutoHpTrack(cSlightlyLow);
    M2BotLogic::UpdateAutoHpTrackSample(tRegen, 29333u, 0.0f);
    M2BotLogic::UpdateAutoHpTrackSample(tRegen, 28500u, 0.0f);
    M2BotLogic::UpdateAutoHpTrackSample(tRegen, 28600u, 0.0f);
    assert(!tRegen.eliminated);

    M2BotLogic::ScanCandidate cMax{};
    cMax.address = 0x18004014ULL;
    cMax.rawUInt32 = 29333u;
    cMax.detectedType = M2BotLogic::ScanValueType::UInt32;
    auto tMax = M2BotLogic::MakeAutoHpTrack(cMax);
    std::vector<M2BotLogic::AutoHpTrack> regenTracks = { tRegen, tMax };
    const auto regenRanked = M2BotLogic::RankAutoHpTracks(regenTracks, 8);
    assert(!regenRanked.empty());
    assert(regenRanked[0].track.address == cSlightlyLow.address);
    assert(M2BotLogic::ShouldAutoLockHpCandidate(regenRanked[0]));
    assert(M2BotLogic::ShouldCommitAutoHpFallback(regenRanked[0]));

    // 3. Active combat with 20 flips (< 32) must still qualify for fallback commit
    M2BotLogic::ScanCandidate cCombat{};
    cCombat.address = 0x19005010ULL;
    cCombat.rawUInt32 = 29333u;
    cCombat.detectedType = M2BotLogic::ScanValueType::UInt32;
    auto tCombat = M2BotLogic::MakeAutoHpTrack(cCombat);
    for (int i = 0; i < 10; ++i) {
        M2BotLogic::UpdateAutoHpTrackSample(tCombat, 28000u - static_cast<uint32_t>(i * 100), 0.0f);
        M2BotLogic::UpdateAutoHpTrackSample(tCombat, 28200u - static_cast<uint32_t>(i * 100), 0.0f);
    }
    assert(tCombat.decreaseCount + tCombat.increaseCount == 20u);
    std::vector<M2BotLogic::AutoHpTrack> combatTracks = { tCombat };
    const auto combatRanked = M2BotLogic::RankAutoHpTracks(combatTracks, 4);
    assert(!combatRanked.empty());
    assert(M2BotLogic::ShouldCommitAutoHpFallback(combatRanked[0]));
}

void TestNoIdleFalseLockOrBogusMaxHpSp() {
    // 1. HP=2908 with bogus 8704 nearby (no userMaxHp hint) must NEVER guess 8704 as MaxHP
    {
        std::vector<uint8_t> buf(0x400, 0);
        const uint32_t hp = 2908u;
        const uint32_t bogus8704 = 8704u;
        const uint32_t bogusSp15903 = 15903u;
        std::memcpy(buf.data() + 0x100, &hp, 4);
        std::memcpy(buf.data() + 0x108, &bogus8704, 4);
        std::memcpy(buf.data() + 0x120, &bogusSp15903, 4);

        const auto prof = M2BotLogic::ScoreValueCandidateNeighborhood(
            0x20000100ULL, hp, 0, 0x20000000ULL, buf.data(), buf.size(), 0u, 950u, false, false);
        assert(!prof.hasSiblingMaxHp);
        assert(prof.siblingMaxHpAddr == 0);
        assert(!prof.matchedUserSp);

        const auto hints = M2BotLogic::DetectAutoStructHintsInBuffer(
            buf.data(), buf.size(), 0x100ULL, 0, hp, 0u, 950u);
        assert(!hints.foundMaxHp);
        assert(!hints.foundSP);

        const auto rows = M2BotLogic::DecodeStructRows(buf.data(), buf.size(), buf.data(), buf.size());
        const auto sugg = M2BotLogic::DetectPlayerStructFields(rows, 0x100ULL, hp);
        assert(!sugg.foundMaxHp);

        // Adjacent 2908 MaxHP (at +0x04) must still be found when present
        std::memcpy(buf.data() + 0x104, &hp, 4);
        const auto hintsReal = M2BotLogic::DetectAutoStructHintsInBuffer(
            buf.data(), buf.size(), 0x100ULL, 0, hp, 0u, 950u);
        assert(hintsReal.foundMaxHp && hintsReal.offMaxHP == 0x104ULL && hintsReal.sampleMaxHp == 2908u);
    }

    // 2. Idle background counter (2908 -> 2907 -> 2906 or aligned counter without MaxHP sibling) must NOT auto-lock
    {
        M2BotLogic::ScanCandidate cTinyJitter{};
        cTinyJitter.address = 0x30001000ULL;
        cTinyJitter.rawUInt32 = 2908u;
        cTinyJitter.detectedType = M2BotLogic::ScanValueType::UInt32;
        auto tTiny = M2BotLogic::MakeAutoHpTrack(cTinyJitter);
        M2BotLogic::UpdateAutoHpTrackSample(tTiny, 2907u, 0.0f);
        M2BotLogic::UpdateAutoHpTrackSample(tTiny, 2906u, 0.0f);

        M2BotLogic::ScanCandidate cDownTimer{};
        cDownTimer.address = 0x30002000ULL;
        cDownTimer.rawUInt32 = 2908u;
        cDownTimer.detectedType = M2BotLogic::ScanValueType::UInt32;
        auto tDown = M2BotLogic::MakeAutoHpTrack(cDownTimer);
        M2BotLogic::UpdateAutoHpTrackSample(tDown, 2880u, 0.0f);
        M2BotLogic::UpdateAutoHpTrackSample(tDown, 2850u, 0.0f);

        const auto ranked = M2BotLogic::RankAutoHpTracks({ tTiny, tDown }, 8);
        assert(ranked.size() == 2);
        for (const auto& r : ranked) {
            assert(!M2BotLogic::ShouldAutoLockHpCandidate(r));
        }

        // Tiny 2-tick jitter (2908 -> 2907 -> 2906, no sibling) must fail both auto-lock and fallback
        assert(!M2BotLogic::ShouldCommitAutoHpFallback(ranked[0].track.address == 0x30001000ULL ? ranked[0] : ranked[1]));

        // 5 real combat hits without sibling or regen (2908 -> 2650 -> ... -> 1650) MUST still qualify for fallback!
        M2BotLogic::ScanCandidate cCombat5{};
        cCombat5.address = 0x30003000ULL;
        cCombat5.rawUInt32 = 2908u;
        cCombat5.detectedType = M2BotLogic::ScanValueType::UInt32;
        auto tCombat5 = M2BotLogic::MakeAutoHpTrack(cCombat5);
        for (int s = 1; s <= 5; ++s) {
            M2BotLogic::UpdateAutoHpTrackSample(tCombat5, 2908u - static_cast<uint32_t>(s * 250), 0.0f);
        }
        const auto rankedCombat5 = M2BotLogic::RankAutoHpTracks({ tCombat5 }, 4);
        assert(rankedCombat5.size() == 1);
        assert(M2BotLogic::ShouldCommitAutoHpFallback(rankedCombat5[0]));

        // Continuous down-counter (8+ drops, 0 regen, 0 sibling) must fail ShouldCommitAutoHpFallback
        for (int s = 0; s < 6; ++s) {
            M2BotLogic::UpdateAutoHpTrackSample(tDown, 2820u - static_cast<uint32_t>(s * 30), 0.0f);
        }
        const auto rankedTimer = M2BotLogic::RankAutoHpTracks({ tDown }, 4);
        assert(rankedTimer.size() == 1);
        assert(!M2BotLogic::ShouldAutoLockHpCandidate(rankedTimer[0]));
        assert(!M2BotLogic::ShouldCommitAutoHpFallback(rankedTimer[0]));
    }

    // 3. Natural HP regen before combat hit (2908 -> 2909 -> 2910 -> 2650 -> 2400) and truncated Float32 (2908.7f)
    {
        M2BotLogic::ScanCandidate cRegenHit{};
        cRegenHit.address = 0x30004000ULL;
        cRegenHit.rawUInt32 = 2908u;
        cRegenHit.detectedType = M2BotLogic::ScanValueType::UInt32;
        auto tRegenHit = M2BotLogic::MakeAutoHpTrack(cRegenHit);
        M2BotLogic::UpdateAutoHpTrackSample(tRegenHit, 2909u, 0.0f);
        M2BotLogic::UpdateAutoHpTrackSample(tRegenHit, 2910u, 0.0f);
        M2BotLogic::UpdateAutoHpTrackSample(tRegenHit, 2650u, 0.0f);
        M2BotLogic::UpdateAutoHpTrackSample(tRegenHit, 2400u, 0.0f);
        const auto rankedRegen = M2BotLogic::RankAutoHpTracks({ tRegenHit }, 4);
        assert(rankedRegen.size() == 1);
        assert(rankedRegen[0].score >= 700);
        assert(M2BotLogic::ShouldAutoLockHpCandidate(rankedRegen[0]));

        // Float32 2908.7f (displayed truncated as 2908) must be captured when tolerance is 0.99f
        const float hpFloat = 2908.7f;
        std::vector<uint8_t> fbuf(16, 0);
        std::memcpy(fbuf.data() + 4, &hpFloat, 4);
        std::vector<M2BotLogic::ScanCandidate> fcands;
        M2BotLogic::ScanBufferForCandidates(
            0x40000000ULL,
            fbuf.data(),
            fbuf.size(),
            M2BotLogic::ScanValueType::AutoAll,
            2908u,
            2908.0f,
            0.99f,
            0ULL,
            0ULL,
            64u,
            fcands,
            true,
            true);
        assert(!fcands.empty());
    }

    // 4. Surviving on 3 HP + 1 big hit followed by 6 small regen ticks + 18-flip combat with sibling MaxHP
    {
        M2BotLogic::ScanCandidate cSurv{};
        cSurv.address = 0x30005000ULL;
        cSurv.rawUInt32 = 2908u;
        cSurv.detectedType = M2BotLogic::ScanValueType::UInt32;
        auto tSurv = M2BotLogic::MakeAutoHpTrack(cSurv);
        M2BotLogic::UpdateAutoHpTrackSample(tSurv, 3u, 0.0f);
        assert(!tSurv.eliminated);
        M2BotLogic::UpdateAutoHpTrackSample(tSurv, 500u, 0.0f);
        assert(!tSurv.eliminated);

        M2BotLogic::ScanCandidate cOneBigSixRegen{};
        cOneBigSixRegen.address = 0x30006000ULL;
        cOneBigSixRegen.rawUInt32 = 2908u;
        cOneBigSixRegen.detectedType = M2BotLogic::ScanValueType::UInt32;
        auto tRegen6 = M2BotLogic::MakeAutoHpTrack(cOneBigSixRegen);
        M2BotLogic::UpdateAutoHpTrackSample(tRegen6, 2500u, 0.0f);
        for (uint32_t k = 1; k <= 6; ++k) {
            M2BotLogic::UpdateAutoHpTrackSample(tRegen6, 2500u + k * 20u, 0.0f);
        }
        const auto r6 = M2BotLogic::RankAutoHpTracks({ tRegen6 }, 4);
        assert(r6.size() == 1);
        assert(M2BotLogic::ShouldAutoLockHpCandidate(r6[0]));
        assert(M2BotLogic::ShouldCommitAutoHpFallback(r6[0]));

        M2BotLogic::ScanCandidate cSib18{};
        cSib18.address = 0x30007000ULL;
        cSib18.rawUInt32 = 2908u;
        cSib18.detectedType = M2BotLogic::ScanValueType::UInt32;
        auto tSib18 = M2BotLogic::MakeAutoHpTrack(cSib18);
        for (int i = 0; i < 9; ++i) {
            M2BotLogic::UpdateAutoHpTrackSample(tSib18, 2700u, 0.0f);
            M2BotLogic::UpdateAutoHpTrackSample(tSib18, 2850u, 0.0f);
        }
        M2BotLogic::ScanCandidate cSibMax{};
        cSibMax.address = 0x30007004ULL;
        cSibMax.rawUInt32 = 2908u;
        cSibMax.detectedType = M2BotLogic::ScanValueType::UInt32;
        auto tSibMax = M2BotLogic::MakeAutoHpTrack(cSibMax);
        const auto r18 = M2BotLogic::RankAutoHpTracks({ tSib18, tSibMax }, 4);
        assert(r18.size() == 1 && r18[0].siblingMaxHpAddress == 0x30007004ULL);
        assert(r18[0].score >= 1000);
        assert(M2BotLogic::ShouldCommitAutoHpFallback(r18[0]));
    }
}

void TestImage4RegressionFixes() {
    // 1. Combo index 5 maps to AutoIntAndFloat (Int32 + Float32 without UInt16 noise like 0x2DEE48E8)
    assert(M2BotLogic::ComboIndexToScanValueType(5) == M2BotLogic::ScanValueType::AutoIntAndFloat);
    std::vector<uint8_t> buf(64, 0);
    const uint32_t realHp = 2908u;
    const uint32_t packedNoise = 0x12340000u | 2908u; // lower 16 bits == 2908 (UInt16 noise)
    std::memcpy(buf.data() + 0x10, &realHp, 4);
    std::memcpy(buf.data() + 0x20, &packedNoise, 4);
    std::vector<M2BotLogic::ScanCandidate> cands;
    M2BotLogic::ScanBufferForCandidates(
        0x2DEE48C8ULL, buf.data(), buf.size(),
        M2BotLogic::ComboIndexToScanValueType(5),
        2908u, 2908.0f, 0.99f, 0ULL, 0u, 1000u, cands, true, true);
    assert(cands.size() == 1 && cands[0].address == 0x2DEE48D8ULL &&
           cands[0].detectedType == M2BotLogic::ScanValueType::UInt32);

    // 2. BelowTarget keeps regenerating real HP (2908 -> 2740 -> 2775) alive while killing wild jump 57393 & 0
    M2BotLogic::ScanCandidate hpCand = cands[0];
    assert(M2BotLogic::EvaluateScanCandidate(
        hpCand, M2BotLogic::ScanValueType::AutoIntAndFloat, M2BotLogic::ScanCompareMode::BelowTarget,
        2775u, 0.0f, 2908u, 2908.0f, 1.0f));
    assert(!M2BotLogic::EvaluateScanCandidate(
        hpCand, M2BotLogic::ScanValueType::AutoIntAndFloat, M2BotLogic::ScanCompareMode::BelowTarget,
        57393u, 0.0f, 2908u, 2908.0f, 1.0f));
    assert(!M2BotLogic::EvaluateScanCandidate(
        hpCand, M2BotLogic::ScanValueType::AutoIntAndFloat, M2BotLogic::ScanCompareMode::BelowTarget,
        0u, 0.0f, 2908u, 2908.0f, 1.0f));
    assert(M2BotLogic::IsWildHpStepJump(2908u, 57393u));
}

void TestImage5RegressionFixes() {
    // 1. Integer target 2908 in AutoIntAndFloat / Wizard must NOT match 2907.4, 2907.5, 2907.9 (image-5.png)
    const float tolAuto = M2BotLogic::ComputeExactScanFloatTolerance(
        M2BotLogic::ScanValueType::AutoIntAndFloat, 1.0f, true, true, false, 2908u);
    assert(tolAuto <= 0.011f);

    const float tolAdvFloat = M2BotLogic::ComputeExactScanFloatTolerance(
        M2BotLogic::ScanValueType::Float32, 1.0f, true, false, false, 2908u);
    assert(std::abs(tolAdvFloat - 1.0f) < 1e-4f);

    std::vector<uint8_t> mem(64, 0);
    const float f2907_5 = 2907.5f;
    const float f2907_4 = 2907.4f;
    const float f2907_9 = 2907.9f;
    const float f2908_0 = 2908.0f;
    const uint32_t u2908 = 2908u;
    std::memcpy(mem.data() + 0x04, &f2907_5, 4);
    std::memcpy(mem.data() + 0x08, &f2907_4, 4);
    std::memcpy(mem.data() + 0x0C, &f2907_9, 4);
    std::memcpy(mem.data() + 0x10, &f2908_0, 4);
    std::memcpy(mem.data() + 0x20, &u2908, 4);

    std::vector<M2BotLogic::ScanCandidate> hits;
    M2BotLogic::ScanBufferForCandidates(
        0x09E34800ULL, mem.data(), mem.size(),
        M2BotLogic::ScanValueType::AutoIntAndFloat,
        2908u, 2908.0f, tolAuto, 0ULL, 0u, 1000u, hits, true, true);
    assert(hits.size() == 2); // Only exact 2908.0f and UInt32 2908; 2907.4/2907.5/2907.9 rejected!

    // 2. SortScanCandidatesForDisplay puts dynamic UInt32 first above Float32 & static matches
    M2BotLogic::SortScanCandidatesForDisplay(hits, true);
    assert(hits[0].detectedType == M2BotLogic::ScanValueType::UInt32 && hits[0].address == 0x09E34820ULL);
    assert(hits[1].detectedType == M2BotLogic::ScanValueType::Float32 && hits[1].address == 0x09E34810ULL);

    // 3. ExtractCandidateScalar decodes Float32 2908.0f -> 2908 (never raw IEEE-754 bits)
    assert(M2BotLogic::ExtractCandidateScalar(hits[1], M2BotLogic::ScanValueType::Float32) == 2908ULL);
    assert(M2BotLogic::ExtractCandidateScalar(hits[0], M2BotLogic::ScanValueType::UInt32) == 2908ULL);

    // 4. BelowTarget rejects static floats near 2908 that didn't drop, while keeping real dropped/regen HP
    M2BotLogic::ScanCandidate static2907_9{};
    static2907_9.rawFloat = 2907.9f;
    static2907_9.detectedType = M2BotLogic::ScanValueType::Float32;
    assert(!M2BotLogic::EvaluateScanCandidate(
        static2907_9, M2BotLogic::ScanValueType::Float32, M2BotLogic::ScanCompareMode::BelowTarget,
        0u, 2907.9f, 2908u, 2908.0f, 1.0f));

    M2BotLogic::ScanCandidate realFloatHp{};
    realFloatHp.rawFloat = 2908.0f;
    realFloatHp.detectedType = M2BotLogic::ScanValueType::Float32;
    assert(M2BotLogic::EvaluateScanCandidate(
        realFloatHp, M2BotLogic::ScanValueType::Float32, M2BotLogic::ScanCompareMode::BelowTarget,
        0u, 2740.0f, 2908u, 2908.0f, 1.0f));
    realFloatHp.rawFloat = 2740.0f;
    assert(M2BotLogic::EvaluateScanCandidate(
        realFloatHp, M2BotLogic::ScanValueType::Float32, M2BotLogic::ScanCompareMode::BelowTarget,
        0u, 2775.0f, 2908u, 2908.0f, 1.0f));
}

void TestImage6StepWatchAndUnalignedFixes() {
    // 1. Explicit Float32 in Wizard honors user tolerance, while AutoIntAndFloat stays tight (0.01f)
    assert(std::abs(M2BotLogic::ComputeExactScanFloatTolerance(
        M2BotLogic::ScanValueType::Float32, 1.0f, true, true, false, 2908u) - 1.0f) < 1e-4f);
    assert(M2BotLogic::ComputeExactScanFloatTolerance(
        M2BotLogic::ScanValueType::AutoIntAndFloat, 1.0f, true, true, false, 2908u) <= 0.011f);

    // 2. Unaligned scan (alignedAutoOnly=false) finds packed/unaligned UInt32, sorted behind aligned UInt32
    std::vector<uint8_t> mem(48, 0);
    const uint32_t hpVal = 2908u;
    std::memcpy(mem.data() + 0x06, &hpVal, 4); // 2-byte aligned (not 4-byte aligned)
    std::memcpy(mem.data() + 0x10, &hpVal, 4); // 4-byte aligned
    std::vector<M2BotLogic::ScanCandidate> hits;
    M2BotLogic::ScanBufferForCandidates(
        0x328A8000ULL, mem.data(), mem.size(),
        M2BotLogic::ScanValueType::AutoIntAndFloat,
        2908u, 2908.0f, 0.01f, 0ULL, 0u, 1000u, hits, true, false);
    assert(hits.size() == 2);
    M2BotLogic::SortScanCandidatesForDisplay(hits, true);
    assert(hits[0].address == 0x328A8010ULL); // 4-byte aligned first
    assert(hits[1].address == 0x328A8006ULL); // unaligned second

    // 3. StepWatch catches brief HP drop + regen back to 2908 while rejecting static & wild volatile noise
    M2BotLogic::ScanCandidate cStatic{};
    cStatic.address = 0x328A8010ULL;
    cStatic.rawUInt32 = 2908u;
    cStatic.detectedType = M2BotLogic::ScanValueType::UInt32;

    M2BotLogic::ScanCandidate cMaxHp{};
    cMaxHp.address = 0x328A8024ULL;
    cMaxHp.rawUInt32 = 2908u;
    cMaxHp.detectedType = M2BotLogic::ScanValueType::UInt32;

    M2BotLogic::ScanCandidate cRealHp{};
    cRealHp.address = 0x328A8020ULL;
    cRealHp.rawUInt32 = 2908u;
    cRealHp.detectedType = M2BotLogic::ScanValueType::UInt32;

    M2BotLogic::ScanCandidate cWild{};
    cWild.address = 0x328A8064ULL;
    cWild.rawUInt32 = 2908u;
    cWild.detectedType = M2BotLogic::ScanValueType::UInt32;

    std::vector<M2BotLogic::AutoHpTrack> tracks = {
        M2BotLogic::MakeAutoHpTrack(cStatic),
        M2BotLogic::MakeAutoHpTrack(cRealHp),
        M2BotLogic::MakeAutoHpTrack(cMaxHp),
        M2BotLogic::MakeAutoHpTrack(cWild)
    };
    // Simulate: Real HP drops 2908 -> 2740 -> regens back to 2908; Wild jumps to 90000 (eliminated)
    M2BotLogic::UpdateAutoHpTrackSample(tracks[0], 2908u, 0.0f);
    M2BotLogic::UpdateAutoHpTrackSample(tracks[1], 2740u, 0.0f);
    M2BotLogic::UpdateAutoHpTrackSample(tracks[2], 2908u, 0.0f);
    M2BotLogic::UpdateAutoHpTrackSample(tracks[3], 90000u, 0.0f);

    M2BotLogic::UpdateAutoHpTrackSample(tracks[1], 2908u, 0.0f);

    const auto st = M2BotLogic::ComputeStepWatchStats(tracks);
    assert(st.total == 4);
    assert(st.droppedCount == 1);
    assert(st.recoveredCount == 1);
    assert(st.eliminatedCount == 1);

    const auto filtered = M2BotLogic::FilterAndRankStepWatchTracks(tracks, 50);
    assert(filtered.size() == 1);
    assert(filtered[0].address == 0x328A8020ULL);
    assert(filtered[0].rawUInt32 == 2908u);
}

void TestStepWatchSiblingMaxHpAndRealDropRanking() {
    // Fake 2908 copy (drops by 1 tick once with no sibling MaxHP) vs Real 2908 HP (combat drop + unchanged sibling MaxHP at +4)
    M2BotLogic::ScanCandidate cFakeJitter{};
    cFakeJitter.address = 0x328A9000ULL;
    cFakeJitter.rawUInt32 = 2908u;
    cFakeJitter.detectedType = M2BotLogic::ScanValueType::UInt32;

    M2BotLogic::ScanCandidate cRealHp{};
    cRealHp.address = 0x328A8020ULL;
    cRealHp.rawUInt32 = 2908u;
    cRealHp.detectedType = M2BotLogic::ScanValueType::UInt32;

    M2BotLogic::ScanCandidate cSiblingMax{};
    cSiblingMax.address = 0x328A8024ULL;
    cSiblingMax.rawUInt32 = 2908u;
    cSiblingMax.detectedType = M2BotLogic::ScanValueType::UInt32;

    std::vector<M2BotLogic::AutoHpTrack> tracks = {
        M2BotLogic::MakeAutoHpTrack(cRealHp),
        M2BotLogic::MakeAutoHpTrack(cSiblingMax),
        M2BotLogic::MakeAutoHpTrack(cFakeJitter)
    };
    // Fake drops by 1 and recovers (same decrease/increase counts as real HP)
    M2BotLogic::UpdateAutoHpTrackSample(tracks[2], 2907u, 0.0f);
    M2BotLogic::UpdateAutoHpTrackSample(tracks[2], 2908u, 0.0f);

    // Real HP takes a real hit (2908 -> 2740) and recovers, while sibling MaxHP stays 2908
    M2BotLogic::UpdateAutoHpTrackSample(tracks[0], 2740u, 0.0f);
    M2BotLogic::UpdateAutoHpTrackSample(tracks[0], 2908u, 0.0f);
    M2BotLogic::UpdateAutoHpTrackSample(tracks[1], 2908u, 0.0f);

    const auto filtered = M2BotLogic::FilterAndRankStepWatchTracks(tracks, 50);
    assert(filtered.size() == 2);
    assert(filtered[0].address == cRealHp.address);
    assert(filtered[1].address == cFakeJitter.address);
}

void TestAuditPassFixes() {
    // 1. EntitySliceLayout includes 8 bytes for Float64 HP/MaxHP and ExtractHp decodes all 4 types
    Metin2::OffsetConfig cfg{};
    cfg.entityListBase = 0x1000;
    cfg.offVID = 0x10;
    cfg.offPosX = 0x20;
    cfg.offPosY = 0x24;
    cfg.offHP = 0x40;
    cfg.hpValueType = 3; // Float64 (8 bytes)
    const auto layout = M2BotLogic::EntitySliceLayout::FromOffsets(cfg);
    assert(layout.canBatch);
    assert(layout.minOffset == 0x10);
    assert(layout.spanSize == (0x40 + 8 - 0x10));

    std::vector<uint8_t> sliceBuf(layout.spanSize, 0);
    const double hp64 = 4321.25;
    std::memcpy(sliceBuf.data() + (0x40 - 0x10), &hp64, sizeof(hp64));
    uint32_t decodedHp = 0;
    assert(layout.ExtractHp(sliceBuf, 0x40, 3, decodedHp));
    assert(decodedHp == 4321u);

    // 2. DetectAutoStructHintsInBuffer allows up to 8 coordinate copies & offsets up to 0x4000
    std::vector<uint8_t> structBuf(0x4000, 0);
    const float coords[5][2] = {
        { 12500.0f, 31400.0f },
        { 12500.0f, 31400.0f },
        { 12500.0f, 31400.0f },
        { 12500.0f, 31400.0f },
        { 12500.0f, 31400.0f }
    };
    const size_t coordOffs[5] = { 0x420, 0x480, 0x510, 0x620, 0x3200 };
    for (size_t i = 0; i < 5; ++i) {
        std::memcpy(structBuf.data() + coordOffs[i], &coords[i][0], 4);
        std::memcpy(structBuf.data() + coordOffs[i] + 4, &coords[i][1], 4);
    }
    const uint32_t hpVal = 2908u;
    std::memcpy(structBuf.data() + 0x100, &hpVal, 4);
    std::memcpy(structBuf.data() + 0x104, &hpVal, 4);
    const auto hints = M2BotLogic::DetectAutoStructHintsInBuffer(
        structBuf.data(), structBuf.size(), 0x100, 0, 2908u);
    assert(hints.foundXY);
    assert(hints.foundMaxHp);
    assert(hints.offMaxHP == 0x104);
}

void TestImage7BroadWatchAndEncryptedScanFixes() {
    // 1. Broad AutoAll (!strictWizardMode) tolerates rounded UI float (e.g., 2907.8f displayed as 2908),
    //    while AutoIntAndFloat keeps strict 0.01f tolerance.
    const float broadTol = M2BotLogic::ComputeExactScanFloatTolerance(
        M2BotLogic::ScanValueType::AutoAll, 0.6f, true, false, false, 2908u);
    assert(broadTol >= 0.54f && broadTol <= 0.56f);
    assert(M2BotLogic::ComputeExactScanFloatTolerance(
        M2BotLogic::ScanValueType::AutoIntAndFloat, 0.6f, true, false, false, 2908u) <= 0.011f);

    // 2. ScanBufferUnknownDiff classifies Float32 decrease (2908.0f -> 2850.0f) as Float32, not raw UInt32
    std::vector<uint8_t> prevBuf(16, 0);
    std::vector<uint8_t> currBuf(16, 0);
    const float prevF = 2908.0f;
    const float currF = 2850.0f;
    std::memcpy(prevBuf.data() + 0x04, &prevF, 4);
    std::memcpy(currBuf.data() + 0x04, &currF, 4);
    std::vector<M2BotLogic::ScanCandidate> diffHits;
    M2BotLogic::ScanBufferUnknownDiff(
        0x10000000ULL, prevBuf.data(), currBuf.data(), prevBuf.size(),
        M2BotLogic::ScanValueType::AutoIntAndFloat, M2BotLogic::ScanCompareMode::Decreased,
        0u, 0.0f, 1.0f, 0ULL, 0u, 100u, diffHits);
    assert(diffHits.size() == 1);
    assert(diffHits[0].detectedType == M2BotLogic::ScanValueType::Float32);
    assert(std::abs(diffHits[0].rawFloat - 2850.0f) < 0.01f);

    // 3. StepWatch with allowEncryptedChanges tracks XOR-jumped values without eliminating them
    M2BotLogic::ScanCandidate xorCand{};
    xorCand.address = 0x20000100ULL;
    xorCand.rawUInt32 = 0x12345678u;
    xorCand.detectedType = M2BotLogic::ScanValueType::UInt32;
    auto xorTrack = M2BotLogic::MakeAutoHpTrack(xorCand);
    M2BotLogic::UpdateAutoHpTrackSample(xorTrack, 0x9ABCDEF0u, 0.0f, 0.0, true);
    assert(!xorTrack.eliminated);
    assert(xorTrack.decreaseCount == 1);
    const auto encStats = M2BotLogic::ComputeStepWatchStats({ xorTrack }, true);
    assert(encStats.droppedCount == 1);
    assert(encStats.eliminatedCount == 0);

    // 4. PruneUnknownStableMask clears noisy timers while keeping static encrypted/float slots,
    //    and 0.01..1.0 percentage float HP drops (e.g. 1.0 -> 0.985) are tracked cleanly.
    std::vector<uint8_t> s0(32, 0);
    std::vector<uint8_t> sIdle(32, 0);
    std::vector<uint8_t> sHit(32, 0);
    const uint32_t timer0 = 1000u, timer1 = 1005u, timer2 = 1010u;
    const float pct0 = 1.0f, pctHit = 0.985f;
    std::memcpy(s0.data() + 0x00, &timer0, 4);
    std::memcpy(sIdle.data() + 0x00, &timer1, 4);
    std::memcpy(sHit.data() + 0x00, &timer2, 4);
    std::memcpy(s0.data() + 0x10, &pct0, 4);
    std::memcpy(sIdle.data() + 0x10, &pct0, 4);
    std::memcpy(sHit.data() + 0x10, &pctHit, 4);
    std::vector<uint8_t> mask((s0.size() / 2 + 7) / 8, 0xFFu);
    M2BotLogic::PruneUnknownStableMask(s0.data(), sIdle.data(), s0.size(), M2BotLogic::ScanValueType::AutoAll, mask.data(), 0);

    std::vector<M2BotLogic::ScanCandidate> prunedHits;
    M2BotLogic::ScanBufferUnknownDiff(
        0x30000000ULL, s0.data(), sHit.data(), s0.size(),
        M2BotLogic::ScanValueType::AutoAll, M2BotLogic::ScanCompareMode::Decreased,
        0u, 0.0f, 1.0f, 0ULL, 0u, 100u, prunedHits, mask.data(), 0);
    assert(prunedHits.size() == 1);
    assert(prunedHits[0].address == 0x30000010ULL);
    assert(prunedHits[0].detectedType == M2BotLogic::ScanValueType::Float32);

    auto pctTrack = M2BotLogic::MakeAutoHpTrack(prunedHits[0]);
    M2BotLogic::UpdateAutoHpTrackSample(pctTrack, 0u, 0.960f);
    assert(pctTrack.decreaseCount == 1);
    assert(M2BotLogic::IsTrackDroppedBelowInitial(pctTrack));
}

void TestUnknownOverflowAndEncryptedRankingFixes() {
    // 1. AutoAll unknown diff/prune checks 2-byte aligned UInt16 even next to ticking UInt16
    std::vector<uint8_t> a0(16, 0), aIdle(16, 0), aHit(16, 0);
    const uint16_t tick0 = 10, tick1 = 11, tick2 = 12;
    const uint16_t hp0 = 2908, hpHit = 2500;
    std::memcpy(a0.data() + 0x00, &tick0, 2);
    std::memcpy(aIdle.data() + 0x00, &tick1, 2);
    std::memcpy(aHit.data() + 0x00, &tick2, 2);
    std::memcpy(a0.data() + 0x02, &hp0, 2);
    std::memcpy(aIdle.data() + 0x02, &hp0, 2);
    std::memcpy(aHit.data() + 0x02, &hpHit, 2);
    std::vector<uint8_t> m2((a0.size() / 2 + 7) / 8, 0xFFu);
    M2BotLogic::PruneUnknownStableMask(a0.data(), aIdle.data(), a0.size(), M2BotLogic::ScanValueType::AutoAll, m2.data(), 0);
    const size_t diffKept = M2BotLogic::PruneUnknownDiffMask(
        a0.data(), aHit.data(), a0.size(),
        M2BotLogic::ScanValueType::AutoAll, M2BotLogic::ScanCompareMode::Decreased,
        0u, 0.0f, 1.0f, m2.data(), 0);
    assert(diffKept >= 1);

    std::vector<M2BotLogic::ScanCandidate> u16Out;
    M2BotLogic::ScanBufferUnknownDiff(
        0x40000000ULL, a0.data(), aHit.data(), a0.size(),
        M2BotLogic::ScanValueType::AutoAll, M2BotLogic::ScanCompareMode::Decreased,
        0u, 0.0f, 1.0f, 0ULL, 0u, 100u, u16Out, m2.data(), 0);
    bool foundU16At02 = false;
    for (const auto& c : u16Out) {
        if (c.address == 0x40000002ULL && c.detectedType == M2BotLogic::ScanValueType::UInt16 && c.rawUInt32 == 2500u) {
            foundU16At02 = true;
        }
    }
    assert(foundU16At02);

    // 2. Encrypted Float32-tagged candidate (e.g. XOR bytes that look like Float32 then turn into NaN/huge)
    //    must survive UpdateAutoHpTrackSample(..., allowEncryptedChanges=true) and rank at top!
    M2BotLogic::ScanCandidate encFloatCand{};
    encFloatCand.address = 0x50000100ULL;
    encFloatCand.detectedType = M2BotLogic::ScanValueType::Float32;
    encFloatCand.rawUInt32 = 0x44801234u;
    std::memcpy(&encFloatCand.rawFloat, &encFloatCand.rawUInt32, sizeof(float));
    auto encTrack = M2BotLogic::MakeAutoHpTrack(encFloatCand);
    const uint32_t hitRaw1 = 0xFFC05678u; // NaN as float!
    float hitF1 = 0.0f;
    std::memcpy(&hitF1, &hitRaw1, sizeof(hitF1));
    M2BotLogic::UpdateAutoHpTrackSample(encTrack, hitRaw1, hitF1, 0.0, true);
    assert(!encTrack.eliminated);
    assert(encTrack.decreaseCount == 1);

    const auto rankedEnc = M2BotLogic::RankAutoHpTracks({ encTrack }, 16, true);
    assert(rankedEnc.size() == 1);
    assert(rankedEnc[0].score >= 500);

    // 3. Normalized 0.01..1.0 float HP drop scores positively in RankAutoHpTracks
    M2BotLogic::ScanCandidate pctCand{};
    pctCand.address = 0x50000200ULL;
    pctCand.detectedType = M2BotLogic::ScanValueType::Float32;
    pctCand.rawFloat = 1.0f;
    auto pctTrack = M2BotLogic::MakeAutoHpTrack(pctCand);
    M2BotLogic::UpdateAutoHpTrackSample(pctTrack, 0u, 0.985f);
    M2BotLogic::UpdateAutoHpTrackSample(pctTrack, 0u, 0.992f);
    const auto rankedPct = M2BotLogic::RankAutoHpTracks({ pctTrack }, 16, false);
    assert(rankedPct.size() == 1);
    assert(rankedPct[0].score >= 800);
}

void TestContinuousDropMaskExtractionAndRanking() {
    // 1. PruneUnknownDiffMask over 3 continuous damage sweeps + ExtractCandidatesFromStableMask
    std::vector<uint8_t> buf0(64, 0);
    std::vector<uint8_t> buf1(64, 0);
    std::vector<uint8_t> buf2(64, 0);
    auto writeU32 = [](std::vector<uint8_t>& b, size_t off, uint32_t v) {
        std::memcpy(b.data() + off, &v, 4);
    };
    // Static decoy at 0x04
    writeU32(buf0, 4, 2908u);
    writeU32(buf1, 4, 2908u);
    writeU32(buf2, 4, 2908u);
    // Real continuously-dropping HP at 0x10: 2908 -> 2750 -> 2610
    writeU32(buf0, 16, 2908u);
    writeU32(buf1, 16, 2750u);
    writeU32(buf2, 16, 2610u);
    // Float HP at 0x20: 100.0f -> 95.5f -> 91.0f
    float f0 = 100.0f, f1 = 95.5f, f2 = 91.0f;
    std::memcpy(buf0.data() + 32, &f0, 4);
    std::memcpy(buf1.data() + 32, &f1, 4);
    std::memcpy(buf2.data() + 32, &f2, 4);

    const size_t slotCount = (buf0.size() + 1u) >> 1;
    std::vector<uint8_t> mask((slotCount + 7u) >> 3, 0xFFu);

    const size_t kept1 = M2BotLogic::PruneUnknownDiffMask(
        buf0.data(), buf1.data(), buf0.size(),
        M2BotLogic::ScanValueType::AutoIntAndFloat,
        M2BotLogic::ScanCompareMode::Decreased,
        0u, 0.0f, 1.0f, mask.data(), 0u);
    assert(kept1 >= 2u);

    const size_t kept2 = M2BotLogic::PruneUnknownDiffMask(
        buf1.data(), buf2.data(), buf1.size(),
        M2BotLogic::ScanValueType::AutoIntAndFloat,
        M2BotLogic::ScanCompareMode::Decreased,
        0u, 0.0f, 1.0f, mask.data(), 0u);
    assert(kept2 >= 2u);

    std::vector<M2BotLogic::ScanCandidate> extracted;
    M2BotLogic::ExtractCandidatesFromStableMask(
        0x40000000ULL,
        buf2.data(),
        buf2.size(),
        mask.data(),
        M2BotLogic::ScanValueType::AutoIntAndFloat,
        0ULL,
        0ULL,
        100u,
        extracted);
    assert(extracted.size() == 2u);
    assert(extracted[0].address == 0x40000010ULL && extracted[0].rawUInt32 == 2610u);
    assert(extracted[1].address == 0x40000020ULL && std::abs(extracted[1].rawFloat - 91.0f) < 0.01f);

    // 2. Monotonic continuous damage (20 drops, 0 increases) must NOT get -500 oscillation penalty
    M2BotLogic::ScanCandidate contCand{};
    contCand.address = 0x40000010ULL;
    contCand.detectedType = M2BotLogic::ScanValueType::UInt32;
    contCand.rawUInt32 = 2908u;
    auto contTrack = M2BotLogic::MakeAutoHpTrack(contCand);
    for (uint32_t i = 1; i <= 20; ++i) {
        M2BotLogic::UpdateAutoHpTrackSample(contTrack, 2908u - i * 40u, 0.0f);
    }
    assert(contTrack.decreaseCount == 20u);
    assert(contTrack.increaseCount == 0u);
    const auto ranked = M2BotLogic::RankAutoHpTracks({ contTrack }, 16, false);
    assert(ranked.size() == 1);
    assert(ranked[0].score >= 750);

    // 3. AutoAll must catch Float64 (double) HP drop even when low32 wraps upward (2908.5 -> 2907.25)
    std::vector<uint8_t> d0(32, 0), d1(32, 0);
    double dv0 = 2908.5, dv1 = 2907.25;
    std::memcpy(d0.data() + 8, &dv0, sizeof(dv0));
    std::memcpy(d1.data() + 8, &dv1, sizeof(dv1));
    std::vector<uint8_t> dMask(2, 0xFFu);
    const size_t dKept = M2BotLogic::PruneUnknownDiffMask(
        d0.data(), d1.data(), d0.size(),
        M2BotLogic::ScanValueType::AutoAll,
        M2BotLogic::ScanCompareMode::Decreased,
        0u, 0.0f, 1.0f, dMask.data(), 0u);
    assert(dKept >= 1u);
    std::vector<M2BotLogic::ScanCandidate> dOut;
    M2BotLogic::ExtractCandidatesFromStableMask(
        0x50000000ULL, d1.data(), d1.size(), dMask.data(),
        M2BotLogic::ScanValueType::AutoAll, 0ULL, 0ULL, 100u, dOut);
    bool foundDoubleAt8 = false;
    for (const auto& c : dOut) {
        if (c.address == 0x50000008ULL && c.detectedType == M2BotLogic::ScanValueType::Float64 &&
            std::abs(c.rawDouble - 2907.25) < 0.01) {
            foundDoubleAt8 = true;
        }
    }
    assert(foundDoubleAt8);
}

void TestGeneralBugRegressionFixes() {
    // 1. LoadOffsetsIni must clear stale *Module fields when loading an INI that omits them
    Metin2::OffsetConfig freshCfg;
    freshCfg.localPlayer = 0x1234;
    freshCfg.localPlayerModule.clear();
    const auto tempPath = std::filesystem::temp_directory_path() / "m2bot_test_clear_modules.ini";
    const auto tempFile = Metin2::Utf8FromPath(tempPath);
    assert(Metin2::SaveOffsetsIni(tempFile, freshCfg));

    Metin2::OffsetConfig targetCfg;
    targetCfg.localPlayerModule = "old.dll";
    targetCfg.coordBaseModule = "oldcoord.dll";
    targetCfg.manaBaseModule = "oldmana.dll";
    targetCfg.entityListModule = "oldlist.dll";
    targetCfg.targetVIDModule = "oldtarget.dll";

    std::string err;
    assert(Metin2::LoadOffsetsIni(tempFile, targetCfg, &err));
    std::filesystem::remove(tempPath);
    assert(targetCfg.localPlayer == 0x1234);
    assert(targetCfg.localPlayerModule.empty());
    assert(targetCfg.coordBaseModule.empty());
    assert(targetCfg.manaBaseModule.empty());
    assert(targetCfg.entityListModule.empty());
    assert(targetCfg.targetVIDModule.empty());

    // 2. Auto HP/Mana pot and tracker work when hpValid/manaValid is true even if coordsValid=false (playerValid=false)
    M2BotLogic::BotSettings settings{};
    settings.autoPot = true;
    settings.potThreshold = 60.0f;
    settings.autoManaPot = true;
    settings.manaThreshold = 40.0f;

    M2BotLogic::BotTelemetry tel{};
    tel.playerValid = false;
    tel.coordsValid = false;
    tel.hpValid = true;
    tel.currentHP = 300;
    tel.maxHP = 1000;
    tel.hpPercent = M2BotLogic::ComputeHpPercent(tel.currentHP, tel.maxHP);
    tel.manaValid = true;
    tel.currentMP = 100;
    tel.maxMP = 500;
    tel.mpPercent = M2BotLogic::ComputeHpPercent(tel.currentMP, tel.maxMP);

    assert(M2BotLogic::ShouldTriggerAutoPot(settings, tel));
    assert(M2BotLogic::ShouldTriggerAutoManaPot(settings, tel));

    M2BotLogic::PotionDepletionTracker tracker{};
    tracker.tracking = true;
    tracker.consecutiveNoHeal = 2;
    tel.currentHP = 800;
    tel.hpPercent = M2BotLogic::ComputeHpPercent(tel.currentHP, tel.maxHP);
    M2BotLogic::SyncPotionTrackerWithTelemetry(settings, tel, tracker);
    assert(!tracker.tracking);
    assert(tracker.consecutiveNoHeal == 0);
}

void TestSettingsIniRoundTripAndAuditFixes() {
    const std::filesystem::path tmpPath =
        std::filesystem::temp_directory_path() / "m2bot_test_settings_audit.ini";
    std::error_code ec;
    std::filesystem::remove(tmpPath, ec);

    M2BotLogic::BotSettings saved{};
    saved.autoFarm = true;
    saved.autoAttack = true;
    saved.mobPull = true;
    saved.wallhack = true;
    saved.attackSpeedBoost = true;
    saved.autoChat = true;
    saved.autoPot = true;
    saved.autoManaPot = true;
    saved.autoPickup = true;
    saved.autoSkill = true;
    saved.potThreshold = 68.5f;
    saved.manaThreshold = 33.0f;
    saved.pullDistance = 4200.0f;
    saved.mapRadarRange = 9500.0f;
    saved.potKeyIndex = 5;
    saved.attackKeyIndex = 2;
    saved.targetPriority = M2BotLogic::TargetPriority::BossFirst;
    saved.inputMethod = M2BotLogic::InputMethod::ForegroundSendInput;
    saved.scanIntervalMs = 60;
    saved.chatIntervalMs = 22000;
    saved.chatMessage = "Test\nMesaji\rTurkce";
    saved.skillSlots[0] = { true, 3, 14500 };
    saved.skillSlots[2] = { true, 6, 38000 };
    saved.skillSlots[4] = { true, 7, 52000 };

    const bool writeOk = M2BotLogic::SaveBotSettingsIni(
        Metin2::Utf8FromPath(tmpPath), saved, true, true, 78);
    assert(writeOk);

    M2BotLogic::BotSettings loaded{};
    bool overlay = false;
    bool alwaysOnTop = false;
    int opacity = 90;
    std::string err;
    const bool loadOk = M2BotLogic::LoadBotSettingsIni(
        Metin2::Utf8FromPath(tmpPath), loaded, overlay, alwaysOnTop, opacity, &err);
    assert(loadOk);
    assert(err.empty());

    // Guvenlik: aktif saldiri/oto kasma modlari acilista kapali kalmali;
    // ancak vurus hizi ve wallhack tercihleri acilista otomatik aktif kalabilir
    assert(!loaded.autoFarm);
    assert(!loaded.autoAttack);
    assert(!loaded.mobPull);
    assert(loaded.wallhack);
    assert(loaded.attackSpeedBoost);
    assert(!loaded.autoChat);

    // Pasif tercihler ve esikler korunmali
    assert(loaded.autoPot);
    assert(loaded.autoManaPot);
    assert(loaded.autoPickup);
    assert(loaded.autoSkill);
    assert(std::abs(loaded.potThreshold - 68.5f) < 0.01f);
    assert(std::abs(loaded.manaThreshold - 33.0f) < 0.01f);
    assert(std::abs(loaded.pullDistance - 4200.0f) < 0.01f);
    assert(std::abs(loaded.mapRadarRange - 9500.0f) < 0.01f);
    assert(loaded.potKeyIndex == 5);
    assert(loaded.attackKeyIndex == 2);
    assert(loaded.targetPriority == M2BotLogic::TargetPriority::BossFirst);
    assert(loaded.inputMethod == M2BotLogic::InputMethod::ForegroundSendInput);
    assert(loaded.scanIntervalMs == 60);
    assert(loaded.chatIntervalMs == 22000);
    assert(loaded.chatMessage == "Test Mesaji Turkce");
    assert(loaded.skillSlots[0].enabled && loaded.skillSlots[0].keyIndex == 3 && loaded.skillSlots[0].cooldownMs == 14500);
    assert(loaded.skillSlots[2].enabled && loaded.skillSlots[2].keyIndex == 6 && loaded.skillSlots[2].cooldownMs == 38000);
    assert(loaded.skillSlots.size() == 5);
    assert(loaded.skillSlots[4].enabled && loaded.skillSlots[4].keyIndex == 7 && loaded.skillSlots[4].cooldownMs == 52000);
    assert(overlay);
    assert(alwaysOnTop);
    assert(opacity == 78);

    std::filesystem::remove(tmpPath, ec);
}

void TestScannerMathAndBoundaryFixes() {
    // 1. PruneUnknownStableMask with AutoAll must detect changes in Float32 (identical low 16 bits)
    //    and Float64 (identical low 32 bits) while keeping truly unchanged aligned slots.
    {
        uint8_t prev[32]{};
        uint8_t curr[32]{};
        float pf32 = 1.0f, cf32 = 2.0f; // 0x3F800000 -> 0x40000000 (low 16 bits both 0x0000)
        std::memcpy(prev + 0, &pf32, sizeof(pf32));
        std::memcpy(curr + 0, &cf32, sizeof(cf32));
        double pf64 = 100.0, cf64 = 200.0; // low 32 bits both 0x00000000
        std::memcpy(prev + 8, &pf64, sizeof(pf64));
        std::memcpy(curr + 8, &cf64, sizeof(cf64));
        uint32_t stableU32 = 123456u;
        std::memcpy(prev + 16, &stableU32, sizeof(stableU32));
        std::memcpy(curr + 16, &stableU32, sizeof(stableU32));
        uint32_t stableU32b = 654321u;
        std::memcpy(prev + 24, &stableU32b, sizeof(stableU32b));
        std::memcpy(curr + 24, &stableU32b, sizeof(stableU32b));

        uint8_t mask[4]{ 0xFFu, 0xFFu, 0xFFu, 0xFFu };
        M2BotLogic::PruneUnknownStableMask(prev, curr, sizeof(prev), M2BotLogic::ScanValueType::AutoAll, mask, 0);
        // slotIdx 0 (off=0) must be cleared; slotIdx 4 (off=8) must be cleared; slotIdx 8 (off=16) must stay set
        assert((mask[0] & 0x01u) == 0u);
        assert((mask[0] & (1u << 4)) == 0u);
        assert((mask[1] & 0x01u) != 0u);
    }

    // 2. ScanBufferUnknownDiff with AutoAll & AutoIntAndFloat detects Float64 decrease
    {
        uint8_t prev[16]{};
        uint8_t curr[16]{};
        double pf64 = 2500.0, cf64 = 2100.0;
        std::memcpy(prev, &pf64, sizeof(pf64));
        std::memcpy(curr, &cf64, sizeof(cf64));

        std::vector<M2BotLogic::ScanCandidate> cAll;
        M2BotLogic::ScanBufferUnknownDiff(
            0x200000ULL, prev, curr, sizeof(prev),
            M2BotLogic::ScanValueType::AutoAll, M2BotLogic::ScanCompareMode::Decreased,
            0u, 0.0f, 0.5f, 0ULL, 0u, 64u, cAll);
        assert(!cAll.empty());
        assert(cAll[0].address == 0x200000ULL);
        assert(cAll[0].detectedType == M2BotLogic::ScanValueType::Float64);

        std::vector<M2BotLogic::ScanCandidate> cIntF;
        M2BotLogic::ScanBufferUnknownDiff(
            0x200000ULL, prev, curr, sizeof(prev),
            M2BotLogic::ScanValueType::AutoIntAndFloat, M2BotLogic::ScanCompareMode::Decreased,
            0u, 0.0f, 0.5f, 0ULL, 0u, 64u, cIntF);
        assert(!cIntF.empty());
        assert(cIntF[0].address == 0x200000ULL);
        assert(cIntF[0].detectedType == M2BotLogic::ScanValueType::Float64);
    }

    // 3. UInt16 at the exact last 2 bytes of a buffer (off = size - 2)
    {
        uint8_t prev[10]{};
        uint8_t curr[10]{};
        uint16_t p16 = 4321u;
        uint16_t c16 = 4000u;
        std::memcpy(prev + 8, &p16, sizeof(p16));
        std::memcpy(curr + 8, &c16, sizeof(c16));

        std::vector<M2BotLogic::ScanCandidate> found;
        M2BotLogic::ScanBufferForCandidates(
            0x300000ULL, prev, sizeof(prev), M2BotLogic::ScanValueType::UInt16,
            4321u, 4321.0f, 0.0f, 0ULL, 0u, 64u, found);
        assert(found.size() == 1 && found[0].address == 0x300008ULL);

        std::vector<M2BotLogic::ScanCandidate> diffFound;
        M2BotLogic::ScanBufferUnknownDiff(
            0x300000ULL, prev, curr, sizeof(prev), M2BotLogic::ScanValueType::UInt16,
            M2BotLogic::ScanCompareMode::Decreased, 0u, 0.0f, 0.0f, 0ULL, 0u, 64u, diffFound);
        assert(diffFound.size() == 1 && diffFound[0].address == 0x300008ULL);

        uint8_t mask[2]{ 0xFFu, 0xFFu };
        const size_t stableKept = M2BotLogic::PruneUnknownStableMask(
            prev, prev, sizeof(prev), M2BotLogic::ScanValueType::UInt16, mask, 0);
        assert(stableKept >= 1u && (mask[0] & (1u << 4)) != 0u);

        const size_t diffKept = M2BotLogic::PruneUnknownDiffMask(
            prev, curr, sizeof(prev), M2BotLogic::ScanValueType::UInt16,
            M2BotLogic::ScanCompareMode::Decreased, 0u, 0.0f, 0.0f, mask, 0);
        assert(diffKept == 1u && (mask[0] & (1u << 4)) != 0u);

        std::vector<M2BotLogic::ScanCandidate> extracted;
        M2BotLogic::ExtractCandidatesFromStableMask(
            0x300000ULL, curr, sizeof(curr), mask, M2BotLogic::ScanValueType::UInt16,
            0ULL, 0u, 64u, extracted);
        assert(extracted.size() == 1 && extracted[0].address == 0x300008ULL);
    }

    // 4. Normalized Float32/Float64 HP (1.0 -> 0.85) & small SP (50 -> 45) pass AutoLock/Fallback,
    //    while tiny jitter on high HP (3000 -> 2997) without sibling is still rejected.
    {
        M2BotLogic::AutoHpScoredCandidate f32Norm{};
        f32Norm.track.address = 0x400000ULL;
        f32Norm.track.detectedType = M2BotLogic::ScanValueType::Float32;
        f32Norm.track.initialF32 = 1.0f;
        f32Norm.track.minF32 = 0.85f;
        f32Norm.track.maxF32 = 1.0f;
        f32Norm.track.lastF32 = 0.85f;
        f32Norm.track.decreaseCount = 1;
        f32Norm.siblingMaxHpAddress = 0x400004ULL;
        f32Norm.score = 800;
        assert(M2BotLogic::ShouldAutoLockHpCandidate(f32Norm));
        assert(M2BotLogic::ShouldCommitAutoHpFallback(f32Norm));

        M2BotLogic::AutoHpScoredCandidate f64Norm{};
        f64Norm.track.address = 0x400020ULL;
        f64Norm.track.detectedType = M2BotLogic::ScanValueType::Float64;
        f64Norm.track.initialF64 = 1.0;
        f64Norm.track.minF64 = 0.85;
        f64Norm.track.maxF64 = 1.0;
        f64Norm.track.lastF64 = 0.85;
        f64Norm.track.decreaseCount = 1;
        f64Norm.siblingMaxHpAddress = 0x400028ULL;
        f64Norm.score = 800;
        assert(M2BotLogic::ShouldAutoLockHpCandidate(f64Norm));
        assert(M2BotLogic::ShouldCommitAutoHpFallback(f64Norm));

        M2BotLogic::AutoHpScoredCandidate smallSp{};
        smallSp.track.address = 0x400040ULL;
        smallSp.track.detectedType = M2BotLogic::ScanValueType::UInt32;
        smallSp.track.initialU32 = 50u;
        smallSp.track.minU32 = 45u;
        smallSp.track.maxU32 = 50u;
        smallSp.track.lastU32 = 45u;
        smallSp.track.decreaseCount = 1;
        smallSp.siblingMaxHpAddress = 0x400044ULL;
        smallSp.score = 700;
        assert(M2BotLogic::ShouldAutoLockHpCandidate(smallSp));
        assert(M2BotLogic::ShouldCommitAutoHpFallback(smallSp));

        M2BotLogic::AutoHpScoredCandidate tinyJitter{};
        tinyJitter.track.address = 0x400060ULL;
        tinyJitter.track.detectedType = M2BotLogic::ScanValueType::UInt32;
        tinyJitter.track.initialU32 = 3000u;
        tinyJitter.track.minU32 = 2997u;
        tinyJitter.track.maxU32 = 3000u;
        tinyJitter.track.lastU32 = 2997u;
        tinyJitter.track.decreaseCount = 2;
        tinyJitter.score = 700;
        assert(!M2BotLogic::ShouldAutoLockHpCandidate(tinyJitter));
        assert(!M2BotLogic::ShouldCommitAutoHpFallback(tinyJitter));
    }
}

void TestItemToggleABAScanMode() {
    // 1. XOR-encrypted HP (3258 -> 2908 -> 3258) detected via UnknownDiff(Changed) -> EqualToInitial(A->B->A)
    constexpr uint32_t kXorKey = 0x5A5A5A5Au;
    const uint32_t encA = 3258u ^ kXorKey;
    const uint32_t encB = 2908u ^ kXorKey;

    uint8_t stateA[16]{};
    uint8_t stateB[16]{};
    std::memcpy(stateA + 0, &encA, sizeof(encA));
    std::memcpy(stateB + 0, &encB, sizeof(encB));
    uint32_t counterA = 100u, counterB = 200u;
    std::memcpy(stateA + 4, &counterA, sizeof(counterA));
    std::memcpy(stateB + 4, &counterB, sizeof(counterB));

    std::vector<M2BotLogic::ScanCandidate> changedCands;
    M2BotLogic::ScanBufferUnknownDiff(
        0x500000ULL, stateA, stateB, sizeof(stateA),
        M2BotLogic::ScanValueType::UInt32, M2BotLogic::ScanCompareMode::Changed,
        0u, 0.0f, 0.0f, 0ULL, 0u, 64u, changedCands);
    assert(changedCands.size() == 2u);
    assert(changedCands[0].hasInitialValue && changedCands[0].initialUInt32 == encA && changedCands[0].rawUInt32 == encB);

    // State C: item re-equipped -> HP returns to encA, counter advances to 300
    assert(M2BotLogic::EvaluateScanCandidate(
        changedCands[0], M2BotLogic::ScanValueType::UInt32,
        M2BotLogic::ScanCompareMode::EqualToInitial, encA, 0.0f, 0u, 0.0f, 0.0f));
    // Unchanged (still at encB) must fail A->B->A
    assert(!M2BotLogic::EvaluateScanCandidate(
        changedCands[0], M2BotLogic::ScanValueType::UInt32,
        M2BotLogic::ScanCompareMode::EqualToInitial, encB, 0.0f, 0u, 0.0f, 0.0f));
    // Monotonic counter (100 -> 200 -> 300) must fail A->B->A
    assert(!M2BotLogic::EvaluateScanCandidate(
        changedCands[1], M2BotLogic::ScanValueType::UInt32,
        M2BotLogic::ScanCompareMode::EqualToInitial, 300u, 0.0f, 0u, 0.0f, 0.0f));

    // 2. UInt16, Float32, and Float64 EqualToInitial round-trips
    M2BotLogic::ScanCandidate c16{};
    c16.detectedType = M2BotLogic::ScanValueType::UInt16;
    c16.initialUInt32 = 3258u;
    c16.rawUInt32 = 2908u;
    c16.hasInitialValue = true;
    assert(M2BotLogic::EvaluateScanCandidate(
        c16, M2BotLogic::ScanValueType::AutoAll,
        M2BotLogic::ScanCompareMode::EqualToInitial, 3258u, 0.0f, 0u, 0.0f, 0.0f));
    assert(!M2BotLogic::EvaluateScanCandidate(
        c16, M2BotLogic::ScanValueType::AutoAll,
        M2BotLogic::ScanCompareMode::EqualToInitial, 2908u, 0.0f, 0u, 0.0f, 0.0f));

    M2BotLogic::ScanCandidate cF32{};
    cF32.detectedType = M2BotLogic::ScanValueType::Float32;
    cF32.initialFloat = 3258.0f;
    cF32.rawFloat = 2908.0f;
    cF32.hasInitialValue = true;
    assert(M2BotLogic::EvaluateScanCandidate(
        cF32, M2BotLogic::ScanValueType::Float32,
        M2BotLogic::ScanCompareMode::EqualToInitial, 0u, 3258.0f, 0u, 0.0f, 0.0f));
    assert(!M2BotLogic::EvaluateScanCandidate(
        cF32, M2BotLogic::ScanValueType::Float32,
        M2BotLogic::ScanCompareMode::EqualToInitial, 0u, 2908.0f, 0u, 0.0f, 0.0f));

    M2BotLogic::ScanCandidate cF64{};
    cF64.detectedType = M2BotLogic::ScanValueType::Float64;
    cF64.initialDouble = 3258.0;
    cF64.rawDouble = 2908.0;
    cF64.hasInitialValue = true;
    assert(M2BotLogic::EvaluateScanCandidate(
        cF64, M2BotLogic::ScanValueType::Float64,
        M2BotLogic::ScanCompareMode::EqualToInitial, 0u, 0.0f, 0u, 0.0f, 0.0f, 3258.0));
    assert(!M2BotLogic::EvaluateScanCandidate(
        cF64, M2BotLogic::ScanValueType::Float64,
        M2BotLogic::ScanCompareMode::EqualToInitial, 0u, 0.0f, 0u, 0.0f, 0.0f, 2908.0));
}

void TestAsciiTextHpEncoding() {
    assert(M2BotLogic::HpEncodingByteSize(4) == 16u);

    auto decodeStr = [](const char* s, uint32_t& outHp) -> bool {
        uint8_t buf[16]{};
        const size_t n = std::min<size_t>(std::strlen(s) + 1u, sizeof(buf));
        std::memcpy(buf, s, n);
        return M2BotLogic::DecodeHpFromBytes(buf, sizeof(buf), 4, outHp);
    };
    auto decodeMaxStr = [](const char* s, uint32_t& outMax) -> bool {
        uint8_t buf[16]{};
        const size_t n = std::min<size_t>(std::strlen(s) + 1u, sizeof(buf));
        std::memcpy(buf, s, n);
        return M2BotLogic::DecodeAsciiMaxHpFromBytes(buf, sizeof(buf), outMax);
    };

    uint32_t hp = 0;
    uint32_t maxHp = 0;
    assert(decodeStr("3258", hp) && hp == 3258u);
    assert(decodeStr(" 3258", hp) && hp == 3258u);
    assert(decodeStr("2908/3258", hp) && hp == 2908u);
    assert(decodeStr("2908 / 3258", hp) && hp == 2908u);
    assert(decodeStr("0", hp) && hp == 0u);
    assert(!decodeStr("3258abc", hp));
    assert(!decodeStr("   ", hp));

    assert(decodeMaxStr("2908/3258", maxHp) && maxHp == 3258u);
    assert(decodeMaxStr("2908 / 3258", maxHp) && maxHp == 3258u);
    assert(!decodeMaxStr("3258", maxHp));

    char prev[5]{};
    assert(M2BotLogic::IsLikelyAsciiHpQuad(0x38353233u, prev) && std::string(prev) == "3258");
    assert(M2BotLogic::IsLikelyAsciiHpQuad(0x35323320u, prev) && std::string(prev) == " 325");
    assert(!M2BotLogic::IsLikelyAsciiHpQuad(3258u, prev));

    // Round-trip HpValueType=4 in offsets INI
    const std::filesystem::path tmpIni =
        std::filesystem::temp_directory_path() / "m2bot_test_ascii_hp.ini";
    std::error_code ec;
    std::filesystem::remove(tmpIni, ec);
    Metin2::OffsetConfig cfg{};
    cfg.localPlayer = 0x123456;
    cfg.offHP = 0x10;
    cfg.hpValueType = 4;
    assert(Metin2::SaveOffsetsIni(Metin2::Utf8FromPath(tmpIni), cfg));
    Metin2::OffsetConfig loaded{};
    std::string err;
    assert(Metin2::LoadOffsetsIni(Metin2::Utf8FromPath(tmpIni), loaded, &err));
    assert(loaded.hpValueType == 4);
    std::filesystem::remove(tmpIni, ec);
}

void TestV210AuditFixes() {
    // 1. Version constants
    static_assert(M2BOT_VERSION_MAJOR == 2 && M2BOT_VERSION_MINOR == 7 && M2BOT_VERSION_PATCH == 10);
    assert(std::string(M2BOT_VERSION_TAG) == "v2.7.10");
    assert(std::string(M2BOT_VERSION_STRING) == "2.7.10");

    // 1b. Auto-farm should not swing at empty air when target is far away on radar
    {
        M2BotLogic::BotSettings s{};
        s.autoFarm = true;
        s.attackWithoutTarget = false;
        s.meleeApproachRange = 180.0f;
        M2BotLogic::BotTelemetry t{};
        t.nearestVID = 1001;
        t.nearestDistance = 2500.0f;
        assert(!M2BotLogic::ShouldTriggerAutoAttack(s, t));
        t.nearestDistance = 150.0f;
        assert(M2BotLogic::ShouldTriggerAutoAttack(s, t));
        t.nearestDistance = 2500.0f;
        s.attackWithoutTarget = true;
        assert(M2BotLogic::ShouldTriggerAutoAttack(s, t));
    }

    // 2. ASCII HP/SP direct pointer (offHP == 0 / offMP == 0) & MpValueType inheritance/round-trip
    Metin2::OffsetConfig asciiCfg{};
    asciiCfg.localPlayer = 0x100000;
    asciiCfg.manaBase = 0x200000;
    asciiCfg.hpValueType = 4;
    assert(asciiCfg.HasHpOffsets());
    assert(asciiCfg.EffectiveMpValueType() == 4);
    assert(asciiCfg.HasManaOffsets());
    asciiCfg.mpValueType = 0; // explicit UInt32 SP alongside ASCII HP
    assert(asciiCfg.EffectiveMpValueType() == 0);
    assert(!asciiCfg.HasManaOffsets()); // UInt32 SP still requires offMP != 0
    asciiCfg.offMP = 0x9D;
    assert(asciiCfg.HasManaOffsets());

    // 3. EntityOffPosX/Y validated by HasEntityOffsets + Stride/SlotOffset INI round-trip & invalid rejection
    asciiCfg.coordBase = 0x300000;
    asciiCfg.entityListBase = 0x400000;
    asciiCfg.entityOffPosX = 0x500;
    asciiCfg.entityOffPosY = 0x504;
    asciiCfg.entityListStride = 16;
    asciiCfg.entityListSlotOffset = 12;
    asciiCfg.offAttackSpeed = 0x1A0;
    asciiCfg.attackSpeedValueType = 2;
    asciiCfg.offMoveSpeed = 0x1A8;
    asciiCfg.moveSpeedValueType = 1;
    assert(asciiCfg.HasEntityOffsets());

    const auto v210Ini = std::filesystem::temp_directory_path() / "m2bot_test_v210.ini";
    const std::string v210IniUtf8 = Metin2::Utf8FromPath(v210Ini);
    assert(Metin2::SaveOffsetsIni(v210IniUtf8, asciiCfg));
    Metin2::OffsetConfig loadedV210{};
    std::string err;
    assert(Metin2::LoadOffsetsIni(v210IniUtf8, loadedV210, &err));
    assert(loadedV210.mpValueType == 0);
    assert(loadedV210.EffectiveMpValueType() == 0);
    assert(loadedV210.offAttackSpeed == 0x1A0ULL);
    assert(loadedV210.attackSpeedValueType == 2);
    assert(loadedV210.offMoveSpeed == 0x1A8ULL);
    assert(loadedV210.moveSpeedValueType == 1);
    assert(loadedV210.entityListStride == 16u);
    assert(loadedV210.entityListSlotOffset == 12u);
    assert(loadedV210.entityOffPosX == 0x500ULL);
    assert(loadedV210.entityOffPosY == 0x504ULL);
    std::error_code ec;
    std::filesystem::remove(v210Ini, ec);

    // MoveSpeed settings round-trip in SaveBotSettingsIni / LoadBotSettingsIni
    {
        const auto sIni = std::filesystem::temp_directory_path() / "m2bot_test_movespd_settings.ini";
        const std::string sIniUtf8 = Metin2::Utf8FromPath(sIni);
        M2BotLogic::BotSettings sSave{};
        sSave.moveSpeedBoost = true;
        sSave.moveSpeedValue = 2.25f;
        sSave.moveSpeedBaseline = 1.05f;
        assert(M2BotLogic::SaveBotSettingsIni(sIniUtf8, sSave, false, false, 90));
        M2BotLogic::BotSettings sLoad{};
        bool ov = false, top = false;
        int op = 90;
        std::string serr;
        assert(M2BotLogic::LoadBotSettingsIni(sIniUtf8, sLoad, ov, top, op, &serr));
        assert(sLoad.moveSpeedBoost); // Persists user preference for auto-enable on startup
        assert(std::fabs(sLoad.moveSpeedValue - 2.25f) < 0.01f);
        assert(std::fabs(sLoad.moveSpeedBaseline - 1.05f) < 0.01f);
        std::filesystem::remove(sIni, ec);
    }

    // Invalid non-numeric EntityListStride / AttackSpeedValueType / MoveSpeedValueType must fail LoadOffsetsIni
    const auto badIni = std::filesystem::temp_directory_path() / "m2bot_test_v210_bad.ini";
    {
        std::ofstream badOut(badIni, std::ios::out | std::ios::trunc);
        badOut << "[Addresses]\nEntityListStride=abc\n";
    }
    Metin2::OffsetConfig badLoaded{};
    assert(!Metin2::LoadOffsetsIni(Metin2::Utf8FromPath(badIni), badLoaded, &err));
    {
        std::ofstream badOut2(badIni, std::ios::out | std::ios::trunc);
        badOut2 << "[EntityOffsets]\nAttackSpeedValueType=abc\n";
    }
    assert(!Metin2::LoadOffsetsIni(Metin2::Utf8FromPath(badIni), badLoaded, &err));
    {
        std::ofstream badOut3(badIni, std::ios::out | std::ios::trunc);
        badOut3 << "[EntityOffsets]\nMoveSpeedValueType=abc\n";
    }
    assert(!Metin2::LoadOffsetsIni(Metin2::Utf8FromPath(badIni), badLoaded, &err));
    std::filesystem::remove(badIni, ec);

    // 4. AutoAll unknown diff keeps normal 32-bit UInt32 HPs as UInt32 (2908->2740, 100000->99500)
    //    and detects Float64 even when low 32 bits also decrease
    std::vector<uint8_t> u0(32, 0), u1(32, 0);
    const uint32_t hpSmall0 = 2908u, hpSmall1 = 2740u;
    const uint32_t hpBig0 = 100000u, hpBig1 = 99500u;
    const double d0 = 2908.1, d1 = 2907.0;
    std::memcpy(u0.data() + 0x00, &hpSmall0, 4);
    std::memcpy(u1.data() + 0x00, &hpSmall1, 4);
    std::memcpy(u0.data() + 0x08, &hpBig0, 4);
    std::memcpy(u1.data() + 0x08, &hpBig1, 4);
    std::memcpy(u0.data() + 0x10, &d0, 8);
    std::memcpy(u1.data() + 0x10, &d1, 8);

    std::vector<M2BotLogic::ScanCandidate> uHits;
    M2BotLogic::ScanBufferUnknownDiff(
        0x10000000ULL, u0.data(), u1.data(), u0.size(),
        M2BotLogic::ScanValueType::AutoAll, M2BotLogic::ScanCompareMode::Decreased,
        0u, 0.0f, 1.0f, 0ULL, 0u, 100u, uHits);
    bool gotSmall32 = false, gotBig32 = false, gotF64 = false;
    for (const auto& c : uHits) {
        if (c.address == 0x10000000ULL && c.detectedType == M2BotLogic::ScanValueType::UInt32 && c.rawUInt32 == 2740u) {
            gotSmall32 = true;
        }
        if (c.address == 0x10000008ULL && c.detectedType == M2BotLogic::ScanValueType::UInt32 && c.rawUInt32 == 99500u) {
            gotBig32 = true;
        }
        if (c.address == 0x10000010ULL && c.detectedType == M2BotLogic::ScanValueType::Float64) {
            gotF64 = true;
        }
    }
    assert(gotSmall32 && gotBig32 && gotF64);

    std::vector<uint8_t> uMask((u0.size() / 2 + 7) / 8, 0xFFu);
    const size_t pKept = M2BotLogic::PruneUnknownDiffMask(
        u0.data(), u1.data(), u0.size(),
        M2BotLogic::ScanValueType::AutoAll, M2BotLogic::ScanCompareMode::Decreased,
        0u, 0.0f, 1.0f, uMask.data(), 0);
    assert(pKept >= 3u);

    // 5. ComputeExactScanFloatTolerance reachability for targetU32==0 and autoHpWatchMode
    assert(M2BotLogic::ComputeExactScanFloatTolerance(
        M2BotLogic::ScanValueType::AutoAll, 1.0f, true, false, false, 0u) <= 0.051f);
    assert(std::abs(M2BotLogic::ComputeExactScanFloatTolerance(
        M2BotLogic::ScanValueType::AutoIntAndFloat, 1.0f, true, true, true, 2908u) - 0.99f) < 1e-4f);

    // 6. FilterAndRankStepWatchTracks preserves initial values for EqualToInitial (A->B->A)
    M2BotLogic::ScanCandidate initCand{};
    initCand.address = 0x20001000ULL;
    initCand.rawUInt32 = 2908u;
    initCand.detectedType = M2BotLogic::ScanValueType::UInt32;
    auto watchTrack = M2BotLogic::MakeAutoHpTrack(initCand);
    M2BotLogic::UpdateAutoHpTrackSample(watchTrack, 2740u, 0.0f);
    const auto filtered = M2BotLogic::FilterAndRankStepWatchTracks({ watchTrack }, 16u, false);
    assert(filtered.size() == 1 && filtered[0].hasInitialValue && filtered[0].initialUInt32 == 2908u);
    assert(M2BotLogic::EvaluateScanCandidate(
        filtered[0], M2BotLogic::ScanValueType::UInt32, M2BotLogic::ScanCompareMode::EqualToInitial,
        2908u, 0.0f, 0u, 0.0f, 0.0f));

    // 7. ComputeApproachStep negative/NaN stopDistance, SelectPrimaryTargetIndex NaN guard, BelowTarget normalized float
    float nx = 0.0f, ny = 0.0f;
    assert(M2BotLogic::ComputeApproachStep(0.0f, 0.0f, 50.0f, 0.0f, -100.0f, 100.0f, nx, ny));
    assert(nx <= 40.001f);
    assert(!M2BotLogic::ComputeApproachStep(
        0.0f, 0.0f, 5.0f, 0.0f, std::numeric_limits<float>::quiet_NaN(), 100.0f, nx, ny));

    M2BotLogic::BotSettings tgtSettings{};
    tgtSettings.targetPriority = M2BotLogic::TargetPriority::Nearest;
    M2BotLogic::EntityInfo nanEnt{};
    nanEnt.distance = std::numeric_limits<float>::quiet_NaN();
    M2BotLogic::EntityInfo okEnt{};
    okEnt.distance = 120.0f;
    assert(M2BotLogic::SelectPrimaryTargetIndex({ nanEnt, okEnt }, tgtSettings) == 1);

    M2BotLogic::ScanCandidate normHp{};
    normHp.rawFloat = 1.0f;
    normHp.detectedType = M2BotLogic::ScanValueType::Float32;
    assert(M2BotLogic::EvaluateScanCandidate(
        normHp, M2BotLogic::ScanValueType::Float32, M2BotLogic::ScanCompareMode::BelowTarget,
        0u, 0.40f, 1u, 1.0f, 0.05f));

    // 8. EntitySliceLayout overflow guard & MapRadarRange=25000 round-trip
    M2BotLogic::EntitySliceLayout safeSlice{};
    safeSlice.minOffset = 0x100;
    safeSlice.spanSize = 16;
    safeSlice.canBatch = true;
    std::vector<uint8_t> dummyBuf(16, 0);
    uint32_t tmpVal = 0;
    assert(!safeSlice.Extract(dummyBuf, (std::numeric_limits<uint64_t>::max)() - 1ULL, tmpVal));

    M2BotLogic::BotSettings radarCfg{};
    radarCfg.mapRadarRange = 25000.0f;
    const auto setIni = std::filesystem::temp_directory_path() / "m2bot_test_radar25k.ini";
    assert(M2BotLogic::SaveBotSettingsIni(Metin2::Utf8FromPath(setIni), radarCfg, false, false, 90));
    M2BotLogic::BotSettings loadedRadar{};
    bool ov = false, top = false;
    int op = 90;
    assert(M2BotLogic::LoadBotSettingsIni(Metin2::Utf8FromPath(setIni), loadedRadar, ov, top, op, &err));
    assert(std::abs(loadedRadar.mapRadarRange - 25000.0f) < 1e-2f);
    std::filesystem::remove(setIni, ec);

    // 9. ExtractCandidatesFromStableMask resume with startOffset/outNextOffset produces zero duplicates
    size_t resumeOff = 0;
    std::vector<M2BotLogic::ScanCandidate> partRes;
    M2BotLogic::ExtractCandidatesFromStableMask(
        0x10000000ULL, u0.data(), u0.size(), uMask.data(),
        M2BotLogic::ScanValueType::AutoAll, 0ULL, 0u, 1u, partRes, 0u, &resumeOff);
    assert(partRes.size() == 1u && resumeOff < u0.size());
    M2BotLogic::ExtractCandidatesFromStableMask(
        0x10000000ULL, u0.data(), u0.size(), uMask.data(),
        M2BotLogic::ScanValueType::AutoAll, 0ULL, 0u, 16u, partRes, resumeOff, &resumeOff);
    assert(partRes.size() >= 3u);
    assert(partRes[0].address < partRes[1].address);
}

void TestV272RegressionFixes() {
    // 1. ScanValueType::AsciiText mapping & exact/narrowing scan
    assert(M2BotLogic::ComboIndexToScanValueType(6) == M2BotLogic::ScanValueType::AsciiText);
    assert(M2BotLogic::ScanValueTypeToHpEncoding(M2BotLogic::ScanValueType::AsciiText) == 4);

    std::vector<uint8_t> asciiMem(64, 0);
    std::memcpy(asciiMem.data() + 5, "12500", 6);
    std::memcpy(asciiMem.data() + 32, "500", 4);
    std::vector<M2BotLogic::ScanCandidate> ascHits;
    M2BotLogic::ScanBufferForCandidates(
        0x20000000ULL, asciiMem.data(), asciiMem.size(),
        M2BotLogic::ScanValueType::AsciiText, 12500u, 12500.0f, 0.0f,
        0ULL, 0u, 100u, ascHits, true, true);
    assert(ascHits.size() == 1u);
    assert(ascHits[0].address == 0x20000005ULL);
    assert(ascHits[0].detectedType == M2BotLogic::ScanValueType::AsciiText);
    assert(ascHits[0].rawUInt32 == 12500u);
    assert(ascHits[0].initialUInt32 == 12500u);

    // Narrow with Decreased (12500 -> 9800), then EqualToInitial back to 12500
    assert(M2BotLogic::EvaluateScanCandidate(
        ascHits[0], M2BotLogic::ScanValueType::AsciiText, M2BotLogic::ScanCompareMode::Decreased,
        9800u, 9800.0f, 0u, 0.0f, 0.0f));
    ascHits[0].rawUInt32 = 9800u;
    assert(M2BotLogic::EvaluateScanCandidate(
        ascHits[0], M2BotLogic::ScanValueType::AsciiText, M2BotLogic::ScanCompareMode::EqualToInitial,
        12500u, 12500.0f, 0u, 0.0f, 0.0f));
    assert(!M2BotLogic::EvaluateScanCandidate(
        ascHits[0], M2BotLogic::ScanValueType::AsciiText, M2BotLogic::ScanCompareMode::EqualToInitial,
        9800u, 9800.0f, 0u, 0.0f, 0.0f));

    // 2. IsLikelyAsciiHpQuad catches 3+ digit null-terminated strings like "500\0" and rejects noise
    uint32_t q500 = 0;
    std::memcpy(&q500, "500\0", 4);
    char asciiOut[5]{};
    assert(M2BotLogic::IsLikelyAsciiHpQuad(q500, asciiOut));
    assert(std::string(asciiOut) == "500");

    uint32_t qNoise = 0;
    std::memcpy(&qNoise, "50\0A", 4);
    assert(!M2BotLogic::IsLikelyAsciiHpQuad(qNoise, asciiOut));

    // 3. OffsetConfig INI roundtrip for EntityOffPosX/Y, MpValueType, HpValueType=4, OffName, SpeedBase
    Metin2::OffsetConfig off{};
    off.processName = "metin2client.exe";
    off.hpValueType = 4;
    off.mpValueType = 2;
    off.offName = -0x24;
    off.entityOffPosX = 0x510;
    off.entityOffPosY = 0x514;
    off.speedBase = 0x123456;
    off.offMoveSpeed = 0x700;
    const auto iniPath = std::filesystem::temp_directory_path() / "m2bot_test_v272_offsets.ini";
    assert(Metin2::SaveOffsetsIni(Metin2::Utf8FromPath(iniPath), off));
    Metin2::OffsetConfig loaded{};
    std::string err;
    assert(Metin2::LoadOffsetsIni(Metin2::Utf8FromPath(iniPath), loaded, &err));
    assert(loaded.hpValueType == 4);
    assert(loaded.mpValueType == 2);
    assert(loaded.EffectiveMpValueType() == 2);
    assert(loaded.offName == -0x24);
    assert(loaded.entityOffPosX == 0x510);
    assert(loaded.entityOffPosY == 0x514);
    assert(loaded.speedBase == 0x123456);
    assert(loaded.offMoveSpeed == 0x700);
    std::error_code ec;
    std::filesystem::remove(iniPath, ec);
}

void TestAntiKickSafeLimits() {
    M2BotLogic::BotSettings s{};
    s.safeAntiKickMode = true;
    s.teleportStepSize = 600.0f;
    s.approachIntervalMs = 120u;
    s.meleeApproachRange = 25.0f;
    s.pullDistance = 3500.0f;
    s.pullIntervalMs = 100u;
    s.maxPullPerTick = 64;
    s.attackSpeedBoost = true;
    s.attackCooldownMs = 80u;
    s.pickupSweepRadius = 900.0f;

    assert(M2BotLogic::EffectiveApproachStep(s) <= 140.0f);
    assert(M2BotLogic::EffectiveApproachIntervalMs(s) >= 240u);
    assert(M2BotLogic::EffectiveMeleeApproachRange(s) >= 95.0f);
    assert(M2BotLogic::EffectivePullDistance(s) <= 1400.0f);
    assert(M2BotLogic::EffectivePullIntervalMs(s) >= 550u);
    assert(M2BotLogic::EffectiveMaxPullPerTick(s) <= 8);
    assert(M2BotLogic::EffectivePullStepSize(s) <= 300.0f);
    assert(M2BotLogic::EffectiveAttackCooldownMs(s) >= 110u);
    assert(M2BotLogic::EffectiveSweepRadius(s) <= 320.0f);
    assert(M2BotLogic::EffectiveSweepStepDelayMs(s) >= 240ULL);

    s.safeAntiKickMode = false;
    assert(std::abs(M2BotLogic::EffectiveApproachStep(s) - 600.0f) < 1e-3f);
    assert(M2BotLogic::EffectiveApproachIntervalMs(s) == 120u);
    assert(std::abs(M2BotLogic::EffectivePullDistance(s) - 3500.0f) < 1e-3f);
    assert(M2BotLogic::EffectivePullIntervalMs(s) == 100u);
    assert(M2BotLogic::EffectiveMaxPullPerTick(s) == 64);

    // INI round-trip for SafeAntiKickMode & ApproachIntervalMs
    s.safeAntiKickMode = false;
    s.approachIntervalMs = 310u;
    const auto setIni = std::filesystem::temp_directory_path() / "m2bot_test_antikick.ini";
    assert(M2BotLogic::SaveBotSettingsIni(Metin2::Utf8FromPath(setIni), s, false, false, 90));
    M2BotLogic::BotSettings loaded{};
    assert(loaded.safeAntiKickMode);
    bool ov = false, top = false;
    int op = 90;
    std::string err;
    assert(M2BotLogic::LoadBotSettingsIni(Metin2::Utf8FromPath(setIni), loaded, ov, top, op, &err));
    assert(!loaded.safeAntiKickMode);
    assert(loaded.approachIntervalMs == 310u);
    std::error_code ec;
    std::filesystem::remove(setIni, ec);
}

void TestFishBubbleAndAutoBindHelpers() {
    // Fish bubble must NOT trigger before 2000 ms even on bright glare
    assert(!M2BotLogic::IsFishBubbleDetected(1500ULL, 240, 5, 225, 110, 0));
    // Single bright pixel glint is rejected (requires bright cluster >= 2)
    assert(!M2BotLogic::IsFishBubbleDetected(2600ULL, 240, 1, 225, 110, 0));
    // Static bright background without jump is rejected
    assert(!M2BotLogic::IsFishBubbleDetected(2600ULL, 232, 3, 225, 228, 3));
    // Calm water + real white bubble cluster triggers reliably
    assert(M2BotLogic::IsFishBubbleDetected(2600ULL, 238, 3, 225, 120, 0));
    // Brighter water + clear cluster spike triggers reliably
    assert(M2BotLogic::IsFishBubbleDetected(2600ULL, 242, 6, 225, 226, 2));

    // Metin2 zero-input heuristic scorer
    const int realScore = M2BotLogic::ScoreMetin2HpSpQuad(
        4800u, 4800u, 1500u, 1500u,
        55u, 1250000u, 800u, 800u, 130u, 145u);
    assert(realScore >= 450);

    // Random noise without Metin2 neighbors must stay below threshold
    const int bogusScore = M2BotLogic::ScoreMetin2HpSpQuad(
        4800u, 4800u, 1500u, 1500u,
        0u, 0u, 0u, 0u, 0u, 0u);
    assert(bogusScore < 450);

    // Impossible HP > MaxHP or MaxSP > MaxHP must return 0
    assert(M2BotLogic::ScoreMetin2HpSpQuad(5000u, 4000u, 1000u, 1000u, 55u, 1000u, 800u, 800u, 120u, 120u) == 0);
    assert(M2BotLogic::ScoreMetin2HpSpQuad(1000u, 2000u, 3000u, 4000u, 55u, 1000u, 800u, 800u, 120u, 120u) == 0);
}

void TestTwoMapPointerIntersection() {
    M2BotLogic::PointerChainCandidate a1{};
    a1.moduleName = "";
    a1.moduleRva = 0x100000;
    a1.chainOffsets = { 0x10, 0x24 };
    a1.structOffset = 0x420;
    a1.verified = true;
    a1.baseStable = true;
    a1.valueStable = true;

    M2BotLogic::PointerChainCandidate a2{};
    a2.moduleName = "game.dll";
    a2.moduleRva = 0x100000;
    a2.chainOffsets = { 0x10, 0x24 };
    a2.structOffset = 0x420;
    a2.verified = true;
    a2.baseStable = true;
    a2.valueStable = true;

    M2BotLogic::PointerChainCandidate b1{};
    b1.moduleName = "";
    b1.moduleRva = 0x222222;
    b1.chainOffsets = { 0x8 };
    b1.structOffset = 0x1800; // larger struct offset -> lower priority than a1
    b1.verified = true;
    b1.baseStable = true;
    b1.valueStable = true;

    M2BotLogic::PointerChainCandidate map1Only{};
    map1Only.moduleRva = 0x333333;
    map1Only.chainOffsets = { 0x4 };
    map1Only.structOffset = 0x100;

    std::vector<M2BotLogic::PointerChainCandidate> map1 = { map1Only, b1, a1, a1 };
    std::vector<M2BotLogic::PointerChainCandidate> map2 = { a2, b1, a1 };

    const auto common = M2BotLogic::IntersectPointerChains(map1, map2);
    // a2 has different moduleName ("game.dll" vs ""), so it must NOT falsely match a1!
    assert(common.size() == 2);
    assert(common[0].moduleRva == 0x100000 && common[0].structOffset == 0x420);
    assert(common[1].moduleRva == 0x222222 && common[1].structOffset == 0x1800);
}

void TestCustomPickupKeyBinding() {
    assert(!M2BotLogic::IsAssignableKeyVk(0));
    assert(!M2BotLogic::IsAssignableKeyVk(0x1Bu)); // ESC
    assert(!M2BotLogic::IsAssignableKeyVk(0x10u)); // Shift
    assert(!M2BotLogic::IsAssignableKeyVk(0x11u)); // Ctrl
    assert(M2BotLogic::IsAssignableKeyVk('Q'));
    assert(M2BotLogic::IsAssignableKeyVk(0x20u));  // Space
    assert(M2BotLogic::IsAssignableKeyVk(0x74u));  // F5

    assert(M2BotLogic::FormatVirtualKeyName('Q') == "Q");
    assert(M2BotLogic::FormatVirtualKeyName(0x20u) == "Space");
    assert(M2BotLogic::FormatVirtualKeyName(0x74u) == "F5");

    M2BotLogic::BotSettings s{};
    s.pickupKeyIndex = 5;
    s.customPickupVk = 'Q';
    const auto iniPath = std::filesystem::temp_directory_path() / "m2bot_test_pickup_key.ini";
    assert(M2BotLogic::SaveBotSettingsIni(Metin2::Utf8FromPath(iniPath), s, false, false, 90));

    M2BotLogic::BotSettings loaded{};
    bool ov = false, top = false;
    int op = 90;
    std::string err;
    assert(M2BotLogic::LoadBotSettingsIni(Metin2::Utf8FromPath(iniPath), loaded, ov, top, op, &err));
    assert(loaded.pickupKeyIndex == 5);
    assert(loaded.customPickupVk == 'Q');

    std::error_code ec;
    std::filesystem::remove(iniPath, ec);
}

void TestV278TeleportAndWalkBoostHotkeyAndEntityDistance() {
    // 1. Opposite Y-sign when raw dist > collectRange (e.g. +38400 vs -38400)
    float ex1 = 47850.0f;
    float ey1 = -38400.0f;
    const float d1 = M2BotLogic::ResolveEntityDistance2D(47800.0f, 38400.0f, ex1, ey1, 4000.0f);
    assert(ey1 > 0.0f);
    assert(d1 >= 49.0f && d1 <= 51.0f);

    // 2. Opposite Y-sign even when raw dist <= collectRange (e.g. 2 * |posY| <= collectRange,
    //    which previously left entities on radar while Menzilde & Etki Alani stayed 0!)
    float ex2 = 47820.0f;
    float ey2 = -1500.0f;
    const float d2 = M2BotLogic::ResolveEntityDistance2D(47800.0f, 1500.0f, ex2, ey2, 4000.0f);
    assert(ey2 > 0.0f);
    assert(d2 >= 19.0f && d2 <= 21.0f);

    // 3. Opposite Y-sign near map edge (100 < |posY| <= 1000)
    float ex3 = 47800.0f;
    float ey3 = -600.0f;
    const float d3 = M2BotLogic::ResolveEntityDistance2D(47800.0f, 600.0f, ex3, ey3, 4000.0f);
    assert(ey3 > 0.0f);
    assert(d3 < 1.0f);

    // 4. Same-sign normal distant entity must NOT be flipped
    float ex4 = 47800.0f;
    float ey4 = 41000.0f;
    const float d4 = M2BotLogic::ResolveEntityDistance2D(47800.0f, 38400.0f, ex4, ey4, 4000.0f);
    assert(ey4 == 41000.0f);
    assert(d4 >= 2599.0f && d4 <= 2601.0f);

    // 5. WalkBoostToggleVk settings INI round-trip
    M2BotLogic::BotSettings s{};
    s.walkBoostToggleVk = 0x74u; // F5
    const auto iniPath = std::filesystem::temp_directory_path() / "m2bot_test_walkboost_vk.ini";
    assert(M2BotLogic::SaveBotSettingsIni(Metin2::Utf8FromPath(iniPath), s, false, false, 90));

    M2BotLogic::BotSettings loaded{};
    bool ov = false, top = false;
    int op = 90;
    std::string err;
    assert(M2BotLogic::LoadBotSettingsIni(Metin2::Utf8FromPath(iniPath), loaded, ov, top, op, &err));
    assert(loaded.walkBoostToggleVk == 0x74u);

    std::error_code ec;
    std::filesystem::remove(iniPath, ec);
}

} // namespace

int main() {
    TestHexAndChainParsing();
    TestOffsetsIniRoundTripAndValidation();
    TestCooldownAndAutomationRules();
    TestEntityFilteringAndSliceLayout();
    TestClientProfilesAndScannerLogic();
    TestAdvancedCombatRecoveryAndMapLogic();
    TestBeginnerOffsetDiscoveryTools();
    TestSpManaDetectionAndOffsets();
    TestAutoHpAlignedScanAndSingleDropFallback();
    TestPointerChainMultiModuleAndVolatilityRules();
    TestAnalyticalOneShotDiscoveryEngine();
    TestImage2RegressionFixes();
    TestImage3RegressionFixes();
    TestAutoHpDamageAndFallbackImprovements();
    TestNoIdleFalseLockOrBogusMaxHpSp();
    TestImage4RegressionFixes();
    TestImage5RegressionFixes();
    TestImage6StepWatchAndUnalignedFixes();
    TestStepWatchSiblingMaxHpAndRealDropRanking();
    TestAuditPassFixes();
    TestImage7BroadWatchAndEncryptedScanFixes();
    TestUnknownOverflowAndEncryptedRankingFixes();
    TestContinuousDropMaskExtractionAndRanking();
    TestGeneralBugRegressionFixes();
    TestSettingsIniRoundTripAndAuditFixes();
    TestScannerMathAndBoundaryFixes();
    TestItemToggleABAScanMode();
    TestAsciiTextHpEncoding();
    TestV210AuditFixes();
    TestV272RegressionFixes();
    TestAntiKickSafeLimits();
    TestFishBubbleAndAutoBindHelpers();
    TestTwoMapPointerIntersection();
    TestCustomPickupKeyBinding();
    TestV278TeleportAndWalkBoostHotkeyAndEntityDistance();
    std::puts("All M2Bot logic tests passed!");
    return 0;
}
