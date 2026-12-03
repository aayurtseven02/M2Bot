#ifndef GMB_CONFIG_H
#define GMB_CONFIG_H

#include <cstdint>
#include <string>
#include <vector>

#include "../dll/mapping/raw_structs.h"
#include "../dll/transport/shared_snapshot.h"

namespace gmb {

struct ModuleConfig {
    std::string name = "metin2client.bin";
    std::uint32_t base_rva = 0;
    std::string pattern;
    std::uint32_t pattern_offset = 0;
    std::uint32_t dereference_pattern = 0;
};

struct PointerChainConfig {
    std::string name = "primary";
    std::uint32_t enabled = 0;
    std::uint32_t base_rva = 0;
    std::vector<std::uint32_t> offsets;
};

struct BridgeConfig {
    ModuleConfig module{};
    PointerChainConfig primary{};
    PointerChainConfig fallback{};
    CreatureOffsets creature{};
    ValidationRules validation{};
    RuntimeSettings runtime{};
    std::string log_path = "GameMemoryBridge.log";
};

BridgeConfig DefaultConfig();
bool ParseU32(const std::string& text, std::uint32_t& value);
bool LoadConfigFromFile(const std::string& path, BridgeConfig& config, std::string& error);
bool LoadValidationRulesFromFile(const std::string& path, ValidationRules& rules, std::string& error);
bool SaveConfigToFile(const std::string& path, const BridgeConfig& config, std::string& error);

} // namespace gmb

#endif