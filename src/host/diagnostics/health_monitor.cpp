#include "health_monitor.h"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <string>
#include <thread>

namespace gmb {
namespace {

std::uint64_t NowMs() {
    return static_cast<std::uint64_t>(GetTickCount64());
}

bool IsProcessAlive(DWORD process_id, bool& known) {
    known = process_id != 0;
    if (!known) return false;
    HANDLE process = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process_id);
    if (process == nullptr) {
        return false;
    }
    const DWORD wait = WaitForSingleObject(process, 0);
    CloseHandle(process);
    return wait == WAIT_TIMEOUT;
}

} // namespace

HealthMonitor::HealthMonitor(StateStore& store, DWORD target_process_id)
    : store_(store), target_process_id_(target_process_id) {}

HealthMonitor::~HealthMonitor() {
    Stop();
}

bool HealthMonitor::Start() {
    if (running_.load()) return true;
    stop_requested_.store(false);
    try {
        thread_ = std::thread(&HealthMonitor::Run, this);
    } catch (...) {
        running_.store(false);
        return false;
    }
    return true;
}

void HealthMonitor::Stop() {
    stop_requested_.store(true);
    wake_.notify_all();
    if (thread_.joinable()) {
        thread_.join();
    }
    running_.store(false);
}

HealthReport HealthMonitor::CheckNow() {
    const HostState state = store_.Snapshot();
    const std::uint64_t now = NowMs();
    HealthReport report{};
    report.ipc_connected = state.ipc_connected;
    report.process_known = target_process_id_ != 0;
    report.process_alive = IsProcessAlive(target_process_id_, report.process_known);

    if (state.telemetry.heartbeat_ms == 0 || now < state.telemetry.heartbeat_ms) {
        report.heartbeat_age_ms = 0;
    } else {
        report.heartbeat_age_ms = now - state.telemetry.heartbeat_ms;
    }
    if (state.telemetry.creature.timestamp_ms == 0 || now < state.telemetry.creature.timestamp_ms) {
        report.sample_age_ms = 0;
    } else {
        report.sample_age_ms = now - state.telemetry.creature.timestamp_ms;
    }

    const bool heartbeat_ok = state.telemetry.heartbeat_ms != 0 && report.heartbeat_age_ms <= 3000;
    const bool process_ok = !report.process_known || report.process_alive;
    report.healthy = report.ipc_connected && process_ok && heartbeat_ok &&
                     state.telemetry.state != BridgeState::Error;

    if (!report.ipc_connected) {
        report.message = "IPC bekleniyor";
    } else if (!process_ok) {
        report.message = "Hedef surec kapandi veya erisilemiyor";
    } else if (!heartbeat_ok) {
        report.message = "DLL heartbeat zaman asimina ugradi";
    } else if (state.telemetry.state == BridgeState::Error) {
        report.message = "DLL hata durumunda; retry suruyor";
    } else if (state.telemetry.creature.valid == 0) {
        report.message = "Heartbeat saglikli, canli veri gecersiz";
    } else {
        report.message = "Saglikli";
    }
    return report;
}

void HealthMonitor::Run() {
    running_.store(true);
    while (!stop_requested_.load()) {
        const HealthReport report = CheckNow();
        store_.SetHealth(report);
        std::unique_lock<std::mutex> lock(mutex_);
        wake_.wait_for(lock, std::chrono::milliseconds(500), [this]() {
            return stop_requested_.load();
        });
    }
    running_.store(false);
}

} // namespace gmb