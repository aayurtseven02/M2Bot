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

GameAutomationEngine::GameAutomationEngine() {
    SyncOffsetBuffersFromConfig();
    AddLog("M2Bot başlatıldı.");
}

void GameAutomationEngine::SetTarget(HWND hwnd, uint64_t moduleBase) {
    m_gameHwnd = hwnd;
    m_moduleBase = moduleBase;
    m_playerBaseAddress = 0;
    m_coordBaseAddress = 0;
    m_manaBaseAddress = 0;
    m_observedMaxHp = 0;
    m_observedMaxMp = 0;
    ResetTelemetryStabilityStats();
    m_telemetry.Clear();
    m_scanTimer.Reset();
    m_pullTimer.Reset();
    m_potTimer.Reset();
    m_manaPotTimer.Reset();
    m_attackTimer.Reset();
    m_pickupTimer.Reset();
    m_approachTimer.Reset();
    for (auto& st : m_skillSlotTimers) {
        st.Reset();
    }
    m_potDepletion.Reset();
    m_deathRecovery.Reset();
    m_chatMacro.phase = ChatMacroState::Phase::Idle;
    m_chatMacro.timer.Reset();
    m_aoeCursor = 0;
    m_wallhackApplied = false;
    m_attackSpeedApplied = false;
}

void GameAutomationEngine::SetGameWindow(HWND hwnd) {
    m_gameHwnd = hwnd;
}

void GameAutomationEngine::ResetTarget() {
    ReleaseAllPendingKeys();
    ResetScan();
    ResetPointerScan();
    ResetEntityListScan();
    ResetCoordPairScan();
    m_wizard = {};
    m_inspector.rows.clear();
    m_inspector.snapshotBuffer.clear();
    m_inspector.frozenFilterOffsets.clear();
    m_inspector.suggestion = {};
    m_inspector.hasSnapshot = false;
    m_inspector.baseAddress = 0;
    m_inspector.statusMessage.clear();
    m_detectedFingerprintId.clear();
    m_activeProfilePath.clear();
    m_profileAutoLoaded = false;
    m_gameHwnd = nullptr;
    m_moduleBase = 0;
    m_playerBaseAddress = 0;
    m_coordBaseAddress = 0;
    m_manaBaseAddress = 0;
    m_observedMaxHp = 0;
    m_observedMaxMp = 0;
    ResetTelemetryStabilityStats();
    m_telemetry.Clear();
    m_scanTimer.Reset();
    m_pullTimer.Reset();
    m_potTimer.Reset();
    m_manaPotTimer.Reset();
    m_attackTimer.Reset();
    m_pickupTimer.Reset();
    m_approachTimer.Reset();
    for (auto& st : m_skillSlotTimers) {
        st.Reset();
    }
    m_potDepletion.Reset();
    m_deathRecovery.Reset();
    m_chatMacro.phase = ChatMacroState::Phase::Idle;
    m_chatMacro.timer.Reset();
    m_mapTeleport.hasLastTeleport = false;
    m_mapTeleport.statusMessage.clear();
    m_aoeCursor = 0;
    m_wallhackApplied = false;
    m_attackSpeedApplied = false;
}

void GameAutomationEngine::EmergencyStop() {
    m_settings.autoFarm = false;
    m_settings.autoPot = false;
    m_settings.autoManaPot = false;
    m_settings.autoAttack = false;
    m_settings.autoPickup = false;
    m_settings.autoSkill = false;
    m_settings.mobPull = false;
    m_settings.autoChat = false;
    m_settings.autoRespawn = false;
    m_settings.wallhack = false;
    m_settings.attackSpeedBoost = false;
    m_chatMacro.phase = ChatMacroState::Phase::Idle;
    m_chatMacro.triggerImmediate = false;
    m_deathRecovery.Reset();
    ReleaseAllPendingKeys();
    AddLog("Acil durdurma (F10): Tüm otomasyon durduruldu.");
}

void GameAutomationEngine::ResetOutOfPotsGuard() {
    m_potDepletion.Reset();
    m_telemetry.outOfPots = false;
    AddLog("Pot koruması sıfırlandı.");
}

void GameAutomationEngine::SetBaseDirectory(const std::string& baseDirUtf8) {
    m_baseDirectory = baseDirUtf8;
}

void GameAutomationEngine::SetOffsetsFilePath(const std::string& filePath) {
    if (!filePath.empty()) {
        m_offsetsFilePath = filePath;
    }
}

void GameAutomationEngine::UpdateFingerprintInfo(const MemoryManager& memory) {
    const auto& fp = memory.GetFingerprint();
    if (!fp.valid) {
        m_detectedFingerprintId.clear();
        m_activeProfilePath.clear();
        return;
    }
    m_detectedFingerprintId = Metin2::FormatFingerprintId(fp.timeDateStamp, fp.sizeOfImage);
    m_activeProfilePath = Metin2::BuildProfileFilePath(
        m_baseDirectory,
        m_offsets.processName,
        fp.timeDateStamp,
        fp.sizeOfImage);
}

bool GameAutomationEngine::TryAutoLoadProfile(const MemoryManager& memory) {
    m_profileAutoLoaded = false;
    UpdateFingerprintInfo(memory);
    if (m_activeProfilePath.empty()) {
        return false;
    }

    std::error_code ec;
    if (!std::filesystem::exists(Metin2::PathFromUtf8(m_activeProfilePath), ec)) {
        AddLog("Istemci profili bulunamadi (" + m_detectedFingerprintId + ").");
        return false;
    }

    std::string err;
    Metin2::OffsetConfig loaded = m_offsets;
    if (!Metin2::LoadOffsetsIni(m_activeProfilePath, loaded, &err)) {
        AddLog("Profil yukleme hatasi: " + (err.empty() ? m_activeProfilePath : err));
        return false;
    }

    m_offsets = std::move(loaded);
    m_playerBaseAddress = 0;
    m_coordBaseAddress = 0;
    m_manaBaseAddress = 0;
    m_observedMaxHp = 0;
    m_observedMaxMp = 0;
    ResetTelemetryStabilityStats();
    SyncOffsetBuffersFromConfig();
    m_profileAutoLoaded = true;
    m_offsetStatusMessage = "Profil otomatik yüklendi (" + m_detectedFingerprintId + ")";
    m_offsetStatusIsError = false;
    AddLog(m_offsetStatusMessage);
    return true;
}

bool GameAutomationEngine::SaveClientProfile(const MemoryManager& memory) {
    UpdateFingerprintInfo(memory);
    if (m_activeProfilePath.empty()) {
        m_offsetStatusMessage = "Profil kaydı için önce oyuna bağlanın.";
        m_offsetStatusIsError = true;
        return false;
    }

    if (!Metin2::SaveOffsetsIni(m_activeProfilePath, m_offsets)) {
        m_offsetStatusMessage = "Profil kaydedilemedi: " + m_activeProfilePath;
        m_offsetStatusIsError = true;
        AddLog("Profil kaydetme hatası: " + m_activeProfilePath);
        return false;
    }

    m_profileAutoLoaded = true;
    m_offsetStatusMessage = "İstemci profili kaydedildi (" + m_detectedFingerprintId + ")";
    m_offsetStatusIsError = false;
    AddLog(m_offsetStatusMessage);
    return true;
}

bool GameAutomationEngine::LoadOffsetsFromFile(const std::string& filePath) {
    std::string err;
    Metin2::OffsetConfig loaded = m_offsets;
    if (!Metin2::LoadOffsetsIni(filePath, loaded, &err)) {
        m_offsetStatusMessage = err.empty() ? "Ofset dosyasi yuklenemedi." : err;
        m_offsetStatusIsError = true;
        AddLog("Ofset yukleme hatasi: " + m_offsetStatusMessage);
        return false;
    }

    m_offsets = std::move(loaded);
    m_offsetsFilePath = filePath;
    m_playerBaseAddress = 0;
    m_coordBaseAddress = 0;
    m_manaBaseAddress = 0;
    m_observedMaxHp = 0;
    m_observedMaxMp = 0;
    ResetTelemetryStabilityStats();
    SyncOffsetBuffersFromConfig();
    m_offsetStatusMessage = "Ofsetler yuklendi: " + filePath;
    m_offsetStatusIsError = false;
    AddLog(m_offsetStatusMessage);
    return true;
}

bool GameAutomationEngine::SaveOffsetsToFile(const std::string& filePath) {
    if (!Metin2::SaveOffsetsIni(filePath, m_offsets)) {
        m_offsetStatusMessage = "Dosyaya yazilamadi: " + filePath;
        m_offsetStatusIsError = true;
        AddLog("Ofset kaydetme hatasi: " + m_offsetStatusMessage);
        return false;
    }

    m_offsetsFilePath = filePath;
    m_offsetStatusMessage = "Ofsetler kaydedildi: " + filePath;
    m_offsetStatusIsError = false;
    AddLog(m_offsetStatusMessage);
    return true;
}

void GameAutomationEngine::SetSettingsFilePath(const std::string& filePath) {
    if (!filePath.empty()) {
        m_settingsFilePath = filePath;
    }
}

bool GameAutomationEngine::LoadSettingsFromFile(const std::string& filePath) {
    std::string err;
    M2BotLogic::BotSettings loaded{};
    if (!M2BotLogic::LoadSettingsIni(filePath, loaded, &err)) {
        m_offsetStatusMessage = err.empty() ? "Ayar dosyasi yuklenemedi." : err;
        m_offsetStatusIsError = true;
        AddLog("Ayar yukleme hatasi: " + m_offsetStatusMessage);
        return false;
    }

    m_settings = std::move(loaded);
    m_settingsFilePath = filePath;
    CopyStringToBuffer(m_settings.chatMessage, m_chatMacro.messageBuffer, sizeof(m_chatMacro.messageBuffer));
    m_offsetStatusMessage = "Ayarlar yuklendi: " + filePath;
    m_offsetStatusIsError = false;
    AddLog(m_offsetStatusMessage);
    return true;
}

