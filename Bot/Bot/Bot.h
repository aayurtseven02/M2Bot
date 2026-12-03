#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <array>
#include <cstdint>
#include <deque>
#include <new>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "BotLogic.h"
#include "Memory.h"
#include "Offsets.h"
#include "Version.h"

struct UiCommands {
    bool requestReconnect = false;
    DWORD requestedPid = 0;
    bool overlayModeChanged = false;
    bool alwaysOnTopChanged = false;
    bool requestHideMenu = false;
};

struct UiWindowState {
    bool overlayMode = false;
    bool alwaysOnTop = false;
    bool menuVisible = true;
    int overlayOpacityPercent = 90;
};

class GameAutomationEngine {
public:
    GameAutomationEngine();

    void SetTarget(HWND hwnd, uint64_t moduleBase);
    void SetGameWindow(HWND hwnd);
    void ResetTarget();

    void Tick(MemoryManager& memory);
    void RestoreMemoryMods(MemoryManager& memory);
    void EmergencyStop();
    void ResetOutOfPotsGuard();
    void ToggleAttackSpeedBoost();
    void ToggleWallhack();
    void AdjustAttackSpeed(float delta);
    void ToggleMoveSpeedBoost();
    void AdjustMoveSpeed(float delta);
    void ToggleWalkBoost();
    void PollCustomHotkeys();

    void SetBaseDirectory(const std::string& baseDirUtf8);
    void SetD3D11Device(void* d3d11Device);
    void ReleaseMapTextures();
    void SetOffsetsFilePath(const std::string& filePath);
    bool LoadOffsetsFromFile(const std::string& filePath);
    bool SaveOffsetsToFile(const std::string& filePath);
    void SetSettingsFilePath(const std::string& filePath);
    bool LoadSettingsFromFile(const std::string& filePath, UiWindowState& windowState);
    bool SaveSettingsToFile(const std::string& filePath, const UiWindowState& windowState);

    bool TryAutoLoadProfile(const MemoryManager& memory);
    bool SaveClientProfile(const MemoryManager& memory);
    void UpdateFingerprintInfo(const MemoryManager& memory);

    UiCommands RenderImGuiControls(MemoryManager& memory,
                                   const std::vector<ProcessMatch>& matchingProcesses,
                                   UiWindowState& windowState);

    const M2BotLogic::BotSettings& GetSettings() const noexcept { return m_settings; }
    const M2BotLogic::BotTelemetry& GetTelemetry() const noexcept { return m_telemetry; }
    const Metin2::OffsetConfig& GetOffsets() const noexcept { return m_offsets; }
    HWND GetGameWindow() const noexcept { return m_gameHwnd; }

    void AddLog(const std::string& message);

private:
    struct PendingKeyRelease {
        uint16_t vk = 0;
        M2BotLogic::InputMethod method = M2BotLogic::InputMethod::BackgroundPostMessage;
        uint64_t releaseAtMs = 0;
    };

    struct OffsetEditorBuffers {
        char processName[128]{};
        char localPlayer[32]{};
        char localPlayerModule[64]{};
        char playerChain[128]{};
        char coordBase[32]{};
        char coordBaseModule[64]{};
        char coordChain[128]{};
        char manaBase[32]{};
        char manaBaseModule[64]{};
        char manaChain[128]{};
        char entityListBase[32]{};
        char entityListModule[64]{};
        char entityListChain[128]{};
        int entityListMode = 0;
        int entityListStride = 0;
        int entityListSlotOffset = 0;
        char targetVIDOffset[32]{};
        char targetVIDModule[64]{};
        char targetVIDChain[128]{};
        int hpValueType = 0;
        int mpValueType = 0; // 0 = HP ile ayni (-1), 1..5 = 0..4
        char offHP[32]{};
        char offMaxHP[32]{};
        char offMP[32]{};
        char offMaxMP[32]{};
        char offVID[32]{};
        char offPosX[32]{};
        char offPosY[32]{};
        char entityOffPosX[32]{};
        char entityOffPosY[32]{};
        char offType[32]{};
        char offIsDead[32]{};
        char offAttackSpeed[32]{};
        int attackSpeedValueType = 0;
        char offMoveSpeed[32]{};
        int moveSpeedValueType = 0;
        char offWallhack[32]{};
        char monsterTypeId[32]{};
        char metinTypeId[32]{};
        char bossTypeId[32]{};
        int bossMinMaxHp = 0;
        int wallhackOnValue = 1;
        int wallhackOffValue = 0;
        int entityCount = static_cast<int>(Metin2::kDefaultEntityCount);
        bool filterByType = false;
    };

    struct UnknownSnapshotBlock {
        uint64_t baseAddress = 0;
        std::vector<uint8_t> data;
        std::vector<uint8_t> stableMask;
        std::vector<uint8_t> prevMask;

