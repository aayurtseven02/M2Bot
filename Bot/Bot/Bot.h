#pragma once
#include <Windows.h>
#include <cstdint>
#include "Memory.h"

struct BotState {
    bool AutoPot = false;
    bool AutoAttack = false;
    bool AutoPickup = false;
    bool MobPull = false;

    float PotThreshold = 50.0f;
    float PullDistance = 2500.0f;
    float PullOffsetX = 45.0f;

    uint32_t CurrentHP = 0;
    uint32_t MaxHP = 0;
    float PosX = 0.0f;
    float PosY = 0.0f;
    uint32_t NearestVID = 0;
    int PulledCount = 0;
};

class GameAutomationEngine {
public:
    GameAutomationEngine() = default;

    void SetTarget(HWND hwnd, uintptr_t moduleBase);
    void Tick(MemoryManager& memory);
    void RenderImGuiControls();

    const BotState& GetState() const { return m_state; }

private:
    void UpdatePlayerAndEntities(MemoryManager& memory);
    void ProcessAutomation(MemoryManager& memory);
    static void SendKey(HWND hwnd, WPARAM key);

    HWND m_gameHwnd = nullptr;
    uintptr_t m_moduleBase = 0;
    BotState m_state{};
    ULONGLONG m_lastActionTick = 0;
};