bool GameAutomationEngine::SaveSettingsToFile(const std::string& filePath) {
    m_settings.chatMessage = m_chatMacro.messageBuffer;
    if (!M2BotLogic::SaveSettingsIni(filePath, m_settings)) {
        m_offsetStatusMessage = "Ayar dosyasina yazilamadi: " + filePath;
        m_offsetStatusIsError = true;
        AddLog("Ayar kaydetme hatasi: " + m_offsetStatusMessage);
        return false;
    }

    m_settingsFilePath = filePath;
    m_offsetStatusMessage = "Ayarlar kaydedildi: " + filePath;
    m_offsetStatusIsError = false;
    AddLog(m_offsetStatusMessage);
    return true;
}

void GameAutomationEngine::AddLog(const std::string& message) {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    char prefix[32]{};
    std::snprintf(prefix, sizeof(prefix), "[%02u:%02u:%02u] ", st.wHour, st.wMinute, st.wSecond);
    m_logs.push_back(std::string(prefix) + message);
    while (m_logs.size() > kMaxLogEntries) {
        m_logs.pop_front();
    }
}

bool GameAutomationEngine::IsExtendedVirtualKey(uint16_t vk) noexcept {
    switch (vk) {
    case VK_INSERT:
    case VK_DELETE:
    case VK_HOME:
    case VK_END:
    case VK_PRIOR:
    case VK_NEXT:
    case VK_LEFT:
    case VK_UP:
    case VK_RIGHT:
    case VK_DOWN:
    case VK_RCONTROL:
    case VK_RMENU:
    case VK_DIVIDE:
        return true;
    default:
        return false;
    }
}

void GameAutomationEngine::DispatchKeyDown(HWND hwnd, uint16_t vk, M2BotLogic::InputMethod method) {
    const UINT scanCode = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
    const bool extended = IsExtendedVirtualKey(vk);

    if (method == M2BotLogic::InputMethod::ForegroundSendInput) {
        if (!hwnd || GetForegroundWindow() != hwnd) {
            return;
        }
        INPUT input{};
        input.type = INPUT_KEYBOARD;
        if (scanCode != 0) {
            input.ki.wVk = 0;
            input.ki.wScan = static_cast<WORD>(scanCode);
            input.ki.dwFlags = KEYEVENTF_SCANCODE | (extended ? KEYEVENTF_EXTENDEDKEY : 0);
        } else {
            input.ki.wVk = vk;
            input.ki.dwFlags = extended ? KEYEVENTF_EXTENDEDKEY : 0;
        }
        SendInput(1, &input, sizeof(INPUT));
        return;
    }

    if (!hwnd || !IsWindow(hwnd)) {
        return;
    }
    const uint32_t rawParam =
        1u |
        ((scanCode & 0xFFu) << 16) |
        (extended ? 0x01000000u : 0u);
    PostMessageW(hwnd, WM_KEYDOWN, static_cast<WPARAM>(vk), static_cast<LPARAM>(rawParam));
}

void GameAutomationEngine::DispatchKeyUp(HWND hwnd, uint16_t vk, M2BotLogic::InputMethod method) {
    const UINT scanCode = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
    const bool extended = IsExtendedVirtualKey(vk);

    if (method == M2BotLogic::InputMethod::ForegroundSendInput) {
        INPUT input{};
        input.type = INPUT_KEYBOARD;
        if (scanCode != 0) {
            input.ki.wVk = 0;
            input.ki.wScan = static_cast<WORD>(scanCode);
            input.ki.dwFlags = KEYEVENTF_SCANCODE | KEYEVENTF_KEYUP | (extended ? KEYEVENTF_EXTENDEDKEY : 0);
        } else {
            input.ki.wVk = vk;
            input.ki.dwFlags = KEYEVENTF_KEYUP | (extended ? KEYEVENTF_EXTENDEDKEY : 0);
        }
        SendInput(1, &input, sizeof(INPUT));
        return;
    }

    if (!hwnd || !IsWindow(hwnd)) {
        return;
    }
    const uint32_t rawParam =
        1u |
        ((scanCode & 0xFFu) << 16) |
        (extended ? 0x01000000u : 0u) |
        0xC0000000u;
    PostMessageW(hwnd, WM_KEYUP, static_cast<WPARAM>(vk), static_cast<LPARAM>(rawParam));
}

void GameAutomationEngine::DispatchTextUtf8(HWND hwnd,
                                            const std::string& textUtf8,
                                            M2BotLogic::InputMethod method) {
    if (textUtf8.empty() || !hwnd || !IsWindow(hwnd)) {
        return;
    }
    const std::wstring wide = MemoryManager::Utf8ToWide(textUtf8);
    if (wide.empty()) {
        return;
    }

    if (method == M2BotLogic::InputMethod::ForegroundSendInput) {
        if (GetForegroundWindow() != hwnd) {
            return;
        }
        std::vector<INPUT> inputs;
        inputs.reserve(wide.size() * 2);
        for (wchar_t ch : wide) {
            INPUT down{};
            down.type = INPUT_KEYBOARD;
            down.ki.wScan = static_cast<WORD>(ch);
            down.ki.dwFlags = KEYEVENTF_UNICODE;
            inputs.push_back(down);

            INPUT up = down;
            up.ki.dwFlags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP;
            inputs.push_back(up);
        }
        if (!inputs.empty()) {
            SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT));
        }
        return;
    }

    for (wchar_t ch : wide) {
        PostMessageW(hwnd, WM_CHAR, static_cast<WPARAM>(ch), 1);
    }
}

void GameAutomationEngine::ProcessPendingKeyReleases(uint64_t nowMs) {
    for (auto it = m_pendingKeyReleases.begin(); it != m_pendingKeyReleases.end();) {
        if (nowMs >= it->releaseAtMs) {
            DispatchKeyUp(m_gameHwnd, it->vk, it->method);
            it = m_pendingKeyReleases.erase(it);
        } else {
            ++it;
        }
    }
}

void GameAutomationEngine::ReleaseAllPendingKeys() {
    for (const auto& pending : m_pendingKeyReleases) {
        DispatchKeyUp(m_gameHwnd, pending.vk, pending.method);
    }
    m_pendingKeyReleases.clear();
}

bool GameAutomationEngine::PressKey(uint16_t vk, uint64_t nowMs) {
    for (const auto& pending : m_pendingKeyReleases) {
        if (pending.vk == vk) {
            return false;
        }
    }

    if (m_settings.inputMethod == M2BotLogic::InputMethod::ForegroundSendInput) {
        if (!m_gameHwnd || GetForegroundWindow() != m_gameHwnd) {
            return false;
        }
    } else {
        if (!m_gameHwnd || !IsWindow(m_gameHwnd)) {
            return false;
        }
    }

    const uint64_t holdMs = m_settings.attackSpeedBoost ? 12ULL : kKeyHoldDurationMs;
    DispatchKeyDown(m_gameHwnd, vk, m_settings.inputMethod);
    m_pendingKeyReleases.push_back({ vk, m_settings.inputMethod, nowMs + holdMs });
    return true;
}

bool GameAutomationEngine::TeleportPlayerTo(MemoryManager& memory,
                                            float worldX,
                                            float worldY,
                                            const char* reason) {
    const uint64_t coordBase = GetPlayerCoordBase();
    if (!memory.IsAttached() || !memory.HasWriteAccess() ||
        coordBase == 0 || !m_offsets.HasCoordOffsets()) {
        m_mapTeleport.statusMessage = "Teleport için R/W erişimi ve konum ofsetleri (X/Y) gerekli.";
        return false;
    }
    if (!M2BotLogic::IsValidCoordinate(worldX, worldY)) {
        m_mapTeleport.statusMessage = "Geçersiz hedef koordinatı.";
        return false;
    }

    if (!memory.WriteMemory<float>(coordBase + m_offsets.offPosX, worldX) ||
        !memory.WriteMemory<float>(coordBase + m_offsets.offPosY, worldY)) {
        m_mapTeleport.statusMessage = "Koordinat belleğe yazılamadı.";
        return false;
    }

    m_telemetry.posX = worldX;
    m_telemetry.posY = worldY;
    m_mapTeleport.lastTeleportX = worldX;
    m_mapTeleport.lastTeleportY = worldY;
    m_mapTeleport.hasLastTeleport = true;

    char msg[128]{};
    std::snprintf(msg, sizeof(msg), "Teleport (%s): %.1f, %.1f", reason ? reason : "Harita", worldX, worldY);
    m_mapTeleport.statusMessage = msg;
    AddLog(msg);
    return true;
}

