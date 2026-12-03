#include "bot_controller.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "../bridge/external_bridge.h"

namespace gmb::host {
namespace {

constexpr std::uint64_t kProcessScanIntervalMs = 1000;
constexpr std::uint64_t kReconnectIntervalMs = 500;
constexpr std::uint64_t kModReapplyIntervalMs = 2000;

int Percent(std::int32_t value, std::int32_t maximum) {
    if (maximum <= 0) return 0;
    const std::int64_t scaled = static_cast<std::int64_t>(value) * 100 / maximum;
    return static_cast<int>(std::clamp<std::int64_t>(scaled, 0, 100));
}

bool ContainsKind(const AutomationSettings& settings, EntityKind kind) {
    switch (kind) {
    case EntityKind::Monster: return settings.target_monsters;
    case EntityKind::Metin: return settings.target_metins;
    case EntityKind::Boss: return settings.target_bosses;
    case EntityKind::Npc: return settings.target_npcs;
    case EntityKind::Player: return settings.target_players;
    default: return false;
    }
}

int PriorityOf(const AutomationSettings& settings, EntityKind kind) {
    switch (kind) {
    case EntityKind::Monster: return settings.monster_priority;
    case EntityKind::Metin: return settings.metin_priority;
    case EntityKind::Boss: return settings.boss_priority;
    case EntityKind::Npc: return settings.npc_priority;
    case EntityKind::Player: return settings.player_priority;
    default: return 100;
    }
}

} // namespace

BotController::BotController(IMemoryBridge& bridge, IInputService& input)
    : bridge_(bridge), input_(input) {
    random_.seed(static_cast<std::uint32_t>(GetTickCount64()) ^
                 static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(this)));
}

BotController::~BotController() {
    Stop();
}

bool BotController::Start(const HostMemoryProfile& profile, const std::string& log_path) {
    if (started_.load()) return true;
    profile_ = profile;
    bridge_.SetProfile(profile_);
    stop_.store(false);
    emergency_stopped_ = false;
    emergency_requested_.store(false);
    OpenLog(log_path);
    worker_ = std::thread(&BotController::WorkerMain, this);
    started_.store(true);
    AddLog(1, "GameMemoryBridgeHost arka plan hizmeti baslatildi.");
    return true;
}

void BotController::Stop() {
    if (!started_.load()) return;
    stop_.store(true);
    if (worker_.joinable()) worker_.join();
    started_.store(false);
    bridge_.RestoreAll();
    bridge_.Disconnect();
    CloseLog();
}

ControllerSnapshot BotController::Snapshot() {
    std::lock_guard<std::mutex> lock(mutex_);
    ControllerSnapshot snapshot{};
    snapshot.frame = frame_;
    snapshot.processes = processes_;
    snapshot.logs.assign(logs_.begin(), logs_.end());
    snapshot.settings = settings_;
    snapshot.emergency_stopped = emergency_stopped_;
    snapshot.worker_alive = started_.load();
    snapshot.player_pause_active = player_pause_active_;
    snapshot.fishing_count = fishing_count_;
    snapshot.reconnect_count = reconnect_count_;
    snapshot.automation_status = automation_status_;
    snapshot.detected_map_key = detected_map_key_;
    return snapshot;
}

AutomationSettings BotController::Settings() {
    std::lock_guard<std::mutex> lock(mutex_);
    return settings_;
}

void BotController::UpdateSettings(const AutomationSettings& settings) {
    std::lock_guard<std::mutex> lock(mutex_);
    settings_ = settings;
}

void BotController::RequestConnect(std::uint32_t pid) {
    if (pid == 0) return;
    connect_requested_.store(pid);
}

void BotController::RequestRefresh() {
    refresh_requested_.store(true);
}

void BotController::TriggerEmergencyStop() {
    emergency_requested_.store(true);
}

void BotController::ClearEmergencyStop() {
    std::lock_guard<std::mutex> lock(mutex_);
    emergency_stopped_ = false;
    automation_status_ = "Hazir";
}

