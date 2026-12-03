#pragma once
#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace Metin2 {

inline constexpr size_t kMinEntityCount = 1;
inline constexpr size_t kDefaultEntityCount = 512;
inline constexpr size_t kMaxEntityCount = 4096;

struct OffsetConfig {
    std::string processName = "metin2client.bin";

    // metin2client.bin modul tabanina gore RVA ofsetleri (opsiyonel *Module bos ise ana exe)
    uint64_t localPlayer = 0x0;
    std::string localPlayerModule;
    std::vector<uint64_t> playerChain;

    // Opsiyonel ayri koordinat/karakter yapi tabani (or. CInstanceBase ayri ise)
    uint64_t coordBase = 0x0;
    std::string coordBaseModule;
    std::vector<uint64_t> coordChain;

    // Opsiyonel ayri SP/Mana yapi tabani (or. CPythonPlayer ayri ise)
    uint64_t manaBase = 0x0;
    std::string manaBaseModule;
    std::vector<uint64_t> manaChain;

    uint64_t speedBase = 0x0;
    std::string speedBaseModule;
    std::vector<uint64_t> speedChain;

    uint64_t entityListBase = 0x0;
    std::string entityListModule;
    std::vector<uint64_t> entityListChain;
    int entityListMode = 0; // 0 = Duz Dizi (Array), 1 = MSVC std::map (RB-Tree), 2 = MSVC std::unordered_map (List)
    size_t entityListStride = 0;     // 0 = ptrSize (4B/8B), >0 = strided flat table (or. 16B)
    size_t entityListSlotOffset = 0; // yuva icindeki pointer ofseti (or. +4)
    uint64_t targetVIDOffset = 0x0;
    std::string targetVIDModule;
    std::vector<uint64_t> targetVIDChain;

    // HP / SP veri tipi (-1=HP ile ayni, 0=UInt32, 1=Float32, 2=UInt16, 3=Float64, 4=ASCII Metin)
    int hpValueType = 0;
    int mpValueType = -1;

    // Varlik (Entity) yapi ofsetleri
    uint64_t offHP = 0x0;
    uint64_t offMaxHP = 0x0;
    uint64_t offMP = 0x0;
    uint64_t offMaxMP = 0x0;
    uint64_t offVID = 0x0;
    uint64_t offPosX = 0x0;
    uint64_t offPosY = 0x0;
    uint64_t entityOffPosX = 0x0;
    uint64_t entityOffPosY = 0x0;
    uint64_t offType = 0x0;
    int64_t offName = 0;
    uint64_t offIsDead = 0x0;
    uint64_t offAttackSpeed = 0x0;
    // Vurus hizi veri tipi: 0=Float32 carpan (1.0 -> 2.0), 1=UInt32 tam sayi (100 -> 200), 2=UInt16 tam sayi
    int attackSpeedValueType = 0;
    bool attackSpeedUseLocalPlayer = false;
    uint64_t offMoveSpeed = 0x0;
    // Hareket hizi veri tipi: 0=Float32 carpan (1.0 -> 2.0), 1=UInt32 tam sayi (100 -> 200), 2=UInt16 tam sayi
    int moveSpeedValueType = 0;
    bool moveSpeedUseLocalPlayer = false;
    uint64_t offWallhack = 0x0;

    // Opsiyonel varlik tipi filtreleme (offType != 0 ve filterByType == true iken aktif)
    bool filterByType = false;
    uint32_t monsterTypeId = 0;
    uint32_t metinTypeId = 2;
    uint32_t bossTypeId = 1;
    uint32_t bossMinMaxHp = 0;

    // Wallhack acik/kapali bayt degerleri (offWallhack != 0 iken)
    uint32_t wallhackOnValue = 1;
    uint32_t wallhackOffValue = 0;

    // Tarama ust siniri
    size_t entityCount = kDefaultEntityCount;

    int EffectiveMpValueType() const noexcept {
        return (mpValueType >= 0 && mpValueType <= 4)
            ? mpValueType
            : std::clamp(hpValueType, 0, 4);
    }

    bool HasHpOffsets() const noexcept {
        return localPlayer != 0 && (offHP != 0 || hpValueType == 4);
    }