void GameAutomationEngine::UpdatePlayerAndEntities(MemoryManager& memory, uint64_t nowMs) {
    if (!m_scanTimer.TryConsume(nowMs, m_settings.scanIntervalMs)) {
        return;
    }

    m_telemetry.Clear();

    if (m_moduleBase == 0) {
        m_playerBaseAddress = 0;
        m_coordBaseAddress = 0;
        m_manaBaseAddress = 0;
        return;
    }

    uint64_t playerBase = 0;
    if (m_offsets.localPlayer != 0) {
        const uint64_t lpModBase = m_offsets.localPlayerModule.empty()
            ? m_moduleBase
            : memory.GetModuleBaseForName(m_offsets.localPlayerModule);
        if (lpModBase == 0 ||
            !memory.ReadPointerChainAddress(lpModBase + m_offsets.localPlayer, m_offsets.playerChain, playerBase)) {
            playerBase = 0;
        }
    }
    m_playerBaseAddress = playerBase;

    uint64_t coordBase = playerBase;
    if (m_offsets.coordBase != 0) {
        coordBase = 0;
        const uint64_t cbModBase = m_offsets.coordBaseModule.empty()
            ? m_moduleBase
            : memory.GetModuleBaseForName(m_offsets.coordBaseModule);
        if (cbModBase == 0 ||
            !memory.ReadPointerChainAddress(cbModBase + m_offsets.coordBase, m_offsets.coordChain, coordBase)) {
            coordBase = 0;
        }
        m_coordBaseAddress = coordBase;
    } else {
        m_coordBaseAddress = 0;
    }

    uint64_t manaBase = playerBase;
    if (m_offsets.manaBase != 0) {
        manaBase = 0;
        const uint64_t mbModBase = m_offsets.manaBaseModule.empty()
            ? m_moduleBase
            : memory.GetModuleBaseForName(m_offsets.manaBaseModule);
        if (mbModBase == 0 ||
            !memory.ReadPointerChainAddress(mbModBase + m_offsets.manaBase, m_offsets.manaChain, manaBase)) {
            manaBase = 0;
        }
        m_manaBaseAddress = manaBase;
    } else {
        m_manaBaseAddress = 0;
    }

    std::string diag;
    auto appendDiag = [&](const std::string& msg) {
        if (!diag.empty()) {
            diag += " | ";
        }
        diag += msg;
    };

    // 1. HP / MaxHP / MP okuma (koordinattan bagimsiz)
    if (m_offsets.HasHpOffsets()) {
        if (playerBase == 0) {
            appendDiag("LocalPlayer pointer çözülemiyor");
        } else {
            uint8_t hpBuf[16]{};
            size_t hpBytes = 0;
            uint32_t hp = 0;
            const bool hpReadOk =
                ReadHpBytesFromMemory(memory, playerBase + m_offsets.offHP, m_offsets.hpValueType, hpBuf, hpBytes) &&
                M2BotLogic::DecodeHpFromBytes(hpBuf, hpBytes, m_offsets.hpValueType, hp);

            if (!hpReadOk) {
                appendDiag("OffHP okunamıyor veya geçersiz değer");
            } else if (hp > 200000000U) {
                appendDiag("OffHP olağandışı büyük değer veriyor (yanlış ofset veya veri tipi)");
            } else {
                uint32_t maxHp = 0;
                bool maxOk = false;
                if (m_offsets.offMaxHP != 0) {
                    uint8_t maxBuf[16]{};
                    size_t maxBytes = 0;
                    maxOk =
                        ReadHpBytesFromMemory(memory, playerBase + m_offsets.offMaxHP, m_offsets.hpValueType, maxBuf, maxBytes) &&
                        M2BotLogic::DecodeHpFromBytes(maxBuf, maxBytes, m_offsets.hpValueType, maxHp);
                    if (!maxOk || maxHp > 200000000U) {
                        maxOk = false;
                        appendDiag("OffMaxHP geçersiz değer veriyor");
                    }
                }
                if (!maxOk) {
                    if (hp > m_observedMaxHp) {
                        m_observedMaxHp = hp;
                    }
                    maxHp = std::max(hp, m_observedMaxHp);
                } else if (maxHp > m_observedMaxHp) {
                    m_observedMaxHp = maxHp;
                }

                m_telemetry.currentHP = hp;
                m_telemetry.maxHP = maxHp;
                m_telemetry.hpPercent = M2BotLogic::ComputeHpPercent(hp, maxHp);
                m_telemetry.hpValid = true;
            }
        }
    } else if (m_offsets.localPlayer != 0) {
        appendDiag("OffHP henüz atanmadı");
    }

    // 1b. SP / Mana okuma (HP veya ayri ManaBase uzerinden)
    if (m_offsets.HasManaOffsets() && manaBase != 0) {
        uint8_t mpBuf[16]{};
        size_t mpBytes = 0;
        uint32_t mp = 0;
        if (ReadHpBytesFromMemory(memory, manaBase + m_offsets.offMP, m_offsets.hpValueType, mpBuf, mpBytes) &&
            M2BotLogic::DecodeHpFromBytes(mpBuf, mpBytes, m_offsets.hpValueType, mp) &&
            mp <= 200000000U) {
            uint32_t maxMp = 0;
            bool maxMpOk = false;
            if (m_offsets.offMaxMP != 0) {
                uint8_t maxMpBuf[16]{};
                size_t maxMpBytes = 0;
                maxMpOk =
                    ReadHpBytesFromMemory(memory, manaBase + m_offsets.offMaxMP, m_offsets.hpValueType, maxMpBuf, maxMpBytes) &&
                    M2BotLogic::DecodeHpFromBytes(maxMpBuf, maxMpBytes, m_offsets.hpValueType, maxMp) &&
                    maxMp > 0 && maxMp <= 200000000U;
            }
            if (!maxMpOk) {
                if (mp > m_observedMaxMp) {
                    m_observedMaxMp = mp;
                }
                maxMp = std::max(mp, m_observedMaxMp);
            } else if (maxMp > m_observedMaxMp) {
                m_observedMaxMp = maxMp;
            }
            m_telemetry.currentMP = mp;
            m_telemetry.maxMP = maxMp;
            m_telemetry.mpPercent = M2BotLogic::ComputeHpPercent(mp, maxMp);
            m_telemetry.manaValid = true;
        }
    }

    // 2. Konum (X, Y) okuma (HP'den bagimsiz)
    if (m_offsets.HasCoordOffsets()) {
        if (coordBase == 0) {
            appendDiag("Konum tabanı çözülemiyor");
        } else {
            float posX = 0.0f;
            float posY = 0.0f;
            const bool readPosOk =
                memory.ReadMemory<float>(coordBase + m_offsets.offPosX, posX) &&
                memory.ReadMemory<float>(coordBase + m_offsets.offPosY, posY);
            if (!readPosOk) {
                appendDiag("OffPosX/OffPosY okunamıyor");
            } else if (!M2BotLogic::IsValidCoordinate(posX, posY)) {
                appendDiag("OffPosX/OffPosY geçersiz (koordinat değil - yanlış ofset!)");
            } else {
                m_telemetry.posX = posX;
                m_telemetry.posY = posY;
                m_telemetry.coordsValid = true;
            }
        }
    } else if (m_offsets.localPlayer != 0 || m_offsets.coordBase != 0) {
        appendDiag("OffPosX / OffPosY henüz atanmadı");
    }

    uint8_t playerDeadByte = 0;
    if (coordBase != 0 && m_offsets.offIsDead != 0) {
        memory.ReadMemory<uint8_t>(coordBase + m_offsets.offIsDead, playerDeadByte);
    }

    // Taban pointer ve deger kararliligi izleme (yanlis / dongusel pointer tespiti)
    if (m_stabilityWindowStartMs == 0 || nowMs < m_stabilityWindowStartMs || (nowMs - m_stabilityWindowStartMs) >= 2000ULL) {
        m_stabilityWindowStartMs = nowMs;
        m_baseUnstableWarning = (m_playerBaseJumpCount >= 2u || m_coordBaseJumpCount >= 2u);
        m_valueVolatileWarning = (m_hpJitterCount >= 10u || m_coordJitterCount >= 2u);
        m_playerBaseJumpCount = 0;
        m_coordBaseJumpCount = 0;
        m_hpJitterCount = 0;
        m_coordJitterCount = 0;
    }

    if (playerBase != 0) {
        if (m_prevPlayerBaseObserved != 0 && playerBase != m_prevPlayerBaseObserved) {
            ++m_playerBaseJumpCount;
        }
        m_prevPlayerBaseObserved = playerBase;
    }
    if (m_offsets.coordBase != 0 && coordBase != 0) {
        if (m_prevCoordBaseObserved != 0 && coordBase != m_prevCoordBaseObserved) {
            ++m_coordBaseJumpCount;
        }
        m_prevCoordBaseObserved = coordBase;
    }
    if (m_telemetry.hpValid) {
        if (m_prevHpObserved != 0 && m_telemetry.currentHP != m_prevHpObserved) {
            ++m_hpJitterCount;
        }
        m_prevHpObserved = m_telemetry.currentHP;
    }
    if (m_telemetry.coordsValid) {
        if (m_prevXObserved != 0.0f || m_prevYObserved != 0.0f) {
            const float dx = std::abs(m_telemetry.posX - m_prevXObserved);
            const float dy = std::abs(m_telemetry.posY - m_prevYObserved);
            if (dx > 1500.0f || dy > 1500.0f) {
                ++m_coordJitterCount;
            }
        }
        m_prevXObserved = m_telemetry.posX;
        m_prevYObserved = m_telemetry.posY;
    }

    if (m_baseUnstableWarning || m_playerBaseJumpCount >= 2u || m_coordBaseJumpCount >= 2u) {
        appendDiag("Yanlış/geçici pointer: Taban adresi sürekli değişiyor! Adım 2-3'ten [SABİT] seçin");
    } else if (m_valueVolatileWarning || m_hpJitterCount >= 10u || m_coordJitterCount >= 2u) {
        appendDiag("Değerler aşırı sık değişiyor/sıçrıyor - yanlış ofset veya oynak pointer seçilmiş olabilir");
    }

    m_telemetry.playerValid = m_telemetry.hpValid && m_telemetry.coordsValid;
    m_telemetry.isDead =
        (m_telemetry.hpValid && m_telemetry.currentHP == 0) ||
        (m_offsets.offIsDead != 0 && playerDeadByte != 0);
    m_telemetry.diagnosticMessage = std::move(diag);

    if (m_telemetry.hpValid) {
        const auto recStep = M2BotLogic::StepDeathRecovery(
            nowMs, true, m_telemetry.currentHP, m_telemetry.hpPercent,
            m_telemetry.isDead, m_settings, m_deathRecovery);
        m_telemetry.recoveryPhase = m_deathRecovery.phase;
        m_telemetry.combatPaused = recStep.combatPaused;

        if (recStep.justDied) {
            AddLog("Karakter öldü! Yeniden kalkma bekleniyor...");
        }
        if (recStep.shouldPressRespawn) {
            if (PressKey(GetOptionVk(kRespawnKeyOptions, m_settings.respawnKeyIndex), nowMs)) {
                AddLog("Yeniden kalkma tuşu gönderildi.");
            }
        }
        if (recStep.justStartedRecovering) {
            AddLog("Karakter kalktı! HP dolana kadar saldırı beklemede.");
        }
        if (recStep.justRecovered) {
            AddLog("HP hedef eşiğe ulaştı! Saldırıya devam ediliyor.");
        }

        M2BotLogic::SyncPotionTrackerWithTelemetry(m_settings, m_telemetry, m_potDepletion);
        m_telemetry.outOfPots = m_settings.stopAttackWhenOutOfPots && m_potDepletion.depleted;
    }

    if (!m_telemetry.coordsValid || !m_offsets.HasEntityOffsets()) {
        return;
    }

    const float posX = m_telemetry.posX;
    const float posY = m_telemetry.posY;
    const uint64_t selfEntityBase = coordBase;

    const uint64_t elModBase = m_offsets.entityListModule.empty()
        ? m_moduleBase
        : memory.GetModuleBaseForName(m_offsets.entityListModule);
    uint64_t listPtr = 0;
    if (elModBase == 0 ||
        !memory.ReadPointerChainAddress(elModBase + m_offsets.entityListBase, m_offsets.entityListChain, listPtr) ||
        listPtr == 0) {
        return;
    }

    const size_t entityCount = std::clamp(
        m_offsets.entityCount, Metin2::kMinEntityCount, Metin2::kMaxEntityCount);
    const size_t ptrSize = memory.GetPointerSize();

    m_entityPtrBuffer.resize(entityCount * ptrSize);
    m_candidatePtrs.clear();
    m_candidatePtrs.reserve(entityCount);

    if (memory.ReadBytes(listPtr, m_entityPtrBuffer.data(), m_entityPtrBuffer.size())) {
        for (size_t i = 0; i < entityCount; ++i) {
            uint64_t entPtr = 0;
            if (ptrSize == 4) {
                uint32_t p32 = 0;
                std::memcpy(&p32, m_entityPtrBuffer.data() + i * 4, 4);
                entPtr = static_cast<uint64_t>(p32);
            } else {
                std::memcpy(&entPtr, m_entityPtrBuffer.data() + i * 8, 8);
            }
            if (entPtr != 0 && entPtr != selfEntityBase) {
                m_candidatePtrs.push_back(entPtr);
            }
        }
    } else {
        for (size_t i = 0; i < entityCount; ++i) {
            uint64_t entPtr = 0;
            if (memory.ReadPointer(listPtr + (i * ptrSize), entPtr) &&
                entPtr != 0 && entPtr != selfEntityBase) {
                m_candidatePtrs.push_back(entPtr);
            }
        }
    }

    std::sort(m_candidatePtrs.begin(), m_candidatePtrs.end());
    m_candidatePtrs.erase(std::unique(m_candidatePtrs.begin(), m_candidatePtrs.end()), m_candidatePtrs.end());

    const auto sliceLayout = M2BotLogic::EntitySliceLayout::FromOffsets(m_offsets);
    if (sliceLayout.canBatch) {
        m_entitySliceBuffer.resize(sliceLayout.spanSize);
    }

    const bool readEntityHp = (m_offsets.coordBase == 0 && m_offsets.offHP != 0);
    for (uint64_t entityPtr : m_candidatePtrs) {
        uint32_t entityHP = 0;
        uint32_t entityMaxHP = 0;
        uint32_t entityVID = 0;
        uint32_t entityType = 0;
        uint8_t isDead = 0;
        float entX = 0.0f;
        float entY = 0.0f;

        bool readOk = false;
        if (sliceLayout.canBatch &&
            memory.ReadBytes(entityPtr + sliceLayout.minOffset, m_entitySliceBuffer.data(), sliceLayout.spanSize)) {
            readOk =
                (!readEntityHp || sliceLayout.ExtractHp(m_entitySliceBuffer, m_offsets.offHP, m_offsets.hpValueType, entityHP)) &&
                sliceLayout.Extract(m_entitySliceBuffer, m_offsets.offVID, entityVID) &&
                sliceLayout.Extract(m_entitySliceBuffer, m_offsets.offPosX, entX) &&
                sliceLayout.Extract(m_entitySliceBuffer, m_offsets.offPosY, entY);
            if (readOk && readEntityHp && m_offsets.offMaxHP != 0) {
                sliceLayout.ExtractHp(m_entitySliceBuffer, m_offsets.offMaxHP, m_offsets.hpValueType, entityMaxHP);
            }
            if (readOk && m_offsets.offType != 0) {
                sliceLayout.Extract(m_entitySliceBuffer, m_offsets.offType, entityType);
            }
            if (readOk && m_offsets.offIsDead != 0) {
                sliceLayout.Extract(m_entitySliceBuffer, m_offsets.offIsDead, isDead);
            }
        } else {
            bool hpOk = !readEntityHp;
            if (readEntityHp) {
                uint8_t hb[16]{};
                size_t hbLen = 0;
                hpOk = ReadHpBytesFromMemory(memory, entityPtr + m_offsets.offHP, m_offsets.hpValueType, hb, hbLen) &&
                       M2BotLogic::DecodeHpFromBytes(hb, hbLen, m_offsets.hpValueType, entityHP);
            }
            readOk =
                hpOk &&
                memory.ReadMemory<uint32_t>(entityPtr + m_offsets.offVID, entityVID) &&
                memory.ReadMemory<float>(entityPtr + m_offsets.offPosX, entX) &&
                memory.ReadMemory<float>(entityPtr + m_offsets.offPosY, entY);
            if (readOk && readEntityHp && m_offsets.offMaxHP != 0) {
                uint8_t mb[16]{};
                size_t mbLen = 0;
                if (ReadHpBytesFromMemory(memory, entityPtr + m_offsets.offMaxHP, m_offsets.hpValueType, mb, mbLen)) {
                    M2BotLogic::DecodeHpFromBytes(mb, mbLen, m_offsets.hpValueType, entityMaxHP);
                }
            }
            if (readOk && m_offsets.offType != 0) {
                memory.ReadMemory<uint32_t>(entityPtr + m_offsets.offType, entityType);
            }
            if (readOk && m_offsets.offIsDead != 0) {
                memory.ReadMemory<uint8_t>(entityPtr + m_offsets.offIsDead, isDead);
            }
        }

        if (!readOk ||
            !M2BotLogic::ShouldIncludeEntity(
                m_offsets, entityPtr, selfEntityBase, entityHP, entityMaxHP, entityVID, entX, entY, entityType, isDead)) {
            continue;
        }

        ++m_telemetry.visibleEntityCount;
        const float dist = M2BotLogic::Distance2D(posX, posY, entX, entY);
        const float collectRange = std::max(m_settings.pullDistance, m_settings.mapRadarRange);
        if (dist <= collectRange) {
            if (dist <= m_settings.pullDistance) {
                ++m_telemetry.inRangeCount;
            }
            if (dist <= m_settings.aoeAttackRadius) {
                ++m_telemetry.aoeCount;
            }
            M2BotLogic::EntityInfo info{};
            info.address = entityPtr;
            info.vid = entityVID;
            info.hp = entityHP;
            info.maxHp = entityMaxHP;
            info.type = entityType;
            info.category = M2BotLogic::ClassifyEntityCategory(m_offsets, entityType, entityMaxHP);
            info.posX = entX;
            info.posY = entY;
            info.distance = dist;
            m_telemetry.nearbyEntities.push_back(info);
        }
    }

    std::sort(
        m_telemetry.nearbyEntities.begin(),
        m_telemetry.nearbyEntities.end(),
        [](const M2BotLogic::EntityInfo& a, const M2BotLogic::EntityInfo& b) {
            return a.distance < b.distance;
        });

    const int primaryIdx = M2BotLogic::SelectPrimaryTargetIndex(m_telemetry.nearbyEntities, m_settings);
    if (primaryIdx >= 0) {
        const auto& primary = m_telemetry.nearbyEntities[static_cast<size_t>(primaryIdx)];
        m_telemetry.nearestVID = primary.vid;
        m_telemetry.nearestCategory = primary.category;
        m_telemetry.nearestDistance = primary.distance;

        // Opsiyonel: Uzak Metin/Boss hedefine adim adim yaklas
        if (m_settings.autoFarm && m_settings.moveToPriorityTarget &&
            !m_telemetry.combatPaused && !m_telemetry.isDead && !m_telemetry.outOfPots &&
            memory.HasWriteAccess() && m_approachTimer.TryConsume(nowMs, 180)) {
            float nextX = 0.0f;
            float nextY = 0.0f;
            if (M2BotLogic::ComputeApproachStep(
                    m_telemetry.posX, m_telemetry.posY,
                    primary.posX, primary.posY,
                    m_settings.meleeApproachRange,
                    m_settings.teleportStepSize,
                    nextX, nextY)) {
                memory.WriteMemory<float>(selfEntityBase + m_offsets.offPosX, nextX);
                memory.WriteMemory<float>(selfEntityBase + m_offsets.offPosY, nextY);
                m_telemetry.posX = nextX;
                m_telemetry.posY = nextY;
            }
        }
    }

    // Toplu Cekme / Demet Yap (Alan icine toplama)
    if (!m_telemetry.nearbyEntities.empty() &&
        m_settings.mobPull && !m_telemetry.combatPaused && !m_telemetry.isDead && !m_telemetry.outOfPots &&
        memory.HasWriteAccess() && m_pullTimer.TryConsume(nowMs, m_settings.pullIntervalMs)) {
        float targetX = 0.0f;
        float targetY = 0.0f;
        M2BotLogic::ComputeMagnetTarget(
            m_telemetry.posX, m_telemetry.posY, m_settings.pullOffsetX, m_settings.pullOffsetY, targetX, targetY);

        if (M2BotLogic::IsValidCoordinate(targetX, targetY)) {
            const int pullLimit = std::max(1, m_settings.maxPullPerTick);
            for (size_t i = 0; i < m_telemetry.nearbyEntities.size() && m_telemetry.pulledCount < pullLimit; ++i) {
                auto& ent = m_telemetry.nearbyEntities[i];
                if (!M2BotLogic::ShouldPullEntity(m_settings, ent)) {
                    continue;
                }
                if (memory.WriteMemory<float>(ent.address + m_offsets.offPosX, targetX) &&
                    memory.WriteMemory<float>(ent.address + m_offsets.offPosY, targetY)) {
                    ent.pulledThisTick = true;
                    ++m_telemetry.pulledCount;
                }
            }
        }
    }
}

