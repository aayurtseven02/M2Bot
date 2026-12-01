#include "Bot.h"
#include "imgui/imgui.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_map>

namespace {

constexpr uint64_t kKeyHoldDurationMs = 30;
constexpr size_t kMaxLogEntries = 1500;

const char* ScanValueTypeLabel(M2BotLogic::ScanValueType t) noexcept {
    switch (t) {
    case M2BotLogic::ScanValueType::UInt32: return "UInt32";
    case M2BotLogic::ScanValueType::Float32: return "Float32";
    case M2BotLogic::ScanValueType::UInt16: return "UInt16";
    case M2BotLogic::ScanValueType::Float64: return "Float64";
    case M2BotLogic::ScanValueType::AutoIntAndFloat: return "Oto(Int32+Float32)";
    case M2BotLogic::ScanValueType::AutoAll:
    default: return "Oto(Hepsi+2B)";
    }
}

const char* CompareModeLabel(M2BotLogic::ScanCompareMode m) noexcept {
    switch (m) {
    case M2BotLogic::ScanCompareMode::Exact: return "TamEsit";
    case M2BotLogic::ScanCompareMode::Changed: return "Degisti(Sifreli)";
    case M2BotLogic::ScanCompareMode::Unchanged: return "Ayni(OynakEle)";
    case M2BotLogic::ScanCompareMode::Increased: return "Artti";
    case M2BotLogic::ScanCompareMode::Decreased: return "Azaldi";
    case M2BotLogic::ScanCompareMode::BelowTarget: return "HedefAltinda(<)";
    default: return "Bilinmiyor";
    }
}

std::string FormatCandidateBrief(const M2BotLogic::ScanCandidate& c) {
    char buf[160]{};
    if (c.detectedType == M2BotLogic::ScanValueType::Float32) {
        std::snprintf(buf, sizeof(buf), "0x%llX[F32,%s] val=%.3f (0x%08X)",
                      static_cast<unsigned long long>(c.address),
                      c.isModuleStatic ? "Mod" : "Heap",
                      c.rawFloat, c.rawUInt32);
    } else if (c.detectedType == M2BotLogic::ScanValueType::Float64) {
        std::snprintf(buf, sizeof(buf), "0x%llX[F64,%s] val=%.3f",
                      static_cast<unsigned long long>(c.address),
                      c.isModuleStatic ? "Mod" : "Heap",
                      c.rawDouble);
    } else if (c.detectedType == M2BotLogic::ScanValueType::UInt16) {
        std::snprintf(buf, sizeof(buf), "0x%llX[U16,%s] val=%u (0x%04X)",
                      static_cast<unsigned long long>(c.address),
                      c.isModuleStatic ? "Mod" : "Heap",
                      c.rawUInt32 & 0xFFFFu, c.rawUInt32 & 0xFFFFu);
    } else {
        std::snprintf(buf, sizeof(buf), "0x%llX[U32,%s] val=%u (0x%08X)",
                      static_cast<unsigned long long>(c.address),
                      c.isModuleStatic ? "Mod" : "Heap",
                      c.rawUInt32, c.rawUInt32);
    }
    return std::string(buf);
}

std::string SummarizeCandidatesBrief(const std::vector<M2BotLogic::ScanCandidate>& cands, size_t maxSamples = 5) {
    size_t cU32 = 0, cF32 = 0, cF64 = 0, cU16 = 0, cStat = 0;
    for (const auto& c : cands) {
        if (c.isModuleStatic) ++cStat;
        switch (c.detectedType) {
        case M2BotLogic::ScanValueType::Float32: ++cF32; break;
        case M2BotLogic::ScanValueType::Float64: ++cF64; break;
        case M2BotLogic::ScanValueType::UInt16: ++cU16; break;
        default: ++cU32; break;
        }
    }
    std::ostringstream oss;
    oss << "TipDagilim(U32=" << cU32 << ", F32=" << cF32 << ", F64=" << cF64
        << ", U16=" << cU16 << " | Statik=" << cStat << ", Heap=" << (cands.size() - cStat) << ")";
    const size_t n = std::min(cands.size(), maxSamples);
    if (n > 0) {
        oss << " | Ornekler: ";
        for (size_t i = 0; i < n; ++i) {
            if (i > 0) oss << "; ";
            oss << FormatCandidateBrief(cands[i]);
        }
    }
    return oss.str();
}

struct KeyOption {
    const char* label;
    uint16_t vk;
};

constexpr KeyOption kSlotKeyOptions[] = {
    { "1", '1' },
    { "2", '2' },
    { "3", '3' },
    { "4", '4' },
    { "F1", VK_F1 },
    { "F2", VK_F2 },
    { "F3", VK_F3 },
    { "F4", VK_F4 },
};

constexpr KeyOption kAttackKeyOptions[] = {
    { "Space", VK_SPACE },
    { "F1", VK_F1 },
    { "F2", VK_F2 },
    { "F3", VK_F3 },
    { "F4", VK_F4 },
};

constexpr KeyOption kPickupKeyOptions[] = {
    { "Z", 'Z' },
    { "E", 'E' },
    { "X", 'X' },
    { "\" (OEM_3)", VK_OEM_3 },
};

constexpr KeyOption kRespawnKeyOptions[] = {
    { "Enter", VK_RETURN },
    { "Space", VK_SPACE },
    { "1", '1' },
    { "Esc", VK_ESCAPE },
};

template <size_t N>
uint16_t GetOptionVk(const KeyOption (&options)[N], int index) noexcept {
    if (index < 0 || static_cast<size_t>(index) >= N) {
        return options[0].vk;
    }
    return options[index].vk;
}

template <size_t N>
void RenderKeyCombo(const char* label, const KeyOption (&options)[N], int& index) {
    if (index < 0 || static_cast<size_t>(index) >= N) {
        index = 0;
    }
    if (ImGui::BeginCombo(label, options[index].label)) {
        for (int i = 0; i < static_cast<int>(N); ++i) {
            const bool selected = (i == index);
            if (ImGui::Selectable(options[i].label, selected)) {
                index = i;
            }
            if (selected) {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }
}

void CopyStringToBuffer(const std::string& src, char* dst, size_t dstSize) {
    if (!dst || dstSize == 0) {
        return;
    }
    std::snprintf(dst, dstSize, "%s", src.c_str());
}

const char* CategoryLabel(M2BotLogic::EntityCategory cat) noexcept {
    switch (cat) {
    case M2BotLogic::EntityCategory::Metin: return "Metin";
    case M2BotLogic::EntityCategory::Boss:  return "Boss";
    case M2BotLogic::EntityCategory::Monster:
    default: return "Canavar";
    }
}

} // namespace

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
    m_skillTimer.Reset();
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
    m_skillTimer.Reset();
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
            uint8_t hpBuf[8]{};
            const size_t hpBytes = M2BotLogic::HpEncodingByteSize(m_offsets.hpValueType);
            uint32_t hp = 0;
            const bool hpReadOk =
                memory.ReadBytes(playerBase + m_offsets.offHP, hpBuf, hpBytes) &&
                M2BotLogic::DecodeHpFromBytes(hpBuf, hpBytes, m_offsets.hpValueType, hp);

            if (!hpReadOk) {
                appendDiag("OffHP okunamıyor veya geçersiz değer");
            } else if (hp > 200000000U) {
                appendDiag("OffHP olağandışı büyük değer veriyor (yanlış ofset veya veri tipi)");
            } else {
                uint32_t maxHp = 0;
                bool maxOk = false;
                if (m_offsets.offMaxHP != 0) {
                    uint8_t maxBuf[8]{};
                    maxOk =
                        memory.ReadBytes(playerBase + m_offsets.offMaxHP, maxBuf, hpBytes) &&
                        M2BotLogic::DecodeHpFromBytes(maxBuf, hpBytes, m_offsets.hpValueType, maxHp);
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
        uint8_t mpBuf[8]{};
        const size_t mpBytes = M2BotLogic::HpEncodingByteSize(m_offsets.hpValueType);
        uint32_t mp = 0;
        if (memory.ReadBytes(manaBase + m_offsets.offMP, mpBuf, mpBytes) &&
            M2BotLogic::DecodeHpFromBytes(mpBuf, mpBytes, m_offsets.hpValueType, mp) &&
            mp <= 200000000U) {
            uint32_t maxMp = 0;
            bool maxMpOk = false;
            if (m_offsets.offMaxMP != 0) {
                uint8_t maxMpBuf[8]{};
                maxMpOk =
                    memory.ReadBytes(manaBase + m_offsets.offMaxMP, maxMpBuf, mpBytes) &&
                    M2BotLogic::DecodeHpFromBytes(maxMpBuf, mpBytes, m_offsets.hpValueType, maxMp) &&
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
            PressKey(GetOptionVk(kRespawnKeyOptions, m_settings.respawnKeyIndex), nowMs);
            AddLog("Yeniden kalkma tuşu gönderildi.");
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
    const size_t entityHpBytes = M2BotLogic::HpEncodingByteSize(m_offsets.hpValueType);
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
                uint8_t hb[8]{};
                hpOk = memory.ReadBytes(entityPtr + m_offsets.offHP, hb, entityHpBytes) &&
                       M2BotLogic::DecodeHpFromBytes(hb, entityHpBytes, m_offsets.hpValueType, entityHP);
            }
            readOk =
                hpOk &&
                memory.ReadMemory<uint32_t>(entityPtr + m_offsets.offVID, entityVID) &&
                memory.ReadMemory<float>(entityPtr + m_offsets.offPosX, entX) &&
                memory.ReadMemory<float>(entityPtr + m_offsets.offPosY, entY);
            if (readOk && readEntityHp && m_offsets.offMaxHP != 0) {
                uint8_t mb[8]{};
                if (memory.ReadBytes(entityPtr + m_offsets.offMaxHP, mb, entityHpBytes)) {
                    M2BotLogic::DecodeHpFromBytes(mb, entityHpBytes, m_offsets.hpValueType, entityMaxHP);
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
        if (dist <= m_settings.pullDistance) {
            ++m_telemetry.inRangeCount;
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
                if (m_settings.excludeMetinFromPull && ent.category == M2BotLogic::EntityCategory::Metin) {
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
            PressKey(VK_RETURN, nowMs);
            m_chatMacro.phase = ChatMacroState::Phase::Idle;
        }
        break;
    }
}

void GameAutomationEngine::ProcessAutomation(MemoryManager& memory, uint64_t nowMs) {
    // 1. HP Pot & Pot Bitince Saldiri Durdurma
    if (M2BotLogic::ShouldTriggerAutoPot(m_settings, m_telemetry) &&
        m_potTimer.TryConsume(nowMs, m_settings.potCooldownMs)) {
        if (!m_potDepletion.depleted || !m_settings.stopAttackWhenOutOfPots) {
            PressKey(GetOptionVk(kSlotKeyOptions, m_settings.potKeyIndex), nowMs);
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

    // 2. Mana / SP Potu
    if (M2BotLogic::ShouldTriggerAutoManaPot(m_settings, m_telemetry) &&
        m_manaPotTimer.TryConsume(nowMs, m_settings.manaPotCooldownMs)) {
        PressKey(GetOptionVk(kSlotKeyOptions, m_settings.manaPotKeyIndex), nowMs);
    }

    // 3. Oto Saldiri & Alan Ici Coklu Hedef Vurusu (AoE Sweep)
    const uint32_t effectiveAttackCd = m_settings.attackSpeedBoost
        ? std::max<uint32_t>(25u, m_settings.attackCooldownMs / 2u)
        : m_settings.attackCooldownMs;

    if (M2BotLogic::ShouldTriggerAutoAttack(m_settings, m_telemetry) &&
        m_attackTimer.TryConsume(nowMs, effectiveAttackCd)) {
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
        PressKey(GetOptionVk(kAttackKeyOptions, m_settings.attackKeyIndex), nowMs);
    }

    // 4. Oto Alan Item Toplama
    if (m_settings.autoPickup && !m_telemetry.isDead &&
        m_pickupTimer.TryConsume(nowMs, m_settings.pickupCooldownMs)) {
        PressKey(GetOptionVk(kPickupKeyOptions, m_settings.pickupKeyIndex), nowMs);
    }

    // 5. Coklu Skill Rotasyonu (4 Slot)
    if (m_settings.autoSkill && !m_telemetry.isDead && !m_telemetry.combatPaused && !m_telemetry.outOfPots) {
        for (size_t i = 0; i < m_settings.skillSlots.size(); ++i) {
            const auto& slot = m_settings.skillSlots[i];
            if (slot.enabled && m_skillSlotTimers[i].TryConsume(nowMs, slot.cooldownMs)) {
                PressKey(GetOptionVk(kSlotKeyOptions, slot.keyIndex), nowMs);
                break;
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
            uint8_t pb[8]{};
            const size_t pbBytes = M2BotLogic::HpEncodingByteSize(m_offsets.hpValueType);
            uint32_t pv = 0;
            if (memory.ReadBytes(m_wizard.selectedHpAddress, pb, pbBytes) &&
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
        const size_t valBytes = M2BotLogic::HpEncodingByteSize(hpType);

        uint8_t vb[8]{};
        uint32_t liveVal = 0;
        const bool okRead =
            memory.ReadBytes(cand.address, vb, valBytes) &&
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
                const size_t hpBytes = M2BotLogic::HpEncodingByteSize(m_offsets.hpValueType);
                uint8_t hb[8]{};
                if (m_playerBaseAddress != 0 &&
                    memory.ReadBytes(m_playerBaseAddress + m_offsets.offHP, hb, hpBytes)) {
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
    m_editorBuffers.hpValueType = std::clamp(m_offsets.hpValueType, 0, 3);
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
    next.hpValueType = std::clamp(m_editorBuffers.hpValueType, 0, 3);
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
         chosenType == M2BotLogic::ScanValueType::AutoAll ||
         chosenType == M2BotLogic::ScanValueType::AutoIntAndFloat);

    if (acceptsInt) {
        uint64_t val = 0;
        bool parsedInt = false;
        if (trimmed.size() >= 2 && trimmed[0] == '0' && (trimmed[1] == 'x' || trimmed[1] == 'X')) {
            parsedInt = Metin2::ParseHexUint64(trimmed, val) && val <= 0xFFFFFFFFULL;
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
            chosenType == M2BotLogic::ScanValueType::UInt16) {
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
        const size_t valBytes = M2BotLogic::HpEncodingByteSize(enc);
        uint8_t buf[8]{};
        uint32_t liveVal = 0;
        if (!memory.ReadBytes(item.track.address, buf, valBytes) ||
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
                if (off + needBytes <= batchLen) {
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
        m_scanner.candidates.clear();
        m_scanner.unknownBlockIdx = 0;
        m_scanner.unknownBlockOffset = 0;
        m_scanner.unknownPruneKeptCount = 0;
        m_scanner.unknownMaskOnlyPass = false;
        m_scanner.bytesScanned = 0;
        m_scanner.scanStepStartMs = GetTickCount64();
        m_scanner.prevCandidateCount = m_scanner.unknownPruneKeptCount;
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
    m_wizard.stepWatchTracks.reserve(lim);
    for (size_t i = 0; i < lim; ++i) {
        m_wizard.stepWatchTracks.push_back(M2BotLogic::MakeAutoHpTrack(m_scanner.candidates[i]));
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
                if (off + needBytes <= batchLen) {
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

    auto beginAutoWatchFromExact = [&]() {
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

            m_scanner.regionOffset += advanced;
            m_scanner.bytesScanned += advanced;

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
        } else if (m_scanner.unknownMaskOnlyPass) {
            m_scanner.unknownMaskOnlyPass = false;
            m_scanner.lastNarrowEmpty = (m_scanner.unknownPruneKeptCount == 0);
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
            m_scanner.lastNarrowEmpty = true;
            m_scanner.statusMessage =
                "Değişen sonuç: 0! (Sunucu canı şifreliyse 'Azaldı' yerine 'Değişti' deneyin!)";
            AddLog("[BİLİNMEYEN FARK BİTTİ] Sonuç=0 (Süre=" +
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
        while (m_scanner.candidateIdx < m_scanner.candidates.size()) {
            const auto& prev = m_scanner.candidates[m_scanner.candidateIdx];
            uint64_t raw8 = 0;
            const size_t readBytes =
                (prev.detectedType == M2BotLogic::ScanValueType::Float64 ||
                 valType == M2BotLogic::ScanValueType::Float64) ? 8u : 4u;
            if (memory.ReadBytes(prev.address, &raw8, readBytes)) {
                uint32_t newU32 = static_cast<uint32_t>(raw8 & 0xFFFFFFFFULL);
                if (prev.detectedType == M2BotLogic::ScanValueType::UInt16 ||
                    valType == M2BotLogic::ScanValueType::UInt16) {
                    newU32 &= 0xFFFFu;
                }
                float newF32 = 0.0f;
                std::memcpy(&newF32, &raw8, sizeof(newF32));
                double newF64 = 0.0;
                std::memcpy(&newF64, &raw8, sizeof(newF64));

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
                    } else if (prev.detectedType == M2BotLogic::ScanValueType::UInt16 ||
                               valType == M2BotLogic::ScanValueType::UInt16) {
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
            }

            ++m_scanner.candidateIdx;
            if ((m_scanner.candidateIdx & 255) == 0 && (GetTickCount64() - startTick) >= 64ULL) {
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
                    if (off + needBytes <= batchLen) {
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
                const auto effDispType = (m_scanner.valueTypeIdx == 2 || m_scanner.valueTypeIdx == 5)
                    ? cand.detectedType
                    : M2BotLogic::ComboIndexToScanValueType(m_scanner.valueTypeIdx);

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
            uint8_t hpBuf[8]{};
            const size_t hpBytes = M2BotLogic::HpEncodingByteSize(valEncoding);
            uint32_t hp = 0;
            if (!memory.ReadBytes(addr, hpBuf, hpBytes) ||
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
                    const size_t maxBytes = M2BotLogic::HpEncodingByteSize(hpType);
                    uint8_t maxBuf[8]{};
                    uint32_t liveMaxVal = 0;
                    if (memory.ReadBytes(m_playerBaseAddress + m_offsets.offMaxHP, maxBuf, maxBytes) &&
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
                    const uint64_t offAlignMask = (spec.valueType == 2) ? 1ULL : 3ULL;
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

            m_ptrScanner.regionOffset += chunkLen;
            m_ptrScanner.bytesScanned += chunkLen;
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
                    const size_t stepBytes = (spec.valueType == 2) ? 2u : 4u;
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

            m_ptrScanner.regionOffset += chunkLen;
            m_ptrScanner.bytesScanned += chunkLen;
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

            m_ptrScanner.regionOffset += chunkLen;
            m_ptrScanner.bytesScanned += chunkLen;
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

            m_ptrScanner.regionOffset += chunkLen;
            m_ptrScanner.bytesScanned += chunkLen;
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

        m_ptrScanner.regionOffset += chunkLen;
        m_ptrScanner.bytesScanned += chunkLen;
        if ((GetTickCount64() - startTick) >= kFrameBudgetMs) {
            return;
        }
    }

    beginPointerStabilityVerify();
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
            uint8_t hb[8]{};
            uint8_t mb[8]{};
            const size_t hpBytes = M2BotLogic::HpEncodingByteSize(m_offsets.hpValueType);
            uint32_t hv = 0;
            uint32_t mv = 0;
            const bool validOldMax =
                memory.ReadBytes(playerBase + m_offsets.offHP, hb, hpBytes) &&
                M2BotLogic::DecodeHpFromBytes(hb, hpBytes, m_offsets.hpValueType, hv) &&
                memory.ReadBytes(playerBase + m_offsets.offMaxHP, mb, hpBytes) &&
                M2BotLogic::DecodeHpFromBytes(mb, hpBytes, m_offsets.hpValueType, mv) &&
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
    const size_t stepBytes = (m_offsets.hpValueType == 2) ? 2u : 4u;
    const uint64_t startOff = (m_offsets.offHP > 0x40ULL) ? (m_offsets.offHP - 0x40ULL) : 0ULL;
    const uint64_t endOff = m_offsets.offHP + 0x40ULL;

    for (uint64_t off = startOff; off <= endOff; off += stepBytes) {
        if (off < m_offsets.offHP + valBytes && off + valBytes > m_offsets.offHP) {
            continue;
        }
        uint8_t buf[8]{};
        uint32_t decoded = 0;
        if (memory.ReadBytes(m_playerBaseAddress + off, buf, valBytes) &&
            M2BotLogic::DecodeHpFromBytes(buf, valBytes, m_offsets.hpValueType, decoded) &&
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

            m_coordScan.regionOffset += chunkLen;
            m_coordScan.bytesScanned += chunkLen;

            if (m_coordScan.candidates.size() >= CoordScanState::kMaxCoordCandidates) {
                break;
            }
            if ((GetTickCount64() - startTick) >= kFrameBudgetMs) {
                return;
            }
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
        const size_t hpBytes = M2BotLogic::HpEncodingByteSize(m_offsets.hpValueType);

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
                uint8_t hb[8]{};
                if (memory.ReadBytes(entPtr + m_offsets.offHP, hb, hpBytes) &&
                    M2BotLogic::DecodeHpFromBytes(hb, hpBytes, m_offsets.hpValueType, hp)) {
                    hpOk = true;
                }
            }
            if (checkEntityHp && hpOk && m_offsets.offMaxHP != 0) {
                uint8_t mb[8]{};
                if (memory.ReadBytes(entPtr + m_offsets.offMaxHP, mb, hpBytes)) {
                    M2BotLogic::DecodeHpFromBytes(mb, hpBytes, m_offsets.hpValueType, maxHp);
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
                       px > 100.0f && py > 100.0f &&
                       M2BotLogic::IsValidCoordinate(ex, ey) &&
                       M2BotLogic::Distance2D(px, py, ex, ey) <= 20000.0f) {
                ++coordNearPlayerCount;
                lastValidPtr = entPtr;
            }
        }

        if ((foundPlayer && validCount >= 1) || validCount >= 3 || (foundPlayer && coordNearPlayerCount >= 2)) {
            outCand.listAddress = listPtr;
            outCand.containsPlayer = foundPlayer;
            outCand.validEntityCount = std::max(validCount, coordNearPlayerCount);
            outCand.nearestEntityDist = (validCount > 0) ? minDist : 0.0f;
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

void GameAutomationEngine::RenderScannerTab(const MemoryManager& memory) {
    if (!memory.IsAttached()) {
        ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.25f, 1.0f), "Ofset bulma aracını kullanmak için önce oyuna bağlanın.");
        return;
    }

    if (ImGui::BeginTabBar("ScannerSubTabs")) {
        if (ImGui::BeginTabItem("Kolay Sihirbaz")) {
            RenderScannerWizardSubTab(memory);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Gelişmiş Tarayıcı")) {
            RenderScannerAdvancedSubTab(memory);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Yapı İnceleyici")) {
            RenderStructInspectorSubTab(memory);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
}

void GameAutomationEngine::RenderScannerWizardSubTab(const MemoryManager& memory) {
    if (ImGui::BeginChild("WizardScroll", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None)) {
        const bool isScanningAny =
            m_scanner.scanning || m_ptrScanner.scanning || m_coordScan.scanning || m_elFinder.scanning;

        auto drawLockedStepCard = [](const char* title, const char* reqText) {
            ImGui::BeginDisabled(true);
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.10f, 0.10f, 0.12f, 0.70f));
            if (ImGui::BeginChild(title, ImVec2(0.0f, 0.0f),
                                  ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY)) {
                ImGui::TextDisabled("[KİLİTLİ] %s", title);
                ImGui::TextDisabled("  %s", reqText);
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
            ImGui::EndDisabled();
        };

        auto renderStepProgressChip = [&](int stepNum, const char* name, bool done) {
            const bool active = (!done && m_wizard.wizardStage == stepNum);
            const ImVec4 col = done
                ? ImVec4(0.32f, 0.95f, 0.50f, 1.0f)
                : (active ? ImVec4(0.35f, 0.85f, 1.0f, 1.0f) : ImVec4(0.55f, 0.58f, 0.64f, 1.0f));
            const char* prefix = done ? "[TAMAM]" : (active ? "[AKTİF]" : "[KİLİTLİ]");
            ImGui::TextColored(col, "%s %d.%s", prefix, stepNum, name);
        };

        // UST ADIM GOSTERGESI + SIFIRLA
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.10f, 0.13f, 0.18f, 0.94f));
        if (ImGui::BeginChild("WizStageHeader", ImVec2(0.0f, 0.0f),
                              ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY)) {
            ImGui::TextColored(ImVec4(0.38f, 0.92f, 0.58f, 1.0f),
                               "Adım Adım Ofset Sihirbazı (Her Adım Doğrulanmadan Sonraki Açılmaz)");
            renderStepProgressChip(1, "HP", m_wizard.step1HpConfirmed);
            ImGui::SameLine();
            ImGui::TextDisabled("->");
            ImGui::SameLine();
            renderStepProgressChip(2, "SP", m_wizard.step2SpConfirmed);
            ImGui::SameLine();
            ImGui::TextDisabled("->");
            ImGui::SameLine();
            renderStepProgressChip(3, "X/Y", m_wizard.step3XyConfirmed);
            ImGui::SameLine();
            ImGui::TextDisabled("->");
            ImGui::SameLine();
            renderStepProgressChip(4, "Liste", m_offsets.entityListBase != 0 && m_wizard.wizardStage >= 4);

            ImGui::SameLine();
            ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowContentRegionMax().x - 120.0f));
            if (ImGui::SmallButton("Baştan Sıfırla##WizResetAll")) {
                ResetWizardStepByStep();
            }
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::Spacing();

        const char* typeItems[] = {
            "UInt32 (Tam)",
            "Float32",
            "Oto (Hepsi + 2B)",
            "UInt16 (2B)",
            "Float64",
            "Oto (Int32+Float32)"
        };

        // =========================================================================
        // ADIM 1: HP (Can) & LocalPlayer Bul & Canli Dogrula
        // =========================================================================
        if (m_wizard.step1HpConfirmed) {
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.09f, 0.17f, 0.12f, 0.88f));
            if (ImGui::BeginChild("WizStep1DoneCard", ImVec2(0.0f, 0.0f),
                                  ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY)) {
                ImGui::TextColored(ImVec4(0.32f, 0.95f, 0.50f, 1.0f),
                                   "[TAMAM] Adım 1: HP Doğrulandı | Canlı HP: %u | LP: %s0x%llX | OffHP: +0x%llX",
                                   m_telemetry.currentHP,
                                   m_offsets.localPlayerModule.empty() ? "" : (m_offsets.localPlayerModule + "+").c_str(),
                                   static_cast<unsigned long long>(m_offsets.localPlayer),
                                   static_cast<unsigned long long>(m_offsets.offHP));
                ImGui::SameLine();
                if (ImGui::SmallButton("Adım 1'i Düzenle##EditStep1")) {
                    m_wizard.step1HpConfirmed = false;
                    m_wizard.step2SpConfirmed = false;
                    m_wizard.step3XyConfirmed = false;
                    m_wizard.wizardStage = 1;
                }
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
        } else {
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.11f, 0.14f, 0.20f, 0.94f));
            if (ImGui::BeginChild("WizStep1ActiveCard", ImVec2(0.0f, 0.0f),
                                  ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY)) {
                ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f),
                                   "ADIM 1 / 4: HP (Can) & LocalPlayer Bul");
                ImGui::TextWrapped(
                    "Sürekli yenileniyorsa sayı yazmaya gerek yok:  1) Full candayken '1. HP İlk Tara'ya basın.  2) Hasar alınca 'Hasar Aldım (<)' basın.  3) Can dolarken 'Doluyor (Arttı)' veya full olunca 'Tekrar Full Oldu' basın!");

                ImGui::PushItemWidth(100.0f);
                ImGui::InputText("Başlangıç HP##S1Val", m_scanner.valueInput, sizeof(m_scanner.valueInput));
                ImGui::PopItemWidth();
                ImGui::SameLine();
                ImGui::PushItemWidth(152.0f);
                ImGui::Combo("Tip##S1Type", &m_scanner.valueTypeIdx, typeItems, 6);
                ImGui::PopItemWidth();
                if (!m_scanner.hasScannedOnce) {
                    ImGui::SameLine();
                    ImGui::Checkbox("Hızasız (1B/2B)##S1Unaligned", &m_wizard.allowUnalignedScan);
                    if (m_scanner.valueTypeIdx == 1 || m_scanner.valueTypeIdx == 4) {
                        ImGui::PushItemWidth(130.0f);
                        ImGui::SliderFloat("Tolerans##S1Tol", &m_scanner.floatTolerance, 0.0f, 5.0f, "%.2f");
                        ImGui::PopItemWidth();
                    }
                }

                if (m_wizard.itemToggleGuideStep > 0) {
                    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.10f, 0.22f, 0.16f, 0.98f));
                    if (ImGui::BeginChild("S1ItemGuideCoach", ImVec2(0.0f, 0.0f),
                                          ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY)) {
                        ImGui::TextColored(ImVec4(0.38f, 0.96f, 0.56f, 1.0f),
                                           "ADIM ADIM REHBER (İTEM TAK-ÇIKAR İLE ŞİFRELİ HP BULMA)");
                        ImGui::SameLine();
                        if (ImGui::SmallButton("Rehberi Kapat##S1GuideOff")) {
                            m_wizard.itemToggleGuideStep = 0;
                        }
                        if (m_wizard.itemToggleGuideStep == 1) {
                            ImGui::TextWrapped("ŞİMDİ BEKLEYİN: Oyunda item çıkılı kalsın ve karakteri kıpırdatmayın. Tüm bellek alınıyor...");
                        } else if (m_wizard.itemToggleGuideStep == 2 && !m_scanner.scanning) {
                            ImGui::TextWrapped("ADIM 2/5 — ŞİMDİ BUNU YAPIN: Oyuna GEÇMEYİN, itemi takmayın. Aşağıdaki butona 1 kez basın:");
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.56f, 0.62f, 1.0f));
                            if (ImGui::Button("1. Sabitleri Koru (Aynı - 1/2)##S1Coach2")) {
                                m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Unchanged);
                                StartNextScan();
                            }
                            ImGui::PopStyleColor();
                        } else if (m_wizard.itemToggleGuideStep == 3 && !m_scanner.scanning) {
                            ImGui::TextWrapped("ADIM 3/5 — ŞİMDİ BUNU YAPIN: Hâlâ itemi takmayın. Tekrar aşağıdaki butona basın:");
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.56f, 0.62f, 1.0f));
                            if (ImGui::Button("2. Sabitleri Koru (Aynı - 2/2)##S1Coach3")) {
                                m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Unchanged);
                                StartNextScan();
                            }
                            ImGui::PopStyleColor();
                        } else if (m_wizard.itemToggleGuideStep == 4 && !m_scanner.scanning) {
                            if (m_scanner.hasUnknownSnapshot) {
                                ImGui::TextColored(ImVec4(1.0f, 0.88f, 0.32f, 1.0f),
                                                   "ADIM 4/5 — ŞİMDİ OYUNA GEÇİN -> HP veren İTEMİ TAKIN -> Bota dönüp aşağıdaki butona basın!");
                                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.78f, 0.45f, 0.14f, 1.0f));
                                if (ImGui::Button("3. İtemi Taktım -> Değişenleri Bul##S1Coach4")) {
                                    m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Changed);
                                    StartNextScan();
                                }
                                ImGui::PopStyleColor();
                            } else if (!m_scanner.candidates.empty()) {
                                ImGui::TextWrapped("ADIM 4b — %zu aday kaldı. Oyunda 1 sn bekleyip aşağıdaki butona basın (100k altına indirir):", m_scanner.candidates.size());
                                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.56f, 0.62f, 1.0f));
                                if (ImGui::Button("Sabitleri Koru (Aynı)##S1Coach4b")) {
                                    m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Unchanged);
                                    StartNextScan();
                                }
                                ImGui::PopStyleColor();
                            }
                        } else if (m_wizard.itemToggleGuideStep == 5 && !m_scanner.scanning) {
                            ImGui::TextWrapped("ADIM 5/6 — HARİKA! %zu aday kaldı. Oyuna DOKUNMADAN 1 sn bekleyip aşağıdaki butona basın:", m_scanner.candidates.size());
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.64f, 0.32f, 1.0f));
                            if (ImGui::Button("4. 1 sn Bekledim -> Sabit Koru & Canlı İzle Başlat##S1Coach5")) {
                                m_wizard.autoStartStepWatchKind = 0;
                                m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Unchanged);
                                StartNextScan();
                            }
                            ImGui::PopStyleColor();
                        } else if (m_wizard.itemToggleGuideStep == 6 && m_wizard.stepWatchActive) {
                            ImGui::TextColored(ImVec4(1.0f, 0.90f, 0.35f, 1.0f),
                                               "ADIM 6/6 — ŞİMDİ OYUNA GEÇİN -> İtemi 2-3 kez ÇIKAR / TAK yapın (her seferinde 1 sn bekleyin) -> Bota dönüp aşağıdaki butona basın!");
                            ImGui::BeginDisabled(m_wizard.stepWatchDroppedCount == 0);
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.64f, 0.32f, 1.0f));
                            char coachWatchLbl[80]{};
                            std::snprintf(coachWatchLbl, sizeof(coachWatchLbl),
                                          "5. Tak-Çıkar Bitti -> Yakalananları Listele (%zu)##S1Coach6",
                                          m_wizard.stepWatchDroppedCount);
                            if (ImGui::Button(coachWatchLbl)) {
                                StopWizardStepWatch(true);
                            }
                            ImGui::PopStyleColor();
                            ImGui::EndDisabled();
                        } else if (m_wizard.itemToggleGuideStep == 7) {
                            ImGui::TextWrapped("TAMAMLANDI! Aşağıdaki listeden en üstteki adayları 'HP Seç' ile deneyip oyunda itemi tak-çıkar veya hasar alarak gerçek HP'yi onaylayın (%zu aday).", m_scanner.candidates.size());
                        }
                    }
                    ImGui::EndChild();
                    ImGui::PopStyleColor();
                    ImGui::Spacing();
                }

                if (m_scanner.scanning) {
                    float p = 0.0f;
                    if (m_scanner.totalBytesToScan > 0 &&
                        (m_scanner.phase == ScannerState::ScanPhase::ExactFirst ||
                         m_scanner.phase == ScannerState::ScanPhase::UnknownCapture ||
                         m_scanner.phase == ScannerState::ScanPhase::UnknownNext)) {
                        p = static_cast<float>(m_scanner.bytesScanned) / static_cast<float>(m_scanner.totalBytesToScan);
                    } else if (!m_scanner.candidates.empty()) {
                        p = static_cast<float>(m_scanner.candidateIdx) / static_cast<float>(m_scanner.candidates.size());
                    }
                    ImGui::ProgressBar(std::clamp(p, 0.0f, 1.0f), ImVec2(-90.0f, 0.0f));
                    ImGui::SameLine();
                    if (ImGui::Button("İptal##S1ScanCancel", ImVec2(-1.0f, 0.0f))) {
                        m_scanner.scanning = false;
                        m_scanner.continuousDropMode = false;
                        m_scanner.phase = ScannerState::ScanPhase::Idle;
                    }
                    if (!m_scanner.statusMessage.empty()) {
                        ImGui::TextColored(ImVec4(0.45f, 0.88f, 0.98f, 1.0f), "%s", m_scanner.statusMessage.c_str());
                    }
                } else if (!m_scanner.hasScannedOnce) {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.60f, 0.34f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.22f, 0.72f, 0.42f, 1.0f));
                    if (ImGui::Button("İtem Tak-Çıkar ile HP Bul (Adım Adım Rehber)##S1ItemCoachStart")) {
                        m_wizard.selectedHpAddress = 0;
                        m_scanner.valueTypeIdx = 2; // Oto (Hepsi + 2B)
                        ResetPointerScan();
                        m_wizard.itemToggleGuideStep = 1;
                        StartUnknownScan(memory);
                        if (!m_scanner.scanning) {
                            m_wizard.itemToggleGuideStep = 0;
                        }
                    }
                    ImGui::PopStyleColor(2);
                    ImGui::SameLine();
                    static bool s_continuousIncludeEncrypted = false;
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.76f, 0.42f, 0.12f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.90f, 0.52f, 0.16f, 1.0f));
                    if (ImGui::Button("Sürekli Hasar Al -> Düşen HP Yakala##S1ContDrop")) {
                        m_wizard.selectedHpAddress = 0;
                        m_wizard.itemToggleGuideStep = 0;
                        ResetPointerScan();
                        StartContinuousDropScan(memory, s_continuousIncludeEncrypted);
                    }
                    ImGui::PopStyleColor(2);
                    ImGui::SameLine();
                    ImGui::Checkbox("Şifreli/Değişen Dahil##S1ContEnc", &s_continuousIncludeEncrypted);

                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.56f, 0.28f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.68f, 0.36f, 1.0f));
                    if (ImGui::Button("1. HP İlk Tara##S1First")) {
                        m_wizard.selectedHpAddress = 0;
                        m_wizard.activePtrPreviewIdx = -1;
                        m_wizard.step1NewHpInput[0] = '\0';
                        m_wizard.broadScanTriedWritable = false;
                        m_wizard.autoStartStepWatchKind = -1;
                        m_offsets.localPlayer = 0;
                        m_offsets.playerChain.clear();
                        m_offsets.offHP = 0;
                        m_offsets.offMaxHP = 0;
                        m_playerBaseAddress = 0;
                        ResetPointerScan();
                        StartFirstScan(memory);
                        if (m_scanner.scanning) {
                            m_scanner.fastAlignedManual = !m_wizard.allowUnalignedScan;
                        }
                    }
                    ImGui::PopStyleColor(2);
                    ImGui::SameLine();
                    if (ImGui::Button("Bilinmeyen İlk (Şifreli HP)##S1Unk")) {
                        m_wizard.selectedHpAddress = 0;
                        ResetPointerScan();
                        StartUnknownScan(memory);
                    }
                } else {
                    if (m_wizard.stepWatchActive && m_wizard.stepWatchKind == 0) {
                        const double watchSecs = static_cast<double>(GetTickCount64() - m_wizard.stepWatchStartMs) / 1000.0;
                        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.08f, 0.19f, 0.14f, 0.96f));
                        if (ImGui::BeginChild("S1LiveWatchPanel", ImVec2(0.0f, 0.0f),
                                              ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY)) {
                            ImGui::TextColored(
                                ImVec4(0.32f, 0.95f, 0.52f, 1.0f),
                                "CANLI HASAR İZLEME AKTİF (%.1fs) | İzlenen: %zu | Düşen: %zu | Düşüp Dolan: %zu | Elendi: %zu",
                                watchSecs,
                                m_wizard.stepWatchTracks.size(),
                                m_wizard.stepWatchDroppedCount,
                                m_wizard.stepWatchRecoveredCount,
                                m_wizard.stepWatchEliminatedCount);
                            ImGui::TextWrapped(
                                m_scanner.encryptedScanMode
                                    ? "Oyuna geçip itemi 2-3 kez Tak-Çıkar yapın (veya 1 hasar alın); sadece değişenler yakalanır, sonra 'Yakalananları Listele'ye basın."
                                    : "Oyuna geçip 1 kez hasar alın veya HP itemini tak-çıkar yapın. Düşen/Değişen >= 1 olunca 'Yakalananları Listele'ye basın.");
                            ImGui::BeginDisabled(m_wizard.stepWatchDroppedCount == 0);
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.62f, 0.30f, 1.0f));
                            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.22f, 0.74f, 0.38f, 1.0f));
                            char listLbl[64]{};
                            std::snprintf(listLbl, sizeof(listLbl), "Yakalananları Listele (%zu)##S1WatchApply", m_wizard.stepWatchDroppedCount);
                            if (ImGui::Button(listLbl)) {
                                StopWizardStepWatch(true);
                            }
                            ImGui::PopStyleColor(2);
                            ImGui::EndDisabled();
                            ImGui::SameLine();
                            if (ImGui::Button("Durdur##S1WatchStop")) {
                                StopWizardStepWatch(false);
                            }
                            if (watchSecs >= 4.0 && m_wizard.stepWatchDroppedCount == 0) {
                                ImGui::Spacing();
                                ImGui::TextColored(
                                    ImVec4(1.0f, 0.72f, 0.22f, 1.0f),
                                    "UYARI: %.0f sn geçti ama bu %zu adreste HİÇ düşüş yok! Gerçek HP 1B/2B hizasız, UInt16, küsuratlı Float veya şifreli olabilir.",
                                    watchSecs,
                                    m_wizard.stepWatchTracks.size());
                                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.74f, 0.45f, 0.12f, 1.0f));
                                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.88f, 0.56f, 0.18f, 1.0f));
                                const char* broadLbl = !m_wizard.broadScanTriedWritable
                                    ? "Geniş Tarama (1B/2B + UInt16 + Float) & İzle##S1BroadWatch"
                                    : "Tam Bellek (Salt Okunur Dahil) Geniş Tara & İzle##S1BroadWatch";
                                if (ImGui::Button(broadLbl)) {
                                    StopWizardStepWatch(false);
                                    m_wizard.allowUnalignedScan = true;
                                    m_scanner.valueTypeIdx = 2; // Oto (Hepsi + 2B)
                                    m_scanner.floatTolerance = std::max(m_scanner.floatTolerance, 0.6f);
                                    m_scanner.writableOnly = m_wizard.broadScanTriedWritable ? false : true;
                                    m_wizard.broadScanTriedWritable = true;
                                    m_wizard.autoStartStepWatchKind = 0;
                                    StartFirstScan(memory);
                                    if (m_scanner.scanning) {
                                        m_scanner.fastAlignedManual = false;
                                    }
                                }
                                ImGui::PopStyleColor(2);
                                ImGui::SameLine();
                                if (ImGui::Button("Şifreli HP -> Bilinmeyen İlk##S1WatchUnk")) {
                                    StopWizardStepWatch(false);
                                    m_wizard.selectedHpAddress = 0;
                                    ResetPointerScan();
                                    StartUnknownScan(memory);
                                }
                            }
                        }
                        ImGui::EndChild();
                        ImGui::PopStyleColor();
                    } else if (!m_scanner.hasUnknownSnapshot && !m_scanner.candidates.empty() &&
                               m_scanner.candidates.size() <= 100000u) {
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.15f, 0.58f, 0.28f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.70f, 0.36f, 1.0f));
                        const char* liveWatchBtnLbl = m_scanner.encryptedScanMode
                            ? "Canlı Değişim İzle (Önerilen: İtem Tak-Çıkar / Hasar Al)##S1LiveWatch"
                            : "Canlı Hasar İzle (Önerilen: Oyuna Geç -> 1 Hasar Al)##S1LiveWatch";
                        if (ImGui::Button(liveWatchBtnLbl)) {
                            StartWizardStepWatch(0, GetTickCount64());
                        }
                        ImGui::PopStyleColor(2);
                        ImGui::SameLine();
                        if (ImGui::Button("Şifreli HP (Bilinmeyen İlk)##S1UnkInline")) {
                            m_wizard.selectedHpAddress = 0;
                            ResetPointerScan();
                            StartUnknownScan(memory);
                        }
                        ImGui::SameLine();
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.76f, 0.42f, 0.12f, 1.0f));
                        if (ImGui::Button("Sürekli Hasar Al -> Düşen HP (Oto)##S1ContInline")) {
                            m_wizard.selectedHpAddress = 0;
                            ResetPointerScan();
                            StartContinuousDropScan(memory, false);
                        }
                        ImGui::PopStyleColor();
                    } else if (m_scanner.hasUnknownSnapshot) {
                        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.12f, 0.16f, 0.24f, 0.96f));
                        if (ImGui::BeginChild("S1UnknownGuidePanel", ImVec2(0.0f, 0.0f),
                                              ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY)) {
                            ImGui::TextColored(ImVec4(0.40f, 0.88f, 1.0f, 1.0f),
                                               "ŞİFRELİ / GİZLİ HP TARAMASI AKTİF (%.1f MB | %zu blok%s)",
                                               static_cast<double>(m_scanner.unknownSnapshotBytes) / (1024.0 * 1024.0),
                                               m_scanner.unknownSnapshot.size(),
                                               m_scanner.unknownSkippedRegions > 0 ? " | büyük tamponlar atlandı" : "");
                            ImGui::TextWrapped(
                                "1) Hasar almadan 1-2 kez 'Aynı (Oynakları Ele)' basın.  2) Sonra 1 hasar alıp 'Azaldı' veya şifreliyse 'Değişti (Şifreli)' basın!");
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.54f, 0.58f, 1.0f));
                            if (ImGui::Button("1. Aynı (Oynakları Ele)##S1UnkPrune")) {
                                m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Unchanged);
                                StartNextScan();
                            }
                            ImGui::PopStyleColor();
                            ImGui::SameLine();
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.46f, 0.78f, 1.0f));
                            if (ImGui::Button("2a. Hasar Aldım -> Azaldı##S1UnkDec")) {
                                m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Decreased);
                                StartNextScan();
                            }
                            ImGui::PopStyleColor();
                            ImGui::SameLine();
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.68f, 0.44f, 0.14f, 1.0f));
                            if (ImGui::Button("2b. Hasar Aldım -> Değişti (Şifreli)##S1UnkChg")) {
                                m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Changed);
                                StartNextScan();
                            }
                            ImGui::PopStyleColor();
                        }
                        ImGui::EndChild();
                        ImGui::PopStyleColor();
                    }

                    if (!m_wizard.stepWatchActive) {
                        if (m_scanner.initialTargetU32 > 0u) {
                            char belowLabel[64]{};
                            std::snprintf(belowLabel, sizeof(belowLabel), "2. Hasar Aldım (< %u)##S1Below", m_scanner.initialTargetU32);
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.46f, 0.78f, 1.0f));
                            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.22f, 0.56f, 0.90f, 1.0f));
                            if (ImGui::Button(belowLabel)) {
                                m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::BelowTarget);
                                StartNextScan();
                            }
                            ImGui::PopStyleColor(2);
                            ImGui::SameLine();
                        }
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.54f, 0.58f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.22f, 0.66f, 0.72f, 1.0f));
                        if (ImGui::Button("3a. Doluyor (Arttı)##S1Inc")) {
                            m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Increased);
                            StartNextScan();
                        }
                        ImGui::PopStyleColor(2);
                        if (m_scanner.initialTargetInput[0] != '\0') {
                            ImGui::SameLine();
                            char fullLabel[96]{};
                            std::snprintf(fullLabel, sizeof(fullLabel), "3b. Tekrar Full Oldu (== %s)##S1BackFull", m_scanner.initialTargetInput);
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.56f, 0.30f, 1.0f));
                            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.68f, 0.38f, 1.0f));
                            if (ImGui::Button(fullLabel)) {
                                CopyStringToBuffer(m_scanner.initialTargetInput, m_scanner.valueInput, sizeof(m_scanner.valueInput));
                                m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Exact);
                                StartNextScan();
                            }
                            ImGui::PopStyleColor(2);
                        }

                        if (ImGui::Button("Azaldı##S1Dec")) {
                            m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Decreased);
                            StartNextScan();
                        }
                        ImGui::SameLine();
                        if (ImGui::Button("Değişti##S1Chg")) {
                            m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Changed);
                            StartNextScan();
                        }
                        ImGui::SameLine();
                        if (ImGui::Button("Aynı##S1Unchg")) {
                            m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Unchanged);
                            StartNextScan();
                        }
                        ImGui::SameLine();
                        ImGui::BeginDisabled(!m_scanner.HasUndoHistory());
                        if (ImGui::Button("Geri Al##S1Undo")) {
                            RestorePreviousScan();
                        }
                        ImGui::EndDisabled();
                        ImGui::SameLine();
                        if (ImGui::Button("Sıfırla##S1Reset")) {
                            ResetScan();
                            m_wizard.selectedHpAddress = 0;
                            m_wizard.step1NewHpInput[0] = '\0';
                            ResetPointerScan();
                        }

                        ImGui::PushItemWidth(100.0f);
                        ImGui::InputTextWithHint("Yeni HP (Ops.)##S1NewVal", "Sabitse yaz...", m_wizard.step1NewHpInput, sizeof(m_wizard.step1NewHpInput));
                        ImGui::PopItemWidth();
                        ImGui::SameLine();
                        if (ImGui::SmallButton("Yeni HP ile Daralt##S1NextExact")) {
                            if (Metin2::TrimCopy(m_wizard.step1NewHpInput).empty()) {
                                m_scanner.statusMessage = "Sürekli doluyorsa 'Canlı Hasar İzle' veya '2. Hasar Aldım (<)' butonlarını kullanın!";
                            } else {
                                CopyStringToBuffer(m_wizard.step1NewHpInput, m_scanner.valueInput, sizeof(m_scanner.valueInput));
                                m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Exact);
                                StartNextScan();
                            }
                        }
                    }
                }

                // Tek aday kaldiysa sadece SABIT ve mantikliysa otomatik sec; oynaksa UYAR
                bool singleIsVolatileWarning = false;
                uint64_t singleScalarWarning = 0;
                if (!m_scanner.scanning && !m_scanner.hasUnknownSnapshot && m_scanner.candidates.size() == 1) {
                    const auto& only = m_scanner.candidates[0];
                    const auto dt = (m_scanner.valueTypeIdx == 2 || m_scanner.valueTypeIdx == 5)
                        ? only.detectedType
                        : M2BotLogic::ComboIndexToScanValueType(m_scanner.valueTypeIdx);
                    const bool isVol = (!m_scanner.candVolatileFlags.empty() && m_scanner.candVolatileFlags[0] != 0);
                    const uint64_t liveScalar = M2BotLogic::ExtractCandidateScalar(only, dt);
                    const bool absurdVal = !m_scanner.encryptedScanMode && (
                        (liveScalar == 0ULL) ||
                        (liveScalar > 200000000ULL) ||
                        (m_scanner.initialTargetU32 > 0u &&
                         liveScalar > static_cast<uint64_t>(std::max<uint32_t>(m_scanner.initialTargetU32 * 3u, m_scanner.initialTargetU32 + 5000u))));
                    if (isVol || absurdVal) {
                        singleIsVolatileWarning = true;
                        singleScalarWarning = liveScalar;
                        if (m_wizard.selectedHpAddress == only.address && m_offsets.localPlayer == 0) {
                            m_wizard.selectedHpAddress = 0;
                        }
                    } else if (m_wizard.selectedHpAddress == 0) {
                        m_wizard.selectedHpAddress = only.address;
                        m_offsets.hpValueType = M2BotLogic::ScanValueTypeToHpEncoding(dt);
                        SyncOffsetBuffersFromConfig();
                        CopyStringToBuffer(Metin2::FormatHex(only.address), m_ptrScanner.targetAddressInput, sizeof(m_ptrScanner.targetAddressInput));
                    }
                }

                if (singleIsVolatileWarning) {
                    ImGui::TextColored(
                        ImVec4(0.98f, 0.35f, 0.28f, 1.0f),
                        "UYARI: Kalan son aday OYNAK / YANLIŞ (%llu)! 'Geri Al' basıp 'Hasar Aldım (<)' -> 'Doluyor (Arttı)' veya 'Tekrar Full Oldu' kullanın.",
                        static_cast<unsigned long long>(singleScalarWarning));
                }

                if (!m_scanner.statusMessage.empty()) {
                    ImGui::TextColored(
                        m_scanner.lastNarrowEmpty ? ImVec4(1.0f, 0.72f, 0.25f, 1.0f) : ImVec4(0.45f, 0.85f, 0.95f, 1.0f),
                        "%s",
                        m_scanner.statusMessage.c_str());
                }

                if (!m_scanner.candidates.empty() && !m_scanner.scanning) {
                    ImGui::TextDisabled("Bulunan HP Adayı: %zu (1-10 kalana kadar daraltın, sonra Sabit/Doluyor olana 'HP Seç' deyin)",
                                        m_scanner.candidates.size());
                    if (m_scanner.candidates.size() <= 500 && !m_scanner.candVolatileFlags.empty()) {
                        ImGui::SameLine();
                        if (ImGui::SmallButton("Oynakları Temizle##S1PruneVol")) {
                            m_scanner.PushUndoSnapshot();
                            const size_t limP = std::min(m_scanner.candidates.size(), m_scanner.candVolatileFlags.size());
                            std::vector<M2BotLogic::ScanCandidate> cleanList;
                            cleanList.reserve(m_scanner.candidates.size());
                            for (size_t k = 0; k < m_scanner.candidates.size(); ++k) {
                                const bool vol = (k < limP && m_scanner.candVolatileFlags[k] != 0);
                                if (!vol) {
                                    cleanList.push_back(m_scanner.candidates[k]);
                                }
                            }
                            if (!cleanList.empty()) {
                                m_scanner.candidates = std::move(cleanList);
                                m_scanner.ClearCandidateLiveStats();
                            }
                        }
                    }
                    if (m_scanner.candidates.size() > 1u && m_scanner.candidates.size() <= 100u) {
                        ImGui::TextColored(
                            ImVec4(0.95f, 0.85f, 0.40f, 1.0f),
                            "İpucu: Listede birden fazla aynı değer varsa oyuna geçip 1 hasar alın; 'HASAR!' yazan gerçek HP'dir.");
                    }
                    if (ImGui::BeginTable("WizStep1HpTable", 5,
                            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
                            ImVec2(0.0f, 114.0f))) {
                        ImGui::TableSetupColumn("Adres", ImGuiTableColumnFlags_WidthFixed, 92.0f);
                        ImGui::TableSetupColumn("Canlı Değer", ImGuiTableColumnFlags_WidthStretch);
                        ImGui::TableSetupColumn("Tip", ImGuiTableColumnFlags_WidthFixed, 58.0f);
                        ImGui::TableSetupColumn("Durum", ImGuiTableColumnFlags_WidthFixed, 102.0f);
                        ImGui::TableSetupColumn("Seç", ImGuiTableColumnFlags_WidthFixed, 72.0f);
                        ImGui::TableHeadersRow();

                        const size_t lim = std::min<size_t>(m_scanner.candidates.size(), 80);
                        for (size_t i = 0; i < lim; ++i) {
                            const auto& c = m_scanner.candidates[i];
                            const auto dispType = (m_scanner.valueTypeIdx == 2 || m_scanner.valueTypeIdx == 5)
                                ? c.detectedType
                                : M2BotLogic::ComboIndexToScanValueType(m_scanner.valueTypeIdx);
                            const bool isVol = (i < m_scanner.candVolatileFlags.size() && m_scanner.candVolatileFlags[i] != 0);
                            const bool sawDrop = (i < m_scanner.candSawDrop.size() && m_scanner.candSawDrop[i] != 0);
                            const uint32_t minSeen = (i < m_scanner.candMinLiveU32.size()) ? m_scanner.candMinLiveU32[i] : 0u;
                            const double minSeenNum = (i < m_scanner.candMinLiveNum.size()) ? m_scanner.candMinLiveNum[i] : 0.0;
                            const int8_t dir = (i < m_scanner.candPrevDir.size()) ? m_scanner.candPrevDir[i] : 0;
                            ImGui::PushID(21000 + static_cast<int>(i));
                            ImGui::TableNextRow();
                            ImGui::TableSetColumnIndex(0);
                            ImGui::Text("0x%llX", static_cast<unsigned long long>(c.address));
                            ImGui::TableSetColumnIndex(1);
                            if (m_scanner.encryptedScanMode) {
                                ImGui::Text("%u (0x%08X)", c.rawUInt32, c.rawUInt32);
                            } else if (dispType == M2BotLogic::ScanValueType::UInt32) {
                                ImGui::Text("%u", c.rawUInt32);
                            } else if (dispType == M2BotLogic::ScanValueType::UInt16) {
                                ImGui::Text("%u", c.rawUInt32 & 0xFFFFu);
                            } else if (dispType == M2BotLogic::ScanValueType::Float64) {
                                ImGui::Text(std::abs(c.rawDouble) < 10.0 ? "%.3f" : "%.1f", c.rawDouble);
                            } else {
                                ImGui::Text(std::abs(c.rawFloat) < 10.0f ? "%.3f" : "%.1f", c.rawFloat);
                            }
                            ImGui::TableSetColumnIndex(2);
                            ImGui::TextUnformatted(
                                dispType == M2BotLogic::ScanValueType::UInt32 ? "UInt32"
                                : (dispType == M2BotLogic::ScanValueType::UInt16 ? "UInt16"
                                : (dispType == M2BotLogic::ScanValueType::Float64 ? "Float64" : "Float32")));
                            ImGui::TableSetColumnIndex(3);
                            if (isVol) {
                                ImGui::TextColored(ImVec4(0.98f, 0.35f, 0.28f, 1.0f), "OYNAK!");
                            } else if (sawDrop) {
                                if (m_scanner.encryptedScanMode) {
                                    ImGui::TextColored(ImVec4(0.28f, 1.0f, 0.45f, 1.0f), "DEĞİŞTİ!");
                                } else if ((dispType == M2BotLogic::ScanValueType::Float32 ||
                                            dispType == M2BotLogic::ScanValueType::Float64) &&
                                           minSeenNum > 0.0 && minSeenNum < 10.0) {
                                    ImGui::TextColored(ImVec4(0.28f, 1.0f, 0.45f, 1.0f), "HASAR! (%.3f)", minSeenNum);
                                } else {
                                    ImGui::TextColored(ImVec4(0.28f, 1.0f, 0.45f, 1.0f), "HASAR! (%u)", minSeen);
                                }
                            } else if (dir > 0) {
                                ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "Doluyor");
                            } else if (dir < 0) {
                                ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.28f, 1.0f), "Düşüyor");
                            } else {
                                ImGui::TextColored(ImVec4(0.75f, 0.85f, 0.80f, 1.0f), "Sabit");
                            }
                            ImGui::TableSetColumnIndex(4);
                            const bool sel = (m_wizard.selectedHpAddress == c.address);
                            if (sel) {
                                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.58f, 0.28f, 1.0f));
                                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.68f, 0.34f, 1.0f));
                            }
                            if (ImGui::SmallButton(sel ? "Seçili *" : "HP Seç")) {
                                m_wizard.selectedHpAddress = c.address;
                                m_offsets.hpValueType = M2BotLogic::ScanValueTypeToHpEncoding(dispType);
                                m_offsets.localPlayer = 0;
                                m_offsets.playerChain.clear();
                                m_offsets.offHP = 0;
                                m_offsets.offMaxHP = 0;
                                m_playerBaseAddress = 0;
                                m_wizard.activePtrPreviewIdx = -1;
                                m_wizard.s1PtrTrackedKey = 0;
                                m_wizard.s1PtrSawDrop = false;
                                ResetPointerScan();
                                SyncOffsetBuffersFromConfig();
                                CopyStringToBuffer(Metin2::FormatHex(c.address), m_ptrScanner.targetAddressInput, sizeof(m_ptrScanner.targetAddressInput));
                                AddLog("[SEÇİM] HP adresi seçildi: " + FormatCandidateBrief(c));
                            }
                            if (sel) {
                                ImGui::PopStyleColor(2);
                            }
                            ImGui::PopID();
                        }
                        ImGui::EndTable();
                    }
                }

                if (m_wizard.selectedHpAddress != 0) {
                    ImGui::Separator();
                    ImGui::TextColored(ImVec4(0.32f, 0.95f, 0.50f, 1.0f),
                                       "1B) Seçilen HP Adresi: 0x%llX",
                                       static_cast<unsigned long long>(m_wizard.selectedHpAddress));
                    ImGui::SameLine();
                    if (!m_wizard.hpProbeReadable) {
                        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.25f, 1.0f), "[Okunamıyor!]");
                    } else if (m_wizard.hpProbeVolatile) {
                        ImGui::TextColored(ImVec4(1.0f, 0.38f, 0.28f, 1.0f),
                                           "[Canlı Değer: %u - UYARI: OYNAK / YANLIŞ ADRES OLABİLİR!]",
                                           m_wizard.hpProbeLiveVal);
                    } else {
                        ImGui::TextColored(ImVec4(0.32f, 0.95f, 0.50f, 1.0f),
                                           "[Canlı Değer: %u - Sabit]",
                                           m_wizard.hpProbeLiveVal);
                    }

                    const char* depthItems[] = { "1 Seviye", "2 Seviye", "3 Seviye", "4 Seviye", "5 Seviye" };
                    int depthIdx = std::clamp(m_ptrScanner.maxDepth - 1, 0, 4);
                    ImGui::PushItemWidth(105.0f);
                    if (ImGui::Combo("Pointer Derinliği##S1Depth", &depthIdx, depthItems, 5)) {
                        m_ptrScanner.maxDepth = depthIdx + 1;
                    }
                    ImGui::PopItemWidth();
                    ImGui::SameLine();
                    ImGui::Checkbox("DLL Kökleri##S1Dll", &m_ptrScanner.includeGameDlls);

                    if (m_ptrScanner.scanning) {
                        const float p = (m_ptrScanner.phase == PointerScannerState::Phase::VerifyStability)
                            ? static_cast<float>(m_ptrScanner.verifySampleCount) / 5.0f
                            : (m_ptrScanner.totalBytes > 0
                                ? static_cast<float>(m_ptrScanner.bytesScanned) / static_cast<float>(m_ptrScanner.totalBytes)
                                : 0.0f);
                        ImGui::ProgressBar(std::clamp(p, 0.0f, 1.0f), ImVec2(-90.0f, 0.0f));
                        ImGui::SameLine();
                        if (ImGui::Button("İptal##S1PtrCancel", ImVec2(-1.0f, 0.0f))) {
                            ResetPointerScan();
                        }
                    } else {
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.52f, 0.30f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.65f, 0.38f, 1.0f));
                        if (ImGui::Button("HP İçin Kalıcı Pointer Bul##S1PtrFind")) {
                            m_wizard.autoPipelineActive = false;
                            StartPointerScan(memory, m_wizard.selectedHpAddress, 0);
                        }
                        ImGui::PopStyleColor(2);
                    }

                    if (!m_ptrScanner.statusMessage.empty()) {
                        ImGui::TextColored(ImVec4(0.45f, 0.85f, 0.95f, 1.0f), "%s", m_ptrScanner.statusMessage.c_str());
                    }

                    if (!m_ptrScanner.scanning && !m_ptrScanner.results.empty()) {
                        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.08f, 0.11f, 0.16f, 0.95f));
                        if (ImGui::BeginChild("S1LiveVerifyBox", ImVec2(0.0f, 0.0f),
                                              ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY)) {
                            if (m_telemetry.hpValid && m_offsets.localPlayer != 0) {
                                ImGui::TextColored(ImVec4(0.32f, 0.95f, 0.50f, 1.0f),
                                                   "CANLI OKUNAN HP (Pointer): %u",
                                                   m_telemetry.currentHP);
                                if (m_wizard.s1PtrSawDrop) {
                                    ImGui::TextColored(
                                        ImVec4(0.28f, 1.0f, 0.45f, 1.0f),
                                        "[DOĞRULANDI] Hasar algılandı (%u -> %u)! Bu gerçek canlı HP!",
                                        m_wizard.s1PtrInitialHp,
                                        m_wizard.s1PtrMinHp);
                                } else {
                                    ImGui::TextColored(
                                        ImVec4(1.0f, 0.72f, 0.22f, 1.0f),
                                        "[TEST EDİN] Oyunda hasar alın! Şu an %u sabit — hasar alınca azalmıyorsa SAHTE / MaxHP kopyasıdır!",
                                        m_telemetry.currentHP);
                                }
                            } else {
                                ImGui::TextColored(ImVec4(1.0f, 0.50f, 0.25f, 1.0f),
                                                   "CANLI OKUNAN HP: Okunamadı / 0 (Sonraki zinciri deneyin)");
                            }
                            if (m_wizard.activePtrPreviewIdx >= 0 &&
                                static_cast<size_t>(m_wizard.activePtrPreviewIdx) < m_ptrScanner.results.size()) {
                                const auto& cur = m_ptrScanner.results[static_cast<size_t>(m_wizard.activePtrPreviewIdx)];
                                ImGui::TextDisabled("(%s | LP: %s0x%llX + 0x%llX)",
                                                    (cur.verified && cur.baseStable && cur.valueStable) ? "SABİT" : "TEST",
                                                    cur.moduleName.empty() ? "" : (cur.moduleName + "+").c_str(),
                                                    static_cast<unsigned long long>(cur.moduleRva),
                                                    static_cast<unsigned long long>(cur.structOffset));
                            }
                            ImGui::TextWrapped(
                                "Hasar alınca yukarıdaki CANLI OKUNAN HP düşüyorsa aşağıdaki yeşil 'Onayla' butonuna basın; düşmüyorsa sonraki adayı deneyin.");
                            if (ImGui::Button("Yanlış -> Sonraki Zinciri Dene##S1NextPtr")) {
                                TryNextWizardPointerChain(memory, 0, false);
                            }
                            if (m_scanner.candidates.size() > 1u) {
                                ImGui::SameLine();
                                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.68f, 0.42f, 0.12f, 1.0f));
                                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.80f, 0.50f, 0.16f, 1.0f));
                                if (ImGui::Button("Bu Değer Azalmıyor -> Sonraki HP Adayını Dene##S1NextCand")) {
                                    size_t curIdx = 0;
                                    for (size_t k = 0; k < m_scanner.candidates.size(); ++k) {
                                        if (m_scanner.candidates[k].address == m_wizard.selectedHpAddress) {
                                            curIdx = k;
                                            break;
                                        }
                                    }
                                    const size_t nextIdx = (curIdx + 1u) % m_scanner.candidates.size();
                                    const auto& nxt = m_scanner.candidates[nextIdx];
                                    const auto nDt = (m_scanner.valueTypeIdx == 2 || m_scanner.valueTypeIdx == 5)
                                        ? nxt.detectedType
                                        : M2BotLogic::ComboIndexToScanValueType(m_scanner.valueTypeIdx);
                                    m_wizard.selectedHpAddress = nxt.address;
                                    m_offsets.hpValueType = M2BotLogic::ScanValueTypeToHpEncoding(nDt);
                                    m_offsets.localPlayer = 0;
                                    m_offsets.playerChain.clear();
                                    m_offsets.offHP = 0;
                                    m_offsets.offMaxHP = 0;
                                    m_playerBaseAddress = 0;
                                    m_wizard.activePtrPreviewIdx = -1;
                                    m_wizard.s1PtrTrackedKey = 0;
                                    m_wizard.s1PtrSawDrop = false;
                                    SyncOffsetBuffersFromConfig();
                                    CopyStringToBuffer(Metin2::FormatHex(nxt.address), m_ptrScanner.targetAddressInput, sizeof(m_ptrScanner.targetAddressInput));
                                    m_wizard.autoPipelineActive = false;
                                    StartPointerScan(memory, nxt.address, 0);
                                }
                                ImGui::PopStyleColor(2);
                            }
                            ImGui::PushItemWidth(90.0f);
                            ImGui::InputText("MaxHP (Ops.)##S1MaxHpIn", m_wizard.step1MaxHpInput, sizeof(m_wizard.step1MaxHpInput));
                            ImGui::PopItemWidth();
                            ImGui::SameLine();
                            if (ImGui::Button("MaxHP Bağla##S1BindMaxHp")) {
                                CheckAndBindStep1MaxHp(memory);
                            }
                            if (m_offsets.offMaxHP != 0) {
                                ImGui::TextColored(ImVec4(0.32f, 0.95f, 0.50f, 1.0f),
                                                   "MaxHP Bağlı: %u (+0x%llX)",
                                                   m_telemetry.maxHP,
                                                   static_cast<unsigned long long>(m_offsets.offMaxHP));
                            }
                        }
                        ImGui::EndChild();
                        ImGui::PopStyleColor();

                        if (ImGui::BeginTable("WizStep1PtrTable", 4,
                                ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
                                ImVec2(0.0f, 92.0f))) {
                            ImGui::TableSetupColumn("Kök + RVA", ImGuiTableColumnFlags_WidthFixed, 118.0f);
                            ImGui::TableSetupColumn("Zincir", ImGuiTableColumnFlags_WidthStretch);
                            ImGui::TableSetupColumn("Durum / Canlı", ImGuiTableColumnFlags_WidthFixed, 105.0f);
                            ImGui::TableSetupColumn("Dene", ImGuiTableColumnFlags_WidthFixed, 68.0f);
                            ImGui::TableHeadersRow();

                            const size_t pLim = std::min<size_t>(m_ptrScanner.results.size(), 40);
                            for (size_t i = 0; i < pLim; ++i) {
                                const auto& res = m_ptrScanner.results[i];
                                const bool active = (m_wizard.activePtrPreviewIdx == static_cast<int>(i));
                                const bool stable = (res.verified && res.baseStable && res.valueStable);
                                ImGui::PushID(31000 + static_cast<int>(i));
                                ImGui::TableNextRow();
                                ImGui::TableSetColumnIndex(0);
                                ImGui::Text("%s0x%llX",
                                            res.moduleName.empty() ? "" : (res.moduleName + "+").c_str(),
                                            static_cast<unsigned long long>(res.moduleRva));
                                ImGui::TableSetColumnIndex(1);
                                const std::string ch = Metin2::FormatPointerChain(res.chainOffsets);
                                ImGui::Text("%s (+0x%llX)",
                                            ch.empty() ? "(Doğrudan)" : ch.c_str(),
                                            static_cast<unsigned long long>(res.structOffset));
                                ImGui::TableSetColumnIndex(2);
                                ImGui::TextColored(
                                    stable ? ImVec4(0.32f, 0.95f, 0.50f, 1.0f) : ImVec4(1.0f, 0.72f, 0.25f, 1.0f),
                                    "%s (%u)",
                                    stable ? "SABİT" : "TEST",
                                    res.liveUInt32);
                                ImGui::TableSetColumnIndex(3);
                                if (active) {
                                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.58f, 0.28f, 1.0f));
                                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.68f, 0.34f, 1.0f));
                                }
                                if (ImGui::SmallButton(active ? "Aktif *" : "Dene")) {
                                    m_wizard.activePtrPreviewIdx = static_cast<int>(i);
                                    m_offsets.offMaxHP = 0;
                                    ApplyPointerChainAsLocalPlayer(memory, res);
                                }
                                if (active) {
                                    ImGui::PopStyleColor(2);
                                }
                                ImGui::PopID();
                            }
                            ImGui::EndTable();
                        }
                    }

                    if (!m_wizard.statusMessage.empty()) {
                        ImGui::TextColored(ImVec4(0.45f, 0.85f, 0.95f, 1.0f), "%s", m_wizard.statusMessage.c_str());
                    }

                    const bool canConfirmStep1 =
                        (m_offsets.localPlayer != 0 && m_offsets.offHP != 0 && m_telemetry.hpValid);
                    ImGui::Spacing();
                    ImGui::BeginDisabled(!canConfirmStep1 || isScanningAny);
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.58f, 0.28f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.70f, 0.36f, 1.0f));
                    if (ImGui::Button("Canlı HP Doğru -> Onayla ve Adım 2'ye (SP) Geç##ConfirmStep1", ImVec2(-1.0f, 0.0f))) {
                        m_wizard.step1HpConfirmed = true;
                        m_wizard.wizardStage = 2;
                        m_wizard.activePtrPreviewIdx = -1;
                        m_wizard.statusMessage.clear();
                        ResetScan();
                        ResetPointerScan();
                        AddLog("Adım 1 (HP) kullanıcı tarafından doğrulandı. Adım 2 (SP) açıldı.");
                    }
                    ImGui::PopStyleColor(2);
                    ImGui::EndDisabled();
                }
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
        }

        ImGui::Spacing();

        // =========================================================================
        // ADIM 2: SP / Mana Bul (Adim 1 onaylanmadan KILITLI)
        // =========================================================================
        if (m_wizard.wizardStage < 2) {
            drawLockedStepCard("Adım 2 / 4: SP (Mana) Bul", "KİLİTLİ: Önce Adım 1 (HP) bulunup onaylanmalıdır.");
        } else if (m_wizard.step2SpConfirmed) {
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.09f, 0.17f, 0.12f, 0.88f));
            if (ImGui::BeginChild("WizStep2DoneCard", ImVec2(0.0f, 0.0f),
                                  ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY)) {
                if (m_offsets.offMP != 0) {
                    ImGui::TextColored(ImVec4(0.32f, 0.95f, 0.50f, 1.0f),
                                       "[TAMAM] Adım 2: SP Doğrulandı | Canlı SP: %u | OffMP: +0x%llX",
                                       m_telemetry.currentMP,
                                       static_cast<unsigned long long>(m_offsets.offMP));
                } else {
                    ImGui::TextColored(ImVec4(0.32f, 0.95f, 0.50f, 1.0f),
                                       "[TAMAM] Adım 2: SP Atlandı");
                }
                ImGui::SameLine();
                if (ImGui::SmallButton("Adım 2'yi Düzenle##EditStep2")) {
                    m_wizard.step2SpConfirmed = false;
                    m_wizard.step3XyConfirmed = false;
                    m_wizard.wizardStage = 2;
                }
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
        } else {
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.11f, 0.14f, 0.20f, 0.94f));
            if (ImGui::BeginChild("WizStep2ActiveCard", ImVec2(0.0f, 0.0f),
                                  ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY)) {
                ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f),
                                   "ADIM 2 / 4: SP (Mana) Bul");
                ImGui::TextWrapped(
                    "Sürekli yenileniyorsa sayı yazmaya gerek yok:  1) Full SP'deyken '1. SP İlk Tara' basın.  2) 1 skill atıp '2. Skill Attım (<)' basın.  3) SP dolarken '3a. Doluyor (Arttı)' veya full olunca '3b. Tekrar Full Oldu' basın!");

                ImGui::PushItemWidth(100.0f);
                ImGui::InputText("Başlangıç SP##S2Val", m_wizard.spManualInput, sizeof(m_wizard.spManualInput));
                ImGui::PopItemWidth();
                ImGui::SameLine();
                ImGui::PushItemWidth(152.0f);
                ImGui::Combo("Tip##S2Type", &m_scanner.valueTypeIdx, typeItems, 6);
                ImGui::PopItemWidth();
                if (!m_scanner.hasScannedOnce) {
                    ImGui::SameLine();
                    ImGui::Checkbox("Hızasız (1B/2B)##S2Unaligned", &m_wizard.allowUnalignedScan);
                    if (m_scanner.valueTypeIdx == 1 || m_scanner.valueTypeIdx == 4) {
                        ImGui::PushItemWidth(130.0f);
                        ImGui::SliderFloat("Tolerans##S2Tol", &m_scanner.floatTolerance, 0.0f, 5.0f, "%.2f");
                        ImGui::PopItemWidth();
                    }
                }

                if (m_scanner.scanning) {
                    float p = (m_scanner.totalBytesToScan > 0 &&
                               m_scanner.phase == ScannerState::ScanPhase::ExactFirst)
                        ? static_cast<float>(m_scanner.bytesScanned) / static_cast<float>(m_scanner.totalBytesToScan)
                        : (!m_scanner.candidates.empty()
                            ? static_cast<float>(m_scanner.candidateIdx) / static_cast<float>(m_scanner.candidates.size())
                            : 0.0f);
                    ImGui::ProgressBar(std::clamp(p, 0.0f, 1.0f), ImVec2(-90.0f, 0.0f));
                    ImGui::SameLine();
                    if (ImGui::Button("İptal##S2ScanCancel", ImVec2(-1.0f, 0.0f))) {
                        m_scanner.scanning = false;
                        m_scanner.phase = ScannerState::ScanPhase::Idle;
                    }
                } else if (!m_scanner.hasScannedOnce) {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.48f, 0.78f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.58f, 0.90f, 1.0f));
                    if (ImGui::Button("1. SP İlk Tara##S2First")) {
                        CopyStringToBuffer(m_wizard.spManualInput, m_scanner.valueInput, sizeof(m_scanner.valueInput));
                        m_wizard.selectedSpAddress = 0;
                        m_wizard.activePtrPreviewIdx = -1;
                        m_wizard.step2NewSpInput[0] = '\0';
                        m_wizard.broadScanTriedWritable = false;
                        m_wizard.autoStartStepWatchKind = -1;
                        m_offsets.manaBase = 0;
                        m_offsets.manaChain.clear();
                        m_offsets.offMP = 0;
                        m_offsets.offMaxMP = 0;
                        m_manaBaseAddress = 0;
                        ResetPointerScan();
                        StartFirstScan(memory);
                        if (m_scanner.scanning) {
                            m_scanner.fastAlignedManual = !m_wizard.allowUnalignedScan;
                        }
                    }
                    ImGui::PopStyleColor(2);
                    ImGui::SameLine();
                    if (ImGui::Button("Bilinmeyen İlk (Şifreli SP)##S2Unk")) {
                        m_wizard.selectedSpAddress = 0;
                        ResetPointerScan();
                        StartUnknownScan(memory);
                    }
                } else {
                    if (m_wizard.stepWatchActive && m_wizard.stepWatchKind == 1) {
                        const double watchSecs = static_cast<double>(GetTickCount64() - m_wizard.stepWatchStartMs) / 1000.0;
                        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.08f, 0.19f, 0.14f, 0.96f));
                        if (ImGui::BeginChild("S2LiveWatchPanel", ImVec2(0.0f, 0.0f),
                                              ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY)) {
                            ImGui::TextColored(
                                ImVec4(0.32f, 0.95f, 0.52f, 1.0f),
                                "CANLI SP İZLEME AKTİF (%.1fs) | İzlenen: %zu | Düşen: %zu | Düşüp Dolan: %zu | Elendi: %zu",
                                watchSecs,
                                m_wizard.stepWatchTracks.size(),
                                m_wizard.stepWatchDroppedCount,
                                m_wizard.stepWatchRecoveredCount,
                                m_wizard.stepWatchEliminatedCount);
                            ImGui::TextWrapped(
                                "Oyuna geçip 1 skill atın (SP hızlıca geri dolsa bile yakalanır). Düşen >= 1 olunca 'Yakalananları Listele'ye basın.");
                            ImGui::BeginDisabled(m_wizard.stepWatchDroppedCount == 0);
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.62f, 0.30f, 1.0f));
                            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.22f, 0.74f, 0.38f, 1.0f));
                            char listSpLbl[64]{};
                            std::snprintf(listSpLbl, sizeof(listSpLbl), "Yakalananları Listele (%zu)##S2WatchApply", m_wizard.stepWatchDroppedCount);
                            if (ImGui::Button(listSpLbl)) {
                                StopWizardStepWatch(true);
                            }
                            ImGui::PopStyleColor(2);
                            ImGui::EndDisabled();
                            ImGui::SameLine();
                            if (ImGui::Button("Durdur##S2WatchStop")) {
                                StopWizardStepWatch(false);
                            }
                            if (watchSecs >= 4.0 && m_wizard.stepWatchDroppedCount == 0) {
                                ImGui::Spacing();
                                ImGui::TextColored(
                                    ImVec4(1.0f, 0.72f, 0.22f, 1.0f),
                                    "UYARI: %.0f sn geçti ama bu %zu adreste HİÇ düşüş yok! Gerçek SP 1B/2B hizasız, UInt16, küsuratlı Float veya şifreli olabilir.",
                                    watchSecs,
                                    m_wizard.stepWatchTracks.size());
                                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.74f, 0.45f, 0.12f, 1.0f));
                                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.88f, 0.56f, 0.18f, 1.0f));
                                const char* broadSpLbl = !m_wizard.broadScanTriedWritable
                                    ? "Geniş Tarama (1B/2B + UInt16 + Float) & İzle##S2BroadWatch"
                                    : "Tam Bellek (Salt Okunur Dahil) Geniş Tara & İzle##S2BroadWatch";
                                if (ImGui::Button(broadSpLbl)) {
                                    StopWizardStepWatch(false);
                                    CopyStringToBuffer(m_wizard.spManualInput, m_scanner.valueInput, sizeof(m_scanner.valueInput));
                                    m_wizard.allowUnalignedScan = true;
                                    m_scanner.valueTypeIdx = 2; // Oto (Hepsi + 2B)
                                    m_scanner.floatTolerance = std::max(m_scanner.floatTolerance, 0.6f);
                                    m_scanner.writableOnly = m_wizard.broadScanTriedWritable ? false : true;
                                    m_wizard.broadScanTriedWritable = true;
                                    m_wizard.autoStartStepWatchKind = 1;
                                    StartFirstScan(memory);
                                    if (m_scanner.scanning) {
                                        m_scanner.fastAlignedManual = false;
                                    }
                                }
                                ImGui::PopStyleColor(2);
                                ImGui::SameLine();
                                if (ImGui::Button("Şifreli SP -> Bilinmeyen İlk##S2WatchUnk")) {
                                    StopWizardStepWatch(false);
                                    m_wizard.selectedSpAddress = 0;
                                    ResetPointerScan();
                                    StartUnknownScan(memory);
                                }
                            }
                        }
                        ImGui::EndChild();
                        ImGui::PopStyleColor();
                    } else if (!m_scanner.hasUnknownSnapshot && !m_scanner.candidates.empty() &&
                               m_scanner.candidates.size() <= 100000u) {
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.15f, 0.58f, 0.28f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.70f, 0.36f, 1.0f));
                        if (ImGui::Button("Canlı Skill İzle (Önerilen: Oyuna Geç -> 1 Skill At)##S2LiveWatch")) {
                            StartWizardStepWatch(1, GetTickCount64());
                        }
                        ImGui::PopStyleColor(2);
                    }

                    if (!m_wizard.stepWatchActive) {
                        if (m_scanner.initialTargetU32 > 0u) {
                            char belowSpLabel[64]{};
                            std::snprintf(belowSpLabel, sizeof(belowSpLabel), "2. Skill Attım (< %u)##S2Below", m_scanner.initialTargetU32);
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.46f, 0.78f, 1.0f));
                            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.22f, 0.56f, 0.90f, 1.0f));
                            if (ImGui::Button(belowSpLabel)) {
                                m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::BelowTarget);
                                StartNextScan();
                            }
                            ImGui::PopStyleColor(2);
                            ImGui::SameLine();
                        }
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.54f, 0.58f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.22f, 0.66f, 0.72f, 1.0f));
                        if (ImGui::Button("3a. SP Doluyor (Arttı)##S2Inc")) {
                            m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Increased);
                            StartNextScan();
                        }
                        ImGui::PopStyleColor(2);
                        if (m_scanner.initialTargetInput[0] != '\0') {
                            ImGui::SameLine();
                            char fullSpLabel[96]{};
                            std::snprintf(fullSpLabel, sizeof(fullSpLabel), "3b. Tekrar Full Oldu (== %s)##S2BackFull", m_scanner.initialTargetInput);
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.56f, 0.30f, 1.0f));
                            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.68f, 0.38f, 1.0f));
                            if (ImGui::Button(fullSpLabel)) {
                                CopyStringToBuffer(m_scanner.initialTargetInput, m_scanner.valueInput, sizeof(m_scanner.valueInput));
                                m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Exact);
                                StartNextScan();
                            }
                            ImGui::PopStyleColor(2);
                        }

                        if (ImGui::Button("Azaldı##S2Dec")) {
                            m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Decreased);
                            StartNextScan();
                        }
                        ImGui::SameLine();
                        ImGui::BeginDisabled(!m_scanner.HasUndoHistory());
                        if (ImGui::Button("Geri Al##S2Undo")) {
                            RestorePreviousScan();
                        }
                        ImGui::EndDisabled();
                        ImGui::SameLine();
                        if (ImGui::Button("Sıfırla##S2Reset")) {
                            ResetScan();
                            m_wizard.selectedSpAddress = 0;
                            m_wizard.step2NewSpInput[0] = '\0';
                            ResetPointerScan();
                        }

                        ImGui::PushItemWidth(100.0f);
                        ImGui::InputTextWithHint("Yeni SP (Ops.)##S2NewVal", "Sabitse yaz...", m_wizard.step2NewSpInput, sizeof(m_wizard.step2NewSpInput));
                        ImGui::PopItemWidth();
                        ImGui::SameLine();
                        if (ImGui::SmallButton("Yeni SP ile Daralt##S2NextExact")) {
                            if (Metin2::TrimCopy(m_wizard.step2NewSpInput).empty()) {
                                m_scanner.statusMessage = "Sürekli doluyorsa 'Canlı Skill İzle' veya '2. Skill Attım (<)' butonlarını kullanın!";
                            } else {
                                CopyStringToBuffer(m_wizard.step2NewSpInput, m_scanner.valueInput, sizeof(m_scanner.valueInput));
                                m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Exact);
                                StartNextScan();
                            }
                        }
                    }
                }

                if (!m_scanner.scanning && !m_scanner.hasUnknownSnapshot &&
                    m_scanner.candidates.size() == 1 && m_wizard.selectedSpAddress == 0) {
                    const auto& onlySp = m_scanner.candidates[0];
                    const auto dtSp = (m_scanner.valueTypeIdx == 2 || m_scanner.valueTypeIdx == 5)
                        ? onlySp.detectedType
                        : M2BotLogic::ComboIndexToScanValueType(m_scanner.valueTypeIdx);
                    const bool isVolSp = (!m_scanner.candVolatileFlags.empty() && m_scanner.candVolatileFlags[0] != 0);
                    const uint64_t liveSpScalar = M2BotLogic::ExtractCandidateScalar(onlySp, dtSp);
                    const bool absurdSp =
                        (liveSpScalar == 0ULL) ||
                        (liveSpScalar > 200000000ULL) ||
                        (m_scanner.initialTargetU32 > 0u &&
                         liveSpScalar > static_cast<uint64_t>(std::max<uint32_t>(m_scanner.initialTargetU32 * 3u, m_scanner.initialTargetU32 + 5000u)));
                    if (!isVolSp && !absurdSp) {
                        m_wizard.selectedSpAddress = onlySp.address;
                    }
                }

                if (!m_scanner.statusMessage.empty()) {
                    ImGui::TextColored(
                        m_scanner.lastNarrowEmpty ? ImVec4(1.0f, 0.72f, 0.25f, 1.0f) : ImVec4(0.45f, 0.85f, 0.95f, 1.0f),
                        "%s",
                        m_scanner.statusMessage.c_str());
                }

                if (!m_scanner.candidates.empty() && !m_scanner.scanning) {
                    if (ImGui::BeginTable("WizStep2SpTable", 4,
                            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
                            ImVec2(0.0f, 96.0f))) {
                        ImGui::TableSetupColumn("Adres", ImGuiTableColumnFlags_WidthFixed, 92.0f);
                        ImGui::TableSetupColumn("Canlı SP", ImGuiTableColumnFlags_WidthStretch);
                        ImGui::TableSetupColumn("Durum", ImGuiTableColumnFlags_WidthFixed, 68.0f);
                        ImGui::TableSetupColumn("Seç", ImGuiTableColumnFlags_WidthFixed, 76.0f);
                        ImGui::TableHeadersRow();

                        const size_t lim = std::min<size_t>(m_scanner.candidates.size(), 80);
                        for (size_t i = 0; i < lim; ++i) {
                            const auto& c = m_scanner.candidates[i];
                            const auto dispType = (m_scanner.valueTypeIdx == 2 || m_scanner.valueTypeIdx == 5)
                                ? c.detectedType
                                : M2BotLogic::ComboIndexToScanValueType(m_scanner.valueTypeIdx);
                            const bool isVol = (i < m_scanner.candVolatileFlags.size() && m_scanner.candVolatileFlags[i] != 0);
                            const bool sawDrop = (i < m_scanner.candSawDrop.size() && m_scanner.candSawDrop[i] != 0);
                            const uint32_t minSeen = (i < m_scanner.candMinLiveU32.size()) ? m_scanner.candMinLiveU32[i] : 0u;
                            const int8_t dir = (i < m_scanner.candPrevDir.size()) ? m_scanner.candPrevDir[i] : 0;
                            const bool insideLp =
                                (m_playerBaseAddress != 0 && c.address >= m_playerBaseAddress &&
                                 (c.address - m_playerBaseAddress) < 0x10000ULL);
                            ImGui::PushID(22000 + static_cast<int>(i));
                            ImGui::TableNextRow();
                            ImGui::TableSetColumnIndex(0);
                            ImGui::Text("0x%llX", static_cast<unsigned long long>(c.address));
                            ImGui::TableSetColumnIndex(1);
                            if (dispType == M2BotLogic::ScanValueType::UInt16) {
                                ImGui::Text("%u %s", c.rawUInt32 & 0xFFFFu, insideLp ? "[LP İçi]" : "");
                            } else if (dispType == M2BotLogic::ScanValueType::Float32) {
                                ImGui::Text("%.1f %s", c.rawFloat, insideLp ? "[LP İçi]" : "");
                            } else if (dispType == M2BotLogic::ScanValueType::Float64) {
                                ImGui::Text("%.1f %s", c.rawDouble, insideLp ? "[LP İçi]" : "");
                            } else {
                                ImGui::Text("%u %s", c.rawUInt32, insideLp ? "[LP İçi]" : "");
                            }
                            ImGui::TableSetColumnIndex(2);
                            if (isVol) {
                                ImGui::TextColored(ImVec4(0.98f, 0.35f, 0.28f, 1.0f), "OYNAK!");
                            } else if (sawDrop) {
                                ImGui::TextColored(ImVec4(0.28f, 1.0f, 0.45f, 1.0f), "SKİLL! (%u)", minSeen);
                            } else if (dir > 0) {
                                ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "Doluyor");
                            } else if (dir < 0) {
                                ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.28f, 1.0f), "Düşüyor");
                            } else {
                                ImGui::TextColored(ImVec4(0.75f, 0.85f, 0.80f, 1.0f), "Sabit");
                            }
                            ImGui::TableSetColumnIndex(3);
                            const bool sel = (m_wizard.selectedSpAddress == c.address);
                            if (sel) {
                                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.58f, 0.28f, 1.0f));
                                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.68f, 0.34f, 1.0f));
                            }
                            if (ImGui::SmallButton(sel ? "Seçili *" : "SP Seç")) {
                                m_wizard.selectedSpAddress = c.address;
                                ResetPointerScan();
                                if (insideLp) {
                                    m_offsets.manaBase = 0;
                                    m_offsets.manaChain.clear();
                                    m_manaBaseAddress = 0;
                                    m_offsets.offMP = c.address - m_playerBaseAddress;
                                    SyncOffsetBuffersFromConfig();
                                }
                            }
                            if (sel) {
                                ImGui::PopStyleColor(2);
                            }
                            ImGui::PopID();
                        }
                        ImGui::EndTable();
                    }
                }

                if (m_wizard.selectedSpAddress != 0) {
                    const bool insideLp =
                        (m_playerBaseAddress != 0 && m_wizard.selectedSpAddress >= m_playerBaseAddress &&
                         (m_wizard.selectedSpAddress - m_playerBaseAddress) < 0x10000ULL);
                    if (insideLp && ImGui::Button("LP İçinden Doğrudan OffMP Bağla##S2DirectLp")) {
                        m_offsets.manaBase = 0;
                        m_offsets.manaChain.clear();
                        m_manaBaseAddress = 0;
                        m_offsets.offMP = m_wizard.selectedSpAddress - m_playerBaseAddress;
                        SyncOffsetBuffersFromConfig();
                    }
                    if (!insideLp) {
                        if (m_ptrScanner.scanning) {
                            const float p = (m_ptrScanner.phase == PointerScannerState::Phase::VerifyStability)
                                ? static_cast<float>(m_ptrScanner.verifySampleCount) / 5.0f
                                : (m_ptrScanner.totalBytes > 0
                                    ? static_cast<float>(m_ptrScanner.bytesScanned) / static_cast<float>(m_ptrScanner.totalBytes)
                                    : 0.0f);
                            ImGui::ProgressBar(std::clamp(p, 0.0f, 1.0f), ImVec2(-90.0f, 0.0f));
                            ImGui::SameLine();
                            if (ImGui::Button("İptal##S2PtrCancel", ImVec2(-1.0f, 0.0f))) {
                                ResetPointerScan();
                            }
                        } else if (ImGui::Button("SP İçin Kalıcı Pointer Bul##S2PtrFind")) {
                            m_wizard.autoPipelineActive = false;
                            StartPointerScan(memory, m_wizard.selectedSpAddress, 3);
                        }
                    }

                    if (!m_ptrScanner.scanning && !m_ptrScanner.results.empty()) {
                        if (ImGui::Button("Yanlış -> Sonraki SP Zincirini Dene##S2NextPtr")) {
                            TryNextWizardPointerChain(memory, 3, false);
                        }
                    }
                }

                if (m_offsets.offMP != 0) {
                    ImGui::Separator();
                    if (m_telemetry.manaValid) {
                        ImGui::TextColored(ImVec4(0.32f, 0.95f, 0.50f, 1.0f),
                                           "CANLI OKUNAN SP: %u (OffMP: +0x%llX) - Skill atınca düşüyorsa doğrudur!",
                                           m_telemetry.currentMP,
                                           static_cast<unsigned long long>(m_offsets.offMP));
                    } else {
                        ImGui::TextColored(ImVec4(1.0f, 0.62f, 0.25f, 1.0f),
                                           "CANLI OKUNAN SP okunamadı (Başka aday seçin veya sonraki zinciri deneyin).");
                    }
                }

                ImGui::Spacing();
                const float halfW = std::max(140.0f, (ImGui::GetContentRegionAvail().x - 8.0f) * 0.58f);
                ImGui::BeginDisabled(!(m_offsets.offMP != 0 && m_telemetry.manaValid) || isScanningAny);
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.58f, 0.28f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.70f, 0.36f, 1.0f));
                if (ImGui::Button("Canlı SP Doğru -> Adım 3'e (X/Y) Geç##ConfirmStep2", ImVec2(halfW, 0.0f))) {
                    m_wizard.step2SpConfirmed = true;
                    m_wizard.wizardStage = 3;
                    m_wizard.activePtrPreviewIdx = -1;
                    ResetScan();
                    ResetPointerScan();
                    AddLog("Adım 2 (SP) doğrulandı. Adım 3 (X/Y) açıldı.");
                }
                ImGui::PopStyleColor(2);
                ImGui::EndDisabled();
                ImGui::SameLine();
                ImGui::BeginDisabled(isScanningAny);
                if (ImGui::Button("SP Atla -> Adım 3'e Geç##SkipStep2", ImVec2(-1.0f, 0.0f))) {
                    m_wizard.step2SpConfirmed = true;
                    m_wizard.wizardStage = 3;
                    m_wizard.activePtrPreviewIdx = -1;
                    ResetScan();
                    ResetPointerScan();
                    AddLog("Adım 2 (SP) atlandı. Adım 3 (X/Y) açıldı.");
                }
                ImGui::EndDisabled();
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
        }

        ImGui::Spacing();

        // =========================================================================
        // ADIM 3: Harita Konumu (X / Y) Bul (Adim 2 bitmeden KILITLI)
        // =========================================================================
        if (m_wizard.wizardStage < 3) {
            drawLockedStepCard("Adım 3 / 4: Harita Konumu (X / Y) Bul", "KİLİTLİ: Önce Adım 2 (SP) tamamlanmalıdır.");
        } else if (m_wizard.step3XyConfirmed) {
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.09f, 0.17f, 0.12f, 0.88f));
            if (ImGui::BeginChild("WizStep3DoneCard", ImVec2(0.0f, 0.0f),
                                  ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY)) {
                ImGui::TextColored(ImVec4(0.32f, 0.95f, 0.50f, 1.0f),
                                   "[TAMAM] Adım 3: Konum Doğrulandı | Canlı: (%.0f, %.0f) | OffX: +0x%llX | OffY: +0x%llX",
                                   m_telemetry.posX,
                                   m_telemetry.posY,
                                   static_cast<unsigned long long>(m_offsets.offPosX),
                                   static_cast<unsigned long long>(m_offsets.offPosY));
                ImGui::SameLine();
                if (ImGui::SmallButton("Adım 3'ü Düzenle##EditStep3")) {
                    m_wizard.step3XyConfirmed = false;
                    m_wizard.wizardStage = 3;
                }
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
        } else {
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.11f, 0.14f, 0.20f, 0.94f));
            if (ImGui::BeginChild("WizStep3ActiveCard", ImVec2(0.0f, 0.0f),
                                  ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY)) {
                ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f),
                                   "ADIM 3 / 4: Harita Konumu (X / Y) Bul");
                ImGui::TextWrapped(
                    "1) '1. Konumları Tara' deyin.  2) Oyunda 2-3 adım yürüyüp '2. Yürüdüm' deyin.  3) Durup 2 sn bekleyin ve '3. Sabit Durdum' deyin.");

                if (m_coordScan.scanning) {
                    float cp = (m_coordScan.phase == CoordScanState::Phase::Initial && m_coordScan.totalBytes > 0)
                        ? static_cast<float>(m_coordScan.bytesScanned) / static_cast<float>(m_coordScan.totalBytes)
                        : (!m_coordScan.candidates.empty()
                            ? static_cast<float>(m_coordScan.candidateIdx) / static_cast<float>(m_coordScan.candidates.size())
                            : 0.0f);
                    ImGui::ProgressBar(std::clamp(cp, 0.0f, 1.0f), ImVec2(-90.0f, 0.0f));
                    ImGui::SameLine();
                    if (ImGui::Button("İptal##S3CoordCancel", ImVec2(-1.0f, 0.0f))) {
                        ResetCoordPairScan();
                    }
                } else {
                    if (ImGui::Button("1. Konumları Tara##S3Coord1")) {
                        ResetPointerScan();
                        StartCoordPairFirstScan(memory);
                    }
                    ImGui::SameLine();
                    ImGui::BeginDisabled(m_coordScan.candidates.empty());
                    if (ImGui::Button("2. Yürüdüm##S3Coord2")) {
                        StartCoordPairNarrowScan();
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("3. Sabit Durdum##S3Coord3")) {
                        StartCoordPairStaticFilter();
                    }
                    ImGui::EndDisabled();
                    ImGui::SameLine();
                    if (ImGui::Button("Sıfırla##S3CoordReset")) {
                        ResetCoordPairScan();
                        ResetPointerScan();
                    }
                }

                if (!m_coordScan.statusMessage.empty()) {
                    ImGui::TextColored(ImVec4(0.45f, 0.88f, 0.98f, 1.0f), "%s", m_coordScan.statusMessage.c_str());
                }

                if (!m_coordScan.candidates.empty() && !m_coordScan.scanning) {
                    if (ImGui::BeginTable("WizStep3CoordTable", 3,
                            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
                            ImVec2(0.0f, 96.0f))) {
                        ImGui::TableSetupColumn("Adres", ImGuiTableColumnFlags_WidthFixed, 96.0f);
                        ImGui::TableSetupColumn("Canlı X / Y", ImGuiTableColumnFlags_WidthStretch);
                        ImGui::TableSetupColumn("Seç", ImGuiTableColumnFlags_WidthFixed, 118.0f);
                        ImGui::TableHeadersRow();

                        const size_t cLimit = std::min<size_t>(m_coordScan.candidates.size(), 40);
                        for (size_t i = 0; i < cLimit; ++i) {
                            const auto& cc = m_coordScan.candidates[i];
                            const bool insideLp =
                                (m_playerBaseAddress != 0 && cc.address >= m_playerBaseAddress &&
                                 (cc.address - m_playerBaseAddress) < 0x10000ULL);
                            ImGui::PushID(46000 + static_cast<int>(i));
                            ImGui::TableNextRow();
                            ImGui::TableSetColumnIndex(0);
                            ImGui::Text("0x%llX", static_cast<unsigned long long>(cc.address));
                            ImGui::TableSetColumnIndex(1);
                            ImGui::TextColored(
                                cc.isStatic ? ImVec4(0.32f, 0.95f, 0.50f, 1.0f) : ImVec4(1.0f, 0.72f, 0.25f, 1.0f),
                                "%.0f, %.0f %s %s",
                                cc.lastX,
                                cc.lastY,
                                cc.isStatic ? "[Sabit]" : "[Oynuyor]",
                                insideLp ? "[LP İçi]" : "");
                            ImGui::TableSetColumnIndex(2);
                            if (insideLp) {
                                if (ImGui::SmallButton("LP İçine Bağla")) {
                                    m_offsets.coordBase = 0;
                                    m_offsets.coordBaseModule.clear();
                                    m_offsets.coordChain.clear();
                                    m_coordBaseAddress = 0;
                                    m_offsets.offPosX = cc.address - m_playerBaseAddress;
                                    m_offsets.offPosY = m_offsets.offPosX + cc.pairGap;
                                    SyncOffsetBuffersFromConfig();
                                }
                            } else if (ImGui::SmallButton("Pointer Bul")) {
                                m_coordScan.selectedPairAddress = cc.address;
                                PointerTargetSpec spec{};
                                spec.address = cc.address;
                                spec.valueType = 1;
                                spec.analyticScore = cc.isStatic ? 500 : 100;
                                spec.coordPairGap = cc.pairGap;
                                m_wizard.autoBatchPtrMode = false;
                                m_wizard.autoPipelineActive = false;
                                StartMultiPointerScan(memory, { spec }, 2);
                            }
                            ImGui::PopID();
                        }
                        ImGui::EndTable();
                    }
                }

                if (m_ptrScanner.scanning && m_ptrScanner.assignPurpose == 2) {
                    const float p = (m_ptrScanner.phase == PointerScannerState::Phase::VerifyStability)
                        ? static_cast<float>(m_ptrScanner.verifySampleCount) / 5.0f
                        : (m_ptrScanner.totalBytes > 0
                            ? static_cast<float>(m_ptrScanner.bytesScanned) / static_cast<float>(m_ptrScanner.totalBytes)
                            : 0.0f);
                    ImGui::ProgressBar(std::clamp(p, 0.0f, 1.0f), ImVec2(-90.0f, 0.0f));
                    ImGui::SameLine();
                    if (ImGui::Button("İptal##S3PtrCancel", ImVec2(-1.0f, 0.0f))) {
                        ResetPointerScan();
                    }
                } else if (!m_ptrScanner.results.empty() && m_ptrScanner.assignPurpose == 2) {
                    if (ImGui::Button("Yanlış -> Sonraki Konum Zincirini Dene##S3NextPtr")) {
                        TryNextWizardPointerChain(memory, 2, false);
                    }
                }

                if (m_offsets.HasCoordOffsets()) {
                    ImGui::Separator();
                    if (m_telemetry.coordsValid) {
                        ImGui::TextColored(ImVec4(0.32f, 0.95f, 0.50f, 1.0f),
                                           "CANLI KONUM: X = %.0f , Y = %.0f (Yürüyünce değişip durunca sabit kalıyorsa doğrudur!)",
                                           m_telemetry.posX,
                                           m_telemetry.posY);
                    } else {
                        ImGui::TextColored(ImVec4(1.0f, 0.62f, 0.25f, 1.0f),
                                           "CANLI KONUM geçersiz/okunamıyor (Sonraki zinciri veya başka adayı deneyin).");
                    }
                }

                ImGui::Spacing();
                const bool canConfirmStep3 = (m_offsets.HasCoordOffsets() && m_telemetry.coordsValid);
                ImGui::BeginDisabled(!canConfirmStep3 || isScanningAny);
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.58f, 0.28f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.70f, 0.36f, 1.0f));
                if (ImGui::Button("Canlı Konum Doğru -> Adım 4'e (Canavar Listesi) Geç##ConfirmStep3", ImVec2(-1.0f, 0.0f))) {
                    m_wizard.step3XyConfirmed = true;
                    m_wizard.wizardStage = 4;
                    m_wizard.activePtrPreviewIdx = -1;
                    ResetPointerScan();
                    AddLog("Adım 3 (X/Y) doğrulandı. Adım 4 (EntityList) açıldı.");
                }
                ImGui::PopStyleColor(2);
                ImGui::EndDisabled();
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
        }

        ImGui::Spacing();

        // =========================================================================
        // ADIM 4: Canavar Listesi (EntityListBase) & Kaydet (Adim 3 onaylanmadan KILITLI)
        // =========================================================================
        if (m_wizard.wizardStage < 4) {
            drawLockedStepCard("Adım 4 / 4: Canavar Listesi (EntityListBase) & Kaydet",
                               "KİLİTLİ: Önce Adım 3 (X / Y Konum) bulunup onaylanmalıdır.");
        } else {
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.11f, 0.14f, 0.20f, 0.94f));
            if (ImGui::BeginChild("WizStep4ActiveCard", ImVec2(0.0f, 0.0f),
                                  ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY)) {
                ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f),
                                   "ADIM 4 / 4: Canavar Listesi (EntityListBase) & Kaydet");
                ImGui::Checkbox("1 Seviye Yönetici İşaretçisi Tara##S4Mgr", &m_elFinder.includeManagerHop);
                if (m_elFinder.scanning) {
                    const float p = m_elFinder.moduleBuffer.empty()
                        ? 0.0f
                        : static_cast<float>(m_elFinder.cursorOffset) / static_cast<float>(m_elFinder.moduleBuffer.size());
                    ImGui::ProgressBar(std::clamp(p, 0.0f, 1.0f), ImVec2(-1.0f, 0.0f));
                } else {
                    if (ImGui::Button("EntityListBase Tara##S4Scan")) {
                        StartEntityListScan(memory);
                    }
                }
                if (!m_elFinder.statusMessage.empty()) {
                    ImGui::TextColored(ImVec4(0.45f, 0.85f, 0.95f, 1.0f), "%s", m_elFinder.statusMessage.c_str());
                }

                if (!m_elFinder.results.empty()) {
                    if (ImGui::BeginTable("WizStep4ElTable", 4,
                            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
                            ImVec2(0.0f, 92.0f))) {
                        ImGui::TableSetupColumn("RVA", ImGuiTableColumnFlags_WidthFixed, 82.0f);
                        ImGui::TableSetupColumn("Zincir", ImGuiTableColumnFlags_WidthStretch);
                        ImGui::TableSetupColumn("Varlık", ImGuiTableColumnFlags_WidthFixed, 72.0f);
                        ImGui::TableSetupColumn("Ata", ImGuiTableColumnFlags_WidthFixed, 76.0f);
                        ImGui::TableHeadersRow();

                        for (size_t i = 0; i < m_elFinder.results.size(); ++i) {
                            const auto& el = m_elFinder.results[i];
                            const bool isAssignedEl =
                                (m_offsets.entityListBase != 0 &&
                                 m_offsets.entityListBase == el.moduleRva &&
                                 m_offsets.entityListChain == el.chainOffsets);
                            ImGui::PushID(51000 + static_cast<int>(i));
                            ImGui::TableNextRow();
                            ImGui::TableSetColumnIndex(0);
                            ImGui::TextColored(
                                el.containsPlayer ? ImVec4(0.32f, 0.95f, 0.50f, 1.0f) : ImVec4(0.85f, 0.85f, 0.85f, 1.0f),
                                "0x%llX",
                                static_cast<unsigned long long>(el.moduleRva));
                            ImGui::TableSetColumnIndex(1);
                            const std::string cStr = Metin2::FormatPointerChain(el.chainOffsets);
                            ImGui::TextUnformatted(cStr.empty() ? "(Doğrudan)" : cStr.c_str());
                            ImGui::TableSetColumnIndex(2);
                            ImGui::Text("%d %s", el.validEntityCount, el.containsPlayer ? "(+LP)" : "");
                            ImGui::TableSetColumnIndex(3);
                            if (isAssignedEl) {
                                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.58f, 0.28f, 1.0f));
                                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.68f, 0.34f, 1.0f));
                            }
                            if (ImGui::SmallButton(isAssignedEl ? "Atandı *" : "EL Ata")) {
                                m_offsets.entityListBase = el.moduleRva;
                                m_offsets.entityListModule.clear();
                                m_offsets.entityListChain = el.chainOffsets;
                                SyncOffsetBuffersFromConfig();
                                AddLog("EntityListBase atandı: " + Metin2::FormatHex(el.moduleRva));
                            }
                            if (isAssignedEl) {
                                ImGui::PopStyleColor(2);
                            }
                            ImGui::PopID();
                        }
                        ImGui::EndTable();
                    }
                }

                ImGui::Spacing();
                if (m_offsets.entityListBase != 0) {
                    ImGui::TextColored(ImVec4(0.32f, 0.95f, 0.50f, 1.0f),
                                       "EntityList Bağlı (0x%llX) | Algılanan Yakın Varlık: %zu",
                                       static_cast<unsigned long long>(m_offsets.entityListBase),
                                       m_telemetry.nearbyEntities.size());
                }

                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.55f, 0.28f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.22f, 0.68f, 0.36f, 1.0f));
                if (ImGui::Button("Tüm Doğrulanmış Ofsetleri Kaydet (offsets.ini + Profil)##S4Save", ImVec2(-1.0f, 0.0f))) {
                    const bool savedIni = SaveOffsetsToFile(m_offsetsFilePath);
                    const bool savedProf = SaveClientProfile(memory);
                    if (savedIni && savedProf) {
                        m_offsetStatusMessage = "offsets.ini ve İstemci Profili (" + m_detectedFingerprintId + ") kaydedildi.";
                        m_offsetStatusIsError = false;
                    } else if (savedIni && m_detectedFingerprintId.empty()) {
                        m_offsetStatusMessage = "offsets.ini kaydedildi (Oyun bağlı olmadığı için profil atlandı).";
                        m_offsetStatusIsError = false;
                    }
                }
                ImGui::PopStyleColor(2);
                if (!m_offsetStatusMessage.empty()) {
                    ImGui::TextColored(
                        m_offsetStatusIsError ? ImVec4(0.95f, 0.35f, 0.30f, 1.0f) : ImVec4(0.32f, 0.95f, 0.50f, 1.0f),
                        "%s",
                        m_offsetStatusMessage.c_str());
                }
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
        }
    }
    ImGui::EndChild();
}
void GameAutomationEngine::RenderScannerAdvancedSubTab(const MemoryManager& memory) {
    // 1. Deger Tarayici
    ImGui::Text("Değer Tarama (Bilinmeyen Değer + 2M Sonuç)");
    const char* typeItems[] = { "UInt32 (HP/VID)", "Float32 (X/Y)", "Oto (Hepsi+2B)", "UInt16 (2B)", "Float64 (8B)", "Oto (Int32+Float32)" };
    ImGui::PushItemWidth(160.0f);
    ImGui::Combo("Tip##ScanType", &m_scanner.valueTypeIdx, typeItems, 6);
    ImGui::PopItemWidth();
    ImGui::SameLine();
    ImGui::PushItemWidth(115.0f);
    ImGui::InputText("Değer##ScanVal", m_scanner.valueInput, sizeof(m_scanner.valueInput));
    ImGui::PopItemWidth();

    if (m_scanner.valueTypeIdx == 1 || m_scanner.valueTypeIdx == 4) {
        ImGui::PushItemWidth(115.0f);
        ImGui::SliderFloat("Tolerans", &m_scanner.floatTolerance, 0.0f, 10.0f, "%.2f");
        ImGui::PopItemWidth();
        ImGui::SameLine();
    }
    ImGui::Checkbox("Yalnızca Yazılabilir", &m_scanner.writableOnly);

    if (m_scanner.scanning) {
        float progress = 0.0f;
        if (m_scanner.totalBytesToScan > 0 &&
            (m_scanner.phase == ScannerState::ScanPhase::ExactFirst ||
             m_scanner.phase == ScannerState::ScanPhase::UnknownCapture ||
             m_scanner.phase == ScannerState::ScanPhase::UnknownNext)) {
            progress = static_cast<float>(m_scanner.bytesScanned) / static_cast<float>(m_scanner.totalBytesToScan);
        } else if (!m_scanner.candidates.empty()) {
            progress = static_cast<float>(m_scanner.candidateIdx) / static_cast<float>(m_scanner.candidates.size());
        }
        ImGui::ProgressBar(std::clamp(progress, 0.0f, 1.0f), ImVec2(-90.0f, 0.0f));
        ImGui::SameLine();
        if (ImGui::Button("İptal", ImVec2(-1.0f, 0.0f))) {
            m_scanner.scanning = false;
            m_scanner.phase = ScannerState::ScanPhase::Idle;
            m_scanner.statusMessage = "Tarama iptal edildi.";
        }
    } else {
        if (ImGui::Button(m_scanner.hasScannedOnce ? "Yeni Tarama" : "İlk Tara")) {
            StartFirstScan(memory);
        }
        ImGui::SameLine();
        if (ImGui::Button("Bilinmeyen İlk")) {
            StartUnknownScan(memory);
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(m_scanner.candidates.empty() && !m_scanner.hasUnknownSnapshot);
        if (ImGui::Button("Sonraki")) {
            StartNextScan();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(!m_scanner.HasUndoHistory());
        if (ImGui::Button("Geri Al##Adv")) {
            RestorePreviousScan();
        }
        ImGui::EndDisabled();

        if (m_scanner.hasScannedOnce) {
            ImGui::PushItemWidth(120.0f);
            const char* cmpModes[] = { "Tam", "Değişti", "Aynı", "Arttı", "Azaldı" };
            ImGui::Combo("Karşılaştırma##ScanCmp", &m_scanner.compareModeIdx, cmpModes, 5);
            ImGui::PopItemWidth();
            ImGui::SameLine();
        }
        if (ImGui::Button("Sıfırla")) {
            ResetScan();
        }
    }

    if (!m_scanner.statusMessage.empty()) {
        const ImVec4 advStatusCol = m_scanner.lastNarrowEmpty
            ? ImVec4(1.0f, 0.72f, 0.25f, 1.0f)
            : ImVec4(0.45f, 0.85f, 0.95f, 1.0f);
        ImGui::TextColored(advStatusCol, "%s", m_scanner.statusMessage.c_str());
    }

    if (ImGui::BeginTable("ScanResultsTable", 4,
            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
            ImVec2(0.0f, 145.0f))) {
        ImGui::TableSetupColumn("Adres", ImGuiTableColumnFlags_WidthFixed, 92.0f);
        ImGui::TableSetupColumn("Değer", ImGuiTableColumnFlags_WidthFixed, 76.0f);
        ImGui::TableSetupColumn("RVA / Bölge", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("İşlem", ImGuiTableColumnFlags_WidthFixed, 145.0f);
        ImGui::TableHeadersRow();

        const size_t displayCount = std::min<size_t>(m_scanner.candidates.size(), 150);
        for (size_t i = 0; i < displayCount; ++i) {
            const auto& cand = m_scanner.candidates[i];
            ImGui::PushID(static_cast<int>(i));
            ImGui::TableNextRow();

            ImGui::TableSetColumnIndex(0);
            if (cand.isModuleStatic) {
                ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.50f, 1.0f), "0x%llX", static_cast<unsigned long long>(cand.address));
            } else {
                ImGui::Text("0x%llX", static_cast<unsigned long long>(cand.address));
            }

            ImGui::TableSetColumnIndex(1);
            const auto dispType = (m_scanner.valueTypeIdx == 2 || m_scanner.valueTypeIdx == 5)
                ? cand.detectedType
                : M2BotLogic::ComboIndexToScanValueType(m_scanner.valueTypeIdx);
            if (dispType == M2BotLogic::ScanValueType::UInt32) {
                ImGui::Text("%u", cand.rawUInt32);
            } else if (dispType == M2BotLogic::ScanValueType::UInt16) {
                ImGui::Text("%u (16)", cand.rawUInt32 & 0xFFFFu);
            } else if (dispType == M2BotLogic::ScanValueType::Float64) {
                ImGui::Text("%.2f (64)", cand.rawDouble);
            } else {
                ImGui::Text("%.2f", cand.rawFloat);
            }

            ImGui::TableSetColumnIndex(2);
            if (cand.isModuleStatic) {
                ImGui::Text("+0x%llX", static_cast<unsigned long long>(cand.moduleRva));
            } else {
                ImGui::TextDisabled("Dinamik");
            }

            ImGui::TableSetColumnIndex(3);
            if (ImGui::SmallButton("Ptr")) {
                m_wizard.selectedHpAddress = cand.address;
                m_offsets.hpValueType = M2BotLogic::ScanValueTypeToHpEncoding(dispType);
                SyncOffsetBuffersFromConfig();
                StartPointerScan(memory, cand.address, 0);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("İncele")) {
                const uint64_t aligned = (cand.address >= 0x100ULL) ? ((cand.address - 0x100ULL) & ~0xFULL) : (cand.address & ~0xFULL);
                m_inspector.baseAddress = aligned;
                CopyStringToBuffer(Metin2::FormatHex(aligned), m_inspector.baseAddressInput, sizeof(m_inspector.baseAddressInput));
                RefreshStructInspector(memory, GetTickCount64(), true);
            }
            if (cand.isModuleStatic) {
                ImGui::SameLine();
                if (ImGui::SmallButton("LP")) {
                    m_offsets.localPlayer = cand.moduleRva;
                    m_offsets.localPlayerModule.clear();
                    SyncOffsetBuffersFromConfig();
                }
                ImGui::SameLine();
                if (ImGui::SmallButton("TV")) {
                    m_offsets.targetVIDOffset = cand.moduleRva;
                    m_offsets.targetVIDModule.clear();
                    m_offsets.targetVIDChain.clear();
                    SyncOffsetBuffersFromConfig();
                }
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }

    ImGui::Separator();

    // 2. Bagimsiz Pointer Tarayici
    ImGui::Text("Pointer Zinciri Tarayıcı (TargetVID / LocalPlayer)");
    const char* depthItems[] = { "1 Seviye", "2 Seviye", "3 Seviye", "4 Seviye", "5 Seviye" };
    int depthIdx = std::clamp(m_ptrScanner.maxDepth - 1, 0, 4);
    ImGui::PushItemWidth(120.0f);
    ImGui::InputText("Hedef##AdvPtrAddr", m_ptrScanner.targetAddressInput, sizeof(m_ptrScanner.targetAddressInput));
    ImGui::SameLine();
    if (ImGui::Combo("Derinlik##AdvDepth", &depthIdx, depthItems, 5)) {
        m_ptrScanner.maxDepth = depthIdx + 1;
    }
    ImGui::PopItemWidth();
    ImGui::SameLine();
    ImGui::Checkbox("DLL Kökleri##AdvDll", &m_ptrScanner.includeGameDlls);

    if (!m_ptrScanner.scanning) {
        if (ImGui::Button("Pointer Tara##Adv")) {
            uint64_t addr = 0;
            if (Metin2::ParseHexUint64(m_ptrScanner.targetAddressInput, addr) && addr != 0) {
                StartPointerScan(memory, addr, 0);
            }
        }
        if (!m_scanner.candidates.empty()) {
            ImGui::SameLine();
            if (ImGui::Button("Top 16 Toplu Pointer Tara##AdvBatch")) {
                std::vector<PointerTargetSpec> batch;
                const size_t lim = std::min<size_t>(m_scanner.candidates.size(), 16);
                for (size_t bi = 0; bi < lim; ++bi) {
                    const auto& c = m_scanner.candidates[bi];
                    PointerTargetSpec sp{};
                    sp.address = c.address;
                    const auto dt = (m_scanner.valueTypeIdx == 2 || m_scanner.valueTypeIdx == 5)
                        ? c.detectedType
                        : M2BotLogic::ComboIndexToScanValueType(m_scanner.valueTypeIdx);
                    sp.valueType = M2BotLogic::ScanValueTypeToHpEncoding(dt);
                    batch.push_back(sp);
                }
                StartMultiPointerScan(memory, std::move(batch), 0);
            }
        }
    } else {
        if (ImGui::Button("İptal##AdvPtr")) {
            ResetPointerScan();
        }
    }
    if (!m_ptrScanner.statusMessage.empty()) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.45f, 0.85f, 0.95f, 1.0f), "%s", m_ptrScanner.statusMessage.c_str());
    }

    if (ImGui::BeginTable("AdvPtrResultsTable", 4,
            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
            ImVec2(0.0f, 0.0f))) {
        ImGui::TableSetupColumn("RVA", ImGuiTableColumnFlags_WidthFixed, 92.0f);
        ImGui::TableSetupColumn("Zincir", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Ofset", ImGuiTableColumnFlags_WidthFixed, 56.0f);
        ImGui::TableSetupColumn("Ata", ImGuiTableColumnFlags_WidthFixed, 154.0f);
        ImGui::TableHeadersRow();

        const size_t count = std::min<size_t>(m_ptrScanner.results.size(), 60);
        for (size_t i = 0; i < count; ++i) {
            const auto& r = m_ptrScanner.results[i];
            ImGui::PushID(60000 + static_cast<int>(i));
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            if (r.moduleName.empty()) {
                ImGui::Text("0x%llX", static_cast<unsigned long long>(r.moduleRva));
            } else {
                ImGui::Text("%s+0x%llX", r.moduleName.c_str(), static_cast<unsigned long long>(r.moduleRva));
            }
            ImGui::TableSetColumnIndex(1);
            const std::string cStr = Metin2::FormatPointerChain(r.chainOffsets);
            const bool isFullyStable = (r.verified && r.baseStable && r.valueStable);
            const char* stabTag = isFullyStable ? " [SABİT]" : (r.verified ? " [OYNAK]" : " [BOZUK]");
            ImGui::TextColored(
                isFullyStable ? ImVec4(0.32f, 0.95f, 0.50f, 1.0f)
                              : (r.verified ? ImVec4(1.0f, 0.72f, 0.25f, 1.0f) : ImVec4(0.68f, 0.68f, 0.68f, 1.0f)),
                "%s%s%s%s%s",
                cStr.empty() ? "(Doğrudan)" : cStr.c_str(),
                r.hasVtable ? " [VT]" : "",
                r.hasCoordPair ? " [+XY]" : "",
                r.hasSiblingMaxHp ? " [+Max]" : "",
                stabTag);
            ImGui::TableSetColumnIndex(2);
            ImGui::Text("+0x%llX", static_cast<unsigned long long>(r.structOffset));
            ImGui::TableSetColumnIndex(3);
            if (ImGui::SmallButton("LP")) {
                ApplyPointerChainAsLocalPlayer(memory, r);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("TV")) {
                ApplyPointerChainAsTargetVid(r);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Coord")) {
                ApplyPointerChainAsCoordBase(memory, r);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("SP")) {
                ApplyPointerChainAsManaBase(memory, r);
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
}

void GameAutomationEngine::RenderStructInspectorSubTab(const MemoryManager& memory) {
    ImGui::Text("Yapı İnceleyici (Tüm Ofsetler + Değişim Filtresi)");
    ImGui::PushItemWidth(125.0f);
    ImGui::InputText("Taban##StructBase", m_inspector.baseAddressInput, sizeof(m_inspector.baseAddressInput));
    ImGui::PopItemWidth();
    ImGui::SameLine();
    if (ImGui::Button("Oku")) {
        uint64_t parsedBase = 0;
        if (Metin2::ParseHexUint64(m_inspector.baseAddressInput, parsedBase) && parsedBase != 0) {
            m_inspector.baseAddress = parsedBase;
            RefreshStructInspector(memory, GetTickCount64(), true);
        } else {
            m_inspector.statusMessage = "Geçersiz hex adres.";
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("LP Tabanı") && m_playerBaseAddress != 0) {
        m_inspector.baseAddress = m_playerBaseAddress;
        CopyStringToBuffer(Metin2::FormatHex(m_playerBaseAddress), m_inspector.baseAddressInput, sizeof(m_inspector.baseAddressInput));
        RefreshStructInspector(memory, GetTickCount64(), true);
    }
    ImGui::SameLine();
    if (ImGui::Button("-0x100") && m_inspector.baseAddress >= 0x100ULL) {
        m_inspector.baseAddress -= 0x100ULL;
        CopyStringToBuffer(Metin2::FormatHex(m_inspector.baseAddress), m_inspector.baseAddressInput, sizeof(m_inspector.baseAddressInput));
        RefreshStructInspector(memory, GetTickCount64(), true);
    }
    ImGui::SameLine();
    if (ImGui::Button("+0x100") && m_inspector.baseAddress != 0) {
        m_inspector.baseAddress += 0x100ULL;
        CopyStringToBuffer(Metin2::FormatHex(m_inspector.baseAddress), m_inspector.baseAddressInput, sizeof(m_inspector.baseAddressInput));
        RefreshStructInspector(memory, GetTickCount64(), true);
    }

    if (ImGui::Button("Snapshot Al")) {
        CaptureStructSnapshot(memory);
    }
    ImGui::SameLine();
    ImGui::PushItemWidth(96.0f);
    const char* filterItems[] = { "Tümü", "Değişenler", "X/Y Adayı", "HP/Max Adayı", "Hız (≈1.0)", "SP/Mana Adayı" };
    if (ImGui::Combo("Filtre##StructFilter", &m_inspector.filterMode, filterItems, 6)) {
        LockStructInspectorFilter(memory, m_inspector.filterMode);
    }
    ImGui::PopItemWidth();
    ImGui::SameLine();
    ImGui::PushItemWidth(84.0f);
    const char* sizeLabels[] = { "512 B", "1024 B", "2048 B", "4096 B" };
    int sizeIdx = (m_inspector.byteCount >= 4096) ? 3 :
                  (m_inspector.byteCount >= 2048 ? 2 : (m_inspector.byteCount >= 1024 ? 1 : 0));
    if (ImGui::Combo("Boyut##StructSz", &sizeIdx, sizeLabels, 4)) {
        m_inspector.byteCount = (sizeIdx == 3) ? 4096 : (sizeIdx == 2 ? 2048 : (sizeIdx == 1 ? 1024 : 512));
        RefreshStructInspector(memory, GetTickCount64(), true);
    }
    ImGui::PopItemWidth();
    ImGui::Checkbox("Değerleri Dondur##StructFreeze", &m_inspector.freezeLiveValues);

    if (!m_inspector.statusMessage.empty()) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(ImVec4(0.45f, 0.85f, 0.95f, 1.0f), "%s", m_inspector.statusMessage.c_str());
        ImGui::PopTextWrapPos();
    }

    if (ImGui::BeginTable("StructInspectorTable", 4,
            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
            ImVec2(0.0f, 0.0f))) {
        ImGui::TableSetupColumn("+Ofset", ImGuiTableColumnFlags_WidthFixed, 54.0f);
        ImGui::TableSetupColumn("UInt32", ImGuiTableColumnFlags_WidthFixed, 78.0f);
        ImGui::TableSetupColumn("Float", ImGuiTableColumnFlags_WidthFixed, 62.0f);
        ImGui::TableSetupColumn("Hızlı Ata", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();

        auto renderInspBtn = [&](const char* label, uint64_t& targetField, uint64_t rowOff, const char* logPrefix) {
            const bool active = (targetField != 0 && targetField == rowOff);
            if (active) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.58f, 0.28f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.68f, 0.34f, 1.0f));
            }
            if (ImGui::SmallButton(label)) {
                targetField = rowOff;
                SyncOffsetBuffersFromConfig();
                AddLog(std::string(logPrefix) + " atandı: " + Metin2::FormatHex(rowOff));
            }
            if (active) {
                ImGui::PopStyleColor(2);
            }
        };

        const bool useLockedInsp = (m_inspector.filterMode != 0 && !m_inspector.frozenFilterOffsets.empty());
        for (size_t i = 0; i < m_inspector.rows.size(); ++i) {
            const auto& row = m_inspector.rows[i];
            if (useLockedInsp) {
                if (!std::binary_search(
                        m_inspector.frozenFilterOffsets.begin(),
                        m_inspector.frozenFilterOffsets.end(),
                        row.offset)) {
                    continue;
                }
            } else {
                if (m_inspector.filterMode == 1 && !row.changedFromSnapshot) continue;
                if (m_inspector.filterMode == 2 && !row.looksLikeCoordChange) continue;
                if (m_inspector.filterMode == 3 && (row.u32Value == 0 || row.u32Value > 50000000U)) continue;
                if (m_inspector.filterMode == 4 && (!std::isfinite(row.f32Value) || row.f32Value < 0.8f || row.f32Value > 2.5f)) continue;
                if (m_inspector.filterMode == 5 && (!row.hasSnapshot || !row.changedFromSnapshot || row.u32Value >= row.prevU32Value)) continue;
            }

            ImGui::PushID(10000 + static_cast<int>(i));
            ImGui::TableNextRow();

            ImGui::TableSetColumnIndex(0);
            ImGui::TextColored(
                row.changedFromSnapshot ? ImVec4(0.95f, 0.82f, 0.25f, 1.0f) : ImVec4(0.92f, 0.92f, 0.92f, 1.0f),
                "+0x%llX",
                static_cast<unsigned long long>(row.offset));

            ImGui::TableSetColumnIndex(1);
            ImGui::Text("%u", row.u32Value);

            ImGui::TableSetColumnIndex(2);
            if (std::isfinite(row.f32Value) && std::abs(row.f32Value) < 10000000.0f) {
                ImGui::Text("%.1f", row.f32Value);
            } else {
                ImGui::TextDisabled("--");
            }

            ImGui::TableSetColumnIndex(3);
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(3.0f, 4.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(3.0f, 2.0f));
            renderInspBtn("HP", m_offsets.offHP, row.offset, "OffHP");
            ImGui::SameLine();
            renderInspBtn("Max", m_offsets.offMaxHP, row.offset, "OffMaxHP");
            ImGui::SameLine();
            renderInspBtn("X", m_offsets.offPosX, row.offset, "OffPosX");
            ImGui::SameLine();
            renderInspBtn("Y", m_offsets.offPosY, row.offset, "OffPosY");
            ImGui::SameLine();
            renderInspBtn("VID", m_offsets.offVID, row.offset, "OffVID");
            ImGui::SameLine();
            if (ImGui::SmallButton("+")) {
                ImGui::OpenPopup("AssignMorePopup");
            }
            if (ImGui::BeginPopup("AssignMorePopup")) {
                if (ImGui::MenuItem("MP (OffMP)")) { m_offsets.offMP = row.offset; SyncOffsetBuffersFromConfig(); }
                if (ImGui::MenuItem("MaxMP (OffMaxMP)")) { m_offsets.offMaxMP = row.offset; SyncOffsetBuffersFromConfig(); }
                if (ImGui::MenuItem("Varlık Tipi (OffType)")) { m_offsets.offType = row.offset; SyncOffsetBuffersFromConfig(); }
                if (ImGui::MenuItem("Ölü Bayrağı (OffIsDead)")) { m_offsets.offIsDead = row.offset; SyncOffsetBuffersFromConfig(); }
                if (ImGui::MenuItem("Vuruş Hızı (OffAttackSpeed)")) { m_offsets.offAttackSpeed = row.offset; SyncOffsetBuffersFromConfig(); }
                if (ImGui::MenuItem("Wallhack (OffWallhack)")) { m_offsets.offWallhack = row.offset; SyncOffsetBuffersFromConfig(); }
                ImGui::EndPopup();
            }
            ImGui::PopStyleVar(2);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
}

void GameAutomationEngine::RenderOffsetsTab(const MemoryManager& memory,
                                            UiWindowState& windowState,
                                            UiCommands& cmds) {
    const float footerHeight = m_offsetStatusMessage.empty() ? 58.0f : 80.0f;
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
        const char* hpTypeLabels[] = { "UInt32 (4B)", "Float32 (4B)", "UInt16 (2B)", "Float64 (8B)" };
        ImGui::Combo("HP Veri Tipi", &m_editorBuffers.hpValueType, hpTypeLabels, 4);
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
