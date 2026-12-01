#include "BotInternal.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <new>
#include <sstream>
#include <unordered_map>

using namespace M2BotInternal;

void GameAutomationEngine::StartPointerScan(const MemoryManager& memory, uint64_t targetAddr, int assignPurpose) {
    if (!memory.IsAttached()) {
        m_ptrScanner.statusMessage = "Pointer tarama için önce oyuna bağlanın.";
        return;
    }
    if (targetAddr < 0x10000ULL) {
        m_ptrScanner.statusMessage = "Geçerli bir hedef bellek adresi seçin.";
        return;
    }
    PointerTargetSpec spec{};
    spec.address = targetAddr;
    spec.valueType = (assignPurpose == 2) ? 1 : m_offsets.hpValueType;
    spec.siblingMaxHpAddr = m_wizard.autoMaxHpAddress;
    spec.analyticScore = 1000;
    if (assignPurpose == 2) {
        for (const auto& cc : m_coordScan.candidates) {
            if (cc.address == targetAddr) {
                spec.coordPairGap = cc.pairGap;
                break;
            }
        }
    }
    m_wizard.autoBatchPtrMode = false;
    StartMultiPointerScan(memory, { spec }, assignPurpose);
}

void GameAutomationEngine::StartMultiPointerScan(const MemoryManager& memory,
                                                   std::vector<PointerTargetSpec> targets,
                                                   int assignPurpose) {
    if (!memory.IsAttached()) {
        m_ptrScanner.statusMessage = "Pointer tarama için önce oyuna bağlanın.";
        return;
    }

    std::erase_if(targets, [](const PointerTargetSpec& s) { return s.address < 0x10000ULL; });
    if (targets.empty()) {
        m_ptrScanner.statusMessage = "Geçerli bir hedef bellek adresi seçin.";
        return;
    }
    std::sort(targets.begin(), targets.end(), [](const PointerTargetSpec& a, const PointerTargetSpec& b) {
        if (a.address != b.address) return a.address < b.address;
        return a.analyticScore > b.analyticScore;
    });
    targets.erase(
        std::unique(targets.begin(), targets.end(), [](const PointerTargetSpec& a, const PointerTargetSpec& b) {
            return a.address == b.address;
        }),
        targets.end());

    const int preservedMaxDepth = m_ptrScanner.maxDepth;
    const bool preservedDlls = m_ptrScanner.includeGameDlls;

    ResetPointerScan();
    m_ptrScanner.maxStructOffset = 0x4000;
    m_ptrScanner.maxChainOffset = 0x1000;
    m_ptrScanner.maxDepth = std::clamp(preservedMaxDepth, 1, 5);
    m_ptrScanner.activeDepth = m_ptrScanner.maxDepth;
    m_ptrScanner.includeGameDlls = preservedDlls;
    m_ptrScanner.targetSpecs = std::move(targets);
    m_ptrScanner.targetAddress = m_ptrScanner.targetSpecs[0].address;
    CopyStringToBuffer(Metin2::FormatHex(m_ptrScanner.targetAddress), m_ptrScanner.targetAddressInput, sizeof(m_ptrScanner.targetAddressInput));
    m_ptrScanner.assignPurpose = assignPurpose;

    // Tum yazilabilir bolgeler + statik EXE/DLL salt okunur (.rdata) bolumlerini topla
    m_ptrScanner.regions = memory.QueryReadableRegions(true);
    const auto staticRegs = memory.QueryStaticModuleRegions(m_ptrScanner.includeGameDlls, true);
    for (const auto& sr : staticRegs) {
        if (!sr.isWritable) {
            m_ptrScanner.regions.push_back(sr);
        }
    }
    if (m_ptrScanner.regions.empty()) {
        m_ptrScanner.regions = memory.QueryReadableRegions(false);
    }
    if (m_ptrScanner.regions.empty()) {
        m_ptrScanner.statusMessage = "Okunabilir bellek bölgesi bulunamadı.";
        return;
    }

    m_ptrScanner.totalBytes = 0;
    for (const auto& reg : m_ptrScanner.regions) {
        m_ptrScanner.totalBytes += reg.size;
    }

    const uint64_t modBase = memory.GetModuleBase();
    const uint32_t modSize = memory.GetModuleSize();
    m_ptrScanner.sortedTargets.reserve(m_ptrScanner.targetSpecs.size());
    for (const auto& spec : m_ptrScanner.targetSpecs) {
        m_ptrScanner.sortedTargets.push_back(spec.address);

        uint64_t directRva = 0;
        std::string directMod;
        bool inStaticMod = false;
        if (M2BotLogic::IsInsideModule(spec.address, modBase, modSize)) {
            directRva = spec.address - modBase;
            inStaticMod = true;
        } else if (m_ptrScanner.includeGameDlls) {
            for (const auto& mod : memory.GetCachedModules()) {
                if (!mod.isMainModule && !mod.isSystemModule &&
                    M2BotLogic::IsInsideModule(spec.address, mod.base, mod.size)) {
                    directRva = spec.address - mod.base;
                    directMod = mod.name;
                    inStaticMod = true;
                    break;
                }
            }
        }
        if (inStaticMod) {
            M2BotLogic::PointerChainCandidate direct{};
            direct.moduleRva = directRva;
            direct.moduleName = std::move(directMod);
            direct.structOffset = 0;
            direct.resolvedBase = spec.address;
            direct.targetAddress = spec.address;
            direct.valueType = spec.valueType;
            uint8_t vb[8]{};
            const size_t valBytes = M2BotLogic::HpEncodingByteSize(spec.valueType);
            uint32_t liveU32 = 0;
            if (memory.ReadBytes(spec.address, vb, valBytes) &&
                M2BotLogic::DecodeHpFromBytes(vb, valBytes, spec.valueType, liveU32)) {
                direct.liveUInt32 = liveU32;
                std::memcpy(&direct.liveFloat, vb, sizeof(float));
                direct.verified = true;
            }
            m_ptrScanner.results.push_back(std::move(direct));
        }
    }

    m_ptrScanner.regionIdx = 0;
    m_ptrScanner.regionOffset = 0;
    m_ptrScanner.bytesScanned = 0;
    m_ptrScanner.phase = PointerScannerState::Phase::Pass1;
    m_ptrScanner.scanning = true;
    char sMsg[160]{};
    std::snprintf(
        sMsg,
        sizeof(sMsg),
        "Seviye 1 analitik tarama (%zu hedef | ±0x%X ofset)...",
        m_ptrScanner.targetSpecs.size(),
        m_ptrScanner.maxStructOffset);
    m_ptrScanner.statusMessage = sMsg;
}

void GameAutomationEngine::ResetPointerScan() {
    m_ptrScanner.scanning = false;
    m_ptrScanner.phase = PointerScannerState::Phase::Idle;
    m_ptrScanner.autoEscalatedDepth = false;
    m_ptrScanner.autoExpandedOffset = false;
    m_ptrScanner.activeDepth = std::clamp(m_ptrScanner.maxDepth, 1, 5);
    m_ptrScanner.regions.clear();
    m_ptrScanner.regionIdx = 0;
    m_ptrScanner.regionOffset = 0;
    m_ptrScanner.bytesScanned = 0;
    m_ptrScanner.totalBytes = 0;
    m_ptrScanner.verifySampleCount = 0;
    m_ptrScanner.verifyTimer.Reset();
    m_ptrScanner.verifyInitialBases.clear();
    m_ptrScanner.verifyLastValues.clear();
    m_ptrScanner.verifyPrevDir.clear();
    m_ptrScanner.verifyReversals.clear();
    m_ptrScanner.verifyWildJumps.clear();
    m_ptrScanner.targetSpecs.clear();
    m_ptrScanner.sortedTargets.clear();
    m_ptrScanner.targetToFrontierIdx.clear();
    m_ptrScanner.pass1Clusters.clear();
    m_ptrScanner.analyzePass1Cursor = 0;
    m_ptrScanner.pass1RawMatches = 0;
    m_ptrScanner.pass1UniqueBases = 0;
    m_ptrScanner.pass1VtableBases = 0;
    m_ptrScanner.pass1FilteredTargets = 0;
    m_ptrScanner.lastRawChainsFound = 0;
    m_ptrScanner.lastStableChainsFound = 0;
    m_ptrScanner.frontier1.clear();
    m_ptrScanner.frontier2.clear();
    m_wizard.activePtrPreviewIdx = -1;
    m_ptrScanner.frontier3.clear();
    m_ptrScanner.frontier4.clear();
    m_ptrScanner.results.clear();
    m_ptrScanner.passMatches.clear();
    m_ptrScanner.statusMessage.clear();
}

