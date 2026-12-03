#include "state_store.h"

#include <algorithm>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace gmb {

HostState StateStore::Snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return state_;
}

void StateStore::UpdateTelemetry(const BridgeTelemetry& telemetry) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.telemetry = telemetry;
}

void StateStore::SetConnected(bool connected) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_.ipc_connected != connected) {
        state_.ipc_connected = connected;
        if (connected) {
            // Yeni DLL ornegi olay sequence degerlerini sifirdan baslatir.
            state_.last_event_sequence = 0;
            state_.events.clear();
        }
        state_.notice = connected ? "IPC baglantisi kuruldu" : "IPC baglantisi koptu";
    }
}

void StateStore::AddEvents(const std::vector<SharedEvent>& events, bool store_events) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const SharedEvent& event : events) {
        if (event.sequence <= state_.last_event_sequence) continue;
        if (store_events) {
            state_.events.push_back(event);
        }
        state_.last_event_sequence = event.sequence;
    }
    constexpr std::size_t kMaximumEvents = 200;
    if (state_.events.size() > kMaximumEvents) {
        state_.events.erase(state_.events.begin(),
                            state_.events.end() - static_cast<std::ptrdiff_t>(kMaximumEvents));
    }
}

void StateStore::SetHealth(const HealthReport& health) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.health = health;
}

void StateStore::SetConfigPath(const std::string& path) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.config_path = path;
}

void StateStore::SetNotice(const std::string& notice) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.notice = notice;
}

void StateStore::ClearEvents() {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.events.clear();
}

} // namespace gmb