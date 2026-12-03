#include "profile_store.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <vector>

#include "common/json.h"
#include "common/string_utils.h"

namespace gmb::host {
namespace {

using json::JsonValue;

JsonValue Bool(bool value) {
    return JsonValue::Boolean(value);
}

JsonValue Number(double value) {
    return JsonValue::Number(value);
}

JsonValue String(const std::string& value) {
    return JsonValue::String(value);
}

bool ReadBool(const JsonValue& object, const char* key, bool& destination) {
    const JsonValue* value = object.Find(key);
    if (value == nullptr) return true;
    if (value->IsBool()) destination = value->AsBool();
    else if (value->IsNumber()) destination = value->AsNumber() != 0.0;
    else return false;
    return true;
}

bool ReadInt(const JsonValue& object, const char* key, int& destination) {
    const JsonValue* value = object.Find(key);
    if (value == nullptr) return true;
    if (!value->IsNumber()) return false;
    const double number = value->AsNumber();
    if (number < -2147483648.0 || number > 2147483647.0) return false;
    destination = static_cast<int>(number);
    return true;
}

bool ReadFloat(const JsonValue& object, const char* key, float& destination) {
    const JsonValue* value = object.Find(key);
    if (value == nullptr) return true;
    if (!value->IsNumber()) return false;
    destination = static_cast<float>(value->AsNumber());
    return true;
}

bool ReadText(const JsonValue& object, const char* key, std::string& destination) {
    const JsonValue* value = object.Find(key);
    if (value == nullptr) return true;
    if (!value->IsString()) return false;
    destination = value->AsString();
    return true;
}

JsonValue SaveSettings(const AutomationSettings& s) {
    JsonValue root = JsonValue::ObjectValue();
    root.Set("background_input", Bool(s.background_input));
    root.Set("auto_connect", Bool(s.auto_connect));
    root.Set("always_on_top", Bool(s.always_on_top));
    root.Set("compact_mode", Bool(s.compact_mode));
    root.Set("show_logs", Bool(s.show_logs));
    root.Set("quick_mode", Number(static_cast<int>(s.quick_mode)));

    root.Set("hp_enabled", Bool(s.hp_enabled));
    root.Set("hp_percent", Number(s.hp_percent));
    root.Set("hp_key", Number(s.hp_key));
    root.Set("hp_interval_ms", Number(s.hp_interval_ms));
    root.Set("sp_enabled", Bool(s.sp_enabled));
    root.Set("sp_percent", Number(s.sp_percent));
    root.Set("sp_key", Number(s.sp_key));
    root.Set("sp_interval_ms", Number(s.sp_interval_ms));

    root.Set("farm_enabled", Bool(s.farm_enabled));
    root.Set("use_current_center", Bool(s.use_current_center));
    root.Set("farm_center_x", Number(s.farm_center_x));
    root.Set("farm_center_y", Number(s.farm_center_y));
    root.Set("farm_radius", Number(s.farm_radius));
    root.Set("target_monsters", Bool(s.target_monsters));
    root.Set("target_metins", Bool(s.target_metins));
    root.Set("target_bosses", Bool(s.target_bosses));
    root.Set("target_npcs", Bool(s.target_npcs));
    root.Set("target_players", Bool(s.target_players));
    root.Set("monster_priority", Number(s.monster_priority));
    root.Set("metin_priority", Number(s.metin_priority));
    root.Set("boss_priority", Number(s.boss_priority));
    root.Set("npc_priority", Number(s.npc_priority));
    root.Set("player_priority", Number(s.player_priority));

    root.Set("pull_enabled", Bool(s.pull_enabled));
    root.Set("pull_range", Number(s.pull_range));
    root.Set("pull_interval_ms", Number(s.pull_interval_ms));
    root.Set("pickup_enabled", Bool(s.pickup_enabled));
    root.Set("pickup_key", Number(s.pickup_key));
    root.Set("pickup_interval_ms", Number(s.pickup_interval_ms));
    root.Set("attack_key", Number(s.attack_key));

    root.Set("auto_respawn", Bool(s.auto_respawn));
    root.Set("respawn_mode", Number(static_cast<int>(s.respawn_mode)));
    root.Set("respawn_delay_ms", Number(s.respawn_delay_ms));

    root.Set("fishing_enabled", Bool(s.fishing_enabled));
    root.Set("fishing_min_reaction_ms", Number(s.fishing_min_reaction_ms));
    root.Set("fishing_max_reaction_ms", Number(s.fishing_max_reaction_ms));
    root.Set("fishing_bait_key", Number(s.fishing_bait_key));
    root.Set("fishing_bait_count", Number(s.fishing_bait_count));

    root.Set("auto_message_enabled", Bool(s.auto_message_enabled));
    root.Set("auto_message_shout", Bool(s.auto_message_shout));
    root.Set("auto_message_interval_sec", Number(s.auto_message_interval_sec));
    root.Set("auto_message_text", String(s.auto_message_text));

    JsonValue::Array skill_array;
    for (const SkillSetting& skill : s.skills) {
        JsonValue item = JsonValue::ObjectValue();
        item.Set("enabled", Bool(skill.enabled));
        item.Set("virtual_key", Number(skill.virtual_key));
        item.Set("cooldown_ms", Number(skill.cooldown_ms));
        skill_array.push_back(std::move(item));
    }
    root.Set("skills", JsonValue::ArrayValue(std::move(skill_array)));

    root.Set("wallhack", Bool(s.wallhack));
    root.Set("movement_speed_enabled", Bool(s.movement_speed_enabled));
    root.Set("movement_speed", Number(s.movement_speed));
    root.Set("attack_speed_enabled", Bool(s.attack_speed_enabled));
    root.Set("attack_speed", Number(s.attack_speed));
    root.Set("no_knockback", Bool(s.no_knockback));

    root.Set("radar_range", Number(s.radar_range));
    root.Set("radar_zoom", Number(s.radar_zoom));
    root.Set("radar_show_monsters", Bool(s.radar_show_monsters));
    root.Set("radar_show_metins", Bool(s.radar_show_metins));
    root.Set("radar_show_bosses", Bool(s.radar_show_bosses));
    root.Set("radar_show_npcs", Bool(s.radar_show_npcs));
    root.Set("radar_show_players", Bool(s.radar_show_players));
    root.Set("nearby_player_sound", Bool(s.nearby_player_sound));
    root.Set("nearby_player_pause", Bool(s.nearby_player_pause));
    root.Set("nearby_player_alert_sec", Number(s.nearby_player_alert_sec));

    root.Set("selected_map", Number(s.selected_map));
    root.Set("automatic_map", Bool(s.automatic_map));
    root.Set("map_show_grid", Bool(s.map_show_grid));
    root.Set("click_to_teleport", Bool(s.click_to_teleport));
    return root;
}

bool LoadSettings(const JsonValue& root, AutomationSettings& s) {
    bool ok = true;
    ok &= ReadBool(root, "background_input", s.background_input);
    ok &= ReadBool(root, "auto_connect", s.auto_connect);
    ok &= ReadBool(root, "always_on_top", s.always_on_top);
    ok &= ReadBool(root, "compact_mode", s.compact_mode);
    ok &= ReadBool(root, "show_logs", s.show_logs);
    int quick_mode = static_cast<int>(s.quick_mode);
    ok &= ReadInt(root, "quick_mode", quick_mode);
    if (quick_mode < 0 || quick_mode > 3) quick_mode = 0;
    s.quick_mode = static_cast<QuickMode>(quick_mode);

    ok &= ReadBool(root, "hp_enabled", s.hp_enabled);
    ok &= ReadInt(root, "hp_percent", s.hp_percent);
    ok &= ReadInt(root, "hp_key", s.hp_key);
    ok &= ReadInt(root, "hp_interval_ms", s.hp_interval_ms);
    ok &= ReadBool(root, "sp_enabled", s.sp_enabled);
    ok &= ReadInt(root, "sp_percent", s.sp_percent);
    ok &= ReadInt(root, "sp_key", s.sp_key);
    ok &= ReadInt(root, "sp_interval_ms", s.sp_interval_ms);

    ok &= ReadBool(root, "farm_enabled", s.farm_enabled);
    ok &= ReadBool(root, "use_current_center", s.use_current_center);
    ok &= ReadFloat(root, "farm_center_x", s.farm_center_x);
    ok &= ReadFloat(root, "farm_center_y", s.farm_center_y);
    ok &= ReadFloat(root, "farm_radius", s.farm_radius);
    ok &= ReadBool(root, "target_monsters", s.target_monsters);
    ok &= ReadBool(root, "target_metins", s.target_metins);
    ok &= ReadBool(root, "target_bosses", s.target_bosses);
    ok &= ReadBool(root, "target_npcs", s.target_npcs);
    ok &= ReadBool(root, "target_players", s.target_players);
    ok &= ReadInt(root, "monster_priority", s.monster_priority);
    ok &= ReadInt(root, "metin_priority", s.metin_priority);
    ok &= ReadInt(root, "boss_priority", s.boss_priority);
    ok &= ReadInt(root, "npc_priority", s.npc_priority);
    ok &= ReadInt(root, "player_priority", s.player_priority);

    ok &= ReadBool(root, "pull_enabled", s.pull_enabled);
    ok &= ReadFloat(root, "pull_range", s.pull_range);
    ok &= ReadInt(root, "pull_interval_ms", s.pull_interval_ms);
    ok &= ReadBool(root, "pickup_enabled", s.pickup_enabled);
    ok &= ReadInt(root, "pickup_key", s.pickup_key);
    ok &= ReadInt(root, "pickup_interval_ms", s.pickup_interval_ms);
    ok &= ReadInt(root, "attack_key", s.attack_key);

    ok &= ReadBool(root, "auto_respawn", s.auto_respawn);
    int respawn_mode = static_cast<int>(s.respawn_mode);
    ok &= ReadInt(root, "respawn_mode", respawn_mode);
    if (respawn_mode < 0 || respawn_mode > 1) respawn_mode = 0;
    s.respawn_mode = static_cast<RespawnMode>(respawn_mode);
    ok &= ReadInt(root, "respawn_delay_ms", s.respawn_delay_ms);

    ok &= ReadBool(root, "fishing_enabled", s.fishing_enabled);
    ok &= ReadInt(root, "fishing_min_reaction_ms", s.fishing_min_reaction_ms);
    ok &= ReadInt(root, "fishing_max_reaction_ms", s.fishing_max_reaction_ms);
    ok &= ReadInt(root, "fishing_bait_key", s.fishing_bait_key);
    ok &= ReadInt(root, "fishing_bait_count", s.fishing_bait_count);

    ok &= ReadBool(root, "auto_message_enabled", s.auto_message_enabled);
    ok &= ReadBool(root, "auto_message_shout", s.auto_message_shout);
    ok &= ReadInt(root, "auto_message_interval_sec", s.auto_message_interval_sec);
    ok &= ReadText(root, "auto_message_text", s.auto_message_text);

    const JsonValue* skills = root.Find("skills");
    if (skills != nullptr) {
        if (!skills->IsArray() || skills->AsArray().size() > 10) return false;
        std::size_t index = 0;
        for (const JsonValue& item : skills->AsArray()) {
            if (!item.IsObject()) return false;
            SkillSetting skill = s.skills[index];
            if (!ReadBool(item, "enabled", skill.enabled) ||
                !ReadInt(item, "virtual_key", skill.virtual_key) ||
                !ReadInt(item, "cooldown_ms", skill.cooldown_ms)) {
                return false;
            }
            s.skills[index] = skill;
            ++index;
        }
    }

    ok &= ReadBool(root, "wallhack", s.wallhack);
    ok &= ReadBool(root, "movement_speed_enabled", s.movement_speed_enabled);
    ok &= ReadFloat(root, "movement_speed", s.movement_speed);
    ok &= ReadBool(root, "attack_speed_enabled", s.attack_speed_enabled);
    ok &= ReadFloat(root, "attack_speed", s.attack_speed);
    ok &= ReadBool(root, "no_knockback", s.no_knockback);

    ok &= ReadFloat(root, "radar_range", s.radar_range);
    ok &= ReadFloat(root, "radar_zoom", s.radar_zoom);
    ok &= ReadBool(root, "radar_show_monsters", s.radar_show_monsters);
    ok &= ReadBool(root, "radar_show_metins", s.radar_show_metins);
    ok &= ReadBool(root, "radar_show_bosses", s.radar_show_bosses);
    ok &= ReadBool(root, "radar_show_npcs", s.radar_show_npcs);
    ok &= ReadBool(root, "radar_show_players", s.radar_show_players);
    ok &= ReadBool(root, "nearby_player_sound", s.nearby_player_sound);
    ok &= ReadBool(root, "nearby_player_pause", s.nearby_player_pause);
    ok &= ReadInt(root, "nearby_player_alert_sec", s.nearby_player_alert_sec);

    ok &= ReadInt(root, "selected_map", s.selected_map);
    ok &= ReadBool(root, "automatic_map", s.automatic_map);
    ok &= ReadBool(root, "map_show_grid", s.map_show_grid);
    ok &= ReadBool(root, "click_to_teleport", s.click_to_teleport);

    s.hp_percent = std::clamp(s.hp_percent, 1, 99);
    s.sp_percent = std::clamp(s.sp_percent, 1, 99);
    s.hp_interval_ms = std::clamp(s.hp_interval_ms, 50, 60000);
    s.sp_interval_ms = std::clamp(s.sp_interval_ms, 50, 60000);
    s.farm_radius = std::clamp(s.farm_radius, 100.0F, 25000.0F);
    s.pull_range = std::clamp(s.pull_range, 50.0F, 10000.0F);
    s.pull_interval_ms = std::clamp(s.pull_interval_ms, 50, 60000);
    s.pickup_interval_ms = std::clamp(s.pickup_interval_ms, 50, 60000);
    s.respawn_delay_ms = std::clamp(s.respawn_delay_ms, 0, 60000);
    s.fishing_min_reaction_ms = std::clamp(s.fishing_min_reaction_ms, 50, 10000);
    s.fishing_max_reaction_ms = std::clamp(s.fishing_max_reaction_ms,
                                           s.fishing_min_reaction_ms, 15000);
    s.fishing_bait_count = std::clamp(s.fishing_bait_count, 0, 9999);
    s.auto_message_interval_sec = std::clamp(s.auto_message_interval_sec, 5, 86400);
    s.movement_speed = std::clamp(s.movement_speed, 0.1F, 10.0F);
    s.attack_speed = std::clamp(s.attack_speed, 0.1F, 10.0F);
    s.radar_range = std::clamp(s.radar_range, 500.0F, 25000.0F);
    s.radar_zoom = std::clamp(s.radar_zoom, 0.25F, 4.0F);
    s.nearby_player_alert_sec = std::clamp(s.nearby_player_alert_sec, 1, 300);
    s.selected_map = std::clamp(s.selected_map, 0, 64);
    for (SkillSetting& skill : s.skills) {
        skill.cooldown_ms = std::clamp(skill.cooldown_ms, 100, 600000);
        skill.virtual_key = std::clamp(skill.virtual_key, 1, 255);
    }
    return ok;
}

std::string ReadFile(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream) return std::string();
    return std::string(std::istreambuf_iterator<char>(stream),
                       std::istreambuf_iterator<char>());
}

bool WriteFile(const std::filesystem::path& path, const std::string& content,
               std::string& error) {
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    if (!stream) {
        error = "Dosya yazilamadi: " + WideToUtf8(path.wstring());
        return false;
    }
    stream.write(content.data(), static_cast<std::streamsize>(content.size()));
    stream.flush();
    if (!stream) {
        error = "Dosya yazilirken hata olustu";
        return false;
    }
    return true;
}

} // namespace

