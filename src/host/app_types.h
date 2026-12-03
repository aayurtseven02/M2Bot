#ifndef GMB_HOST_APP_TYPES_H
#define GMB_HOST_APP_TYPES_H

#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "../common/string_utils.h"

namespace gmb::host {

static_assert(sizeof(void*) == 4, "GameMemoryBridgeHost yalnizca x86 (Win32) hedefler");
static_assert(sizeof(std::uintptr_t) == 4, "uintptr_t dort bayt olmalidir");
static_assert(sizeof(DWORD) == 4, "DWORD dort bayt olmalidir");

enum class EntityKind : std::uint32_t {
    Monster = 0,
    Metin = 1,
    Boss = 2,
    Npc = 3,
    Player = 4,
    Unknown = 5
};

inline const char* EntityKindName(EntityKind kind) {
    switch (kind) {
    case EntityKind::Monster: return "Canavar";
    case EntityKind::Metin: return "Metin Tasi";
    case EntityKind::Boss: return "Boss";
    case EntityKind::Npc: return "NPC";
    case EntityKind::Player: return "Oyuncu";
    default: return "Bilinmiyor";
    }
}

struct ProcessClient {
    std::uint32_t pid = 0;
    std::string executable;
    std::string character;
};

struct PlayerFrame {
    bool valid = false;
    bool hp_valid = false;
    bool sp_valid = false;
    bool position_valid = false;
    bool identity_valid = false;
    bool write_access = false;
    std::int32_t hp = 0;
    std::int32_t max_hp = 0;
    std::int32_t sp = 0;
    std::int32_t max_sp = 0;
    float x = 0.0F;
    float y = 0.0F;
    float z = 0.0F;
    std::uint32_t level = 0;
    std::string name;
    std::string job = "Bilinmiyor";
    std::string map_name = "Bilinmiyor";
    std::uintptr_t hp_address = 0;
    std::uintptr_t sp_address = 0;
    std::uintptr_t position_address = 0;
};

struct Entity {
    std::uint64_t id = 0;
    EntityKind kind = EntityKind::Unknown;
    std::string name;
    std::int32_t hp = 0;
    std::int32_t max_hp = 0;
    float x = 0.0F;
    float y = 0.0F;
    float distance = 0.0F;
    std::uintptr_t address = 0;
    std::uint32_t x_offset = 0;
    std::uint32_t y_offset = 0;
};

struct GameFrame {
    bool connected = false;
    bool reconnecting = false;
    bool read_write = false;
    std::uint32_t pid = 0;
    std::uint32_t module_base = 0;
    std::uint32_t selected_pid = 0;
    std::uint64_t tick_ms = 0;
    std::uint64_t last_success_ms = 0;
    std::string module_name;
    std::string connection_text = "Oyun araniyor";
    std::string sp_status = "SP dinamik olarak aranacak";
    PlayerFrame player{};
    std::vector<Entity> entities;
};

struct LogLine {
    std::uint64_t tick_ms = 0;
    int level = 1;
    std::string local_time;
    std::string text;
};

enum class QuickMode : int {
    None = 0,
    SuperFarm = 1,
    StaticFarm = 2,
    Roam = 3
};

enum class RespawnMode : int {
    Here = 0,
    Town = 1
};

struct SkillSetting {
    bool enabled = false;
    int virtual_key = 0;
    int cooldown_ms = 1500;
    const char* label = "";
};

struct AutomationSettings {
    QuickMode quick_mode = QuickMode::None;
    bool background_input = true;
    bool auto_connect = true;
    bool always_on_top = false;
    bool compact_mode = false;
    bool show_logs = true;

    bool hp_enabled = false;
    int hp_percent = 65;
    int hp_key = '1';
    int hp_interval_ms = 500;

    bool sp_enabled = false;
    int sp_percent = 40;
    int sp_key = '2';
    int sp_interval_ms = 700;

    bool farm_enabled = false;
    bool use_current_center = true;
    float farm_center_x = 0.0F;
    float farm_center_y = 0.0F;
    float farm_radius = 1800.0F;
    bool target_monsters = true;
    bool target_metins = true;
    bool target_bosses = true;
    bool target_npcs = false;
    bool target_players = false;
    int monster_priority = 3;
    int metin_priority = 1;
    int boss_priority = 2;
    int npc_priority = 4;
    int player_priority = 5;

    bool pull_enabled = false;
    float pull_range = 850.0F;
    int pull_interval_ms = 350;

    bool pickup_enabled = false;
    int pickup_key = 'Z';
    int pickup_interval_ms = 450;
    int attack_key = VK_SPACE;

    bool auto_respawn = false;
    RespawnMode respawn_mode = RespawnMode::Here;
    int respawn_delay_ms = 2500;

    bool fishing_enabled = false;
    int fishing_min_reaction_ms = 650;
    int fishing_max_reaction_ms = 1450;
    int fishing_bait_key = '3';
    int fishing_bait_count = 20;

    bool auto_message_enabled = false;
    bool auto_message_shout = false;
    int auto_message_interval_sec = 60;
    std::string auto_message_text;

    SkillSetting skills[10];

    bool wallhack = false;
    bool movement_speed_enabled = false;
    float movement_speed = 1.5F;
    bool attack_speed_enabled = false;
    float attack_speed = 1.5F;
    bool no_knockback = false;

    float radar_range = 4500.0F;
    float radar_zoom = 1.0F;
    bool radar_show_monsters = true;
    bool radar_show_metins = true;
    bool radar_show_bosses = true;
    bool radar_show_npcs = true;
    bool radar_show_players = true;
    bool nearby_player_sound = true;
    bool nearby_player_pause = false;
    int nearby_player_alert_sec = 5;

    int selected_map = 0;
    bool automatic_map = true;
    bool map_show_grid = true;
    bool click_to_teleport = false;

    AutomationSettings() {
        static const int keys[10] = {'1', '2', '3', '4', '5', '6',
                                     VK_F1, VK_F2, VK_F3, VK_F4};
        static const char* labels[10] = {"1", "2", "3", "4", "5", "6",
                                         "F1", "F2", "F3", "F4"};
        for (int i = 0; i < 10; ++i) {
            skills[i].enabled = false;
            skills[i].virtual_key = keys[i];
            skills[i].cooldown_ms = 1500 + i * 100;
            skills[i].label = labels[i];
        }
    }
};

struct ControllerSnapshot {
    GameFrame frame{};
    std::vector<ProcessClient> processes;
    std::vector<LogLine> logs;
    AutomationSettings settings{};
    bool emergency_stopped = false;
    bool worker_alive = false;
    bool player_pause_active = false;
    int fishing_count = 0;
    std::uint64_t reconnect_count = 0;
    std::string automation_status;
    std::string detected_map_key;
};

inline float Distance2D(float ax, float ay, float bx, float by) {
    const float dx = ax - bx;
    const float dy = ay - by;
    return std::sqrt(dx * dx + dy * dy);
}

} // namespace gmb::host

#endif
