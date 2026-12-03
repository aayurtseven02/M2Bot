#ifndef GMB_PATTERN_SCANNER_H
#define GMB_PATTERN_SCANNER_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "memory_reader.h"
#include "module_resolver.h"

namespace gmb {

struct CompiledPattern {
    std::vector<std::uint8_t> bytes;
    std::vector<bool> wildcards;
};

class PatternScanner {
public:
    static bool Compile(const std::string& text, CompiledPattern& pattern, std::string& error);
    bool FindInModule(MemoryReader& reader, const ModuleInfo& module,
                      const CompiledPattern& pattern,
                      std::uintptr_t& match, std::string& error) const;

private:
    static bool MatchAt(const std::vector<std::uint8_t>& buffer, std::size_t offset,
                        const CompiledPattern& pattern);
};

} // namespace gmb

#endif