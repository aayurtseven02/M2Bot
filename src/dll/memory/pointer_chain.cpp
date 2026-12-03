#include "pointer_chain.h"

#include <cstdint>
#include <string>
#include <vector>

namespace gmb {

bool PointerChainResolver::ComputeAddress(std::uintptr_t base, std::uint32_t offset,
                                          std::uintptr_t& result) {
    return MemoryReader::AddOffset(base, offset, result);
}

bool PointerChainResolver::Resolve(const PointerChainConfig& definition,
                                   std::uintptr_t module_base,
                                   MemoryReader& reader,
                                   PointerChainResult& result,
                                   std::string& error) const {
    result = PointerChainResult{};
    if (definition.enabled == 0) {
        error = "Pointer zinciri yapilandirilmamis";
        return false;
    }
    if (module_base == 0) {
        error = "Modul base adresi sifir";
        return false;
    }

    std::uintptr_t cursor = 0;
    if (!ComputeAddress(module_base, definition.base_rva, cursor) || cursor == 0) {
        error = "Base RVA adres toplami x86 sinirini asti";
        return false;
    }
    result.base_address = cursor;

    if (definition.offsets.empty()) {
        if (!reader.IsReadable(cursor, 1)) {
            error = "Zincir son adresi okunabilir bir sayfada degil";
            return false;
        }
        result.final_address = cursor;
        return true;
    }

    for (std::size_t i = 0; i < definition.offsets.size(); ++i) {
        PointerStep step{};
        step.offset = definition.offsets[i];
        step.pointer_address = cursor;

        if (!reader.IsReadable(cursor, sizeof(std::uint32_t))) {
            error = "Pointer adresi okunabilir dort bayt icermiyor, adim=" + std::to_string(i);
            return false;
        }
        if (!reader.ReadPointer(cursor, step.pointer_value)) {
            error = "Pointer dereference basarisiz veya sifir, adim=" + std::to_string(i);
            return false;
        }
        if (!ComputeAddress(step.pointer_value, step.offset, step.next_address) ||
            step.next_address == 0) {
            error = "Pointer + offset tasmasi, adim=" + std::to_string(i);
            return false;
        }
        if (!reader.IsReadable(step.next_address, 1)) {
            error = "Pointer hedef sayfasi okunabilir degil, adim=" + std::to_string(i);
            return false;
        }

        result.steps.push_back(step);
        cursor = step.next_address;
    }

    result.final_address = cursor;
    return true;
}

} // namespace gmb