void BotController::RequestTeleport(float x, float y) {
    if (!std::isfinite(x) || !std::isfinite(y) ||
        std::fabs(x) > 1000000.0F || std::fabs(y) > 1000000.0F) {
        return;
    }
    std::lock_guard<std::mutex> lock(teleport_mutex_);
    teleport_x_ = x;
    teleport_y_ = y;
    teleport_pending_ = true;
}

void BotController::RequestMapDetection() {
    map_detection_requested_.store(true);
}

void BotController::ProcessUiRequests() {
    float x = 0.0F;
    float y = 0.0F;
    bool teleport = false;
    {
        std::lock_guard<std::mutex> lock(teleport_mutex_);
        if (teleport_pending_) {
            x = teleport_x_;
            y = teleport_y_;
            teleport_pending_ = false;
            teleport = true;
        }
    }
    if (teleport && bridge_.IsConnected()) {
        std::string message;
        if (bridge_.WritePosition(x, y, message)) {
            AddLog(1, "Isinlanma istegi uygulandi: " + std::to_string(static_cast<int>(x)) +
                          ", " + std::to_string(static_cast<int>(y)));
        } else {
            AddLog(2, "Isinlanma basarisiz: " + message);
        }
    }

    if (map_detection_requested_.exchange(false) && bridge_.IsConnected()) {
        const std::string key = bridge_.DetectMapName();
        std::lock_guard<std::mutex> lock(mutex_);
        detected_map_key_ = key;
    }
}

void BotController::OpenLog(const std::string& path) {
    if (path.empty()) return;
    FILE* file = nullptr;
    if (fopen_s(&file, path.c_str(), "ab") == 0) {
        log_file_ = file;
    }
}

void BotController::CloseLog() {
    if (log_file_ != nullptr) {
        std::fflush(log_file_);
        std::fclose(log_file_);
        log_file_ = nullptr;
    }
}

void BotController::AddLog(int level, const std::string& text) {
    LogLine line{};
    line.tick_ms = TickMs();
    line.level = level;
    line.local_time = LocalTimeText();
    line.text = text;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        logs_.push_back(line);
        while (logs_.size() > 400) logs_.pop_front();
    }
    if (log_file_ != nullptr) {
        const char* level_text = level == 3 ? "HATA" : (level == 2 ? "UYARI" : "BILGI");
        std::fprintf(log_file_, "[%s] [%s] %s\n", LocalTimeText().c_str(), level_text,
                     text.c_str());
        std::fflush(log_file_);
    }
}

void BotController::RefreshProcesses(std::uint64_t now_ms) {
    if (!refresh_requested_.load() && now_ms - last_process_scan_ms_ < kProcessScanIntervalMs) {
        return;
    }
    refresh_requested_.store(false);
    last_process_scan_ms_ = now_ms;
    std::vector<ProcessClient> clients = bridge_.FindClients();
    std::lock_guard<std::mutex> lock(mutex_);
    processes_ = std::move(clients);
    for (ProcessClient& client : processes_) {
        if (client.pid == frame_.pid && !frame_.player.name.empty()) {
            client.character = frame_.player.name;
        }
    }
}