void GameAutomationEngine::StepPointerScan(const MemoryManager& memory, uint64_t nowMs) {
    if (!m_ptrScanner.scanning) {
        return;
    }

    try {
    const ULONGLONG startTick = GetTickCount64();
    constexpr ULONGLONG kFrameBudgetMs = 24;

    const size_t ptrSize = memory.GetPointerSize();
    const uint64_t modBase = memory.GetModuleBase();
    const uint32_t modSize = memory.GetModuleSize();
    const int scanMaxDepth = std::clamp(m_ptrScanner.activeDepth, 1, 5);
    const uint64_t maxStructOff = static_cast<uint64_t>(std::clamp(m_ptrScanner.maxStructOffset, 0x100, 0x10000));
    const uint64_t maxChainOff = static_cast<uint64_t>(std::clamp(m_ptrScanner.maxChainOffset, 0x40, 0x2000));

    auto resolveStaticModulePtr = [&](uint64_t ptrAddr, uint64_t& outRva, std::string& outModName) -> bool {
        if (M2BotLogic::IsInsideModule(ptrAddr, modBase, modSize)) {
            outRva = ptrAddr - modBase;
            outModName.clear();
            return true;
        }
        if (m_ptrScanner.includeGameDlls) {
            for (const auto& mod : memory.GetCachedModules()) {
                if (!mod.isMainModule && !mod.isSystemModule &&
                    M2BotLogic::IsInsideModule(ptrAddr, mod.base, mod.size)) {
                    outRva = ptrAddr - mod.base;
                    outModName = mod.name;
                    return true;
                }
            }
        }
        return false;
    };

    auto getCandidateRootAddress = [&](const M2BotLogic::PointerChainCandidate& cand) -> uint64_t {
        const uint64_t base = cand.moduleName.empty()
            ? modBase
            : memory.GetModuleBaseForName(cand.moduleName);
        return (base != 0) ? (base + cand.moduleRva) : 0;
    };

    auto getTargetSpecForIdx = [&](int32_t idx) -> PointerTargetSpec {
        if (idx >= 0 && static_cast<size_t>(idx) < m_ptrScanner.targetSpecs.size()) {
            return m_ptrScanner.targetSpecs[static_cast<size_t>(idx)];
        }
        PointerTargetSpec fallback{};
        fallback.address = m_ptrScanner.targetAddress;
        fallback.valueType = m_offsets.hpValueType;
        fallback.siblingMaxHpAddr = m_wizard.autoMaxHpAddress;
        return fallback;
    };

    auto buildFullMemoryRegions = [&](std::vector<MemoryRegion>& outRegs, uint64_t& outTotalBytes) {
        outRegs = memory.QueryReadableRegions(true);
        const auto staticRegs = memory.QueryStaticModuleRegions(m_ptrScanner.includeGameDlls, true);
        for (const auto& sr : staticRegs) {
            if (!sr.isWritable) {
                outRegs.push_back(sr);
            }
        }
        if (outRegs.empty()) {
            outRegs = memory.QueryReadableRegions(false);
        }
        outTotalBytes = 0;
        for (const auto& r : outRegs) {
            outTotalBytes += r.size;
        }
    };

    auto buildStaticModuleRegions = [&](std::vector<MemoryRegion>& outRegs, uint64_t& outTotalBytes) {
        outRegs = memory.QueryStaticModuleRegions(m_ptrScanner.includeGameDlls, true);
        outTotalBytes = 0;
        for (const auto& r : outRegs) {
            outTotalBytes += r.size;
        }
    };

    auto compactFrontier = [&](std::vector<M2BotLogic::PointerFrontierNode>& vec, size_t keepTarget) {
        if (vec.size() <= keepTarget) {
            return;
        }
        const uint64_t alignMask = (ptrSize == 8) ? 7ULL : 3ULL;
        std::sort(vec.begin(), vec.end(),
                  [&](const M2BotLogic::PointerFrontierNode& a, const M2BotLogic::PointerFrontierNode& b) {
                      const uint32_t sa =
                          (a.hasVtable ? 10000u : 0u) +
                          static_cast<uint32_t>(a.objectScore) +
                          ((a.pointedBase & alignMask) == 0ULL ? 500u : 0u) +
                          ((a.offsetToChild <= 0x400ULL) ? 400u : ((a.offsetToChild <= 0x1000ULL) ? 200u : 0u));
                      const uint32_t sb =
                          (b.hasVtable ? 10000u : 0u) +
                          static_cast<uint32_t>(b.objectScore) +
                          ((b.pointedBase & alignMask) == 0ULL ? 500u : 0u) +
                          ((b.offsetToChild <= 0x400ULL) ? 400u : ((b.offsetToChild <= 0x1000ULL) ? 200u : 0u));
                      if (sa != sb) return sa > sb;
                      return a.offsetToChild < b.offsetToChild;
                  });
        const size_t targetCount = m_ptrScanner.targetSpecs.size();
        if (targetCount > 1u) {
            const size_t perTargetCap = std::max<size_t>(32u, keepTarget / targetCount);
            std::vector<size_t> counts(targetCount, 0);
            std::vector<uint8_t> kept(vec.size(), 0);
            std::vector<M2BotLogic::PointerFrontierNode> balanced;
            balanced.reserve(keepTarget);
            for (size_t i = 0; i < vec.size() && balanced.size() < keepTarget; ++i) {
                const int32_t tIdx = vec[i].rootTargetIdx;
                if (tIdx >= 0 && static_cast<size_t>(tIdx) < targetCount &&
                    counts[static_cast<size_t>(tIdx)] < perTargetCap) {
                    ++counts[static_cast<size_t>(tIdx)];
                    kept[i] = 1;
                    balanced.push_back(vec[i]);
                }
            }
            for (size_t i = 0; i < vec.size() && balanced.size() < keepTarget; ++i) {
                if (!kept[i]) {
                    balanced.push_back(vec[i]);
                }
            }
            vec = std::move(balanced);
            return;
        }
        vec.resize(keepTarget);
    };

    auto scanChunkOrPagesForMatches = [&](uint64_t baseAddr,
                                          size_t chunkLen,
                                          uint64_t maxOff,
                                          auto&& onMatch) {
        m_ptrScanner.chunkBuffer.resize(chunkLen);
        if (memory.ReadBytes(baseAddr, m_ptrScanner.chunkBuffer.data(), chunkLen)) {
            m_ptrScanner.passMatches.clear();
            M2BotLogic::FindPointerMatchesInBuffer(
                baseAddr,
                m_ptrScanner.chunkBuffer.data(),
                chunkLen,
                ptrSize,
                m_ptrScanner.sortedTargets,
                maxOff,
                65536,
                m_ptrScanner.passMatches,
                4);
            for (const auto& m : m_ptrScanner.passMatches) {
                onMatch(m);
            }
        } else {
            constexpr size_t kPage = 4096;
            for (size_t pOff = 0; pOff < chunkLen; pOff += kPage) {
                const size_t pLen = std::min(kPage, chunkLen - pOff);
                if (memory.ReadBytes(baseAddr + pOff, m_ptrScanner.chunkBuffer.data(), pLen)) {
                    m_ptrScanner.passMatches.clear();
                    M2BotLogic::FindPointerMatchesInBuffer(
                        baseAddr + pOff,
                        m_ptrScanner.chunkBuffer.data(),
                        pLen,
                        ptrSize,
                        m_ptrScanner.sortedTargets,
                        maxOff,
                        4096,
                        m_ptrScanner.passMatches,
                        4);
                    for (const auto& m : m_ptrScanner.passMatches) {
                        onMatch(m);
                    }
                }
            }
        }
    };

    auto getCoordPairGapForTarget = [&](uint64_t addr) -> uint64_t {
        for (const auto& sp : m_ptrScanner.targetSpecs) {
            if (sp.address == addr && (sp.coordPairGap == 4u || sp.coordPairGap == 8u)) {
                return static_cast<uint64_t>(sp.coordPairGap);
            }
        }
        for (const auto& cc : m_coordScan.candidates) {
            if (cc.address == addr && (cc.pairGap == 4u || cc.pairGap == 8u)) {
                return static_cast<uint64_t>(cc.pairGap);
            }
        }
        return 4ULL;
    };

    auto readTargetSnapshot = [&](uint64_t addr, int valEncoding, uint32_t& outU32, float& outF32, uint64_t& outPackedVal, bool& outSane, uint64_t coordGapOverride = 0) -> bool {
        outSane = false;
        outPackedVal = 0;
        if (m_ptrScanner.assignPurpose == 2) {
            const uint64_t gap = (coordGapOverride == 4ULL || coordGapOverride == 8ULL)
                ? coordGapOverride
                : getCoordPairGapForTarget(addr);
            float fx = 0.0f;
            float fy = 0.0f;
            uint32_t rx = 0;
            uint32_t ry = 0;
            if (!memory.ReadMemory<float>(addr, fx) || !memory.ReadMemory<float>(addr + gap, fy)) {
                return false;
            }
            std::memcpy(&rx, &fx, sizeof(rx));
            std::memcpy(&ry, &fy, sizeof(ry));
            outU32 = rx;
            outF32 = fx;
            outPackedVal = (static_cast<uint64_t>(rx) << 32) | static_cast<uint64_t>(ry);
            outSane = M2BotLogic::IsLikelyValidCoordFloatPair(fx, fy, rx, ry);
            return true;
        }
        if (m_ptrScanner.assignPurpose == 0 || m_ptrScanner.assignPurpose == 3) {
            uint8_t hpBuf[16]{};
            size_t hpBytes = 0;
            uint32_t hp = 0;
            if (!ReadHpBytesFromMemory(memory, addr, valEncoding, hpBuf, hpBytes) ||
                !M2BotLogic::DecodeHpFromBytes(hpBuf, hpBytes, valEncoding, hp)) {
                return false;
            }
            outU32 = hp;
            std::memcpy(&outF32, hpBuf, sizeof(float));
            outPackedVal = static_cast<uint64_t>(hp);
            uint32_t maxSaneHp = 200000000U;
            uint32_t minSaneHp = 0U;
            if (m_wizard.autoPipelineActive && m_wizard.autoInitialTargetU32 > 0) {
                maxSaneHp = std::max<uint32_t>(m_wizard.autoInitialTargetU32 * 2u + 1000u, 5000u);
                minSaneHp = (m_ptrScanner.phase == PointerScannerState::Phase::VerifyStability) ? 0U : 1U;
            }
            outSane = (hp >= minSaneHp && hp <= maxSaneHp);
            return true;
        }
        uint32_t v = 0;
        if (!memory.ReadMemory<uint32_t>(addr, v)) {
            return false;
        }
        outU32 = v;
        std::memcpy(&outF32, &v, sizeof(float));
        outPackedVal = static_cast<uint64_t>(v);
        outSane = true;
        return true;
    };

    auto commitOrReportPointerResults = [&]() {
        m_ptrScanner.scanning = false;
        m_ptrScanner.phase = PointerScannerState::Phase::Idle;
        m_ptrScanner.regions.clear();
        m_ptrScanner.passMatches.clear();
        m_ptrScanner.sortedTargets.clear();
        m_ptrScanner.targetToFrontierIdx.clear();
        m_ptrScanner.pass1Clusters.clear();
        m_ptrScanner.frontier1.clear();
        m_ptrScanner.frontier2.clear();
        m_ptrScanner.frontier3.clear();
        m_ptrScanner.frontier4.clear();

        std::sort(
            m_ptrScanner.results.begin(),
            m_ptrScanner.results.end(),
            [](const M2BotLogic::PointerChainCandidate& a, const M2BotLogic::PointerChainCandidate& b) {
                const uint64_t sa = M2BotLogic::ComputePointerChainComplexityScore(a);
                const uint64_t sb = M2BotLogic::ComputePointerChainComplexityScore(b);
                if (sa != sb) return sa < sb;
                if (a.moduleName != b.moduleName) return a.moduleName < b.moduleName;
                if (a.moduleRva != b.moduleRva) return a.moduleRva < b.moduleRva;
                return a.structOffset < b.structOffset;
            });

        if (m_ptrScanner.results.size() > 150) {
            m_ptrScanner.results.resize(150);
        }

        size_t stableCount = 0;
        size_t volatileCount = 0;
        for (const auto& r : m_ptrScanner.results) {
            if (r.verified && r.baseStable && r.valueStable) {
                ++stableCount;
            } else if (r.verified) {
                ++volatileCount;
            }
        }
        m_ptrScanner.lastStableChainsFound = stableCount;

        char diagPtr[256]{};
        std::snprintf(
            diagPtr,
            sizeof(diagPtr),
            "Derinlik: %d | Kök Nesne: %zu (Vtable: %zu) | Zincir: %zu ([SABİT]: %zu, [OYNAK]: %zu)",
            scanMaxDepth,
            m_ptrScanner.pass1UniqueBases,
            m_ptrScanner.pass1VtableBases,
            m_ptrScanner.results.size(),
            stableCount,
            volatileCount);
        m_wizard.diagPointerSummary = diagPtr;

        char msg[224]{};
        if (stableCount == 0 && (m_ptrScanner.assignPurpose == 0 || m_ptrScanner.assignPurpose == 3)) {
            std::snprintf(
                msg,
                sizeof(msg),
                "Derinlik 1..%d tarandı (%zu kök): %zu zincir bulundu fakat [SABİT]: 0 (oynak/şifreli HP olabilir).",
                scanMaxDepth,
                m_ptrScanner.pass1UniqueBases,
                m_ptrScanner.results.size());
        } else {
            std::snprintf(
                msg,
                sizeof(msg),
                "Bulunan zincir: %zu (Kararlı [SABİT]: %zu | Seviye %d%s)",
                m_ptrScanner.results.size(),
                stableCount,
                scanMaxDepth,
                m_ptrScanner.autoExpandedOffset
                    ? ((m_ptrScanner.maxStructOffset >= 0x10000) ? ", 64KB" : ", 32KB")
                    : "");
        }
        m_ptrScanner.statusMessage = msg;
        AddLog("Pointer tarama tamamlandı: " + m_ptrScanner.statusMessage);

        if (m_ptrScanner.assignPurpose == 2) {
            if (m_coordScan.autoWalkActive) {
                return;
            }
            if (TryNextWizardPointerChain(memory, 2, true)) {
                m_coordScan.statusMessage =
                    "CoordBase + OffPosX/Y önizlemeye bağlandı! Canlı X/Y doğruysa onaylayın, yanlışsa sonraki zinciri deneyin.";
                return;
            }
            m_coordScan.statusMessage =
                "Kararlı [SABİT] CoordBase bulunamadı! '3. Sabit Durdum' ile filtreleyip başka X/Y seçin.";
            return;
        }

        if (m_ptrScanner.assignPurpose == 3 && !m_wizard.autoPipelineActive) {
            if (TryNextWizardPointerChain(memory, 3, true)) {
                m_wizard.statusMessage =
                    "SP (OffMP) önizlemeye bağlandı! Canlı SP doğruysa onaylayın, yanlışsa sonraki zinciri deneyin.";
                return;
            }
            m_wizard.statusMessage =
                "SP için kararlı pointer zinciri bulunamadı. Başka bir SP adresi seçip tekrar deneyin.";
            return;
        }

        if (m_ptrScanner.assignPurpose == 0 && !m_wizard.autoPipelineActive) {
            if (TryNextWizardPointerChain(memory, 0, true)) {
                m_wizard.statusMessage =
                    "HP (LocalPlayer + OffHP) önizlemeye bağlandı! Oyunda hasar alıp canlı HP'yi doğrulayın.";
            } else {
                m_wizard.statusMessage =
                    "HP için uygun pointer zinciri bulunamadı. Tarama derinliğini artırın veya başka HP adresi seçin.";
            }
            return;
        }

        if (m_wizard.autoPipelineActive) {
            const bool isSp = (m_wizard.autoDiscoveryKind == 1 || m_ptrScanner.assignPurpose == 3);
            m_wizard.autoMaxRawChainsSeen = std::max(m_wizard.autoMaxRawChainsSeen, m_ptrScanner.results.size());
            auto findSiblingMaxForTarget = [&](uint64_t targetAddr) -> uint64_t {
                for (const auto& sp : m_ptrScanner.targetSpecs) {
                    if (sp.address == targetAddr) {
                        return sp.siblingMaxHpAddr;
                    }
                }
                return m_wizard.autoMaxHpAddress;
            };
            auto commitAutoSelection = [&](const M2BotLogic::PointerChainCandidate& chosenChain) -> bool {
                const uint64_t rootAddr = getCandidateRootAddress(chosenChain);
                if (rootAddr == 0) {
                    return false;
                }
                uint64_t liveBase = 0;
                if (chosenChain.chainOffsets.empty() && chosenChain.structOffset == 0) {
                    liveBase = rootAddr;
                } else if (!memory.ReadPointerChainAddress(rootAddr, chosenChain.chainOffsets, liveBase) || liveBase == 0) {
                    return false;
                }
                if ((liveBase & 0x3ULL) != 0ULL) {
                    return false;
                }
                uint32_t liveU32 = 0;
                float liveF32 = 0.0f;
                uint64_t livePacked = 0;
                bool liveSane = false;
                if (!readTargetSnapshot(liveBase + chosenChain.structOffset, chosenChain.valueType, liveU32, liveF32, livePacked, liveSane) ||
                    !liveSane || (!isSp && liveU32 == 0u)) {
                    return false;
                }

                const uint64_t hpAddr = (chosenChain.targetAddress != 0)
                    ? chosenChain.targetAddress
                    : m_wizard.selectedHpAddress;
                const int hpType = chosenChain.valueType;
                const uint64_t maxHpAddr = findSiblingMaxForTarget(hpAddr);

                if (isSp) {
                    ApplyPointerChainAsManaBase(memory, chosenChain);
                    const uint64_t spBase = (m_manaBaseAddress != 0) ? m_manaBaseAddress : m_playerBaseAddress;
                    bool autoAssignedMaxMp = false;
                    if (maxHpAddr != 0 &&
                        spBase != 0 &&
                        maxHpAddr >= spBase &&
                        (maxHpAddr - spBase) < 0x10000ULL) {
                        m_offsets.offMaxMP = maxHpAddr - spBase;
                        autoAssignedMaxMp = true;
                    }
                    m_observedMaxMp = 0;
                    ResetTelemetryStabilityStats();
                    SyncOffsetBuffersFromConfig();
                    m_wizard.autoPipelineActive = false;
                    m_wizard.autoBatchPtrMode = false;
                    m_wizard.hasFallbackChain = false;
                    m_scanner.statusMessage = autoAssignedMaxMp
                        ? "SP keşfi TAMAM! [SABİT] OffMP + OffMaxMP atandı."
                        : "SP keşfi TAMAM! [SABİT] OffMP atandı (MaxSP otomatik gözlemlenir).";
                    m_ptrScanner.statusMessage = "Otomatik SP atandı [SABİT]: OffMP=" + Metin2::FormatHex(m_offsets.offMP);
                    m_wizard.diagStageSummary = m_scanner.statusMessage;
                    AddLog(m_ptrScanner.statusMessage);
                    return true;
                }

                m_wizard.selectedHpAddress = hpAddr;
                m_offsets.hpValueType = hpType;
                ApplyPointerChainAsLocalPlayer(memory, chosenChain);
                bool autoAssignedMaxHp = false;
                if (maxHpAddr != 0 &&
                    m_playerBaseAddress != 0 &&
                    maxHpAddr >= m_playerBaseAddress &&
                    (maxHpAddr - m_playerBaseAddress) < 0x10000ULL) {
                    const uint64_t candMaxOff = maxHpAddr - m_playerBaseAddress;
                    const size_t valBytes = M2BotLogic::HpEncodingByteSize(hpType);
                    if (candMaxOff + valBytes <= m_offsets.offHP || candMaxOff >= m_offsets.offHP + valBytes) {
                        m_offsets.offMaxHP = candMaxOff;
                        autoAssignedMaxHp = true;
                    } else {
                        m_offsets.offMaxHP = 0;
                    }
                } else {
                    m_offsets.offMaxHP = 0;
                }
                RunImmediateAutoStructAnalysis(memory);
                if (m_offsets.offMaxHP != 0 && m_wizard.userMaxHpHint == 0 && m_wizard.autoInitialTargetU32 > 0) {
                    size_t maxBytes = 0;
                    uint8_t maxBuf[16]{};
                    uint32_t liveMaxVal = 0;
                    if (ReadHpBytesFromMemory(memory, m_playerBaseAddress + m_offsets.offMaxHP, hpType, maxBuf, maxBytes) &&
                        M2BotLogic::DecodeHpFromBytes(maxBuf, maxBytes, hpType, liveMaxVal)) {
                        const uint32_t maxReasonable =
                            m_wizard.autoInitialTargetU32 + std::max<uint32_t>(m_wizard.autoInitialTargetU32 / 2u, 300u);
                        if (liveMaxVal > maxReasonable) {
                            m_offsets.offMaxHP = 0;
                            autoAssignedMaxHp = false;
                        }
                    }
                }
                m_wizard.autoStructProbeActive = true;
                m_wizard.autoStructStartMs = nowMs;
                m_wizard.autoStructLastProbeMs = 0;
                m_wizard.autoEntityQueued = false;

                m_observedMaxHp = 0;
                ResetTelemetryStabilityStats();
                SyncOffsetBuffersFromConfig();
                m_wizard.autoPipelineActive = false;
                m_wizard.autoBatchPtrMode = false;
                m_wizard.hasFallbackChain = false;

                if (m_offsets.HasCoordOffsets()) {
                    m_scanner.statusMessage =
                        "Tek Atış TAMAM! [SABİT] LP + OffHP + MaxHP + X/Y atandı; EntityList taranıyor...";
                } else if (chosenChain.hasCoordPair) {
                    m_scanner.statusMessage = autoAssignedMaxHp
                        ? "Aşama 3/4: [SABİT] LP + OffHP + OffMaxHP atandı! Karakteri 1 adım yürütün -> X/Y + EntityList otomatik kilitlenir."
                        : "Aşama 3/4: [SABİT] LP + OffHP atandı! Karakteri 1 adım yürütün -> X/Y + MaxHP + EntityList otomatik kilitlenir.";
                } else {
                    m_scanner.statusMessage =
                        "Aşama 3/4: [SABİT] LP + OffHP atandı! Harita konumu için 1 adım yürüyün veya 'Yürüyerek X/Y' kullanın.";
                }
                m_wizard.diagStageSummary = m_scanner.statusMessage;
                m_ptrScanner.statusMessage = "Otomatik atandı [SABİT]: LP=" +
                    (chosenChain.moduleName.empty() ? std::string() : (chosenChain.moduleName + "+")) +
                    Metin2::FormatHex(m_offsets.localPlayer) +
                    " | OffHP=" + Metin2::FormatHex(m_offsets.offHP);
                AddLog(m_ptrScanner.statusMessage);
                return true;
            };

            // Once +XY ve [SABIT] olan adaylari, sonra diger [SABIT] adaylari,
            // eger aktif savasta HP hizla degistigi icin hicbiri [SABIT] cikmazsa baseStable + yapi kanitli adaylari dene
            for (int pass = 0; pass < 3; ++pass) {
                for (const auto& r : m_ptrScanner.results) {
                    if (!r.verified || !r.baseStable || r.structOffset == 0) {
                        continue;
                    }
                    if (pass < 2 && !r.valueStable) {
                        continue;
                    }
                    if (!isSp && pass == 0 && !r.hasCoordPair) {
                        continue;
                    }
                    if (pass == 2 && !(r.hasCoordPair || r.hasSiblingMaxHp || r.hasVtable)) {
                        continue;
                    }
                    if (commitAutoSelection(r)) {
                        return;
                    }
                }
                if (isSp && pass >= 1) {
                    break;
                }
            }

            // Eger tekli moddaysak siradaki yedek adaya gec; toplu modda tum adaylar zaten tarandi!
            if (!m_wizard.autoBatchPtrMode &&
                (m_wizard.autoCandidateIdx + 1) < m_wizard.autoBackupCandidates.size()) {
                ++m_wizard.autoCandidateIdx;
                const auto& nextCand = m_wizard.autoBackupCandidates[m_wizard.autoCandidateIdx];
                if (!isSp) {
                    m_wizard.selectedHpAddress = nextCand.track.address;
                    m_offsets.hpValueType = M2BotLogic::ScanValueTypeToHpEncoding(nextCand.track.detectedType);
                    SyncOffsetBuffersFromConfig();
                }
                m_wizard.autoMaxHpAddress = nextCand.siblingMaxHpAddress;
                StartPointerScan(memory, nextCand.track.address, isSp ? 3 : 0);
                return;
            }

            m_wizard.autoPipelineActive = false;
            m_wizard.autoBatchPtrMode = false;
            if (m_wizard.autoMaxRawChainsSeen == 0) {
                m_ptrScanner.statusMessage =
                    "Seviye 1..5 ve 64KB taramada hiçbir HP adayına giden statik pointer bulunamadı (şifreli/görsel HP!). 'Yürüyerek X/Y Otonom Bul' butonunu kullanın.";
            } else {
                char errMsg[256]{};
                std::snprintf(
                    errMsg,
                    sizeof(errMsg),
                    "Tüm adaylarda %zu zincir bulundu ancak hiçbiri [SABİT] çıkmadı (şifreli/oynak HP!). 'Yürüyerek X/Y Otonom Bul' ile kesin çözebilirsiniz.",
                    m_wizard.autoMaxRawChainsSeen);
                m_ptrScanner.statusMessage = errMsg;
            }
            m_wizard.diagStageSummary = m_ptrScanner.statusMessage;
        }
    };

    auto prepareNextPassTargets = [&](const std::vector<M2BotLogic::PointerFrontierNode>& frontier) {
        std::vector<std::pair<uint64_t, size_t>> pairs;
        pairs.reserve(frontier.size());
        for (size_t i = 0; i < frontier.size(); ++i) {
            pairs.emplace_back(frontier[i].ptrAddress, i);
        }
        std::sort(pairs.begin(), pairs.end(), [](const auto& a, const auto& b) {
            return a.first < b.first;
        });

        m_ptrScanner.sortedTargets.clear();
        m_ptrScanner.targetToFrontierIdx.clear();
        m_ptrScanner.sortedTargets.reserve(pairs.size());
        m_ptrScanner.targetToFrontierIdx.reserve(pairs.size());
        for (const auto& p : pairs) {
            if (!m_ptrScanner.sortedTargets.empty() && m_ptrScanner.sortedTargets.back() == p.first) {
                continue;
            }
            m_ptrScanner.sortedTargets.push_back(p.first);
            m_ptrScanner.targetToFrontierIdx.push_back(p.second);
        }
    };

    auto pushFrontierNode = [&](std::vector<M2BotLogic::PointerFrontierNode>& vec,
                                size_t maxCap,
                                const M2BotLogic::PointerFrontierNode& node) {
        if (vec.size() >= maxCap) {
            compactFrontier(vec, (maxCap * 2) / 3);
        }
        if (vec.size() < maxCap) {
            vec.push_back(node);
        }
    };

    auto tryEscalateOrRestart = [&](bool fromZeroResults) -> bool {
        const bool canEscalate = (m_ptrScanner.assignPurpose == 0 || m_ptrScanner.assignPurpose == 2 || m_ptrScanner.assignPurpose == 3);
        if (!canEscalate) {
            return false;
        }
        if (scanMaxDepth < 4 && !m_ptrScanner.frontier2.empty()) {
            m_ptrScanner.autoEscalatedDepth = true;
            m_ptrScanner.activeDepth = 4;
            buildFullMemoryRegions(m_ptrScanner.regions, m_ptrScanner.totalBytes);
            prepareNextPassTargets(m_ptrScanner.frontier2);
            m_ptrScanner.frontier3.clear();
            m_ptrScanner.regionIdx = 0;
            m_ptrScanner.regionOffset = 0;
            m_ptrScanner.bytesScanned = 0;
            m_ptrScanner.phase = PointerScannerState::Phase::Pass3;
            m_ptrScanner.scanning = true;
            m_ptrScanner.statusMessage = fromZeroResults
                ? "Seviye 3 boş döndü - Seviye 4 derin zincirler taranıyor..."
                : "Seviye 3'te [SABİT] yok - Seviye 4 derin zincirler taranıyor...";
            return true;
        }
        if (scanMaxDepth < 5 && !m_ptrScanner.frontier3.empty()) {
            m_ptrScanner.autoEscalatedDepth = true;
            m_ptrScanner.activeDepth = 5;
            buildFullMemoryRegions(m_ptrScanner.regions, m_ptrScanner.totalBytes);
            prepareNextPassTargets(m_ptrScanner.frontier3);
            m_ptrScanner.frontier4.clear();
            m_ptrScanner.regionIdx = 0;
            m_ptrScanner.regionOffset = 0;
            m_ptrScanner.bytesScanned = 0;
            m_ptrScanner.phase = PointerScannerState::Phase::Pass4;
            m_ptrScanner.scanning = true;
            m_ptrScanner.statusMessage = "Seviye 4'te [SABİT] yok - Seviye 5 derin zincirler taranıyor...";
            return true;
        }
        if (m_ptrScanner.maxStructOffset < 0x10000) {
            const int nextMaxStruct = (m_ptrScanner.maxStructOffset < 0x8000) ? 0x8000 : 0x10000;
            m_ptrScanner.autoExpandedOffset = true;
            m_ptrScanner.maxStructOffset = nextMaxStruct;
            m_ptrScanner.maxChainOffset = std::max(m_ptrScanner.maxChainOffset, 0x2000);
            m_ptrScanner.activeDepth = 3;
            m_ptrScanner.frontier1.clear();
            m_ptrScanner.frontier2.clear();
            m_ptrScanner.frontier3.clear();
            m_ptrScanner.frontier4.clear();
            m_ptrScanner.pass1Clusters.clear();
            m_ptrScanner.results.clear();
            buildFullMemoryRegions(m_ptrScanner.regions, m_ptrScanner.totalBytes);
            m_ptrScanner.sortedTargets.clear();
            for (const auto& sp : m_ptrScanner.targetSpecs) {
                m_ptrScanner.sortedTargets.push_back(sp.address);
            }
            m_ptrScanner.regionIdx = 0;
            m_ptrScanner.regionOffset = 0;
            m_ptrScanner.bytesScanned = 0;
            m_ptrScanner.phase = PointerScannerState::Phase::Pass1;
            m_ptrScanner.scanning = true;
            m_ptrScanner.statusMessage = (nextMaxStruct >= 0x10000)
                ? "Genişletilmiş mod (0x10000 / 64KB yapı ofseti) ile yeniden taranıyor..."
                : "Genişletilmiş mod (0x8000 / 32KB yapı ofseti) ile yeniden taranıyor...";
            return true;
        }
        return false;
    };

    auto beginPointerStabilityVerify = [&]() {
        m_ptrScanner.regions.clear();
        m_ptrScanner.passMatches.clear();

        std::vector<uint8_t> structProbeBuf(0x4000, 0);
        for (auto& res : m_ptrScanner.results) {
            const uint64_t rootAddr = getCandidateRootAddress(res);
            if (rootAddr == 0) {
                continue;
            }
            const uint64_t expectedTarget = (res.targetAddress != 0) ? res.targetAddress : m_ptrScanner.targetAddress;
            const uint64_t coordGap = getCoordPairGapForTarget(expectedTarget);
            const int valEnc = res.valueType;
            if (res.chainOffsets.empty() && res.structOffset == 0 && rootAddr == expectedTarget) {
                res.resolvedBase = expectedTarget;
                uint32_t v = 0;
                float fv = 0.0f;
                uint64_t pv = 0;
                bool sane = false;
                if (readTargetSnapshot(res.resolvedBase, valEnc, v, fv, pv, sane, coordGap) && sane) {
                    res.liveUInt32 = v;
                    res.liveFloat = fv;
                    res.verified = true;
                    res.baseStable = true;
                    res.valueStable = true;
                    res.stabilityHits = 1;
                }
                continue;
            }
            uint64_t baseAddr = 0;
            if (memory.ReadPointerChainAddress(rootAddr, res.chainOffsets, baseAddr) && baseAddr != 0) {
                res.resolvedBase = baseAddr;
                uint32_t v = 0;
                float fv = 0.0f;
                uint64_t pv = 0;
                bool sane = false;
                if ((baseAddr + res.structOffset) == expectedTarget &&
                    readTargetSnapshot(baseAddr + res.structOffset, valEnc, v, fv, pv, sane, coordGap) && sane) {
                    res.liveUInt32 = v;
                    res.liveFloat = fv;
                    res.verified = true;
                    res.baseStable = true;
                    res.valueStable = true;
                    res.stabilityHits = 1;

                    uint64_t vptr = 0;
                    if (memory.ReadPointer(baseAddr, vptr) &&
                        memory.IsLikelyVtablePointer(vptr, m_ptrScanner.includeGameDlls)) {
                        res.hasVtable = true;
                    }

                    if (res.structOffset > 0 &&
                        memory.ReadBytes(baseAddr, structProbeBuf.data(), structProbeBuf.size())) {
                        res.hasCoordPair = M2BotLogic::HasValidCoordPairInBuffer(
                            structProbeBuf.data(), structProbeBuf.size());

                        if ((m_ptrScanner.assignPurpose == 0 || m_ptrScanner.assignPurpose == 3) &&
                            v >= 30u && v <= 20000000u &&
                            res.structOffset < structProbeBuf.size()) {
                            const size_t hpOff = static_cast<size_t>(res.structOffset);
                            const size_t valBytes = M2BotLogic::HpEncodingByteSize(valEnc);
                            const size_t stepBytes = (valEnc == 2) ? 2u : 4u;
                            size_t minProbe = (hpOff > 0x80u) ? (hpOff - 0x80u) : 0u;
                            minProbe = (minProbe + stepBytes - 1u) & ~(stepBytes - 1u);
                            const size_t maxProbe = std::min(structProbeBuf.size(), hpOff + 0x80u + valBytes);
                            const uint32_t maxSib = std::min<uint32_t>(v * 4u, 5000000u);
                            for (size_t off = minProbe; off + valBytes <= maxProbe; off += stepBytes) {
                                if (off + valBytes > hpOff && off < hpOff + valBytes) {
                                    continue;
                                }
                                uint32_t sib = 0;
                                if (M2BotLogic::DecodeHpFromBytes(structProbeBuf.data() + off, valBytes, valEnc, sib) &&
                                    sib >= v && sib <= maxSib) {
                                    res.hasSiblingMaxHp = true;
                                    break;
                                }
                            }
                        }
                    }
                }
            }
        }

        std::sort(
            m_ptrScanner.results.begin(),
            m_ptrScanner.results.end(),
            [](const M2BotLogic::PointerChainCandidate& a, const M2BotLogic::PointerChainCandidate& b) {
                const uint64_t sa = M2BotLogic::ComputePointerChainComplexityScore(a);
                const uint64_t sb = M2BotLogic::ComputePointerChainComplexityScore(b);
                if (sa != sb) return sa < sb;
                if (a.moduleName != b.moduleName) return a.moduleName < b.moduleName;
                if (a.moduleRva != b.moduleRva) return a.moduleRva < b.moduleRva;
                return a.structOffset < b.structOffset;
            });

        std::vector<M2BotLogic::PointerChainCandidate> uniqueRes;
        uniqueRes.reserve(std::min<size_t>(m_ptrScanner.results.size(), 600));
        auto isDupInUnique = [&](const M2BotLogic::PointerChainCandidate& r) -> bool {
            for (const auto& u : uniqueRes) {
                if (u.moduleName == r.moduleName &&
                    u.moduleRva == r.moduleRva &&
                    u.structOffset == r.structOffset &&
                    u.chainOffsets == r.chainOffsets) {
                    return true;
                }
            }
            return false;
        };
        const size_t numTargets = m_ptrScanner.targetSpecs.size();
        if (numTargets > 1u) {
            const size_t perTargetMax = std::max<size_t>(24u, 600u / numTargets);
            std::vector<size_t> targetCounts(numTargets, 0);
            std::vector<uint8_t> taken(m_ptrScanner.results.size(), 0);
            for (size_t idxRes = 0; idxRes < m_ptrScanner.results.size() && uniqueRes.size() < 600u; ++idxRes) {
                const auto& r = m_ptrScanner.results[idxRes];
                if (!r.verified) continue;
                size_t tMatch = numTargets;
                for (size_t ti = 0; ti < numTargets; ++ti) {
                    if (m_ptrScanner.targetSpecs[ti].address == r.targetAddress) {
                        tMatch = ti;
                        break;
                    }
                }
                if (tMatch < numTargets && targetCounts[tMatch] < perTargetMax && !isDupInUnique(r)) {
                    ++targetCounts[tMatch];
                    taken[idxRes] = 1;
                    uniqueRes.push_back(r);
                }
            }
            for (size_t idxRes = 0; idxRes < m_ptrScanner.results.size() && uniqueRes.size() < 600u; ++idxRes) {
                if (taken[idxRes]) continue;
                const auto& r = m_ptrScanner.results[idxRes];
                if (!r.verified || isDupInUnique(r)) continue;
                uniqueRes.push_back(r);
            }
        } else {
            for (const auto& r : m_ptrScanner.results) {
                if (!r.verified) {
                    continue;
                }
                if (!isDupInUnique(r)) {
                    uniqueRes.push_back(r);
                    if (uniqueRes.size() >= 600) {
                        break;
                    }
                }
            }
        }
        m_ptrScanner.results = std::move(uniqueRes);
        m_ptrScanner.lastRawChainsFound = m_ptrScanner.results.size();

        if (m_ptrScanner.results.empty()) {
            if (tryEscalateOrRestart(true)) {
                return;
            }
            commitOrReportPointerResults();
            return;
        }

        m_ptrScanner.verifyInitialBases.resize(m_ptrScanner.results.size(), 0);
        m_ptrScanner.verifyLastValues.resize(m_ptrScanner.results.size(), 0);
        m_ptrScanner.verifyPrevDir.assign(m_ptrScanner.results.size(), 0);
        m_ptrScanner.verifyReversals.assign(m_ptrScanner.results.size(), 0);
        m_ptrScanner.verifyWildJumps.assign(m_ptrScanner.results.size(), 0);
        for (size_t i = 0; i < m_ptrScanner.results.size(); ++i) {
            const auto& r = m_ptrScanner.results[i];
            m_ptrScanner.verifyInitialBases[i] = r.resolvedBase;
            uint32_t v = 0;
            float fv = 0.0f;
            uint64_t pv = 0;
            bool sane = false;
            const uint64_t gap = getCoordPairGapForTarget(r.targetAddress != 0 ? r.targetAddress : (r.resolvedBase + r.structOffset));
            if (r.resolvedBase != 0 &&
                readTargetSnapshot(r.resolvedBase + r.structOffset, r.valueType, v, fv, pv, sane, gap)) {
                m_ptrScanner.verifyLastValues[i] = pv;
            }
        }

        m_ptrScanner.verifySampleCount = 1;
        m_ptrScanner.verifyTimer.Reset();
        m_ptrScanner.verifyTimer.TryConsume(nowMs, 220);
        m_ptrScanner.phase = PointerScannerState::Phase::VerifyStability;
        m_ptrScanner.scanning = true;
        m_ptrScanner.statusMessage = "Pointer kararlılığı doğrulanıyor (1/5)...";
    };

    if (m_ptrScanner.phase == PointerScannerState::Phase::VerifyStability) {
        if (!m_ptrScanner.verifyTimer.TryConsume(nowMs, 220)) {
            return;
        }
        ++m_ptrScanner.verifySampleCount;
        for (size_t i = 0; i < m_ptrScanner.results.size(); ++i) {
            auto& r = m_ptrScanner.results[i];
            if (!r.verified) {
                continue;
            }
            const uint64_t rootAddr = getCandidateRootAddress(r);
            uint64_t baseAddr = 0;
            if (rootAddr != 0) {
                if (r.chainOffsets.empty() && r.structOffset == 0) {
                    baseAddr = rootAddr;
                } else if (!memory.ReadPointerChainAddress(rootAddr, r.chainOffsets, baseAddr)) {
                    baseAddr = 0;
                }
            }
            if (baseAddr == 0 ||
                (m_ptrScanner.verifyInitialBases[i] != 0 && baseAddr != m_ptrScanner.verifyInitialBases[i])) {
                r.baseStable = false;
                r.verified = false;
                continue;
            }
            ++r.stabilityHits;

            uint32_t v = 0;
            float fv = 0.0f;
            uint64_t pv = 0;
            bool sane = false;
            const uint64_t gap = getCoordPairGapForTarget(r.targetAddress != 0 ? r.targetAddress : (baseAddr + r.structOffset));
            if (!readTargetSnapshot(baseAddr + r.structOffset, r.valueType, v, fv, pv, sane, gap) || !sane) {
                r.valueStable = false;
                continue;
            }
            if (pv != m_ptrScanner.verifyLastValues[i]) {
                if (m_ptrScanner.assignPurpose == 2) {
                    float prevX = 0.0f;
                    float prevY = 0.0f;
                    const uint32_t prevRx = static_cast<uint32_t>(m_ptrScanner.verifyLastValues[i] >> 32);
                    const uint32_t prevRy = static_cast<uint32_t>(m_ptrScanner.verifyLastValues[i] & 0xFFFFFFFFULL);
                    std::memcpy(&prevX, &prevRx, sizeof(prevX));
                    std::memcpy(&prevY, &prevRy, sizeof(prevY));
                    float currY = 0.0f;
                    const uint32_t currRy = static_cast<uint32_t>(pv & 0xFFFFFFFFULL);
                    std::memcpy(&currY, &currRy, sizeof(currY));
                    if (std::abs(fv - prevX) > 2000.0f || std::abs(currY - prevY) > 2000.0f) {
                        r.valueStable = false;
                    }
                } else if (m_ptrScanner.assignPurpose == 0 || m_ptrScanner.assignPurpose == 3) {
                    if (M2BotLogic::IsWildHpStepJump(m_ptrScanner.verifyLastValues[i], pv) &&
                        i < m_ptrScanner.verifyWildJumps.size()) {
                        m_ptrScanner.verifyWildJumps[i] = 1;
                    }
                    const int8_t dir = (pv > m_ptrScanner.verifyLastValues[i]) ? 1 : -1;
                    if (m_ptrScanner.verifyPrevDir[i] != 0 && m_ptrScanner.verifyPrevDir[i] != dir) {
                        ++m_ptrScanner.verifyReversals[i];
                    }
                    m_ptrScanner.verifyPrevDir[i] = dir;
                }
                ++r.valueChanges;
                m_ptrScanner.verifyLastValues[i] = pv;
            }
            r.liveUInt32 = v;
            r.liveFloat = fv;
        }

        if (m_ptrScanner.verifySampleCount < 5) {
            char vMsg[96]{};
            std::snprintf(vMsg, sizeof(vMsg), "Pointer kararlılığı doğrulanıyor (%d/5)...", m_ptrScanner.verifySampleCount);
            m_ptrScanner.statusMessage = vMsg;
            return;
        }

        size_t stableCount = 0;
        for (size_t i = 0; i < m_ptrScanner.results.size(); ++i) {
            auto& r = m_ptrScanner.results[i];
            if (m_ptrScanner.assignPurpose == 0 || m_ptrScanner.assignPurpose == 3) {
                const uint16_t rev = (i < m_ptrScanner.verifyReversals.size()) ? m_ptrScanner.verifyReversals[i] : 0;
                const bool wild = (i < m_ptrScanner.verifyWildJumps.size()) && (m_ptrScanner.verifyWildJumps[i] != 0);
                const bool hasEvidence = (r.hasCoordPair || r.hasSiblingMaxHp);
                if (M2BotLogic::ShouldMarkVerifyValueVolatile(rev, r.valueChanges, wild, true, false, hasEvidence)) {
                    r.valueStable = false;
                }
            } else if (m_ptrScanner.assignPurpose != 2 &&
                       M2BotLogic::ShouldMarkVerifyValueVolatile(0, r.valueChanges, false, false, false)) {
                r.valueStable = false;
            }
            if (r.verified && r.baseStable && r.valueStable &&
                (m_ptrScanner.assignPurpose == 1 || r.structOffset > 0)) {
                ++stableCount;
            }
        }

        if (stableCount == 0 && tryEscalateOrRestart(false)) {
            return;
        }

        commitOrReportPointerResults();
        return;
    }

    if (m_ptrScanner.phase == PointerScannerState::Phase::Pass1) {
        while (m_ptrScanner.regionIdx < m_ptrScanner.regions.size()) {
            const auto& reg = m_ptrScanner.regions[m_ptrScanner.regionIdx];
            if (m_ptrScanner.regionOffset >= reg.size) {
                ++m_ptrScanner.regionIdx;
                m_ptrScanner.regionOffset = 0;
                continue;
            }

            const size_t remaining = reg.size - m_ptrScanner.regionOffset;
            const size_t chunkLen = std::min(remaining, ScannerState::kChunkSize);
            scanChunkOrPagesForMatches(
                reg.baseAddress + m_ptrScanner.regionOffset,
                chunkLen,
                maxStructOff,
                [&](const M2BotLogic::PointerMatch& m) {
                    ++m_ptrScanner.pass1RawMatches;
                    const auto spec = getTargetSpecForIdx(static_cast<int32_t>(m.targetIndex));
                    const uint64_t offAlignMask = (spec.valueType == 4) ? 0ULL : ((spec.valueType == 2) ? 1ULL : 3ULL);
                    if ((m.offset & offAlignMask) != 0ULL) {
                        return;
                    }
                    uint64_t rva = 0;
                    std::string modName;
                    if (resolveStaticModulePtr(m.pointerAddress, rva, modName)) {
                        if (m_ptrScanner.results.size() < PointerScannerState::kMaxChainResults) {
                            M2BotLogic::PointerChainCandidate cand{};
                            cand.moduleRva = rva;
                            cand.moduleName = std::move(modName);
                            cand.structOffset = m.offset;
                            cand.targetAddress = spec.address;
                            cand.valueType = spec.valueType;
                            m_ptrScanner.results.push_back(std::move(cand));
                        }
                    } else {
                        M2BotLogic::PointerFrontierNode node{};
                        node.ptrAddress = m.pointerAddress;
                        node.pointedBase = m.pointedBase;
                        node.offsetToChild = m.offset;
                        node.childIndex = -1;
                        node.rootTargetIdx = static_cast<int32_t>(m.targetIndex);
                        node.objectScore = static_cast<uint16_t>(
                            (m.offset <= 0x1000ULL ? 300u : 80u) +
                            (((m.pointedBase & ((ptrSize == 8) ? 7ULL : 3ULL)) == 0ULL) ? 120u : 0u));
                        pushFrontierNode(m_ptrScanner.frontier1, PointerScannerState::kMaxFrontier1, node);
                    }
                });

            const size_t overlapBytes =
                (ptrSize == 8u && m_ptrScanner.regionOffset + chunkLen < reg.size && chunkLen > 4u) ? 4u : 0u;
            const size_t stepAdvance = chunkLen - overlapBytes;
            m_ptrScanner.regionOffset += stepAdvance;
            m_ptrScanner.bytesScanned += stepAdvance;
            if ((GetTickCount64() - startTick) >= kFrameBudgetMs) {
                return;
            }
        }

        if (scanMaxDepth >= 2 && !m_ptrScanner.frontier1.empty()) {
            // Pass1 dugumlerini benzersiz (pointedBase, rootTargetIdx) nesne kumelerine ayir
            std::sort(m_ptrScanner.frontier1.begin(), m_ptrScanner.frontier1.end(),
                      [](const M2BotLogic::PointerFrontierNode& a, const M2BotLogic::PointerFrontierNode& b) {
                          if (a.pointedBase != b.pointedBase) return a.pointedBase < b.pointedBase;
                          if (a.rootTargetIdx != b.rootTargetIdx) return a.rootTargetIdx < b.rootTargetIdx;
                          return a.ptrAddress < b.ptrAddress;
                      });

            m_ptrScanner.pass1Clusters.clear();
            std::vector<M2BotLogic::PointerFrontierNode> dedupedSlots;
            dedupedSlots.reserve(std::min<size_t>(m_ptrScanner.frontier1.size(), 16384));

            size_t idx = 0;
            while (idx < m_ptrScanner.frontier1.size()) {
                const uint64_t base = m_ptrScanner.frontier1[idx].pointedBase;
                const int32_t rIdx = m_ptrScanner.frontier1[idx].rootTargetIdx;
                size_t end = idx + 1;
                while (end < m_ptrScanner.frontier1.size() &&
                       m_ptrScanner.frontier1[end].pointedBase == base &&
                       m_ptrScanner.frontier1[end].rootTargetIdx == rIdx) {
                    ++end;
                }
                const uint16_t refCnt = static_cast<uint16_t>(std::min<size_t>(end - idx, 0xFFFFu));
                Pass1Cluster cl{};
                cl.pointedBase = base;
                cl.ptrAddress = m_ptrScanner.frontier1[idx].ptrAddress;
                cl.structOffset = m_ptrScanner.frontier1[idx].offsetToChild;
                cl.rootTargetIdx = rIdx;
                cl.refCount = refCnt;
                m_ptrScanner.pass1Clusters.push_back(cl);

                const size_t keepPerBase = std::min<size_t>(end - idx, 6u);
                for (size_t k = 0; k < keepPerBase; ++k) {
                    auto slot = m_ptrScanner.frontier1[idx + k];
                    slot.refCount = refCnt;
                    dedupedSlots.push_back(slot);
                }
                idx = end;
            }
            m_ptrScanner.frontier1 = std::move(dedupedSlots);
            m_ptrScanner.pass1UniqueBases = m_ptrScanner.pass1Clusters.size();
            m_ptrScanner.pass1VtableBases = 0;
            if (m_ptrScanner.pass1Clusters.size() > 16384u) {
                std::sort(m_ptrScanner.pass1Clusters.begin(), m_ptrScanner.pass1Clusters.end(),
                          [](const Pass1Cluster& a, const Pass1Cluster& b) {
                              if (a.refCount != b.refCount) return a.refCount > b.refCount;
                              return a.structOffset < b.structOffset;
                          });
                m_ptrScanner.pass1Clusters.resize(16384u);
            }
            m_ptrScanner.analyzePass1Cursor = 0;
            m_ptrScanner.phase = PointerScannerState::Phase::AnalyzePass1;
            m_ptrScanner.statusMessage = "Seviye 1 nesne tabanları (Vtable / X-Y / Ref) analiz ediliyor...";
            return;
        }
        beginPointerStabilityVerify();
        return;
    }

    if (m_ptrScanner.phase == PointerScannerState::Phase::AnalyzePass1) {
        std::vector<uint8_t> objProbe(0x4000, 0);
        while (m_ptrScanner.analyzePass1Cursor < m_ptrScanner.pass1Clusters.size()) {
            auto& cl = m_ptrScanner.pass1Clusters[m_ptrScanner.analyzePass1Cursor];
            uint64_t vptr = 0;
            if (memory.ReadPointer(cl.pointedBase, vptr) &&
                memory.IsLikelyVtablePointer(vptr, m_ptrScanner.includeGameDlls)) {
                cl.hasVtable = true;
                ++m_ptrScanner.pass1VtableBases;
            }
            const size_t readSpan = std::min<size_t>(objProbe.size(), static_cast<size_t>(cl.structOffset) + 0x100u);
            if (readSpan >= 16 && memory.ReadBytes(cl.pointedBase, objProbe.data(), readSpan)) {
                cl.hasCoordPair = M2BotLogic::HasValidCoordPairInBuffer(objProbe.data(), readSpan);
                const auto spec = getTargetSpecForIdx(cl.rootTargetIdx);
                const size_t hpOff = static_cast<size_t>(cl.structOffset);
                if (hpOff + 4 <= readSpan) {
                    const size_t valBytes = M2BotLogic::HpEncodingByteSize(spec.valueType);
                    const size_t stepBytes = (spec.valueType == 4) ? 1u : ((spec.valueType == 2) ? 2u : 4u);
                    uint32_t v = 0;
                    if (hpOff + valBytes <= readSpan &&
                        M2BotLogic::DecodeHpFromBytes(objProbe.data() + hpOff, valBytes, spec.valueType, v) &&
                        v >= 30u && v <= 20000000u) {
                        size_t minP = (hpOff > 0x80u) ? (hpOff - 0x80u) : 0u;
                        minP = (minP + stepBytes - 1u) & ~(stepBytes - 1u);
                        const size_t maxP = std::min(readSpan, hpOff + 0x80u + valBytes);
                        const uint32_t maxSib = std::min<uint32_t>(v * 4u, 5000000u);
                        for (size_t off = minP; off + valBytes <= maxP; off += stepBytes) {
                            if (off + valBytes > hpOff && off < hpOff + valBytes) continue;
                            uint32_t sib = 0;
                            if (M2BotLogic::DecodeHpFromBytes(objProbe.data() + off, valBytes, spec.valueType, sib) &&
                                sib >= v && sib <= maxSib) {
                                cl.hasSiblingMaxHp = true;
                                break;
                            }
                        }
                    }
                }
            }
            cl.objectScore = M2BotLogic::ScorePass1ObjectBase(
                cl.pointedBase,
                cl.structOffset,
                ptrSize,
                cl.refCount,
                cl.hasVtable,
                cl.hasCoordPair,
                cl.hasSiblingMaxHp);

            ++m_ptrScanner.analyzePass1Cursor;
            if ((m_ptrScanner.analyzePass1Cursor & 63u) == 0 && (GetTickCount64() - startTick) >= kFrameBudgetMs) {
                return;
            }
        }

        // Kumelerin puanlarini frontier1 dugumlerine isle ve en guclu nesneleri sec
        std::sort(m_ptrScanner.pass1Clusters.begin(), m_ptrScanner.pass1Clusters.end(),
                  [](const Pass1Cluster& a, const Pass1Cluster& b) {
                      if (a.pointedBase != b.pointedBase) return a.pointedBase < b.pointedBase;
                      return a.rootTargetIdx < b.rootTargetIdx;
                  });
        for (auto& node : m_ptrScanner.frontier1) {
            auto it = std::lower_bound(
                m_ptrScanner.pass1Clusters.begin(),
                m_ptrScanner.pass1Clusters.end(),
                node.pointedBase,
                [](const Pass1Cluster& cl, uint64_t base) { return cl.pointedBase < base; });
            for (; it != m_ptrScanner.pass1Clusters.end() && it->pointedBase == node.pointedBase; ++it) {
                if (it->rootTargetIdx == node.rootTargetIdx) {
                    node.hasVtable = it->hasVtable;
                    node.objectScore = it->objectScore;
                    node.refCount = it->refCount;
                    break;
                }
            }
        }
        compactFrontier(m_ptrScanner.frontier1, PointerScannerState::kMaxPass2Targets);
        m_ptrScanner.pass1FilteredTargets = m_ptrScanner.frontier1.size();

        prepareNextPassTargets(m_ptrScanner.frontier1);
        buildFullMemoryRegions(m_ptrScanner.regions, m_ptrScanner.totalBytes);
        m_ptrScanner.regionIdx = 0;
        m_ptrScanner.regionOffset = 0;
        m_ptrScanner.bytesScanned = 0;
        m_ptrScanner.phase = PointerScannerState::Phase::Pass2;
        char p2Msg[160]{};
        std::snprintf(
            p2Msg,
            sizeof(p2Msg),
            "Seviye 2 taranıyor (%zu temiz nesne / %zu Vtable)...",
            m_ptrScanner.pass1FilteredTargets,
            m_ptrScanner.pass1VtableBases);
        m_ptrScanner.statusMessage = p2Msg;
        return;
    }

    if (m_ptrScanner.phase == PointerScannerState::Phase::Pass2) {
        while (m_ptrScanner.regionIdx < m_ptrScanner.regions.size()) {
            const auto& reg = m_ptrScanner.regions[m_ptrScanner.regionIdx];
            if (m_ptrScanner.regionOffset >= reg.size) {
                ++m_ptrScanner.regionIdx;
                m_ptrScanner.regionOffset = 0;
                continue;
            }

            const size_t remaining = reg.size - m_ptrScanner.regionOffset;
            const size_t chunkLen = std::min(remaining, ScannerState::kChunkSize);
            scanChunkOrPagesForMatches(
                reg.baseAddress + m_ptrScanner.regionOffset,
                chunkLen,
                maxChainOff,
                [&](const M2BotLogic::PointerMatch& m) {
                    if ((m.offset & 3ULL) != 0ULL) {
                        return;
                    }
                    const size_t f1Idx = m_ptrScanner.targetToFrontierIdx[m.targetIndex];
                    const auto& f1 = m_ptrScanner.frontier1[f1Idx];
                    const auto spec = getTargetSpecForIdx(f1.rootTargetIdx);
                    uint64_t rva = 0;
                    std::string modName;
                    if (resolveStaticModulePtr(m.pointerAddress, rva, modName)) {
                        if (m_ptrScanner.results.size() < PointerScannerState::kMaxChainResults) {
                            M2BotLogic::PointerChainCandidate cand{};
                            cand.moduleRva = rva;
                            cand.moduleName = std::move(modName);
                            cand.chainOffsets.push_back(m.offset);
                            cand.structOffset = f1.offsetToChild;
                            cand.targetAddress = spec.address;
                            cand.valueType = spec.valueType;
                            cand.hasVtable = f1.hasVtable;
                            cand.refCount = f1.refCount;
                            m_ptrScanner.results.push_back(std::move(cand));
                        }
                    } else {
                        M2BotLogic::PointerFrontierNode node{};
                        node.ptrAddress = m.pointerAddress;
                        node.pointedBase = m.pointedBase;
                        node.offsetToChild = m.offset;
                        node.childIndex = static_cast<int32_t>(f1Idx);
                        node.rootTargetIdx = f1.rootTargetIdx;
                        node.objectScore = f1.objectScore;
                        node.hasVtable = f1.hasVtable;
                        node.refCount = f1.refCount;
                        pushFrontierNode(m_ptrScanner.frontier2, PointerScannerState::kMaxFrontier2, node);
                    }
                });

            const size_t overlapBytes =
                (ptrSize == 8u && m_ptrScanner.regionOffset + chunkLen < reg.size && chunkLen > 4u) ? 4u : 0u;
            const size_t stepAdvance = chunkLen - overlapBytes;
            m_ptrScanner.regionOffset += stepAdvance;
            m_ptrScanner.bytesScanned += stepAdvance;
            if ((GetTickCount64() - startTick) >= kFrameBudgetMs) {
                return;
            }
        }

        if (scanMaxDepth >= 3 && !m_ptrScanner.frontier2.empty() && modBase != 0 && modSize > 0) {
            compactFrontier(m_ptrScanner.frontier2, 16384u);
            prepareNextPassTargets(m_ptrScanner.frontier2);
            if (scanMaxDepth >= 4) {
                buildFullMemoryRegions(m_ptrScanner.regions, m_ptrScanner.totalBytes);
                m_ptrScanner.frontier3.clear();
                m_ptrScanner.regionIdx = 0;
                m_ptrScanner.regionOffset = 0;
                m_ptrScanner.bytesScanned = 0;
                m_ptrScanner.phase = PointerScannerState::Phase::Pass3;
                m_ptrScanner.statusMessage = "Seviye 3 ara pointer zincirleri taranıyor...";
                return;
            }
            buildStaticModuleRegions(m_ptrScanner.regions, m_ptrScanner.totalBytes);
            m_ptrScanner.regionIdx = 0;
            m_ptrScanner.regionOffset = 0;
            m_ptrScanner.bytesScanned = 0;
            m_ptrScanner.phase = PointerScannerState::Phase::Pass3;
            m_ptrScanner.statusMessage = "Seviye 3 statik kökler (EXE/DLL) taranıyor...";
            return;
        }
        beginPointerStabilityVerify();
        return;
    }

    if (m_ptrScanner.phase == PointerScannerState::Phase::Pass3) {
        const bool expandToPass4 = (scanMaxDepth >= 4);
        while (m_ptrScanner.regionIdx < m_ptrScanner.regions.size()) {
            const auto& reg = m_ptrScanner.regions[m_ptrScanner.regionIdx];
            if (m_ptrScanner.regionOffset >= reg.size) {
                ++m_ptrScanner.regionIdx;
                m_ptrScanner.regionOffset = 0;
                continue;
            }

            const size_t remaining = reg.size - m_ptrScanner.regionOffset;
            const size_t chunkLen = std::min(remaining, ScannerState::kChunkSize);
            scanChunkOrPagesForMatches(
                reg.baseAddress + m_ptrScanner.regionOffset,
                chunkLen,
                maxChainOff,
                [&](const M2BotLogic::PointerMatch& m) {
                    if ((m.offset & 3ULL) != 0ULL) {
                        return;
                    }
                    const size_t f2Idx = m_ptrScanner.targetToFrontierIdx[m.targetIndex];
                    const auto& f2 = m_ptrScanner.frontier2[f2Idx];
                    if (f2.childIndex < 0 || static_cast<size_t>(f2.childIndex) >= m_ptrScanner.frontier1.size()) {
                        return;
                    }
                    const auto& f1 = m_ptrScanner.frontier1[static_cast<size_t>(f2.childIndex)];
                    const auto spec = getTargetSpecForIdx(f1.rootTargetIdx);
                    uint64_t rva = 0;
                    std::string modName;
                    if (resolveStaticModulePtr(m.pointerAddress, rva, modName)) {
                        if (m_ptrScanner.results.size() < PointerScannerState::kMaxChainResults) {
                            M2BotLogic::PointerChainCandidate cand{};
                            cand.moduleRva = rva;
                            cand.moduleName = std::move(modName);
                            cand.chainOffsets = { m.offset, f2.offsetToChild };
                            cand.structOffset = f1.offsetToChild;
                            cand.targetAddress = spec.address;
                            cand.valueType = spec.valueType;
                            cand.hasVtable = f1.hasVtable;
                            cand.refCount = f1.refCount;
                            m_ptrScanner.results.push_back(std::move(cand));
                        }
                    } else if (expandToPass4) {
                        M2BotLogic::PointerFrontierNode node{};
                        node.ptrAddress = m.pointerAddress;
                        node.pointedBase = m.pointedBase;
                        node.offsetToChild = m.offset;
                        node.childIndex = static_cast<int32_t>(f2Idx);
                        node.rootTargetIdx = f1.rootTargetIdx;
                        node.objectScore = f1.objectScore;
                        node.hasVtable = f1.hasVtable;
                        node.refCount = f1.refCount;
                        pushFrontierNode(m_ptrScanner.frontier3, PointerScannerState::kMaxFrontier3, node);
                    }
                });

            const size_t overlapBytes =
                (ptrSize == 8u && m_ptrScanner.regionOffset + chunkLen < reg.size && chunkLen > 4u) ? 4u : 0u;
            const size_t stepAdvance = chunkLen - overlapBytes;
            m_ptrScanner.regionOffset += stepAdvance;
            m_ptrScanner.bytesScanned += stepAdvance;
            if ((GetTickCount64() - startTick) >= kFrameBudgetMs) {
                return;
            }
        }

        if (expandToPass4 && !m_ptrScanner.frontier3.empty()) {
            compactFrontier(m_ptrScanner.frontier3, 16384u);
            prepareNextPassTargets(m_ptrScanner.frontier3);
            if (scanMaxDepth >= 5) {
                buildFullMemoryRegions(m_ptrScanner.regions, m_ptrScanner.totalBytes);
                m_ptrScanner.frontier4.clear();
                m_ptrScanner.regionIdx = 0;
                m_ptrScanner.regionOffset = 0;
                m_ptrScanner.bytesScanned = 0;
                m_ptrScanner.phase = PointerScannerState::Phase::Pass4;
                m_ptrScanner.statusMessage = "Seviye 4 ara pointer zincirleri taranıyor...";
                return;
            }
            buildStaticModuleRegions(m_ptrScanner.regions, m_ptrScanner.totalBytes);
            m_ptrScanner.regionIdx = 0;
            m_ptrScanner.regionOffset = 0;
            m_ptrScanner.bytesScanned = 0;
            m_ptrScanner.phase = PointerScannerState::Phase::Pass4;
            m_ptrScanner.statusMessage = "Seviye 4 statik kökler (EXE/DLL) taranıyor...";
            return;
        }

        beginPointerStabilityVerify();
        return;
    }

    if (m_ptrScanner.phase == PointerScannerState::Phase::Pass4) {
        const bool expandToPass5 = (scanMaxDepth >= 5);
        while (m_ptrScanner.regionIdx < m_ptrScanner.regions.size()) {
            const auto& reg = m_ptrScanner.regions[m_ptrScanner.regionIdx];
            if (m_ptrScanner.regionOffset >= reg.size) {
                ++m_ptrScanner.regionIdx;
                m_ptrScanner.regionOffset = 0;
                continue;
            }

            const size_t remaining = reg.size - m_ptrScanner.regionOffset;
            const size_t chunkLen = std::min(remaining, ScannerState::kChunkSize);
            scanChunkOrPagesForMatches(
                reg.baseAddress + m_ptrScanner.regionOffset,
                chunkLen,
                maxChainOff,
                [&](const M2BotLogic::PointerMatch& m) {
                    if ((m.offset & 3ULL) != 0ULL) {
                        return;
                    }
                    const size_t f3Idx = m_ptrScanner.targetToFrontierIdx[m.targetIndex];
                    const auto& f3 = m_ptrScanner.frontier3[f3Idx];
                    if (f3.childIndex < 0 || static_cast<size_t>(f3.childIndex) >= m_ptrScanner.frontier2.size()) {
                        return;
                    }
                    const auto& f2 = m_ptrScanner.frontier2[static_cast<size_t>(f3.childIndex)];
                    if (f2.childIndex < 0 || static_cast<size_t>(f2.childIndex) >= m_ptrScanner.frontier1.size()) {
                        return;
                    }
                    const auto& f1 = m_ptrScanner.frontier1[static_cast<size_t>(f2.childIndex)];
                    const auto spec = getTargetSpecForIdx(f1.rootTargetIdx);
                    uint64_t rva = 0;
                    std::string modName;
                    if (resolveStaticModulePtr(m.pointerAddress, rva, modName)) {
                        if (m_ptrScanner.results.size() < PointerScannerState::kMaxChainResults) {
                            M2BotLogic::PointerChainCandidate cand{};
                            cand.moduleRva = rva;
                            cand.moduleName = std::move(modName);
                            cand.chainOffsets = { m.offset, f3.offsetToChild, f2.offsetToChild };
                            cand.structOffset = f1.offsetToChild;
                            cand.targetAddress = spec.address;
                            cand.valueType = spec.valueType;
                            cand.hasVtable = f1.hasVtable;
                            cand.refCount = f1.refCount;
                            m_ptrScanner.results.push_back(std::move(cand));
                        }
                    } else if (expandToPass5) {
                        M2BotLogic::PointerFrontierNode node{};
                        node.ptrAddress = m.pointerAddress;
                        node.pointedBase = m.pointedBase;
                        node.offsetToChild = m.offset;
                        node.childIndex = static_cast<int32_t>(f3Idx);
                        node.rootTargetIdx = f1.rootTargetIdx;
                        node.objectScore = f1.objectScore;
                        node.hasVtable = f1.hasVtable;
                        node.refCount = f1.refCount;
                        pushFrontierNode(m_ptrScanner.frontier4, PointerScannerState::kMaxFrontier4, node);
                    }
                });

            const size_t overlapBytes =
                (ptrSize == 8u && m_ptrScanner.regionOffset + chunkLen < reg.size && chunkLen > 4u) ? 4u : 0u;
            const size_t stepAdvance = chunkLen - overlapBytes;
            m_ptrScanner.regionOffset += stepAdvance;
            m_ptrScanner.bytesScanned += stepAdvance;
            if ((GetTickCount64() - startTick) >= kFrameBudgetMs) {
                return;
            }
        }

        if (expandToPass5 && !m_ptrScanner.frontier4.empty()) {
            compactFrontier(m_ptrScanner.frontier4, 16384u);
            prepareNextPassTargets(m_ptrScanner.frontier4);
            buildStaticModuleRegions(m_ptrScanner.regions, m_ptrScanner.totalBytes);
            m_ptrScanner.regionIdx = 0;
            m_ptrScanner.regionOffset = 0;
            m_ptrScanner.bytesScanned = 0;
            m_ptrScanner.phase = PointerScannerState::Phase::Pass5;
            m_ptrScanner.statusMessage = "Seviye 5 statik kökler (EXE/DLL) taranıyor...";
            return;
        }

        beginPointerStabilityVerify();
        return;
    }

    // Pass 5: Yalnizca ana modul ve oyun DLL statik bolumlerini tara (5 seviyeli zincir)
    while (m_ptrScanner.regionIdx < m_ptrScanner.regions.size()) {
        const auto& reg = m_ptrScanner.regions[m_ptrScanner.regionIdx];
        if (m_ptrScanner.regionOffset >= reg.size) {
            ++m_ptrScanner.regionIdx;
            m_ptrScanner.regionOffset = 0;
            continue;
        }

        const size_t remaining = reg.size - m_ptrScanner.regionOffset;
        const size_t chunkLen = std::min(remaining, ScannerState::kChunkSize);
        scanChunkOrPagesForMatches(
            reg.baseAddress + m_ptrScanner.regionOffset,
            chunkLen,
            maxChainOff,
            [&](const M2BotLogic::PointerMatch& m) {
                if ((m.offset & 3ULL) != 0ULL) {
                    return;
                }
                uint64_t rva = 0;
                std::string modName;
                if (!resolveStaticModulePtr(m.pointerAddress, rva, modName)) {
                    return;
                }
                if (m_ptrScanner.results.size() >= PointerScannerState::kMaxChainResults) {
                    return;
                }
                const size_t f4Idx = m_ptrScanner.targetToFrontierIdx[m.targetIndex];
                const auto& f4 = m_ptrScanner.frontier4[f4Idx];
                if (f4.childIndex < 0 || static_cast<size_t>(f4.childIndex) >= m_ptrScanner.frontier3.size()) {
                    return;
                }
                const auto& f3 = m_ptrScanner.frontier3[static_cast<size_t>(f4.childIndex)];
                if (f3.childIndex < 0 || static_cast<size_t>(f3.childIndex) >= m_ptrScanner.frontier2.size()) {
                    return;
                }
                const auto& f2 = m_ptrScanner.frontier2[static_cast<size_t>(f3.childIndex)];
                if (f2.childIndex < 0 || static_cast<size_t>(f2.childIndex) >= m_ptrScanner.frontier1.size()) {
                    return;
                }
                const auto& f1 = m_ptrScanner.frontier1[static_cast<size_t>(f2.childIndex)];
                const auto spec = getTargetSpecForIdx(f1.rootTargetIdx);

                M2BotLogic::PointerChainCandidate cand{};
                cand.moduleRva = rva;
                cand.moduleName = std::move(modName);
                cand.chainOffsets = { m.offset, f4.offsetToChild, f3.offsetToChild, f2.offsetToChild };
                cand.structOffset = f1.offsetToChild;
                cand.targetAddress = spec.address;
                cand.valueType = spec.valueType;
                cand.hasVtable = f1.hasVtable;
                cand.refCount = f1.refCount;
                m_ptrScanner.results.push_back(std::move(cand));
            });

        const size_t overlapBytes =
            (ptrSize == 8u && m_ptrScanner.regionOffset + chunkLen < reg.size && chunkLen > 4u) ? 4u : 0u;
        const size_t stepAdvance = chunkLen - overlapBytes;
        m_ptrScanner.regionOffset += stepAdvance;
        m_ptrScanner.bytesScanned += stepAdvance;
        if ((GetTickCount64() - startTick) >= kFrameBudgetMs) {
            return;
        }
    }

    beginPointerStabilityVerify();
    } catch (const std::bad_alloc&) {
        m_ptrScanner.frontier1.clear();
        m_ptrScanner.frontier1.shrink_to_fit();
        m_ptrScanner.frontier2.clear();
        m_ptrScanner.frontier2.shrink_to_fit();
        m_ptrScanner.frontier3.clear();
        m_ptrScanner.frontier3.shrink_to_fit();
        m_ptrScanner.frontier4.clear();
        m_ptrScanner.frontier4.shrink_to_fit();
        m_ptrScanner.passMatches.clear();
        m_ptrScanner.passMatches.shrink_to_fit();
        m_ptrScanner.scanning = false;
        m_ptrScanner.phase = PointerScannerState::Phase::Idle;
        m_ptrScanner.statusMessage = "Yetersiz RAM (bad_alloc): Pointer tarama durduruldu.";
        AddLog("[BELLEK] StepPointerScan bad_alloc - ara tamponlar temizlendi.");
    }
}

