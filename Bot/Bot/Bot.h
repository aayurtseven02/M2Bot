#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <array>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>
#include "BotLogic.h"
#include "Memory.h"
#include "Offsets.h"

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
    void EmergencyStop();
    void ResetOutOfPotsGuard();

    void SetBaseDirectory(const std::string& baseDirUtf8);
    void SetOffsetsFilePath(const std::string& filePath);
    bool LoadOffsetsFromFile(const std::string& filePath);
    bool SaveOffsetsToFile(const std::string& filePath);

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
        char playerChain[128]{};
        char entityListBase[32]{};
        char targetVIDOffset[32]{};
        char targetVIDChain[128]{};
        char offHP[32]{};
        char offMaxHP[32]{};
        char offMP[32]{};
        char offMaxMP[32]{};
        char offVID[32]{};
        char offPosX[32]{};
        char offPosY[32]{};
        char offType[32]{};
        char offIsDead[32]{};
        char offAttackSpeed[32]{};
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

    struct ScannerState {
        static constexpr size_t kMaxCandidates = 50000;
        static constexpr size_t kChunkSize = 1024 * 1024; // 1 MB

        int valueTypeIdx = 0;
        int compareModeIdx = 0;
        char valueInput[64] = "100";
        float floatTolerance = 1.0f;
        bool writableOnly = true;

        bool scanning = false;
        bool isFirstScanStep = true;
        bool hasScannedOnce = false;
        uint32_t targetU32 = 0;
        float targetF32 = 0.0f;

        std::vector<MemoryRegion> regions;
        size_t regionIdx = 0;
        size_t regionOffset = 0;
        uint64_t totalBytesToScan = 0;
        uint64_t bytesScanned = 0;
        size_t candidateIdx = 0;

        std::vector<M2BotLogic::ScanCandidate> candidates;
        std::vector<M2BotLogic::ScanCandidate> nextCandidates;
        std::vector<uint8_t> chunkBuffer;
        M2BotLogic::CooldownTimer liveRefreshTimer;
        std::string statusMessage;
    };

    struct StructInspectorState {
        char baseAddressInput[32] = "";
        uint64_t baseAddress = 0;
        int byteCount = 256;
        std::vector<M2BotLogic::StructInspectRow> rows;
        std::vector<uint8_t> buffer;
        M2BotLogic::CooldownTimer refreshTimer;
        std::string statusMessage;
    };

    struct ChatMacroState {
        enum class Phase {
            Idle = 0,
            WaitAfterOpen = 1,
            WaitAfterText = 2
        };

        Phase phase = Phase::Idle;
        uint64_t nextStepAtMs = 0;
        bool triggerImmediate = false;
        char messageBuffer[256] = "!M2Bot aktif - Iyi oyunlar!";
        M2BotLogic::CooldownTimer timer;
    };

    struct MapTeleportState {
        char manualX[32] = "";
        char manualY[32] = "";
        float lastTeleportX = 0.0f;
        float lastTeleportY = 0.0f;
        bool hasLastTeleport = false;
        std::string statusMessage;
    };

    void UpdatePlayerAndEntities(MemoryManager& memory, uint64_t nowMs);
    void ProcessAutomation(MemoryManager& memory, uint64_t nowMs);
    void ProcessMemoryMods(MemoryManager& memory);
    void ProcessChatMacro(uint64_t nowMs);
    void ProcessPendingKeyReleases(uint64_t nowMs);
    void ReleaseAllPendingKeys();
    void PressKey(uint16_t vk, uint64_t nowMs);
    bool TeleportPlayerTo(MemoryManager& memory, float worldX, float worldY, const char* reason);

    void StartFirstScan(const MemoryManager& memory);
    void StartNextScan();
    void ResetScan();
    void StepValueScan(const MemoryManager& memory, uint64_t nowMs);
    void RefreshTopScanCandidates(const MemoryManager& memory, uint64_t nowMs);
    void RefreshStructInspector(const MemoryManager& memory, uint64_t nowMs, bool force);
    bool ParseScannerTargetValue(uint32_t& outU32, float& outF32) const;

    static void DispatchKeyDown(HWND hwnd, uint16_t vk, M2BotLogic::InputMethod method);
    static void DispatchKeyUp(HWND hwnd, uint16_t vk, M2BotLogic::InputMethod method);
    static void DispatchTextUtf8(HWND hwnd, const std::string& textUtf8, M2BotLogic::InputMethod method);
    static bool IsExtendedVirtualKey(uint16_t vk) noexcept;

    void SyncOffsetBuffersFromConfig();
    bool ApplyOffsetBuffersToConfig(std::string& outStatus);

    void RenderControlTab(MemoryManager& memory,
                          const std::vector<ProcessMatch>& matchingProcesses,
                          UiWindowState& windowState,
                          UiCommands& cmds);
    void RenderRadarTab(MemoryManager& memory);
    void RenderScannerTab(const MemoryManager& memory);
    void RenderOffsetsTab(const MemoryManager& memory, UiWindowState& windowState, UiCommands& cmds);
    void RenderLogTab();

    HWND m_gameHwnd = nullptr;
    uint64_t m_moduleBase = 0;
    uint64_t m_playerBaseAddress = 0;

    Metin2::OffsetConfig m_offsets;
    M2BotLogic::BotSettings m_settings;
    M2BotLogic::BotTelemetry m_telemetry;

    M2BotLogic::CooldownTimer m_scanTimer;
    M2BotLogic::CooldownTimer m_pullTimer;
    M2BotLogic::CooldownTimer m_potTimer;
    M2BotLogic::CooldownTimer m_manaPotTimer;
    M2BotLogic::CooldownTimer m_attackTimer;
    M2BotLogic::CooldownTimer m_pickupTimer;
    M2BotLogic::CooldownTimer m_skillTimer;
    M2BotLogic::CooldownTimer m_approachTimer;
    std::array<M2BotLogic::CooldownTimer, 4> m_skillSlotTimers;

    M2BotLogic::PotionDepletionTracker m_potDepletion;
    M2BotLogic::DeathRecoveryTracker m_deathRecovery;
    size_t m_aoeCursor = 0;
    bool m_wallhackApplied = false;
    bool m_attackSpeedApplied = false;

    std::vector<PendingKeyRelease> m_pendingKeyReleases;
    std::vector<uint8_t> m_entityPtrBuffer;
    std::vector<uint8_t> m_entitySliceBuffer;
    std::vector<uint64_t> m_candidatePtrs;

    std::deque<std::string> m_logs;
    std::string m_baseDirectory;
    std::string m_offsetsFilePath = "offsets.ini";
    std::string m_activeProfilePath;
    std::string m_detectedFingerprintId;
    bool m_profileAutoLoaded = false;

    OffsetEditorBuffers m_editorBuffers{};
    std::string m_offsetStatusMessage;
    bool m_offsetStatusIsError = false;

    ScannerState m_scanner;
    StructInspectorState m_inspector;
    ChatMacroState m_chatMacro;
    MapTeleportState m_mapTeleport;
};