void BotController::MaintainConnection(std::uint64_t now_ms) {
    const std::uint32_t requested_pid = connect_requested_.exchange(0);
    if (requested_pid != 0) {
        preferred_pid_ = requested_pid;
        if (bridge_.IsConnected() && bridge_.pid() != requested_pid) {
            bridge_.Disconnect();
            was_connected_ = false;
        }
    }

    if (!bridge_.IsConnected() || !bridge_.IsProcessAlive()) {
        if (was_connected_) {
            AddLog(2, "Oyun baglantisi koptu; watchdog yeniden baglanmayi surduruyor.");
            preferred_pid_ = frame_.pid != 0 ? frame_.pid : preferred_pid_;
            bridge_.Disconnect();
            was_connected_ = false;
            std::lock_guard<std::mutex> lock(mutex_);
            ++reconnect_count_;
            frame_.connected = false;
            frame_.reconnecting = true;
            frame_.connection_text = "Yeniden baglaniyor";
            frame_.player.hp_valid = false;
            frame_.player.sp_valid = false;
            frame_.player.position_valid = false;
            frame_.player.valid = false;
        }
        if (now_ms - last_connect_attempt_ms_ < kReconnectIntervalMs) return;
        last_connect_attempt_ms_ = now_ms;

        std::uint32_t target_pid = requested_pid;
        AutomationSettings settings = Settings();
        if (target_pid == 0 && settings.auto_connect) {
            std::lock_guard<std::mutex> lock(mutex_);
            if (processes_.size() == 1) {
                target_pid = processes_.front().pid;
            } else if (preferred_pid_ != 0) {
                const auto found = std::find_if(processes_.begin(), processes_.end(),
                                                [&](const ProcessClient& client) {
                                                    return client.pid == preferred_pid_;
                                                });
                if (found != processes_.end()) target_pid = preferred_pid_;
            }
        }
        if (target_pid == 0) return;

        std::string message;
        if (bridge_.Connect(target_pid, message)) {
            preferred_pid_ = target_pid;
            was_connected_ = true;
            last_hp_valid_ = false;
            last_sp_valid_ = false;
            last_character_.clear();
            AddLog(1, "Baglandi: PID " + std::to_string(target_pid) +
                          " | base " + FormatAddress(bridge_.module_base()) +
                          " | " + message);
        } else {
            std::lock_guard<std::mutex> lock(mutex_);
            frame_.connection_text = "Baglanti bekleniyor: " + message;
            frame_.reconnecting = true;
        }
        return;
    }

    GameFrame next = frame_;
    const bool usable = bridge_.Poll(next);
    next.connected = true;
    next.reconnecting = false;
    if (!usable) {
        next.connection_text = "Bagli; adresler sessizce yeniden cozuluyor";
    }
    if (!next.player.name.empty() && next.player.name != last_character_) {
        last_character_ = next.player.name;
        AddLog(1, "Karakter algilandi: " + next.player.name);
    }
    if (next.player.sp_valid && !last_sp_valid_) {
        AddLog(1, next.sp_status);
    } else if (!next.player.sp_valid && last_sp_valid_) {
        AddLog(2, "SP gecici olarak cozumlenemiyor; watchdog taramasi suruyor.");
    }
    last_hp_valid_ = next.player.hp_valid;
    last_sp_valid_ = next.player.sp_valid;

    {
        std::lock_guard<std::mutex> lock(mutex_);
        frame_ = std::move(next);
        for (ProcessClient& client : processes_) {
            if (client.pid == frame_.pid && !frame_.player.name.empty()) {
                client.character = frame_.player.name;
            }
        }
    }
}

void BotController::ApplyMemorySettings(std::uint64_t now_ms) {
    AutomationSettings settings = Settings();
    const bool force = now_ms >= next_mod_apply_ms_;
    if (force) next_mod_apply_ms_ = now_ms + kModReapplyIntervalMs;

    if (!have_applied_settings_ || settings.wallhack != applied_settings_.wallhack ||
        (force && settings.wallhack)) {
        std::string message;
        if (!bridge_.SetWallhack(settings.wallhack, message) && settings.wallhack &&
            last_mod_messages_[0] != message) {
            last_mod_messages_[0] = message;
            AddLog(2, "[WALLHACK] " + message);
        }
    }

    if (!have_applied_settings_ ||
        settings.movement_speed_enabled != applied_settings_.movement_speed_enabled ||
        settings.movement_speed != applied_settings_.movement_speed ||
        (force && settings.movement_speed_enabled)) {
        std::string message;
        if (!bridge_.SetMovementSpeed(settings.movement_speed_enabled,
                                      settings.movement_speed, message) &&
            settings.movement_speed_enabled && last_mod_messages_[1] != message) {
            last_mod_messages_[1] = message;
            AddLog(2, "[HAREKET] " + message);
        }
    }

    if (!have_applied_settings_ ||
        settings.attack_speed_enabled != applied_settings_.attack_speed_enabled ||
        settings.attack_speed != applied_settings_.attack_speed ||
        (force && settings.attack_speed_enabled)) {
        std::string message;
        if (!bridge_.SetAttackSpeed(settings.attack_speed_enabled,
                                    settings.attack_speed, message) &&
            settings.attack_speed_enabled && last_mod_messages_[2] != message) {
            last_mod_messages_[2] = message;
            AddLog(2, "[VURUS] " + message);
        }
    }

    if (!have_applied_settings_ ||
        settings.no_knockback != applied_settings_.no_knockback ||
        (force && settings.no_knockback)) {
        std::string message;
        if (!bridge_.SetNoKnockback(settings.no_knockback, message) &&
            settings.no_knockback && last_mod_messages_[3] != message) {
            last_mod_messages_[3] = message;
            AddLog(2, "[NO-KNOCKBACK] " + message);
        }
    }

    applied_settings_ = settings;
    have_applied_settings_ = true;
}