void GameAutomationEngine::RestoreMemoryMods(MemoryManager& memory) {
    const uint64_t actorBase = GetPlayerCoordBase();
    if (memory.IsAttached() && memory.HasWriteAccess() && actorBase != 0) {
        if (m_wallhackApplied && m_offsets.offWallhack != 0) {
            const uint8_t offByte = static_cast<uint8_t>(m_offsets.wallhackOffValue & 0xFFu);
            memory.WriteMemory<uint8_t>(actorBase + m_offsets.offWallhack, offByte);
        }
        if (m_attackSpeedApplied && m_offsets.offAttackSpeed != 0) {
            memory.WriteMemory<float>(actorBase + m_offsets.offAttackSpeed, m_settings.attackSpeedBaseline);
        }
    }
    m_wallhackApplied = false;
    m_attackSpeedApplied = false;
}

void GameAutomationEngine::ProcessMemoryMods(MemoryManager& memory) {
    const uint64_t actorBase = GetPlayerCoordBase();
    if (!memory.HasWriteAccess() || actorBase == 0) {
        return;
    }

    // Wallhack ofset yonetimi
    if (m_offsets.offWallhack != 0) {
        if (m_settings.wallhack) {
            const uint8_t onByte = static_cast<uint8_t>(m_offsets.wallhackOnValue & 0xFFu);
            if (memory.WriteMemory<uint8_t>(actorBase + m_offsets.offWallhack, onByte)) {
                m_wallhackApplied = true;
            }
        } else if (m_wallhackApplied) {
            const uint8_t offByte = static_cast<uint8_t>(m_offsets.wallhackOffValue & 0xFFu);
            memory.WriteMemory<uint8_t>(actorBase + m_offsets.offWallhack, offByte);
            m_wallhackApplied = false;
        }
    }

    // Vurus hizi arttirma ofset yonetimi
    if (m_offsets.offAttackSpeed != 0) {
        if (m_settings.attackSpeedBoost) {
            const float targetSpeed = std::clamp(m_settings.attackSpeedValue, 0.5f, 10.0f);
            if (memory.WriteMemory<float>(actorBase + m_offsets.offAttackSpeed, targetSpeed)) {
                m_attackSpeedApplied = true;
            }
        } else if (m_attackSpeedApplied) {
            memory.WriteMemory<float>(actorBase + m_offsets.offAttackSpeed, m_settings.attackSpeedBaseline);
            m_attackSpeedApplied = false;
        }
    }
}

