#ifndef GMB_STATE_STORE_H
#define GMB_STATE_STORE_H

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "../../dll/transport/shared_snapshot.h"

namespace gmb {

struct HealthReport {
    bool ipc_connected = false;
    bool process_known = false;
    bool process_alive = false;
    bool healthy = false;
    std::uint64_t heartbeat_age_ms = 0;
    std::uint64_t sample_age_ms = 0;
    std::string message = "Baslatilmadi";
};

struct HostState {
    BridgeTelemetry telemetry{};
    HealthReport health{};
    std::vector<SharedEvent> events;
    std::uint64_t last_event_sequence = 0;
    bool ipc_connected = false;
    std::string config_path;
    std::string notice;
};

class StateStore {
public:
    HostState Snapshot() const;
    void UpdateTelemetry(const BridgeTelemetry& telemetry);
    void SetConnected(bool connected);
    void AddEvents(const std::vector<SharedEvent>& events, bool store_events = true);
    void SetHealth(const HealthReport& health);
    void SetConfigPath(const std::string& path);
    void SetNotice(const std::string& notice);
    void ClearEvents();

private:
    mutable std::mutex mutex_;
    HostState state_{};
};

} // namespace gmb

#endif