    bool HasCoordOffsets() const noexcept {
        return (coordBase != 0 || localPlayer != 0) &&
               offPosX != 0 && offPosY != 0 && offPosX != offPosY;
    }

    bool HasPlayerOffsets() const noexcept {
        return localPlayer != 0 && offHP != 0 && offMaxHP != 0 && offPosX != 0 && offPosY != 0 &&
               offPosX != offPosY;
    }

    bool HasManaOffsets() const noexcept {
        return (localPlayer != 0 && offMP != 0) ||
               (manaBase != 0 && (offMP != 0 || EffectiveMpValueType() == 4));
    }

    bool HasEntityOffsets() const noexcept {
        const uint64_t ex = EffectiveEntityOffPosX();
        const uint64_t ey = EffectiveEntityOffPosY();
        return entityListBase != 0 && (coordBase != 0 || offHP != 0) &&
               ex != 0 && ey != 0 && ex != ey;
    }

    bool HasPullOffsets() const noexcept {
        return (HasPlayerOffsets() || HasCoordOffsets()) && HasEntityOffsets();
    }

    bool HasTargetLockOffset() const noexcept {
        return targetVIDOffset != 0;
    }

    uint64_t EffectiveEntityOffPosX() const noexcept {
        return (entityOffPosX != 0) ? entityOffPosX : offPosX;
    }

    uint64_t EffectiveEntityOffPosY() const noexcept {
        return (entityOffPosY != 0) ? entityOffPosY : offPosY;
    }

    bool IsConfigured() const noexcept {
        return HasPlayerOffsets() || HasEntityOffsets();
    }
};

inline std::string TrimCopy(std::string_view sv) {
    size_t start = 0;
    while (start < sv.size() && std::isspace(static_cast<unsigned char>(sv[start]))) {
        ++start;
    }
    size_t end = sv.size();
    while (end > start && std::isspace(static_cast<unsigned char>(sv[end - 1]))) {
        --end;
    }
    return std::string(sv.substr(start, end - start));
}

inline bool ParseHexUint64(std::string_view text, uint64_t& outValue) noexcept {
    std::string trimmed = TrimCopy(text);
    if (trimmed.empty()) {
        return false;
    }

    std::string_view sv = trimmed;
    if (sv.size() >= 2 && sv[0] == '0' && (sv[1] == 'x' || sv[1] == 'X')) {
        sv.remove_prefix(2);
    }
    if (sv.empty()) {
        return false;
    }

    uint64_t parsed = 0;
    const char* begin = sv.data();
    const char* end = sv.data() + sv.size();
    auto [ptr, ec] = std::from_chars(begin, end, parsed, 16);
    if (ec != std::errc{} || ptr != end) {
        return false;
    }
    outValue = parsed;
    return true;
}

inline bool ParseDecSize(std::string_view text, size_t& outValue) noexcept {
    std::string trimmed = TrimCopy(text);
    if (trimmed.empty()) {
        return false;
    }
    uint64_t parsed = 0;
    const char* begin = trimmed.data();
    const char* end = trimmed.data() + trimmed.size();
    auto [ptr, ec] = std::from_chars(begin, end, parsed, 10);
    if (ec != std::errc{} || ptr != end) {
        return false;
    }
    outValue = static_cast<size_t>(parsed);
    return true;
}

inline std::string FormatHex(uint64_t value) {
    char buf[32]{};
    std::snprintf(buf, sizeof(buf), "0x%llX", static_cast<unsigned long long>(value));
    return std::string(buf);
}

inline bool ParsePointerChain(std::string_view text, std::vector<uint64_t>& outChain) {
    outChain.clear();
    std::string trimmed = TrimCopy(text);
    if (trimmed.empty()) {
        return true;
    }

    std::string token;
    auto flushToken = [&]() -> bool {
        std::string item = TrimCopy(token);
        token.clear();
        if (item.empty()) {
            return true;
        }
        uint64_t val = 0;
        if (!ParseHexUint64(item, val)) {
            return false;
        }
        outChain.push_back(val);
        return true;
    };

    for (char ch : trimmed) {
        if (ch == ',' || ch == ';' || std::isspace(static_cast<unsigned char>(ch))) {
            if (!flushToken()) {
                outChain.clear();
                return false;
            }
        } else {
            token.push_back(ch);
        }
    }
    if (!flushToken()) {
        outChain.clear();
        return false;
    }
    return true;
}