        void InitStableMask() {
            const size_t slotCount = (data.size() + 1u) >> 1;
            stableMask.assign((slotCount + 7u) >> 3, 0xFFu);
            prevMask.clear();
        }
    };

    struct ScannerState {
        static constexpr size_t kMaxCandidates = 2000000;
        static constexpr size_t kChunkSize = 1024 * 1024; // 1 MB
#if defined(_WIN64) || defined(__x86_64__)
        static constexpr size_t kMaxUnknownSnapshotBytes = 1536ULL * 1024ULL * 1024ULL;
        static constexpr size_t kMaxUnknownRegionBytes = 512ULL * 1024ULL * 1024ULL;
        static constexpr size_t kMaxUndoBytes = 128ULL * 1024ULL * 1024ULL;
#else
        static constexpr size_t kMaxUnknownSnapshotBytes = 768ULL * 1024ULL * 1024ULL;
        static constexpr size_t kMaxUnknownRegionBytes = 256ULL * 1024ULL * 1024ULL;
        static constexpr size_t kMaxUndoBytes = 64ULL * 1024ULL * 1024ULL;
#endif

        enum class ScanPhase {
            Idle = 0,
            ExactFirst = 1,
            UnknownCapture = 2,
            UnknownNext = 3,
            Narrowing = 4,
            AutoWatch = 5
        };

        int valueTypeIdx = 5; // 0=UInt32, 1=Float32, 2=Oto(Hepsi+2B), 3=UInt16, 4=Float64, 5=Oto(Int32+Float32)
        int compareModeIdx = 0;
        char valueInput[64] = "100";
        float floatTolerance = 1.0f;
        bool writableOnly = true;

        ScanPhase phase = ScanPhase::Idle;
        bool scanning = false;
        bool autoHpMode = false;
        bool fastAlignedManual = false;
        bool hasScannedOnce = false;
        bool hasUnknownSnapshot = false;
        bool cameFromUnknownScan = false;
        bool encryptedScanMode = false;
        bool unknownMaskOnlyPass = false;
        bool continuousDropMode = false;
        bool continuousUseChanged = false;
        int continuousPassCount = 0;
        int continuousEmptyRetries = 0;
        uint64_t continuousWaitUntilMs = 0;
        bool lastNarrowEmpty = false;
        bool targetHasInt = true;
        uint32_t targetU32 = 0;
        float targetF32 = 0.0f;
        uint32_t initialTargetU32 = 0;
        float initialTargetF32 = 0.0f;
        char initialTargetInput[64] = "";
        M2BotLogic::ScanValueType activeScanType = M2BotLogic::ScanValueType::AutoIntAndFloat;

        std::vector<MemoryRegion> regions;
        size_t regionIdx = 0;
        size_t regionOffset = 0;
        uint64_t totalBytesToScan = 0;
        uint64_t bytesScanned = 0;
        uint64_t scanStepStartMs = 0;
        size_t prevCandidateCount = 0;
        size_t candidateIdx = 0;

        std::vector<UnknownSnapshotBlock> unknownSnapshot;
        uint64_t unknownSnapshotBytes = 0;
        size_t unknownBlockIdx = 0;
        size_t unknownBlockOffset = 0;
        size_t unknownPruneKeptCount = 0;
        size_t unknownSkippedRegions = 0;
        uint64_t unknownSkippedBytes = 0;

        std::vector<M2BotLogic::ScanCandidate> candidates;
        std::vector<M2BotLogic::ScanCandidate> nextCandidates;
        std::vector<std::vector<M2BotLogic::ScanCandidate>> undoHistory;
        std::vector<uint8_t> candVolatileFlags;
        std::vector<uint32_t> candLastLiveU32;
        std::vector<uint32_t> candMinLiveU32;
        std::vector<double> candLastLiveNum;
        std::vector<double> candMinLiveNum;
        std::vector<uint16_t> candFlipCounts;
        std::vector<int8_t> candPrevDir;
        std::vector<uint8_t> candSawDrop;
        std::vector<uint8_t> chunkBuffer;
        M2BotLogic::CooldownTimer liveRefreshTimer;
        std::string statusMessage;

        void PushUndoSnapshot() {
            if (candidates.empty()) {
                return;
            }
            const size_t neededBytes = candidates.size() * sizeof(M2BotLogic::ScanCandidate);
            if (neededBytes > kMaxUndoBytes) {
                return;
            }
            size_t currentBytes = 0;
            for (const auto& entry : undoHistory) {
                currentBytes += entry.size() * sizeof(M2BotLogic::ScanCandidate);
            }
            while (!undoHistory.empty() &&
                   (undoHistory.size() >= 6u || (currentBytes + neededBytes) > kMaxUndoBytes)) {
                currentBytes -= undoHistory.front().size() * sizeof(M2BotLogic::ScanCandidate);
                undoHistory.erase(undoHistory.begin());
            }
            try {
                undoHistory.push_back(candidates);
            } catch (const std::bad_alloc&) {
                ClearUndoHistory();
            }
        }

