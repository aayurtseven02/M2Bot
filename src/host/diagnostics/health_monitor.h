#ifndef GMB_HEALTH_MONITOR_H
#define GMB_HEALTH_MONITOR_H

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>

#include "../core/state_store.h"

namespace gmb {

class HealthMonitor {
public:
    HealthMonitor(StateStore& store, DWORD target_process_id);
    ~HealthMonitor();

    HealthMonitor(const HealthMonitor&) = delete;
    HealthMonitor& operator=(const HealthMonitor&) = delete;

    bool Start();
    void Stop();
    HealthReport CheckNow();

private:
    void Run();

    StateStore& store_;
    DWORD target_process_id_ = 0;
    std::atomic<bool> stop_requested_{false};
    std::atomic<bool> running_{false};
    std::mutex mutex_;
    std::condition_variable wake_;
    std::thread thread_;
};

} // namespace gmb

#endif