std::string ApplicationDirectory() {
    wchar_t buffer[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameW(nullptr, buffer, static_cast<DWORD>(std::size(buffer)));
    if (length == 0 || length >= std::size(buffer)) return std::string();
    return WideToUtf8(std::filesystem::path(buffer).parent_path().wstring());
}

std::string ProfileDirectory() {
    const std::string base = ApplicationDirectory();
    if (base.empty()) return "profiles";
    return WideToUtf8((gmb::Utf8Path(base) / L"profiles").wstring());
}

std::string SanitizeProfileName(const std::string& name) {
    std::string result;
    for (const unsigned char ch : name) {
        if (ch == '/' || ch == '\\' || ch == ':' || ch == '*' || ch == '?' ||
            ch == '"' || ch == '<' || ch == '>' || ch == '|') {
            continue;
        }
        if (ch < 0x20) continue;
        result.push_back(static_cast<char>(ch));
    }
    while (!result.empty() && (result.back() == ' ' || result.back() == '.')) result.pop_back();
    if (result.empty() || result == "." || result == "..") return std::string();
    if (result.size() > 64) result.resize(64);
    return result;
}

std::vector<std::string> ListProfiles() {
    std::vector<std::string> names;
    std::error_code ec;
    const std::filesystem::path directory = gmb::Utf8Path(ProfileDirectory());
    if (!std::filesystem::exists(directory, ec)) return names;
    for (const auto& entry : std::filesystem::directory_iterator(directory, ec)) {
        if (ec) break;
        if (!entry.is_regular_file()) continue;
        if (entry.path().extension() != ".json") continue;
        names.push_back(WideToUtf8(entry.path().stem().wstring()));
    }
    std::sort(names.begin(), names.end());
    return names;
}

bool SaveProfile(const std::string& name, const AutomationSettings& settings,
                 std::string& error) {
    const std::string safe = SanitizeProfileName(name);
    if (safe.empty()) {
        error = "Profil adi gecersiz";
        return false;
    }
    std::error_code ec;
    const std::filesystem::path directory = gmb::Utf8Path(ProfileDirectory());
    std::filesystem::create_directories(directory, ec);
    if (ec) {
        error = "Profil klasoru olusturulamadi";
        return false;
    }

    JsonValue root = JsonValue::ObjectValue();
    root.Set("profile_name", String(safe));
    root.Set("format_version", Number(1));
    root.Set("settings", SaveSettings(settings));
    return WriteFile(directory / gmb::Utf8Path(safe + ".json"),
                     json::Serialize(root, true), error);
}

bool LoadProfile(const std::string& name, AutomationSettings& settings,
                 std::string& error) {
    const std::string safe = SanitizeProfileName(name);
    if (safe.empty()) {
        error = "Profil adi gecersiz";
        return false;
    }
    const std::filesystem::path path =
        gmb::Utf8Path(ProfileDirectory()) / gmb::Utf8Path(safe + ".json");
    const std::string content = ReadFile(path);
    if (content.empty()) {
        error = "Profil okunamadi veya bos: " + safe;
        return false;
    }
    JsonValue root;
    if (!json::Parse(content, root, error) || !root.IsObject()) {
        if (error.empty()) error = "Profil JSON kok nesnesi gecersiz";
        return false;
    }
    const JsonValue* stored = root.Find("settings");
    if (stored == nullptr || !stored->IsObject()) {
        error = "Profil settings nesnesi icermiyor";
        return false;
    }
    AutomationSettings loaded{};
    if (!LoadSettings(*stored, loaded)) {
        error = "Profil ayarlarindan biri gecersiz";
        return false;
    }
    settings = std::move(loaded);
    return true;
}

bool EnsureDefaultProfiles(std::string& error) {
    std::error_code ec;
    std::filesystem::create_directories(gmb::Utf8Path(ProfileDirectory()), ec);
    if (ec) {
        error = "Profil klasoru olusturulamadi";
        return false;
    }

    AutomationSettings kasma{};
    kasma.hp_enabled = true;
    kasma.hp_percent = 60;
    kasma.sp_enabled = true;
    kasma.sp_percent = 35;
    kasma.farm_enabled = true;
    kasma.quick_mode = QuickMode::SuperFarm;
    kasma.pull_enabled = true;
    kasma.pickup_enabled = true;
    kasma.auto_respawn = true;
    kasma.target_monsters = true;
    kasma.target_metins = true;
    kasma.target_bosses = true;
    kasma.skills[0].enabled = true;
    kasma.skills[1].enabled = true;
    kasma.skills[2].enabled = true;
    kasma.skills[3].enabled = true;
    kasma.radar_range = 4500.0F;

    AutomationSettings balik{};
    balik.hp_enabled = true;
    balik.hp_percent = 70;
    balik.sp_enabled = true;
    balik.sp_percent = 50;
    balik.fishing_enabled = true;
    balik.fishing_min_reaction_ms = 650;
    balik.fishing_max_reaction_ms = 1450;
    balik.fishing_bait_count = 50;
    balik.pickup_enabled = true;
    balik.auto_message_enabled = false;

    const std::vector<std::string> existing = ListProfiles();
    const bool has_kasma = std::find(existing.begin(), existing.end(), "Kasma") != existing.end();
    const bool has_balik = std::find(existing.begin(), existing.end(), "Balik") != existing.end();
    if (!has_kasma && !SaveProfile("Kasma", kasma, error)) return false;
    if (!has_balik && !SaveProfile("Balik", balik, error)) return false;
    return true;
}

} // namespace gmb::host
