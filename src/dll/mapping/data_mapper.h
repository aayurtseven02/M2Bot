#ifndef GMB_DATA_MAPPER_H
#define GMB_DATA_MAPPER_H

#include <cstdint>
#include <string>

#include "../memory/memory_reader.h"
#include "raw_structs.h"

namespace gmb {

class DataMapper {
public:
    bool ReadCreature(MemoryReader& reader, const CreatureOffsets& offsets,
                      std::uintptr_t final_address, RawCreature& output,
                      std::string& error) const;

    static bool ReadInt32Value(MemoryReader& reader, std::uintptr_t address,
                               ValueType type, std::int32_t& output);
    static bool ReadFloatValue(MemoryReader& reader, std::uintptr_t address,
                               ValueType type, float& output);
    static bool ReadAsciiValue(MemoryReader& reader, std::uintptr_t address,
                               std::int32_t& current, std::int32_t& maximum,
                               std::string& error);
};

} // namespace gmb

#endif