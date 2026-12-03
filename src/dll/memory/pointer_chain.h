#ifndef GMB_POINTER_CHAIN_H
#define GMB_POINTER_CHAIN_H

#include <cstdint>
#include <string>
#include <vector>

#include "../../common/config.h"
#include "memory_reader.h"

namespace gmb {

struct PointerStep {
    std::uintptr_t pointer_address = 0;
    std::uintptr_t pointer_value = 0;
    std::uintptr_t next_address = 0;
    std::uint32_t offset = 0;
};

struct PointerChainResult {
    std::uintptr_t base_address = 0;
    std::uintptr_t final_address = 0;
    std::vector<PointerStep> steps;
};

class PointerChainResolver {
public:
    bool Resolve(const PointerChainConfig& definition, std::uintptr_t module_base,
                 MemoryReader& reader, PointerChainResult& result,
                 std::string& error) const;

    static bool ComputeAddress(std::uintptr_t base, std::uint32_t offset,
                               std::uintptr_t& result);
};

} // namespace gmb

#endif