void GameAutomationEngine::ProcessChatMacro(uint64_t nowMs) {
    switch (m_chatMacro.phase) {
    case ChatMacroState::Phase::Idle: {
        const bool due = m_settings.autoChat &&
            m_chatMacro.timer.TryConsume(nowMs, std::max<uint32_t>(2000u, m_settings.chatIntervalMs));
        if (due || m_chatMacro.triggerImmediate) {
            m_chatMacro.triggerImmediate = false;
            m_settings.chatMessage = m_chatMacro.messageBuffer;
            if (!Metin2::TrimCopy(m_settings.chatMessage).empty()) {
                if (PressKey(VK_RETURN, nowMs)) {
                    m_chatMacro.phase = ChatMacroState::Phase::WaitAfterOpen;
                    m_chatMacro.nextStepAtMs = nowMs + 140;
                }
            }
        }
        break;
    }

    case ChatMacroState::Phase::WaitAfterOpen:
        if (nowMs >= m_chatMacro.nextStepAtMs) {
            DispatchTextUtf8(m_gameHwnd, m_settings.chatMessage, m_settings.inputMethod);
            m_chatMacro.phase = ChatMacroState::Phase::WaitAfterText;
            m_chatMacro.nextStepAtMs = nowMs + 90;
        }
        break;

    case ChatMacroState::Phase::WaitAfterText:
        if (nowMs >= m_chatMacro.nextStepAtMs) {
            if (PressKey(VK_RETURN, nowMs) || nowMs >= m_chatMacro.nextStepAtMs + 1000ULL) {
                m_chatMacro.phase = ChatMacroState::Phase::Idle;
            }
        }
        break;
    }
}

void GameAutomationEngine::ProcessAutomation(MemoryManager& memory, uint64_t nowMs) {
    // 1. HP Pot & Pot Bitince Saldiri Durdurma
    if (M2BotLogic::ShouldTriggerAutoPot(m_settings, m_telemetry) &&
        m_potTimer.Ready(nowMs, m_settings.potCooldownMs)) {
        if (!m_potDepletion.depleted || !m_settings.stopAttackWhenOutOfPots) {
            if (PressKey(GetOptionVk(kSlotKeyOptions, m_settings.potKeyIndex), nowMs)) {
                m_potTimer.TryConsume(nowMs, m_settings.potCooldownMs);
                if (m_settings.stopAttackWhenOutOfPots) {
                    M2BotLogic::OnPotionAttempted(
                        m_telemetry.currentHP, m_settings.maxPotRetriesWithoutHeal, m_potDepletion);
                    if (m_potDepletion.depleted) {
                        m_telemetry.outOfPots = true;
                        AddLog("HP potu tükendi! Saldırı güvenli şekilde durduruldu.");
                    }
                }
            }
        }
    }

    // 2. Mana / SP Potu
    if (M2BotLogic::ShouldTriggerAutoManaPot(m_settings, m_telemetry) &&
        m_manaPotTimer.Ready(nowMs, m_settings.manaPotCooldownMs)) {
        if (PressKey(GetOptionVk(kSlotKeyOptions, m_settings.manaPotKeyIndex), nowMs)) {
            m_manaPotTimer.TryConsume(nowMs, m_settings.manaPotCooldownMs);
        }
    }

    // 3. Oto Saldiri & Alan Ici Coklu Hedef Vurusu (AoE Sweep)
    const uint32_t effectiveAttackCd = m_settings.attackSpeedBoost
        ? std::max<uint32_t>(25u, m_settings.attackCooldownMs / 2u)
        : m_settings.attackCooldownMs;

    if (M2BotLogic::ShouldTriggerAutoAttack(m_settings, m_telemetry) &&
        m_attackTimer.Ready(nowMs, effectiveAttackCd)) {
        uint32_t targetVidToLock = m_telemetry.nearestVID;
        if (m_settings.aoeMultiTarget && !m_telemetry.nearbyEntities.empty()) {
            const int aoeIdx = M2BotLogic::SelectNextAoeTargetIndex(
                m_telemetry.nearbyEntities, m_settings, m_aoeCursor);
            if (aoeIdx >= 0) {
                targetVidToLock = m_telemetry.nearbyEntities[static_cast<size_t>(aoeIdx)].vid;
            }
        }

        if (m_settings.lockTargetVID && targetVidToLock != 0 &&
            m_offsets.HasTargetLockOffset() && memory.HasWriteAccess()) {
            const uint64_t tvModBase = m_offsets.targetVIDModule.empty()
                ? m_moduleBase
                : memory.GetModuleBaseForName(m_offsets.targetVIDModule);
            uint64_t targetAddr = 0;
            if (tvModBase != 0 &&
                memory.ResolveFinalAddress(
                    tvModBase + m_offsets.targetVIDOffset, m_offsets.targetVIDChain, targetAddr)) {
                memory.WriteMemory<uint32_t>(targetAddr, targetVidToLock);
            }
        }
        if (PressKey(GetOptionVk(kAttackKeyOptions, m_settings.attackKeyIndex), nowMs)) {
            m_attackTimer.TryConsume(nowMs, effectiveAttackCd);
        }
    }

    // 4. Oto Alan Item Toplama
    if (m_settings.autoPickup && !m_telemetry.isDead &&
        m_pickupTimer.Ready(nowMs, m_settings.pickupCooldownMs)) {
        if (PressKey(GetOptionVk(kPickupKeyOptions, m_settings.pickupKeyIndex), nowMs)) {
            m_pickupTimer.TryConsume(nowMs, m_settings.pickupCooldownMs);
        }
    }

    // 5. Coklu Skill Rotasyonu (4 Slot)
    if (m_settings.autoSkill && !m_telemetry.isDead && !m_telemetry.combatPaused && !m_telemetry.outOfPots) {
        for (size_t i = 0; i < m_settings.skillSlots.size(); ++i) {
            const auto& slot = m_settings.skillSlots[i];
            if (slot.enabled && m_skillSlotTimers[i].Ready(nowMs, slot.cooldownMs)) {
                if (PressKey(GetOptionVk(kSlotKeyOptions, slot.keyIndex), nowMs)) {
                    m_skillSlotTimers[i].TryConsume(nowMs, slot.cooldownMs);
                    break;
                }
            }
        }
    }

    // 6. Oto Mesaj Makrosu
    ProcessChatMacro(nowMs);
}

