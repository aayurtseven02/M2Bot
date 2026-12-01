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

void GameAutomationEngine::StepCandidateProfiler(const MemoryManager& memory, uint64_t nowMs) {
    if (m_scanner.scanning || m_ptrScanner.scanning || m_scanner.candidates.empty() ||
        m_scanner.candidates.size() > 150u) {
        if (m_scanner.candidates.empty() || m_scanner.candidates.size() > 150u) {
            m_wizard.candidateProfiles.clear();
            m_wizard.profCandidateCountSnapshot = 0;
        }
        return;
    }

    const size_t count = m_scanner.candidates.size();
    const bool listChanged =
        (m_wizard.profCandidateCountSnapshot != count) ||
        (m_wizard.candidateProfiles.size() != count) ||
        (count > 0 && m_wizard.candidateProfiles[0].address != m_scanner.candidates[0].address);

    if (listChanged) {
        m_wizard.candidateProfiles.assign(count, {});
        for (size_t i = 0; i < count; ++i) {
            m_wizard.candidateProfiles[i].address = m_scanner.candidates[i].address;
        }
        m_wizard.profCandidateCountSnapshot = count;
        m_wizard.profRound = 0;
        m_wizard.profLastSampleMs = 0;
    }

    const uint64_t intervalMs = (m_wizard.profRound < 6) ? 180ULL : 650ULL;
    if (m_wizard.profLastSampleMs != 0 && nowMs >= m_wizard.profLastSampleMs &&
        (nowMs - m_wizard.profLastSampleMs) < intervalMs) {
        return;
    }
    m_wizard.profLastSampleMs = nowMs;
    ++m_wizard.profRound;

    uint32_t hintMaxHp = m_wizard.userMaxHpHint;
    if (hintMaxHp == 0 && m_wizard.maxHpInput[0] != '\0') {
        uint64_t parsed = 0;
        const char* p = m_wizard.maxHpInput;
        while (*p == ' ') ++p;
        if (*p != '\0') {
            auto [end, ec] = std::from_chars(p, p + std::strlen(p), parsed, 10);
            if (ec == std::errc{} && parsed > 0 && parsed <= 200000000ULL) {
                hintMaxHp = static_cast<uint32_t>(parsed);
            }
        }
    }
    uint32_t hintSp = m_wizard.userSpHint;
    if (hintSp == 0 && m_wizard.optionalSpInput[0] != '\0') {
        uint64_t parsed = 0;
        const char* p = m_wizard.optionalSpInput;
        while (*p == ' ') ++p;
        if (*p != '\0') {
            auto [end, ec] = std::from_chars(p, p + std::strlen(p), parsed, 10);
            if (ec == std::errc{} && parsed > 0 && parsed <= 200000000ULL) {
                hintSp = static_cast<uint32_t>(parsed);
            }
        }
    }

    size_t stableCnt = 0;
    size_t volatileCnt = 0;
    std::vector<uint8_t> neighBuf(0x1800, 0);
    for (size_t i = 0; i < count; ++i) {
        const auto& cand = m_scanner.candidates[i];
        auto& prof = m_wizard.candidateProfiles[i];
        const auto dispType = (m_scanner.valueTypeIdx == 2 || m_scanner.valueTypeIdx == 5)
            ? cand.detectedType
            : M2BotLogic::ComboIndexToScanValueType(m_scanner.valueTypeIdx);
        const int hpType = M2BotLogic::ScanValueTypeToHpEncoding(dispType);
        uint8_t vb[16]{};
        size_t valBytes = 0;
        uint32_t liveVal = 0;
        const bool okRead =
            ReadHpBytesFromMemory(memory, cand.address, hpType, vb, valBytes) &&
            M2BotLogic::DecodeHpFromBytes(vb, valBytes, hpType, liveVal) &&
            liveVal <= 200000000U;

        if (!okRead) {
            prof.probed = true;
            prof.readable = false;
            prof.selfVolatile = true;
            ++volatileCnt;
            continue;
        }

        const bool suddenCrashToTiny =
            (cand.rawUInt32 >= 200u &&
             (liveVal == 0u || liveVal < (cand.rawUInt32 / 20u) ||
              M2BotLogic::IsWildHpStepJump(cand.rawUInt32, liveVal)));
        if (suddenCrashToTiny) {
            prof.selfVolatile = true;
        }
        if (prof.probed && prof.readable && liveVal != prof.liveVal) {
            if (M2BotLogic::IsWildHpStepJump(prof.liveVal, liveVal)) {
                prof.selfVolatile = true;
            } else if (m_wizard.profRound <= 8) {
                // Ilk 1.5 saniye icinde asiri sik ziplayan UI/paket kopyalarini yakala
                // (Gerçek sabit HP'de hasar alınmıyorsa 0 oynama, alınıyorsa da 1-2 kez oynar)
                prof.analyticScore -= 25;
            }
        }

        if (!prof.probed || (m_wizard.profRound % 5) == 1) {
            const uint64_t backSpan = std::min<uint64_t>(cand.address, 0xC00ULL);
            const uint64_t bufBase = cand.address - backSpan;
            uint64_t evalBase = bufBase;
            size_t evalLen = neighBuf.size();
            bool haveNeighborhood = memory.ReadBytes(bufBase, neighBuf.data(), neighBuf.size());
            if (!haveNeighborhood) {
                const uint64_t candPage = cand.address & ~0xFFFULL;
                const uint64_t prevPage = (candPage >= 0x1000ULL) ? (candPage - 0x1000ULL) : 0ULL;
                uint8_t pageTmp[4096]{};
                std::fill(neighBuf.begin(), neighBuf.end(), 0);
                // Once adayin kendi 4KB sayfasini oku; sinir disi sayfa varsa bitisik okunabilir araligi kullan
                if (memory.ReadBytes(candPage, pageTmp, sizeof(pageTmp))) {
                    const uint64_t candEnd = candPage + 0x1000ULL;
                    uint64_t sliceStart = candPage;
                    uint64_t sliceEnd = candEnd;
                    if (prevPage != 0 && prevPage >= bufBase &&
                        memory.ReadBytes(prevPage, neighBuf.data(), 4096)) {
                        std::memcpy(neighBuf.data() + 4096, pageTmp, std::min<size_t>(4096, neighBuf.size() - 4096));
                        sliceStart = prevPage;
                        sliceEnd = std::min(candEnd, prevPage + neighBuf.size());
                    } else {
                        std::memcpy(neighBuf.data(), pageTmp, 4096);
                        sliceStart = candPage;
                        sliceEnd = candEnd;
                        if (4096 + 4096 <= neighBuf.size() &&
                            memory.ReadBytes(candEnd, neighBuf.data() + 4096, 4096)) {
                            sliceEnd = candEnd + 4096;
                        }
                    }
                    evalBase = sliceStart;
                    evalLen = static_cast<size_t>(sliceEnd - sliceStart);
                    haveNeighborhood = (cand.address >= evalBase && cand.address + valBytes <= evalBase + evalLen);
                }
            }

            if (haveNeighborhood) {
                const bool prevVol = prof.selfVolatile;
                prof = M2BotLogic::ScoreValueCandidateNeighborhood(
                    cand.address,
                    liveVal,
                    hpType,
                    evalBase,
                    neighBuf.data(),
                    evalLen,
                    hintMaxHp,
                    hintSp,
                    prevVol,
                    cand.isModuleStatic);
            } else {
                prof.probed = true;
                prof.readable = true;
                prof.liveVal = liveVal;
                if (prof.selfVolatile) {
                    prof.analyticScore -= 300;
                }
            }
        } else {
            prof.liveVal = liveVal;
        }

        if (prof.selfVolatile) {
            ++volatileCnt;
        } else {
            ++stableCnt;
        }
    }

    m_wizard.diagStableCands = stableCnt;
    m_wizard.diagVolatileRejected = volatileCnt;
    if (m_wizard.diagValueSummary.empty() || m_wizard.profRound <= 2) {
        char dv[160]{};
        std::snprintf(
            dv,
            sizeof(dv),
            "Aday: %zu | Sabit: %zu | Oynak elenen: %zu",
            count,
            stableCnt,
            volatileCnt);
        m_wizard.diagValueSummary = dv;
    }
}

void GameAutomationEngine::RunImmediateAutoStructAnalysis(const MemoryManager& memory) {
    if (m_playerBaseAddress == 0) {
        return;
    }
    std::vector<uint8_t> buf(0x4000, 0);
    bool anyRead = memory.ReadBytes(m_playerBaseAddress, buf.data(), buf.size());
    if (!anyRead) {
        constexpr size_t kPage = 4096;
        for (size_t off = 0; off < buf.size(); off += kPage) {
            if (memory.ReadBytes(m_playerBaseAddress + off, buf.data() + off, kPage)) {
                anyRead = true;
            }
        }
    }
    if (!anyRead) {
        return;
    }

    uint32_t curHp = 0;
    const size_t valBytes = M2BotLogic::HpEncodingByteSize(m_offsets.hpValueType);
    if (m_offsets.offHP < buf.size() && m_offsets.offHP + valBytes <= buf.size()) {
        M2BotLogic::DecodeHpFromBytes(buf.data() + m_offsets.offHP, valBytes, m_offsets.hpValueType, curHp);
    }
    if (curHp == 0) {
        curHp = m_telemetry.hpValid ? m_telemetry.currentHP : m_wizard.hpProbeLiveVal;
    }
    const auto hints = M2BotLogic::DetectAutoStructHintsInBuffer(
        buf.data(),
        buf.size(),
        m_offsets.offHP,
        m_offsets.hpValueType,
        curHp,
        m_wizard.userMaxHpHint,
        m_wizard.userSpHint);

    bool changed = false;
    if (m_offsets.offMaxHP == 0 && hints.foundMaxHp) {
        m_offsets.offMaxHP = hints.offMaxHP;
        changed = true;
        AddLog("Otomatik OffMaxHP bulundu: " + Metin2::FormatHex(m_offsets.offMaxHP));
    }
    if (m_offsets.offMP == 0 && hints.foundSP) {
        m_offsets.offMP = hints.offMP;
        if (hints.offMaxMP != 0) {
            m_offsets.offMaxMP = hints.offMaxMP;
        }
        changed = true;
        AddLog("Otomatik OffMP (SP) bulundu: " + Metin2::FormatHex(m_offsets.offMP));
    }
    if (m_offsets.offPosX == 0 && m_offsets.coordBase == 0 && hints.foundXY) {
        m_offsets.offPosX = hints.offPosX;
        m_offsets.offPosY = hints.offPosY;
        changed = true;
        AddLog("Otomatik X/Y koordinat ofsetleri bulundu: +" +
               Metin2::FormatHex(m_offsets.offPosX) + " / +" + Metin2::FormatHex(m_offsets.offPosY));
    }
    if (changed) {
        SyncOffsetBuffersFromConfig();
    }
    m_wizard.diagStructSummary =
        "HP: " + (curHp > 0 ? std::to_string(curHp) : std::string("?")) +
        " | MaxHP: " + (m_offsets.offMaxHP != 0 ? Metin2::FormatHex(m_offsets.offMaxHP) : std::string("-")) +
        " | SP: " + (m_offsets.offMP != 0 ? Metin2::FormatHex(m_offsets.offMP) : std::string("-")) +
        " | X/Y: " + (m_offsets.HasCoordOffsets()
            ? (Metin2::FormatHex(m_offsets.offPosX) + "/" + Metin2::FormatHex(m_offsets.offPosY))
            : std::string("1 adım yürüyün"));
}

void GameAutomationEngine::StartAutonomousWalkDiscovery(const MemoryManager& memory) {
    if (!memory.IsAttached()) {
        m_coordScan.statusMessage = "Konum taraması için önce oyuna bağlanın.";
        return;
    }
    StartCoordPairFirstScan(memory);
    if (!m_coordScan.scanning) {
        return;
    }
    m_coordScan.autoWalkActive = true;
    m_coordScan.autoWalkStage = 1;
    m_coordScan.autoWalkStageStartMs = 0;
    m_wizard.diagStageSummary = "Otonom X/Y Kurtarma: Harita koordinatları taranıyor...";
    AddLog("Otonom X/Y -> LocalPlayer/CoordBase kurtarma başlatıldı.");
}

void GameAutomationEngine::StepAutonomousOrchestration(const MemoryManager& memory, uint64_t nowMs) {
    // 1. Otonom Yuruyerek X/Y Kurtarma hatti
    if (m_coordScan.autoWalkActive) {
        if (m_coordScan.scanning || m_ptrScanner.scanning) {
            return;
        }
        if (m_coordScan.autoWalkStage == 1) {
            if (m_coordScan.candidates.empty()) {
                m_coordScan.autoWalkActive = false;
                m_coordScan.autoWalkStage = 0;
                m_coordScan.statusMessage = "Bellekte harita X/Y koordinatı bulunamadı.";
                return;
            }
            if (m_coordScan.autoWalkStageStartMs == 0) {
                m_coordScan.autoWalkStageStartMs = nowMs;
            }
            const uint64_t elapsed = (nowMs >= m_coordScan.autoWalkStageStartMs) ? (nowMs - m_coordScan.autoWalkStageStartMs) : 0;
            if (elapsed < 4000ULL) {
                char wMsg[160]{};
                std::snprintf(
                    wMsg,
                    sizeof(wMsg),
                    "Otonom X/Y (1/3): Şimdi oyunda 2-3 adım YÜRÜYÜN! (%.1f sn kaldı)",
                    static_cast<double>(4000ULL - elapsed) / 1000.0);
                m_coordScan.statusMessage = wMsg;
                m_wizard.diagStageSummary = wMsg;
                return;
            }
            m_coordScan.autoWalkStage = 2;
            m_coordScan.autoWalkStageStartMs = 0;
            StartCoordPairNarrowScan();
            return;
        }
        if (m_coordScan.autoWalkStage == 2) {
            if (m_coordScan.candidates.empty()) {
                m_coordScan.autoWalkActive = false;
                m_coordScan.autoWalkStage = 0;
                m_coordScan.statusMessage = "Yürüyen X/Y adayı kalmadı (oyunda karakter yürümemiş olabilir). Tekrar deneyin.";
                m_wizard.diagStageSummary = m_coordScan.statusMessage;
                return;
            }
            if (m_coordScan.autoWalkStageStartMs == 0) {
                m_coordScan.autoWalkStageStartMs = nowMs;
            }
            const uint64_t elapsed = (nowMs >= m_coordScan.autoWalkStageStartMs) ? (nowMs - m_coordScan.autoWalkStageStartMs) : 0;
            if (elapsed < 1500ULL) {
                char sMsg[160]{};
                std::snprintf(
                    sMsg,
                    sizeof(sMsg),
                    "Otonom X/Y (2/3): Şimdi 1.5 sn SABİT DURUN! Oynaklar eleniyor (%.1f sn)",
                    static_cast<double>(1500ULL - elapsed) / 1000.0);
                m_coordScan.statusMessage = sMsg;
                m_wizard.diagStageSummary = sMsg;
                return;
            }
            m_coordScan.autoWalkStage = 3;
            m_coordScan.autoWalkStageStartMs = 0;
            StartCoordPairStaticFilter();
            return;
        }
        if (m_coordScan.autoWalkStage == 3) {
            if (m_coordScan.candidates.empty()) {
                m_coordScan.autoWalkActive = false;
                m_coordScan.autoWalkStage = 0;
                m_coordScan.statusMessage = "Sabit X/Y adayı kalmadı - tekrar deneyin.";
                m_wizard.diagStageSummary = m_coordScan.statusMessage;
                return;
            }
            std::vector<PointerTargetSpec> xyTargets;
            const size_t lim = std::min<size_t>(m_coordScan.candidates.size(), 24);
            xyTargets.reserve(lim);
            for (size_t i = 0; i < lim; ++i) {
                PointerTargetSpec spec{};
                spec.address = m_coordScan.candidates[i].address;
                spec.valueType = 1;
                spec.analyticScore = m_coordScan.candidates[i].isStatic ? 500 : 100;
                spec.coordPairGap = m_coordScan.candidates[i].pairGap;
                xyTargets.push_back(spec);
            }
            m_coordScan.autoWalkStage = 4;
            m_wizard.diagStageSummary = "Otonom X/Y (3/3): En iyi " + std::to_string(xyTargets.size()) +
                                        " konum adresi için toplu pointer taraması çalışıyor...";
            StartMultiPointerScan(memory, std::move(xyTargets), 2);
            return;
        }
        if (m_coordScan.autoWalkStage == 4) {
            m_coordScan.autoWalkActive = false;
            m_coordScan.autoWalkStage = 0;
            const M2BotLogic::PointerChainCandidate* best = nullptr;
            for (const auto& r : m_ptrScanner.results) {
                if (r.verified && r.baseStable && r.valueStable && r.structOffset > 0) {
                    best = &r;
                    break;
                }
            }
            if (!best && !m_ptrScanner.results.empty()) {
                for (const auto& r : m_ptrScanner.results) {
                    if (r.verified && r.structOffset > 0) {
                        best = &r;
                        break;
                    }
                }
            }
            if (best) {
                ApplyPointerChainAsCoordBase(memory, *best);
                // Eger henuz LocalPlayer yoksa veya HP adresi seciliyse CoordBase icini de incele
                if (m_offsets.localPlayer == 0 && m_coordBaseAddress != 0) {
                    m_inspector.baseAddress = m_coordBaseAddress;
                    CopyStringToBuffer(Metin2::FormatHex(m_coordBaseAddress), m_inspector.baseAddressInput, sizeof(m_inspector.baseAddressInput));
                    RefreshStructInspector(memory, nowMs, true);
                    CaptureStructSnapshot(memory);
                }
                if (m_offsets.HasCoordOffsets() && m_offsets.entityListBase == 0 && !m_elFinder.scanning) {
                    m_wizard.autoEntityQueued = true;
                    StartEntityListScan(memory);
                }
                m_coordScan.statusMessage = "Otonom X/Y TAMAM! CoordBase + X/Y atandı.";
                m_wizard.diagStageSummary = "Otonom X/Y TAMAM! [SABİT] CoordBase atandı ve EntityList taranıyor.";
            } else {
                m_coordScan.statusMessage = "X/Y için sabit pointer bulunamadı (Derinlik 4-5 veya farklı yürüyüş deneyin).";
                m_wizard.diagStageSummary = m_coordScan.statusMessage;
            }
            return;
        }
    }

    // 2. LocalPlayer atandiktan sonra otomatik yapi/MaxHP/XY/EntityList tamamlama
    if (m_wizard.autoStructProbeActive) {
        if (m_wizard.autoStructStartMs == 0) {
            m_wizard.autoStructStartMs = nowMs;
            m_wizard.autoStructLastProbeMs = 0;
        }
        const uint64_t elapsed = (nowMs >= m_wizard.autoStructStartMs) ? (nowMs - m_wizard.autoStructStartMs) : 0;

        if (m_wizard.autoStructLastProbeMs == 0 || nowMs < m_wizard.autoStructLastProbeMs ||
            (nowMs - m_wizard.autoStructLastProbeMs) >= 350ULL) {
            m_wizard.autoStructLastProbeMs = nowMs;
            RefreshStructInspector(memory, nowMs, true);
            if (m_inspector.hasSnapshot && !m_inspector.rows.empty()) {
                uint32_t liveHp = 0;
                size_t hpBytes = 0;
                uint8_t hb[16]{};
                if (m_playerBaseAddress != 0 &&
                    ReadHpBytesFromMemory(memory, m_playerBaseAddress + m_offsets.offHP, m_offsets.hpValueType, hb, hpBytes)) {
                    M2BotLogic::DecodeHpFromBytes(hb, hpBytes, m_offsets.hpValueType, liveHp);
                }
                if (liveHp == 0 && m_telemetry.hpValid) {
                    liveHp = m_telemetry.currentHP;
                }
                m_inspector.suggestion = M2BotLogic::DetectPlayerStructFields(
                    m_inspector.rows, m_offsets.offHP, liveHp);
                M2BotLogic::DetectPlayerSpFields(
                    m_inspector.rows,
                    m_offsets.offHP,
                    m_offsets.offMaxHP,
                    m_offsets.offPosX,
                    m_offsets.offPosY,
                    m_offsets.offVID,
                    m_inspector.suggestion);
            }

            bool updated = false;
            if (m_offsets.offPosX == 0 && m_offsets.coordBase == 0 && m_inspector.suggestion.foundXY) {
                m_offsets.offPosX = m_inspector.suggestion.offPosX;
                m_offsets.offPosY = m_inspector.suggestion.offPosY;
                updated = true;
                AddLog("Yapı içinde hareket eden X/Y otomatik kilitlendi!");
            }
            if (m_offsets.offMaxHP == 0 && m_inspector.suggestion.foundMaxHp) {
                const uint32_t maxRef = (m_wizard.userMaxHpHint > 0)
                    ? m_wizard.userMaxHpHint
                    : ((m_wizard.autoInitialTargetU32 > 0)
                        ? (m_wizard.autoInitialTargetU32 + std::max<uint32_t>(m_wizard.autoInitialTargetU32 / 2u, 300u))
                        : 5000000u);
                if (m_inspector.suggestion.sampleMaxHp <= maxRef) {
                    m_offsets.offMaxHP = m_inspector.suggestion.offMaxHP;
                    updated = true;
                    AddLog("Yapı içinde OffMaxHP otomatik kilitlendi!");
                }
            }
            // Kullanici SP degeri girmeden arka planda rastgele dusen alanlari OffMP diye otomatik atama (15903 gibi yanlis SP'yi onle)
            if (m_offsets.offMP == 0 && m_inspector.suggestion.foundSP && m_wizard.userSpHint > 0) {
                const uint32_t spSample = m_inspector.suggestion.sampleMP;
                if (spSample >= std::max<uint32_t>(10u, m_wizard.userSpHint / 4u) &&
                    spSample <= m_wizard.userSpHint + 50u) {
                    m_offsets.offMP = m_inspector.suggestion.offMP;
                    if (m_inspector.suggestion.offMaxMP != 0) {
                        m_offsets.offMaxMP = m_inspector.suggestion.offMaxMP;
                    }
                    updated = true;
                    AddLog("Yapı içinde OffMP/OffMaxMP otomatik kilitlendi!");
                }
            }
            if (updated) {
                SyncOffsetBuffersFromConfig();
                m_wizard.diagStructSummary =
                    "MaxHP: " + (m_offsets.offMaxHP != 0 ? Metin2::FormatHex(m_offsets.offMaxHP) : std::string("-")) +
                    " | SP: " + (m_offsets.offMP != 0 ? Metin2::FormatHex(m_offsets.offMP) : std::string("-")) +
                    " | X/Y: " + (m_offsets.HasCoordOffsets()
                        ? (Metin2::FormatHex(m_offsets.offPosX) + "/" + Metin2::FormatHex(m_offsets.offPosY))
                        : std::string("-"));
            }

            if (m_offsets.HasCoordOffsets() && m_offsets.entityListBase == 0 &&
                !m_elFinder.scanning && !m_wizard.autoEntityQueued) {
                m_wizard.autoEntityQueued = true;
                StartEntityListScan(memory);
            }
            if (m_wizard.autoEntityQueued && !m_elFinder.scanning && m_offsets.entityListBase == 0 &&
                !m_elFinder.results.empty()) {
                for (const auto& el : m_elFinder.results) {
                    if (el.containsPlayer || el.validEntityCount >= 2) {
                        m_offsets.entityListBase = el.moduleRva;
                        m_offsets.entityListModule.clear();
                        m_offsets.entityListChain = el.chainOffsets;
                        SyncOffsetBuffersFromConfig();
                        AddLog("Otomatik EntityListBase kilitlendi: " + Metin2::FormatHex(el.moduleRva));
                        break;
                    }
                }
                m_wizard.autoEntityQueued = false;
            }
        }

        if (elapsed >= 12000ULL ||
            (m_offsets.HasHpOffsets() && m_offsets.HasCoordOffsets() && m_offsets.entityListBase != 0)) {
            m_wizard.autoStructProbeActive = false;
        }
    }
}


