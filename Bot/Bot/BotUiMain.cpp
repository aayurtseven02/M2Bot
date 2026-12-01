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

UiCommands GameAutomationEngine::RenderImGuiControls(MemoryManager& memory,
                                                       const std::vector<ProcessMatch>& matchingProcesses,
                                                       UiWindowState& windowState) {
    UiCommands cmds{};

    // Ust durum cubugu (Cyber Neon Cyan/Magenta serit)
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 stripMin = ImGui::GetCursorScreenPos();
        const float availW = std::max(120.0f, ImGui::GetContentRegionAvail().x);
        const float stripH = 44.0f;
        const ImVec2 stripMax(stripMin.x + availW, stripMin.y + stripH);

        dl->AddRectFilledMultiColor(
            stripMin,
            stripMax,
            IM_COL32(8, 22, 42, 235),
            IM_COL32(28, 12, 44, 235),
            IM_COL32(18, 10, 32, 225),
            IM_COL32(6, 16, 30, 225));
        dl->AddRect(stripMin, stripMax, IM_COL32(0, 225, 255, 130), 6.0f, 0, 1.2f);
        dl->AddLine(
            ImVec2(stripMin.x + 4.0f, stripMax.y),
            ImVec2(stripMax.x - 4.0f, stripMax.y),
            IM_COL32(235, 65, 220, 185),
            1.5f);

        ImGui::BeginGroup();
        ImGui::SetCursorScreenPos(ImVec2(stripMin.x + 8.0f, stripMin.y + 5.0f));
        if (memory.IsAttached()) {
            const ImVec4 statusColor = memory.HasWriteAccess()
                ? ImVec4(0.10f, 0.96f, 0.85f, 1.0f)
                : ImVec4(1.00f, 0.78f, 0.22f, 1.0f);
            ImGui::TextColored(
                statusColor,
                "BAĞLI: %s  |  PID: %lu  |  %s  |  %s",
                m_offsets.processName.c_str(),
                memory.GetPid(),
                memory.IsTarget64Bit() ? "x64" : "x86",
                memory.HasWriteAccess() ? "R/W" : "Salt Okunur");
            ImGui::SetCursorScreenPos(ImVec2(stripMin.x + 8.0f, stripMin.y + 23.0f));
            ImGui::TextColored(
                ImVec4(0.75f, 0.86f, 1.00f, 0.92f),
                "Modül Tabanı: 0x%llX  |  Oyun Penceresi: %s",
                static_cast<unsigned long long>(memory.GetModuleBase()),
                (m_gameHwnd && IsWindow(m_gameHwnd)) ? "Aktif" : "Bekleniyor");
        } else {
            ImGui::TextColored(
                ImVec4(1.00f, 0.36f, 0.62f, 1.0f),
                "SİNYAL BEKLENİYOR: %s...",
                m_offsets.processName.c_str());
            ImGui::SetCursorScreenPos(ImVec2(stripMin.x + 8.0f, stripMin.y + 23.0f));
            if (!memory.GetLastErrorMessage().empty()) {
                ImGui::TextColored(ImVec4(0.95f, 0.72f, 0.35f, 1.0f), "Durum: %s", memory.GetLastErrorMessage().c_str());
            } else {
                ImGui::TextColored(ImVec4(0.45f, 0.82f, 0.96f, 0.85f), "Oyun açıldığında otomatik bağlanılır");
            }
        }
        ImGui::EndGroup();
        ImGui::SetCursorScreenPos(ImVec2(stripMin.x, stripMax.y + 6.0f));
    }

    if (ImGui::Button("Yeniden Bağlan")) {
        cmds.requestReconnect = true;
    }
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.72f, 0.18f, 0.18f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.85f, 0.24f, 0.24f, 1.0f));
    if (ImGui::Button("Tümünü Durdur (F10)")) {
        EmergencyStop();
    }
    ImGui::PopStyleColor(2);

    if (windowState.overlayMode) {
        ImGui::SameLine();
        if (ImGui::Button("Gizle (INS)")) {
            cmds.requestHideMenu = true;
        }
    }

    if (!m_offsets.IsConfigured()) {
        ImGui::Spacing();
        ImGui::TextColored(
            ImVec4(1.0f, 0.65f, 0.20f, 1.0f),
            "Uyarı: Ofsetler 0x0. 'Ofsetler & Ayarlar' veya 'Tarayıcı' ile tanımlayın.");
    } else if (memory.IsAttached() && !memory.HasWriteAccess()) {
        ImGui::Spacing();
        ImGui::TextColored(
            ImVec4(1.0f, 0.65f, 0.20f, 1.0f),
            "Salt okunur mod: Çekme, Teleport, Wallhack ve Hız için Yönetici olarak çalıştırın.");
    }

    ImGui::Separator();

    if (ImGui::BeginTabBar("M2BotTabs")) {
        if (ImGui::BeginTabItem("Kontrol")) {
            RenderControlTab(memory, matchingProcesses, windowState, cmds);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Radar")) {
            RenderRadarTab(memory);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Tarayıcı")) {
            RenderScannerTab(memory);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Ofsetler & Ayarlar")) {
            RenderOffsetsTab(memory, windowState, cmds);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Günlük")) {
            RenderLogTab(memory);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }

    return cmds;
}

