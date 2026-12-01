#pragma once
#include "Bot.h"
#include "imgui/imgui.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

namespace M2BotInternal {

inline constexpr uint64_t kKeyHoldDurationMs = 30;
inline constexpr size_t kMaxLogEntries = 1500;
inline constexpr uint64_t kFrameBudgetMs = 12;

inline const char* ScanValueTypeLabel(M2BotLogic::ScanValueType t) noexcept {
    switch (t) {
    case M2BotLogic::ScanValueType::UInt32: return "UInt32";
    case M2BotLogic::ScanValueType::Float32: return "Float32";
    case M2BotLogic::ScanValueType::UInt16: return "UInt16";
    case M2BotLogic::ScanValueType::Float64: return "Float64";
    case M2BotLogic::ScanValueType::AsciiText: return "ASCII";
    case M2BotLogic::ScanValueType::AutoIntAndFloat: return "Oto(Int32+Float32)";
    case M2BotLogic::ScanValueType::AutoAll:
    default: return "Oto(Hepsi+2B)";
    }
}

inline const char* CompareModeLabel(M2BotLogic::ScanCompareMode m) noexcept {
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

inline std::string FormatCandidateBrief(const M2BotLogic::ScanCandidate& c) {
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
    } else if (c.detectedType == M2BotLogic::ScanValueType::AsciiText) {
        std::snprintf(buf, sizeof(buf), "0x%llX[ASCII,%s] \"%u\"",
                      static_cast<unsigned long long>(c.address),
                      c.isModuleStatic ? "Mod" : "Heap",
                      c.rawUInt32);
    } else {
        std::snprintf(buf, sizeof(buf), "0x%llX[U32,%s] val=%u (0x%08X)",
                      static_cast<unsigned long long>(c.address),
                      c.isModuleStatic ? "Mod" : "Heap",
                      c.rawUInt32, c.rawUInt32);
    }
    return std::string(buf);
}

inline bool ReadHpBytesFromMemory(const MemoryManager& memory,
                                  uint64_t address,
                                  int hpValueType,
                                  uint8_t* outBuf16,
                                  size_t& outLen) noexcept {
    if (!outBuf16) {
        outLen = 0;
        return false;
    }
    std::memset(outBuf16, 0, 16);
    const size_t want = M2BotLogic::HpEncodingByteSize(hpValueType);
    if (memory.ReadBytes(address, outBuf16, want)) {
        outLen = want;
        return true;
    }
    if (hpValueType == 4) {
        if (memory.ReadBytes(address, outBuf16, 8u)) {
            outLen = 8u;
            return true;
        }
        if (memory.ReadBytes(address, outBuf16, 4u)) {
            outLen = 4u;
            return true;
        }
    }
    outLen = 0;
    return false;
}

inline std::string SummarizeCandidatesBrief(const std::vector<M2BotLogic::ScanCandidate>& cands, size_t maxSamples = 5) {
    size_t cU32 = 0, cF32 = 0, cF64 = 0, cU16 = 0, cAsc = 0, cStat = 0;
    for (const auto& c : cands) {
        if (c.isModuleStatic) ++cStat;
        switch (c.detectedType) {
        case M2BotLogic::ScanValueType::Float32: ++cF32; break;
        case M2BotLogic::ScanValueType::Float64: ++cF64; break;
        case M2BotLogic::ScanValueType::UInt16: ++cU16; break;
        case M2BotLogic::ScanValueType::AsciiText: ++cAsc; break;
        default: ++cU32; break;
        }
    }
    std::ostringstream oss;
    oss << "TipDagilim(U32=" << cU32 << ", F32=" << cF32 << ", F64=" << cF64
        << ", U16=" << cU16 << ", ASC=" << cAsc
        << " | Statik=" << cStat << ", Heap=" << (cands.size() - cStat) << ")";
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

inline constexpr KeyOption kSlotKeyOptions[] = {
    { "1", '1' },
    { "2", '2' },
    { "3", '3' },
    { "4", '4' },
    { "F1", VK_F1 },
    { "F2", VK_F2 },
    { "F3", VK_F3 },
    { "F4", VK_F4 },
};

inline constexpr KeyOption kAttackKeyOptions[] = {
    { "Space", VK_SPACE },
    { "F1", VK_F1 },
    { "F2", VK_F2 },
    { "F3", VK_F3 },
    { "F4", VK_F4 },
};

inline constexpr KeyOption kPickupKeyOptions[] = {
    { "Z", 'Z' },
    { "E", 'E' },
    { "X", 'X' },
    { "\" (OEM_3)", VK_OEM_3 },
};

inline constexpr KeyOption kRespawnKeyOptions[] = {
    { "Enter", VK_RETURN },
    { "Space", VK_SPACE },
    { "1", '1' },
    { "Esc", VK_ESCAPE },
};

template <size_t N>
inline uint16_t GetOptionVk(const KeyOption (&options)[N], int index) noexcept {
    if (index < 0 || static_cast<size_t>(index) >= N) {
        return options[0].vk;
    }
    return options[index].vk;
}

template <size_t N>
inline void RenderKeyCombo(const char* label, const KeyOption (&options)[N], int& index) {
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

inline void CopyStringToBuffer(const std::string& src, char* dst, size_t dstSize) {
    if (!dst || dstSize == 0) {
        return;
    }
    std::snprintf(dst, dstSize, "%s", src.c_str());
}

inline const char* CategoryLabel(M2BotLogic::EntityCategory cat) noexcept {
    switch (cat) {
    case M2BotLogic::EntityCategory::Metin: return "Metin";
    case M2BotLogic::EntityCategory::Boss:  return "Boss";
    case M2BotLogic::EntityCategory::Monster:
    default: return "Canavar";
    }
}

} // namespace M2BotInternal