bool GameAutomationEngine::ParseScannerTargetValue(uint32_t& outU32,
                                                     float& outF32,
                                                     M2BotLogic::ScanValueType* outEffectiveType,
                                                     bool* outHasInt) const {
    std::string trimmed = Metin2::TrimCopy(m_scanner.valueInput);
    if (trimmed.empty()) {
        return false;
    }
    if (trimmed.find(',') != std::string::npos) {
        std::string noCommas;
        noCommas.reserve(trimmed.size());
        for (char ch : trimmed) {
            if (ch != ',') {
                noCommas.push_back(ch);
            }
        }
        trimmed = std::move(noCommas);
    }

    const M2BotLogic::ScanValueType chosenType =
        M2BotLogic::ComboIndexToScanValueType(m_scanner.valueTypeIdx);
    const bool acceptsInt =
        (chosenType == M2BotLogic::ScanValueType::UInt32 ||
         chosenType == M2BotLogic::ScanValueType::UInt16 ||
         chosenType == M2BotLogic::ScanValueType::AsciiText ||
         chosenType == M2BotLogic::ScanValueType::AutoAll ||
         chosenType == M2BotLogic::ScanValueType::AutoIntAndFloat);

    if (acceptsInt) {
        uint64_t val = 0;
        bool parsedInt = false;
        if (trimmed.size() >= 2 && trimmed[0] == '0' && (trimmed[1] == 'x' || trimmed[1] == 'X')) {
            parsedInt = (chosenType != M2BotLogic::ScanValueType::AsciiText) &&
                        Metin2::ParseHexUint64(trimmed, val) && val <= 0xFFFFFFFFULL;
            if (!parsedInt && chosenType != M2BotLogic::ScanValueType::UInt32) {
                return false;
            }
        } else {
            const char* begin = trimmed.data();
            const char* end = trimmed.data() + trimmed.size();
            auto [ptr, ec] = std::from_chars(begin, end, val, 10);
            parsedInt = (ec == std::errc{} && ptr == end && val <= 0xFFFFFFFFULL);
        }

        if (chosenType == M2BotLogic::ScanValueType::UInt16 && val > 65535ULL) {
            parsedInt = false;
        }
        if (chosenType == M2BotLogic::ScanValueType::AsciiText && val > 200000000ULL) {
            parsedInt = false;
        }

        if (parsedInt) {
            outU32 = static_cast<uint32_t>(val);
            outF32 = static_cast<float>(outU32);
            if (outEffectiveType) {
                *outEffectiveType = chosenType;
            }
            if (outHasInt) {
                *outHasInt = true;
            }
            return true;
        }
        if (chosenType == M2BotLogic::ScanValueType::UInt32 ||
            chosenType == M2BotLogic::ScanValueType::UInt16 ||
            chosenType == M2BotLogic::ScanValueType::AsciiText) {
            return false;
        }
    }

    char* endPtr = nullptr;
    const float parsed = std::strtof(trimmed.c_str(), &endPtr);
    if (endPtr == trimmed.c_str() || *endPtr != '\0' || !std::isfinite(parsed)) {
        return false;
    }
    outF32 = parsed;
    outU32 = 0;
    if (outEffectiveType) {
        *outEffectiveType = chosenType;
    }
    if (outHasInt) {
        *outHasInt = false;
    }
    return true;
}

void GameAutomationEngine::StartFirstScan(const MemoryManager& memory) {
    if (!memory.IsAttached()) {
        m_scanner.statusMessage = "Tarama için önce oyuna bağlanın.";
        return;
    }

    uint32_t u32 = 0;
    float f32 = 0.0f;
    bool hasInt = true;
    M2BotLogic::ScanValueType effectiveType = M2BotLogic::ComboIndexToScanValueType(m_scanner.valueTypeIdx);
    if (!ParseScannerTargetValue(u32, f32, &effectiveType, &hasInt)) {
        m_scanner.statusMessage = "Geçersiz arama değeri. Sayı veya 0xHex girin.";
        return;
    }

    m_scanner.regions = memory.QueryReadableRegions(m_scanner.writableOnly);
    if (m_scanner.regions.empty()) {
        m_scanner.statusMessage = "Okunabilir bellek bölgesi bulunamadı.";
        return;
    }

    m_scanner.totalBytesToScan = 0;
    for (const auto& reg : m_scanner.regions) {
        m_scanner.totalBytesToScan += reg.size;
    }

    m_scanner.ReleaseUnknownSnapshot();
    m_wizard.ReleaseAutoTracks();
    m_wizard.autoRanked.clear();
    m_wizard.autoBackupCandidates.clear();
    m_wizard.autoPipelineActive = false;
    m_wizard.autoBatchPtrMode = false;
    m_wizard.profCandidateCountSnapshot = 0;
    m_wizard.profRound = 0;
    m_wizard.candidateProfiles.clear();
    m_wizard.autoMaxHpAddress = 0;
    m_wizard.autoInitialTargetU32 = 0;
    m_wizard.autoDiscoveryKind = 0;
    m_wizard.autoMaxRawChainsSeen = 0;
    m_wizard.hasFallbackChain = false;
    m_wizard.fallbackChain = {};
    m_wizard.fallbackHpAddress = 0;
    m_wizard.fallbackMaxHpAddress = 0;
    m_wizard.fallbackHpValueType = 0;
    m_scanner.autoHpMode = false;
    m_scanner.fastAlignedManual = false;
    m_scanner.cameFromUnknownScan = false;
    m_scanner.encryptedScanMode = false;
    m_scanner.lastNarrowEmpty = false;
    m_scanner.targetHasInt = hasInt;
    m_scanner.targetU32 = u32;
    m_scanner.targetF32 = f32;
    m_scanner.initialTargetU32 = hasInt ? u32 : 0u;
    m_scanner.initialTargetF32 = f32;
    CopyStringToBuffer(m_scanner.valueInput, m_scanner.initialTargetInput, sizeof(m_scanner.initialTargetInput));
    m_scanner.activeScanType = effectiveType;
    m_scanner.candidates.clear();
    m_scanner.nextCandidates.clear();
    m_scanner.ClearUndoHistory();
    m_scanner.ClearCandidateLiveStats();
    m_scanner.regionIdx = 0;
    m_scanner.regionOffset = 0;
    m_scanner.bytesScanned = 0;
    m_scanner.scanStepStartMs = GetTickCount64();
    m_scanner.prevCandidateCount = 0;
    m_scanner.phase = ScannerState::ScanPhase::ExactFirst;
    m_scanner.hasScannedOnce = false;
    m_scanner.scanning = true;
    m_scanner.statusMessage = "İlk değer taraması başlatıldı...";
    {
        char logBuf[256]{};
        std::snprintf(logBuf, sizeof(logBuf),
                      "[TARAMA BAŞLADI] Hedef='%s' (U32=%u, F32=%.3f) | Tip=%s | Yazılabilir=%s | Hızasız1B2B=%s | Bölge=%zu (%.1f MB)",
                      m_scanner.valueInput,
                      u32,
                      f32,
                      ScanValueTypeLabel(effectiveType),
                      m_scanner.writableOnly ? "Evet" : "Hayır",
                      m_wizard.allowUnalignedScan ? "Evet" : "Hayır",
                      m_scanner.regions.size(),
                      static_cast<double>(m_scanner.totalBytesToScan) / (1024.0 * 1024.0));
        AddLog(logBuf);
    }
}

void GameAutomationEngine::StartAutoHpDiscovery(const MemoryManager& memory) {
    StartFirstScan(memory);
    if (!m_scanner.scanning) {
        return;
    }
    std::erase_if(m_scanner.regions, [&](const MemoryRegion& reg) {
        return memory.IsAddressInSystemModule(reg.baseAddress);
    });
    m_scanner.totalBytesToScan = 0;
    for (const auto& reg : m_scanner.regions) {
        m_scanner.totalBytesToScan += reg.size;
    }
    auto parseOptionalUint = [](const char* buf) -> uint32_t {
        if (!buf) return 0;
        const std::string t = Metin2::TrimCopy(buf);
        if (t.empty()) return 0;
        uint64_t val = 0;
        auto [end, ec] = std::from_chars(t.data(), t.data() + t.size(), val, 10);
        if (ec == std::errc{} && end == t.data() + t.size() && val > 0 && val <= 200000000ULL) {
            return static_cast<uint32_t>(val);
        }
        return 0;
    };
    m_wizard.userMaxHpHint = parseOptionalUint(m_wizard.maxHpInput);
    m_wizard.userSpHint = parseOptionalUint(m_wizard.optionalSpInput);
    m_wizard.autoLiveHpInput[0] = '\0';
    m_wizard.autoLiveDroppedCount = 0;
    m_wizard.autoBatchPtrMode = false;
    m_wizard.autoStructProbeActive = false;
    m_wizard.autoEntityQueued = false;
    m_wizard.diagTotalExactMatches = 0;
    m_wizard.diagStableCands = 0;
    m_wizard.diagVolatileRejected = 0;
    m_wizard.diagStageSummary = "Aşama 1/4: Bellek taranıyor...";
    m_wizard.diagPointerSummary.clear();
    m_wizard.diagStructSummary.clear();

    m_scanner.autoHpMode = true;
    m_wizard.autoDiscoveryKind = 0;
    m_wizard.autoInitialTargetU32 = m_scanner.targetHasInt
        ? m_scanner.targetU32
        : static_cast<uint32_t>(std::max<long long>(0LL, std::llround(m_scanner.targetF32)));
    m_scanner.statusMessage = "Aşama 1/4: HP bellekte aranıyor (ŞİMDİ HASAR ALMAYIN)...";
    AddLog("Tek atış analitik HP + LocalPlayer keşfi başlatıldı.");
}

void GameAutomationEngine::StartAutoSpDiscovery(const MemoryManager& memory) {
    CopyStringToBuffer(m_wizard.spValueInput, m_scanner.valueInput, sizeof(m_scanner.valueInput));
    StartFirstScan(memory);
    if (!m_scanner.scanning) {
        return;
    }
    std::erase_if(m_scanner.regions, [&](const MemoryRegion& reg) {
        return memory.IsAddressInSystemModule(reg.baseAddress);
    });
    m_scanner.totalBytesToScan = 0;
    for (const auto& reg : m_scanner.regions) {
        m_scanner.totalBytesToScan += reg.size;
    }
    m_wizard.userMaxHpHint = 0;
    m_wizard.userSpHint = 0;
    m_wizard.autoLiveHpInput[0] = '\0';
    m_wizard.autoLiveDroppedCount = 0;
    m_wizard.autoBatchPtrMode = false;
    m_scanner.autoHpMode = true;
    m_wizard.autoDiscoveryKind = 1;
    m_wizard.autoInitialTargetU32 = m_scanner.targetHasInt
        ? m_scanner.targetU32
        : static_cast<uint32_t>(std::max<long long>(0LL, std::llround(m_scanner.targetF32)));
    m_scanner.statusMessage = "Otomatik SP keşfi (1/3): İlk SP değeri bellekte aranıyor...";
    AddLog("Otomatik SP + ManaBase keşfi başlatıldı.");
}

void GameAutomationEngine::CommitAutoHpDiscovery(const MemoryManager& memory) {
    const bool isSp = (m_wizard.autoDiscoveryKind == 1);
    if (m_wizard.autoRanked.empty() && !m_wizard.autoTracks.empty()) {
        m_wizard.autoRanked = M2BotLogic::RankAutoHpTracks(m_wizard.autoTracks, 24);
    }
    if (m_wizard.autoRanked.empty()) {
        m_scanner.statusMessage = isSp
            ? "Henüz düşen SP adayı görülmedi; oyunda 1-2 skill basıp SP harcayın."
            : "Henüz hareket eden HP adayı görülmedi; oyunda 1-2 hasar alın.";
        return;
    }

    auto isCandidateLiveSane = [&](const M2BotLogic::AutoHpScoredCandidate& item) -> bool {
        if (memory.IsAddressInSystemModule(item.track.address)) {
            return false;
        }
        const int enc = M2BotLogic::ScanValueTypeToHpEncoding(item.track.detectedType);
        uint8_t buf[16]{};
        size_t valBytes = 0;
        uint32_t liveVal = 0;
        if (!ReadHpBytesFromMemory(memory, item.track.address, enc, buf, valBytes) ||
            !M2BotLogic::DecodeHpFromBytes(buf, valBytes, enc, liveVal)) {
            return false;
        }
        const uint32_t minAllowed = (m_wizard.autoInitialTargetU32 >= 200u)
            ? std::max<uint32_t>(5u, m_wizard.autoInitialTargetU32 / 20u)
            : 1u;
        const uint32_t maxAllowed = (m_wizard.autoInitialTargetU32 > 0)
            ? std::max<uint32_t>(m_wizard.autoInitialTargetU32 * 2u + 1000u, 5000u)
            : 20000000u;
        return liveVal >= minAllowed && liveVal <= maxAllowed;
    };

    std::vector<M2BotLogic::AutoHpScoredCandidate> liveRanked;
    liveRanked.reserve(m_wizard.autoRanked.size());
    for (const auto& item : m_wizard.autoRanked) {
        if (isCandidateLiveSane(item)) {
            liveRanked.push_back(item);
        }
    }
    if (!liveRanked.empty()) {
        // 32-bit/Float adaylarini her zaman 16-bit (UInt16) adaylarin onune al
        std::stable_partition(
            liveRanked.begin(),
            liveRanked.end(),
            [](const M2BotLogic::AutoHpScoredCandidate& a) {
                return a.track.detectedType != M2BotLogic::ScanValueType::UInt16;
            });
        m_wizard.autoRanked = std::move(liveRanked);
    }

    m_wizard.autoBackupCandidates.clear();
    for (const auto& item : m_wizard.autoRanked) {
        if (M2BotLogic::ShouldAutoLockHpCandidate(item) && m_wizard.autoBackupCandidates.size() < 16) {
            m_wizard.autoBackupCandidates.push_back(item);
        }
    }
    for (const auto& item : m_wizard.autoRanked) {
        if (m_wizard.autoBackupCandidates.size() >= 16) {
            break;
        }
        bool alreadyAdded = false;
        for (const auto& ex : m_wizard.autoBackupCandidates) {
            if (ex.track.address == item.track.address) {
                alreadyAdded = true;
                break;
            }
        }
        if (!alreadyAdded) {
            m_wizard.autoBackupCandidates.push_back(item);
        }
    }

    // Sonuclari kullanici icin ilk tarama tablosunda da tut
    m_scanner.candidates.clear();
    for (const auto& item : m_wizard.autoRanked) {
        M2BotLogic::ScanCandidate cand{};
        cand.address = item.track.address;
        cand.rawUInt32 = item.track.lastU32;
        cand.rawFloat = item.track.lastF32;
        cand.rawDouble = item.track.lastF64;
        cand.isModuleStatic = item.track.isModuleStatic;
        cand.moduleRva = item.track.moduleRva;
        cand.detectedType = item.track.detectedType;
        m_scanner.candidates.push_back(cand);
    }

    m_wizard.ReleaseAutoTracks();
    m_scanner.scanning = false;
    m_scanner.phase = ScannerState::ScanPhase::Idle;
    m_scanner.autoHpMode = false;
    m_scanner.hasScannedOnce = true;

    const auto& chosen = m_wizard.autoBackupCandidates[0];
    if (!isSp) {
        m_wizard.selectedHpAddress = chosen.track.address;
        m_offsets.hpValueType = M2BotLogic::ScanValueTypeToHpEncoding(chosen.track.detectedType);
        SyncOffsetBuffersFromConfig();
    }
    m_wizard.autoMaxHpAddress = chosen.siblingMaxHpAddress;
    m_wizard.autoPipelineActive = true;
    m_wizard.autoBatchPtrMode = true;
    m_wizard.autoCandidateIdx = 0;
    m_wizard.autoMaxRawChainsSeen = 0;
    m_wizard.hasFallbackChain = false;
    m_wizard.fallbackChain = {};
    m_wizard.fallbackHpAddress = 0;
    m_wizard.fallbackMaxHpAddress = 0;
    m_wizard.fallbackHpValueType = 0;

    // Tum guclu HP adaylarini (en fazla 16 adet) TEK SEFERDE toplu pointer taramasina ver
    std::vector<PointerTargetSpec> batchTargets;
    batchTargets.reserve(m_wizard.autoBackupCandidates.size());
    for (const auto& item : m_wizard.autoBackupCandidates) {
        PointerTargetSpec spec{};
        spec.address = item.track.address;
        spec.valueType = M2BotLogic::ScanValueTypeToHpEncoding(item.track.detectedType);
        spec.siblingMaxHpAddr = item.siblingMaxHpAddress;
        spec.analyticScore = item.score;
        batchTargets.push_back(spec);
    }

    char msg[192]{};
    std::snprintf(
        msg,
        sizeof(msg),
        isSp ? "%zu SP adayı için tek atış toplu pointer taraması başlatıldı..."
             : "Aşama 2/4: %zu güçlü HP adayı tek seferde pointer taramasından geçiriliyor (en iyi: 0x%llX | Skor %d)...",
        batchTargets.size(),
        static_cast<unsigned long long>(chosen.track.address),
        chosen.score);
    m_scanner.statusMessage = msg;
    m_wizard.diagStageSummary = msg;
    AddLog(msg);

    StartMultiPointerScan(memory, std::move(batchTargets), isSp ? 3 : 0);
}