const Entity* BotController::SelectTarget(const AutomationSettings& settings,
                                          const GameFrame& frame) const {
    const float center_x = settings.use_current_center ? frame.player.x : settings.farm_center_x;
    const float center_y = settings.use_current_center ? frame.player.y : settings.farm_center_y;
    const Entity* best = nullptr;
    int best_priority = 1000;
    float best_distance = 0.0F;
    for (const Entity& entity : frame.entities) {
        if (!ContainsKind(settings, entity.kind)) continue;
        const float center_distance = Distance2D(center_x, center_y, entity.x, entity.y);
        if (center_distance > settings.farm_radius) continue;
        const int priority = PriorityOf(settings, entity.kind);
        if (best == nullptr || priority < best_priority ||
            (priority == best_priority && entity.distance < best_distance)) {
            best = &entity;
            best_priority = priority;
            best_distance = entity.distance;
        }
    }
    return best;
}

void BotController::MoveToward(const GameFrame& frame, const Entity& target,
                               std::uint64_t now_ms) {
    if (now_ms < next_move_ms_ || target.distance <= 180.0F) return;
    next_move_ms_ = now_ms + 180;
    const float dx = target.x - frame.player.x;
    const float dy = target.y - frame.player.y;
    const float length = std::sqrt(dx * dx + dy * dy);
    if (length < 1.0F) return;
    const float step = std::min(140.0F, length);
    const float next_x = frame.player.x + dx / length * step;
    const float next_y = frame.player.y + dy / length * step;
    std::string message;
    if (!bridge_.WritePosition(next_x, next_y, message)) return;
}

bool BotController::AutomationPaused(std::uint64_t now_ms) const {
    return emergency_stopped_.load() || now_ms < player_pause_until_ms_;
}

int BotController::RandomBetween(int minimum, int maximum) {
    if (maximum < minimum) std::swap(minimum, maximum);
    std::uniform_int_distribution<int> distribution(minimum, maximum);
    return distribution(random_);
}

void BotController::SetAutomationStatus(const std::string& text) {
    std::lock_guard<std::mutex> lock(mutex_);
    automation_status_ = text;
}