        void ClearUndoHistory() {
            undoHistory.clear();
            undoHistory.shrink_to_fit();
        }

        bool HasUndoHistory() const noexcept {
            return !undoHistory.empty();
        }

        void ClearCandidateLiveStats() {
            candVolatileFlags.clear();
            candLastLiveU32.clear();
            candMinLiveU32.clear();
            candLastLiveNum.clear();
            candMinLiveNum.clear();
            candFlipCounts.clear();
            candPrevDir.clear();
            candSawDrop.clear();
        }

        void ReleaseUnknownSnapshot() {
            unknownSnapshot.clear();
            unknownSnapshot.shrink_to_fit();
            unknownSnapshotBytes = 0;
            unknownBlockIdx = 0;
            unknownBlockOffset = 0;
            unknownPruneKeptCount = 0;
            unknownMaskOnlyPass = false;
            continuousDropMode = false;
            continuousUseChanged = false;
            continuousPassCount = 0;
            continuousEmptyRetries = 0;
            continuousWaitUntilMs = 0;
            unknownSkippedRegions = 0;
            unknownSkippedBytes = 0;
            hasUnknownSnapshot = false;
        }
    };

    struct PointerTargetSpec {
        uint64_t address = 0;
        int valueType = 0;
        uint64_t siblingMaxHpAddr = 0;
        int analyticScore = 0;
        uint32_t coordPairGap = 4;
    };

    struct Pass1Cluster {
        uint64_t pointedBase = 0;
        uint64_t ptrAddress = 0;
        uint64_t structOffset = 0;
        int32_t rootTargetIdx = 0;
        uint16_t refCount = 1;
        uint16_t objectScore = 0;
        bool hasVtable = false;
        bool hasCoordPair = false;
        bool hasSiblingMaxHp = false;
    };

    struct PointerScannerState {
        static constexpr size_t kMaxFrontier1 = 65536;
        static constexpr size_t kMaxPass2Targets = 8192;
        static constexpr size_t kMaxFrontier2 = 65536;
        static constexpr size_t kMaxFrontier3 = 65536;
        static constexpr size_t kMaxFrontier4 = 65536;
        static constexpr size_t kMaxChainResults = 24000;

        enum class Phase {
            Idle = 0,
            Pass1 = 1,
            AnalyzePass1 = 2,
            Pass2 = 3,
            Pass3 = 4,
            Pass4 = 5,
            Pass5 = 6,
            VerifyStability = 7
        };

        char targetAddressInput[32] = "";
        uint64_t targetAddress = 0;
        int maxStructOffset = 0x4000;
        int maxChainOffset = 0x1000;
        int maxDepth = 4; // 1..5
        int activeDepth = 4;
        int assignPurpose = 0; // 0 = LocalPlayer + OffHP, 1 = TargetVIDOffset, 2 = CoordBase, 3 = ManaBase + OffMP
        bool includeGameDlls = true;
        bool autoEscalatedDepth = false;
        bool autoExpandedOffset = false;

        Phase phase = Phase::Idle;
        bool scanning = false;
        std::vector<MemoryRegion> regions;
        size_t regionIdx = 0;
        size_t regionOffset = 0;
        uint64_t totalBytes = 0;
        uint64_t bytesScanned = 0;
        int verifySampleCount = 0;
        M2BotLogic::CooldownTimer verifyTimer;
        std::vector<uint64_t> verifyInitialBases;
        std::vector<uint64_t> verifyLastValues;
        std::vector<int8_t> verifyPrevDir;
        std::vector<uint16_t> verifyReversals;
        std::vector<uint8_t> verifyWildJumps;

        std::vector<PointerTargetSpec> targetSpecs;
        std::vector<uint64_t> sortedTargets;
        std::vector<size_t> targetToFrontierIdx;
        std::vector<Pass1Cluster> pass1Clusters;
        size_t analyzePass1Cursor = 0;
        size_t pass1RawMatches = 0;
        size_t pass1UniqueBases = 0;
        size_t pass1VtableBases = 0;
        size_t pass1FilteredTargets = 0;
        size_t lastRawChainsFound = 0;
        size_t lastStableChainsFound = 0;
        std::vector<M2BotLogic::PointerFrontierNode> frontier1;
        std::vector<M2BotLogic::PointerFrontierNode> frontier2;
        std::vector<M2BotLogic::PointerFrontierNode> frontier3;
        std::vector<M2BotLogic::PointerFrontierNode> frontier4;
        std::vector<M2BotLogic::PointerChainCandidate> results;
        std::vector<M2BotLogic::PointerMatch> passMatches;
        std::vector<uint8_t> chunkBuffer;
        std::string statusMessage;
    };