void GameAutomationEngine::RenderControlTab(MemoryManager& memory,
                                            const std::vector<ProcessMatch>& matchingProcesses,
                                            UiWindowState&,
                                            UiCommands& cmds) {
    // Coklu istemci secimi
    if (matchingProcesses.size() > 1) {
        char currentLabel[64]{};
        std::snprintf(currentLabel, sizeof(currentLabel), "PID: %lu", memory.GetPid());
        if (ImGui::BeginCombo("İstemci Seç", currentLabel)) {
            for (const auto& proc : matchingProcesses) {
                char itemLabel[64]{};
                std::snprintf(itemLabel, sizeof(itemLabel), "PID: %lu", proc.pid);
                const bool selected = (proc.pid == memory.GetPid());
                if (ImGui::Selectable(itemLabel, selected)) {
                    cmds.requestedPid = proc.pid;
                }
            }
            ImGui::EndCombo();
        }
        ImGui::Separator();
    }

    // Karakter telemetri (HP + MP + Konum + Durum - birbirinden bagimsiz)
    if (m_telemetry.hpValid) {
        char hpOverlay[64]{};
        std::snprintf(
            hpOverlay,
            sizeof(hpOverlay),
            "HP: %u / %u (%.0f%%)",
            m_telemetry.currentHP,
            m_telemetry.maxHP,
            m_telemetry.hpPercent);
        const ImVec4 hpBarColor =
            (m_telemetry.hpPercent >= 60.0f) ? ImVec4(0.15f, 0.56f, 0.28f, 1.00f) :
            (m_telemetry.hpPercent >= 25.0f) ? ImVec4(0.68f, 0.44f, 0.10f, 1.00f) :
                                               ImVec4(0.72f, 0.18f, 0.18f, 1.00f);
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, hpBarColor);
        ImGui::ProgressBar(m_telemetry.hpPercent / 100.0f, ImVec2(-1.0f, 0.0f), hpOverlay);
        ImGui::PopStyleColor();
        if (m_wizard.step1HpConfirmed && !m_wizard.s1PtrSawDrop && m_telemetry.currentHP == m_telemetry.maxHP) {
            ImGui::TextColored(
                ImVec4(1.0f, 0.72f, 0.25f, 1.0f),
                "Not: Hasar alınca bu bar azalmıyorsa Sihirbaz Adım 1'de 'Düzenle' -> 'Sonraki HP Adayını Dene' basın.");
        }
    } else {
        ImGui::ProgressBar(0.0f, ImVec2(-1.0f, 0.0f), "HP: -- / --");
    }

    if (m_telemetry.manaValid) {
        char mpOverlay[64]{};
        std::snprintf(
            mpOverlay,
            sizeof(mpOverlay),
            "SP (MP): %u / %u (%.0f%%)",
            m_telemetry.currentMP,
            m_telemetry.maxMP,
            m_telemetry.mpPercent);
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(0.18f, 0.42f, 0.78f, 1.00f));
        ImGui::ProgressBar(m_telemetry.mpPercent / 100.0f, ImVec2(-1.0f, 0.0f), mpOverlay);
        ImGui::PopStyleColor();
    } else {
        ImGui::ProgressBar(0.0f, ImVec2(-1.0f, 0.0f), "SP (MP): -- / -- (Adım 2'den SP/MP atayın)");
    }

    if (m_telemetry.coordsValid) {
        ImGui::Text("Konum: %.1f, %.1f | Hedef: %u [%s] (%.0f)",
                    m_telemetry.posX,
                    m_telemetry.posY,
                    m_telemetry.nearestVID,
                    m_telemetry.nearestVID ? CategoryLabel(m_telemetry.nearestCategory) : "--",
                    m_telemetry.nearestDistance);
        ImGui::Text("Menzil: %d | Etki Alanı: %d | Çekilen: %d",
                    m_telemetry.inRangeCount,
                    m_telemetry.aoeCount,
                    m_telemetry.pulledCount);
    } else {
        ImGui::TextDisabled("Konum: --, --");
    }

    if (m_telemetry.hpValid) {
        if (m_telemetry.outOfPots) {
            ImGui::TextColored(ImVec4(0.98f, 0.35f, 0.25f, 1.0f), "DURUM: Pot tükendi! Saldırı durduruldu.");
            ImGui::SameLine();
            if (ImGui::SmallButton("Sıfırla & Devam")) {
                ResetOutOfPotsGuard();
            }
        } else if (m_telemetry.recoveryPhase == M2BotLogic::DeathRecoveryPhase::DeadWaiting) {
            ImGui::TextColored(ImVec4(0.98f, 0.40f, 0.28f, 1.0f), "DURUM: Ölü -> Yeniden kalkma bekleniyor...");
        } else if (m_telemetry.recoveryPhase == M2BotLogic::DeathRecoveryPhase::RecoveringHP) {
            ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.25f, 1.0f), "DURUM: Kalkıldı -> HP dolana kadar pot basılıyor...");
        }
    }

    if (!m_telemetry.diagnosticMessage.empty()) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(ImVec4(0.96f, 0.72f, 0.28f, 1.0f), "Teşhis: %s", m_telemetry.diagnosticMessage.c_str());
        ImGui::PopTextWrapPos();
    }

    ImGui::Separator();

    if (ImGui::BeginChild("ControlScrollRegion", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None)) {
        ImGui::PushItemWidth(-170.0f);

        // 1. Oto Kasma, Metin / Boss & Alan Ici Vurus
        if (ImGui::CollapsingHeader("1. Oto Kasma, Metin/Boss & Alan Vuruşu", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Checkbox("Oto Kasma (Tam Otomatik Döngü)", &m_settings.autoFarm);
            ImGui::Checkbox("Oto Saldırı", &m_settings.autoAttack);
            ImGui::Checkbox("Alan İçi Çoklu Vuruş (Etki Alanı AoE)", &m_settings.aoeMultiTarget);

            if (m_settings.aoeMultiTarget) {
                ImGui::Indent();
                ImGui::SliderFloat("Etki Alanı Yarıçapı", &m_settings.aoeAttackRadius, 120.0f, 1200.0f, "%.0f");
                ImGui::Unindent();
            }

            ImGui::Checkbox("Canavarlar", &m_settings.targetMonsters);
            ImGui::SameLine();
            ImGui::Checkbox("Metin Taşları", &m_settings.targetMetins);
            ImGui::SameLine();
            ImGui::Checkbox("Bosslar", &m_settings.targetBosses);

            const char* priorityLabels[] = {
                "En Yakın Hedef",
                "Önce Metin Taşı",
                "Önce Boss",
                "Önce Metin & Boss"
            };
            int prioIdx = static_cast<int>(m_settings.targetPriority);
            if (ImGui::Combo("Hedef Önceliği", &prioIdx, priorityLabels, 4)) {
                m_settings.targetPriority = static_cast<M2BotLogic::TargetPriority>(prioIdx);
            }

            RenderKeyCombo("Saldırı Tuşu", kAttackKeyOptions, m_settings.attackKeyIndex);
            ImGui::Checkbox("Hedefe Kilitle (TargetVID)", &m_settings.lockTargetVID);
            ImGui::Checkbox("Hedef Yokken de Saldır", &m_settings.attackWithoutTarget);
            ImGui::Checkbox("Uzak Metin/Boss'a Yaklaş (Adım)", &m_settings.moveToPriorityTarget);
            if (m_settings.moveToPriorityTarget) {
                ImGui::Indent();
                ImGui::SliderFloat("Durma Mesafesi", &m_settings.meleeApproachRange, 80.0f, 400.0f, "%.0f");
                ImGui::SliderFloat("Adım Boyu", &m_settings.teleportStepSize, 100.0f, 1000.0f, "%.0f");
                ImGui::Unindent();
            }

            int atkCd = static_cast<int>(m_settings.attackCooldownMs);
            if (ImGui::SliderInt("Saldırı Aralığı (ms)", &atkCd, 35, 1000)) {
                m_settings.attackCooldownMs = static_cast<uint32_t>(atkCd);
            }
        }

        // 2. Pot, Pot Korumasi, Olunce Kalkma & Yetenekler
        if (ImGui::CollapsingHeader("2. HP / Mana Potu, Ölüm Kurtarma & Skill", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Checkbox("Oto Pot (HP)", &m_settings.autoPot);
            if (m_settings.autoPot) {
                ImGui::Indent();
                ImGui::SliderFloat("HP Pot Eşiği", &m_settings.potThreshold, 10.0f, 95.0f, "%.0f%%");
                RenderKeyCombo("HP Pot Tuşu", kSlotKeyOptions, m_settings.potKeyIndex);
                int potCd = static_cast<int>(m_settings.potCooldownMs);
                if (ImGui::SliderInt("HP Pot Bekleme (ms)", &potCd, 100, 3000)) {
                    m_settings.potCooldownMs = static_cast<uint32_t>(potCd);
                }
                ImGui::Checkbox("Pot Bitince Saldırıyı Durdur", &m_settings.stopAttackWhenOutOfPots);
                if (m_settings.stopAttackWhenOutOfPots) {
                    ImGui::SliderInt("Boş Pot Deneme Limiti", &m_settings.maxPotRetriesWithoutHeal, 2, 15);
                }
                ImGui::Unindent();
            }

            ImGui::Checkbox("Oto Mana / SP Potu", &m_settings.autoManaPot);
            if (m_settings.autoManaPot) {
                ImGui::Indent();
                if (!m_telemetry.manaValid) {
                    ImGui::PushTextWrapPos(0.0f);
                    ImGui::TextColored(
                        ImVec4(1.0f, 0.65f, 0.25f, 1.0f),
                        "UYARI: SP (OffMP) henüz atanmadı - Tarayıcı > Adım 2'den SP atamadan pot basılmaz!");
                    ImGui::PopTextWrapPos();
                }
                ImGui::SliderFloat("Mana Eşiği", &m_settings.manaThreshold, 10.0f, 90.0f, "%.0f%%");
                RenderKeyCombo("Mana Pot Tuşu", kSlotKeyOptions, m_settings.manaPotKeyIndex);
                int manaCd = static_cast<int>(m_settings.manaPotCooldownMs);
                if (ImGui::SliderInt("Mana Bekleme (ms)", &manaCd, 150, 4000)) {
                    m_settings.manaPotCooldownMs = static_cast<uint32_t>(manaCd);
                }
                ImGui::Unindent();
            }

            ImGui::Checkbox("Öldüğünde Yeniden Kalk + HP Dolunca Devam", &m_settings.autoRespawn);
            if (m_settings.autoRespawn) {
                ImGui::Indent();
                RenderKeyCombo("Kalkma Tuşu", kRespawnKeyOptions, m_settings.respawnKeyIndex);
                int rDelay = static_cast<int>(m_settings.respawnDelayMs);
                if (ImGui::SliderInt("Kalkma Gecikmesi (ms)", &rDelay, 500, 10000)) {
                    m_settings.respawnDelayMs = static_cast<uint32_t>(rDelay);
                }
                ImGui::SliderFloat("Devam HP Eşiği", &m_settings.resumeAttackHpThreshold, 50.0f, 100.0f, "%.0f%%");
                ImGui::Unindent();
            }

            ImGui::Checkbox("Çoklu Skill Rotasyonu (4 Slot)", &m_settings.autoSkill);
            if (m_settings.autoSkill) {
                ImGui::Indent();
                for (size_t s = 0; s < m_settings.skillSlots.size(); ++s) {
                    auto& slot = m_settings.skillSlots[s];
                    ImGui::PushID(static_cast<int>(500 + s));
                    char chkLabel[32]{};
                    std::snprintf(chkLabel, sizeof(chkLabel), "Skill %zu", s + 1);
                    ImGui::Checkbox(chkLabel, &slot.enabled);
                    if (slot.enabled) {
                        ImGui::SameLine();
                        ImGui::PushItemWidth(70.0f);
                        RenderKeyCombo("##SkillKey", kSlotKeyOptions, slot.keyIndex);
                        ImGui::PopItemWidth();
                        ImGui::SameLine();
                        int cdSec = static_cast<int>(slot.cooldownMs / 1000u);
                        ImGui::PushItemWidth(90.0f);
                        if (ImGui::SliderInt("sn##SkillCd", &cdSec, 1, 120)) {
                            slot.cooldownMs = static_cast<uint32_t>(cdSec) * 1000u;
                        }
                        ImGui::PopItemWidth();
                    }
                    ImGui::PopID();
                }
                ImGui::Unindent();
            }
        }

        // 3. Cekme (Magnet), Alan Toplama, Vurus Hizi & Wallhack
        if (ImGui::CollapsingHeader("3. Toplu Çekme, Alan Toplama, Hız & Wallhack")) {
            ImGui::Checkbox("Toplu Çekme / Demet Yap (Alan İçi)", &m_settings.mobPull);
            if (m_settings.mobPull) {
                ImGui::Indent();
                ImGui::Checkbox("Metin Taşlarını Çekme Hariç Tut", &m_settings.excludeMetinFromPull);
                ImGui::TextDisabled("Bölüm 1 hedef filtresi (Canavar/Metin/Boss) çekim için de uygulanır.");
                ImGui::SliderFloat("Çekim Mesafesi", &m_settings.pullDistance, 300.0f, 8000.0f, "%.0f");
                ImGui::SliderFloat("Ön Mesafe (X)", &m_settings.pullOffsetX, -150.0f, 150.0f, "%.0f");
                ImGui::SliderFloat("Yan Mesafe (Y)", &m_settings.pullOffsetY, -150.0f, 150.0f, "%.0f");
                ImGui::SliderInt("Maks Çekim", &m_settings.maxPullPerTick, 1, 128);
                int pullCd = static_cast<int>(m_settings.pullIntervalMs);
                if (ImGui::SliderInt("Çekim Aralığı (ms)", &pullCd, 40, 1000)) {
                    m_settings.pullIntervalMs = static_cast<uint32_t>(pullCd);
                }
                ImGui::Unindent();
            }

            ImGui::Checkbox("Oto Alan Düşen İtem Toplama", &m_settings.autoPickup);
            if (m_settings.autoPickup) {
                ImGui::Indent();
                RenderKeyCombo("Toplama Tuşu", kPickupKeyOptions, m_settings.pickupKeyIndex);
                int pickCd = static_cast<int>(m_settings.pickupCooldownMs);
                if (ImGui::SliderInt("Toplama Aralığı (ms)", &pickCd, 60, 1500)) {
                    m_settings.pickupCooldownMs = static_cast<uint32_t>(pickCd);
                }
                ImGui::Unindent();
            }

            ImGui::Checkbox("Vuruş Hızı Arttırma", &m_settings.attackSpeedBoost);
            if (m_settings.attackSpeedBoost) {
                ImGui::Indent();
                ImGui::SliderFloat("Hız Çarpanı / Değeri", &m_settings.attackSpeedValue, 1.0f, 6.0f, "%.2fx");
                if (m_offsets.offAttackSpeed == 0) {
                    ImGui::TextDisabled("Not: Sadece tuş hızı aktif (OffAttackSpeed = 0x0)");
                }
                ImGui::Unindent();
            }

            ImGui::Checkbox("Wallhack (Duvar / Engel Geçişi)", &m_settings.wallhack);
            if (m_settings.wallhack && m_offsets.offWallhack == 0) {
                ImGui::Indent();
                ImGui::TextColored(ImVec4(0.95f, 0.70f, 0.25f, 1.0f), "Uyarı: OffWallhack ofseti 0x0.");
                ImGui::Unindent();
            }
        }

        // 4. Oto Mesaj Makrosu
        if (ImGui::CollapsingHeader("4. Oto Mesaj (Sohbet Makrosu)")) {
            ImGui::Checkbox("Oto Mesaj Gönderimi Aktif", &m_settings.autoChat);
            if (ImGui::InputText("Mesaj Metni", m_chatMacro.messageBuffer, sizeof(m_chatMacro.messageBuffer))) {
                m_settings.chatMessage = m_chatMacro.messageBuffer;
            }
            int chatSec = static_cast<int>(m_settings.chatIntervalMs / 1000u);
            if (ImGui::SliderInt("Gönderim Aralığı (sn)", &chatSec, 2, 300)) {
                m_settings.chatIntervalMs = static_cast<uint32_t>(chatSec) * 1000u;
            }
            if (ImGui::Button("Şimdi Mesaj Gönder")) {
                m_settings.chatMessage = m_chatMacro.messageBuffer;
                m_chatMacro.triggerImmediate = true;
            }
        }

        ImGui::PopItemWidth();
    }
    ImGui::EndChild();
}

void GameAutomationEngine::RenderRadarTab(MemoryManager& memory) {
    ImGui::TextColored(
        ImVec4(0.25f, 0.94f, 1.00f, 1.0f),
        "Varlık: %d | Menzilde: %d | Etki Alanı: %d",
        m_telemetry.visibleEntityCount,
        m_telemetry.inRangeCount,
        m_telemetry.aoeCount);
    ImGui::SameLine();
    ImGui::Checkbox("3D Hologram", &m_mapTeleport.radar3DMode);
    if (m_mapTeleport.radar3DMode) {
        ImGui::SameLine();
        if (ImGui::SmallButton("Açıyı Sıfırla##ResetRadar3D")) {
            m_mapTeleport.radarYaw = 0.52f;
            m_mapTeleport.radarPitch = 0.62f;
        }
    }

    // Etkilesimli 3D Holografik Neon / 2D Klasik Radar & Teleport
    const float radarSize = 224.0f;
    const ImVec2 canvasPos = ImGui::GetCursorScreenPos();
    const ImVec2 canvasCenter(canvasPos.x + radarSize * 0.5f, canvasPos.y + radarSize * 0.52f);
    const float radarRadius = radarSize * 0.45f;
    const float mapRange = std::max(500.0f, m_settings.mapRadarRange);

    ImGui::InvisibleButton("InteractiveRadarCanvas", ImVec2(radarSize, radarSize));
    const bool radarHovered = ImGui::IsItemHovered();
    const bool radarClicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
    if (m_mapTeleport.radar3DMode &&
        (radarHovered || ImGui::IsItemActive()) &&
        ImGui::IsMouseDragging(ImGuiMouseButton_Right, 1.0f)) {
        const ImVec2 delta = ImGui::GetIO().MouseDelta;
        m_mapTeleport.radarYaw += delta.x * 0.012f;
        m_mapTeleport.radarPitch = std::clamp(m_mapTeleport.radarPitch + delta.y * 0.010f, 0.25f, 1.25f);
    }

    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->PushClipRect(canvasPos, ImVec2(canvasPos.x + radarSize, canvasPos.y + radarSize), true);
    draw->AddRectFilledMultiColor(
        canvasPos,
        ImVec2(canvasPos.x + radarSize, canvasPos.y + radarSize),
        IM_COL32(7, 11, 24, 242),
        IM_COL32(16, 10, 30, 242),
        IM_COL32(10, 14, 28, 242),
        IM_COL32(6, 16, 26, 242));
    draw->AddRect(
        canvasPos,
        ImVec2(canvasPos.x + radarSize, canvasPos.y + radarSize),
        radarHovered ? IM_COL32(0, 245, 255, 255) : IM_COL32(0, 185, 235, 190),
        8.0f,
        0,
        1.5f);

    auto projectPoint = [&](float relX, float relY, float& outX, float& outY, float& outDepthScale) {
        if (m_mapTeleport.radar3DMode) {
            M2BotLogic::RadarProject3D(
                relX, relY,
                canvasCenter.x, canvasCenter.y, radarRadius,
                m_mapTeleport.radarYaw, m_mapTeleport.radarPitch,
                outX, outY, outDepthScale);
        } else {
            outX = canvasCenter.x + relX * radarRadius;
            outY = canvasCenter.y - relY * radarRadius;
            outDepthScale = 1.0f;
        }
    };

    if (m_mapTeleport.radar3DMode) {
        // 3D Perspektif Izgara
        for (int g = -2; g <= 2; ++g) {
            const float f = static_cast<float>(g) * 0.5f;
            float x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f, dTmp = 1.0f;
            projectPoint(f, -1.0f, x0, y0, dTmp);
            projectPoint(f, 1.0f, x1, y1, dTmp);
            draw->AddLine(ImVec2(x0, y0), ImVec2(x1, y1), IM_COL32(0, 195, 255, 42), 1.0f);

            projectPoint(-1.0f, f, x0, y0, dTmp);
            projectPoint(1.0f, f, x1, y1, dTmp);
            draw->AddLine(ImVec2(x0, y0), ImVec2(x1, y1), IM_COL32(195, 55, 235, 42), 1.0f);
        }

        // 3D Es Merkezli Halkalar
        constexpr int kSegments = 40;
        const float rings[3] = { 0.35f, 0.70f, 1.0f };
        for (int rIdx = 0; rIdx < 3; ++rIdx) {
            const float rr = rings[rIdx];
            const ImU32 ringCol = (rIdx == 2)
                ? IM_COL32(0, 225, 255, 130)
                : IM_COL32(0, 175, 235, 72);
            float prevX = 0.0f, prevY = 0.0f, dTmp = 1.0f;
            for (int s = 0; s <= kSegments; ++s) {
                const float ang = (static_cast<float>(s) / static_cast<float>(kSegments)) * 6.2831853f;
                float sx = 0.0f, sy = 0.0f;
                projectPoint(std::cos(ang) * rr, std::sin(ang) * rr, sx, sy, dTmp);
                if (s > 0) {
                    draw->AddLine(ImVec2(prevX, prevY), ImVec2(sx, sy), ringCol, (rIdx == 2) ? 1.4f : 1.0f);
                }
                prevX = sx;
                prevY = sy;
            }
        }
    } else {
        draw->AddCircle(canvasCenter, radarRadius, IM_COL32(0, 210, 255, 145), 48, 1.2f);
        draw->AddCircle(canvasCenter, radarRadius * 0.5f, IM_COL32(0, 175, 235, 85), 36, 1.0f);
        draw->AddLine(
            ImVec2(canvasCenter.x - radarRadius, canvasCenter.y),
            ImVec2(canvasCenter.x + radarRadius, canvasCenter.y),
            IM_COL32(0, 185, 235, 85));
        draw->AddLine(
            ImVec2(canvasCenter.x, canvasCenter.y - radarRadius),
            ImVec2(canvasCenter.x, canvasCenter.y + radarRadius),
            IM_COL32(215, 65, 235, 85));
    }

    // Donen neon tarama isini
    {
        const float sweepAng = static_cast<float>(ImGui::GetTime()) * 1.45f;
        float sx = 0.0f, sy = 0.0f, dTmp = 1.0f;
        projectPoint(std::cos(sweepAng), std::sin(sweepAng), sx, sy, dTmp);
        draw->AddLine(canvasCenter, ImVec2(sx, sy), IM_COL32(0, 255, 240, 120), 1.6f);
    }

    if (m_telemetry.coordsValid) {
        for (const auto& ent : m_telemetry.nearbyEntities) {
            const float relX = std::clamp((ent.posX - m_telemetry.posX) / mapRange, -1.0f, 1.0f);
            const float relY = std::clamp((ent.posY - m_telemetry.posY) / mapRange, -1.0f, 1.0f);
            float px = 0.0f, py = 0.0f, depthScale = 1.0f;
            projectPoint(relX, relY, px, py, depthScale);
            const bool isPrimary = (ent.vid == m_telemetry.nearestVID);

            ImU32 color = IM_COL32(255, 78, 110, 240);
            ImU32 glowColor = IM_COL32(255, 78, 110, 80);
            float pillarH = 10.0f * depthScale;
            if (isPrimary) {
                color = IM_COL32(255, 230, 65, 255);
                glowColor = IM_COL32(255, 230, 65, 115);
                pillarH = 18.0f * depthScale;
            } else if (ent.category == M2BotLogic::EntityCategory::Boss) {
                color = IM_COL32(240, 75, 255, 255);
                glowColor = IM_COL32(240, 75, 255, 100);
                pillarH = 16.0f * depthScale;
            } else if (ent.category == M2BotLogic::EntityCategory::Metin) {
                color = IM_COL32(45, 225, 255, 255);
                glowColor = IM_COL32(45, 225, 255, 95);
                pillarH = 14.0f * depthScale;
            }

            const float nodeR = (isPrimary ? 4.4f : 3.1f) * std::clamp(depthScale, 0.7f, 1.35f);
            if (m_mapTeleport.radar3DMode) {
                draw->AddCircle(ImVec2(px, py), nodeR + 2.2f, glowColor, 16, 1.1f);
                draw->AddLine(ImVec2(px, py), ImVec2(px, py - pillarH), color, isPrimary ? 1.8f : 1.2f);
                draw->AddCircleFilled(ImVec2(px, py - pillarH), nodeR, color);
            } else {
                draw->AddCircleFilled(ImVec2(px, py), nodeR + 2.0f, glowColor);
                draw->AddCircleFilled(ImVec2(px, py), nodeR, color);
            }
        }

        if (m_mapTeleport.hasLastTeleport) {
            const float relX = (m_mapTeleport.lastTeleportX - m_telemetry.posX) / mapRange;
            const float relY = (m_mapTeleport.lastTeleportY - m_telemetry.posY) / mapRange;
            if (std::abs(relX) <= 1.0f && std::abs(relY) <= 1.0f) {
                float tx = 0.0f, ty = 0.0f, dTmp = 1.0f;
                projectPoint(relX, relY, tx, ty, dTmp);
                draw->AddLine(ImVec2(tx - 6, ty), ImVec2(tx + 6, ty), IM_COL32(0, 255, 255, 255), 1.6f);
                draw->AddLine(ImVec2(tx, ty - 6), ImVec2(tx, ty + 6), IM_COL32(0, 255, 255, 255), 1.6f);
            }
        }

        // Karakter merkez isaretcisi
        draw->AddCircle(canvasCenter, 8.5f, IM_COL32(0, 255, 190, 125), 24, 1.2f);
        if (m_mapTeleport.radar3DMode) {
            draw->AddLine(canvasCenter, ImVec2(canvasCenter.x, canvasCenter.y - 16.0f), IM_COL32(0, 255, 190, 240), 2.0f);
            draw->AddCircleFilled(ImVec2(canvasCenter.x, canvasCenter.y - 16.0f), 4.6f, IM_COL32(60, 255, 170, 255));
        } else {
            draw->AddCircleFilled(canvasCenter, 4.6f, IM_COL32(60, 255, 170, 255));
        }

        if (radarHovered) {
            const ImVec2 mp = ImGui::GetIO().MousePos;
            float hoverX = 0.0f;
            float hoverY = 0.0f;
            if (m_mapTeleport.radar3DMode) {
                M2BotLogic::RadarUnproject3DToWorld(
                    mp.x, mp.y, canvasCenter.x, canvasCenter.y, radarRadius,
                    m_mapTeleport.radarYaw, m_mapTeleport.radarPitch,
                    m_telemetry.posX, m_telemetry.posY, mapRange, hoverX, hoverY);
            } else {
                M2BotLogic::RadarPixelToWorld(
                    mp.x, mp.y, canvasCenter.x, canvasCenter.y, radarRadius,
                    m_telemetry.posX, m_telemetry.posY, mapRange, hoverX, hoverY);
            }
            ImGui::SetTooltip("Hedef: %.0f, %.0f%s%s",
                              hoverX, hoverY,
                              m_settings.clickMapToTeleport ? "\n(Sol Tık: Işınlan)" : "",
                              m_mapTeleport.radar3DMode ? "\n(Sağ Sürükle: 3D Döndür)" : "");

            if (radarClicked && m_settings.clickMapToTeleport) {
                TeleportPlayerTo(memory, hoverX, hoverY, m_mapTeleport.radar3DMode ? "3D Harita" : "Harita");
            }
        }
    }
    draw->PopClipRect();

    ImGui::SameLine();
    ImGui::BeginGroup();
    ImGui::TextColored(ImVec4(0.24f, 0.90f, 0.47f, 1.0f), "Yeşil: Karakter");
    ImGui::TextColored(ImVec4(1.00f, 0.82f, 0.20f, 1.0f), "Sarı: Seçili Hedef");
    ImGui::TextColored(ImVec4(0.27f, 0.76f, 1.00f, 1.0f), "Mavi: Metin Taşı");
    ImGui::TextColored(ImVec4(0.84f, 0.29f, 0.96f, 1.0f), "Mor: Boss");
    ImGui::TextColored(ImVec4(0.92f, 0.31f, 0.31f, 1.0f), "Kırmızı: Canavar");
    ImGui::Checkbox("Tıklayınca Işınlan", &m_settings.clickMapToTeleport);
    ImGui::PushItemWidth(118.0f);
    ImGui::SliderFloat("Yarıçap", &m_settings.mapRadarRange, 1000.0f, 15000.0f, "%.0f");
    ImGui::InputText("X##TpX", m_mapTeleport.manualX, sizeof(m_mapTeleport.manualX));
    ImGui::InputText("Y##TpY", m_mapTeleport.manualY, sizeof(m_mapTeleport.manualY));
    ImGui::PopItemWidth();
    if (ImGui::Button("Koordinata Işınlan")) {
        char* endX = nullptr;
        char* endY = nullptr;
        const float tx = std::strtof(m_mapTeleport.manualX, &endX);
        const float ty = std::strtof(m_mapTeleport.manualY, &endY);
        if (endX != m_mapTeleport.manualX && endY != m_mapTeleport.manualY) {
            TeleportPlayerTo(memory, tx, ty, "Manuel");
        } else {
            m_mapTeleport.statusMessage = "Geçerli X ve Y koordinatı girin.";
        }
    }
    ImGui::EndGroup();

    if (!m_mapTeleport.statusMessage.empty()) {
        ImGui::TextColored(ImVec4(0.45f, 0.88f, 0.98f, 1.0f), "%s", m_mapTeleport.statusMessage.c_str());
    }

    ImGui::Separator();

    // Yakin varliklar tablosu
    if (ImGui::BeginTable("NearbyEntitiesTable", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, ImVec2(0.0f, 0.0f))) {
        ImGui::TableSetupColumn("VID");
        ImGui::TableSetupColumn("HP");
        ImGui::TableSetupColumn("Mesafe");
        ImGui::TableSetupColumn("Kategori");
        ImGui::TableHeadersRow();

        const size_t maxRows = std::min<size_t>(m_telemetry.nearbyEntities.size(), 50);
        for (size_t i = 0; i < maxRows; ++i) {
            const auto& ent = m_telemetry.nearbyEntities[i];
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::Text("%u", ent.vid);
            ImGui::TableSetColumnIndex(1);
            ImGui::Text("%u", ent.hp);
            ImGui::TableSetColumnIndex(2);
            ImGui::Text("%.0f", ent.distance);
            ImGui::TableSetColumnIndex(3);
            ImGui::Text("%s (0x%X)", CategoryLabel(ent.category), ent.type);
        }
        ImGui::EndTable();
    }
}


void GameAutomationEngine::RenderOffsetsTab(const MemoryManager& memory,
                                            UiWindowState& windowState,
                                            UiCommands& cmds) {
    const float footerHeight = m_offsetStatusMessage.empty() ? 84.0f : 106.0f;
    if (ImGui::BeginChild("OffsetsScrollRegion", ImVec2(0.0f, -footerHeight), ImGuiChildFlags_None)) {
        ImGui::PushItemWidth(-165.0f);

        // Istemci parmak izi & otomatik profil bilgisi
        if (memory.IsAttached() && !m_detectedFingerprintId.empty()) {
            const ImVec4 fpCol = m_profileAutoLoaded
                ? ImVec4(0.30f, 0.90f, 0.45f, 1.0f)
                : ImVec4(0.95f, 0.78f, 0.25f, 1.0f);
            ImGui::TextColored(
                fpCol,
                "İstemci Kimliği: %s (%s)",
                m_detectedFingerprintId.c_str(),
                m_profileAutoLoaded ? "Profil Yüklü" : "Kayıtlı Profil Yok");
            ImGui::Separator();
        }

        ImGui::Text("Giriş ve Pencere Ayarları");
        const char* inputModes[] = { "Arka Plan (PostMessage)", "Ön Plan (SendInput)" };
        int inputModeIdx = static_cast<int>(m_settings.inputMethod);
        if (ImGui::Combo("Tuş Yöntemi", &inputModeIdx, inputModes, 2)) {
            m_settings.inputMethod = static_cast<M2BotLogic::InputMethod>(inputModeIdx);
        }

        if (ImGui::Checkbox("Şeffaf Overlay Modu (Oyun Üstü)", &windowState.overlayMode)) {
            cmds.overlayModeChanged = true;
        }
        if (windowState.overlayMode) {
            ImGui::SliderInt("Panel Opaklığı (%)", &windowState.overlayOpacityPercent, 45, 100);
        } else {
            if (ImGui::Checkbox("Her Zaman Üstte", &windowState.alwaysOnTop)) {
                cmds.alwaysOnTopChanged = true;
            }
        }

        int scanMs = static_cast<int>(m_settings.scanIntervalMs);
        if (ImGui::SliderInt("Tarama Aralığı (ms)", &scanMs, 20, 250)) {
            m_settings.scanIntervalMs = static_cast<uint32_t>(scanMs);
        }

        ImGui::Separator();
        ImGui::Text("Bellek Ofsetleri (Hex)");

        ImGui::InputText("Süreç Adı", m_editorBuffers.processName, sizeof(m_editorBuffers.processName));
        ImGui::InputText("LocalPlayer", m_editorBuffers.localPlayer, sizeof(m_editorBuffers.localPlayer));
        ImGui::InputText("PlayerChain", m_editorBuffers.playerChain, sizeof(m_editorBuffers.playerChain));
        ImGui::InputText("CoordBase (Opsiyonel)", m_editorBuffers.coordBase, sizeof(m_editorBuffers.coordBase));
        ImGui::InputText("CoordChain", m_editorBuffers.coordChain, sizeof(m_editorBuffers.coordChain));
        ImGui::InputText("ManaBase (Opsiyonel)", m_editorBuffers.manaBase, sizeof(m_editorBuffers.manaBase));
        ImGui::InputText("ManaChain", m_editorBuffers.manaChain, sizeof(m_editorBuffers.manaChain));
        const char* hpTypeLabels[] = { "UInt32 (4B)", "Float32 (4B)", "UInt16 (2B)", "Float64 (8B)", "ASCII Metin (\"3258\")" };
        ImGui::Combo("HP Veri Tipi", &m_editorBuffers.hpValueType, hpTypeLabels, 5);
        ImGui::InputText("EntityListBase", m_editorBuffers.entityListBase, sizeof(m_editorBuffers.entityListBase));
        ImGui::InputText("EntityListChain", m_editorBuffers.entityListChain, sizeof(m_editorBuffers.entityListChain));
        ImGui::InputText("TargetVIDOffset", m_editorBuffers.targetVIDOffset, sizeof(m_editorBuffers.targetVIDOffset));
        ImGui::InputText("TargetVIDChain", m_editorBuffers.targetVIDChain, sizeof(m_editorBuffers.targetVIDChain));
        ImGui::InputText("OffHP", m_editorBuffers.offHP, sizeof(m_editorBuffers.offHP));
        ImGui::InputText("OffMaxHP", m_editorBuffers.offMaxHP, sizeof(m_editorBuffers.offMaxHP));
        ImGui::InputText("OffMP", m_editorBuffers.offMP, sizeof(m_editorBuffers.offMP));
        ImGui::InputText("OffMaxMP", m_editorBuffers.offMaxMP, sizeof(m_editorBuffers.offMaxMP));
        ImGui::InputText("OffVID", m_editorBuffers.offVID, sizeof(m_editorBuffers.offVID));
        ImGui::InputText("OffPosX", m_editorBuffers.offPosX, sizeof(m_editorBuffers.offPosX));
        ImGui::InputText("OffPosY", m_editorBuffers.offPosY, sizeof(m_editorBuffers.offPosY));
        ImGui::InputText("OffType", m_editorBuffers.offType, sizeof(m_editorBuffers.offType));
        ImGui::InputText("OffIsDead", m_editorBuffers.offIsDead, sizeof(m_editorBuffers.offIsDead));
        ImGui::InputText("OffAttackSpeed", m_editorBuffers.offAttackSpeed, sizeof(m_editorBuffers.offAttackSpeed));
        ImGui::InputText("OffWallhack", m_editorBuffers.offWallhack, sizeof(m_editorBuffers.offWallhack));
        ImGui::InputInt("EntityCount", &m_editorBuffers.entityCount);
        ImGui::InputInt("BossMinMaxHP (0=Kapalı)", &m_editorBuffers.bossMinMaxHp);
        if (m_offsets.offWallhack != 0 || Metin2::TrimCopy(m_editorBuffers.offWallhack) != "0x0") {
            ImGui::InputInt("Wallhack Açık Değer", &m_editorBuffers.wallhackOnValue);
            ImGui::InputInt("Wallhack Kapalı Değer", &m_editorBuffers.wallhackOffValue);
        }
        ImGui::Checkbox("Tip Filtresi (OffType ile)", &m_editorBuffers.filterByType);
        if (m_editorBuffers.filterByType) {
            ImGui::InputText("MonsterTypeId", m_editorBuffers.monsterTypeId, sizeof(m_editorBuffers.monsterTypeId));
            ImGui::InputText("MetinTypeId", m_editorBuffers.metinTypeId, sizeof(m_editorBuffers.metinTypeId));
            ImGui::InputText("BossTypeId", m_editorBuffers.bossTypeId, sizeof(m_editorBuffers.bossTypeId));
        }

        ImGui::PopItemWidth();
    }
    ImGui::EndChild();

    ImGui::Separator();
    if (ImGui::Button("Uygula")) {
        std::string status;
        m_offsetStatusIsError = !ApplyOffsetBuffersToConfig(status);
        m_offsetStatusMessage = status;
    }
    ImGui::SameLine();
    if (ImGui::Button("Kaydet (offsets.ini)")) {
        std::string status;
        if (ApplyOffsetBuffersToConfig(status)) {
            SaveOffsetsToFile(m_offsetsFilePath);
        } else {
            m_offsetStatusIsError = true;
            m_offsetStatusMessage = status;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Yükle (offsets.ini)")) {
        LoadOffsetsFromFile(m_offsetsFilePath);
    }

    if (ImGui::Button("Ayarları Kaydet (settings.ini)")) {
        SaveSettingsToFile(m_settingsFilePath);
    }
    ImGui::SameLine();
    if (ImGui::Button("Ayarları Yükle (settings.ini)")) {
        LoadSettingsFromFile(m_settingsFilePath);
    }

    ImGui::BeginDisabled(!memory.IsAttached() || m_detectedFingerprintId.empty());
    if (ImGui::Button("Bu İstemci İçin Otomatik Profil Kaydet (profiles/)")) {
        std::string status;
        if (ApplyOffsetBuffersToConfig(status)) {
            SaveClientProfile(memory);
        } else {
            m_offsetStatusIsError = true;
            m_offsetStatusMessage = status;
        }
    }
    ImGui::EndDisabled();

    if (!m_offsetStatusMessage.empty()) {
        const ImVec4 col = m_offsetStatusIsError
            ? ImVec4(0.95f, 0.35f, 0.30f, 1.0f)
            : ImVec4(0.30f, 0.90f, 0.45f, 1.0f);
        ImGui::TextColored(col, "%s", m_offsetStatusMessage.c_str());
    }
}


void GameAutomationEngine::RenderLogTab(const MemoryManager& memory) {
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.48f, 0.78f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.22f, 0.58f, 0.90f, 1.0f));
    if (ImGui::Button("Tüm Raporu Panoya Kopyala##CopyDiagReport")) {
        const std::string report = BuildDetailedDiagnosticReport(memory);
        ImGui::SetClipboardText(report.c_str());
        char msg[128]{};
        std::snprintf(msg, sizeof(msg), "Ayrıntılı rapor panoya kopyalandı (%zu karakter, %zu log satırı)!",
                      report.size(), m_logs.size());
        m_logReportStatus = msg;
    }
    ImGui::PopStyleColor(2);
    ImGui::SameLine();

    if (ImGui::Button("Raporu Dosyaya Kaydet (M2Bot_Rapor.txt)##SaveDiagReport")) {
        const std::string report = BuildDetailedDiagnosticReport(memory);
        const std::string outPath = m_baseDirectory.empty()
            ? std::string("M2Bot_Rapor.txt")
            : (m_baseDirectory + "\\M2Bot_Rapor.txt");
        std::ofstream ofs(outPath, std::ios::out | std::ios::trunc);
        if (ofs.is_open()) {
            ofs.write(report.data(), static_cast<std::streamsize>(report.size()));
            ofs.close();
            m_logReportStatus = "Rapor kaydedildi: " + outPath;
        } else {
            m_logReportStatus = "Rapor dosyasına yazılamadı: " + outPath;
        }
    }
    ImGui::SameLine();

    if (ImGui::Button("Anlık Bellek/Aday Özeti Ekle##DumpDiagSummary")) {
        LogMemoryAndScanSummary(memory, "Kullanıcı İsteği");
        m_logReportStatus = "Anlık durum özeti günlüğe eklendi.";
    }
    ImGui::SameLine();

    if (ImGui::Button("Günlüğü Temizle")) {
        m_logs.clear();
        m_logReportStatus = "Günlük temizlendi.";
    }
    ImGui::SameLine();
    ImGui::Checkbox("Otomatik Kaydır", &m_logAutoScroll);

    if (!m_logReportStatus.empty()) {
        ImGui::TextColored(ImVec4(0.35f, 0.92f, 0.50f, 1.0f), "%s", m_logReportStatus.c_str());
    }
    ImGui::TextDisabled("Sorun yaşadığınızda 'Tüm Raporu Panoya Kopyala' basıp sohbete yapıştırabilirsiniz (%zu/%zu satır).",
                        m_logs.size(), kMaxLogEntries);
    ImGui::Separator();

    if (ImGui::BeginChild("LogScrollRegion", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar)) {
        for (const auto& entry : m_logs) {
            if (entry.find("HATA") != std::string::npos || entry.find("BOŞ") != std::string::npos ||
                entry.find("UYARI") != std::string::npos || entry.find("Sonuç=0") != std::string::npos) {
                ImGui::TextColored(ImVec4(1.0f, 0.58f, 0.30f, 1.0f), "%s", entry.c_str());
            } else if (entry.find("[BAĞLANTI]") != std::string::npos || entry.find("[BELLEK]") != std::string::npos) {
                ImGui::TextColored(ImVec4(0.45f, 0.88f, 1.0f, 1.0f), "%s", entry.c_str());
            } else if (entry.find("[İZLEME") != std::string::npos || entry.find("[SEÇİM]") != std::string::npos) {
                ImGui::TextColored(ImVec4(0.38f, 0.95f, 0.55f, 1.0f), "%s", entry.c_str());
            } else {
                ImGui::TextUnformatted(entry.c_str());
            }
        }
        if (m_logAutoScroll && ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) {
            ImGui::SetScrollHereY(1.0f);
        }
    }
    ImGui::EndChild();
}