void GameAutomationEngine::ResetTelemetryStabilityStats() noexcept {
    m_stabilityWindowStartMs = 0;
    m_prevPlayerBaseObserved = 0;
    m_prevCoordBaseObserved = 0;
    m_playerBaseJumpCount = 0;
    m_coordBaseJumpCount = 0;
    m_prevHpObserved = 0;
    m_hpJitterCount = 0;
    m_prevXObserved = 0.0f;
    m_prevYObserved = 0.0f;
    m_coordJitterCount = 0;
    m_baseUnstableWarning = false;
    m_valueVolatileWarning = false;
}

void GameAutomationEngine::ApplyPointerChainAsLocalPlayer(const MemoryManager& memory,
                                                          const M2BotLogic::PointerChainCandidate& cand) {
    const uint64_t prevLp = m_offsets.localPlayer;
    const std::string prevMod = m_offsets.localPlayerModule;
    const uint64_t prevHpOff = m_offsets.offHP;
    m_offsets.localPlayer = cand.moduleRva;
    m_offsets.localPlayerModule = cand.moduleName;
    m_offsets.playerChain = cand.chainOffsets;
    if (cand.structOffset != 0) {
        m_offsets.offHP = cand.structOffset;
    }
    if (cand.targetAddress != 0) {
        m_wizard.selectedHpAddress = cand.targetAddress;
        m_offsets.hpValueType = cand.valueType;
    }

    uint64_t playerBase = cand.resolvedBase;
    const uint64_t rootModBase = cand.moduleName.empty()
        ? m_moduleBase
        : memory.GetModuleBaseForName(cand.moduleName);
    if (playerBase == 0 && rootModBase != 0) {
        memory.ReadPointerChainAddress(rootModBase + m_offsets.localPlayer, m_offsets.playerChain, playerBase);
    }

    if (prevLp != m_offsets.localPlayer || prevMod != m_offsets.localPlayerModule || prevHpOff != m_offsets.offHP) {
        m_observedMaxHp = 0;
        if (!m_wizard.autoPipelineActive && m_offsets.offMaxHP != 0 && playerBase != 0) {
            uint8_t hb[16]{};
            uint8_t mb[16]{};
            size_t hbLen = 0;
            size_t mbLen = 0;
            uint32_t hv = 0;
            uint32_t mv = 0;
            const bool validOldMax =
                ReadHpBytesFromMemory(memory, playerBase + m_offsets.offHP, m_offsets.hpValueType, hb, hbLen) &&
                M2BotLogic::DecodeHpFromBytes(hb, hbLen, m_offsets.hpValueType, hv) &&
                ReadHpBytesFromMemory(memory, playerBase + m_offsets.offMaxHP, m_offsets.hpValueType, mb, mbLen) &&
                M2BotLogic::DecodeHpFromBytes(mb, mbLen, m_offsets.hpValueType, mv) &&
                mv > 0u && mv >= hv &&
                mv <= std::max<uint32_t>(hv * 4u, hv + 5000u);
            if (!validOldMax) {
                m_offsets.offMaxHP = 0;
            }
        }
    }

    ResetTelemetryStabilityStats();
    SyncOffsetBuffersFromConfig();
    if (playerBase != 0) {
        m_playerBaseAddress = playerBase;
        m_inspector.baseAddress = playerBase;
        CopyStringToBuffer(Metin2::FormatHex(playerBase), m_inspector.baseAddressInput, sizeof(m_inspector.baseAddressInput));
        RefreshStructInspector(memory, GetTickCount64(), true);
        CaptureStructSnapshot(memory);
    }
    const std::string srcPrefix = cand.moduleName.empty() ? std::string() : (cand.moduleName + "+");
    AddLog("LocalPlayer + PlayerChain + OffHP atandı: " + srcPrefix + Metin2::FormatHex(cand.moduleRva));
}