    struct EntityListFinderState {
        struct ReadableRange {
            uint64_t start = 0;
            uint64_t end = 0;
        };
        struct ModuleScanSlice {
            uint64_t rvaStart = 0;
            std::vector<uint8_t> bytes;
        };

        bool includeManagerHop = true;
        bool autoSelectBest = false;
        bool scanning = false;
        size_t cursorOffset = 0;
        std::vector<uint8_t> moduleBuffer;
        std::vector<ReadableRange> readableRanges;
        std::vector<ModuleScanSlice> scanSlices;
        size_t sliceIndex = 0;
        size_t totalScanBytes = 0;
        size_t bytesScanned = 0;
        std::unordered_set<uint64_t> visitedListPtrs;
        std::unordered_set<uint64_t> visitedMgrPtrs;
        std::unordered_set<uint64_t> visitedTreeHeads;
        std::unordered_set<uint64_t> visitedListMapHeads;
        size_t diagMapHeads = 0;
        size_t diagListMapHeads = 0;
        struct BigMapDiag {
            uint64_t rva = 0;
            uint64_t chainOff = 0;
            bool hasChain = false;
            int mode = 0;
            size_t entryCount = 0;
            int validCount = 0;
            uint64_t discoveredOffX = 0;
        };
        std::vector<BigMapDiag> diagBigMaps;
        std::vector<M2BotLogic::EntityListCandidate> results;
        std::string statusMessage;
    };

    struct StructInspectorState {
        char baseAddressInput[32] = "";
        uint64_t baseAddress = 0;
        int byteCount = 4096;
        int filterMode = 0; // 0=Tumu, 1=Degisenler, 2=X/Y Adayi, 3=HP/Max Adayi, 4=Hiz (~1.0)
        bool hasSnapshot = false;
        bool freezeLiveValues = false;
        std::vector<uint8_t> snapshotBuffer;
        std::vector<M2BotLogic::StructInspectRow> rows;
        std::vector<uint64_t> frozenFilterOffsets;
        M2BotLogic::PlayerStructSuggestion suggestion{};
        std::vector<uint8_t> buffer;
        M2BotLogic::CooldownTimer refreshTimer;
        std::string statusMessage;
    };

    struct CoordScanState {
        static constexpr size_t kMaxCoordCandidates = 1200000;

        enum class Phase {
            Idle = 0,
            Initial = 1,
            Narrowing = 2,
            StaticFilter = 3
        };

        Phase phase = Phase::Idle;
        bool scanning = false;
        bool showWalkFinder = false;
        bool autoWalkActive = false;
        int autoWalkStage = 0; // 0=idle, 1=wait walk 4s, 2=wait static 1.5s, 3=batch ptr
        uint64_t autoWalkStageStartMs = 0;
        uint64_t selectedPairAddress = 0;
        std::vector<MemoryRegion> regions;
        size_t regionIdx = 0;
        size_t regionOffset = 0;
        uint64_t totalBytes = 0;
        uint64_t bytesScanned = 0;
        size_t candidateIdx = 0;
        std::vector<M2BotLogic::CoordPairCandidate> candidates;
        std::vector<M2BotLogic::CoordPairCandidate> nextCandidates;
        std::vector<uint8_t> chunkBuffer;
        M2BotLogic::CooldownTimer liveRefreshTimer;
        std::string statusMessage;
    };

    struct OffsetWizardState {
        static constexpr size_t kMaxAutoWatchTracks = 500000;