void GameAutomationEngine::Tick(MemoryManager& memory) {
    const uint64_t nowMs = GetTickCount64();
    ProcessPendingKeyReleases(nowMs);

    if (!memory.IsAttached()) {
        if (m_lastLoggedPid != 0) {
            AddLog("[BAĞLANTI] Hedef süreç bağlantısı kesildi (önceki PID=" + std::to_string(m_lastLoggedPid) + ").");
            m_lastLoggedPid = 0;
        }
        return;
    }

    if (memory.GetPid() != m_lastLoggedPid) {
        LogProcessAttachmentInfo(memory);
    }

    UpdatePlayerAndEntities(memory, nowMs);
    ProcessMemoryMods(memory);
    ProcessAutomation(memory, nowMs);
    StepValueScan(memory, nowMs);
    StepWizardLiveWatch(memory, nowMs);
    StepPointerScan(memory, nowMs);
    StepEntityListScan(memory);
    StepCoordPairScan(memory, nowMs);
    StepAutonomousOrchestration(memory, nowMs);
    StepCandidateProfiler(memory, nowMs);
    RefreshTopScanCandidates(memory, nowMs);
    RefreshStructInspector(memory, nowMs, false);

    // Secili HP adresinin canli degerini ve kendi kendine oynayip oynamadigini olc
    if (m_wizard.selectedHpAddress == 0) {
        m_wizard.hpProbeAddr = 0;
        m_wizard.hpProbeReadable = false;
        m_wizard.hpProbeVolatile = false;
        m_wizard.hpProbeHasLast = false;
        m_wizard.hpProbeFlipCount = 0;
        m_wizard.hpProbePrevDir = 0;
    } else {
        if (m_wizard.hpProbeAddr != m_wizard.selectedHpAddress) {
            m_wizard.hpProbeAddr = m_wizard.selectedHpAddress;
            m_wizard.hpProbeFlipCount = 0;
            m_wizard.hpProbePrevDir = 0;
            m_wizard.hpProbeWindowStartMs = nowMs;
            m_wizard.hpProbeLastTickMs = 0;
            m_wizard.hpProbeVolatile = false;
            m_wizard.hpProbeHasLast = false;
            m_wizard.hpProbeReadable = false;
        }
        if (m_wizard.hpProbeLastTickMs == 0 || nowMs < m_wizard.hpProbeLastTickMs || (nowMs - m_wizard.hpProbeLastTickMs) >= 150ULL) {
            m_wizard.hpProbeLastTickMs = nowMs;
            if (m_wizard.hpProbeWindowStartMs == 0 || nowMs < m_wizard.hpProbeWindowStartMs || (nowMs - m_wizard.hpProbeWindowStartMs) >= 2000ULL) {
                m_wizard.hpProbeVolatile = (!m_wizard.hpProbeReadable || m_wizard.hpProbeFlipCount >= 5u);
                m_wizard.hpProbeFlipCount = 0;
                m_wizard.hpProbeWindowStartMs = nowMs;
            }
            uint8_t pb[16]{};
            size_t pbBytes = 0;
            uint32_t pv = 0;
            if (ReadHpBytesFromMemory(memory, m_wizard.selectedHpAddress, m_offsets.hpValueType, pb, pbBytes) &&
                M2BotLogic::DecodeHpFromBytes(pb, pbBytes, m_offsets.hpValueType, pv) &&
                pv <= 200000000U) {
                m_wizard.hpProbeReadable = true;
                m_wizard.hpProbeLiveVal = pv;
                if (m_wizard.hpProbeHasLast && pv != m_wizard.hpProbeLastVal) {
                    const int8_t dir = (pv > m_wizard.hpProbeLastVal) ? 1 : -1;
                    if (m_wizard.hpProbePrevDir != 0 && dir != m_wizard.hpProbePrevDir &&
                        m_wizard.hpProbeFlipCount < 0xFFFFu) {
                        ++m_wizard.hpProbeFlipCount;
                    }
                    m_wizard.hpProbePrevDir = dir;
                    if (M2BotLogic::IsWildHpStepJump(m_wizard.hpProbeLastVal, pv)) {
                        m_wizard.hpProbeVolatile = true;
                    }
                }
                m_wizard.hpProbeLastVal = pv;
                m_wizard.hpProbeHasLast = true;
            } else {
                m_wizard.hpProbeReadable = false;
                m_wizard.hpProbeVolatile = true;
            }
        }
    }

    // Bagli HP pointerinin gercekten hasar alinca dusup dusmedigini canli izle
    if (m_offsets.HasHpOffsets() && m_telemetry.hpValid && m_telemetry.currentHP > 0) {
        const uint64_t ptrKey =
            (m_offsets.localPlayer ^ (m_offsets.offHP << 17) ^
             (static_cast<uint64_t>(m_offsets.hpValueType) << 56) ^ m_wizard.selectedHpAddress);
        if (m_wizard.s1PtrTrackedKey != ptrKey) {
            m_wizard.s1PtrTrackedKey = ptrKey;
            m_wizard.s1PtrInitialHp = m_telemetry.currentHP;
            m_wizard.s1PtrMinHp = m_telemetry.currentHP;
            m_wizard.s1PtrSawDrop = false;
        } else if (m_telemetry.currentHP < m_wizard.s1PtrInitialHp) {
            m_wizard.s1PtrSawDrop = true;
            m_wizard.s1PtrMinHp = std::min(m_wizard.s1PtrMinHp, m_telemetry.currentHP);
        } else if (!m_wizard.s1PtrSawDrop && m_telemetry.currentHP > m_wizard.s1PtrInitialHp) {
            m_wizard.s1PtrInitialHp = m_telemetry.currentHP;
            m_wizard.s1PtrMinHp = m_telemetry.currentHP;
        }
    } else if (!m_offsets.HasHpOffsets()) {
        m_wizard.s1PtrTrackedKey = 0;
        m_wizard.s1PtrInitialHp = 0;
        m_wizard.s1PtrMinHp = 0;
        m_wizard.s1PtrSawDrop = false;
    }
}


void GameAutomationEngine::SyncOffsetBuffersFromConfig() {
    CopyStringToBuffer(m_offsets.processName, m_editorBuffers.processName, sizeof(m_editorBuffers.processName));
    CopyStringToBuffer(Metin2::FormatHex(m_offsets.localPlayer), m_editorBuffers.localPlayer, sizeof(m_editorBuffers.localPlayer));
    CopyStringToBuffer(Metin2::FormatPointerChain(m_offsets.playerChain), m_editorBuffers.playerChain, sizeof(m_editorBuffers.playerChain));
    CopyStringToBuffer(Metin2::FormatHex(m_offsets.coordBase), m_editorBuffers.coordBase, sizeof(m_editorBuffers.coordBase));
    CopyStringToBuffer(Metin2::FormatPointerChain(m_offsets.coordChain), m_editorBuffers.coordChain, sizeof(m_editorBuffers.coordChain));
    CopyStringToBuffer(Metin2::FormatHex(m_offsets.manaBase), m_editorBuffers.manaBase, sizeof(m_editorBuffers.manaBase));
    CopyStringToBuffer(Metin2::FormatPointerChain(m_offsets.manaChain), m_editorBuffers.manaChain, sizeof(m_editorBuffers.manaChain));
    CopyStringToBuffer(Metin2::FormatHex(m_offsets.entityListBase), m_editorBuffers.entityListBase, sizeof(m_editorBuffers.entityListBase));
    CopyStringToBuffer(Metin2::FormatPointerChain(m_offsets.entityListChain), m_editorBuffers.entityListChain, sizeof(m_editorBuffers.entityListChain));
    CopyStringToBuffer(Metin2::FormatHex(m_offsets.targetVIDOffset), m_editorBuffers.targetVIDOffset, sizeof(m_editorBuffers.targetVIDOffset));
    CopyStringToBuffer(Metin2::FormatPointerChain(m_offsets.targetVIDChain), m_editorBuffers.targetVIDChain, sizeof(m_editorBuffers.targetVIDChain));
    m_editorBuffers.hpValueType = std::clamp(m_offsets.hpValueType, 0, 4);
    CopyStringToBuffer(Metin2::FormatHex(m_offsets.offHP), m_editorBuffers.offHP, sizeof(m_editorBuffers.offHP));
    CopyStringToBuffer(Metin2::FormatHex(m_offsets.offMaxHP), m_editorBuffers.offMaxHP, sizeof(m_editorBuffers.offMaxHP));
    CopyStringToBuffer(Metin2::FormatHex(m_offsets.offMP), m_editorBuffers.offMP, sizeof(m_editorBuffers.offMP));
    CopyStringToBuffer(Metin2::FormatHex(m_offsets.offMaxMP), m_editorBuffers.offMaxMP, sizeof(m_editorBuffers.offMaxMP));
    CopyStringToBuffer(Metin2::FormatHex(m_offsets.offVID), m_editorBuffers.offVID, sizeof(m_editorBuffers.offVID));
    CopyStringToBuffer(Metin2::FormatHex(m_offsets.offPosX), m_editorBuffers.offPosX, sizeof(m_editorBuffers.offPosX));
    CopyStringToBuffer(Metin2::FormatHex(m_offsets.offPosY), m_editorBuffers.offPosY, sizeof(m_editorBuffers.offPosY));
    CopyStringToBuffer(Metin2::FormatHex(m_offsets.offType), m_editorBuffers.offType, sizeof(m_editorBuffers.offType));
    CopyStringToBuffer(Metin2::FormatHex(m_offsets.offIsDead), m_editorBuffers.offIsDead, sizeof(m_editorBuffers.offIsDead));
    CopyStringToBuffer(Metin2::FormatHex(m_offsets.offAttackSpeed), m_editorBuffers.offAttackSpeed, sizeof(m_editorBuffers.offAttackSpeed));
    CopyStringToBuffer(Metin2::FormatHex(m_offsets.offWallhack), m_editorBuffers.offWallhack, sizeof(m_editorBuffers.offWallhack));
    CopyStringToBuffer(Metin2::FormatHex(m_offsets.monsterTypeId), m_editorBuffers.monsterTypeId, sizeof(m_editorBuffers.monsterTypeId));
    CopyStringToBuffer(Metin2::FormatHex(m_offsets.metinTypeId), m_editorBuffers.metinTypeId, sizeof(m_editorBuffers.metinTypeId));
    CopyStringToBuffer(Metin2::FormatHex(m_offsets.bossTypeId), m_editorBuffers.bossTypeId, sizeof(m_editorBuffers.bossTypeId));
    m_editorBuffers.bossMinMaxHp = static_cast<int>(m_offsets.bossMinMaxHp);
    m_editorBuffers.wallhackOnValue = static_cast<int>(m_offsets.wallhackOnValue);
    m_editorBuffers.wallhackOffValue = static_cast<int>(m_offsets.wallhackOffValue);
    m_editorBuffers.entityCount = static_cast<int>(m_offsets.entityCount);
    m_editorBuffers.filterByType = m_offsets.filterByType;
}