inline std::string FormatPointerChain(const std::vector<uint64_t>& chain) {
    std::string result;
    for (size_t i = 0; i < chain.size(); ++i) {
        if (i > 0) {
            result += ", ";
        }
        result += FormatHex(chain[i]);
    }
    return result;
}

inline std::filesystem::path PathFromUtf8(std::string_view utf8) {
    return std::filesystem::path(
        std::u8string(reinterpret_cast<const char8_t*>(utf8.data()), utf8.size()));
}

inline std::string Utf8FromPath(const std::filesystem::path& p) {
    const std::u8string u8 = p.u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

inline std::string SanitizeProfileStem(std::string_view processName) {
    // Strip any path separators
    const size_t slash = processName.find_last_of("\\/");
    std::string_view base = (slash != std::string_view::npos)
        ? processName.substr(slash + 1)
        : processName;

    // Strip extension (e.g. .bin / .exe)
    const size_t dot = base.find_last_of('.');
    if (dot != std::string_view::npos && dot > 0) {
        base = base.substr(0, dot);
    }

    std::string stem;
    stem.reserve(base.size());
    for (unsigned char ch : base) {
        if (std::isalnum(ch) || ch == '-' || ch == '_') {
            stem.push_back(static_cast<char>(std::tolower(ch)));
        } else {
            stem.push_back('_');
        }
    }
    if (stem.empty()) {
        stem = "client";
    }
    return stem;
}

inline std::string FormatFingerprintId(uint32_t timeDateStamp, uint32_t sizeOfImage) {
    char buf[32]{};
    std::snprintf(buf, sizeof(buf), "%08X_%08X", timeDateStamp, sizeOfImage);
    return std::string(buf);
}

inline std::string BuildProfileFilename(std::string_view processName,
                                        uint32_t timeDateStamp,
                                        uint32_t sizeOfImage) {
    return SanitizeProfileStem(processName) + "_" +
           FormatFingerprintId(timeDateStamp, sizeOfImage) + ".ini";
}

inline std::string BuildProfileFilePath(std::string_view baseDirUtf8,
                                        std::string_view processName,
                                        uint32_t timeDateStamp,
                                        uint32_t sizeOfImage) {
    std::filesystem::path dir = baseDirUtf8.empty()
        ? std::filesystem::path("profiles")
        : (PathFromUtf8(baseDirUtf8) / "profiles");
    dir /= PathFromUtf8(BuildProfileFilename(processName, timeDateStamp, sizeOfImage));
    return Utf8FromPath(dir);
}

inline bool SaveOffsetsIni(const std::string& filePath, const OffsetConfig& cfg) {
    const std::filesystem::path fsPath = PathFromUtf8(filePath);
    if (fsPath.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(fsPath.parent_path(), ec);
    }

    std::ofstream out(fsPath, std::ios::out | std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }

    const size_t clampedCount = std::clamp(cfg.entityCount, kMinEntityCount, kMaxEntityCount);

    out << "# M2Bot Ofset Yapilandirmasi\n"
        << "# Tum RVA ve yapi ofsetlerini hex (0x...) biciminde girin.\n\n"
        << "[Target]\n"
        << "ProcessName=" << cfg.processName << "\n\n"
        << "[Addresses]\n"
        << "LocalPlayer=" << FormatHex(cfg.localPlayer) << "\n";
    if (!cfg.localPlayerModule.empty()) {
        out << "LocalPlayerModule=" << cfg.localPlayerModule << "\n";
    }
    out << "PlayerChain=" << FormatPointerChain(cfg.playerChain) << "\n"
        << "CoordBase=" << FormatHex(cfg.coordBase) << "\n";
    if (!cfg.coordBaseModule.empty()) {
        out << "CoordBaseModule=" << cfg.coordBaseModule << "\n";
    }
    out << "CoordChain=" << FormatPointerChain(cfg.coordChain) << "\n"
        << "ManaBase=" << FormatHex(cfg.manaBase) << "\n";
    if (!cfg.manaBaseModule.empty()) {
        out << "ManaBaseModule=" << cfg.manaBaseModule << "\n";
    }
    out << "ManaChain=" << FormatPointerChain(cfg.manaChain) << "\n";
    if (cfg.speedBase != 0) {
        out << "SpeedBase=" << FormatHex(cfg.speedBase) << "\n";
        if (!cfg.speedBaseModule.empty()) {
            out << "SpeedBaseModule=" << cfg.speedBaseModule << "\n";
        }
        out << "SpeedChain=" << FormatPointerChain(cfg.speedChain) << "\n";
    }
    out << "EntityListBase=" << FormatHex(cfg.entityListBase) << "\n";
    if (!cfg.entityListModule.empty()) {
        out << "EntityListModule=" << cfg.entityListModule << "\n";
    }
    out << "EntityListChain=" << FormatPointerChain(cfg.entityListChain) << "\n"
        << "EntityListMode=" << std::clamp(cfg.entityListMode, 0, 2) << "\n";
    const size_t clampedStride = std::min<size_t>(cfg.entityListStride, 256u);
    const size_t clampedSlotOff = (clampedStride > 0)
        ? std::min<size_t>(cfg.entityListSlotOffset, std::min<size_t>(252u, clampedStride - 1u))
        : std::min<size_t>(cfg.entityListSlotOffset, 252u);
    if (clampedStride > 0) {
        out << "EntityListStride=" << clampedStride << "\n";
    }
    if (clampedSlotOff > 0) {
        out << "EntityListSlotOffset=" << clampedSlotOff << "\n";
    }
    out << "TargetVIDOffset=" << FormatHex(cfg.targetVIDOffset) << "\n";
    if (!cfg.targetVIDModule.empty()) {
        out << "TargetVIDModule=" << cfg.targetVIDModule << "\n";
    }
    out << "TargetVIDChain=" << FormatPointerChain(cfg.targetVIDChain) << "\n\n"
        << "[EntityOffsets]\n"
        << "HpValueType=" << std::clamp(cfg.hpValueType, 0, 4) << "\n";
    if (cfg.mpValueType >= 0) {
        out << "MpValueType=" << std::clamp(cfg.mpValueType, 0, 4) << "\n";
    }
    out << "OffHP=" << FormatHex(cfg.offHP) << "\n"
        << "OffMaxHP=" << FormatHex(cfg.offMaxHP) << "\n"
        << "OffMP=" << FormatHex(cfg.offMP) << "\n"
        << "OffMaxMP=" << FormatHex(cfg.offMaxMP) << "\n"
        << "OffVID=" << FormatHex(cfg.offVID) << "\n"
        << "OffPosX=" << FormatHex(cfg.offPosX) << "\n"
        << "OffPosY=" << FormatHex(cfg.offPosY) << "\n";
    if (cfg.entityOffPosX != 0) {
        out << "EntityOffPosX=" << FormatHex(cfg.entityOffPosX) << "\n";
    }
    if (cfg.entityOffPosY != 0) {
        out << "EntityOffPosY=" << FormatHex(cfg.entityOffPosY) << "\n";
    }
    out << "OffType=" << FormatHex(cfg.offType) << "\n";
    if (cfg.offName != 0) {
        if (cfg.offName < 0) {
            out << "OffName=-" << FormatHex(static_cast<uint64_t>(-cfg.offName)) << "\n";
        } else {
            out << "OffName=" << FormatHex(static_cast<uint64_t>(cfg.offName)) << "\n";
        }
    }
    out << "OffIsDead=" << FormatHex(cfg.offIsDead) << "\n"
        << "OffAttackSpeed=" << FormatHex(cfg.offAttackSpeed) << "\n";
    if (cfg.attackSpeedValueType != 0) {
        out << "AttackSpeedValueType=" << std::clamp(cfg.attackSpeedValueType, 0, 2) << "\n";
    }
    if (cfg.attackSpeedUseLocalPlayer) {
        out << "AttackSpeedUseLocalPlayer=1\n";
    }
    if (cfg.offMoveSpeed != 0) {
        out << "OffMoveSpeed=" << FormatHex(cfg.offMoveSpeed) << "\n";
    }
    if (cfg.moveSpeedValueType != 0) {
        out << "MoveSpeedValueType=" << std::clamp(cfg.moveSpeedValueType, 0, 2) << "\n";
    }
    if (cfg.moveSpeedUseLocalPlayer) {
        out << "MoveSpeedUseLocalPlayer=1\n";
    }
    out << "OffWallhack=" << FormatHex(cfg.offWallhack) << "\n\n"
        << "[Scan]\n"
        << "EntityCount=" << clampedCount << "\n"
        << "FilterByType=" << (cfg.filterByType ? 1 : 0) << "\n"
        << "MonsterTypeId=" << FormatHex(cfg.monsterTypeId) << "\n"
        << "MetinTypeId=" << FormatHex(cfg.metinTypeId) << "\n"
        << "BossTypeId=" << FormatHex(cfg.bossTypeId) << "\n"
        << "BossMinMaxHP=" << cfg.bossMinMaxHp << "\n"
        << "WallhackOnValue=" << cfg.wallhackOnValue << "\n"
        << "WallhackOffValue=" << cfg.wallhackOffValue << "\n";

    return out.good();
}

inline bool LoadOffsetsIni(const std::string& filePath, OffsetConfig& cfg, std::string* outError = nullptr) {
    std::ifstream in(PathFromUtf8(filePath), std::ios::in);
    if (!in.is_open()) {
        if (outError) *outError = "Dosya acilamadi: " + filePath;
        return false;
    }

    OffsetConfig loaded{};
    std::string line;
    int lineNo = 0;

    while (std::getline(in, line)) {
        ++lineNo;
        std::string trimmed = TrimCopy(line);
        if (trimmed.empty() || trimmed[0] == '#' || trimmed[0] == ';' || trimmed[0] == '[') {
            continue;
        }

        const size_t eqPos = trimmed.find('=');
        if (eqPos == std::string::npos) {
            continue;
        }

        std::string key = TrimCopy(std::string_view(trimmed).substr(0, eqPos));
        std::string val = TrimCopy(std::string_view(trimmed).substr(eqPos + 1));

        auto parseHexOrWarn = [&](uint64_t& dst) -> bool {
            uint64_t v = 0;
            if (!ParseHexUint64(val, v)) {
                if (outError) {
                    *outError = "Satir " + std::to_string(lineNo) + " gecersiz hex degeri (" + key + ")";
                }
                return false;
            }
            dst = v;
            return true;
        };

        if (key == "ProcessName") {
            if (!val.empty()) {
                loaded.processName = val;
            }
        } else if (key == "LocalPlayer") {
            if (!parseHexOrWarn(loaded.localPlayer)) return false;
        } else if (key == "LocalPlayerModule") {
            loaded.localPlayerModule = val;
        } else if (key == "PlayerChain") {
            if (!ParsePointerChain(val, loaded.playerChain)) {
                if (outError) *outError = "Satir " + std::to_string(lineNo) + " gecersiz PlayerChain";
                return false;
            }
        } else if (key == "CoordBase") {
            if (!parseHexOrWarn(loaded.coordBase)) return false;
        } else if (key == "CoordBaseModule") {
            loaded.coordBaseModule = val;
        } else if (key == "CoordChain") {
            if (!ParsePointerChain(val, loaded.coordChain)) {
                if (outError) *outError = "Satir " + std::to_string(lineNo) + " gecersiz CoordChain";
                return false;
            }
        } else if (key == "ManaBase") {
            if (!parseHexOrWarn(loaded.manaBase)) return false;
        } else if (key == "ManaBaseModule") {
            loaded.manaBaseModule = val;
        } else if (key == "ManaChain") {
            if (!ParsePointerChain(val, loaded.manaChain)) {
                if (outError) *outError = "Satir " + std::to_string(lineNo) + " gecersiz ManaChain";
                return false;
            }
        } else if (key == "SpeedBase") {
            if (!parseHexOrWarn(loaded.speedBase)) return false;
        } else if (key == "SpeedBaseModule") {
            loaded.speedBaseModule = val;
        } else if (key == "SpeedChain") {
            if (!ParsePointerChain(val, loaded.speedChain)) {
                if (outError) *outError = "Satir " + std::to_string(lineNo) + " gecersiz SpeedChain";
                return false;
            }
        } else if (key == "HpValueType") {
            size_t t = 0;
            if (!ParseDecSize(val, t)) {
                if (outError) *outError = "Satir " + std::to_string(lineNo) + " gecersiz HpValueType";
                return false;
            }
            loaded.hpValueType = static_cast<int>(std::min<size_t>(t, 4u));
        } else if (key == "MpValueType") {
            if (val == "-1") {
                loaded.mpValueType = -1;
            } else {
                size_t mt = 0;
                if (!ParseDecSize(val, mt)) {
                    if (outError) *outError = "Satir " + std::to_string(lineNo) + " gecersiz MpValueType";
                    return false;
                }
                loaded.mpValueType = static_cast<int>(std::min<size_t>(mt, 4u));
            }
        } else if (key == "EntityListBase") {
            if (!parseHexOrWarn(loaded.entityListBase)) return false;
        } else if (key == "EntityListModule") {
            loaded.entityListModule = val;
        } else if (key == "EntityListChain") {
            if (!ParsePointerChain(val, loaded.entityListChain)) {
                if (outError) *outError = "Satir " + std::to_string(lineNo) + " gecersiz EntityListChain";
                return false;
            }
        } else if (key == "EntityListMode") {
            size_t m = 0;
            if (!ParseDecSize(val, m)) {
                if (outError) *outError = "Satir " + std::to_string(lineNo) + " gecersiz EntityListMode";
                return false;
            }
            loaded.entityListMode = static_cast<int>(std::min<size_t>(m, 2u));
        } else if (key == "EntityListStride") {
            size_t st = 0;
            if (!ParseDecSize(val, st)) {
                if (outError) *outError = "Satir " + std::to_string(lineNo) + " gecersiz EntityListStride";
                return false;
            }
            loaded.entityListStride = std::min<size_t>(st, 256u);
        } else if (key == "EntityListSlotOffset") {
            size_t so = 0;
            if (!ParseDecSize(val, so)) {
                if (outError) *outError = "Satir " + std::to_string(lineNo) + " gecersiz EntityListSlotOffset";
                return false;
            }
            loaded.entityListSlotOffset = std::min<size_t>(so, 252u);
        } else if (key == "TargetVIDOffset") {
            if (!parseHexOrWarn(loaded.targetVIDOffset)) return false;
        } else if (key == "TargetVIDModule") {
            loaded.targetVIDModule = val;
        } else if (key == "TargetVIDChain") {
            if (!ParsePointerChain(val, loaded.targetVIDChain)) {
                if (outError) *outError = "Satir " + std::to_string(lineNo) + " gecersiz TargetVIDChain";
                return false;
            }
        } else if (key == "OffHP") {
            if (!parseHexOrWarn(loaded.offHP)) return false;
        } else if (key == "OffMaxHP") {
            if (!parseHexOrWarn(loaded.offMaxHP)) return false;
        } else if (key == "OffMP") {
            if (!parseHexOrWarn(loaded.offMP)) return false;
        } else if (key == "OffMaxMP") {
            if (!parseHexOrWarn(loaded.offMaxMP)) return false;
        } else if (key == "OffVID") {
            if (!parseHexOrWarn(loaded.offVID)) return false;
        } else if (key == "OffPosX") {
            if (!parseHexOrWarn(loaded.offPosX)) return false;
        } else if (key == "OffPosY") {
            if (!parseHexOrWarn(loaded.offPosY)) return false;
        } else if (key == "EntityOffPosX") {
            if (!parseHexOrWarn(loaded.entityOffPosX)) return false;
        } else if (key == "EntityOffPosY") {
            if (!parseHexOrWarn(loaded.entityOffPosY)) return false;
        } else if (key == "OffType") {
            if (!parseHexOrWarn(loaded.offType)) return false;
        } else if (key == "OffName") {
            const bool neg = (!val.empty() && val[0] == '-');
            uint64_t mag = 0;
            if (!ParseHexUint64(neg ? val.substr(1) : val, mag)) {
                if (outError) *outError = "Satir " + std::to_string(lineNo) + " gecersiz OffName";
                return false;
            }
            loaded.offName = neg ? -static_cast<int64_t>(mag) : static_cast<int64_t>(mag);
        } else if (key == "OffIsDead") {
            if (!parseHexOrWarn(loaded.offIsDead)) return false;
        } else if (key == "OffAttackSpeed") {
            if (!parseHexOrWarn(loaded.offAttackSpeed)) return false;
        } else if (key == "AttackSpeedValueType") {
            size_t t = 0;
            if (!ParseDecSize(val, t)) {
                if (outError) *outError = "Satir " + std::to_string(lineNo) + " gecersiz AttackSpeedValueType";
                return false;
            }
            loaded.attackSpeedValueType = static_cast<int>(std::min<size_t>(t, 2u));
        } else if (key == "AttackSpeedUseLocalPlayer") {
            loaded.attackSpeedUseLocalPlayer = (val == "1" || val == "true" || val == "TRUE" || val == "yes");
        } else if (key == "OffMoveSpeed") {
            if (!parseHexOrWarn(loaded.offMoveSpeed)) return false;
        } else if (key == "MoveSpeedValueType") {
            size_t t = 0;
            if (!ParseDecSize(val, t)) {
                if (outError) *outError = "Satir " + std::to_string(lineNo) + " gecersiz MoveSpeedValueType";
                return false;
            }
            loaded.moveSpeedValueType = static_cast<int>(std::min<size_t>(t, 2u));
        } else if (key == "MoveSpeedUseLocalPlayer") {
            loaded.moveSpeedUseLocalPlayer = (val == "1" || val == "true" || val == "TRUE" || val == "yes");
        } else if (key == "OffWallhack") {
            if (!parseHexOrWarn(loaded.offWallhack)) return false;
        } else if (key == "EntityCount") {
            size_t count = 0;
            if (!ParseDecSize(val, count)) {
                if (outError) *outError = "Satir " + std::to_string(lineNo) + " gecersiz EntityCount";
                return false;
            }
            loaded.entityCount = std::clamp(count, kMinEntityCount, kMaxEntityCount);
        } else if (key == "FilterByType") {
            loaded.filterByType = (val == "1" || val == "true" || val == "TRUE");
        } else if (key == "MonsterTypeId") {
            uint64_t v = 0;
            if (!parseHexOrWarn(v)) return false;
            loaded.monsterTypeId = static_cast<uint32_t>(v);
        } else if (key == "MetinTypeId") {
            uint64_t v = 0;
            if (!parseHexOrWarn(v)) return false;
            loaded.metinTypeId = static_cast<uint32_t>(v);
        } else if (key == "BossTypeId") {
            uint64_t v = 0;
            if (!parseHexOrWarn(v)) return false;
            loaded.bossTypeId = static_cast<uint32_t>(v);
        } else if (key == "BossMinMaxHP") {
            size_t v = 0;
            if (!ParseDecSize(val, v)) {
                if (outError) *outError = "Satir " + std::to_string(lineNo) + " gecersiz BossMinMaxHP";
                return false;
            }
            loaded.bossMinMaxHp = static_cast<uint32_t>(v);
        } else if (key == "WallhackOnValue") {
            size_t v = 0;
            if (!ParseDecSize(val, v)) {
                if (outError) *outError = "Satir " + std::to_string(lineNo) + " gecersiz WallhackOnValue";
                return false;
            }
            loaded.wallhackOnValue = static_cast<uint32_t>(v);
        } else if (key == "WallhackOffValue") {
            size_t v = 0;
            if (!ParseDecSize(val, v)) {
                if (outError) *outError = "Satir " + std::to_string(lineNo) + " gecersiz WallhackOffValue";
                return false;
            }
            loaded.wallhackOffValue = static_cast<uint32_t>(v);
        }
    }

    if (loaded.entityListStride > 0 && loaded.entityListSlotOffset >= loaded.entityListStride) {
        loaded.entityListSlotOffset = 0;
    }

    cfg = std::move(loaded);
    return true;
}

} // namespace Metin2