        int wizardStage = 1; // 1 = HP, 2 = SP, 3 = X/Y, 4 = EntityList
        bool step1HpConfirmed = false;
        bool step2SpConfirmed = false;
        bool step3XyConfirmed = false;
        bool allowUnalignedScan = false;
        bool broadScanTriedWritable = false;
        int autoStartStepWatchKind = -1; // -1 = yok, 0 = HP, 1 = SP
        bool stepWatchActive = false;
        int stepWatchKind = 0; // 0 = HP, 1 = SP
        size_t stepWatchCursor = 0;
        size_t stepWatchDroppedCount = 0;
        size_t stepWatchRecoveredCount = 0;
        size_t stepWatchEliminatedCount = 0;
        uint64_t stepWatchStartMs = 0;
        M2BotLogic::CooldownTimer stepWatchTimer;
        std::vector<M2BotLogic::AutoHpTrack> stepWatchTracks;
        uint64_t selectedHpAddress = 0;
        uint64_t selectedSpAddress = 0;
        int activePtrPreviewIdx = -1;
        char spManualInput[64] = "";
        char step1NewHpInput[64] = "";
        char step2NewSpInput[64] = "";
        char step1MaxHpInput[64] = "";
        uint64_t autoMaxHpAddress = 0;
        uint32_t autoInitialTargetU32 = 0;
        uint32_t userMaxHpHint = 0;
        uint32_t userSpHint = 0;
        int autoDiscoveryKind = 0; // 0 = HP (LocalPlayer), 1 = SP/Mana (ManaBase/OffMP)
        bool showSpFinder = false;
        char maxHpInput[64] = "";
        char spValueInput[64] = "100";
        char optionalSpInput[64] = "";
        char autoLiveHpInput[32] = "";
        size_t autoLiveDroppedCount = 0;
        bool autoPipelineActive = false;
        bool autoBatchPtrMode = false;
        size_t autoCandidateIdx = 0;
        size_t autoMaxRawChainsSeen = 0;
        bool hasFallbackChain = false;
        M2BotLogic::PointerChainCandidate fallbackChain{};
        uint64_t fallbackHpAddress = 0;
        uint64_t fallbackMaxHpAddress = 0;
        int fallbackHpValueType = 0;
        size_t autoCursor = 0;
        uint64_t autoStartMs = 0;
        uint64_t autoFirstSignalMs = 0;
        uint64_t autoFirstDropAnyMs = 0;
        bool autoStructProbeActive = false;
        uint64_t autoStructStartMs = 0;
        uint64_t autoStructLastProbeMs = 0;
        bool autoEntityQueued = false;
        uint64_t hpProbeAddr = 0;
        uint32_t hpProbeLastVal = 0;
        uint32_t hpProbeLiveVal = 0;
        uint16_t hpProbeFlipCount = 0;
        int8_t hpProbePrevDir = 0;
        uint64_t hpProbeWindowStartMs = 0;
        uint64_t hpProbeLastTickMs = 0;
        bool hpProbeReadable = false;
        bool hpProbeVolatile = false;
        bool hpProbeHasLast = false;
        uint64_t s1PtrTrackedKey = 0;
        uint32_t s1PtrInitialHp = 0;
        uint32_t s1PtrMinHp = 0;
        bool s1PtrSawDrop = false;
        uint64_t profLastSampleMs = 0;
        uint64_t stepWatchLastLogMs = 0;
        uint64_t stepWatchTickCount = 0;
        size_t profCandidateCountSnapshot = 0;
        int profRound = 0;
        size_t diagTotalExactMatches = 0;
        size_t diagStableCands = 0;
        size_t diagVolatileRejected = 0;
        std::string diagStageSummary;
        std::string diagValueSummary;
        std::string diagPointerSummary;
        std::string diagStructSummary;
        M2BotLogic::CooldownTimer autoWatchTimer;
        std::vector<M2BotLogic::AutoHpTrack> autoTracks;
        std::vector<M2BotLogic::AutoHpScoredCandidate> autoRanked;
        std::vector<M2BotLogic::AutoHpScoredCandidate> autoBackupCandidates;
        std::vector<M2BotLogic::CandidateAnalyticalProfile> candidateProfiles;
        std::string statusMessage;
        char quickMaxHpInput[32] = "";
        char quickMaxSpInput[32] = "";
        std::string quickHpSpStatus;
        bool quickHpSpIsError = false;
        bool quickHpSpCollapsed = false;
        bool quickHpSpHasPendingSave = false;

        void ReleaseAutoTracks() {
            autoTracks.clear();
            autoTracks.shrink_to_fit();
            autoCursor = 0;
        }

        void ReleaseStepWatch() {
            stepWatchActive = false;
            stepWatchCursor = 0;
            stepWatchDroppedCount = 0;
            stepWatchRecoveredCount = 0;
            stepWatchEliminatedCount = 0;
            stepWatchTracks.clear();
            stepWatchTracks.shrink_to_fit();
        }
    };

    struct ChatMacroState {
        enum class Phase {
            Idle = 0,
            WaitAfterOpen = 1,
            WaitAfterText = 2
        };

        Phase phase = Phase::Idle;
        uint64_t nextStepAtMs = 0;
        int closeRetryCount = 0;
        bool triggerImmediate = false;
        char messageBuffer[256] = "!M2Bot aktif - Iyi oyunlar!";
        M2BotLogic::CooldownTimer timer;
    };

    struct MapTeleportState {
        int selectedMapIdx = 0;
        float customMapWidth = 102400.0f;
        float customMapHeight = 128000.0f;
        char manualX[32] = "";
        char manualY[32] = "";
        float lastTeleportX = 0.0f;
        float lastTeleportY = 0.0f;
        bool hasLastTeleport = false;
        std::string statusMessage;
        void* d3dDevice = nullptr;
        std::array<void*, 24> mapTextures{};
        std::array<bool, 24> mapTextureTried{};
    };