void GameAutomationEngine::NarrowAutoWatchByNewValue(const MemoryManager& memory, bool useExactInput) {
    if (!memory.IsAttached() || m_wizard.autoTracks.empty()) {
        return;
    }

    bool hasInt = false;
    uint32_t newTargetU32 = 0;
    float newTargetF32 = 0.0f;
    if (useExactInput) {
        std::string cleaned;
        for (char c : std::string_view(m_wizard.autoLiveHpInput)) {
            if (c != ',' && !std::isspace(static_cast<unsigned char>(c))) {
                cleaned.push_back(c);
            }
        }
        if (cleaned.empty()) {
            m_scanner.statusMessage = "Önce hasar sonrası yeni HP değerini yazın (örn. 2650).";
            return;
        }
        uint64_t parsedU = 0;
        auto [uEnd, uEc] = std::from_chars(cleaned.data(), cleaned.data() + cleaned.size(), parsedU, 10);
        if (uEc == std::errc{} && uEnd == cleaned.data() + cleaned.size() && parsedU <= 0xFFFFFFFFULL) {
            hasInt = true;
            newTargetU32 = static_cast<uint32_t>(parsedU);
            newTargetF32 = static_cast<float>(newTargetU32);
        } else {
            char* fEnd = nullptr;
            const float fVal = std::strtof(cleaned.c_str(), &fEnd);
            if (fEnd == cleaned.c_str() || *fEnd != '\0' || !std::isfinite(fVal) || fVal < 0.0f) {
                m_scanner.statusMessage = "Geçersiz yeni HP değeri (sayı girin).";
                return;
            }
            hasInt = false;
            newTargetF32 = fVal;
        }
    }

    auto trackReadBytes = [](M2BotLogic::ScanValueType t) -> uint64_t {
        if (t == M2BotLogic::ScanValueType::AsciiText) return 16ULL;
        if (t == M2BotLogic::ScanValueType::Float64) return 8ULL;
        if (t == M2BotLogic::ScanValueType::UInt16) return 2ULL;
        return 4ULL;
    };

    // Tum adaylari canli tek turda oku (toplu 64KB bloklar halinde)
    size_t idx = 0;
    while (idx < m_wizard.autoTracks.size()) {
        if (m_wizard.autoTracks[idx].eliminated) {
            ++idx;
            continue;
        }
        const size_t groupStart = idx;
        const uint64_t readStart = m_wizard.autoTracks[groupStart].address;
        uint64_t readEnd = readStart + trackReadBytes(m_wizard.autoTracks[groupStart].detectedType);
        size_t groupEnd = groupStart + 1;
        while (groupEnd < m_wizard.autoTracks.size()) {
            const auto& next = m_wizard.autoTracks[groupEnd];
            const uint64_t itemEnd = next.address + trackReadBytes(next.detectedType);
            if (itemEnd <= readEnd) {
                ++groupEnd;
                continue;
            }
            if (next.address > readEnd && (next.address - readEnd) > 4096ULL) {
                break;
            }
            if ((itemEnd - readStart) > 65536ULL) {
                break;
            }
            readEnd = itemEnd;
            ++groupEnd;
        }
        const size_t batchLen = static_cast<size_t>(readEnd - readStart);
        m_scanner.chunkBuffer.resize(batchLen);
        if (memory.ReadBytes(readStart, m_scanner.chunkBuffer.data(), batchLen)) {
            for (size_t i = groupStart; i < groupEnd; ++i) {
                auto& tr = m_wizard.autoTracks[i];
                if (tr.eliminated) continue;
                const size_t needBytes = static_cast<size_t>(trackReadBytes(tr.detectedType));
                const size_t off = static_cast<size_t>(tr.address - readStart);
                if (tr.detectedType == M2BotLogic::ScanValueType::AsciiText) {
                    uint32_t u32 = 0;
                    if (off < batchLen &&
                        M2BotLogic::DecodeHpFromBytes(m_scanner.chunkBuffer.data() + off,
                                                      std::min<size_t>(16u, batchLen - off), 4, u32)) {
                        M2BotLogic::UpdateAutoHpTrackSample(tr, u32, static_cast<float>(u32), 0.0);
                    }
                } else if (off + needBytes <= batchLen) {
                    uint32_t u32 = 0;
                    float f32 = 0.0f;
                    double f64 = 0.0;
                    if (needBytes == 2u) {
                        uint16_t u16 = 0;
                        std::memcpy(&u16, m_scanner.chunkBuffer.data() + off, sizeof(u16));
                        u32 = u16;
                    } else {
                        std::memcpy(&u32, m_scanner.chunkBuffer.data() + off, sizeof(u32));
                        std::memcpy(&f32, m_scanner.chunkBuffer.data() + off, sizeof(f32));
                        if (needBytes == 8u) {
                            std::memcpy(&f64, m_scanner.chunkBuffer.data() + off, sizeof(f64));
                        }
                    }
                    M2BotLogic::UpdateAutoHpTrackSample(tr, u32, f32, f64);
                }
            }
        } else {
            for (size_t i = groupStart; i < groupEnd; ++i) {
                auto& tr = m_wizard.autoTracks[i];
                if (tr.eliminated) continue;
                if (tr.detectedType == M2BotLogic::ScanValueType::AsciiText) {
                    uint8_t abuf[16]{};
                    size_t aLen = 0;
                    uint32_t u32 = 0;
                    if (ReadHpBytesFromMemory(memory, tr.address, 4, abuf, aLen) &&
                        M2BotLogic::DecodeHpFromBytes(abuf, aLen, 4, u32)) {
                        M2BotLogic::UpdateAutoHpTrackSample(tr, u32, static_cast<float>(u32), 0.0);
                    }
                    continue;
                }
                uint64_t raw8 = 0;
                const size_t readSz = static_cast<size_t>(trackReadBytes(tr.detectedType));
                if (memory.ReadBytes(tr.address, &raw8, readSz)) {
                    uint32_t u32 = (readSz == 2u)
                        ? static_cast<uint32_t>(raw8 & 0xFFFFULL)
                        : static_cast<uint32_t>(raw8 & 0xFFFFFFFFULL);
                    float f32 = 0.0f;
                    double f64 = 0.0;
                    if (readSz >= 4u) std::memcpy(&f32, &raw8, sizeof(f32));
                    if (readSz == 8u) std::memcpy(&f64, &raw8, sizeof(f64));
                    M2BotLogic::UpdateAutoHpTrackSample(tr, u32, f32, f64);
                }
            }
        }
        idx = groupEnd;
    }

    if (useExactInput) {
        std::vector<M2BotLogic::AutoHpTrack> matched;
        for (const auto& tr : m_wizard.autoTracks) {
            if (tr.eliminated) continue;
            if (M2BotLogic::MatchesExactScanValue(
                    tr.detectedType,
                    tr.lastU32,
                    tr.lastF32,
                    newTargetU32,
                    newTargetF32,
                    0.99f,
                    nullptr,
                    tr.lastF64,
                    static_cast<uint16_t>(tr.lastU32 & 0xFFFFu),
                    true,
                    hasInt)) {
                matched.push_back(tr);
            }
        }
        if (matched.empty()) {
            m_scanner.statusMessage = "Yeni değer (" + std::string(m_wizard.autoLiveHpInput) + ") izlenen adreslerde eşleşmedi; değeri kontrol edin.";
            m_wizard.diagStageSummary = m_scanner.statusMessage;
            return;
        }
        m_wizard.autoTracks = std::move(matched);
        m_wizard.autoCursor = 0;
        if (m_wizard.autoTracks.size() <= 16u) {
            m_wizard.autoRanked.clear();
            for (const auto& tr : m_wizard.autoTracks) {
                M2BotLogic::AutoHpScoredCandidate sc{};
                sc.track = tr;
                sc.siblingMaxHpAddress = M2BotLogic::FindUnchangedSiblingMaxHp(m_wizard.autoTracks, tr, 128);
                sc.score = (tr.detectedType == M2BotLogic::ScanValueType::UInt16) ? 600 : 900;
                if (!tr.isModuleStatic) sc.score += 50;
                if ((tr.address & 0x3ULL) == 0ULL) sc.score += 100;
                m_wizard.autoRanked.push_back(sc);
            }
            std::sort(m_wizard.autoRanked.begin(), m_wizard.autoRanked.end(),
                      [](const auto& a, const auto& b) { return a.score > b.score; });
            CommitAutoHpDiscovery(memory);
            return;
        }
        char msg[160]{};
        std::snprintf(msg, sizeof(msg), "Yeni HP ile %zu aday kaldı! 1 hasar/yenilenme daha alınca anında kilitlenir.", m_wizard.autoTracks.size());
        m_scanner.statusMessage = msg;
        m_wizard.diagStageSummary = msg;
        return;
    }

    m_wizard.autoRanked = M2BotLogic::RankAutoHpTracks(m_wizard.autoTracks, 64);
    std::erase_if(m_wizard.autoRanked, [](const M2BotLogic::AutoHpScoredCandidate& a) {
        return a.track.decreaseCount == 0;
    });
    if (!m_wizard.autoRanked.empty()) {
        CommitAutoHpDiscovery(memory);
    } else {
        m_scanner.statusMessage = "Henüz düşen adres yakalanmadı; hasar alıp tekrar deneyin veya yeni HP yazın.";
    }
}

void GameAutomationEngine::CancelAutoHpDiscovery() {
    if (m_scanner.phase == ScannerState::ScanPhase::AutoWatch && !m_wizard.autoTracks.empty()) {
        m_scanner.candidates.clear();
        const size_t keep = std::min<size_t>(m_wizard.autoTracks.size(), 5000);
        for (size_t i = 0; i < keep; ++i) {
            const auto& t = m_wizard.autoTracks[i];
            if (t.eliminated) continue;
            M2BotLogic::ScanCandidate cand{};
            cand.address = t.address;
            cand.rawUInt32 = t.lastU32;
            cand.rawFloat = t.lastF32;
            cand.rawDouble = t.lastF64;
            cand.isModuleStatic = t.isModuleStatic;
            cand.moduleRva = t.moduleRva;
            cand.detectedType = t.detectedType;
            m_scanner.candidates.push_back(cand);
        }
    }
    m_wizard.ReleaseAutoTracks();
    m_wizard.autoLiveDroppedCount = 0;
    m_wizard.autoRanked.clear();
    m_wizard.autoBackupCandidates.clear();
    m_wizard.autoPipelineActive = false;
    m_wizard.autoBatchPtrMode = false;
    m_wizard.profCandidateCountSnapshot = 0;
    m_wizard.profRound = 0;
    m_wizard.candidateProfiles.clear();
    m_wizard.hasFallbackChain = false;
    m_scanner.scanning = false;
    m_scanner.autoHpMode = false;
    m_scanner.phase = ScannerState::ScanPhase::Idle;
    m_scanner.statusMessage = "Otomatik takip iptal edildi.";
}

void GameAutomationEngine::StartUnknownScan(const MemoryManager& memory) {
    if (!memory.IsAttached()) {
        m_scanner.statusMessage = "Tarama için önce oyuna bağlanın.";
        return;
    }

    m_scanner.regions = memory.QueryReadableRegions(true);
    std::erase_if(m_scanner.regions, [&](const MemoryRegion& reg) {
        return memory.IsAddressInSystemModule(reg.baseAddress);
    });
    if (m_scanner.regions.empty()) {
        m_scanner.regions = memory.QueryReadableRegions(true);
    }
    if (m_scanner.regions.empty()) {
        m_scanner.statusMessage = "Yazılabilir bellek bölgesi bulunamadı.";
        return;
    }

    m_scanner.ReleaseUnknownSnapshot();
    m_wizard.ReleaseStepWatch();
    m_scanner.candidates.clear();
    m_scanner.nextCandidates.clear();
    m_scanner.ClearUndoHistory();
    m_scanner.encryptedScanMode = false;
    m_scanner.lastNarrowEmpty = false;

    // Kucuk/orta heap bolgelerini ve oyun modullerini devasa (>64MB) doku/CEF tamponlarindan ONCE sirala
    auto regionTier = [&](const MemoryRegion& reg) noexcept -> int {
        if (memory.IsInsideAnyGameModule(reg.baseAddress, true)) return 0;
        if (reg.size <= 16ULL * 1024ULL * 1024ULL) return 1;
        if (reg.size <= 64ULL * 1024ULL * 1024ULL) return 2;
        return 3;
    };
    std::sort(m_scanner.regions.begin(), m_scanner.regions.end(),
              [&](const MemoryRegion& a, const MemoryRegion& b) {
                  const int ta = regionTier(a);
                  const int tb = regionTier(b);
                  if (ta != tb) return ta < tb;
                  return a.baseAddress < b.baseAddress;
              });

    m_scanner.totalBytesToScan = 0;
    for (const auto& reg : m_scanner.regions) {
        if (reg.size <= ScannerState::kMaxUnknownRegionBytes) {
            m_scanner.totalBytesToScan += reg.size;
        }
    }
    if (m_scanner.totalBytesToScan > ScannerState::kMaxUnknownSnapshotBytes) {
        m_scanner.totalBytesToScan = ScannerState::kMaxUnknownSnapshotBytes;
    }

    m_scanner.activeScanType = M2BotLogic::ComboIndexToScanValueType(m_scanner.valueTypeIdx);
    m_scanner.regionIdx = 0;
    m_scanner.regionOffset = 0;
    m_scanner.bytesScanned = 0;
    m_scanner.scanStepStartMs = GetTickCount64();
    m_scanner.prevCandidateCount = 0;
    m_scanner.phase = ScannerState::ScanPhase::UnknownCapture;
    m_scanner.hasScannedOnce = false;
    m_scanner.cameFromUnknownScan = true;
    m_wizard.autoStartStepWatchKind = -1;
    m_scanner.scanning = true;
    if (m_scanner.compareModeIdx == 0) {
        m_scanner.compareModeIdx = 4; // Azaldi (HP/koordinat daraltma icin pratik varsayilan)
    }
    m_scanner.statusMessage = "Bilinmeyen ilk değer anlık görüntüsü alınıyor...";
    {
        size_t t0 = 0, t1 = 0, t2 = 0, t3 = 0;
        for (const auto& reg : m_scanner.regions) {
            const int tr = regionTier(reg);
            if (tr == 0) ++t0;
            else if (tr == 1) ++t1;
            else if (tr == 2) ++t2;
            else ++t3;
        }
        char logBuf[256]{};
        std::snprintf(logBuf, sizeof(logBuf),
                      "[BİLİNMEYEN İLK BAŞLADI] Tip=%s | Bölge=%zu (Modül=%zu, <=16MB=%zu, 16-64MB=%zu, >64MB=%zu) | HedefKapsam=%.1f MB (Limit=%.0f MB)",
                      ScanValueTypeLabel(m_scanner.activeScanType),
                      m_scanner.regions.size(), t0, t1, t2, t3,
                      static_cast<double>(m_scanner.totalBytesToScan) / (1024.0 * 1024.0),
                      static_cast<double>(ScannerState::kMaxUnknownSnapshotBytes) / (1024.0 * 1024.0));
        AddLog(logBuf);
    }
}

void GameAutomationEngine::StartContinuousDropScan(const MemoryManager& memory, bool useChanged) {
    if (m_scanner.valueTypeIdx == 5) {
        m_scanner.valueTypeIdx = 2; // Oto (Hepsi + 2B + Float64): UInt16 ve 2B hizasiz HP de yakalansin
    }
    StartUnknownScan(memory);
    if (!m_scanner.scanning) {
        return;
    }
    m_scanner.continuousDropMode = true;
    m_scanner.continuousUseChanged = useChanged;
    m_scanner.encryptedScanMode = useChanged;
    m_scanner.continuousPassCount = 0;
    m_scanner.continuousEmptyRetries = 0;
    m_scanner.continuousWaitUntilMs = 0;
    m_scanner.compareModeIdx = static_cast<int>(
        useChanged ? M2BotLogic::ScanCompareMode::Changed : M2BotLogic::ScanCompareMode::Decreased);
    m_scanner.statusMessage =
        "Sürekli Düşen HP Taraması (1/2): Tüm oyun belleği anlık alınıyor (hasar almaya devam edebilirsiniz)...";
    char logBuf[224]{};
    std::snprintf(logBuf, sizeof(logBuf),
                  "[SÜREKLİ TARAMA BAŞLADI] Şifreli/DeğişenMod=%s | Tip=%s | Bölge=%zu",
                  useChanged ? "Evet" : "Hayır(SadeceDüşüş)",
                  ScanValueTypeLabel(m_scanner.activeScanType),
                  m_scanner.regions.size());
    AddLog(logBuf);
}

void GameAutomationEngine::StartNextScan() {
    if (!m_scanner.hasUnknownSnapshot && m_scanner.candidates.empty()) {
        m_scanner.statusMessage = "Daraltılacak sonuç yok. 'Geri Al' veya 'İlk Tara' kullanın.";
        return;
    }

    const auto mode = static_cast<M2BotLogic::ScanCompareMode>(m_scanner.compareModeIdx);
    m_scanner.activeScanType = M2BotLogic::ComboIndexToScanValueType(m_scanner.valueTypeIdx);
    if (mode == M2BotLogic::ScanCompareMode::Exact) {
        uint32_t u32 = 0;
        float f32 = 0.0f;
        bool hasInt = true;
        M2BotLogic::ScanValueType effectiveType = m_scanner.activeScanType;
        if (!ParseScannerTargetValue(u32, f32, &effectiveType, &hasInt)) {
            m_scanner.statusMessage = "Geçersiz arama değeri.";
            return;
        }
        m_scanner.targetHasInt = hasInt;
        m_scanner.targetU32 = u32;
        m_scanner.targetF32 = f32;
        m_scanner.activeScanType = effectiveType;
    } else if (mode == M2BotLogic::ScanCompareMode::BelowTarget) {
        m_scanner.targetHasInt = (m_scanner.initialTargetU32 > 0u);
        m_scanner.targetU32 = m_scanner.initialTargetU32;
        m_scanner.targetF32 = m_scanner.initialTargetF32;
    }

    m_scanner.ClearCandidateLiveStats();
    m_scanner.lastNarrowEmpty = false;
    if (m_scanner.hasUnknownSnapshot) {
        if (mode == M2BotLogic::ScanCompareMode::Changed) {
            m_scanner.encryptedScanMode = true;
        } else if (mode == M2BotLogic::ScanCompareMode::Decreased ||
                   mode == M2BotLogic::ScanCompareMode::Increased) {
            m_scanner.encryptedScanMode = false;
        }
        const size_t prevKeptCount = m_scanner.unknownPruneKeptCount;
        for (auto& blk : m_scanner.unknownSnapshot) {
            try {
                blk.prevMask = blk.stableMask;
            } catch (const std::bad_alloc&) {
                blk.prevMask.clear();
            }
        }
        m_scanner.candidates.clear();
        m_scanner.unknownBlockIdx = 0;
        m_scanner.unknownBlockOffset = 0;
        m_scanner.unknownPruneKeptCount = 0;
        m_scanner.unknownMaskOnlyPass = false;
        m_scanner.bytesScanned = 0;
        m_scanner.scanStepStartMs = GetTickCount64();
        m_scanner.prevCandidateCount = prevKeptCount;
        m_scanner.totalBytesToScan = m_scanner.unknownSnapshotBytes;
        m_scanner.phase = ScannerState::ScanPhase::UnknownNext;
        m_scanner.scanning = true;
        m_scanner.statusMessage = (mode == M2BotLogic::ScanCompareMode::Unchanged)
            ? "Oynak veriler eleniyor (sabitler korunuyor)..."
            : "Bilinmeyen anlık görüntüyle karşılaştırılıyor...";
        {
            char logBuf[256]{};
            std::snprintf(logBuf, sizeof(logBuf),
                          "[BİLİNMEYEN KARŞILAŞTIRMA BAŞLADI] Mod=%s | Tip=%s | ŞifreliMod=%s | Blok=%zu (%.1f MB)",
                          CompareModeLabel(mode),
                          ScanValueTypeLabel(m_scanner.activeScanType),
                          m_scanner.encryptedScanMode ? "Açık" : "Kapalı",
                          m_scanner.unknownSnapshot.size(),
                          static_cast<double>(m_scanner.unknownSnapshotBytes) / (1024.0 * 1024.0));
            AddLog(logBuf);
        }
        return;
    }

    m_wizard.ReleaseStepWatch();
    m_scanner.PushUndoSnapshot();
    std::sort(m_scanner.candidates.begin(), m_scanner.candidates.end(),
              [](const M2BotLogic::ScanCandidate& a, const M2BotLogic::ScanCandidate& b) {
                  if (a.address != b.address) return a.address < b.address;
                  return static_cast<int>(a.detectedType) < static_cast<int>(b.detectedType);
              });
    m_scanner.prevCandidateCount = m_scanner.candidates.size();
    m_scanner.scanStepStartMs = GetTickCount64();
    m_scanner.nextCandidates.clear();
    m_scanner.nextCandidates.reserve(m_scanner.candidates.size());
    m_scanner.candidateIdx = 0;
    m_scanner.phase = ScannerState::ScanPhase::Narrowing;
    m_scanner.scanning = true;
    m_scanner.statusMessage = "Sonuçlar daraltılıyor...";
    {
        char logBuf[256]{};
        std::snprintf(logBuf, sizeof(logBuf),
                      "[DARALTMA BAŞLADI] Mod=%s | Tip=%s | ŞifreliMod=%s | ÖncekiAday=%zu | Hedef='%s'",
                      CompareModeLabel(mode),
                      ScanValueTypeLabel(m_scanner.activeScanType),
                      m_scanner.encryptedScanMode ? "Açık" : "Kapalı",
                      m_scanner.prevCandidateCount,
                      m_scanner.valueInput);
        AddLog(logBuf);
    }
}