void GameAutomationEngine::ApplyPointerChainAsTargetVid(const M2BotLogic::PointerChainCandidate& cand) {
    m_offsets.targetVIDOffset = cand.moduleRva;
    m_offsets.targetVIDModule = cand.moduleName;
    m_offsets.targetVIDChain = cand.chainOffsets;
    if (cand.structOffset != 0) {
        m_offsets.targetVIDChain.push_back(cand.structOffset);
    }
    SyncOffsetBuffersFromConfig();
    AddLog("TargetVIDOffset atandı: " + (cand.moduleName.empty() ? std::string() : (cand.moduleName + "+")) + Metin2::FormatHex(cand.moduleRva));
}

void GameAutomationEngine::ApplyPointerChainAsCoordBase(const MemoryManager& memory,
                                                         const M2BotLogic::PointerChainCandidate& cand) {
    uint64_t resolved = cand.resolvedBase;
    const uint64_t rootModBase = cand.moduleName.empty()
        ? m_moduleBase
        : memory.GetModuleBaseForName(cand.moduleName);
    if (resolved == 0 && rootModBase != 0) {
        memory.ReadPointerChainAddress(rootModBase + cand.moduleRva, cand.chainOffsets, resolved);
    }

    uint64_t coordGap = 4ULL;
    const uint64_t lookupTarget = (cand.targetAddress != 0)
        ? cand.targetAddress
        : (resolved != 0 ? (resolved + cand.structOffset) : 0ULL);
    for (const auto& sp : m_ptrScanner.targetSpecs) {
        if ((sp.address == lookupTarget || sp.address == m_coordScan.selectedPairAddress) &&
            (sp.coordPairGap == 4u || sp.coordPairGap == 8u)) {
            coordGap = static_cast<uint64_t>(sp.coordPairGap);
            break;
        }
    }
    if (coordGap == 4ULL) {
        for (const auto& cc : m_coordScan.candidates) {
            if ((cc.address == lookupTarget || cc.address == m_coordScan.selectedPairAddress) &&
                (cc.pairGap == 4u || cc.pairGap == 8u)) {
                coordGap = static_cast<uint64_t>(cc.pairGap);
                break;
            }
        }
    }

    if (resolved != 0 && m_playerBaseAddress != 0 && resolved == m_playerBaseAddress) {
        m_offsets.coordBase = 0;
        m_offsets.coordBaseModule.clear();
        m_offsets.coordChain.clear();
        m_coordBaseAddress = 0;
        m_offsets.offPosX = cand.structOffset;
        m_offsets.offPosY = cand.structOffset + coordGap;
        AddLog("Koordinatlar LocalPlayer içinde bulundu: OffPosX=" +
               Metin2::FormatHex(m_offsets.offPosX) + ", OffPosY=" + Metin2::FormatHex(m_offsets.offPosY));
    } else {
        m_offsets.coordBase = cand.moduleRva;
        m_offsets.coordBaseModule = cand.moduleName;
        m_offsets.coordChain = cand.chainOffsets;
        m_offsets.offPosX = cand.structOffset;
        m_offsets.offPosY = cand.structOffset + coordGap;
        m_coordBaseAddress = resolved;
        AddLog("CoordBase + OffPosX/Y atandı: " + (cand.moduleName.empty() ? std::string() : (cand.moduleName + "+")) + Metin2::FormatHex(cand.moduleRva) +
               " (+X=" + Metin2::FormatHex(m_offsets.offPosX) + ")");
    }
    ResetTelemetryStabilityStats();
    SyncOffsetBuffersFromConfig();
}