    void UpdatePlayerAndEntities(MemoryManager& memory, uint64_t nowMs);
    void ProcessAutomation(MemoryManager& memory, uint64_t nowMs);
    void ProcessMemoryMods(MemoryManager& memory);
    void ProcessChatMacro(uint64_t nowMs);
    void ProcessPendingKeyReleases(uint64_t nowMs);
    void ReleaseAllPendingKeys();
    bool PressKey(uint16_t vk, uint64_t nowMs);
    bool TeleportPlayerTo(const MemoryManager& memory, float worldX, float worldY, const char* reason);

    void StartFirstScan(const MemoryManager& memory);
    void StartAutoHpDiscovery(const MemoryManager& memory);
    void StartAutoSpDiscovery(const MemoryManager& memory);
    void CommitAutoHpDiscovery(const MemoryManager& memory);
    void NarrowAutoWatchByNewValue(const MemoryManager& memory, bool useExactInput);
    void CancelAutoHpDiscovery();
    bool TryNextWizardPointerChain(const MemoryManager& memory, int assignPurpose, bool resetToBest);
    bool CheckAndBindStep1MaxHp(const MemoryManager& memory);
    bool AutoFindHpSpFromPlayerStatus(const MemoryManager& memory, uint32_t maxHp, uint32_t maxSp);
    bool AutoFindHpSpHeuristic(const MemoryManager& memory);
    void ResetWizardStepByStep();
    void StartUnknownScan(const MemoryManager& memory);
    void StartContinuousDropScan(const MemoryManager& memory, bool useChanged);
    void StartNextScan();
    void RestorePreviousScan();
    void CancelActiveScan();
    void ResetScan();
    void StartWizardStepWatch(int kind, uint64_t nowMs);
    void StopWizardStepWatch(bool applyFilter);
    void StepWizardLiveWatch(const MemoryManager& memory, uint64_t nowMs);
    void StepValueScan(const MemoryManager& memory, uint64_t nowMs);
    void RefreshTopScanCandidates(const MemoryManager& memory, uint64_t nowMs);

    void StartPointerScan(const MemoryManager& memory, uint64_t targetAddr, int assignPurpose);
    void StartMultiPointerScan(const MemoryManager& memory,
                               std::vector<PointerTargetSpec> targets,
                               int assignPurpose);
    void ResetPointerScan();
    void StepPointerScan(const MemoryManager& memory, uint64_t nowMs);
    void ApplyPointerChainAsLocalPlayer(const MemoryManager& memory,
                                        const M2BotLogic::PointerChainCandidate& cand);
    void ApplyPointerChainAsTargetVid(const M2BotLogic::PointerChainCandidate& cand);
    void ApplyPointerChainAsCoordBase(const MemoryManager& memory,
                                      const M2BotLogic::PointerChainCandidate& cand);
    void ApplyPointerChainAsManaBase(const MemoryManager& memory,
                                     const M2BotLogic::PointerChainCandidate& cand);

    void StartCoordPairFirstScan(const MemoryManager& memory);
    void StartCoordPairNarrowScan();
    void StartCoordPairStaticFilter();
    void StartAutonomousWalkDiscovery(const MemoryManager& memory);
    void ResetCoordPairScan();
    void StepCoordPairScan(const MemoryManager& memory, uint64_t nowMs);
    void StepAutonomousOrchestration(const MemoryManager& memory, uint64_t nowMs);
    void StepCandidateProfiler(const MemoryManager& memory, uint64_t nowMs);
    void RunImmediateAutoStructAnalysis(const MemoryManager& memory);
    void ResetTelemetryStabilityStats() noexcept;

    uint64_t GetPlayerCoordBase() const noexcept {
        return (m_offsets.coordBase != 0) ? m_coordBaseAddress : m_playerBaseAddress;
    }

    void StartEntityListScan(const MemoryManager& memory);
    void ResetEntityListScan();
    void StepEntityListScan(const MemoryManager& memory);

    void RefreshStructInspector(const MemoryManager& memory, uint64_t nowMs, bool force);
    void CaptureStructSnapshot(const MemoryManager& memory);
    void LockStructInspectorFilter(const MemoryManager& memory, int filterMode);
    bool ParseScannerTargetValue(uint32_t& outU32,
                                 float& outF32,
                                 M2BotLogic::ScanValueType* outEffectiveType = nullptr,
                                 bool* outHasInt = nullptr) const;

