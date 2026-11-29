#include "Bot.h"
#include "Offsets.h"
#include "imgui/imgui.h"
#include <cmath>
#include <limits>

void GameAutomationEngine::SetTarget(HWND hwnd, uintptr_t moduleBase) {
    m_gameHwnd = hwnd;
    m_moduleBase = moduleBase;
}

void GameAutomationEngine::SendKey(HWND hwnd, WPARAM key) {
    if (!hwnd) return;
    PostMessageW(hwnd, WM_KEYDOWN, key, 0);
    PostMessageW(hwnd, WM_KEYUP, key, 0);
}

void GameAutomationEngine::UpdatePlayerAndEntities(MemoryManager& memory) {
    m_state.PulledCount = 0;
    m_state.NearestVID = 0;

    if (!m_moduleBase || Metin2::LocalPlayer == 0) {
        return;
    }

    uintptr_t playerBase = 0;
    if (Metin2::PlayerChain.empty()) {
        memory.ReadMemory<uintptr_t>(m_moduleBase + Metin2::LocalPlayer, playerBase);
    }
    else {
        memory.ReadPointerChain<uintptr_t>(m_moduleBase + Metin2::LocalPlayer, Metin2::PlayerChain, playerBase);
    }

    if (!playerBase) {
        return;
    }

    memory.ReadMemory<uint32_t>(playerBase + Metin2::OffHP, m_state.CurrentHP);
    memory.ReadMemory<uint32_t>(playerBase + Metin2::OffMaxHP, m_state.MaxHP);
    memory.ReadMemory<float>(playerBase + Metin2::OffPosX, m_state.PosX);
    memory.ReadMemory<float>(playerBase + Metin2::OffPosY, m_state.PosY);

    uintptr_t listPtr = 0;
    if (Metin2::EntityListBase == 0 || !memory.ReadMemory<uintptr_t>(m_moduleBase + Metin2::EntityListBase, listPtr) || !listPtr) {
        return;
    }

    float minDistance = (std::numeric_limits<float>::max)();
    uint32_t closestVID = 0;

    for (size_t i = 0; i < Metin2::EntityCount; ++i) {
        uintptr_t entityPtr = 0;
        if (!memory.ReadMemory<uintptr_t>(listPtr + (i * sizeof(uintptr_t)), entityPtr) || !entityPtr || entityPtr == playerBase) {
            continue;
        }

        uint32_t entityHP = 0;
        if (!memory.ReadMemory<uint32_t>(entityPtr + Metin2::OffHP, entityHP) || entityHP == 0) {
            continue;
        }

        uint32_t entityVID = 0;
        float entX = 0.0f, entY = 0.0f;
        memory.ReadMemory<uint32_t>(entityPtr + Metin2::OffVID, entityVID);
        memory.ReadMemory<float>(entityPtr + Metin2::OffPosX, entX);
        memory.ReadMemory<float>(entityPtr + Metin2::OffPosY, entY);

        float dx = entX - m_state.PosX;
        float dy = entY - m_state.PosY;
        float dist = std::sqrt(dx * dx + dy * dy);

        if (dist <= m_state.PullDistance) {
            if (m_state.MobPull && Metin2::OffPosX != 0 && Metin2::OffPosY != 0) {
                float targetX = m_state.PosX + m_state.PullOffsetX;
                float targetY = m_state.PosY;
                if (memory.WriteMemory<float>(entityPtr + Metin2::OffPosX, targetX) &&
                    memory.WriteMemory<float>(entityPtr + Metin2::OffPosY, targetY)) {
                    ++m_state.PulledCount;
                }
            }

            if (dist < minDistance) {
                minDistance = dist;
                closestVID = entityVID;
            }
        }
    }

    m_state.NearestVID = closestVID;
}

void GameAutomationEngine::ProcessAutomation(MemoryManager& memory) {
    ULONGLONG now = GetTickCount64();
    if (now - m_lastActionTick < 120) {
        return;
    }
    m_lastActionTick = now;

    if (m_state.AutoPot && m_state.MaxHP > 0) {
        float hpPercent = (static_cast<float>(m_state.CurrentHP) / static_cast<float>(m_state.MaxHP)) * 100.0f;
        if (hpPercent < m_state.PotThreshold) {
            SendKey(m_gameHwnd, '1');
        }
    }

    if (m_state.AutoAttack && (m_state.NearestVID != 0 || m_state.MobPull)) {
        if (m_state.NearestVID != 0 && Metin2::TargetVIDOffset != 0) {
            memory.WriteMemory<uint32_t>(m_moduleBase + Metin2::TargetVIDOffset, m_state.NearestVID);
        }
        SendKey(m_gameHwnd, VK_SPACE);
    }

    if (m_state.AutoPickup) {
        SendKey(m_gameHwnd, 'Z');
    }
}

void GameAutomationEngine::Tick(MemoryManager& memory) {
    if (!memory.IsAttached()) return;
    UpdatePlayerAndEntities(memory);
    ProcessAutomation(memory);
}

void GameAutomationEngine::RenderImGuiControls() {
    ImGui::Text("HP: %u / %u", m_state.CurrentHP, m_state.MaxHP);
    ImGui::Text("Konum: %.1f, %.1f", m_state.PosX, m_state.PosY);
    ImGui::Text("En Yakin VID: %u | Cekilen: %d", m_state.NearestVID, m_state.PulledCount);
    ImGui::Separator();

    ImGui::Checkbox("Oto Pot (1)", &m_state.AutoPot);
    ImGui::SliderFloat("Pot Yuzdesi", &m_state.PotThreshold, 10.0f, 90.0f, "%.0f%%");

    ImGui::Checkbox("Oto Saldiri (Space)", &m_state.AutoAttack);
    ImGui::Checkbox("Oto Toplama (Z)", &m_state.AutoPickup);

    ImGui::Separator();
    ImGui::Checkbox("Cekme / Demet Yap (Magnet)", &m_state.MobPull);
    ImGui::SliderFloat("Tarama Mesafesi", &m_state.PullDistance, 500.0f, 8000.0f, "%.0f");
    ImGui::SliderFloat("On Mesafe (X)", &m_state.PullOffsetX, 10.0f, 150.0f, "%.0f");
}