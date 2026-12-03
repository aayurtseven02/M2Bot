#ifndef GMB_BOT_CONTROLLER_H
#define GMB_BOT_CONTROLLER_H

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "../app_types.h"
#include "../bridge/external_bridge.h"
#include "input_service.h"

namespace gmb::host {

class IBotController {
public:
    virtual ~IBotController() = default;
    virtual bool Start(const HostMemoryProfile& profile, const std::string& log_path) = 0;
    virtual void Stop() = 0;
    virtual ControllerSnapshot Snapshot() = 0;
    virtual AutomationSettings Settings() = 0;
    virtual void UpdateSettings(const AutomationSettings& settings) = 0;
    virtual void RequestConnect(std::uint32_t pid) = 0;
    virtual void RequestRefresh() = 0;
    virtual void TriggerEmergencyStop() = 0;
    virtual void ClearEmergencyStop() = 0;
    virtual void RequestTeleport(float x, float y) = 0;
    virtual void RequestMapDetection() = 0;
};

class BotController final : public IBotController {
public:
    BotController(IMemoryBridge& bridge, IInputService& input);
    ~BotController() override;

    BotController(const BotController&) = delete;
    BotController& operator=(const BotController&) = delete;

    bool Start(const HostMemoryProfile& profile, const std::string& log_path) override;
    void Stop() override;
    ControllerSnapshot Snapshot() override;
    AutomationSettings Settings() override;
    void UpdateSettings(const AutomationSettings& settings) override;
    void RequestConnect(std::uint32_t pid) override;
    void RequestRefresh() override;
    void TriggerEmergencyStop() override;
    void ClearEmergencyStop() override;
    void RequestTeleport(float x, float y) override;
    void RequestMapDetection() override;

private:
    void WorkerMain();
    void AddLog(int level, const std::string& text);
    void OpenLog(const std::string& path);
    void CloseLog();
    void RefreshProcesses(std::uint64_t now_ms);
    void MaintainConnection(std::uint64_t now_ms);
    void ApplyMemorySettings(std::uint64_t now_ms);
    void RunAutomation(const GameFrame& frame, std::uint64_t now_ms);
    void HandleEmergency(std::uint64_t now_ms);
    void ProcessUiRequests();
    const Entity* SelectTarget(const AutomationSettings& settings,
                               const GameFrame& frame) const;
    void MoveToward(const GameFrame& frame, const Entity& target,
                    std::uint64_t now_ms);
    bool AutomationPaused(std::uint64_t now_ms) const;
    int RandomBetween(int minimum, int maximum);
    void SetAutomationStatus(const std::string& text);

    IMemoryBridge& bridge_;
    IInputService& input_;
    HostMemoryProfile profile_{};
    std::thread worker_;
    std::atomic<bool> stop_{false};
    std::atomic<bool> started_{false};
    std::atomic<bool> refresh_requested_{true};
    std::atomic<std::uint32_t> connect_requested_{0};
    std::atomic<bool> emergency_requested_{false};

    mutable std::mutex mutex_;
    AutomationSettings settings_{};
    GameFrame frame_{};
    std::vector<ProcessClient> processes_;
    std::deque<LogLine> logs_;
    std::atomic<bool> emergency_stopped_{false};
    std::atomic<bool> player_pause_active_{false};
    int fishing_count_ = 0;
    std::uint64_t reconnect_count_ = 0;
    std::string automation_status_ = "Hazir";
    std::string detected_map_key_;

    std::mutex teleport_mutex_;
    bool teleport_pending_ = false;
    float teleport_x_ = 0.0F;
    float teleport_y_ = 0.0F;
    std::atomic<bool> map_detection_requested_{false};

    FILE* log_file_ = nullptr;

    std::uint64_t last_process_scan_ms_ = 0;
    std::uint64_t last_connect_attempt_ms_ = 0;
    std::uint32_t preferred_pid_ = 0;
    bool was_connected_ = false;
    bool last_hp_valid_ = false;
    bool last_sp_valid_ = false;
    std::string last_character_;

    AutomationSettings applied_settings_{};
    bool have_applied_settings_ = false;
    std::uint64_t next_mod_apply_ms_ = 0;
    std::string last_mod_messages_[4];

    std::uint64_t next_hp_ms_ = 0;
    std::uint64_t next_sp_ms_ = 0;
    std::uint64_t next_pickup_ms_ = 0;
    std::uint64_t next_pull_ms_ = 0;
    std::uint64_t next_attack_ms_ = 0;
    std::uint64_t next_move_ms_ = 0;
    std::uint64_t next_skill_ms_[10]{};
    std::uint64_t next_respawn_ms_ = 0;
    std::uint64_t death_since_ms_ = 0;
    std::uint64_t next_fish_cast_ms_ = 0;
    std::uint64_t next_fish_hook_ms_ = 0;
    std::uint64_t fish_react_at_ms_ = 0;
    bool fishing_waiting_ = false;
    bool fishing_reaction_pending_ = false;
    std::uint64_t next_message_ms_ = 0;
    std::uint64_t next_player_alert_ms_ = 0;
    std::uint64_t player_pause_until_ms_ = 0;

    bool was_f10_down_ = false;
    std::mt19937 random_{};
};

} // namespace gmb::host

#endif