    static void DispatchKeyDown(HWND hwnd, uint16_t vk, M2BotLogic::InputMethod method);
    static void DispatchKeyUp(HWND hwnd, uint16_t vk, M2BotLogic::InputMethod method);
    static void DispatchTextUtf8(HWND hwnd, const std::string& textUtf8, M2BotLogic::InputMethod method);
    static bool IsExtendedVirtualKey(uint16_t vk) noexcept;

    void SyncOffsetBuffersFromConfig();
    bool ApplyOffsetBuffersToConfig(std::string& outStatus);
    void SyncWizardStageFromOffsets();

    void RenderControlTab(MemoryManager& memory,
                          const std::vector<ProcessMatch>& matchingProcesses,
                          UiWindowState& windowState,
                          UiCommands& cmds);
    void RenderRadarTab(MemoryManager& memory);
    void RenderMapTeleportTab(MemoryManager& memory);
    void RenderScannerTab(const MemoryManager& memory);
    void RenderScannerWizardSubTab(const MemoryManager& memory);
    void RenderScannerAdvancedSubTab(const MemoryManager& memory);
    void RenderStructInspectorSubTab(const MemoryManager& memory);
    void RenderOffsetsTab(const MemoryManager& memory, UiWindowState& windowState, UiCommands& cmds);
    void RenderLogTab(const MemoryManager& memory);
    void LogProcessAttachmentInfo(const MemoryManager& memory);
    void LogMemoryAndScanSummary(const MemoryManager& memory, const char* reason);
    std::string BuildDetailedDiagnosticReport(const MemoryManager& memory) const;

    HWND m_gameHwnd = nullptr;
    uint64_t m_moduleBase = 0;
    uint64_t m_playerBaseAddress = 0;
    uint64_t m_coordBaseAddress = 0;
    uint64_t m_manaBaseAddress = 0;
    uint64_t m_speedBaseAddress = 0;
    uint64_t m_currentTargetPtr = 0;
    uint64_t m_currentTargetSinceMs = 0;
    std::unordered_map<uint64_t, uint64_t> m_ignoredEntitiesUntilMs;
    std::vector<M2BotLogic::PointerChainCandidate> m_savedCoordPtrSnapshot;
    std::vector<M2BotLogic::PointerChainCandidate> m_savedAdvPtrSnapshot;
    uint64_t m_respawnCaptureAtMs = 0;
    bool m_walkBoostEnabled = false;
    float m_walkBoostStep = 260.0f;
    bool m_walkBoostHasPrev = false;
    float m_walkBoostPrevX = 0.0f;
    float m_walkBoostPrevY = 0.0f;
    M2BotLogic::CooldownTimer m_walkBoostTimer;

    struct AutoFishState {
        bool enabled = false;
        int baitKeyIndex = 0;       // kSkillKeyOptions: 1..4 / F1..F4
        int pullDelayMs = 2200;     // Baloncuk sonrasi cekme gecikmesi (ms)
        int recastDelayMs = 600;    // Cekip yem taktiktan sonra olta atma beklemesi (ms)
        int detectX = 0;            // 0 = oyun penceresi ust-orta otomatik
        int detectY = 0;
        int brightThreshold = 215;  // Baloncuk parlaklik esigi (0..255)
        int phase = 0;              // 0=Bait, 4=CastAfterBait, 1=WaitBubble, 2=WaitPull, 3=QuickBaitAfterPull
        uint64_t phaseStartedMs = 0;
        uint64_t lastSampleMs = 0;
        uint64_t capturePointAtMs = 0;
        int catchCount = 0;
        int lastMaxLuma = 0;
        int baselineMaxLuma = 0;
        int baselineBrightCount = 0;
        int baselineSamples = 0;
        int bubbleHits = 0;
        std::string status = "Hazır";
    };
    AutoFishState m_fish;

    struct AutoBindState {
        int stage = 0;               // 0=Bos, 1=HP/SP, 2=Konum, 3=Canavar Listesi
        uint64_t startedMs = 0;
        std::string status = "Hazır";
    };
    AutoBindState m_autoBind;
    uint32_t m_observedMaxHp = 0;
    uint32_t m_observedMaxMp = 0;

    uint64_t m_stabilityWindowStartMs = 0;
    uint64_t m_prevPlayerBaseObserved = 0;
    uint64_t m_prevCoordBaseObserved = 0;
    uint32_t m_playerBaseJumpCount = 0;
    uint32_t m_coordBaseJumpCount = 0;
    uint32_t m_prevHpObserved = 0;
    uint32_t m_hpJitterCount = 0;
    float m_prevXObserved = 0.0f;
    float m_prevYObserved = 0.0f;
    uint32_t m_coordJitterCount = 0;
    bool m_baseUnstableWarning = false;
    bool m_valueVolatileWarning = false;