void GameAutomationEngine::ApplyPointerChainAsManaBase(const MemoryManager& memory,
                                                         const M2BotLogic::PointerChainCandidate& cand) {
    uint64_t resolved = cand.resolvedBase;
    const uint64_t rootModBase = cand.moduleName.empty()
        ? m_moduleBase
        : memory.GetModuleBaseForName(cand.moduleName);
    if (resolved == 0 && rootModBase != 0) {
        memory.ReadPointerChainAddress(rootModBase + cand.moduleRva, cand.chainOffsets, resolved);
    }

    if (resolved != 0 && m_playerBaseAddress != 0 && resolved == m_playerBaseAddress) {
        m_offsets.manaBase = 0;
        m_offsets.manaBaseModule.clear();
        m_offsets.manaChain.clear();
        m_manaBaseAddress = 0;
        if (cand.structOffset != 0) {
            m_offsets.offMP = cand.structOffset;
        }
        AddLog("SP (OffMP) LocalPlayer içinde bulundu: " + Metin2::FormatHex(m_offsets.offMP));
    } else {
        m_offsets.manaBase = cand.moduleRva;
        m_offsets.manaBaseModule = cand.moduleName;
        m_offsets.manaChain = cand.chainOffsets;
        if (cand.structOffset != 0) {
            m_offsets.offMP = cand.structOffset;
        }
        m_manaBaseAddress = resolved;
        AddLog("ManaBase + OffMP atandı: " + (cand.moduleName.empty() ? std::string() : (cand.moduleName + "+")) + Metin2::FormatHex(cand.moduleRva) +
               " (+SP=" + Metin2::FormatHex(m_offsets.offMP) + ")");
    }
    m_observedMaxMp = 0;
    ResetTelemetryStabilityStats();
    SyncOffsetBuffersFromConfig();
}