void GameAutomationEngine::RestorePreviousScan() {
    if (m_scanner.scanning || !m_scanner.HasUndoHistory()) {
        return;
    }
    m_wizard.ReleaseStepWatch();
    if (m_wizard.wizardStage == 1) {
        m_wizard.selectedHpAddress = 0;
        m_wizard.activePtrPreviewIdx = -1;
        m_wizard.s1PtrTrackedKey = 0;
        m_wizard.s1PtrSawDrop = false;
    } else if (m_wizard.wizardStage == 2) {
        m_wizard.selectedSpAddress = 0;
        m_wizard.activePtrPreviewIdx = -1;
    }
    m_scanner.candidates = std::move(m_scanner.undoHistory.back());
    m_scanner.undoHistory.pop_back();
    m_scanner.ClearCandidateLiveStats();
    if (m_scanner.candidates.size() <= 50000u) {
        M2BotLogic::SortScanCandidatesForDisplay(
            m_scanner.candidates,
            m_scanner.targetHasInt || m_scanner.targetU32 > 0u || m_scanner.initialTargetU32 > 0u);
    }
    m_scanner.lastNarrowEmpty = false;
    char msg[128]{};
    std::snprintf(msg, sizeof(msg), "Önceki sonuca dönüldü: %zu aday (Kalan geri alma: %zu)",
                  m_scanner.candidates.size(), m_scanner.undoHistory.size());
    m_scanner.statusMessage = msg;
}

void GameAutomationEngine::ResetScan() {
    m_scanner.scanning = false;
    m_scanner.autoHpMode = false;
    m_scanner.fastAlignedManual = false;
    m_scanner.cameFromUnknownScan = false;
    m_scanner.encryptedScanMode = false;
    m_wizard.autoDiscoveryKind = 0;
    m_wizard.autoStartStepWatchKind = -1;
    m_wizard.itemToggleGuideStep = 0;
    m_wizard.broadScanTriedWritable = false;
    m_wizard.ReleaseStepWatch();
    m_scanner.lastNarrowEmpty = false;
    m_scanner.phase = ScannerState::ScanPhase::Idle;
    m_scanner.hasScannedOnce = false;
    m_scanner.initialTargetU32 = 0;
    m_scanner.initialTargetF32 = 0.0f;
    m_scanner.initialTargetInput[0] = '\0';
    m_scanner.ClearCandidateLiveStats();
    m_scanner.ReleaseUnknownSnapshot();
    m_wizard.ReleaseAutoTracks();
    m_wizard.autoRanked.clear();
    m_wizard.autoBackupCandidates.clear();
    m_wizard.autoPipelineActive = false;
    m_wizard.autoBatchPtrMode = false;
    m_wizard.profCandidateCountSnapshot = 0;
    m_wizard.profRound = 0;
    m_wizard.candidateProfiles.clear();
    m_wizard.autoStructProbeActive = false;
    m_wizard.diagStageSummary.clear();
    m_wizard.diagValueSummary.clear();
    m_wizard.diagPointerSummary.clear();
    m_wizard.diagStructSummary.clear();
    m_scanner.regions.clear();
    m_scanner.candidates.clear();
    m_scanner.nextCandidates.clear();
    m_scanner.ClearUndoHistory();
    m_scanner.regionIdx = 0;
    m_scanner.regionOffset = 0;
    m_scanner.bytesScanned = 0;
    m_scanner.totalBytesToScan = 0;
    m_scanner.candidateIdx = 0;
    m_scanner.statusMessage.clear();
}

void GameAutomationEngine::StartWizardStepWatch(int kind, uint64_t nowMs) {
    if (m_scanner.scanning || m_scanner.candidates.empty()) {
        return;
    }
    m_wizard.ReleaseStepWatch();
    constexpr size_t kMaxStepWatchTracks = 100000;
    const size_t lim = std::min(m_scanner.candidates.size(), kMaxStepWatchTracks);
    try {
        m_wizard.stepWatchTracks.reserve(lim);
        for (size_t i = 0; i < lim; ++i) {
            m_wizard.stepWatchTracks.push_back(M2BotLogic::MakeAutoHpTrack(m_scanner.candidates[i]));
        }
    } catch (const std::bad_alloc&) {
        m_wizard.ReleaseStepWatch();
        m_scanner.statusMessage = "Yetersiz RAM: Canlı izleme başlatılamadı.";
        AddLog("[BELLEK] StartWizardStepWatch bad_alloc - izleme iptal edildi.");
        return;
    }
    std::sort(m_wizard.stepWatchTracks.begin(), m_wizard.stepWatchTracks.end(),
              [](const M2BotLogic::AutoHpTrack& a, const M2BotLogic::AutoHpTrack& b) {
                  return a.address < b.address;
              });
    m_wizard.stepWatchKind = kind;
    m_wizard.stepWatchCursor = 0;
    m_wizard.stepWatchStartMs = nowMs;
    m_wizard.stepWatchLastLogMs = nowMs;
    m_wizard.stepWatchTickCount = 0;
    m_wizard.stepWatchTimer.Reset();
    m_wizard.stepWatchActive = true;
    m_scanner.lastNarrowEmpty = false;
    char msg[160]{};
    std::snprintf(msg, sizeof(msg),
                  kind == 1
                      ? "Canlı SP izleme başladı (%zu aday). Oyuna geçip 1 skill atın!"
                      : "Canlı HP izleme başladı (%zu aday). Oyuna geçip 1 hasar alın (dolsa bile yakalanır)!",
                  m_wizard.stepWatchTracks.size());
    m_scanner.statusMessage = msg;
    {
        char logBuf[256]{};
        std::snprintf(logBuf, sizeof(logBuf),
                      "[İZLEME BAŞLADI] Tür=%s | İzlenen=%zu | ŞifreliMod=%s | %s",
                      kind == 1 ? "SP" : "HP",
                      m_wizard.stepWatchTracks.size(),
                      m_scanner.encryptedScanMode ? "Açık" : "Kapalı",
                      SummarizeCandidatesBrief(m_scanner.candidates, 3).c_str());
        AddLog(logBuf);
    }
}

void GameAutomationEngine::StopWizardStepWatch(bool applyFilter) {
    if (!m_wizard.stepWatchActive && m_wizard.stepWatchTracks.empty()) {
        return;
    }
    const double elapsedSec = static_cast<double>(GetTickCount64() - m_wizard.stepWatchStartMs) / 1000.0;
    if (applyFilter) {
        const bool allowEnc = m_scanner.encryptedScanMode;
        auto filtered = M2BotLogic::FilterAndRankStepWatchTracks(m_wizard.stepWatchTracks, 500, allowEnc);
        if (filtered.empty()) {
            m_scanner.lastNarrowEmpty = true;
            m_scanner.statusMessage = (m_wizard.stepWatchKind == 1)
                ? "Henüz skill harcaması (düşüş) yakalanmadı! Oyunda 1 skill atıp tekrar deneyin."
                : "Henüz hasar (düşüş) yakalanmadı! Oyunda 1 hasar alıp tekrar deneyin.";
            {
                char logBuf[256]{};
                std::snprintf(logBuf, sizeof(logBuf),
                              "[İZLEME BOŞ] %.1fs, Tur=%llu | İzlenen=%zu | Düşen=%zu | Dolan=%zu | Elendi=%zu | ŞifreliMod=%s",
                              elapsedSec,
                              static_cast<unsigned long long>(m_wizard.stepWatchTickCount),
                              m_wizard.stepWatchTracks.size(),
                              m_wizard.stepWatchDroppedCount,
                              m_wizard.stepWatchRecoveredCount,
                              m_wizard.stepWatchEliminatedCount,
                              allowEnc ? "Açık" : "Kapalı");
                AddLog(logBuf);
            }
            m_wizard.ReleaseStepWatch();
            return;
        }
        m_scanner.PushUndoSnapshot();
        m_scanner.candidates = std::move(filtered);
        m_scanner.ClearCandidateLiveStats();
        m_scanner.lastNarrowEmpty = false;
        char msg[160]{};
        std::snprintf(msg, sizeof(msg),
                      "Canlı izleme tamamlandı: %zu düşen/dolan aday listelendi! (Sabit/Doluyor olana tıklayın)",
                      m_scanner.candidates.size());
        m_scanner.statusMessage = msg;
        {
            char logBuf[256]{};
            std::snprintf(logBuf, sizeof(logBuf),
                          "[İZLEME TAMAMLANDI] %.1fs, Tur=%llu | Listelenen=%zu | Düşen=%zu | Dolan=%zu | Elendi=%zu",
                          elapsedSec,
                          static_cast<unsigned long long>(m_wizard.stepWatchTickCount),
                          m_scanner.candidates.size(),
                          m_wizard.stepWatchDroppedCount,
                          m_wizard.stepWatchRecoveredCount,
                          m_wizard.stepWatchEliminatedCount);
            AddLog(logBuf);
            AddLog("[İZLEME ADAYLARI] " + SummarizeCandidatesBrief(m_scanner.candidates, 6));
        }
    } else {
        char logBuf[192]{};
        std::snprintf(logBuf, sizeof(logBuf),
                      "[İZLEME DURDURULDU] %.1fs, Tur=%llu | Düşen=%zu | Dolan=%zu | Elendi=%zu",
                      elapsedSec,
                      static_cast<unsigned long long>(m_wizard.stepWatchTickCount),
                      m_wizard.stepWatchDroppedCount,
                      m_wizard.stepWatchRecoveredCount,
                      m_wizard.stepWatchEliminatedCount);
        AddLog(logBuf);
        m_scanner.statusMessage = "Canlı izleme durduruldu.";
    }
    m_wizard.ReleaseStepWatch();
    if (applyFilter && m_wizard.itemToggleGuideStep == 6) {
        m_wizard.itemToggleGuideStep = 7;
    }
}

void GameAutomationEngine::StepWizardLiveWatch(const MemoryManager& memory, uint64_t nowMs) {
    if (!m_wizard.stepWatchActive || m_wizard.stepWatchTracks.empty() || m_scanner.scanning) {
        return;
    }
    if (m_wizard.stepWatchCursor == 0 && !m_wizard.stepWatchTimer.TryConsume(nowMs, 50)) {
        return;
    }
    const ULONGLONG startTick = GetTickCount64();
    constexpr ULONGLONG kStepWatchBudgetMs = 24;
    const bool allowEnc = m_scanner.encryptedScanMode;

    auto trackReadBytes = [](M2BotLogic::ScanValueType t) -> uint64_t {
        if (t == M2BotLogic::ScanValueType::AsciiText) return 16ULL;
        if (t == M2BotLogic::ScanValueType::Float64) return 8ULL;
        if (t == M2BotLogic::ScanValueType::UInt16) return 2ULL;
        return 4ULL;
    };

    while (m_wizard.stepWatchCursor < m_wizard.stepWatchTracks.size()) {
        while (m_wizard.stepWatchCursor < m_wizard.stepWatchTracks.size() &&
               m_wizard.stepWatchTracks[m_wizard.stepWatchCursor].eliminated) {
            ++m_wizard.stepWatchCursor;
        }
        if (m_wizard.stepWatchCursor >= m_wizard.stepWatchTracks.size()) {
            break;
        }

        const size_t groupStart = m_wizard.stepWatchCursor;
        const uint64_t readStart = m_wizard.stepWatchTracks[groupStart].address;
        uint64_t readEnd = readStart + trackReadBytes(m_wizard.stepWatchTracks[groupStart].detectedType);
        size_t groupEnd = groupStart + 1;

        while (groupEnd < m_wizard.stepWatchTracks.size()) {
            const auto& next = m_wizard.stepWatchTracks[groupEnd];
            const uint64_t itemEnd = next.address + trackReadBytes(next.detectedType);
            if (itemEnd <= readEnd) {
                ++groupEnd;
                continue;
            }
            if (next.address > readEnd && (next.address - readEnd) > 4096ULL) {
                break;
            }
            if ((itemEnd - readStart) > 65536ULL) {
                break;
            }
            readEnd = itemEnd;
            ++groupEnd;
        }

        const size_t batchLen = static_cast<size_t>(readEnd - readStart);
        m_scanner.chunkBuffer.resize(batchLen);
        if (memory.ReadBytes(readStart, m_scanner.chunkBuffer.data(), batchLen)) {
            for (size_t i = groupStart; i < groupEnd; ++i) {
                auto& tr = m_wizard.stepWatchTracks[i];
                if (tr.eliminated) continue;
                const size_t needBytes = static_cast<size_t>(trackReadBytes(tr.detectedType));
                const size_t off = static_cast<size_t>(tr.address - readStart);
                if (tr.detectedType == M2BotLogic::ScanValueType::AsciiText) {
                    uint32_t u32 = 0;
                    if (off < batchLen &&
                        M2BotLogic::DecodeHpFromBytes(m_scanner.chunkBuffer.data() + off,
                                                      std::min<size_t>(16u, batchLen - off), 4, u32)) {
                        M2BotLogic::UpdateAutoHpTrackSample(tr, u32, static_cast<float>(u32), 0.0, allowEnc);
                    }
                } else if (off + needBytes <= batchLen) {
                    uint32_t u32 = 0;
                    float f32 = 0.0f;
                    double f64 = 0.0;
                    if (needBytes == 2u) {
                        uint16_t u16 = 0;
                        std::memcpy(&u16, m_scanner.chunkBuffer.data() + off, sizeof(u16));
                        u32 = u16;
                    } else {
                        std::memcpy(&u32, m_scanner.chunkBuffer.data() + off, sizeof(u32));
                        std::memcpy(&f32, m_scanner.chunkBuffer.data() + off, sizeof(f32));
                        if (needBytes == 8u) {
                            std::memcpy(&f64, m_scanner.chunkBuffer.data() + off, sizeof(f64));
                        }
                    }
                    M2BotLogic::UpdateAutoHpTrackSample(tr, u32, f32, f64, allowEnc);
                }
            }
        } else {
            for (size_t i = groupStart; i < groupEnd; ++i) {
                auto& tr = m_wizard.stepWatchTracks[i];
                if (tr.eliminated) continue;
                if (tr.detectedType == M2BotLogic::ScanValueType::AsciiText) {
                    uint8_t abuf[16]{};
                    size_t aLen = 0;
                    uint32_t u32 = 0;
                    if (ReadHpBytesFromMemory(memory, tr.address, 4, abuf, aLen) &&
                        M2BotLogic::DecodeHpFromBytes(abuf, aLen, 4, u32)) {
                        M2BotLogic::UpdateAutoHpTrackSample(tr, u32, static_cast<float>(u32), 0.0, allowEnc);
                    }
                    continue;
                }
                uint64_t raw8 = 0;
                const size_t readSz = static_cast<size_t>(trackReadBytes(tr.detectedType));
                if (memory.ReadBytes(tr.address, &raw8, readSz)) {
                    uint32_t u32 = (readSz == 2u)
                        ? static_cast<uint32_t>(raw8 & 0xFFFFULL)
                        : static_cast<uint32_t>(raw8 & 0xFFFFFFFFULL);
                    float f32 = 0.0f;
                    double f64 = 0.0;
                    if (readSz >= 4u) std::memcpy(&f32, &raw8, sizeof(f32));
                    if (readSz == 8u) std::memcpy(&f64, &raw8, sizeof(f64));
                    M2BotLogic::UpdateAutoHpTrackSample(tr, u32, f32, f64, allowEnc);
                }
            }
        }
        m_wizard.stepWatchCursor = groupEnd;
        if ((GetTickCount64() - startTick) >= kStepWatchBudgetMs) {
            return;
        }
    }

    m_wizard.stepWatchCursor = 0;
    ++m_wizard.stepWatchTickCount;
    const auto stats = M2BotLogic::ComputeStepWatchStats(m_wizard.stepWatchTracks, allowEnc);
    m_wizard.stepWatchDroppedCount = stats.droppedCount;
    m_wizard.stepWatchRecoveredCount = stats.recoveredCount;
    m_wizard.stepWatchEliminatedCount = stats.eliminatedCount;
    if (nowMs >= m_wizard.stepWatchLastLogMs + 2000ULL) {
        m_wizard.stepWatchLastLogMs = nowMs;
        char logBuf[224]{};
        std::snprintf(logBuf, sizeof(logBuf),
                      "[İZLEME %.1fs] Tur=%llu | İzlenen=%zu | Düşen/Değişen=%zu | Dolan=%zu | Elendi=%zu",
                      static_cast<double>(nowMs - m_wizard.stepWatchStartMs) / 1000.0,
                      static_cast<unsigned long long>(m_wizard.stepWatchTickCount),
                      stats.total,
                      stats.droppedCount,
                      stats.recoveredCount,
                      stats.eliminatedCount);
        AddLog(logBuf);
    }
}