    Metin2::OffsetConfig m_offsets;
    M2BotLogic::BotSettings m_settings;
    M2BotLogic::BotTelemetry m_telemetry;

    M2BotLogic::CooldownTimer m_scanTimer;
    M2BotLogic::CooldownTimer m_pullTimer;
    M2BotLogic::CooldownTimer m_potTimer;
    M2BotLogic::CooldownTimer m_manaPotTimer;
    M2BotLogic::CooldownTimer m_attackTimer;
    M2BotLogic::CooldownTimer m_pickupTimer;
    M2BotLogic::CooldownTimer m_approachTimer;
    std::array<M2BotLogic::CooldownTimer, 5> m_skillSlotTimers;

    M2BotLogic::PotionDepletionTracker m_potDepletion;
    M2BotLogic::DeathRecoveryTracker m_deathRecovery;
    size_t m_aoeCursor = 0;
    bool m_wallhackApplied = false;
    uint64_t m_appliedWallhackAddr = 0;
    bool m_attackSpeedApplied = false;
    uint64_t m_appliedAttackSpeedAddr = 0;
    float m_capturedAttackSpeedBaseline = 0.0f;
    uint32_t m_capturedAttackSpeedIntBaseline = 100;
    int m_appliedAttackSpeedType = 0;
    bool m_hasCapturedAttackSpeedBaseline = false;
    bool m_moveSpeedApplied = false;
    uint64_t m_appliedMoveSpeedAddr = 0;
    float m_capturedMoveSpeedBaseline = 0.0f;
    uint32_t m_capturedMoveSpeedIntBaseline = 100;
    int m_appliedMoveSpeedType = 0;
    bool m_hasCapturedMoveSpeedBaseline = false;

    struct QuickSpeedCandidate {
        uint64_t offset = 0;
        int valueType = 0; // 0=Float32, 1=UInt32, 2=UInt16
        float prevVal = 0.0f;
        float curVal = 0.0f;
        bool useLocalPlayer = false;
    };

    struct QuickModFinderState {
        bool showSpeedFinder = false;
        int speedFinderTarget = 0; // 0=Vurus Hizi, 1=Hareket Hizi
        bool showWallhackHelper = false;
        uint64_t snapshotBase = 0;
        std::vector<uint8_t> snapshotBytes;
        uint64_t snapshotLpBase = 0;
        std::vector<uint8_t> snapshotLpBytes;
        std::vector<QuickSpeedCandidate> speedCandidates;
        char wallhackOffInput[32] = "0x0";
        std::string statusMessage;
        bool statusIsError = false;
    };

    QuickModFinderState m_modFinder;

    std::vector<PendingKeyRelease> m_pendingKeyReleases;
    std::unordered_map<uint16_t, uint64_t> m_lastKeyReleaseMs;
    bool m_pickupAltToggle = false;
    bool m_capturingPickupKey = false;
    bool m_capturingWalkBoostKey = false;
    bool m_wasWalkBoostKeyDown = false;
    std::vector<uint8_t> m_entityPtrBuffer;
    std::vector<uint8_t> m_entitySliceBuffer;
    std::vector<uint64_t> m_candidatePtrs;

    std::deque<std::string> m_logs;
    DWORD m_lastLoggedPid = 0;
    std::string m_logReportStatus;
    bool m_logAutoScroll = true;
    std::string m_baseDirectory;
    std::string m_offsetsFilePath = "offsets.ini";
    std::string m_settingsFilePath = "settings.ini";
    std::string m_activeProfilePath;
    std::string m_detectedFingerprintId;
    bool m_profileAutoLoaded = false;

    OffsetEditorBuffers m_editorBuffers{};
    std::string m_offsetStatusMessage;
    bool m_offsetStatusIsError = false;

    ScannerState m_scanner;
    PointerScannerState m_ptrScanner;
    EntityListFinderState m_elFinder;
    StructInspectorState m_inspector;
    CoordScanState m_coordScan;
    OffsetWizardState m_wizard;
    struct PickupSweepState {
        bool active = false;
        float homeX = 0.0f;
        float homeY = 0.0f;
        int stepIdx = 0;
        uint64_t nextStepAtMs = 0;
        M2BotLogic::CooldownTimer cycleTimer;
    };

    ChatMacroState m_chatMacro;
    MapTeleportState m_mapTeleport;
    PickupSweepState m_pickupSweep;

    float m_wizStep1HpTableHeight = 180.0f;
    float m_wizStep1PtrTableHeight = 150.0f;
    float m_wizStep2SpTableHeight = 150.0f;
    float m_wizStep3CoordTableHeight = 180.0f;
    float m_wizStep4ElTableHeight = 160.0f;
    float m_advScanTableHeight = 200.0f;
};
