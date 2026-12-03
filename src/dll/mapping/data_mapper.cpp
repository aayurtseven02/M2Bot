#include "data_mapper.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>

#include "ascii_value_parser.h"

namespace gmb {
namespace {

constexpr std::size_t kAsciiReadCapacity = 32;

bool FieldAddress(std::uintptr_t base, std::uint32_t offset, std::size_t size,
                  std::uintptr_t& address) {
    if (!MemoryReader::AddOffset(base, offset, address) || address == 0) {
        return false;
    }
    if (size > std::numeric_limits<std::uintptr_t>::max() - address) {
        return false;
    }
    return true;
}

bool ReadNameBytes(MemoryReader& reader, std::uintptr_t address, std::size_t capacity,
                   char (&output)[kMaxNameLength]) {
    std::array<unsigned char, kMaxNameLength> buffer{};
    const std::size_t read_size = std::min<std::size_t>(capacity, kMaxNameLength - 1);
    if (!reader.ReadBytes(address, buffer.data(), read_size)) {
        return false;
    }
    std::size_t length = 0;
    while (length < read_size && buffer[length] != 0) {
        output[length] = static_cast<char>(buffer[length]);
        ++length;
    }
    output[length] = '\0';
    return true;
}

} // namespace

bool DataMapper::ReadInt32Value(MemoryReader& reader, std::uintptr_t address,
                                ValueType type, std::int32_t& output) {
    switch (type) {
    case ValueType::Int32: {
        std::int32_t value = 0;
        if (!reader.Read(address, value)) return false;
        output = value;
        return true;
    }
    case ValueType::UInt32: {
        std::uint32_t value = 0;
        if (!reader.Read(address, value) || value > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max())) {
            return false;
        }
        output = static_cast<std::int32_t>(value);
        return true;
    }
    case ValueType::Float32: {
        float value = 0.0F;
        if (!reader.Read(address, value) || !std::isfinite(value) ||
            value < -2147483648.0F || value >= 2147483648.0F) {
            return false;
        }
        output = static_cast<std::int32_t>(value);
        return true;
    }
    case ValueType::Ascii: {
        std::int32_t maximum = 0;
        std::string error;
        return ReadAsciiValue(reader, address, output, maximum, error);
    }
    default:
        return false;
    }
}

bool DataMapper::ReadFloatValue(MemoryReader& reader, std::uintptr_t address,
                                ValueType type, float& output) {
    switch (type) {
    case ValueType::Int32: {
        std::int32_t value = 0;
        if (!reader.Read(address, value)) return false;
        output = static_cast<float>(value);
        return true;
    }
    case ValueType::UInt32: {
        std::uint32_t value = 0;
        if (!reader.Read(address, value)) return false;
        output = static_cast<float>(value);
        return true;
    }
    case ValueType::Float32: {
        float value = 0.0F;
        if (!reader.Read(address, value) || !std::isfinite(value)) return false;
        output = value;
        return true;
    }
    default:
        return false;
    }
}

bool DataMapper::ReadAsciiValue(MemoryReader& reader, std::uintptr_t address,
                                std::int32_t& current, std::int32_t& maximum,
                                std::string& error) {
    if (address == 0) {
        error = "ASCII deger adresi sifir";
        return false;
    }

    char buffer[kAsciiReadCapacity] = {};
    std::size_t length = 0;
    bool terminated = false;

    // Her bayt MemoryReader tarafindan ayri ayri VirtualQueryEx ve tam-boyut
    // ReadProcessMemory dogrulamasindan gecer. Boylece okunamayan bir sayfaya
    // veya 32 bayt sinirinin disina asla tasma yapilmaz.
    for (; length < kAsciiReadCapacity; ++length) {
        std::uintptr_t cursor = 0;
        if (!MemoryReader::AddOffset(address, static_cast<std::uint32_t>(length), cursor)) {
            error = "ASCII deger adresi x86 sinirini asti";
            return false;
        }

        unsigned char byte = 0;
        if (!reader.Read(cursor, byte)) {
            error = "ASCII deger bellekten okunamadi";
            return false;
        }
        if (byte == 0) {
            terminated = true;
            break;
        }
        if (byte < 0x20 || byte > 0x7E) {
            error = "ASCII deger gecersiz/okunamayan karakter iceriyor";
            return false;
        }
        buffer[length] = static_cast<char>(byte);
    }

    if (!terminated) {
        error = "ASCII deger 32 bayt icinde NUL ile sonlanmiyor";
        return false;
    }

    AsciiValue parsed{};
    if (!ParseAsciiValue(buffer, length, parsed)) {
        error = "ASCII deger sayiya cevrilemedi";
        return false;
    }

    current = parsed.value;
    maximum = parsed.maximum;
    return true;
}