void GameAutomationEngine::StepValueScan(const MemoryManager& memory, uint64_t nowMs) {
    if (!m_scanner.scanning) {
        return;
    }

    try {
    const ULONGLONG startTick = GetTickCount64();
    constexpr ULONGLONG kFrameBudgetMs = 12;

    const auto valType = m_scanner.activeScanType;
    const auto cmpMode = static_cast<M2BotLogic::ScanCompareMode>(m_scanner.compareModeIdx);
    const uint64_t modBase = memory.GetModuleBase();
    const uint32_t modSize = memory.GetModuleSize();

    auto readNeighborhoodWithPages = [&](uint64_t bufBase, uint64_t targetAddr, std::vector<uint8_t>& buf) -> bool {
        if (memory.ReadBytes(bufBase, buf.data(), buf.size())) {
            return true;
        }
        std::fill(buf.begin(), buf.end(), 0);
        constexpr size_t kPage = 4096;
        bool targetPageOk = false;
        for (size_t pOff = 0; pOff < buf.size(); pOff += kPage) {
            const uint64_t pAddr = bufBase + pOff;
            const size_t pLen = std::min(kPage, buf.size() - pOff);
            if (memory.ReadBytes(pAddr, buf.data() + pOff, pLen)) {
                if (targetAddr >= pAddr && targetAddr < pAddr + pLen) {
                    targetPageOk = true;
                }
            }
        }
        return targetPageOk;
    };

    auto deduplicateExactCandidates = [&]() {
        if (m_scanner.candidates.size() <= 1u) {
            return;
        }
        std::sort(m_scanner.candidates.begin(), m_scanner.candidates.end(),
                  [](const M2BotLogic::ScanCandidate& a, const M2BotLogic::ScanCandidate& b) {
                      if (a.address != b.address) return a.address < b.address;
                      return static_cast<int>(a.detectedType) < static_cast<int>(b.detectedType);
                  });
        m_scanner.candidates.erase(
            std::unique(m_scanner.candidates.begin(), m_scanner.candidates.end(),
                        [](const M2BotLogic::ScanCandidate& a, const M2BotLogic::ScanCandidate& b) {
                            return a.address == b.address && a.detectedType == b.detectedType;
                        }),
            m_scanner.candidates.end());
    };

    auto beginAutoWatchFromExact = [&]() {
        deduplicateExactCandidates();
        m_scanner.regions.clear();
        m_scanner.hasScannedOnce = true;
        m_wizard.diagTotalExactMatches = m_scanner.candidates.size();

        if (m_scanner.candidates.empty()) {
            m_scanner.scanning = false;
            m_scanner.autoHpMode = false;
            m_scanner.phase = ScannerState::ScanPhase::Idle;
            m_scanner.statusMessage = "İlk değer bellekte bulunamadı. Değeri veya tipi kontrol edin.";
            m_wizard.diagStageSummary = "Aşama 1/4: 0 eşleşme - değer veya veri tipini kontrol edin.";
            return;
        }

        if (m_scanner.candidates.size() == 1) {
            m_wizard.autoRanked = { { M2BotLogic::MakeAutoHpTrack(m_scanner.candidates[0]), 0, 1000 } };
            CommitAutoHpDiscovery(memory);
            return;
        }

        // Eger kullanici MaxHP ve/veya SP ipucu girdiyse aday komsuluklarini aninda analiz et
        if ((m_wizard.userMaxHpHint > 0 || m_wizard.userSpHint > 0) &&
            m_scanner.candidates.size() <= 8000u) {
            std::vector<M2BotLogic::ScanCandidate> pairMatched;
            std::vector<M2BotLogic::AutoHpScoredCandidate> instantRanked;
            std::vector<uint8_t> probeBuf(0x1800, 0);
            for (const auto& c : m_scanner.candidates) {
                const uint64_t backSpan = std::min<uint64_t>(c.address, 0xC00ULL);
                const uint64_t bufBase = c.address - backSpan;
                if (!readNeighborhoodWithPages(bufBase, c.address, probeBuf)) {
                    continue;
                }
                const int hpType = M2BotLogic::ScanValueTypeToHpEncoding(c.detectedType);
                const auto prof = M2BotLogic::ScoreValueCandidateNeighborhood(
                    c.address,
                    c.rawUInt32,
                    hpType,
                    bufBase,
                    probeBuf.data(),
                    probeBuf.size(),
                    m_wizard.userMaxHpHint,
                    m_wizard.userSpHint,
                    false,
                    c.isModuleStatic);
                const bool matchedMax = (m_wizard.userMaxHpHint == 0 || prof.matchedUserMaxHp);
                const bool matchedSp = (m_wizard.userSpHint == 0 || prof.matchedUserSp);
                if (matchedMax && matchedSp && (prof.matchedUserMaxHp || prof.matchedUserSp)) {
                    pairMatched.push_back(c);
                    M2BotLogic::AutoHpScoredCandidate sc{};
                    sc.track = M2BotLogic::MakeAutoHpTrack(c);
                    sc.siblingMaxHpAddress = prof.siblingMaxHpAddr;
                    sc.score = prof.analyticScore + (prof.hasCoordPair ? 300 : 0);
                    instantRanked.push_back(sc);
                }
            }
            bool anyPairHasCoords = false;
            for (const auto& sc : instantRanked) {
                if (sc.score >= 700) {
                    anyPairHasCoords = true;
                    break;
                }
            }
            if (!pairMatched.empty() && pairMatched.size() <= 4u &&
                m_wizard.userMaxHpHint > 0 && m_wizard.userSpHint > 0 && anyPairHasCoords) {
                std::sort(instantRanked.begin(), instantRanked.end(),
                          [](const M2BotLogic::AutoHpScoredCandidate& a, const M2BotLogic::AutoHpScoredCandidate& b) {
                              return a.score > b.score;
                          });
                m_wizard.autoRanked = std::move(instantRanked);
                char pairMsg[192]{};
                std::snprintf(
                    pairMsg,
                    sizeof(pairMsg),
                    "Analitik Çift Eşleşmesi! %zu adayda HP + MaxHP + SP bulundu -> doğrudan toplu pointer taramasına geçildi.",
                    pairMatched.size());
                m_wizard.diagStageSummary = pairMsg;
                AddLog(pairMsg);
                CommitAutoHpDiscovery(memory);
                return;
            }
        }

        m_wizard.autoTracks.clear();
        if (m_scanner.candidates.size() > OffsetWizardState::kMaxAutoWatchTracks) {
            // Once dinamik heap + hizali 32/64-bit adaylari tut (yuksek heap asla kirpilmasin)
            std::stable_partition(
                m_scanner.candidates.begin(),
                m_scanner.candidates.end(),
                [](const M2BotLogic::ScanCandidate& c) {
                    return !c.isModuleStatic &&
                           (c.address & 0x3ULL) == 0ULL &&
                           c.detectedType != M2BotLogic::ScanValueType::UInt16;
                });
            const size_t limit = OffsetWizardState::kMaxAutoWatchTracks;
            size_t dynAlignedCount = 0;
            for (const auto& c : m_scanner.candidates) {
                if (!c.isModuleStatic && (c.address & 0x3ULL) == 0ULL &&
                    c.detectedType != M2BotLogic::ScanValueType::UInt16) {
                    ++dynAlignedCount;
                } else {
                    break;
                }
            }
            if (dynAlignedCount > limit) {
                // Tum bellek bolgelerinden esit oranda ornekle (yalnizca dusuk heap'i alip yuksek heap'i atma!)
                m_wizard.autoTracks.reserve(limit);
                for (size_t k = 0; k < limit; ++k) {
                    const size_t idx = (k * dynAlignedCount) / limit;
                    m_wizard.autoTracks.push_back(M2BotLogic::MakeAutoHpTrack(m_scanner.candidates[idx]));
                }
            }
        }
        if (m_wizard.autoTracks.empty()) {
            const size_t trackLimit = std::min(m_scanner.candidates.size(), OffsetWizardState::kMaxAutoWatchTracks);
            m_wizard.autoTracks.reserve(trackLimit);
            for (size_t i = 0; i < trackLimit; ++i) {
                m_wizard.autoTracks.push_back(M2BotLogic::MakeAutoHpTrack(m_scanner.candidates[i]));
            }
        }
        std::sort(m_wizard.autoTracks.begin(), m_wizard.autoTracks.end(),
                  [](const M2BotLogic::AutoHpTrack& a, const M2BotLogic::AutoHpTrack& b) {
                      return a.address < b.address;
                  });
        m_wizard.autoRanked.clear();
        m_wizard.autoCursor = 0;
        m_wizard.autoStartMs = nowMs;
        m_wizard.autoFirstSignalMs = 0;
        m_wizard.autoFirstDropAnyMs = 0;
        m_wizard.autoWatchTimer.Reset();
        m_scanner.candidates.clear();
        m_scanner.phase = ScannerState::ScanPhase::AutoWatch;
        m_scanner.scanning = true;

        char msg[192]{};
        std::snprintf(
            msg,
            sizeof(msg),
            (m_wizard.autoDiscoveryKind == 1)
                ? "[Otomatik SP Takip] %zu aday izleniyor (Toplam: %zu) - Oyunda 1-2 skill basıp SP harcayın!"
                : "[Analitik Takip] %zu aday izleniyor (Toplam eşleşme: %zu) - Oyunda 1-2 hasar alıp bekleyin!",
            m_wizard.autoTracks.size(),
            m_wizard.diagTotalExactMatches);
        m_wizard.diagStageSummary = msg;
        m_scanner.statusMessage = msg;
        AddLog(m_scanner.statusMessage);
    };

    switch (m_scanner.phase) {
    case ScannerState::ScanPhase::ExactFirst: {
        const bool alignedScan = (m_scanner.autoHpMode || m_scanner.fastAlignedManual);
        const float effTolerance = M2BotLogic::ComputeExactScanFloatTolerance(
            valType,
            m_scanner.floatTolerance,
            m_scanner.targetHasInt,
            m_scanner.fastAlignedManual,
            m_scanner.autoHpMode,
            m_scanner.targetU32);
        const ULONGLONG exactBudgetMs = alignedScan ? 64ULL : kFrameBudgetMs;
        while (m_scanner.regionIdx < m_scanner.regions.size()) {
            const auto& reg = m_scanner.regions[m_scanner.regionIdx];
            if (m_scanner.regionOffset >= reg.size) {
                ++m_scanner.regionIdx;
                m_scanner.regionOffset = 0;
                continue;
            }

            const size_t remaining = reg.size - m_scanner.regionOffset;
            const size_t chunkLen = std::min(remaining, ScannerState::kChunkSize);
            m_scanner.chunkBuffer.resize(chunkLen);
            size_t advanced = 0;

            if (memory.ReadBytes(reg.baseAddress + m_scanner.regionOffset, m_scanner.chunkBuffer.data(), chunkLen)) {
                M2BotLogic::ScanBufferForCandidates(
                    reg.baseAddress + m_scanner.regionOffset,
                    m_scanner.chunkBuffer.data(),
                    chunkLen,
                    valType,
                    m_scanner.targetU32,
                    m_scanner.targetF32,
                    effTolerance,
                    modBase,
                    modSize,
                    ScannerState::kMaxCandidates,
                    m_scanner.candidates,
                    m_scanner.targetHasInt,
                    alignedScan);
                advanced = chunkLen;
            } else {
                // Once 64KB bloklari dene; yalnizca hata veren 64KB blokta 4KB sayfalara in ve butceyi koru
                constexpr size_t kSubBlock = 65536;
                constexpr size_t kPage = 4096;
                for (size_t bOff = 0; bOff < chunkLen; bOff += kSubBlock) {
                    const size_t bLen = std::min(kSubBlock, chunkLen - bOff);
                    if (memory.ReadBytes(reg.baseAddress + m_scanner.regionOffset + bOff, m_scanner.chunkBuffer.data(), bLen)) {
                        M2BotLogic::ScanBufferForCandidates(
                            reg.baseAddress + m_scanner.regionOffset + bOff,
                            m_scanner.chunkBuffer.data(),
                            bLen,
                            valType,
                            m_scanner.targetU32,
                            m_scanner.targetF32,
                            effTolerance,
                            modBase,
                            modSize,
                            ScannerState::kMaxCandidates,
                            m_scanner.candidates,
                            m_scanner.targetHasInt,
                            alignedScan);
                    } else {
                        for (size_t pOff = 0; pOff < bLen; pOff += kPage) {
                            const size_t pLen = std::min(kPage, bLen - pOff);
                            if (memory.ReadBytes(
                                    reg.baseAddress + m_scanner.regionOffset + bOff + pOff,
                                    m_scanner.chunkBuffer.data(),
                                    pLen)) {
                                M2BotLogic::ScanBufferForCandidates(
                                    reg.baseAddress + m_scanner.regionOffset + bOff + pOff,
                                    m_scanner.chunkBuffer.data(),
                                    pLen,
                                    valType,
                                    m_scanner.targetU32,
                                    m_scanner.targetF32,
                                    effTolerance,
                                    modBase,
                                    modSize,
                                    ScannerState::kMaxCandidates,
                                    m_scanner.candidates,
                                    m_scanner.targetHasInt,
                                    alignedScan);
                            }
                            if (m_scanner.candidates.size() >= ScannerState::kMaxCandidates) {
                                break;
                            }
                        }
                    }
                    advanced = bOff + bLen;
                    if (m_scanner.candidates.size() >= ScannerState::kMaxCandidates ||
                        (GetTickCount64() - startTick) >= exactBudgetMs) {
                        break;
                    }
                }
            }

            const size_t overlapBytes = (valType == M2BotLogic::ScanValueType::AsciiText)
                ? ((m_scanner.regionOffset + advanced < reg.size && advanced > 15u) ? 15u : 0u)
                : ((!alignedScan)
                    ? ((m_scanner.regionOffset + advanced < reg.size && advanced > 7u) ? 7u : 0u)
                    : ((m_scanner.regionOffset + advanced < reg.size && advanced > 4u) ? 4u : 0u));
            const size_t stepAdvance = advanced - overlapBytes;
            m_scanner.regionOffset += stepAdvance;
            m_scanner.bytesScanned += stepAdvance;

            if (alignedScan && m_scanner.candidates.size() >= 1200000) {
                // Yuksek heap'teki gercek oyuncuya ulasmak icin once hizasiz, sonra 16-bit fazlaligi buda
                std::erase_if(m_scanner.candidates, [](const M2BotLogic::ScanCandidate& c) {
                    return (c.address & 0x3ULL) != 0ULL;
                });
                if (m_scanner.candidates.size() >= 1400000) {
                    std::erase_if(m_scanner.candidates, [](const M2BotLogic::ScanCandidate& c) {
                        return c.detectedType == M2BotLogic::ScanValueType::UInt16;
                    });
                }
                if (m_scanner.candidates.size() >= 1600000) {
                    std::erase_if(m_scanner.candidates, [](const M2BotLogic::ScanCandidate& c) {
                        return c.isModuleStatic;
                    });
                }
                if (m_scanner.candidates.size() >= 1800000) {
                    // Hala cok fazlaysa her 2. adayi koru ki tum yuksek heap bolgeleri de taranabilsin
                    std::vector<M2BotLogic::ScanCandidate> thinned;
                    thinned.reserve(m_scanner.candidates.size() / 2 + 1);
                    for (size_t i = 0; i < m_scanner.candidates.size(); i += 2) {
                        thinned.push_back(m_scanner.candidates[i]);
                    }
                    m_scanner.candidates = std::move(thinned);
                }
            }

            if (m_scanner.candidates.size() >= ScannerState::kMaxCandidates) {
                if (m_scanner.autoHpMode) {
                    beginAutoWatchFromExact();
                    return;
                }
                deduplicateExactCandidates();
                m_scanner.scanning = false;
                m_scanner.phase = ScannerState::ScanPhase::Idle;
                m_scanner.hasScannedOnce = true;
                m_scanner.regions.clear();
                m_scanner.statusMessage = "Sonuç limiti (2.000.000) doldu. Sonraki Tarama ile daraltın.";
                return;
            }

            if ((GetTickCount64() - startTick) >= exactBudgetMs) {
                if (m_scanner.autoHpMode && m_scanner.totalBytesToScan > 0) {
                    const double pct = std::min(
                        99.0,
                        100.0 * static_cast<double>(m_scanner.bytesScanned) /
                            static_cast<double>(m_scanner.totalBytesToScan));
                    char pmsg[192]{};
                    std::snprintf(
                        pmsg,
                        sizeof(pmsg),
                        (m_wizard.autoDiscoveryKind == 1)
                            ? "Aşama 1/3 (%.0f%%): SP (%u) aranıyor (%zu aday) - ŞİMDİ SKİLL BASMAYIN..."
                            : "Aşama 1/4 (%.0f%%): HP (%u) aranıyor (%zu aday) - ŞİMDİ HASAR ALMAYIN...",
                        pct,
                        m_wizard.autoInitialTargetU32,
                        m_scanner.candidates.size());
                    m_scanner.statusMessage = pmsg;
                }
                return;
            }
        }

        if (m_scanner.autoHpMode) {
            beginAutoWatchFromExact();
            break;
        }

        m_scanner.scanning = false;
        m_scanner.phase = ScannerState::ScanPhase::Idle;
        m_scanner.regions.clear();
        deduplicateExactCandidates();
        const int pendingWatchKind = m_wizard.autoStartStepWatchKind;
        m_wizard.autoStartStepWatchKind = -1;
        if (m_scanner.candidates.empty()) {
            m_scanner.hasScannedOnce = false;
            m_scanner.lastNarrowEmpty = true;
            m_scanner.statusMessage =
                "Bulunan sonuç: 0! 'Hızasız (1B/2B)' seçin veya Tip'i 'Oto (Hepsi + 2B)' / 'Float32' yapıp tekrar tarayın.";
        } else {
            m_scanner.hasScannedOnce = true;
            m_scanner.lastNarrowEmpty = false;
            if (m_scanner.candidates.size() <= 50000u) {
                M2BotLogic::SortScanCandidatesForDisplay(m_scanner.candidates, m_scanner.targetHasInt);
            }
            char msg[128]{};
            std::snprintf(msg, sizeof(msg), "Bulunan sonuç: %zu (Artık daraltabilirsiniz)", m_scanner.candidates.size());
            m_scanner.statusMessage = msg;
            if (m_scanner.candidates.size() <= 4096) {
                m_wizard.candidateProfiles.clear();
                m_wizard.profCandidateCountSnapshot = 0;
            }
            if (pendingWatchKind >= 0 && m_scanner.candidates.size() <= 100000u) {
                StartWizardStepWatch(pendingWatchKind, nowMs);
            }
        }
        const double scanMs = static_cast<double>(GetTickCount64() - m_scanner.scanStepStartMs);
        AddLog(std::string("[TARAMA BİTTİ] Süre=") + std::to_string(static_cast<long long>(scanMs)) +
               "ms | Sonuç=" + std::to_string(m_scanner.candidates.size()) +
               " | Taranan=" + std::to_string(m_scanner.bytesScanned / (1024ULL * 1024ULL)) + "MB" +
               (m_scanner.candidates.empty() ? "" : (" | " + SummarizeCandidatesBrief(m_scanner.candidates, 5))));
        break;
    }

    case ScannerState::ScanPhase::UnknownCapture: {
        while (m_scanner.regionIdx < m_scanner.regions.size()) {
            const auto& reg = m_scanner.regions[m_scanner.regionIdx];
            if (reg.size > ScannerState::kMaxUnknownRegionBytes ||
                m_scanner.unknownSnapshotBytes + reg.size > ScannerState::kMaxUnknownSnapshotBytes) {
                ++m_scanner.unknownSkippedRegions;
                m_scanner.unknownSkippedBytes += reg.size;
                ++m_scanner.regionIdx;
                m_scanner.regionOffset = 0;
                continue;
            }
            if (m_scanner.regionOffset == 0) {
                UnknownSnapshotBlock blk{};
                blk.baseAddress = reg.baseAddress;
                blk.data.resize(reg.size);
                if (memory.ReadBytes(reg.baseAddress, blk.data.data(), reg.size)) {
                    blk.InitStableMask();
                    m_scanner.unknownSnapshotBytes += blk.data.size();
                    m_scanner.bytesScanned = m_scanner.unknownSnapshotBytes;
                    m_scanner.unknownSnapshot.push_back(std::move(blk));
                } else {
                    constexpr size_t kPage = 4096;
                    blk.data.clear();
                    UnknownSnapshotBlock cur{};
                    for (size_t pOff = 0; pOff < reg.size; pOff += kPage) {
                        const size_t pLen = std::min(kPage, reg.size - pOff);
                        uint8_t pageBuf[kPage]{};
                        if (memory.ReadBytes(reg.baseAddress + pOff, pageBuf, pLen)) {
                            if (cur.data.empty()) {
                                cur.baseAddress = reg.baseAddress + pOff;
                            }
                            cur.data.insert(cur.data.end(), pageBuf, pageBuf + pLen);
                        } else if (!cur.data.empty()) {
                            cur.InitStableMask();
                            m_scanner.unknownSnapshotBytes += cur.data.size();
                            m_scanner.bytesScanned = m_scanner.unknownSnapshotBytes;
                            m_scanner.unknownSnapshot.push_back(std::move(cur));
                            cur = UnknownSnapshotBlock{};
                        }
                    }
                    if (!cur.data.empty()) {
                        cur.InitStableMask();
                        m_scanner.unknownSnapshotBytes += cur.data.size();
                        m_scanner.bytesScanned = m_scanner.unknownSnapshotBytes;
                        m_scanner.unknownSnapshot.push_back(std::move(cur));
                    }
                }
            }
            ++m_scanner.regionIdx;
            if ((GetTickCount64() - startTick) >= kFrameBudgetMs) {
                return;
            }
        }

        m_scanner.scanning = false;
        m_scanner.phase = ScannerState::ScanPhase::Idle;
        m_scanner.hasScannedOnce = true;
        m_scanner.hasUnknownSnapshot = !m_scanner.unknownSnapshot.empty();
        m_scanner.regions.clear();
        char msg[256]{};
        if (m_scanner.unknownSkippedRegions > 0) {
            std::snprintf(
                msg,
                sizeof(msg),
                "Anlık bellek alındı (%.1f MB, %zu blok | Atlanan büyük tampon: %zu / %.1f MB). 1-2 kez 'Aynı'ya basıp oynakları eleyin!",
                static_cast<double>(m_scanner.unknownSnapshotBytes) / (1024.0 * 1024.0),
                m_scanner.unknownSnapshot.size(),
                m_scanner.unknownSkippedRegions,
                static_cast<double>(m_scanner.unknownSkippedBytes) / (1024.0 * 1024.0));
        } else {
            std::snprintf(
                msg,
                sizeof(msg),
                "Tam anlık bellek alındı (%.1f MB, %zu blok). Hasar almadan 1-2 kez 'Aynı'ya basıp oynakları eleyin, sonra 'Azaldı' veya 'Değişti' basın!",
                static_cast<double>(m_scanner.unknownSnapshotBytes) / (1024.0 * 1024.0),
                m_scanner.unknownSnapshot.size());
        }
        m_scanner.statusMessage = msg;
        {
            uint64_t minBase = UINT64_MAX, maxEnd = 0;
            for (const auto& blk : m_scanner.unknownSnapshot) {
                minBase = std::min(minBase, blk.baseAddress);
                maxEnd = std::max(maxEnd, blk.baseAddress + static_cast<uint64_t>(blk.data.size()));
            }
            const double capMs = static_cast<double>(GetTickCount64() - m_scanner.scanStepStartMs);
            char logBuf[320]{};
            std::snprintf(logBuf, sizeof(logBuf),
                          "[BİLİNMEYEN İLK BİTTİ] Süre=%.0fms | Alınan=%.1f MB (%zu blok) | Aralık=0x%llX..0x%llX | Atlanan=%zu bölge (%.1f MB)",
                          capMs,
                          static_cast<double>(m_scanner.unknownSnapshotBytes) / (1024.0 * 1024.0),
                          m_scanner.unknownSnapshot.size(),
                          static_cast<unsigned long long>(minBase == UINT64_MAX ? 0ULL : minBase),
                          static_cast<unsigned long long>(maxEnd),
                          m_scanner.unknownSkippedRegions,
                          static_cast<double>(m_scanner.unknownSkippedBytes) / (1024.0 * 1024.0));
            AddLog(logBuf);
        }
        if (m_scanner.continuousDropMode) {
            for (auto& blk : m_scanner.unknownSnapshot) {
                blk.prevMask = blk.stableMask;
            }
            m_scanner.continuousPassCount = 1;
            m_scanner.continuousEmptyRetries = 0;
            m_scanner.continuousWaitUntilMs = nowMs + 1100ULL;
            m_scanner.unknownBlockIdx = 0;
            m_scanner.unknownBlockOffset = 0;
            m_scanner.unknownPruneKeptCount = 0;
            m_scanner.unknownMaskOnlyPass = true;
            m_scanner.bytesScanned = 0;
            m_scanner.scanStepStartMs = nowMs;
            m_scanner.totalBytesToScan = m_scanner.unknownSnapshotBytes;
            m_scanner.phase = ScannerState::ScanPhase::UnknownNext;
            m_scanner.scanning = true;
            char cmsg[192]{};
            std::snprintf(cmsg, sizeof(cmsg),
                          "Sürekli Tarama: Bellek alındı (%.1f MB). 1.1 sn hasar bekleniyor -> 1. düşüş turu başlıyor...",
                          static_cast<double>(m_scanner.unknownSnapshotBytes) / (1024.0 * 1024.0));
            m_scanner.statusMessage = cmsg;
        } else if (m_wizard.itemToggleGuideStep == 1) {
            m_wizard.itemToggleGuideStep = 2;
        }
        break;
    }

    case ScannerState::ScanPhase::UnknownNext: {
        if (m_scanner.continuousDropMode && nowMs < m_scanner.continuousWaitUntilMs) {
            return;
        }
        const bool pruneIdleOnly = !m_scanner.continuousDropMode && (cmpMode == M2BotLogic::ScanCompareMode::Unchanged);
        const bool useMaskOnly = pruneIdleOnly || m_scanner.unknownMaskOnlyPass || m_scanner.continuousDropMode;
        while (m_scanner.unknownBlockIdx < m_scanner.unknownSnapshot.size()) {
            auto& blk = m_scanner.unknownSnapshot[m_scanner.unknownBlockIdx];
            if (m_scanner.unknownBlockOffset >= blk.data.size()) {
                ++m_scanner.unknownBlockIdx;
                m_scanner.unknownBlockOffset = 0;
                continue;
            }

            const size_t remaining = blk.data.size() - m_scanner.unknownBlockOffset;
            const size_t chunkLen = std::min(remaining, ScannerState::kChunkSize);
            m_scanner.chunkBuffer.resize(chunkLen);

            if (memory.ReadBytes(blk.baseAddress + m_scanner.unknownBlockOffset, m_scanner.chunkBuffer.data(), chunkLen)) {
                if (pruneIdleOnly) {
                    m_scanner.unknownPruneKeptCount += M2BotLogic::PruneUnknownStableMask(
                        blk.data.data() + m_scanner.unknownBlockOffset,
                        m_scanner.chunkBuffer.data(),
                        chunkLen,
                        valType,
                        blk.stableMask.data(),
                        m_scanner.unknownBlockOffset);
                } else if (useMaskOnly) {
                    m_scanner.unknownPruneKeptCount += M2BotLogic::PruneUnknownDiffMask(
                        blk.data.data() + m_scanner.unknownBlockOffset,
                        m_scanner.chunkBuffer.data(),
                        chunkLen,
                        valType,
                        cmpMode,
                        m_scanner.targetU32,
                        m_scanner.targetF32,
                        m_scanner.floatTolerance,
                        blk.stableMask.data(),
                        m_scanner.unknownBlockOffset);
                    std::memcpy(blk.data.data() + m_scanner.unknownBlockOffset, m_scanner.chunkBuffer.data(), chunkLen);
                } else {
                    M2BotLogic::ScanBufferUnknownDiff(
                        blk.baseAddress + m_scanner.unknownBlockOffset,
                        blk.data.data() + m_scanner.unknownBlockOffset,
                        m_scanner.chunkBuffer.data(),
                        chunkLen,
                        valType,
                        cmpMode,
                        m_scanner.targetU32,
                        m_scanner.targetF32,
                        m_scanner.floatTolerance,
                        modBase,
                        modSize,
                        ScannerState::kMaxCandidates,
                        m_scanner.candidates,
                        blk.stableMask.data(),
                        m_scanner.unknownBlockOffset);
                }
            } else {
                constexpr size_t kPage = 4096;
                for (size_t pOff = 0; pOff < chunkLen; pOff += kPage) {
                    const size_t pLen = std::min(kPage, chunkLen - pOff);
                    if (memory.ReadBytes(blk.baseAddress + m_scanner.unknownBlockOffset + pOff, m_scanner.chunkBuffer.data(), pLen)) {
                        if (pruneIdleOnly) {
                            m_scanner.unknownPruneKeptCount += M2BotLogic::PruneUnknownStableMask(
                                blk.data.data() + m_scanner.unknownBlockOffset + pOff,
                                m_scanner.chunkBuffer.data(),
                                pLen,
                                valType,
                                blk.stableMask.data(),
                                m_scanner.unknownBlockOffset + pOff);
                        } else if (useMaskOnly) {
                            m_scanner.unknownPruneKeptCount += M2BotLogic::PruneUnknownDiffMask(
                                blk.data.data() + m_scanner.unknownBlockOffset + pOff,
                                m_scanner.chunkBuffer.data(),
                                pLen,
                                valType,
                                cmpMode,
                                m_scanner.targetU32,
                                m_scanner.targetF32,
                                m_scanner.floatTolerance,
                                blk.stableMask.data(),
                                m_scanner.unknownBlockOffset + pOff);
                            std::memcpy(blk.data.data() + m_scanner.unknownBlockOffset + pOff, m_scanner.chunkBuffer.data(), pLen);
                        } else {
                            M2BotLogic::ScanBufferUnknownDiff(
                                blk.baseAddress + m_scanner.unknownBlockOffset + pOff,
                                blk.data.data() + m_scanner.unknownBlockOffset + pOff,
                                m_scanner.chunkBuffer.data(),
                                pLen,
                                valType,
                                cmpMode,
                                m_scanner.targetU32,
                                m_scanner.targetF32,
                                m_scanner.floatTolerance,
                                modBase,
                                modSize,
                                ScannerState::kMaxCandidates,
                                m_scanner.candidates,
                                blk.stableMask.data(),
                                m_scanner.unknownBlockOffset + pOff);
                        }
                    }
                    if (!pruneIdleOnly && !m_scanner.unknownMaskOnlyPass &&
                        m_scanner.candidates.size() >= ScannerState::kMaxCandidates) {
                        break;
                    }
                }
            }

            m_scanner.unknownBlockOffset += chunkLen;
            m_scanner.bytesScanned += chunkLen;

            if (!pruneIdleOnly && !useMaskOnly &&
                m_scanner.candidates.size() >= ScannerState::kMaxCandidates) {
                // 2M siniri dolduysa taramayi yarida kesip ust bellegi kaybetme:
                // tum anlik goruntuyu yerinde maske guncelleme moduna cevir!
                m_scanner.candidates.clear();
                m_scanner.unknownMaskOnlyPass = true;
                m_scanner.unknownBlockIdx = 0;
                m_scanner.unknownBlockOffset = 0;
                m_scanner.unknownPruneKeptCount = 0;
                m_scanner.bytesScanned = 0;
                m_scanner.statusMessage =
                    "2M+ aday değişti -> Tüm bellek maskesi güncelleniyor (üst bellek korunuyor)...";
                return;
            }
            if ((GetTickCount64() - startTick) >= kFrameBudgetMs) {
                return;
            }
        }

        if (m_scanner.continuousDropMode) {
            const size_t kept = m_scanner.unknownPruneKeptCount;
            if (kept == 0) {
                for (auto& blk : m_scanner.unknownSnapshot) {
                    if (!blk.prevMask.empty()) {
                        blk.stableMask = blk.prevMask;
                    }
                }
                ++m_scanner.continuousEmptyRetries;
                if (m_scanner.continuousEmptyRetries >= 14) {
                    m_scanner.ReleaseUnknownSnapshot();
                    m_scanner.scanning = false;
                    m_scanner.phase = ScannerState::ScanPhase::Idle;
                    m_scanner.lastNarrowEmpty = true;
                    m_scanner.statusMessage =
                        "Sürekli Tarama: 7+ saniyedir düşüş görülmedi! Hasar aldığınızdan emin olup tekrar deneyin (veya Şifreli/Değişen işaretleyin).";
                    AddLog("[SÜREKLİ TARAMA BOŞ] 14 denemede 0 düşüş/değişim algılandı.");
                    break;
                }
                m_scanner.continuousWaitUntilMs = nowMs + 1100ULL;
                m_scanner.unknownBlockIdx = 0;
                m_scanner.unknownBlockOffset = 0;
                m_scanner.unknownPruneKeptCount = 0;
                m_scanner.bytesScanned = 0;
                char rmsg[192]{};
                std::snprintf(rmsg, sizeof(rmsg),
                              "Sürekli Tarama [Tur %d | Bekleme %d/14]: Henüz hasar gelmedi, 1.1 sn sonra tekrar deneniyor...",
                              m_scanner.continuousPassCount, m_scanner.continuousEmptyRetries);
                m_scanner.statusMessage = rmsg;
                break;
            }

            {
                char logBuf[192]{};
                std::snprintf(logBuf, sizeof(logBuf),
                              "[SÜREKLİ TUR #%d] Süre=%llums | KalanSlot=%zu",
                              m_scanner.continuousPassCount,
                              static_cast<unsigned long long>(nowMs - m_scanner.scanStepStartMs),
                              kept);
                AddLog(logBuf);
            }

            if (kept > 100000u && m_scanner.continuousPassCount < 8) {
                for (auto& blk : m_scanner.unknownSnapshot) {
                    blk.prevMask = blk.stableMask;
                }
                ++m_scanner.continuousPassCount;
                m_scanner.continuousEmptyRetries = 0;
                m_scanner.continuousWaitUntilMs = nowMs + 1100ULL;
                m_scanner.unknownBlockIdx = 0;
                m_scanner.unknownBlockOffset = 0;
                m_scanner.unknownPruneKeptCount = 0;
                m_scanner.bytesScanned = 0;
                m_scanner.scanStepStartMs = nowMs;
                char pmsg[192]{};
                std::snprintf(pmsg, sizeof(pmsg),
                              "Sürekli Tarama [Tur %d/8]: %zu aday kaldı -> 1.1 sn sonra tekrar düşenler süzülüyor...",
                              m_scanner.continuousPassCount, kept);
                m_scanner.statusMessage = pmsg;
                break;
            }

            // Adaylar <= 100k (veya 8 tur bitti): ust heap bolgelerini ac birakmadan TUM bloklardan orantili cikar!
            constexpr size_t kContExtractMax = 100000u;
            m_scanner.candidates.clear();
            m_scanner.candidates.reserve(std::min<size_t>(kept, kContExtractMax));
            std::vector<size_t> blockOrder(m_scanner.unknownSnapshot.size());
            for (size_t bi = 0; bi < blockOrder.size(); ++bi) {
                blockOrder[bi] = bi;
            }
            // Heap (modul disi) bloklari statik modul bloklarindan once isle
            std::stable_sort(blockOrder.begin(), blockOrder.end(), [&](size_t a, size_t b) {
                const bool aMod = M2BotLogic::IsInsideModule(m_scanner.unknownSnapshot[a].baseAddress, modBase, modSize);
                const bool bMod = M2BotLogic::IsInsideModule(m_scanner.unknownSnapshot[b].baseAddress, modBase, modSize);
                return !aMod && bMod;
            });
            const size_t perBlockBudget = (kept > kContExtractMax && !blockOrder.empty())
                ? std::max<size_t>(256u, kContExtractMax / blockOrder.size())
                : kContExtractMax;
            for (const size_t bi : blockOrder) {
                if (m_scanner.candidates.size() >= kContExtractMax) {
                    break;
                }
                const auto& blk = m_scanner.unknownSnapshot[bi];
                const size_t capNow = std::min(kContExtractMax, m_scanner.candidates.size() + perBlockBudget);
                M2BotLogic::ExtractCandidatesFromStableMask(
                    blk.baseAddress,
                    blk.data.data(),
                    blk.data.size(),
                    blk.stableMask.data(),
                    valType,
                    modBase,
                    modSize,
                    capNow,
                    m_scanner.candidates);
            }
            if (m_scanner.candidates.size() < kContExtractMax) {
                for (const size_t bi : blockOrder) {
                    if (m_scanner.candidates.size() >= kContExtractMax) {
                        break;
                    }
                    const auto& blk = m_scanner.unknownSnapshot[bi];
                    M2BotLogic::ExtractCandidatesFromStableMask(
                        blk.baseAddress,
                        blk.data.data(),
                        blk.data.size(),
                        blk.stableMask.data(),
                        valType,
                        modBase,
                        modSize,
                        kContExtractMax,
                        m_scanner.candidates);
                }
                std::sort(m_scanner.candidates.begin(), m_scanner.candidates.end(),
                          [](const M2BotLogic::ScanCandidate& a, const M2BotLogic::ScanCandidate& b) {
                              return a.address < b.address;
                          });
                m_scanner.candidates.erase(
                    std::unique(m_scanner.candidates.begin(), m_scanner.candidates.end(),
                                [](const M2BotLogic::ScanCandidate& a, const M2BotLogic::ScanCandidate& b) {
                                    return a.address == b.address;
                                }),
                    m_scanner.candidates.end());
            }
            const bool keepEnc = m_scanner.continuousUseChanged;
            m_scanner.ReleaseUnknownSnapshot();
            m_scanner.encryptedScanMode = keepEnc;
            m_scanner.scanning = false;
            m_scanner.phase = ScannerState::ScanPhase::Idle;
            m_scanner.hasScannedOnce = !m_scanner.candidates.empty();
            m_scanner.lastNarrowEmpty = m_scanner.candidates.empty();
            if (!m_scanner.candidates.empty()) {
                if (m_scanner.candidates.size() <= 50000u) {
                    M2BotLogic::SortScanCandidatesForDisplay(m_scanner.candidates, !keepEnc);
                }
                AddLog("[SÜREKLİ TARAMA -> 50ms CANLI İZLEME] Çıkarılan=" +
                       std::to_string(m_scanner.candidates.size()) + " | " +
                       SummarizeCandidatesBrief(m_scanner.candidates, 5));
                StartWizardStepWatch(0, nowMs);
            } else {
                m_scanner.statusMessage = "Sürekli Tarama: Aday çıkarılamadı.";
            }
            break;
        }

        if (pruneIdleOnly) {
            if (m_scanner.unknownPruneKeptCount == 0) {
                for (auto& blk : m_scanner.unknownSnapshot) {
                    if (!blk.prevMask.empty()) {
                        blk.stableMask = blk.prevMask;
                    }
                }
                m_scanner.unknownPruneKeptCount = m_scanner.prevCandidateCount;
                m_scanner.lastNarrowEmpty = true;
                m_scanner.statusMessage =
                    "Sabit kalan slot: 0! Önceki maske geri yüklendi — hareket/hasar yokken tekrar 'Aynı' veya 'Değişti' deneyin.";
                AddLog("[BİLİNMEYEN AYNI BOŞ] Süre=" +
                       std::to_string(static_cast<unsigned long long>(GetTickCount64() - m_scanner.scanStepStartMs)) +
                       "ms | 0 slot -> önceki stableMask geri yüklendi.");
            } else {
                m_scanner.lastNarrowEmpty = false;
                char msg[192]{};
                std::snprintf(
                    msg,
                    sizeof(msg),
                    "Oynaklar elendi! Sabit kalan slot: %zu. Şimdi hasar alıp 'Azaldı' veya şifreliyse 'Değişti' basın!",
                    m_scanner.unknownPruneKeptCount);
                m_scanner.statusMessage = msg;
                char logBuf[192]{};
                std::snprintf(logBuf, sizeof(logBuf),
                              "[BİLİNMEYEN AYNI BİTTİ] Süre=%llums | SabitSlot=%zu",
                              static_cast<unsigned long long>(GetTickCount64() - m_scanner.scanStepStartMs),
                              m_scanner.unknownPruneKeptCount);
                AddLog(logBuf);
            }
        } else if (m_scanner.unknownMaskOnlyPass) {
            m_scanner.unknownMaskOnlyPass = false;
            if (m_scanner.unknownPruneKeptCount == 0) {
                for (auto& blk : m_scanner.unknownSnapshot) {
                    if (!blk.prevMask.empty()) {
                        blk.stableMask = blk.prevMask;
                    }
                }
                m_scanner.unknownPruneKeptCount = m_scanner.prevCandidateCount;
                m_scanner.lastNarrowEmpty = true;
                m_scanner.statusMessage =
                    "Tam bellek maskesi: 0 slot kaldı! Önceki maske geri yüklendi.";
                AddLog("[BİLİNMEYEN MASKE TAŞMA BOŞ] Süre=" +
                       std::to_string(static_cast<unsigned long long>(GetTickCount64() - m_scanner.scanStepStartMs)) +
                       "ms | 0 slot -> önceki stableMask geri yüklendi.");
            } else {
                m_scanner.lastNarrowEmpty = false;
                char msg[224]{};
                std::snprintf(
                    msg,
                    sizeof(msg),
                    "Tam bellek maskesi güncellendi (kalan slot: %zu). Hasar almadan '1. Aynı' veya tekrar hasar alıp 'Azaldı / Değişti' basın!",
                    m_scanner.unknownPruneKeptCount);
                m_scanner.statusMessage = msg;
                char logBuf[192]{};
                std::snprintf(logBuf, sizeof(logBuf),
                              "[BİLİNMEYEN MASKE TAŞMA BİTTİ] Süre=%llums | KalanSlot=%zu",
                              static_cast<unsigned long long>(GetTickCount64() - m_scanner.scanStepStartMs),
                              m_scanner.unknownPruneKeptCount);
                AddLog(logBuf);
            }
        } else if (!m_scanner.candidates.empty()) {
            m_scanner.ReleaseUnknownSnapshot();
            m_scanner.lastNarrowEmpty = false;
            if (m_scanner.candidates.size() <= 50000u) {
                M2BotLogic::SortScanCandidatesForDisplay(m_scanner.candidates, !m_scanner.encryptedScanMode);
            }
            char msg[192]{};
            if (m_scanner.candidates.size() > 100000u) {
                std::snprintf(
                    msg,
                    sizeof(msg),
                    "Değişen sonuç: %zu (100k+ -> Hasar almadan 'Aynı' veya tekrar hasar alıp 'Değişti/Azaldı' basın)",
                    m_scanner.candidates.size());
            } else {
                std::snprintf(
                    msg,
                    sizeof(msg),
                    "Değişen sonuç: %zu (Şimdi 'Canlı Hasar İzle' butonuna basıp 1 hasar alın!)",
                    m_scanner.candidates.size());
            }
            m_scanner.statusMessage = msg;
            AddLog("[BİLİNMEYEN FARK BİTTİ] Süre=" +
                   std::to_string(static_cast<unsigned long long>(GetTickCount64() - m_scanner.scanStepStartMs)) +
                   "ms | Aday=" + std::to_string(m_scanner.candidates.size()) +
                   " | " + SummarizeCandidatesBrief(m_scanner.candidates, 5));
            if (m_scanner.candidates.size() <= 4096) {
                m_wizard.candidateProfiles.clear();
                m_wizard.profCandidateCountSnapshot = 0;
            }
        } else {
            m_scanner.unknownPruneKeptCount = m_scanner.prevCandidateCount;
            m_scanner.lastNarrowEmpty = true;
            m_scanner.statusMessage =
                "Değişen sonuç: 0! Önceki anlık görüntü korundu (şifreliyse 'Azaldı' yerine 'Değişti' deneyin!).";
            AddLog("[BİLİNMEYEN FARK BİTTİ] Sonuç=0 -> anlık görüntü korundu (Süre=" +
                   std::to_string(static_cast<unsigned long long>(GetTickCount64() - m_scanner.scanStepStartMs)) + "ms)");
        }
        m_scanner.scanning = false;
        m_scanner.phase = ScannerState::ScanPhase::Idle;
        if (m_wizard.itemToggleGuideStep == 2) {
            m_wizard.itemToggleGuideStep = 3;
        } else if (m_wizard.itemToggleGuideStep == 3) {
            m_wizard.itemToggleGuideStep = 4;
        } else if (m_wizard.itemToggleGuideStep == 4 && !m_scanner.hasUnknownSnapshot &&
                   !m_scanner.candidates.empty() && m_scanner.candidates.size() <= 100000u) {
            m_wizard.itemToggleGuideStep = 5;
        }
        break;
    }

    case ScannerState::ScanPhase::Narrowing: {
        const float narrowTol = (cmpMode == M2BotLogic::ScanCompareMode::Exact)
            ? M2BotLogic::ComputeExactScanFloatTolerance(
                  valType,
                  m_scanner.floatTolerance,
                  m_scanner.targetHasInt,
                  m_scanner.fastAlignedManual,
                  m_scanner.autoHpMode,
                  m_scanner.targetU32)
            : m_scanner.floatTolerance;
        auto getCandReadBytes = [&](const M2BotLogic::ScanCandidate& c) -> size_t {
            if (c.detectedType == M2BotLogic::ScanValueType::AsciiText ||
                valType == M2BotLogic::ScanValueType::AsciiText) {
                return 16u;
            }
            if (c.detectedType == M2BotLogic::ScanValueType::Float64 ||
                valType == M2BotLogic::ScanValueType::Float64) {
                return 8u;
            }
            if (c.detectedType == M2BotLogic::ScanValueType::UInt16 ||
                valType == M2BotLogic::ScanValueType::UInt16) {
                return 2u;
            }
            return 4u;
        };
        auto evaluateDecodedCandidate = [&](const M2BotLogic::ScanCandidate& prev,
                                            uint32_t newU32,
                                            float newF32,
                                            double newF64,
                                            uint64_t raw8,
                                            size_t readBytes) {
            bool keepCandidate = false;
            if (m_scanner.encryptedScanMode &&
                (cmpMode == M2BotLogic::ScanCompareMode::Changed ||
                 cmpMode == M2BotLogic::ScanCompareMode::Unchanged)) {
                if (readBytes == 8u) {
                    uint64_t prev64 = 0;
                    std::memcpy(&prev64, &prev.rawDouble, sizeof(prev64));
                    keepCandidate = (cmpMode == M2BotLogic::ScanCompareMode::Changed)
                        ? (raw8 != prev64)
                        : (raw8 == prev64);
                } else if (readBytes == 2u) {
                    const uint16_t prev16 = static_cast<uint16_t>(prev.rawUInt32 & 0xFFFFu);
                    const uint16_t cur16 = static_cast<uint16_t>(newU32 & 0xFFFFu);
                    keepCandidate = (cmpMode == M2BotLogic::ScanCompareMode::Changed)
                        ? (cur16 != prev16)
                        : (cur16 == prev16);
                } else {
                    keepCandidate = (cmpMode == M2BotLogic::ScanCompareMode::Changed)
                        ? (newU32 != prev.rawUInt32)
                        : (newU32 == prev.rawUInt32);
                }
            } else {
                keepCandidate = M2BotLogic::EvaluateScanCandidate(
                    prev, valType, cmpMode, newU32, newF32,
                    m_scanner.targetU32, m_scanner.targetF32, narrowTol,
                    newF64, m_scanner.targetHasInt);
            }

            if (keepCandidate) {
                M2BotLogic::ScanCandidate updated = prev;
                updated.rawUInt32 = newU32;
                updated.rawFloat = newF32;
                updated.rawDouble = newF64;
                m_scanner.nextCandidates.push_back(updated);
            }
        };
        auto evaluateOneCandidate = [&](const M2BotLogic::ScanCandidate& prev,
                                        uint64_t raw8,
                                        size_t readBytes) {
            uint32_t newU32 = static_cast<uint32_t>(raw8 & 0xFFFFFFFFULL);
            if (readBytes == 2u) {
                newU32 &= 0xFFFFu;
            }
            float newF32 = 0.0f;
            std::memcpy(&newF32, &raw8, sizeof(newF32));
            double newF64 = 0.0;
            std::memcpy(&newF64, &raw8, sizeof(newF64));
            evaluateDecodedCandidate(prev, newU32, newF32, newF64, raw8, readBytes);
        };

        constexpr size_t kNarrowBatchBytes = 65536u;
        while (m_scanner.candidateIdx < m_scanner.candidates.size()) {
            const uint64_t batchStartAddr = m_scanner.candidates[m_scanner.candidateIdx].address;
            size_t batchEndIdx = m_scanner.candidateIdx;
            uint64_t batchEndAddr = batchStartAddr + getCandReadBytes(m_scanner.candidates[batchEndIdx]);
            ++batchEndIdx;

            while (batchEndIdx < m_scanner.candidates.size()) {
                const auto& nxt = m_scanner.candidates[batchEndIdx];
                if (nxt.address < batchStartAddr) {
                    break;
                }
                const size_t nxtBytes = getCandReadBytes(nxt);
                const uint64_t nxtEnd = nxt.address + nxtBytes;
                if (nxtEnd - batchStartAddr > kNarrowBatchBytes) {
                    break;
                }
                if (nxtEnd > batchEndAddr) {
                    batchEndAddr = nxtEnd;
                }
                ++batchEndIdx;
            }

            const size_t batchSpan = static_cast<size_t>(batchEndAddr - batchStartAddr);
            m_scanner.chunkBuffer.resize(batchSpan);
            const bool batchOk = (batchSpan > 0) &&
                memory.ReadBytes(batchStartAddr, m_scanner.chunkBuffer.data(), batchSpan);

            if (batchOk) {
                for (size_t i = m_scanner.candidateIdx; i < batchEndIdx; ++i) {
                    const auto& prev = m_scanner.candidates[i];
                    const size_t readBytes = getCandReadBytes(prev);
                    const size_t relOff = static_cast<size_t>(prev.address - batchStartAddr);
                    if (readBytes == 16u) {
                        uint32_t newU32 = 0;
                        if (relOff < batchSpan &&
                            M2BotLogic::DecodeHpFromBytes(m_scanner.chunkBuffer.data() + relOff,
                                                          std::min<size_t>(16u, batchSpan - relOff), 4, newU32)) {
                            evaluateDecodedCandidate(prev, newU32, static_cast<float>(newU32), 0.0, newU32, 16u);
                        }
                    } else if (relOff + readBytes <= batchSpan) {
                        uint64_t raw8 = 0;
                        std::memcpy(&raw8, m_scanner.chunkBuffer.data() + relOff, readBytes);
                        evaluateOneCandidate(prev, raw8, readBytes);
                    }
                }
                m_scanner.candidateIdx = batchEndIdx;
            } else {
                while (m_scanner.candidateIdx < batchEndIdx) {
                    const auto& prev = m_scanner.candidates[m_scanner.candidateIdx];
                    const size_t readBytes = getCandReadBytes(prev);
                    if (readBytes == 16u) {
                        uint8_t abuf[16]{};
                        size_t aLen = 0;
                        uint32_t newU32 = 0;
                        if (ReadHpBytesFromMemory(memory, prev.address, 4, abuf, aLen) &&
                            M2BotLogic::DecodeHpFromBytes(abuf, aLen, 4, newU32)) {
                            evaluateDecodedCandidate(prev, newU32, static_cast<float>(newU32), 0.0, newU32, 16u);
                        }
                    } else {
                        uint64_t raw8 = 0;
                        if (memory.ReadBytes(prev.address, &raw8, readBytes)) {
                            evaluateOneCandidate(prev, raw8, readBytes);
                        }
                    }
                    ++m_scanner.candidateIdx;
                    if ((m_scanner.candidateIdx & 255) == 0 && (GetTickCount64() - startTick) >= 64ULL) {
                        return;
                    }
                }
            }

            if ((GetTickCount64() - startTick) >= 64ULL) {
                return;
            }
        }

        m_scanner.candidates = std::move(m_scanner.nextCandidates);
        m_scanner.nextCandidates.clear();
        m_scanner.ClearCandidateLiveStats();
        m_scanner.scanning = false;
        m_scanner.phase = ScannerState::ScanPhase::Idle;
        if (m_scanner.candidates.empty()) {
            m_scanner.lastNarrowEmpty = true;
            m_scanner.statusMessage =
                "Sonuç 0! 'Geri Al' ile dönüp 'Canlı Hasar İzle' kullanın (regen hızlıysa alt-tab'da kaçabilir) veya 'Değişti' deneyin.";
            AddLog("[DARALTMA BİTTİ] Süre=" +
                   std::to_string(static_cast<unsigned long long>(GetTickCount64() - m_scanner.scanStepStartMs)) +
                   "ms | " + std::to_string(m_scanner.prevCandidateCount) + " -> 0 aday!");
        } else {
            m_scanner.lastNarrowEmpty = false;
            if (m_scanner.candidates.size() <= 50000u) {
                M2BotLogic::SortScanCandidatesForDisplay(
                    m_scanner.candidates,
                    m_scanner.targetHasInt || m_scanner.targetU32 > 0u || m_scanner.initialTargetU32 > 0u);
            }
            char msg[96]{};
            std::snprintf(msg, sizeof(msg), "Daraltılan sonuç: %zu", m_scanner.candidates.size());
            m_scanner.statusMessage = msg;
            AddLog("[DARALTMA BİTTİ] Süre=" +
                   std::to_string(static_cast<unsigned long long>(GetTickCount64() - m_scanner.scanStepStartMs)) +
                   "ms | " + std::to_string(m_scanner.prevCandidateCount) + " -> " +
                   std::to_string(m_scanner.candidates.size()) + " | " +
                   SummarizeCandidatesBrief(m_scanner.candidates, 5));
            if (m_scanner.candidates.size() <= 4096) {
                m_wizard.candidateProfiles.clear();
                m_wizard.profCandidateCountSnapshot = 0;
            }
            if (m_wizard.itemToggleGuideStep == 4 && m_scanner.candidates.size() <= 100000u) {
                m_wizard.itemToggleGuideStep = 5;
            }
            if (m_wizard.autoStartStepWatchKind >= 0 && m_scanner.candidates.size() <= 100000u) {
                const int wk = m_wizard.autoStartStepWatchKind;
                m_wizard.autoStartStepWatchKind = -1;
                StartWizardStepWatch(wk, nowMs);
                if (m_wizard.itemToggleGuideStep == 5) {
                    m_wizard.itemToggleGuideStep = 6;
                }
            }
        }
        break;
    }

    case ScannerState::ScanPhase::AutoWatch: {
        if (m_wizard.autoTracks.empty()) {
            CancelAutoHpDiscovery();
            break;
        }
        if (m_wizard.autoCursor == 0 && !m_wizard.autoWatchTimer.TryConsume(nowMs, 60)) {
            return;
        }
        constexpr ULONGLONG kAutoWatchBudgetMs = 28;

        while (m_wizard.autoCursor < m_wizard.autoTracks.size()) {
            while (m_wizard.autoCursor < m_wizard.autoTracks.size() &&
                   m_wizard.autoTracks[m_wizard.autoCursor].eliminated) {
                ++m_wizard.autoCursor;
            }
            if (m_wizard.autoCursor >= m_wizard.autoTracks.size()) {
                break;
            }

            auto trackReadBytes = [](M2BotLogic::ScanValueType t) -> uint64_t {
                if (t == M2BotLogic::ScanValueType::AsciiText) return 16ULL;
                if (t == M2BotLogic::ScanValueType::Float64) return 8ULL;
                if (t == M2BotLogic::ScanValueType::UInt16) return 2ULL;
                return 4ULL;
            };
            const size_t groupStart = m_wizard.autoCursor;
            const uint64_t readStart = m_wizard.autoTracks[groupStart].address;
            uint64_t readEnd = readStart + trackReadBytes(m_wizard.autoTracks[groupStart].detectedType);
            size_t groupEnd = groupStart + 1;

            while (groupEnd < m_wizard.autoTracks.size()) {
                const auto& next = m_wizard.autoTracks[groupEnd];
                const uint64_t itemEnd = next.address + trackReadBytes(next.detectedType);
                if (itemEnd <= readEnd) {
                    ++groupEnd;
                    continue;
                }
                if (next.address > readEnd && (next.address - readEnd) > 4096ULL) {
                    break;
                }
                if ((itemEnd - readStart) > 65536ULL) {
                    break;
                }
                readEnd = itemEnd;
                ++groupEnd;
            }

            const size_t batchLen = static_cast<size_t>(readEnd - readStart);
            m_scanner.chunkBuffer.resize(batchLen);
            if (memory.ReadBytes(readStart, m_scanner.chunkBuffer.data(), batchLen)) {
                for (size_t i = groupStart; i < groupEnd; ++i) {
                    auto& tr = m_wizard.autoTracks[i];
                    if (tr.eliminated) {
                        continue;
                    }
                    const size_t needBytes = static_cast<size_t>(trackReadBytes(tr.detectedType));
                    const size_t off = static_cast<size_t>(tr.address - readStart);
                    if (tr.detectedType == M2BotLogic::ScanValueType::AsciiText) {
                        uint32_t u32 = 0;
                        if (off < batchLen &&
                            M2BotLogic::DecodeHpFromBytes(m_scanner.chunkBuffer.data() + off,
                                                          std::min<size_t>(16u, batchLen - off), 4, u32)) {
                            M2BotLogic::UpdateAutoHpTrackSample(tr, u32, static_cast<float>(u32), 0.0);
                        }
                    } else if (off + needBytes <= batchLen) {
                        uint32_t u32 = 0;
                        float f32 = 0.0f;
                        double f64 = 0.0;
                        if (needBytes == 2u) {
                            uint16_t u16 = 0;
                            std::memcpy(&u16, m_scanner.chunkBuffer.data() + off, sizeof(u16));
                            u32 = u16;
                        } else {
                            std::memcpy(&u32, m_scanner.chunkBuffer.data() + off, sizeof(u32));
                            std::memcpy(&f32, m_scanner.chunkBuffer.data() + off, sizeof(f32));
                            if (needBytes == 8u) {
                                std::memcpy(&f64, m_scanner.chunkBuffer.data() + off, sizeof(f64));
                            }
                        }
                        M2BotLogic::UpdateAutoHpTrackSample(tr, u32, f32, f64);
                    }
                }
            } else {
                // Toplu okuma sayfa/koruma sinirina denk gelirse tek tek okuyarak gercek HP'yi asla atlama
                for (size_t i = groupStart; i < groupEnd; ++i) {
                    auto& tr = m_wizard.autoTracks[i];
                    if (tr.eliminated) {
                        continue;
                    }
                    if (tr.detectedType == M2BotLogic::ScanValueType::AsciiText) {
                        uint8_t abuf[16]{};
                        size_t aLen = 0;
                        uint32_t u32 = 0;
                        if (ReadHpBytesFromMemory(memory, tr.address, 4, abuf, aLen) &&
                            M2BotLogic::DecodeHpFromBytes(abuf, aLen, 4, u32)) {
                            M2BotLogic::UpdateAutoHpTrackSample(tr, u32, static_cast<float>(u32), 0.0);
                        }
                        continue;
                    }
                    uint64_t raw8 = 0;
                    const size_t readSz = static_cast<size_t>(trackReadBytes(tr.detectedType));
                    if (memory.ReadBytes(tr.address, &raw8, readSz)) {
                        uint32_t u32 = (readSz == 2u)
                            ? static_cast<uint32_t>(raw8 & 0xFFFFULL)
                            : static_cast<uint32_t>(raw8 & 0xFFFFFFFFULL);
                        float f32 = 0.0f;
                        double f64 = 0.0;
                        if (readSz >= 4u) {
                            std::memcpy(&f32, &raw8, sizeof(f32));
                        }
                        if (readSz == 8u) {
                            std::memcpy(&f64, &raw8, sizeof(f64));
                        }
                        M2BotLogic::UpdateAutoHpTrackSample(tr, u32, f32, f64);
                    }
                }
            }
            m_wizard.autoCursor = groupEnd;

            if ((GetTickCount64() - startTick) >= kAutoWatchBudgetMs) {
                return;
            }
        }

        // Bir tam tarama turu tamamlandi: istatistikleri topla, adaylari puanla, komsuluk sinyallerini ekle
        m_wizard.autoCursor = 0;
        size_t droppedTrackCount = 0;
        size_t increasedOnlyTrackCount = 0;
        size_t eliminatedTrackCount = 0;
        for (const auto& tr : m_wizard.autoTracks) {
            if (tr.eliminated) {
                ++eliminatedTrackCount;
            } else if (tr.decreaseCount > 0) {
                ++droppedTrackCount;
            } else if (tr.increaseCount > 0) {
                ++increasedOnlyTrackCount;
            }
        }
        m_wizard.autoLiveDroppedCount = droppedTrackCount;
        m_wizard.autoRanked = M2BotLogic::RankAutoHpTracks(m_wizard.autoTracks, 64);
        {
            char dv[192]{};
            std::snprintf(
                dv,
                sizeof(dv),
                "İzlenen: %zu | Düşen: %zu | Artan: %zu | Elenen: %zu | En iyi: %zu",
                m_wizard.autoTracks.size(),
                droppedTrackCount,
                increasedOnlyTrackCount,
                eliminatedTrackCount,
                m_wizard.autoRanked.size());
            m_wizard.diagValueSummary = dv;
        }
        if (!m_wizard.autoRanked.empty()) {
            std::vector<uint8_t> neighBuf(0x1800, 0);
            for (auto& item : m_wizard.autoRanked) {
                const uint64_t backSpan = std::min<uint64_t>(item.track.address, 0xC00ULL);
                const uint64_t bufBase = item.track.address - backSpan;
                if (readNeighborhoodWithPages(bufBase, item.track.address, neighBuf)) {
                    const int hpType = M2BotLogic::ScanValueTypeToHpEncoding(item.track.detectedType);
                    const auto prof = M2BotLogic::ScoreValueCandidateNeighborhood(
                        item.track.address,
                        item.track.lastU32,
                        hpType,
                        bufBase,
                        neighBuf.data(),
                        neighBuf.size(),
                        m_wizard.userMaxHpHint,
                        m_wizard.userSpHint,
                        (item.track.decreaseCount + item.track.increaseCount) >= 14u,
                        item.track.isModuleStatic);
                    if (item.siblingMaxHpAddress == 0 && prof.matchedUserMaxHp && prof.siblingMaxHpAddr != 0) {
                        item.siblingMaxHpAddress = prof.siblingMaxHpAddr;
                        item.score += 450;
                    } else if (prof.matchedUserMaxHp) {
                        item.score += 320;
                    } else if (prof.hasSiblingMaxHp) {
                        item.score += 140;
                    }
                    if (prof.matchedUserSp) {
                        item.score += 320;
                    }
                    if (prof.hasCoordPair) {
                        item.score += 280;
                    }
                }
            }
            std::sort(m_wizard.autoRanked.begin(), m_wizard.autoRanked.end(),
                      [](const M2BotLogic::AutoHpScoredCandidate& a, const M2BotLogic::AutoHpScoredCandidate& b) {
                          if (a.score != b.score) return a.score > b.score;
                          return a.track.address < b.track.address;
                      });
            if (m_wizard.autoRanked.size() > 32u) {
                m_wizard.autoRanked.resize(32u);
            }
        }

        m_scanner.candidates.clear();
        for (const auto& item : m_wizard.autoRanked) {
            M2BotLogic::ScanCandidate cand{};
            cand.address = item.track.address;
            cand.rawUInt32 = item.track.lastU32;
            cand.rawFloat = item.track.lastF32;
            cand.rawDouble = item.track.lastF64;
            cand.isModuleStatic = item.track.isModuleStatic;
            cand.moduleRva = item.track.moduleRva;
            cand.detectedType = item.track.detectedType;
            m_scanner.candidates.push_back(cand);
        }

        const uint64_t elapsedMs = (nowMs >= m_wizard.autoStartMs) ? (nowMs - m_wizard.autoStartMs) : 0;
        const bool wasSp = (m_wizard.autoDiscoveryKind == 1);
        const bool hasRanked = !m_wizard.autoRanked.empty();
        bool anyDroppedRanked = false;
        for (const auto& r : m_wizard.autoRanked) {
            if (r.track.decreaseCount >= 1) {
                anyDroppedRanked = true;
                break;
            }
        }

        if (hasRanked && M2BotLogic::ShouldAutoLockHpCandidate(m_wizard.autoRanked[0])) {
            if (m_wizard.autoFirstSignalMs == 0) {
                m_wizard.autoFirstSignalMs = nowMs;
            }
            const auto& top = m_wizard.autoRanked[0];
            const uint64_t sinceSignal = (nowMs >= m_wizard.autoFirstSignalMs) ? (nowMs - m_wizard.autoFirstSignalMs) : 0;
            const bool hasClearSignal =
                (top.track.decreaseCount >= 2) ||
                (top.track.decreaseCount >= 1 && (top.track.increaseCount >= 1 || top.siblingMaxHpAddress != 0));
            const bool smallValueNoSibling =
                (top.siblingMaxHpAddress == 0) &&
                (wasSp || m_wizard.autoInitialTargetU32 < 10000u);
            const bool readyStrong = (elapsedMs >= 2500ULL && top.score >= 780 &&
                                      top.siblingMaxHpAddress != 0 &&
                                      top.track.decreaseCount >= 2 && sinceSignal >= 2200ULL);
            const bool readyModerate = smallValueNoSibling
                ? (elapsedMs >= 4500ULL && hasClearSignal && top.score >= 650 &&
                   top.track.decreaseCount <= 6 && sinceSignal >= 4500ULL)
                : (elapsedMs >= 3000ULL && hasClearSignal && top.score >= 560 && sinceSignal >= 3200ULL);
            if (readyStrong || readyModerate) {
                CommitAutoHpDiscovery(memory);
                break;
            }

            char msg[176]{};
            std::snprintf(
                msg,
                sizeof(msg),
                wasSp
                    ? "[Otomatik SP Takip] SP düşüşü doğrulaması (Skor: %d, Aday: %zu)..."
                    : "[Analitik Takip] HP düşüşü doğrulaması (Skor: %d, Aday: %zu)...",
                top.score,
                m_wizard.autoRanked.size());
            m_scanner.statusMessage = msg;
            m_wizard.diagStageSummary = msg;
        } else if (hasRanked && M2BotLogic::ShouldCommitAutoHpFallback(m_wizard.autoRanked[0])) {
            m_wizard.autoFirstSignalMs = 0;
            if (m_wizard.autoFirstDropAnyMs == 0) {
                m_wizard.autoFirstDropAnyMs = nowMs;
            }
            const uint64_t sinceDrop = (nowMs >= m_wizard.autoFirstDropAnyMs) ? (nowMs - m_wizard.autoFirstDropAnyMs) : 0;
            if ((elapsedMs >= 8000ULL && sinceDrop >= 6000ULL) || elapsedMs >= 60000ULL) {
                CommitAutoHpDiscovery(memory);
                break;
            }
            char msg[176]{};
            std::snprintf(
                msg,
                sizeof(msg),
                wasSp
                    ? "[Otomatik SP Takip %.0fs] %zu adayda 1 SP düşüşü görüldü (Skor: %d) - 1 skill daha basın veya bekleyin..."
                    : "[Analitik Takip %.0fs] %zu adayda 1 HP düşüşü görüldü (Skor: %d) - 1 hasar daha alın veya bekleyin...",
                static_cast<double>(elapsedMs) / 1000.0,
                m_wizard.autoRanked.size(),
                m_wizard.autoRanked[0].score);
            m_scanner.statusMessage = msg;
            m_wizard.diagStageSummary = msg;
        } else if (elapsedMs >= 60000ULL) {
            const size_t watchedCount = m_wizard.autoTracks.size();
            if (hasRanked) {
                // Skor esigini gecemeyen parazitleri otomatik atama; tabloda goster ki kullanici isterse secip inceleyebilsin
                m_wizard.ReleaseAutoTracks();
                m_wizard.autoPipelineActive = false;
                m_scanner.scanning = false;
                m_scanner.autoHpMode = false;
                m_scanner.phase = ScannerState::ScanPhase::Idle;
                char msg[224]{};
                std::snprintf(
                    msg,
                    sizeof(msg),
                    wasSp
                        ? "60 sn içinde net SP düşüşü doğrulanamadı (%zu hareketli aday tabloda, en iyi skor: %d)."
                        : "60 sn içinde net HP düşüşü doğrulanamadı (%zu hareketli aday tabloda, en iyi skor: %d).",
                    m_wizard.autoRanked.size(),
                    m_wizard.autoRanked[0].score);
                m_scanner.statusMessage = msg;
                m_wizard.diagStageSummary = msg;
            } else {
                CancelAutoHpDiscovery();
                m_scanner.lastNarrowEmpty = true;
                char msg[280]{};
                std::snprintf(
                    msg,
                    sizeof(msg),
                    wasSp
                        ? "60 sn içinde %zu adreste (%u) SP düşüşü görülmedi (Düşen:%zu Artan:%zu Elenen:%zu). Skill basıp tekrar veya '3. Skill Bastım -> SP Bul' deneyin."
                        : "60 sn içinde %zu adreste (%u) HP düşüşü görülmedi (Düşen:%zu Artan:%zu Elenen:%zu). Değer şifreliyse 'Yürüyerek X/Y Otonom' veya 'Bilinmeyen İlk -> Değişti' deneyin.",
                    watchedCount,
                    m_wizard.autoInitialTargetU32,
                    droppedTrackCount,
                    increasedOnlyTrackCount,
                    eliminatedTrackCount);
                m_scanner.statusMessage = msg;
                m_wizard.diagStageSummary = msg;
            }
        } else {
            m_wizard.autoFirstSignalMs = 0;
            m_wizard.autoFirstDropAnyMs = 0;
            char msg[192]{};
            if (hasRanked && anyDroppedRanked) {
                std::snprintf(
                    msg,
                    sizeof(msg),
                    wasSp
                        ? "[Otomatik SP Takip %.0fs] Arka plan oynaması (%zu aday) - Şimdi SKİLL basın..."
                        : "[Analitik Takip %.0fs] Zayıf/arka plan oynaması (%zu aday, Skor:%d) - Şimdi HASAR alın...",
                    static_cast<double>(elapsedMs) / 1000.0,
                    m_wizard.autoRanked.size(),
                    m_wizard.autoRanked[0].score);
            } else if (hasRanked) {
                std::snprintf(
                    msg,
                    sizeof(msg),
                    wasSp
                        ? "[Otomatik SP Takip %.0fs] %zu adres oynadı, SKİLL basmanız bekleniyor..."
                        : "[Analitik Takip %.0fs] %zu adres oynadı, HASAR almanız bekleniyor...",
                    static_cast<double>(elapsedMs) / 1000.0,
                    m_wizard.autoRanked.size());
            } else {
                std::snprintf(
                    msg,
                    sizeof(msg),
                    wasSp
                        ? "[Otomatik SP Takip %.0fs] %zu adres izleniyor - Şimdi oyunda skill kullanın..."
                        : "[Otomatik Takip %.0fs] %zu adres izleniyor - Şimdi oyunda hasar alın (HP düşüşü bekleniyor)...",
                    static_cast<double>(elapsedMs) / 1000.0,
                    m_wizard.autoTracks.size());
            }
            m_scanner.statusMessage = msg;
        }
        break;
    }

    case ScannerState::ScanPhase::Idle:
    default:
        m_scanner.scanning = false;
        break;
    }
    } catch (const std::bad_alloc&) {
        m_scanner.ReleaseUnknownSnapshot();
        m_scanner.ClearUndoHistory();
        m_scanner.nextCandidates.clear();
        m_scanner.nextCandidates.shrink_to_fit();
        m_scanner.chunkBuffer.clear();
        m_scanner.chunkBuffer.shrink_to_fit();
        m_wizard.ReleaseAutoTracks();
        m_scanner.scanning = false;
        m_scanner.phase = ScannerState::ScanPhase::Idle;
        m_scanner.statusMessage = "Yetersiz RAM (bad_alloc): Tarama güvenli şekilde durduruldu.";
        AddLog("[BELLEK] StepValueScan bad_alloc - bellek tamponları serbest bırakıldı.");
    }
}

