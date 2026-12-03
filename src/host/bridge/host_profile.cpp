#include "host_profile.h"

#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "../../common/config.h"
#include "../../common/json.h"
#include "../../common/string_utils.h"

namespace gmb::host {
namespace {

using json::JsonValue;

const JsonValue* Find(const JsonValue& object, const char* key) {
    return object.IsObject() ? object.Find(key) : nullptr;
}

bool ReadU32(const JsonValue& object, const char* key, std::uint32_t& destination) {
    const JsonValue* value = Find(object, key);
    if (value == nullptr) return true;
    if (value->IsString()) return ParseU32(value->AsString(), destination);
    if (value->IsNumber()) {
        const double number = value->AsNumber();
        if (number < 0.0 || number > 4294967295.0) return false;
        destination = static_cast<std::uint32_t>(number);
        return true;
    }
    return false;
}

bool ReadBool(const JsonValue& object, const char* key, bool& destination) {
    const JsonValue* value = Find(object, key);
    if (value == nullptr) return true;
    if (value->IsBool()) {
        destination = value->AsBool();
        return true;
    }
    if (value->IsNumber()) {
        destination = value->AsNumber() != 0.0;
        return true;
    }
    return false;
}

bool ReadString(const JsonValue& object, const char* key, std::string& destination) {
    const JsonValue* value = Find(object, key);
    if (value == nullptr) return true;
    if (!value->IsString()) return false;
    destination = value->AsString();
    return true;
}

bool ReadValueType(const JsonValue& object, const char* key, ValueType& destination) {
    std::string text;
    if (!ReadString(object, key, text)) return false;
    for (char& ch : text) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    if (text.empty()) return true;
    if (text == "ascii") destination = ValueType::Ascii;
    else if (text == "int32") destination = ValueType::Int32;
    else if (text == "uint32") destination = ValueType::UInt32;
    else if (text == "float32" || text == "float") destination = ValueType::Float32;
    else return false;
    return true;
}

bool ReadPointer(const JsonValue& parent, const char* key, PointerSpec& pointer) {
    const JsonValue* value = Find(parent, key);
    if (value == nullptr) return true;
    if (!value->IsObject()) return false;
    if (!ReadBool(*value, "enabled", pointer.enabled) ||
        !ReadU32(*value, "base_rva", pointer.base_rva)) {
        return false;
    }
    const JsonValue* offsets = Find(*value, "offsets");
    if (offsets != nullptr) {
        if (!offsets->IsArray() || offsets->AsArray().size() > 16) return false;
        pointer.offsets.clear();
        for (const JsonValue& item : offsets->AsArray()) {
            std::uint32_t offset = 0;
            if (item.IsString()) {
                if (!ParseU32(item.AsString(), offset)) return false;
            } else if (item.IsNumber()) {
                const double number = item.AsNumber();
                if (number < 0.0 || number > 4294967295.0) return false;
                offset = static_cast<std::uint32_t>(number);
            } else {
                return false;
            }
            pointer.offsets.push_back(offset);
        }
    }
    return true;
}

bool ReadIdentity(const JsonValue& parent, IdentitySpec& identity) {
    const JsonValue* value = Find(parent, "identity");
    if (value == nullptr) return true;
    if (!value->IsObject()) return false;
    return ReadBool(*value, "has_name", identity.has_name) &&
           ReadU32(*value, "name_offset", identity.name_offset) &&
           ReadU32(*value, "name_capacity", identity.name_capacity) &&
           ReadBool(*value, "has_level", identity.has_level) &&
           ReadU32(*value, "level_offset", identity.level_offset) &&
           ReadBool(*value, "has_job", identity.has_job) &&
           ReadU32(*value, "job_offset", identity.job_offset);
}

bool ReadSpeed(const JsonValue& parent, const char* key, SpeedSpec& speed) {
    const JsonValue* value = Find(parent, key);
    if (value == nullptr) return true;
    if (!value->IsObject()) return false;
    if (!ReadBool(*value, "configured", speed.configured) ||
        !ReadPointer(*value, "chain", speed.chain) ||
        !ReadU32(*value, "value_offset", speed.value_offset) ||
        !ReadValueType(*value, "value_type", speed.value_type)) {
        return false;
    }
    const JsonValue* normal = Find(*value, "normal_value");
    if (normal != nullptr) {
        if (!normal->IsNumber()) return false;
        speed.normal_value = static_cast<float>(normal->AsNumber());
    }
    return true;
}

bool ReadWallhackValue(const JsonValue& value, WallhackSpec& wallhack) {
    if (!value.IsObject()) return false;
    return ReadBool(value, "configured", wallhack.configured) &&
           ReadPointer(value, "chain", wallhack.chain) &&
           ReadU32(value, "value_offset", wallhack.value_offset) &&
           ReadU32(value, "on_value", wallhack.on_value) &&
           ReadU32(value, "off_value", wallhack.off_value);
}

bool ReadWallhack(const JsonValue& parent, WallhackSpec& wallhack) {
    const JsonValue* value = Find(parent, "wallhack");
    if (value == nullptr) return true;
    return ReadWallhackValue(*value, wallhack);
}

bool ReadNoKnockback(const JsonValue& parent, WallhackSpec& wallhack) {
    const JsonValue* value = Find(parent, "no_knockback");
    if (value == nullptr) return true;
    return ReadWallhackValue(*value, wallhack);
}

bool ReadEntities(const JsonValue& parent, EntityListSpec& entities) {
    const JsonValue* value = Find(parent, "entities");
    if (value == nullptr) return true;
    if (!value->IsObject()) return false;
    return ReadBool(*value, "enabled", entities.enabled) &&
           ReadPointer(*value, "list_chain", entities.list_chain) &&
           ReadU32(*value, "count", entities.count) &&
           ReadU32(*value, "stride", entities.stride) &&
           ReadU32(*value, "slot_offset", entities.slot_offset) &&
           ReadU32(*value, "vid_offset", entities.vid_offset) &&
           ReadU32(*value, "type_offset", entities.type_offset) &&
           ReadU32(*value, "name_offset", entities.name_offset) &&
           ReadU32(*value, "name_capacity", entities.name_capacity) &&
           ReadU32(*value, "hp_offset", entities.hp_offset) &&
           ReadU32(*value, "max_hp_offset", entities.max_hp_offset) &&
           ReadU32(*value, "x_offset", entities.x_offset) &&
           ReadU32(*value, "y_offset", entities.y_offset) &&
           ReadU32(*value, "monster_type", entities.monster_type) &&
           ReadU32(*value, "metin_type", entities.metin_type) &&
           ReadU32(*value, "boss_type", entities.boss_type) &&
           ReadU32(*value, "npc_type", entities.npc_type) &&
           ReadU32(*value, "player_type", entities.player_type);
}

bool ReadFile(const std::string& path, std::string& content) {
    std::ifstream stream(gmb::Utf8Path(path), std::ios::binary);
    if (!stream) return false;
    content.assign(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
    return stream.good() || stream.eof();
}

} // namespace

HostMemoryProfile DefaultHostProfile() {
    HostMemoryProfile profile{};

    profile.hp_chain.enabled = true;
    profile.hp_chain.base_rva = 0x7772D4;
    profile.hp_chain.offsets = {0x730};
    profile.hp_offset = 0x55;
    profile.hp_type = ValueType::Ascii;

    profile.position_chain.enabled = true;
    profile.position_chain.base_rva = 0x2DD34C;
    profile.position_chain.offsets = {0x00000000};
    profile.position_x_offset = 0x5CC;
    profile.position_y_offset = 0x5D0;

    profile.sp_offset = 0x98;
    profile.sp_type = ValueType::Ascii;
    profile.sp_dynamic_scan = true;

    profile.entities.enabled = false;
    profile.entities.count = 0;
    return profile;
}

bool LoadHostProfile(const std::string& path, HostMemoryProfile& profile, std::string& error) {
    profile = DefaultHostProfile();

    BridgeConfig base{};
    const bool base_loaded = LoadConfigFromFile(path, base, error);
    if (!base_loaded) {
        error = "Temel config okunamadi, gomulu guvenli referanslar kullaniliyor: " + error;
    }

    std::string content;
    if (!ReadFile(path, content)) {
        return true;
    }

    JsonValue root;
    std::string json_error;
    if (!json::Parse(content, root, json_error)) {
        if (error.empty()) error = "Host JSON ayristirma hatasi: " + json_error;
        return false;
    }
    if (base_loaded) {
        if (Find(root, "module") != nullptr) {
            profile.process_name = base.module.name;
        }
        if (Find(root, "primary_chain") != nullptr) {
            profile.hp_chain.enabled = base.primary.enabled != 0;
            profile.hp_chain.base_rva = base.primary.base_rva;
            profile.hp_chain.offsets = base.primary.offsets;
        }
        if (Find(root, "fallback_chain") != nullptr) {
            profile.position_chain.enabled = base.fallback.enabled != 0;
            profile.position_chain.base_rva = base.fallback.base_rva;
            profile.position_chain.offsets = base.fallback.offsets;
        }
        if (Find(root, "creature") != nullptr) {
            profile.hp_offset = base.creature.hp;
            profile.hp_max_offset = base.creature.max_hp;
            profile.hp_type = base.creature.hp_type;
            profile.position_x_offset = base.creature.position_x;
            profile.position_y_offset = base.creature.position_y;
            profile.position_z_offset = base.creature.position_z;
            profile.sp_offset = base.creature.sp;
            profile.sp_max_offset = base.creature.max_sp;
            profile.sp_type = base.creature.sp_type;
            profile.identity.has_name = base.creature.has_name != 0;
            profile.identity.name_offset = base.creature.name;
            profile.identity.name_capacity = base.creature.name_capacity;
        }
    }

    const JsonValue* host = Find(root, "host");
    if (host == nullptr) return true;
    if (!host->IsObject()) {
        error = "'host' nesne olmalidir";
        return false;
    }

    bool valid = ReadString(*host, "process_name", profile.process_name) &&
                 ReadPointer(*host, "hp_chain", profile.hp_chain) &&
                 ReadU32(*host, "hp_offset", profile.hp_offset) &&
                 ReadU32(*host, "hp_max_offset", profile.hp_max_offset) &&
                 ReadValueType(*host, "hp_type", profile.hp_type) &&
                 ReadU32(*host, "hp_ascii_capacity", profile.hp_ascii_capacity) &&
                 ReadPointer(*host, "sp_chain", profile.sp_chain) &&
                 ReadU32(*host, "sp_offset", profile.sp_offset) &&
                 ReadU32(*host, "sp_max_offset", profile.sp_max_offset) &&
                 ReadValueType(*host, "sp_type", profile.sp_type) &&
                 ReadU32(*host, "sp_ascii_capacity", profile.sp_ascii_capacity) &&
                 ReadBool(*host, "sp_dynamic_scan", profile.sp_dynamic_scan) &&
                 ReadString(*host, "sp_aob", profile.sp_aob) &&
                 ReadU32(*host, "sp_aob_offset", profile.sp_aob_offset) &&
                 ReadBool(*host, "sp_aob_relative", profile.sp_aob_relative) &&
                 ReadPointer(*host, "position_chain", profile.position_chain) &&
                 ReadU32(*host, "position_x_offset", profile.position_x_offset) &&
                 ReadU32(*host, "position_y_offset", profile.position_y_offset) &&
                 ReadU32(*host, "position_z_offset", profile.position_z_offset) &&
                 ReadBool(*host, "position_writable", profile.position_writable) &&
                 ReadIdentity(*host, profile.identity) &&
                 ReadSpeed(*host, "movement_speed", profile.movement_speed) &&
                 ReadSpeed(*host, "attack_speed", profile.attack_speed) &&
                 ReadWallhack(*host, profile.wallhack) &&
                 ReadNoKnockback(*host, profile.no_knockback) &&
                 ReadEntities(*host, profile.entities);

    if (!valid) {
        error = "host bolumundeki alanlardan biri gecersiz";
        return false;
    }
    if (profile.hp_ascii_capacity == 0 || profile.hp_ascii_capacity > 256 ||
        profile.sp_ascii_capacity == 0 || profile.sp_ascii_capacity > 256 ||
        profile.identity.name_capacity == 0 || profile.identity.name_capacity > 63 ||
        profile.entities.name_capacity == 0 || profile.entities.name_capacity > 63 ||
        profile.entities.count > 8192 || profile.entities.stride > 4096) {
        error = "host bolumundeki kapasite/sayi sinirlari gecersiz";
        return false;
    }
    return true;
}

} // namespace gmb::host