bool GameAutomationEngine::ApplyOffsetBuffersToConfig(std::string& outStatus) {
    Metin2::OffsetConfig next = m_offsets;

    std::string proc = Metin2::TrimCopy(m_editorBuffers.processName);
    if (proc.empty()) {
        outStatus = "Surec adi bos olamaz.";
        return false;
    }
    next.processName = proc;

    auto parseField = [&](const char* label, const char* text, uint64_t& outVal) -> bool {
        if (!Metin2::ParseHexUint64(text, outVal)) {
            outStatus = std::string("Gecersiz hex degeri: ") + label;
            return false;
        }
        return true;
    };

    if (!parseField("LocalPlayer", m_editorBuffers.localPlayer, next.localPlayer)) return false;
    if (next.localPlayer == 0) next.localPlayerModule.clear();
    if (!Metin2::ParsePointerChain(m_editorBuffers.playerChain, next.playerChain)) {
        outStatus = "Gecersiz PlayerChain (ornek: 0x10, 0x4)";
        return false;
    }
    if (!parseField("CoordBase", m_editorBuffers.coordBase, next.coordBase)) return false;
    if (next.coordBase == 0) next.coordBaseModule.clear();
    if (!Metin2::ParsePointerChain(m_editorBuffers.coordChain, next.coordChain)) {
        outStatus = "Gecersiz CoordChain (ornek: 0x14)";
        return false;
    }
    if (!parseField("ManaBase", m_editorBuffers.manaBase, next.manaBase)) return false;
    if (next.manaBase == 0) next.manaBaseModule.clear();
    if (!Metin2::ParsePointerChain(m_editorBuffers.manaChain, next.manaChain)) {
        outStatus = "Gecersiz ManaChain (ornek: 0x10)";
        return false;
    }
    next.hpValueType = std::clamp(m_editorBuffers.hpValueType, 0, 4);
    if (!parseField("EntityListBase", m_editorBuffers.entityListBase, next.entityListBase)) return false;
    if (next.entityListBase == 0) next.entityListModule.clear();
    if (!Metin2::ParsePointerChain(m_editorBuffers.entityListChain, next.entityListChain)) {
        outStatus = "Gecersiz EntityListChain (ornek: 0x4)";
        return false;
    }
    if (!parseField("TargetVIDOffset", m_editorBuffers.targetVIDOffset, next.targetVIDOffset)) return false;
    if (next.targetVIDOffset == 0) next.targetVIDModule.clear();
    if (!Metin2::ParsePointerChain(m_editorBuffers.targetVIDChain, next.targetVIDChain)) {
        outStatus = "Gecersiz TargetVIDChain (ornek: 0x18)";
        return false;
    }
    if (!parseField("OffHP", m_editorBuffers.offHP, next.offHP)) return false;
    if (!parseField("OffMaxHP", m_editorBuffers.offMaxHP, next.offMaxHP)) return false;
    if (!parseField("OffMP", m_editorBuffers.offMP, next.offMP)) return false;
    if (!parseField("OffMaxMP", m_editorBuffers.offMaxMP, next.offMaxMP)) return false;
    if (!parseField("OffVID", m_editorBuffers.offVID, next.offVID)) return false;
    if (!parseField("OffPosX", m_editorBuffers.offPosX, next.offPosX)) return false;
    if (!parseField("OffPosY", m_editorBuffers.offPosY, next.offPosY)) return false;
    if (!parseField("OffType", m_editorBuffers.offType, next.offType)) return false;
    if (!parseField("OffIsDead", m_editorBuffers.offIsDead, next.offIsDead)) return false;
    if (!parseField("OffAttackSpeed", m_editorBuffers.offAttackSpeed, next.offAttackSpeed)) return false;
    if (!parseField("OffWallhack", m_editorBuffers.offWallhack, next.offWallhack)) return false;

    uint64_t monType = 0;
    uint64_t metType = 0;
    uint64_t bossType = 0;
    if (!parseField("MonsterTypeId", m_editorBuffers.monsterTypeId, monType)) return false;
    if (!parseField("MetinTypeId", m_editorBuffers.metinTypeId, metType)) return false;
    if (!parseField("BossTypeId", m_editorBuffers.bossTypeId, bossType)) return false;

    next.monsterTypeId = static_cast<uint32_t>(monType);
    next.metinTypeId = static_cast<uint32_t>(metType);
    next.bossTypeId = static_cast<uint32_t>(bossType);
    next.bossMinMaxHp = static_cast<uint32_t>(std::max(0, m_editorBuffers.bossMinMaxHp));
    next.wallhackOnValue = static_cast<uint32_t>(std::max(0, m_editorBuffers.wallhackOnValue));
    next.wallhackOffValue = static_cast<uint32_t>(std::max(0, m_editorBuffers.wallhackOffValue));
    next.filterByType = m_editorBuffers.filterByType;
    next.entityCount = std::clamp(
        static_cast<size_t>(std::max(1, m_editorBuffers.entityCount)),
        Metin2::kMinEntityCount,
        Metin2::kMaxEntityCount);

    m_offsets = std::move(next);
    m_observedMaxHp = 0;
    m_observedMaxMp = 0;
    ResetTelemetryStabilityStats();
    SyncOffsetBuffersFromConfig();
    outStatus = "Ofsetler uygulandi.";
    AddLog("Ofset ayarlari guncellendi.");
    return true;
}


void GameAutomationEngine::LogProcessAttachmentInfo(const MemoryManager& memory) {
    if (!memory.IsAttached()) {
        return;
    }
    m_lastLoggedPid = memory.GetPid();
    const auto allReadable = memory.QueryReadableRegions(false);
    const auto writableRegs = memory.QueryReadableRegions(true);
    uint64_t totalReadableBytes = 0;
    uint64_t totalWritableBytes = 0;
    uint64_t writableNonSysBytes = 0;
    size_t writableNonSysCount = 0;
    size_t writableSysCount = 0;
    uint64_t minWritableAddr = UINT64_MAX;
    uint64_t maxWritableAddr = 0;
    for (const auto& r : allReadable) {
        totalReadableBytes += r.size;
    }
    for (const auto& r : writableRegs) {
        totalWritableBytes += r.size;
        if (memory.IsAddressInSystemModule(r.baseAddress)) {
            ++writableSysCount;
        } else {
            ++writableNonSysCount;
            writableNonSysBytes += r.size;
            minWritableAddr = std::min(minWritableAddr, r.baseAddress);
            maxWritableAddr = std::max(maxWritableAddr, r.baseAddress + static_cast<uint64_t>(r.size));
        }
    }
    size_t gameModCount = 0, sysModCount = 0;
    for (const auto& m : memory.GetCachedModules()) {
        if (m.isSystemModule) ++sysModCount;
        else ++gameModCount;
    }

#if defined(_WIN64) || defined(__x86_64__)
    const char* botArch = "x64";
#else
    const char* botArch = "x86(Win32)";
#endif

    char buf1[320]{};
    std::snprintf(buf1, sizeof(buf1),
                  "[BAĞLANTI] Bot=%s | HedefPID=%lu | HedefMimari=%s | Yazma=%s | ModülTaban=0x%llX (%.2f MB) | Parmakİzi=%s",
                  botArch,
                  memory.GetPid(),
                  memory.IsTarget64Bit() ? "x64" : "x86(32-bit)",
                  memory.HasWriteAccess() ? "Okuma+Yazma" : "SaltOkunur",
                  static_cast<unsigned long long>(memory.GetModuleBase()),
                  static_cast<double>(memory.GetModuleSize()) / (1024.0 * 1024.0),
                  m_detectedFingerprintId.empty() ? "-" : m_detectedFingerprintId.c_str());
    AddLog(buf1);

    char buf2[320]{};
    std::snprintf(buf2, sizeof(buf2),
                  "[BELLEK] Okunabilir=%zu (%.1f MB) | Yazılabilir=%zu (%.1f MB) | OyunHeap=%zu (%.1f MB, 0x%llX..0x%llX) | AtlananSistem=%zu | Modüller(Oyun=%zu, Sis=%zu)",
                  allReadable.size(),
                  static_cast<double>(totalReadableBytes) / (1024.0 * 1024.0),
                  writableRegs.size(),
                  static_cast<double>(totalWritableBytes) / (1024.0 * 1024.0),
                  writableNonSysCount,
                  static_cast<double>(writableNonSysBytes) / (1024.0 * 1024.0),
                  static_cast<unsigned long long>(minWritableAddr == UINT64_MAX ? 0ULL : minWritableAddr),
                  static_cast<unsigned long long>(maxWritableAddr),
                  writableSysCount,
                  gameModCount,
                  sysModCount);
    AddLog(buf2);
}