void GameAutomationEngine::RefreshTopScanCandidates(const MemoryManager& memory, uint64_t nowMs) {
    if (!m_scanner.scanning && !m_scanner.candidates.empty() &&
        m_scanner.liveRefreshTimer.TryConsume(nowMs, 200)) {
        const size_t limit = std::min<size_t>(m_scanner.candidates.size(), 100);
        const bool firstInit = (m_scanner.candVolatileFlags.size() != limit);
        if (firstInit) {
            m_scanner.candVolatileFlags.assign(limit, 0);
            m_scanner.candLastLiveU32.assign(limit, 0);
            m_scanner.candMinLiveU32.assign(limit, 0);
            m_scanner.candLastLiveNum.assign(limit, 0.0);
            m_scanner.candMinLiveNum.assign(limit, 0.0);
            m_scanner.candFlipCounts.assign(limit, 0);
            m_scanner.candPrevDir.assign(limit, 0);
            m_scanner.candSawDrop.assign(limit, 0);
        }
        for (size_t i = 0; i < limit; ++i) {
            auto& cand = m_scanner.candidates[i];
            const auto effDispType = (m_scanner.valueTypeIdx == 2 || m_scanner.valueTypeIdx == 5)
                ? cand.detectedType
                : M2BotLogic::ComboIndexToScanValueType(m_scanner.valueTypeIdx);
            bool liveReadOk = false;
            if (effDispType == M2BotLogic::ScanValueType::AsciiText ||
                cand.detectedType == M2BotLogic::ScanValueType::AsciiText) {
                uint8_t abuf[16]{};
                size_t aLen = 0;
                uint32_t decoded = 0;
                if (ReadHpBytesFromMemory(memory, cand.address, 4, abuf, aLen) &&
                    M2BotLogic::DecodeHpFromBytes(abuf, aLen, 4, decoded)) {
                    cand.rawUInt32 = decoded;
                    cand.rawFloat = static_cast<float>(decoded);
                    liveReadOk = true;
                }
            } else {
                uint64_t raw8 = 0;
                const size_t bytes = (cand.detectedType == M2BotLogic::ScanValueType::Float64) ? 8u : 4u;
                if (memory.ReadBytes(cand.address, &raw8, bytes)) {
                    cand.rawUInt32 = static_cast<uint32_t>(raw8 & 0xFFFFFFFFULL);
                    if (cand.detectedType == M2BotLogic::ScanValueType::UInt16) {
                        cand.rawUInt32 &= 0xFFFFu;
                    }
                    std::memcpy(&cand.rawFloat, &raw8, sizeof(float));
                    if (bytes == 8u) {
                        std::memcpy(&cand.rawDouble, &raw8, sizeof(double));
                    }
                    liveReadOk = true;
                }
            }
            if (liveReadOk) {

                if (m_scanner.encryptedScanMode) {
                    const uint32_t curRaw = cand.rawUInt32;
                    if (firstInit) {
                        m_scanner.candLastLiveU32[i] = curRaw;
                        m_scanner.candMinLiveU32[i] = curRaw;
                    } else if (curRaw != m_scanner.candLastLiveU32[i]) {
                        if (m_scanner.candFlipCounts[i] < 0xFFFFu) {
                            ++m_scanner.candFlipCounts[i];
                        }
                        if (m_scanner.candFlipCounts[i] >= 8u) {
                            m_scanner.candVolatileFlags[i] = 1;
                            m_scanner.candSawDrop[i] = 0;
                        } else {
                            m_scanner.candSawDrop[i] = 1;
                            m_scanner.candMinLiveU32[i] = curRaw;
                        }
                        m_scanner.candLastLiveU32[i] = curRaw;
                    }
                    continue;
                }

                const bool isFloatLike =
                    (effDispType == M2BotLogic::ScanValueType::Float32 ||
                     effDispType == M2BotLogic::ScanValueType::Float64);
                if (isFloatLike) {
                    const double curNum = (effDispType == M2BotLogic::ScanValueType::Float64)
                        ? cand.rawDouble
                        : static_cast<double>(cand.rawFloat);
                    if (!std::isfinite(curNum) || curNum < -1.0 || curNum > 200000000.0) {
                        m_scanner.candVolatileFlags[i] = 1;
                    } else {
                        if (m_scanner.initialTargetU32 > 0u) {
                            const double saneCeil = std::max<double>(
                                static_cast<double>(m_scanner.initialTargetU32) * 3.0,
                                static_cast<double>(m_scanner.initialTargetU32) + 5000.0);
                            if (curNum > saneCeil) {
                                m_scanner.candVolatileFlags[i] = 1;
                            }
                        }
                        if (firstInit) {
                            m_scanner.candLastLiveNum[i] = curNum;
                            m_scanner.candMinLiveNum[i] = curNum;
                            m_scanner.candLastLiveU32[i] = static_cast<uint32_t>(std::max<long long>(0LL, std::llround(curNum)));
                            m_scanner.candMinLiveU32[i] = m_scanner.candLastLiveU32[i];
                        } else {
                            const double prevNum = m_scanner.candLastLiveNum[i];
                            const double eps = (std::abs(prevNum) <= 2.0) ? 0.0005 : 0.02;
                            if (std::abs(curNum - prevNum) > eps) {
                                const int8_t dir = (curNum > prevNum) ? 1 : -1;
                                if (m_scanner.candPrevDir[i] != 0 && dir != m_scanner.candPrevDir[i] &&
                                    m_scanner.candFlipCounts[i] < 0xFFFFu) {
                                    ++m_scanner.candFlipCounts[i];
                                }
                                m_scanner.candPrevDir[i] = dir;
                                if ((prevNum >= 100.0 && curNum >= 0.0 &&
                                     M2BotLogic::IsWildHpStepJump(static_cast<uint64_t>(prevNum), static_cast<uint64_t>(curNum))) ||
                                    m_scanner.candFlipCounts[i] >= 4u) {
                                    m_scanner.candVolatileFlags[i] = 1;
                                    m_scanner.candSawDrop[i] = 0;
                                } else if (curNum > 0.0005 && curNum + eps < prevNum) {
                                    m_scanner.candSawDrop[i] = 1;
                                    if (m_scanner.candMinLiveNum[i] <= 0.0 || curNum < m_scanner.candMinLiveNum[i]) {
                                        m_scanner.candMinLiveNum[i] = curNum;
                                    }
                                    m_scanner.candMinLiveU32[i] = static_cast<uint32_t>(std::max<long long>(0LL, std::llround(m_scanner.candMinLiveNum[i])));
                                }
                                m_scanner.candLastLiveNum[i] = curNum;
                                m_scanner.candLastLiveU32[i] = static_cast<uint32_t>(std::max<long long>(0LL, std::llround(curNum)));
                            }
                        }
                    }
                    continue;
                }

                const uint64_t scalar64 = M2BotLogic::ExtractCandidateScalar(cand, effDispType);
                if (scalar64 > 200000000ULL) {
                    m_scanner.candVolatileFlags[i] = 1;
                } else {
                    const uint32_t curScalar = static_cast<uint32_t>(scalar64);
                    if (m_scanner.initialTargetU32 > 0u) {
                        const uint32_t saneCeil =
                            std::max<uint32_t>(m_scanner.initialTargetU32 * 3u, m_scanner.initialTargetU32 + 5000u);
                        if (curScalar > saneCeil) {
                            m_scanner.candVolatileFlags[i] = 1;
                        }
                    }
                    if (firstInit) {
                        m_scanner.candLastLiveU32[i] = curScalar;
                        m_scanner.candMinLiveU32[i] = curScalar;
                    } else if (curScalar != m_scanner.candLastLiveU32[i]) {
                        const int8_t dir = (curScalar > m_scanner.candLastLiveU32[i]) ? 1 : -1;
                        if (m_scanner.candPrevDir[i] != 0 && dir != m_scanner.candPrevDir[i] &&
                            m_scanner.candFlipCounts[i] < 0xFFFFu) {
                            ++m_scanner.candFlipCounts[i];
                        }
                        m_scanner.candPrevDir[i] = dir;
                        if (M2BotLogic::IsWildHpStepJump(m_scanner.candLastLiveU32[i], curScalar) ||
                            m_scanner.candFlipCounts[i] >= 4u) {
                            m_scanner.candVolatileFlags[i] = 1;
                            m_scanner.candSawDrop[i] = 0;
                        } else if (curScalar > 0u && curScalar < m_scanner.candLastLiveU32[i]) {
                            m_scanner.candSawDrop[i] = 1;
                            if (m_scanner.candMinLiveU32[i] == 0u || curScalar < m_scanner.candMinLiveU32[i]) {
                                m_scanner.candMinLiveU32[i] = curScalar;
                            }
                        }
                        m_scanner.candLastLiveU32[i] = curScalar;
                    }
                }
            } else {
                m_scanner.candVolatileFlags[i] = 1;
            }
        }
    }

    if (!m_coordScan.scanning && !m_coordScan.candidates.empty() &&
        m_coordScan.liveRefreshTimer.TryConsume(nowMs, 220)) {
        const size_t cLimit = std::min<size_t>(m_coordScan.candidates.size(), 40);
        for (size_t i = 0; i < cLimit; ++i) {
            auto& cc = m_coordScan.candidates[i];
            float fx = 0.0f;
            float fy = 0.0f;
            if (memory.ReadMemory<float>(cc.address, fx) &&
                memory.ReadMemory<float>(cc.address + cc.pairGap, fy) &&
                std::isfinite(fx) && std::isfinite(fy)) {
                cc.isStatic = M2BotLogic::IsCoordPairStatic(cc.lastX, cc.lastY, fx, fy, 0.05f);
                cc.lastX = fx;
                cc.lastY = fy;
            }
        }
    }
}


