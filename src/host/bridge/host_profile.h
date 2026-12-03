#ifndef GMB_HOST_PROFILE_H
#define GMB_HOST_PROFILE_H

#include <cstdint>
#include <string>
#include <vector>

#include "../../dll/mapping/raw_structs.h"

namespace gmb::host {

struct PointerSpec {
    bool enabled = false;
    std::uint32_t base_rva = 0;
    std::vector<std::uint32_t> offsets;
};

struct IdentitySpec {
    bool has_name = false;
    std::uint32_t name_offset = 0;
    std::uint32_t name_capacity = 32;
    bool has_level = false;
    std::uint32_t level_offset = 0;
    bool has_job = false;
    std::uint32_t job_offset = 0;
};

struct SpeedSpec {
    bool configured = false;
    PointerSpec chain{};
    std::uint32_t value_offset = 0;
    ValueType value_type = ValueType::Float32;
    float normal_value = 1.0F;
};

struct WallhackSpec {
    bool configured = false;
    PointerSpec chain{};
    std::uint32_t value_offset = 0;
    std::uint32_t on_value = 1;
    std::uint32_t off_value = 0;
};

struct EntityListSpec {
    bool enabled = false;
    PointerSpec list_chain{};
    std::uint32_t count = 256;
    std::uint32_t stride = 4;
    std::uint32_t slot_offset = 0;
    std::uint32_t vid_offset = 0;
    std::uint32_t type_offset = 0;
    std::uint32_t name_offset = 0;
    std::uint32_t name_capacity = 24;
    std::uint32_t hp_offset = 0;
    std::uint32_t max_hp_offset = 0;
    std::uint32_t x_offset = 0;
    std::uint32_t y_offset = 0;
    std::uint32_t monster_type = 0;
    std::uint32_t metin_type = 2;
    std::uint32_t boss_type = 1;
    std::uint32_t npc_type = 3;
    std::uint32_t player_type = 6;
};

struct HostMemoryProfile {
    std::string process_name = "metin2client.bin";

    PointerSpec hp_chain{};
    std::uint32_t hp_offset = 0x55;
    std::uint32_t hp_max_offset = 0x04;
    ValueType hp_type = ValueType::Ascii;
    std::uint32_t hp_ascii_capacity = 64;

    PointerSpec sp_chain{};
    std::uint32_t sp_offset = 0x98;
    std::uint32_t sp_max_offset = 0x0C;
    ValueType sp_type = ValueType::Ascii;
    std::uint32_t sp_ascii_capacity = 64;
    bool sp_dynamic_scan = true;
    std::string sp_aob;
    std::uint32_t sp_aob_offset = 0;
    bool sp_aob_relative = false;

    PointerSpec position_chain{};
    std::uint32_t position_x_offset = 0x5CC;
    std::uint32_t position_y_offset = 0x5D0;
    std::uint32_t position_z_offset = 0;
    bool position_writable = true;

    IdentitySpec identity{};
    SpeedSpec movement_speed{};
    SpeedSpec attack_speed{};
    WallhackSpec wallhack{};
    WallhackSpec no_knockback{};
    EntityListSpec entities{};
};

HostMemoryProfile DefaultHostProfile();
bool LoadHostProfile(const std::string& path, HostMemoryProfile& profile, std::string& error);

} // namespace gmb::host

#endif