bool GameAutomationEngine::TryNextWizardPointerChain(const MemoryManager& memory,
                                                     int assignPurpose,
                                                     bool resetToBest) {
    if (m_ptrScanner.results.empty()) {
        return false;
    }

    std::vector<int> ordered;
    ordered.reserve(m_ptrScanner.results.size());
    for (int tier = 0; tier < 3; ++tier) {
        for (size_t i = 0; i < m_ptrScanner.results.size(); ++i) {
            const auto& r = m_ptrScanner.results[i];
            if (r.structOffset == 0 && (assignPurpose == 0 || assignPurpose == 2 || assignPurpose == 3)) {
                continue;
            }
            bool match = false;
            if (tier == 0) {
                match = r.verified && r.baseStable && r.valueStable && r.structOffset > 0;
            } else if (tier == 1) {
                match = r.verified && r.baseStable && r.structOffset > 0 && !(r.valueStable);
            } else {
                match = r.verified && !(r.baseStable && r.structOffset > 0);
            }
            if (match) {
                ordered.push_back(static_cast<int>(i));
            }
        }
    }
    if (ordered.empty()) {
        return false;
    }

    int nextPos = 0;
    if (!resetToBest && m_wizard.activePtrPreviewIdx >= 0) {
        for (size_t k = 0; k < ordered.size(); ++k) {
            if (ordered[k] == m_wizard.activePtrPreviewIdx) {
                nextPos = static_cast<int>((k + 1) % ordered.size());
                break;
            }
        }
    }

    const int chosenIdx = ordered[static_cast<size_t>(nextPos)];
    const auto& cand = m_ptrScanner.results[static_cast<size_t>(chosenIdx)];
    m_wizard.activePtrPreviewIdx = chosenIdx;
    m_wizard.autoStructProbeActive = false;

    if (assignPurpose == 0) {
        m_offsets.offMaxHP = 0;
        ApplyPointerChainAsLocalPlayer(memory, cand);
    } else if (assignPurpose == 3) {
        m_offsets.offMaxMP = 0;
        ApplyPointerChainAsManaBase(memory, cand);
    } else if (assignPurpose == 2) {
        ApplyPointerChainAsCoordBase(memory, cand);
    }
    return true;
}

bool GameAutomationEngine::CheckAndBindStep1MaxHp(const MemoryManager& memory) {
    if (!memory.IsAttached() || m_playerBaseAddress == 0 || m_offsets.offHP == 0) {
        m_wizard.statusMessage = "MaxHP aramak için önce Adım 1'de geçerli bir HP pointerı seçin.";
        return false;
    }
    const std::string maxStr = Metin2::TrimCopy(m_wizard.step1MaxHpInput);
    char* endPtr = nullptr;
    errno = 0;
    const unsigned long parsedMax = !maxStr.empty() ? std::strtoul(maxStr.c_str(), &endPtr, 10) : 0UL;
    const uint32_t expectedMax =
        (errno == 0 && endPtr != nullptr && endPtr != maxStr.c_str() && *endPtr == '\0' && parsedMax > 0UL && parsedMax <= 200000000UL)
        ? static_cast<uint32_t>(parsedMax)
        : 0u;
    if (expectedMax == 0u) {
        m_wizard.statusMessage = "Geçerli bir tam sayı MaxHP değeri yazın (ör. 16370).";
        return false;
    }
    if (m_telemetry.hpValid && expectedMax < m_telemetry.currentHP) {
        m_wizard.statusMessage = "Yazdığınız MaxHP mevcut canlı HP'den küçük olamaz.";
        return false;
    }

    const size_t valBytes = M2BotLogic::HpEncodingByteSize(m_offsets.hpValueType);
    const size_t stepBytes = (m_offsets.hpValueType == 4) ? 1u : ((m_offsets.hpValueType == 2) ? 2u : 4u);
    const uint64_t startOff = (m_offsets.offHP > 0x40ULL) ? (m_offsets.offHP - 0x40ULL) : 0ULL;
    const uint64_t endOff = m_offsets.offHP + 0x40ULL;

    for (uint64_t off = startOff; off <= endOff; off += stepBytes) {
        if (m_offsets.hpValueType == 4) {
            if (off == m_offsets.offHP) continue;
        } else if (off < m_offsets.offHP + valBytes && off + valBytes > m_offsets.offHP) {
            continue;
        }
        uint8_t buf[16]{};
        size_t bufLen = 0;
        uint32_t decoded = 0;
        if (ReadHpBytesFromMemory(memory, m_playerBaseAddress + off, m_offsets.hpValueType, buf, bufLen) &&
            M2BotLogic::DecodeHpFromBytes(buf, bufLen, m_offsets.hpValueType, decoded) &&
            decoded == expectedMax) {
            m_offsets.offMaxHP = off;
            m_observedMaxHp = 0;
            SyncOffsetBuffersFromConfig();
            m_wizard.statusMessage = "MaxHP bulundu ve bağlandı: +0x" + Metin2::FormatHex(off).substr(2);
            AddLog("Adım 1 MaxHP doğrulandı ve atandı: " + Metin2::FormatHex(off));
            return true;
        }
    }

    m_wizard.statusMessage =
        "HP etrafında (±0x40) bu MaxHP değeri bulunamadı. MaxHP opsiyoneldir; HP doğruysa sonraki adıma geçebilirsiniz.";
    return false;
}