void BotController::RunAutomation(const GameFrame& frame, std::uint64_t now_ms) {
    const AutomationSettings settings = Settings();
    const HWND hwnd = bridge_.GameWindow();
    const bool background = settings.background_input;

    if (emergency_stopped_.load()) {
        SetAutomationStatus("ACIL DURDURMA (F10)");
        return;
    }
    if (!frame.connected || !frame.player.valid) {
        SetAutomationStatus("Oyuncu verisi bekleniyor");
        return;
    }

    bool nearby_player = false;
    for (const Entity& entity : frame.entities) {
        if (entity.kind == EntityKind::Player &&
            entity.distance <= settings.radar_range) {
            nearby_player = true;
            break;
        }
    }
    if (nearby_player && now_ms >= next_player_alert_ms_) {
        next_player_alert_ms_ = now_ms +
            static_cast<std::uint64_t>(std::max(1, settings.nearby_player_alert_sec)) * 1000;
        if (settings.nearby_player_sound) MessageBeep(MB_ICONEXCLAMATION);
        if (settings.nearby_player_pause) {
            player_pause_until_ms_ = now_ms + 5000;
            AddLog(2, "Yakin oyuncu algilandi: otomasyon 5 saniye duraklatildi.");
        }
    }
    player_pause_active_.store(now_ms < player_pause_until_ms_);
    if (player_pause_active_) {
        SetAutomationStatus("Yakin oyuncu nedeniyle gecici duraklama");
        return;
    }

    if (settings.hp_enabled && frame.player.hp_valid && frame.player.max_hp > 0 &&
        now_ms >= next_hp_ms_ &&
        Percent(frame.player.hp, frame.player.max_hp) <= settings.hp_percent) {
        next_hp_ms_ = now_ms + static_cast<std::uint64_t>(
                                    std::max(50, settings.hp_interval_ms));
        input_.KeyTap(hwnd, settings.hp_key, background);
    }
    if (settings.sp_enabled && frame.player.sp_valid && frame.player.max_sp > 0 &&
        now_ms >= next_sp_ms_ &&
        Percent(frame.player.sp, frame.player.max_sp) <= settings.sp_percent) {
        next_sp_ms_ = now_ms + static_cast<std::uint64_t>(
                                    std::max(50, settings.sp_interval_ms));
        input_.KeyTap(hwnd, settings.sp_key, background);
    }

    for (int i = 0; i < 10; ++i) {
        if (!settings.skills[i].enabled || now_ms < next_skill_ms_[i]) continue;
        next_skill_ms_[i] = now_ms +
            static_cast<std::uint64_t>(std::max(100, settings.skills[i].cooldown_ms));
        input_.KeyTap(hwnd, settings.skills[i].virtual_key, background);
    }

    if (settings.pickup_enabled && now_ms >= next_pickup_ms_) {
        next_pickup_ms_ = now_ms +
            static_cast<std::uint64_t>(std::max(50, settings.pickup_interval_ms));
        input_.KeyTap(hwnd, settings.pickup_key, background);
    }

    if (settings.auto_respawn && frame.player.hp_valid && frame.player.hp <= 0) {
        if (death_since_ms_ == 0) death_since_ms_ = now_ms;
        if (now_ms >= next_respawn_ms_ &&
            now_ms - death_since_ms_ >=
                static_cast<std::uint64_t>(std::max(0, settings.respawn_delay_ms))) {
            next_respawn_ms_ = now_ms + 5000;
            if (settings.respawn_mode == RespawnMode::Here) {
                input_.ClickRelative(hwnd, 0.50F, 0.58F, background);
                AddLog(1, "Otomatik dirilme: Burada Basla.");
            } else {
                input_.ClickRelative(hwnd, 0.50F, 0.70F, background);
                AddLog(1, "Otomatik dirilme: Sehirde Basla.");
            }
            death_since_ms_ = 0;
        }
    } else {
        death_since_ms_ = 0;
    }

    if (settings.fishing_enabled) {
        if (!fishing_waiting_ && !fishing_reaction_pending_ && now_ms >= next_fish_cast_ms_) {
            input_.KeyTap(hwnd, settings.fishing_bait_key, background);
            input_.KeyTap(hwnd, VK_SPACE, background);
            fishing_waiting_ = true;
            next_fish_hook_ms_ = now_ms + static_cast<std::uint64_t>(RandomBetween(2500, 6500));
            SetAutomationStatus("Balik bekleniyor");
        }
        if (fishing_waiting_ && now_ms >= next_fish_hook_ms_) {
            fishing_waiting_ = false;
            fishing_reaction_pending_ = true;
            fish_react_at_ms_ = now_ms + static_cast<std::uint64_t>(RandomBetween(
                std::max(50, settings.fishing_min_reaction_ms),
                std::max(settings.fishing_min_reaction_ms,
                         settings.fishing_max_reaction_ms)));
        }
        if (fishing_reaction_pending_ && now_ms >= fish_react_at_ms_) {
            fishing_reaction_pending_ = false;
            input_.KeyTap(hwnd, VK_SPACE, background);
            {
                std::lock_guard<std::mutex> lock(mutex_);
                ++fishing_count_;
            }
            next_fish_cast_ms_ = now_ms + 1500;
            SetAutomationStatus("Balik sayaci: " + std::to_string(fishing_count_));
        }
    } else {
        fishing_waiting_ = false;
        fishing_reaction_pending_ = false;
    }

    if (settings.auto_message_enabled && !settings.auto_message_text.empty() &&
        now_ms >= next_message_ms_) {
        next_message_ms_ = now_ms +
            static_cast<std::uint64_t>(std::max(5, settings.auto_message_interval_sec)) * 1000;
        input_.SendText(hwnd, settings.auto_message_text, settings.auto_message_shout,
                        background);
        AddLog(1, settings.auto_message_shout ? "Otomatik bagirma mesaji gonderildi."
                                              : "Otomatik normal mesaj gonderildi.");
    }

    if (settings.farm_enabled) {
        if (settings.pull_enabled && now_ms >= next_pull_ms_) {
            next_pull_ms_ = now_ms +
                static_cast<std::uint64_t>(std::max(50, settings.pull_interval_ms));
            for (const Entity& entity : frame.entities) {
                if (!ContainsKind(settings, entity.kind)) continue;
                if (entity.distance > settings.pull_range) continue;
                std::string message;
                bridge_.PullEntity(entity, frame.player.x + 40.0F, frame.player.y, message);
            }
        }

        const Entity* target = SelectTarget(settings, frame);
        if (target != nullptr) {
            const bool roaming = settings.quick_mode == QuickMode::Roam ||
                                 settings.quick_mode == QuickMode::SuperFarm;
            if (roaming && target->distance > 220.0F) {
                MoveToward(frame, *target, now_ms);
            }
            if (target->distance <= 320.0F && now_ms >= next_attack_ms_) {
                next_attack_ms_ = now_ms + 220;
                input_.KeyTap(hwnd, settings.attack_key, background);
            }
            SetAutomationStatus(std::string("Hedef: ") + target->name +
                                      " (" + std::to_string(static_cast<int>(target->distance)) + ")");
        } else {
            SetAutomationStatus("Hedef araniyor");
        }
    } else if (!settings.fishing_enabled && !settings.auto_message_enabled) {
        SetAutomationStatus("Hazir");
    }
}

