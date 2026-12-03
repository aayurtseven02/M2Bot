#ifndef GMB_RAW_STRUCTS_H
#define GMB_RAW_STRUCTS_H

#include <cstdint>
#include <type_traits>

#include "../transport/shared_snapshot.h"

namespace gmb {

enum class ValueType : std::uint32_t {
    Int32 = 0,
    UInt32 = 1,
    Float32 = 2,
    Ascii = 3
};

// Tum alanlar config/offsets_default.json icinden okunur. Buradaki degerler
// yalnizca guvenli varsayilandir; canli surece ait adres veya RVA icermez.
struct CreatureOffsets {
    std::uint32_t hp = 0x00;
    std::uint32_t max_hp = 0x04;
    std::uint32_t sp = 0x08;
    std::uint32_t max_sp = 0x0C;
    std::uint32_t position_x = 0x10;
    std::uint32_t position_y = 0x14;
    std::uint32_t position_z = 0x18;
    std::uint32_t name = 0x20;
    std::uint32_t name_capacity = 32;
    ValueType hp_type = ValueType::Int32;
    ValueType sp_type = ValueType::Int32;
    ValueType position_type = ValueType::Float32;
    std::uint32_t has_sp = 1;
    std::uint32_t has_position = 1;
    std::uint32_t has_name = 1;
};

struct RawCreature {
    std::int32_t hp = 0;
    std::int32_t max_hp = 0;
    std::int32_t sp = 0;
    std::int32_t max_sp = 0;
    float x = 0.0F;
    float y = 0.0F;
    float z = 0.0F;
    char name[kMaxNameLength] = {};
};

static_assert(sizeof(CreatureOffsets) == 60, "CreatureOffsets beklenmeyen ABI boyutuna sahip");
static_assert(std::is_standard_layout<CreatureOffsets>::value, "CreatureOffsets standart yerlesim olmalidir");
static_assert(std::is_trivially_copyable<RawCreature>::value, "RawCreature kopyalanabilir olmalidir");

} // namespace gmb

#endif