void GameAutomationEngine::LogMemoryAndScanSummary(const MemoryManager& memory, const char* reason) {
    std::ostringstream oss;
    oss << "[DURUM ÖZETİ" << (reason ? (std::string(": ") + reason) : "") << "] ";
    if (!memory.IsAttached()) {
        oss << "Oyuna bağlı değil.";
        AddLog(oss.str());
        return;
    }
    oss << "PID=" << memory.GetPid()
        << " | Faz=" << static_cast<int>(m_scanner.phase)
        << " | Aday=" << m_scanner.candidates.size()
        << " | UnknownSnap=" << (m_scanner.hasUnknownSnapshot ? "Evet" : "Hayır")
        << " (" << std::fixed;
    oss.precision(1);
    oss << (static_cast<double>(m_scanner.unknownSnapshotBytes) / (1024.0 * 1024.0)) << " MB, "
        << m_scanner.unknownSnapshot.size() << " blok, SabitSlot=" << m_scanner.unknownPruneKeptCount << ")"
        << " | ŞifreliMod=" << (m_scanner.encryptedScanMode ? "Açık" : "Kapalı")
        << " | SeçiliHP=0x" << std::hex << std::uppercase << m_wizard.selectedHpAddress << std::dec
        << " | İzlemeAktif=" << (m_wizard.stepWatchActive ? "Evet" : "Hayır")
        << " (Düşen=" << m_wizard.stepWatchDroppedCount << ", Elendi=" << m_wizard.stepWatchEliminatedCount << ")";
    AddLog(oss.str());

    if (!m_scanner.candidates.empty()) {
        const size_t n = std::min<size_t>(m_scanner.candidates.size(), 10);
        for (size_t i = 0; i < n; ++i) {
            auto c = m_scanner.candidates[i];
            uint64_t raw8 = 0;
            const size_t bytes = (c.detectedType == M2BotLogic::ScanValueType::Float64) ? 8u : 4u;
            const bool ok = memory.ReadBytes(c.address, &raw8, bytes);
            if (ok) {
                c.rawUInt32 = static_cast<uint32_t>(raw8 & 0xFFFFFFFFULL);
                if (c.detectedType == M2BotLogic::ScanValueType::UInt16) c.rawUInt32 &= 0xFFFFu;
                std::memcpy(&c.rawFloat, &raw8, sizeof(float));
                if (bytes == 8u) std::memcpy(&c.rawDouble, &raw8, sizeof(double));
            }
            const bool vol = (i < m_scanner.candVolatileFlags.size() && m_scanner.candVolatileFlags[i] != 0);
            const bool drop = (i < m_scanner.candSawDrop.size() && m_scanner.candSawDrop[i] != 0);
            char line[224]{};
            std::snprintf(line, sizeof(line), "  [ADAY #%zu] %s | Okuma=%s | Durum=%s",
                          i + 1,
                          FormatCandidateBrief(c).c_str(),
                          ok ? "OK" : "HATA",
                          vol ? "OYNAK" : (drop ? "DÜŞTÜ/DEĞİŞTİ" : "Sabit"));
            AddLog(line);
        }
    }
}

std::string GameAutomationEngine::BuildDetailedDiagnosticReport(const MemoryManager& memory) const {
    std::ostringstream out;
    SYSTEMTIME st{};
    GetLocalTime(&st);
    char ts[32]{};
    std::snprintf(ts, sizeof(ts), "%04u-%02u-%02u %02u:%02u:%02u",
                  st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);

#if defined(_WIN64) || defined(__x86_64__)
    const char* botArch = "x64";
#else
    const char* botArch = "x86(Win32)";
#endif

    out << "=== M2Bot Ayrıntılı Tanı Raporu (" << ts << ") ===\n";
    out << "Bot Mimari: " << botArch
        << " | UnknownLimit: " << (ScannerState::kMaxUnknownSnapshotBytes / (1024ULL * 1024ULL)) << " MB\n";

    if (memory.IsAttached()) {
        const auto writableRegs = memory.QueryReadableRegions(true);
        uint64_t totalW = 0, nonSysW = 0;
        size_t nonSysCnt = 0;
        for (const auto& r : writableRegs) {
            totalW += r.size;
            if (!memory.IsAddressInSystemModule(r.baseAddress)) {
                ++nonSysCnt;
                nonSysW += r.size;
            }
        }
        out << "Bağlı PID: " << memory.GetPid()
            << " | Hedef Mimari: " << (memory.IsTarget64Bit() ? "x64" : "x86")
            << " | Yazma İzni: " << (memory.HasWriteAccess() ? "Evet" : "Hayır") << "\n";
        out << "Modül Tabanı: 0x" << std::hex << std::uppercase << memory.GetModuleBase()
            << std::dec << " (" << (memory.GetModuleSize() / (1024.0 * 1024.0)) << " MB)"
            << " | Parmak İzi: " << (m_detectedFingerprintId.empty() ? "-" : m_detectedFingerprintId) << "\n";
        out << "Yazılabilir Bellek: " << writableRegs.size() << " bölge (" << (totalW / (1024.0 * 1024.0)) << " MB)"
            << " | Oyun+Heap: " << nonSysCnt << " bölge (" << (nonSysW / (1024.0 * 1024.0)) << " MB)\n";
    } else {
        out << "Bağlı Süreç: YOK\n";
    }

    out << "\n--- Tarayıcı & Sihirbaz Durumu ---\n";
    out << "Sihirbaz Aşaması: " << m_wizard.wizardStage
        << " | Seçili HP: 0x" << std::hex << std::uppercase << m_wizard.selectedHpAddress
        << " | Seçili SP: 0x" << m_wizard.selectedSpAddress << std::dec << "\n";
    out << "Tarama Tipi: " << ScanValueTypeLabel(M2BotLogic::ComboIndexToScanValueType(m_scanner.valueTypeIdx))
        << " | Karşılaştırma: " << CompareModeLabel(static_cast<M2BotLogic::ScanCompareMode>(m_scanner.compareModeIdx))
        << " | Hedef Girdi: '" << m_scanner.valueInput << "'"
        << " | Hızasız(1B/2B): " << (m_wizard.allowUnalignedScan ? "Açık" : "Kapalı")
        << " | Yazılabilir: " << (m_scanner.writableOnly ? "Evet" : "Hayır") << "\n";
    out << "Bilinmeyen Snapshot: " << (m_scanner.hasUnknownSnapshot ? "Aktif" : "Yok")
        << " (" << (m_scanner.unknownSnapshotBytes / (1024.0 * 1024.0)) << " MB, "
        << m_scanner.unknownSnapshot.size() << " blok, Atlanan=" << m_scanner.unknownSkippedRegions
        << ", SabitSlot=" << m_scanner.unknownPruneKeptCount << ")"
        << " | ŞifreliMod=" << (m_scanner.encryptedScanMode ? "Açık" : "Kapalı") << "\n";
    out << "Aday Sayısı: " << m_scanner.candidates.size()
        << " | Durum Mesajı: " << (m_scanner.statusMessage.empty() ? "-" : m_scanner.statusMessage) << "\n";
    out << "Canlı İzleme: " << (m_wizard.stepWatchActive ? "Aktif" : "Pasif")
        << " | İzlenen=" << m_wizard.stepWatchTracks.size()
        << " | Düşen=" << m_wizard.stepWatchDroppedCount
        << " | Dolan=" << m_wizard.stepWatchRecoveredCount
        << " | Elendi=" << m_wizard.stepWatchEliminatedCount << "\n";

    if (memory.IsAttached() && !m_scanner.candidates.empty()) {
        out << "\n--- İlk " << std::min<size_t>(m_scanner.candidates.size(), 15) << " Aday (Anlık Okuma) ---\n";
        const size_t n = std::min<size_t>(m_scanner.candidates.size(), 15);
        for (size_t i = 0; i < n; ++i) {
            auto c = m_scanner.candidates[i];
            uint64_t raw8 = 0;
            const size_t bytes = (c.detectedType == M2BotLogic::ScanValueType::Float64) ? 8u : 4u;
            const bool ok = memory.ReadBytes(c.address, &raw8, bytes);
            if (ok) {
                c.rawUInt32 = static_cast<uint32_t>(raw8 & 0xFFFFFFFFULL);
                if (c.detectedType == M2BotLogic::ScanValueType::UInt16) c.rawUInt32 &= 0xFFFFu;
                std::memcpy(&c.rawFloat, &raw8, sizeof(float));
                if (bytes == 8u) std::memcpy(&c.rawDouble, &raw8, sizeof(double));
            }
            const bool vol = (i < m_scanner.candVolatileFlags.size() && m_scanner.candVolatileFlags[i] != 0);
            const bool drop = (i < m_scanner.candSawDrop.size() && m_scanner.candSawDrop[i] != 0);
            out << "  #" << (i + 1) << " " << FormatCandidateBrief(c)
                << " | Okuma=" << (ok ? "OK" : "HATA")
                << " | Durum=" << (vol ? "OYNAK" : (drop ? "DÜŞTÜ/DEĞİŞTİ" : "Sabit")) << "\n";
        }
    }

    out << "\n--- Adım Adım İşlem Günlüğü (" << m_logs.size() << " satır) ---\n";
    for (const auto& entry : m_logs) {
        out << entry << "\n";
    }
    return out.str();
}