void BotController::HandleEmergency(std::uint64_t now_ms) {
    const bool f10_down = (GetAsyncKeyState(VK_F10) & 0x8000) != 0;
    const bool requested = emergency_requested_.exchange(false);
    if (requested || (f10_down && !was_f10_down_)) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            emergency_stopped_ = true;
            player_pause_active_.store(false);
            automation_status_ = "ACIL DURDURMA (F10)";
        }
        bridge_.RestoreAll();
        player_pause_until_ms_ = 0;
        fishing_waiting_ = false;
        fishing_reaction_pending_ = false;
        AutomationSettings settings = Settings();
        settings.quick_mode = QuickMode::None;
        settings.farm_enabled = false;
        settings.hp_enabled = false;
        settings.sp_enabled = false;
        settings.pickup_enabled = false;
        settings.pull_enabled = false;
        settings.auto_respawn = false;
        settings.fishing_enabled = false;
        settings.auto_message_enabled = false;
        settings.wallhack = false;
        settings.movement_speed_enabled = false;
        settings.attack_speed_enabled = false;
        settings.no_knockback = false;
        for (SkillSetting& skill : settings.skills) skill.enabled = false;
        UpdateSettings(settings);
        AddLog(3, "ACIL DURDURMA (F10): tum otomasyon ve bellek degisiklikleri durduruldu.");
        (void)now_ms;
    }
    was_f10_down_ = f10_down;
}

void BotController::WorkerMain() {
    while (!stop_.load()) {
        const std::uint64_t now = TickMs();
        HandleEmergency(now);
        RefreshProcesses(now);
        MaintainConnection(now);
        if (bridge_.IsConnected()) {
            ProcessUiRequests();
            ApplyMemorySettings(now);
            GameFrame frame_copy{};
            {
                std::lock_guard<std::mutex> lock(mutex_);
                frame_copy = frame_;
            }
            RunAutomation(frame_copy, now);
        } else {
            SetAutomationStatus("Oyun araniyor");
        }
        input_.Update();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    input_.Update();
}

} // namespace gmb::host
