#ifndef GMB_ADAPTER_LAYER_H
#define GMB_ADAPTER_LAYER_H

#include <cstddef>
#include <cstdint>
#include <string>

#include "raw_structs.h"

namespace gmb {

class AdapterLayer {
public:
    CreatureSnapshot Adapt(const RawCreature& raw, std::uint64_t sample_id,
                           std::uint64_t timestamp_ms) const;
    static std::string SanitizeName(const char* raw, std::size_t capacity);
};

} // namespace gmb

#endif