void GameAutomationEngine::ResetWizardStepByStep() {
    ResetScan();
    ResetPointerScan();
    ResetCoordPairScan();
    m_elFinder.scanning = false;
    m_elFinder.results.clear();
    m_elFinder.statusMessage.clear();

    m_wizard.wizardStage = 1;
    m_wizard.step1HpConfirmed = false;
    m_wizard.step2SpConfirmed = false;
    m_wizard.step3XyConfirmed = false;
    m_wizard.selectedHpAddress = 0;
    m_wizard.selectedSpAddress = 0;
    m_wizard.spValueType = 0;
    m_wizard.activePtrPreviewIdx = -1;
    m_wizard.s1PtrTrackedKey = 0;
    m_wizard.s1PtrInitialHp = 0;
    m_wizard.s1PtrMinHp = 0;
    m_wizard.s1PtrSawDrop = false;
    m_wizard.autoPipelineActive = false;
    m_wizard.autoBatchPtrMode = false;
    m_wizard.autoStructProbeActive = false;
    m_wizard.statusMessage.clear();

    m_offsets.localPlayer = 0;
    m_offsets.localPlayerModule.clear();
    m_offsets.playerChain.clear();
    m_offsets.coordBase = 0;
    m_offsets.coordBaseModule.clear();
    m_offsets.coordChain.clear();
    m_offsets.manaBase = 0;
    m_offsets.manaBaseModule.clear();
    m_offsets.manaChain.clear();
    m_offsets.entityListBase = 0;
    m_offsets.entityListChain.clear();
    m_offsets.offHP = 0;
    m_offsets.offMaxHP = 0;
    m_offsets.offMP = 0;
    m_offsets.offMaxMP = 0;
    m_offsets.offPosX = 0;
    m_offsets.offPosY = 0;
    m_offsets.offVID = 0;

    m_playerBaseAddress = 0;
    m_coordBaseAddress = 0;
    m_manaBaseAddress = 0;
    m_observedMaxHp = 0;
    m_observedMaxMp = 0;
    ResetTelemetryStabilityStats();
    SyncOffsetBuffersFromConfig();
    AddLog("Adım adım sihirbaz sıfırlandı (Adım 1: HP).");
}

void GameAutomationEngine::ResetCoordPairScan() {
    m_coordScan.scanning = false;
    m_coordScan.phase = CoordScanState::Phase::Idle;
    m_coordScan.regions.clear();
    m_coordScan.regionIdx = 0;
    m_coordScan.regionOffset = 0;
    m_coordScan.totalBytes = 0;
    m_coordScan.bytesScanned = 0;
    m_coordScan.candidateIdx = 0;
    m_coordScan.candidates.clear();
    m_coordScan.nextCandidates.clear();
    m_coordScan.chunkBuffer.clear();
    m_coordScan.selectedPairAddress = 0;
    m_coordScan.liveRefreshTimer.Reset();
    m_coordScan.statusMessage.clear();
}

void GameAutomationEngine::StartCoordPairFirstScan(const MemoryManager& memory) {
    if (!memory.IsAttached()) {
        m_coordScan.statusMessage = "Konum taraması için önce oyuna bağlanın.";
        return;
    }

    ResetCoordPairScan();
    m_coordScan.showWalkFinder = true;
    m_coordScan.regions = memory.QueryReadableRegions(true);
    if (m_coordScan.regions.empty()) {
        m_coordScan.regions = memory.QueryReadableRegions(false);
    }
    std::erase_if(m_coordScan.regions, [&](const MemoryRegion& reg) {
        return memory.IsAddressInSystemModule(reg.baseAddress);
    });
    if (m_coordScan.regions.empty()) {
        m_coordScan.statusMessage = "Okunabilir bellek bölgesi bulunamadı.";
        return;
    }

    for (const auto& reg : m_coordScan.regions) {
        m_coordScan.totalBytes += reg.size;
    }
    m_coordScan.phase = CoordScanState::Phase::Initial;
    m_coordScan.scanning = true;
    m_coordScan.statusMessage = "Harita X/Y koordinat çiftleri taranıyor...";
}

void GameAutomationEngine::StartCoordPairNarrowScan() {
    if (m_coordScan.candidates.empty() || m_coordScan.scanning) {
        return;
    }
    m_coordScan.nextCandidates.clear();
    m_coordScan.candidateIdx = 0;
    m_coordScan.phase = CoordScanState::Phase::Narrowing;
    m_coordScan.scanning = true;
    m_coordScan.statusMessage = "Yürüme sonrası hareket eden X/Y çiftleri filtreleniyor...";
}

void GameAutomationEngine::StartCoordPairStaticFilter() {
    if (m_coordScan.candidates.empty() || m_coordScan.scanning) {
        return;
    }
    m_coordScan.nextCandidates.clear();
    m_coordScan.candidateIdx = 0;
    m_coordScan.phase = CoordScanState::Phase::StaticFilter;
    m_coordScan.scanning = true;
    m_coordScan.statusMessage = "Sabit dururken oynamayan (gerçek) X/Y çiftleri filtreleniyor...";
}

void GameAutomationEngine::StepCoordPairScan(const MemoryManager& memory, uint64_t) {
    if (!m_coordScan.scanning) {
        return;
    }

    const ULONGLONG startTick = GetTickCount64();
    constexpr ULONGLONG kFrameBudgetMs = 12;

    if (m_coordScan.phase == CoordScanState::Phase::Initial) {
        while (m_coordScan.regionIdx < m_coordScan.regions.size()) {
            const auto& reg = m_coordScan.regions[m_coordScan.regionIdx];
            if (m_coordScan.regionOffset >= reg.size) {
                ++m_coordScan.regionIdx;
                m_coordScan.regionOffset = 0;
                continue;
            }

            const size_t remaining = reg.size - m_coordScan.regionOffset;
            const size_t chunkLen = std::min(remaining, ScannerState::kChunkSize);
            m_coordScan.chunkBuffer.resize(chunkLen);

            if (memory.ReadBytes(reg.baseAddress + m_coordScan.regionOffset, m_coordScan.chunkBuffer.data(), chunkLen)) {
                M2BotLogic::ScanBufferForCoordPairs(
                    reg.baseAddress + m_coordScan.regionOffset,
                    m_coordScan.chunkBuffer.data(),
                    chunkLen,
                    CoordScanState::kMaxCoordCandidates,
                    m_coordScan.candidates);
            } else {
                constexpr size_t kPage = 4096;
                for (size_t pOff = 0; pOff < chunkLen; pOff += kPage) {
                    const size_t pLen = std::min(kPage, chunkLen - pOff);
                    if (memory.ReadBytes(reg.baseAddress + m_coordScan.regionOffset + pOff, m_coordScan.chunkBuffer.data(), pLen)) {
                        M2BotLogic::ScanBufferForCoordPairs(
                            reg.baseAddress + m_coordScan.regionOffset + pOff,
                            m_coordScan.chunkBuffer.data(),
                            pLen,
                            CoordScanState::kMaxCoordCandidates,
                            m_coordScan.candidates);
                    }
                    if (m_coordScan.candidates.size() >= CoordScanState::kMaxCoordCandidates) {
                        break;
                    }
                }
            }

            const size_t overlapBytes =
                (m_coordScan.regionOffset + chunkLen < reg.size && chunkLen > 8u) ? 8u : 0u;
            const size_t stepAdvance = chunkLen - overlapBytes;
            m_coordScan.regionOffset += stepAdvance;
            m_coordScan.bytesScanned += stepAdvance;

            if (m_coordScan.candidates.size() >= CoordScanState::kMaxCoordCandidates) {
                break;
            }
            if ((GetTickCount64() - startTick) >= kFrameBudgetMs) {
                return;
            }
        }

        if (m_coordScan.candidates.size() > 1u) {
            std::sort(m_coordScan.candidates.begin(), m_coordScan.candidates.end(),
                      [](const M2BotLogic::CoordPairCandidate& a, const M2BotLogic::CoordPairCandidate& b) {
                          return a.address < b.address;
                      });
            m_coordScan.candidates.erase(
                std::unique(m_coordScan.candidates.begin(), m_coordScan.candidates.end(),
                            [](const M2BotLogic::CoordPairCandidate& a, const M2BotLogic::CoordPairCandidate& b) {
                                return a.address == b.address;
                            }),
                m_coordScan.candidates.end());
        }
        m_coordScan.scanning = false;
        m_coordScan.phase = CoordScanState::Phase::Idle;
        m_coordScan.regions.clear();
        char msg[160]{};
        std::snprintf(
            msg,
            sizeof(msg),
            "%zu X/Y adayı bulundu! Şimdi oyunda biraz yürüyüp '2. Yürüdüm -> Filtrele'ye basın.",
            m_coordScan.candidates.size());
        m_coordScan.statusMessage = msg;
        return;
    }

    if (m_coordScan.phase == CoordScanState::Phase::Narrowing ||
        m_coordScan.phase == CoordScanState::Phase::StaticFilter) {
        const bool isStaticPass = (m_coordScan.phase == CoordScanState::Phase::StaticFilter);
        auto evalCandFromPairBytes = [&](const M2BotLogic::CoordPairCandidate& origCand,
                                         const uint8_t* ptr,
                                         size_t availBytes) {
            const uint32_t gap = (origCand.pairGap == 8u) ? 8u : 4u;
            if (availBytes < static_cast<size_t>(gap) + 4u) {
                return;
            }
            float fx = 0.0f;
            float fy = 0.0f;
            std::memcpy(&fx, ptr, sizeof(fx));
            std::memcpy(&fy, ptr + gap, sizeof(fy));
            const bool keep = isStaticPass
                ? M2BotLogic::IsCoordPairStatic(origCand.lastX, origCand.lastY, fx, fy, 0.05f)
                : M2BotLogic::EvaluateCoordPairMovement(origCand.lastX, origCand.lastY, fx, fy);
            if (keep) {
                auto updated = origCand;
                updated.lastX = fx;
                updated.lastY = fy;
                updated.isStatic = isStaticPass;
                m_coordScan.nextCandidates.push_back(updated);
            }
        };

        while (m_coordScan.candidateIdx < m_coordScan.candidates.size()) {
            const size_t groupStart = m_coordScan.candidateIdx;
            const uint64_t readStart = m_coordScan.candidates[groupStart].address;
            const uint64_t firstSpan = (m_coordScan.candidates[groupStart].pairGap == 8u) ? 12ULL : 8ULL;
            uint64_t readEnd = readStart + firstSpan;
            size_t groupEnd = groupStart + 1;

            while (groupEnd < m_coordScan.candidates.size()) {
                const auto& nc = m_coordScan.candidates[groupEnd];
                const uint64_t nextAddr = nc.address;
                const uint64_t span = (nc.pairGap == 8u) ? 12ULL : 8ULL;
                const uint64_t itemEnd = nextAddr + span;
                if (itemEnd <= readEnd) {
                    ++groupEnd;
                    continue;
                }
                if (nextAddr > readEnd && (nextAddr - readEnd) > 4096ULL) {
                    break;
                }
                if ((itemEnd - readStart) > 65536ULL) {
                    break;
                }
                readEnd = itemEnd;
                ++groupEnd;
            }

            const size_t batchLen = static_cast<size_t>(readEnd - readStart);
            m_coordScan.chunkBuffer.resize(batchLen);
            if (memory.ReadBytes(readStart, m_coordScan.chunkBuffer.data(), batchLen)) {
                for (size_t i = groupStart; i < groupEnd; ++i) {
                    const auto& cand = m_coordScan.candidates[i];
                    const size_t off = static_cast<size_t>(cand.address - readStart);
                    evalCandFromPairBytes(cand, m_coordScan.chunkBuffer.data() + off, batchLen - off);
                }
            } else {
                for (size_t i = groupStart; i < groupEnd; ++i) {
                    const auto& cand = m_coordScan.candidates[i];
                    const size_t span = (cand.pairGap == 8u) ? 12u : 8u;
                    uint8_t pairBuf[12]{};
                    if (memory.ReadBytes(cand.address, pairBuf, span)) {
                        evalCandFromPairBytes(cand, pairBuf, span);
                    }
                }
            }

            m_coordScan.candidateIdx = groupEnd;
            if ((GetTickCount64() - startTick) >= kFrameBudgetMs) {
                return;
            }
        }

        m_coordScan.candidates = std::move(m_coordScan.nextCandidates);
        m_coordScan.nextCandidates.clear();
        m_coordScan.scanning = false;
        m_coordScan.phase = CoordScanState::Phase::Idle;

        char msg[176]{};
        if (m_coordScan.candidates.empty()) {
            std::snprintf(
                msg,
                sizeof(msg),
                isStaticPass
                    ? "Sabit kalan X/Y adayı kalmadı (hepsi oynaktı!) - Sıfırla ile yeniden tarayın."
                    : "Hareket eden X/Y çifti kalmadı - Sıfırla'ya basıp tekrar deneyin.");
        } else {
            std::snprintf(
                msg,
                sizeof(msg),
                isStaticPass
                    ? "Sabit X/Y adayı: %zu - Şimdi 'Pointer Bul' ile kalıcı CoordBase atayın."
                    : "Daraltılan X/Y adayı: %zu - Sabit durup '3. Sabit Durdum' ile oynakları eleyin!",
                m_coordScan.candidates.size());
        }
        m_coordScan.statusMessage = msg;
    }
}

void GameAutomationEngine::StartEntityListScan(const MemoryManager& memory) {
    if (!memory.IsAttached()) {
        m_elFinder.statusMessage = "Önce oyuna bağlanın.";
        return;
    }
    if ((m_offsets.coordBase == 0 && m_offsets.offHP == 0) ||
        m_offsets.offPosX == 0 || m_offsets.offPosY == 0) {
        m_elFinder.statusMessage = "Önce Adım 2-3 ile OffPosX ve OffPosY ofsetlerini belirleyin.";
        return;
    }

    const uint64_t modBase = memory.GetModuleBase();
    const uint32_t modSize = memory.GetModuleSize();
    if (modBase == 0 || modSize == 0) {
        m_elFinder.statusMessage = "Modül bilgisi okunamadı.";
        return;
    }

    if (m_playerBaseAddress == 0 && m_offsets.localPlayer != 0) {
        const uint64_t lpModBase = m_offsets.localPlayerModule.empty()
            ? modBase
            : memory.GetModuleBaseForName(m_offsets.localPlayerModule);
        if (lpModBase != 0) {
            memory.ReadPointerChainAddress(
                lpModBase + m_offsets.localPlayer, m_offsets.playerChain, m_playerBaseAddress);
        }
    }
    if (m_coordBaseAddress == 0 && m_offsets.coordBase != 0) {
        const uint64_t cbModBase = m_offsets.coordBaseModule.empty()
            ? modBase
            : memory.GetModuleBaseForName(m_offsets.coordBaseModule);
        if (cbModBase != 0) {
            memory.ReadPointerChainAddress(
                cbModBase + m_offsets.coordBase, m_offsets.coordChain, m_coordBaseAddress);
        }
    }

    m_elFinder.results.clear();
    m_elFinder.cursorOffset = 0;
    m_elFinder.moduleBuffer.resize(static_cast<size_t>(modSize));
    if (!memory.ReadBytes(modBase, m_elFinder.moduleBuffer.data(), m_elFinder.moduleBuffer.size())) {
        // Bazi sayfalarda okuma kismi basarisiz olabilir: sayfa sayfa oku
        m_elFinder.moduleBuffer.assign(static_cast<size_t>(modSize), 0);
        constexpr size_t kPage = 4096;
        for (size_t off = 0; off < modSize; off += kPage) {
            const size_t len = std::min(kPage, static_cast<size_t>(modSize) - off);
            memory.ReadBytes(modBase + off, m_elFinder.moduleBuffer.data() + off, len);
        }
    }

    m_elFinder.scanning = true;
    m_elFinder.statusMessage = "EntityListBase aranıyor...";
}