bool DataMapper::ReadCreature(MemoryReader& reader, const CreatureOffsets& offsets,
                              std::uintptr_t final_address, RawCreature& output,
                              std::string& error) const {
    output = RawCreature{};
    if (final_address == 0) {
        error = "Final adres sifir";
        return false;
    }

    std::uintptr_t address = 0;
    if (offsets.hp_type == ValueType::Ascii) {
        // ASCII kipinde max_hp ayni metindeki '/' sonrasindan gelir;
        // CreatureOffsets::max_hp bu kipte kullanilmaz.
        if (!FieldAddress(final_address, offsets.hp, 1, address)) {
            error = "ASCII HP adresi gecersiz";
            return false;
        }
        if (!ReadAsciiValue(reader, address, output.hp, output.max_hp, error)) {
            return false;
        }
    } else {
        if (!FieldAddress(final_address, offsets.hp, sizeof(std::int32_t), address) ||
            !ReadInt32Value(reader, address, offsets.hp_type, output.hp)) {
            error = "HP alani okunamadi";
            return false;
        }
        if (!FieldAddress(final_address, offsets.max_hp, sizeof(std::int32_t), address) ||
            !ReadInt32Value(reader, address, offsets.hp_type, output.max_hp)) {
            error = "MaxHP alani okunamadi";
            return false;
        }
    }

    if (offsets.has_sp != 0) {
        if (offsets.sp_type == ValueType::Ascii) {
            // ASCII kipinde max_sp ayni metindeki '/' sonrasindan gelir;
            // CreatureOffsets::max_sp bu kipte kullanilmaz.
            if (!FieldAddress(final_address, offsets.sp, 1, address)) {
                error = "ASCII SP adresi gecersiz";
                return false;
            }
            if (!ReadAsciiValue(reader, address, output.sp, output.max_sp, error)) {
                return false;
            }
        } else {
            if (!FieldAddress(final_address, offsets.sp, sizeof(std::int32_t), address) ||
                !ReadInt32Value(reader, address, offsets.sp_type, output.sp) ||
                !FieldAddress(final_address, offsets.max_sp, sizeof(std::int32_t), address) ||
                !ReadInt32Value(reader, address, offsets.sp_type, output.max_sp)) {
                error = "SP alanlari okunamadi";
                return false;
            }
        }
    }

    if (offsets.has_position != 0) {
        if (!FieldAddress(final_address, offsets.position_x, sizeof(float), address) ||
            !ReadFloatValue(reader, address, offsets.position_type, output.x) ||
            !FieldAddress(final_address, offsets.position_y, sizeof(float), address) ||
            !ReadFloatValue(reader, address, offsets.position_type, output.y) ||
            !FieldAddress(final_address, offsets.position_z, sizeof(float), address) ||
            !ReadFloatValue(reader, address, offsets.position_type, output.z)) {
            error = "Konum alanlari okunamadi";
            return false;
        }
    }

    if (offsets.has_name != 0) {
        if (offsets.name_capacity == 0 || offsets.name_capacity > kMaxNameLength - 1 ||
            !FieldAddress(final_address, offsets.name, offsets.name_capacity, address) ||
            !ReadNameBytes(reader, address, offsets.name_capacity, output.name)) {
            error = "Isim alani okunamadi";
            return false;
        }
    }
    return true;
}

} // namespace gmb