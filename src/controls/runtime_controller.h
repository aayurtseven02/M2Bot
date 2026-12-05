// ApexRadarAim Suite - Calisma zamani denetleyicisi
// ---------------------------------------------------------------------------
// Sorumluluklar:
//   * Baslat / Durdur / Devam Et (thread + atomic durum bayraklari)
//   * Aninda Tarama (ScanNow)
//   * Fallback / Ana Offset Modu gecisi
//   * FOV / Smoothing / Radar olcegi ayari (canli)
//   * Config Yukle / Kaydet, Log Temizle, Canli Takip ac/kapat
//   * Guvenli Durdurma (Safe Shutdown, zaman asimli)
//
// Tarama fonksiyonu disaridan enjekte edilir (`ScanCallback`). Boylece bu
// katman Windows API'sine bagimli olmadan test edilebilir; `main.cpp`
// gercek EntityScanner + ModuleResolver dongusunu baglar.
// ---------------------------------------------------------------------------
#pragma once

#include "config/config_loader.h"
#include "config/offsets.h"
#include "config/settings.h"
#include "logging/file_logger.h"
#include "math/aim_solver.h"
#include "radar/radar_projection.h"
#include "radar/radar_renderer.h"
#include "scanner/retry_policy.h"
#include "scanner/validator.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

namespace ara {

enum class ControllerState : uint32_t {
    Idle = 0,
    Running,
    Paused,
    Faulted,
    ShuttingDown,
    Stopped
};

const char* ToString(ControllerState state);

// profile: gecerli offset profili (primary/fallback)
struct ScanCallbackResult {
    bool ok = false;
    uint32_t entities = 0;
    std::string error;
};

using ScanCallback = std::function<bool(const OffsetProfile& profile,
                                        WorldSnapshot& snapshot,
                                        std::string& error)>;

// Hedefe kilitlenme sonucu disariya aktarilir (input katmani baglanabilir).
using AimOutputCallback = std::function<void(const math::AimSolution& solution)>;

struct ControllerStatus {
    ControllerState state = ControllerState::Idle;
    OffsetMode offsetMode = OffsetMode::Primary;
    uint64_t frames = 0;
    uint64_t failedFrames = 0;
    uint32_t entities = 0;
    uint32_t enemies = 0;
    uint32_t consecutiveFailures = 0;
    uint32_t lastDelayMs = 0;
    int32_t localTeam = 0;
    Vector3 localPosition;
    ViewAngles viewAngles;
    bool aimValid = false;
    math::AimRejectReason aimReason = math::AimRejectReason::None;
    float aimFovDelta = 0.0f;
    float aimDistance = 0.0f;
    std::string lastError;
    std::string lastRadar;
    uint64_t uptimeMs = 0;
};

class RuntimeController {
public:
    RuntimeController(AppSettings& settings,
                      OffsetsConfig& offsets,
                      FileLogger& logger,
                      ScanCallback scan,
                      AimOutputCallback aimOutput = AimOutputCallback());

    ~RuntimeController();

    RuntimeController(const RuntimeController&) = delete;
    RuntimeController& operator=(const RuntimeController&) = delete;

    // --- Yasam dongusu ---
    bool Start(std::string& error);
    void Pause();
    void Resume();
    void Stop();
    void SafeShutdown();
    bool IsRunning() const;
    bool IsPaused() const;

    // Tek kare tarama. Calisirken bir sonraki kareyi zorlar, dururken
    // senkron tarama yapar.
    bool ScanNow(std::string& error);

    // --- Offset modu ---
    void SetOffsetMode(OffsetMode mode);
    void ToggleOffsetMode();
    OffsetMode CurrentOffsetMode() const;

    // --- Ayar degistirme (canli) ---
    bool SetFov(float fovDegrees);
    bool SetSmoothing(float smoothing);
    bool SetRadarScale(float scale);

    // --- Konfigurasyon ---
    bool LoadConfigs(const std::string& configDirectory, std::string& error);
    bool SaveConfigs(const std::string& configDirectory, std::string& error);

    // --- Log ---
    void ClearLog();
    void SetLiveLog(bool enabled);
    bool LiveLog() const;
    std::string ReadLogTail(size_t maxLines);

    // --- Durum ---
    ControllerStatus Status() const;
    RetryState RetrySnapshot() const;
    void SetAimOutput(AimOutputCallback callback);

private:
    void WorkerLoop();
    void WaitFor(std::chrono::milliseconds duration);
    void PerformScanLocked(const OffsetProfile& profile, uint64_t uptimeMillis);
    void ProcessSnapshot(const WorldSnapshot& snapshot, uint64_t uptimeMillis);
    void HandleFailure(const std::string& error);
    void StopInternal();

    AppSettings& m_settings;
    OffsetsConfig& m_offsets;
    FileLogger& m_logger;
    ScanCallback m_scan;
    AimOutputCallback m_aimOutput;

    std::thread m_worker;
    mutable std::mutex m_mutex;         // durum / istatistik / ayar korumasi
    std::mutex m_scanMutex;             // senkron ScanNow korumasi
    std::condition_variable m_wake;
    std::mutex m_wakeMutex;
    std::atomic<bool> m_stopRequested { false };
    std::atomic<bool> m_paused { false };
    std::atomic<bool> m_scanRequested { false };
    std::atomic<ControllerState> m_state { ControllerState::Idle };
    std::atomic<bool> m_workerDone { false };
    std::atomic<bool> m_shutdownOnce { false };

    ControllerStatus m_status;
    RetryState m_retryState;
    RetryPolicy m_retryPolicy;
    EntityValidator m_validator;
    RadarProjection m_projection;
    RadarRenderer m_renderer;
    math::AimSolver m_aimSolver;

    std::chrono::steady_clock::time_point m_startedAt {};
};

} // namespace ara