void GameAutomationEngine::ResetEntityListScan() {
    m_elFinder.scanning = false;
    m_elFinder.cursorOffset = 0;
    m_elFinder.moduleBuffer.clear();
    m_elFinder.results.clear();
    m_elFinder.statusMessage.clear();
}

void GameAutomationEngine::StepEntityListScan(const MemoryManager& memory) {
    if (!m_elFinder.scanning) {
        return;
    }

    const ULONGLONG startTick = GetTickCount64();
    constexpr ULONGLONG kFrameBudgetMs = 12;

    const size_t ptrSize = memory.GetPointerSize();
    const uint64_t playerBase = GetPlayerCoordBase();
    const bool checkEntityHp = (m_offsets.coordBase == 0 && m_offsets.offHP != 0);
    float px = m_telemetry.posX;
    float py = m_telemetry.posY;
    if (playerBase != 0) {
        memory.ReadMemory<float>(playerBase + m_offsets.offPosX, px);
        memory.ReadMemory<float>(playerBase + m_offsets.offPosY, py);
    }
    if (!M2BotLogic::IsValidCoordinate(px, py)) {
        px = 0.0f;
        py = 0.0f;
    }

    auto evaluateArrayPointer = [&](uint64_t listPtr, M2BotLogic::EntityListCandidate& outCand) -> bool {
        if (listPtr < 0x10000ULL || listPtr == playerBase) {
            return false;
        }
        size_t probeSlots = 96;
        std::vector<uint8_t> buf(probeSlots * ptrSize);
        if (!memory.ReadBytes(listPtr, buf.data(), buf.size())) {
            probeSlots = 16;
            buf.resize(probeSlots * ptrSize);
            if (!memory.ReadBytes(listPtr, buf.data(), buf.size())) {
                return false;
            }
        }

        bool foundPlayer = false;
        int validCount = 0;
        int coordNearPlayerCount = 0;
        float minDist = 999999.0f;
        uint64_t lastValidPtr = 0;

        for (size_t i = 0; i < probeSlots; ++i) {
            uint64_t entPtr = 0;
            if (ptrSize == 4) {
                uint32_t p32 = 0;
                std::memcpy(&p32, buf.data() + i * 4, 4);
                entPtr = static_cast<uint64_t>(p32);
            } else {
                std::memcpy(&entPtr, buf.data() + i * 8, 8);
            }
            if (entPtr < 0x10000ULL || entPtr == lastValidPtr) {
                continue;
            }
            if (playerBase != 0 && entPtr == playerBase) {
                foundPlayer = true;
                lastValidPtr = entPtr;
                continue;
            }

            uint32_t hp = checkEntityHp ? 0u : 100u;
            uint32_t maxHp = 0;
            uint32_t vid = 0;
            float ex = 0.0f;
            float ey = 0.0f;
            if (!memory.ReadMemory<float>(entPtr + m_offsets.offPosX, ex) ||
                !memory.ReadMemory<float>(entPtr + m_offsets.offPosY, ey)) {
                continue;
            }
            bool hpOk = !checkEntityHp;
            if (checkEntityHp) {
                uint8_t hb[16]{};
                size_t hbLen = 0;
                if (ReadHpBytesFromMemory(memory, entPtr + m_offsets.offHP, m_offsets.hpValueType, hb, hbLen) &&
                    M2BotLogic::DecodeHpFromBytes(hb, hbLen, m_offsets.hpValueType, hp)) {
                    hpOk = true;
                }
            }
            if (checkEntityHp && hpOk && m_offsets.offMaxHP != 0) {
                uint8_t mb[16]{};
                size_t mbLen = 0;
                if (ReadHpBytesFromMemory(memory, entPtr + m_offsets.offMaxHP, m_offsets.hpValueType, mb, mbLen)) {
                    M2BotLogic::DecodeHpFromBytes(mb, mbLen, m_offsets.hpValueType, maxHp);
                }
            }
            if (m_offsets.offVID != 0) {
                memory.ReadMemory<uint32_t>(entPtr + m_offsets.offVID, vid);
            }

            if (hpOk && M2BotLogic::IsPlausibleEntityRecord(
                    hp, maxHp, vid, m_offsets.offVID != 0, ex, ey, px, py, 60000.0f)) {
                ++validCount;
                lastValidPtr = entPtr;
                const float d = M2BotLogic::Distance2D(px, py, ex, ey);
                if (d < minDist) {
                    minDist = d;
                }
                if (validCount >= 8 && foundPlayer) {
                    break;
                }
            } else if (checkEntityHp &&
                       std::abs(px) > 100.0f && std::abs(py) > 100.0f &&
                       M2BotLogic::IsValidCoordinate(ex, ey)) {
                const float d = M2BotLogic::Distance2D(px, py, ex, ey);
                if (d <= 20000.0f) {
                    ++coordNearPlayerCount;
                    lastValidPtr = entPtr;
                    if (d < minDist) {
                        minDist = d;
                    }
                }
            }
        }

        if ((foundPlayer && validCount >= 1) || validCount >= 3 || (foundPlayer && coordNearPlayerCount >= 2)) {
            outCand.listAddress = listPtr;
            outCand.containsPlayer = foundPlayer;
            outCand.validEntityCount = std::max(validCount, coordNearPlayerCount);
            outCand.nearestEntityDist = (validCount > 0 || coordNearPlayerCount > 0) ? minDist : 0.0f;
            return true;
        }
        return false;
    };

    const size_t modLen = m_elFinder.moduleBuffer.size();
    while (m_elFinder.cursorOffset + ptrSize <= modLen) {
        uint64_t val = 0;
        if (ptrSize == 4) {
            uint32_t v32 = 0;
            std::memcpy(&v32, m_elFinder.moduleBuffer.data() + m_elFinder.cursorOffset, 4);
            val = static_cast<uint64_t>(v32);
        } else {
            std::memcpy(&val, m_elFinder.moduleBuffer.data() + m_elFinder.cursorOffset, 8);
        }

        if (val >= 0x10000ULL && (val & (ptrSize - 1)) == 0) {
            M2BotLogic::EntityListCandidate direct{};
            if (evaluateArrayPointer(val, direct)) {
                direct.moduleRva = static_cast<uint64_t>(m_elFinder.cursorOffset);
                m_elFinder.results.push_back(std::move(direct));
            } else if (m_elFinder.includeManagerHop) {
                std::vector<uint8_t> mgrBuf(0x800);
                if (!memory.ReadBytes(val, mgrBuf.data(), mgrBuf.size())) {
                    mgrBuf.resize(0x200);
                    if (!memory.ReadBytes(val, mgrBuf.data(), mgrBuf.size())) {
                        mgrBuf.resize(0x80);
                        if (!memory.ReadBytes(val, mgrBuf.data(), mgrBuf.size())) {
                            mgrBuf.clear();
                        }
                    }
                }
                if (!mgrBuf.empty()) {
                    for (size_t off = 0; off + ptrSize <= mgrBuf.size(); off += ptrSize) {
                        uint64_t subPtr = 0;
                        if (ptrSize == 4) {
                            uint32_t s32 = 0;
                            std::memcpy(&s32, mgrBuf.data() + off, 4);
                            subPtr = static_cast<uint64_t>(s32);
                        } else {
                            std::memcpy(&subPtr, mgrBuf.data() + off, 8);
                        }
                        if (subPtr >= 0x10000ULL && (subPtr & (ptrSize - 1)) == 0) {
                            M2BotLogic::EntityListCandidate hopped{};
                            if (evaluateArrayPointer(subPtr, hopped)) {
                                hopped.moduleRva = static_cast<uint64_t>(m_elFinder.cursorOffset);
                                hopped.chainOffsets.push_back(static_cast<uint64_t>(off));
                                m_elFinder.results.push_back(std::move(hopped));
                                break;
                            }
                        }
                    }
                }
            }
        }

        m_elFinder.cursorOffset += ptrSize;
        if ((m_elFinder.cursorOffset & 255) == 0 && (GetTickCount64() - startTick) >= kFrameBudgetMs) {
            return;
        }
    }

    std::sort(
        m_elFinder.results.begin(),
        m_elFinder.results.end(),
        [](const M2BotLogic::EntityListCandidate& a, const M2BotLogic::EntityListCandidate& b) {
            const int scoreA = (a.containsPlayer ? 1000 : 0) + a.validEntityCount * 10 - static_cast<int>(a.chainOffsets.size()) * 5;
            const int scoreB = (b.containsPlayer ? 1000 : 0) + b.validEntityCount * 10 - static_cast<int>(b.chainOffsets.size()) * 5;
            return scoreA > scoreB;
        });
    if (m_elFinder.results.size() > 50) {
        m_elFinder.results.resize(50);
    }

    m_elFinder.scanning = false;
    m_elFinder.moduleBuffer.clear();
    char msg[96]{};
    std::snprintf(msg, sizeof(msg), "Bulunan EntityListBase adayı: %zu", m_elFinder.results.size());
    m_elFinder.statusMessage = msg;
    AddLog(m_elFinder.statusMessage);
}

void GameAutomationEngine::CaptureStructSnapshot(const MemoryManager& memory) {
    if (m_inspector.baseAddress == 0) {
        return;
    }
    const size_t size = static_cast<size_t>(std::clamp(m_inspector.byteCount, 64, 4096));
    std::vector<uint8_t> snap(size);
    if (memory.ReadBytes(m_inspector.baseAddress, snap.data(), size)) {
        m_inspector.snapshotBuffer = std::move(snap);
        m_inspector.hasSnapshot = true;
        m_inspector.frozenFilterOffsets.clear();
        m_inspector.suggestion = {};
        m_inspector.filterMode = 0;
        RefreshStructInspector(memory, GetTickCount64(), true);
        m_inspector.statusMessage = "Anlık görüntü alındı! Şimdi birkaç adım yürüyüp '2. Yürüdüm'e basın.";
    }
}

void GameAutomationEngine::RefreshStructInspector(const MemoryManager& memory, uint64_t nowMs, bool force) {
    if (m_inspector.baseAddress == 0) {
        return;
    }
    if (!force && (m_inspector.freezeLiveValues || !m_inspector.refreshTimer.TryConsume(nowMs, 250))) {
        return;
    }

    const size_t size = static_cast<size_t>(std::clamp(m_inspector.byteCount, 64, 4096));
    m_inspector.buffer.resize(size);
    if (!memory.ReadBytes(m_inspector.baseAddress, m_inspector.buffer.data(), size)) {
        m_inspector.rows.clear();
        m_inspector.statusMessage = "Adres okunamadı.";
        return;
    }
    m_inspector.rows = M2BotLogic::DecodeStructRows(
        m_inspector.buffer.data(),
        size,
        m_inspector.hasSnapshot ? m_inspector.snapshotBuffer.data() : nullptr,
        m_inspector.snapshotBuffer.size());
    if (!m_inspector.hasSnapshot) {
        m_inspector.statusMessage.clear();
    }
}

void GameAutomationEngine::LockStructInspectorFilter(const MemoryManager& memory, int filterMode) {
    m_inspector.filterMode = filterMode;
    m_inspector.frozenFilterOffsets.clear();
    RefreshStructInspector(memory, GetTickCount64(), true);

    if (filterMode == 2) {
        m_inspector.suggestion.foundXY = false;
        m_inspector.suggestion.offPosX = 0;
        m_inspector.suggestion.offPosY = 0;
        const auto s = M2BotLogic::DetectPlayerStructFields(m_inspector.rows, m_offsets.offHP, m_telemetry.currentHP);
        if (s.foundXY) {
            m_inspector.suggestion.foundXY = true;
            m_inspector.suggestion.offPosX = s.offPosX;
            m_inspector.suggestion.offPosY = s.offPosY;
            m_inspector.suggestion.sampleX = s.sampleX;
            m_inspector.suggestion.sampleY = s.sampleY;
        }
        if (s.foundMaxHp) {
            m_inspector.suggestion.foundMaxHp = true;
            m_inspector.suggestion.offMaxHP = s.offMaxHP;
            m_inspector.suggestion.sampleMaxHp = s.sampleMaxHp;
        }
        if (!s.foundXY) {
            m_coordScan.showWalkFinder = true;
        }
    } else if (filterMode == 3) {
        const auto s = M2BotLogic::DetectPlayerStructFields(m_inspector.rows, m_offsets.offHP, m_telemetry.currentHP);
        if (s.foundMaxHp) {
            m_inspector.suggestion.foundMaxHp = true;
            m_inspector.suggestion.offMaxHP = s.offMaxHP;
            m_inspector.suggestion.sampleMaxHp = s.sampleMaxHp;
        }
    } else if (filterMode == 5) {
        M2BotLogic::DetectPlayerSpFields(
            m_inspector.rows,
            m_offsets.offHP,
            m_offsets.offMaxHP,
            m_offsets.offPosX,
            m_offsets.offPosY,
            m_offsets.offVID,
            m_inspector.suggestion);
    }

    if (filterMode == 0) {
        return;
    }

    for (const auto& row : m_inspector.rows) {
        bool match = false;
        if (filterMode == 1) match = row.changedFromSnapshot;
        else if (filterMode == 2) match = row.looksLikeCoordChange;
        else if (filterMode == 3) match = (row.u32Value >= 20u && row.u32Value <= 50000000U);
        else if (filterMode == 4) match = (std::isfinite(row.f32Value) && row.f32Value >= 0.8f && row.f32Value <= 2.5f);
        else if (filterMode == 5) {
            match = (row.hasSnapshot && row.changedFromSnapshot &&
                     row.prevU32Value >= 20u && row.prevU32Value <= 50000000U &&
                     row.u32Value < row.prevU32Value) ||
                    (m_inspector.suggestion.foundSP &&
                     (row.offset == m_inspector.suggestion.offMP || row.offset == m_inspector.suggestion.offMaxMP));
        }

        if (!match && m_inspector.suggestion.foundXY &&
            (row.offset == m_inspector.suggestion.offPosX || row.offset == m_inspector.suggestion.offPosY)) {
            match = true;
        }
        if (!match && m_inspector.suggestion.foundMaxHp && row.offset == m_inspector.suggestion.offMaxHP) {
            match = true;
        }
        if (!match && m_inspector.suggestion.foundSP &&
            (row.offset == m_inspector.suggestion.offMP || row.offset == m_inspector.suggestion.offMaxMP)) {
            match = true;
        }
        if (match) {
            m_inspector.frozenFilterOffsets.push_back(row.offset);
        }
    }

    char msg[220]{};
    if (filterMode == 2 && !m_inspector.suggestion.foundXY) {
        std::snprintf(
            msg,
            sizeof(msg),
            "LocalPlayer içinde X/Y çifti bulunamadı (%zu satır sabit). Konum ayrı yapıdaysa aşağıdaki 'Yürüyerek X/Y Bul'u kullanın.",
            m_inspector.frozenFilterOffsets.size());
    } else if (filterMode == 5 && !m_inspector.suggestion.foundSP) {
        std::snprintf(
            msg,
            sizeof(msg),
            "LocalPlayer içinde düşen SP bulunamadı (%zu satır). SP ayrı yapıdaysa 'Ayrı SP (MP) Bul'u kullanın.",
            m_inspector.frozenFilterOffsets.size());
    } else {
        std::snprintf(
            msg,
            sizeof(msg),
            "Liste kilitlendi (%zu satır sabitlendi; değerler kaymadan seçebilirsiniz).",
            m_inspector.frozenFilterOffsets.size());
    }
    m_inspector.statusMessage = msg;
}


