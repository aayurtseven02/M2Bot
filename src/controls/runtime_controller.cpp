#include "controls/runtime_controller.h"

#include "math/angle_math.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <utility>

namespace ara {
namespace {

using Clock = std::chrono::steady_clock;

uint64_t ElapsedMs(Clock::time_point from, Clock::time_point to) {
    if (to < from) {
        return 0;
    }
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(to - from).count());
}

std::string JoinErrors(const std::vector<std::string>& errors) {
    std::string joined;
    for (const std::string& error : errors) {
        if (!joined.empty()) {
            joined += "; ";
        }
        joined += error;
    }
    return joined;
}

} // namespace

const char* ToString(ControllerState state) {
    switch (state) {
        case ControllerState::Idle: return "idle";
        case ControllerState::Running: return "running";
        case ControllerState::Paused: return "paused";
        case ControllerState::Faulted: return "faulted";
        case ControllerState::ShuttingDown: return "shutting-down";
        case ControllerState::Stopped: return "stopped";
    }
    return "unknown";
}

RuntimeController::RuntimeController(AppSettings& settings,
                                     OffsetsConfig& offsets,
                                     FileLogger& logger,
                                     ScanCallback scan,
                                     AimOutputCallback aimOutput)
    : m_settings(settings),
      m_offsets(offsets),
      m_logger(logger),
      m_scan(std::move(scan)),
      m_aimOutput(std::move(aimOutput)) {
    m_retryPolicy.SetConfig(RetryPolicy::FromSettings(settings.retry));
    RetryPolicy::Reset(m_retryState);
    m_status.state = ControllerState::Idle;
    m_status.offsetMode = m_retryState.mode;
}

RuntimeController::~RuntimeController() {
    SafeShutdown();
}

bool RuntimeController::Start(std::string& error) {
    error.clear();

    std::lock_guard<std::mutex> scanLock(m_scanMutex);
    if (m_worker.joinable()) {
        error = "denetleyici zaten calisiyor";
        return false;
    }
    if (!m_scan) {
        error = "tarama fonksiyonu tanimsiz";
        return false;
    }

    const SettingsValidation settingsCheck = ValidateSettings(m_settings);
    if (!settingsCheck.ok) {
        error = "ayarlar gecersiz: " + JoinErrors(settingsCheck.errors);
        return false;
    }
    const OffsetValidation offsetsCheck = EntityValidator::ValidateOffsets(m_offsets);
    for (const std::string& warning : offsetsCheck.warnings) {
        m_logger.Log(LogLevel::Warn, "config", warning);
    }
    if (!offsetsCheck.ok) {
        error = "offset konfigurasyonu gecersiz: " + JoinErrors(offsetsCheck.errors);
        return false;
    }

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_retryPolicy.SetConfig(RetryPolicy::FromSettings(m_settings.retry));
        RetryPolicy::Reset(m_retryState);
        const OffsetMode previousMode = m_status.offsetMode;
        m_status = ControllerStatus();
        m_status.offsetMode = previousMode;
    }

    m_stopRequested.store(false);
    m_paused.store(false);
    m_scanRequested.store(false);
    m_workerDone.store(false);
    m_shutdownOnce.store(false);
    m_startedAt = Clock::now();
    m_state.store(ControllerState::Running);

    m_logger.Logf(LogLevel::Info, "controller",
                  "baslatildi (profil=%s, refresh=%d Hz, maxEntities=%u)",
                  m_offsets.profileName.c_str(), m_settings.runtime.refreshHz,
                  static_cast<unsigned>(m_settings.runtime.maxEntities));

    m_worker = std::thread(&RuntimeController::WorkerLoop, this);
    return true;
}

void RuntimeController::WorkerLoop() {
    m_logger.Log(LogLevel::Info, "controller", "worker thread calisiyor");

    while (!m_stopRequested.load(std::memory_order_relaxed)) {
        if (m_paused.load(std::memory_order_relaxed)) {
            // Faulted durumu duraklatmada korunur (kullanici mudahalesi gerekir).
            if (m_state.load() != ControllerState::Faulted) {
                m_state.store(ControllerState::Paused);
            }
            WaitFor(std::chrono::milliseconds(50));
            continue;
        }
        m_state.store(ControllerState::Running);
        m_scanRequested.exchange(false);

        OffsetMode mode = OffsetMode::Primary;
        int refreshHz = 30;
        uint32_t radarEvery = 30;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            mode = m_retryState.mode;
            refreshHz = std::max(1, std::min(500, m_settings.runtime.refreshHz));
            radarEvery = static_cast<uint32_t>(
                std::max(0, m_settings.runtime.radarLogEveryFrames));
        }
        (void)radarEvery;

        const OffsetProfile& profile =
            m_offsets.ActiveProfile(mode == OffsetMode::Fallback);

        WorldSnapshot snapshot;
        std::string scanError;
        if (!m_scan(profile, snapshot, scanError)) {
            if (scanError.empty()) {
                scanError = "bilinmeyen tarama hatasi";
            }
            HandleFailure(scanError);
            continue;
        }

        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_retryPolicy.OnSuccess(m_retryState);
        }

        const uint64_t uptime = ElapsedMs(m_startedAt, Clock::now());
        ProcessSnapshot(snapshot, uptime);

        const int frameMs = std::max(1, 1000 / refreshHz);
        WaitFor(std::chrono::milliseconds(frameMs));
    }

    m_state.store(ControllerState::Stopped);
    m_workerDone.store(true);
    m_wake.notify_all();
    m_logger.Log(LogLevel::Info, "controller", "worker thread sonlandi");
}

void RuntimeController::WaitFor(std::chrono::milliseconds duration) {
    std::unique_lock<std::mutex> lock(m_wakeMutex);
    m_wake.wait_for(lock, duration, [this]() {
        return m_stopRequested.load(std::memory_order_relaxed);
    });
}

void RuntimeController::HandleFailure(const std::string& error) {
    bool switched = false;
    std::string note;
    uint32_t delayMs = 0;
    bool exhausted = false;
    uint64_t failedFrames = 0;

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        delayMs = m_retryPolicy.OnFailure(m_retryState, switched, note);
        exhausted = m_retryPolicy.Exhausted(m_retryState);

        m_status.failedFrames += 1;
        m_status.lastError = error;
        m_status.offsetMode = m_retryState.mode;
        m_status.consecutiveFailures = m_retryState.consecutiveFailures;
        m_status.lastDelayMs = delayMs;
        failedFrames = m_status.failedFrames;
    }

    // Log firtinasi olmamasi icin her 10 hatada bir ayrintili kayit.
    if (failedFrames <= 3 || (failedFrames % 10) == 0) {
        m_logger.Logf(LogLevel::Warn, "controller", "tarama hatasi (#%llu): %s",
                      static_cast<unsigned long long>(failedFrames), error.c_str());
    }
    if (switched) {
        m_logger.Log(LogLevel::Warn, "controller",
                     note + " -> mod: " + ToString(m_retryState.mode));
    } else if (!note.empty() && (failedFrames % 10) == 0) {
        m_logger.Log(LogLevel::Warn, "controller", note);
    }

    if (exhausted) {
        m_paused.store(true);
        m_state.store(ControllerState::Faulted);
        m_logger.Logf(LogLevel::Critical, "controller",
                      "deneme siniri asildi (%s); denetleyici duraklatildi",
                      error.c_str());
        return;
    }

    WaitFor(std::chrono::milliseconds(delayMs));
}

void RuntimeController::ProcessSnapshot(const WorldSnapshot& snapshot, uint64_t uptimeMs) {
    AimSettings aimSettings;
    RadarSettings radarSettings;
    int radarEvery = 0;
    uint64_t frame = 0;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        aimSettings = m_settings.aim;
        radarSettings = m_settings.radar;
        radarEvery = std::max(0, m_settings.runtime.radarLogEveryFrames);
        frame = m_status.frames + 1;
        m_status.frames = frame;
    }

    uint32_t enemies = 0;
    for (size_t i = 0; i < snapshot.count; ++i) {
        const EntitySnapshot& entity = snapshot.entities[i];
        if (entity.valid && entity.enemy && entity.alive) {
            ++enemies;
        }
    }

    // --- Aim cozumleme ---
    math::AimSolution best;
    best.reason = aimSettings.enabled ? math::AimRejectReason::NoTarget
                                      : math::AimRejectReason::Disabled;
    if (aimSettings.enabled) {
        math::AimParams params;
        params.enabled = aimSettings.enabled;
        params.fovDegrees = aimSettings.fovDegrees;
        params.smoothing = aimSettings.smoothing;
        params.maxDistance = aimSettings.maxDistance;
        params.minDistance = aimSettings.minDistance;
        params.maxStepDegrees = aimSettings.maxStepDegrees;
        params.invertPitch = aimSettings.invertPitch;

        for (size_t i = 0; i < snapshot.count; ++i) {
            const EntitySnapshot& entity = snapshot.entities[i];
            if (!entity.valid || !entity.enemy || !entity.alive) {
                continue;
            }
            Vector3 target = entity.position;
            if (aimSettings.predictive) {
                target = math::AimSolver::PredictPosition(entity.position, entity.velocity,
                                                          aimSettings.predictionSeconds);
            }
            const math::AimSolution solution = m_aimSolver.Solve(
                snapshot.local.eyePosition, snapshot.local.viewAngles, target, params);
            if (!solution.valid) {
                if (!best.valid && best.reason == math::AimRejectReason::NoTarget) {
                    best.reason = solution.reason;
                }
                continue;
            }
            if (!best.valid || solution.fovDeltaDegrees < best.fovDeltaDegrees) {
                best = solution;
            }
        }
    }

    if (best.valid && m_aimOutput) {
        m_aimOutput(best);
    }

    // --- Radar izdusumu ---
    std::string radarText;
    bool radarOk = false;
    RadarFrame radarFrame;
    if (radarSettings.enabled) {
        std::string radarError;
        radarOk = m_projection.Project(snapshot, radarSettings, radarFrame, radarError);
        if (!radarOk && (frame % 30) == 1) {
            m_logger.Log(LogLevel::Warn, "radar",
                         "izdusum basarisiz: " + radarError);
        }
    }

    if (radarOk && radarEvery > 0 &&
        (frame % static_cast<uint64_t>(radarEvery)) == 0) {
        radarText = m_renderer.RenderAscii(radarFrame);
    }

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_status.entities = static_cast<uint32_t>(snapshot.count);
        m_status.enemies = enemies;
        m_status.localTeam = snapshot.local.team;
        m_status.localPosition = snapshot.local.position;
        m_status.viewAngles = snapshot.local.viewAngles;
        m_status.aimValid = best.valid;
        m_status.aimReason = best.reason;
        m_status.aimFovDelta = best.fovDeltaDegrees;
        m_status.aimDistance = best.distance;
        m_status.lastError.clear();
        m_status.uptimeMs = uptimeMs;
        if (!radarText.empty()) {
            m_status.lastRadar = radarText;
        }
    }

    if (!radarText.empty()) {
        // Radar cercevesini satir satir logla; boylece log dosyasinda da
        // okunabilir kalir (logger yeni satirlari tekillestirir).
        m_logger.Logf(LogLevel::Info, "radar",
                      "kare=%llu varlik=%u dusman=%u menzil=%.0f",
                      static_cast<unsigned long long>(frame),
                      static_cast<unsigned>(snapshot.count),
                      static_cast<unsigned>(enemies),
                      static_cast<double>(radarSettings.range));
    }
}

ControllerStatus RuntimeController::Status() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    ControllerStatus status = m_status;
    status.state = m_state.load();
    status.offsetMode = m_retryState.mode;
    if (status.state != ControllerState::Idle && status.state != ControllerState::Stopped) {
        status.uptimeMs = ElapsedMs(m_startedAt, Clock::now());
    }
    return status;
}

RetryState RuntimeController::RetrySnapshot() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_retryState;
}

void RuntimeController::SetAimOutput(AimOutputCallback callback) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_aimOutput = std::move(callback);
}

bool RuntimeController::IsRunning() const {
    return m_worker.joinable() && !m_stopRequested.load();
}

bool RuntimeController::IsPaused() const {
    return m_paused.load();
}

void RuntimeController::Pause() {
    if (!m_worker.joinable()) {
        return;
    }
    m_paused.store(true);
    m_state.store(ControllerState::Paused);
    m_logger.Log(LogLevel::Info, "controller", "duraklatildi");
}

void RuntimeController::Resume() {
    if (!m_worker.joinable()) {
        return;
    }
    m_paused.store(false);
    m_state.store(ControllerState::Running);
    m_wake.notify_all();
    m_logger.Log(LogLevel::Info, "controller", "devam ediyor");
}

void RuntimeController::StopInternal() {
    m_stopRequested.store(true);
    m_wake.notify_all();

    if (!m_worker.joinable()) {
        m_state.store(ControllerState::Stopped);
        return;
    }

    int timeoutMs = m_settings.runtime.safeShutdownTimeoutMs;
    if (timeoutMs < 100) {
        timeoutMs = 100;
    }
    if (timeoutMs > 60000) {
        timeoutMs = 60000;
    }

    bool finished = false;
    {
        std::unique_lock<std::mutex> lock(m_wakeMutex);
        finished = m_wake.wait_for(lock, std::chrono::milliseconds(timeoutMs),
                                   [this]() {
                                       return m_workerDone.load(std::memory_order_relaxed);
                                   });
    }

    if (finished) {
        if (m_worker.joinable()) {
            m_worker.join();
        }
        m_state.store(ControllerState::Stopped);
        m_logger.Log(LogLevel::Info, "controller", "durduruldu");
    } else {
        // Thread zaman asiminda bitmedi: kaynak sizintisi yerine ayir ve
        // kritik kayit birak. Program kapanisini bloklamayiz.
        m_logger.Log(LogLevel::Critical, "controller",
                     "guvenli durdurma zaman asimi; thread ayriliyor");
        m_worker.detach();
        m_state.store(ControllerState::Stopped);
    }

    m_shutdownOnce.store(false);
    m_workerDone.store(false);
    m_stopRequested.store(false);
    m_paused.store(false);
}

void RuntimeController::Stop() {
    StopInternal();
}

void RuntimeController::SafeShutdown() {
    bool expected = false;
    if (!m_shutdownOnce.compare_exchange_strong(expected, true)) {
        return;
    }
    m_state.store(ControllerState::ShuttingDown);
    m_logger.Log(LogLevel::Info, "controller", "guvenli kapanis baslatildi");
    m_logger.Flush();
    StopInternal();
    m_logger.Log(LogLevel::Info, "controller", "guvenli kapanis tamamlandi");
    m_logger.Flush();
}

bool RuntimeController::ScanNow(std::string& error) {
    error.clear();
    if (!m_scan) {
        error = "tarama fonksiyonu tanimsiz";
        return false;
    }

    if (m_worker.joinable() && !m_stopRequested.load()) {
        // Calisirken bir sonraki kareyi zorla.
        m_scanRequested.store(true);
        m_wake.notify_all();
        m_logger.Log(LogLevel::Debug, "controller", "aninda tarama istendi");
        return true;
    }

    std::lock_guard<std::mutex> lock(m_scanMutex);
    OffsetMode mode;
    {
        std::lock_guard<std::mutex> statusLock(m_mutex);
        mode = m_retryState.mode;
    }
    const OffsetProfile& profile = m_offsets.ActiveProfile(mode == OffsetMode::Fallback);

    WorldSnapshot snapshot;
    if (!m_scan(profile, snapshot, error)) {
        if (error.empty()) {
            error = "tarama basarisiz";
        }
        m_logger.Log(LogLevel::Warn, "controller", "aninda tarama hatasi: " + error);
        return false;
    }

    const uint64_t uptime =
        (m_startedAt.time_since_epoch().count() == 0) ? 0 : ElapsedMs(m_startedAt, Clock::now());
    ProcessSnapshot(snapshot, uptime);
    return true;
}

void RuntimeController::SetOffsetMode(OffsetMode mode) {
    std::lock_guard<std::mutex> lock(m_mutex);
    RetryPolicy::ForceMode(m_retryState, mode);
    m_status.offsetMode = mode;
    m_logger.Logf(LogLevel::Info, "controller", "offset modu: %s", ToString(mode));
}

void RuntimeController::ToggleOffsetMode() {
    OffsetMode mode;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        mode = (m_retryState.mode == OffsetMode::Primary) ? OffsetMode::Fallback
                                                          : OffsetMode::Primary;
    }
    SetOffsetMode(mode);
}

OffsetMode RuntimeController::CurrentOffsetMode() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_retryState.mode;
}

bool RuntimeController::SetFov(float fovDegrees) {
    if (!std::isfinite(fovDegrees) || fovDegrees <= 0.0f || fovDegrees > 180.0f) {
        return false;
    }
    std::lock_guard<std::mutex> lock(m_mutex);
    m_settings.aim.fovDegrees = fovDegrees;
    return true;
}

bool RuntimeController::SetSmoothing(float smoothing) {
    if (!std::isfinite(smoothing) || smoothing < 0.0f || smoothing > 50.0f) {
        return false;
    }
    std::lock_guard<std::mutex> lock(m_mutex);
    m_settings.aim.smoothing = smoothing;
    return true;
}

bool RuntimeController::SetRadarScale(float scale) {
    if (!std::isfinite(scale) || scale <= 0.0f || scale > 100.0f) {
        return false;
    }
    std::lock_guard<std::mutex> lock(m_mutex);
    m_settings.radar.scale = scale;
    return true;
}

bool RuntimeController::LoadConfigs(const std::string& configDirectory, std::string& error) {
    error.clear();
    if (IsRunning()) {
        error = "konfigurasyon yuklemek icin once durdurun";
        return false;
    }

    const std::filesystem::path directory(configDirectory);
    ConfigLoader loader;

    OffsetsConfig newOffsets;
    AppSettings newSettings;
    const std::string offsetsPath = (directory / "offsets_config.json").string();
    const std::string settingsPath = (directory / "aim_radar_settings.json").string();

    if (!loader.LoadOffsets(offsetsPath, newOffsets)) {
        error = "offsets yuklenemedi: " + loader.LastError();
        return false;
    }
    for (const std::string& warning : loader.Warnings()) {
        m_logger.Log(LogLevel::Warn, "config", warning);
    }

    if (!loader.LoadSettings(settingsPath, newSettings)) {
        error = "ayarlar yuklenemedi: " + loader.LastError();
        return false;
    }
    for (const std::string& warning : loader.Warnings()) {
        m_logger.Log(LogLevel::Warn, "config", warning);
    }

    const OffsetValidation offsetCheck = EntityValidator::ValidateOffsets(newOffsets);
    if (!offsetCheck.ok) {
        error = "offset dogrulamasi basarisiz: " + JoinErrors(offsetCheck.errors);
        return false;
    }
    for (const std::string& warning : offsetCheck.warnings) {
        m_logger.Log(LogLevel::Warn, "config", warning);
    }

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_settings = newSettings;
        m_offsets = newOffsets;
        m_retryPolicy.SetConfig(RetryPolicy::FromSettings(m_settings.retry));
        RetryPolicy::Reset(m_retryState);
        m_status.lastError.clear();
    }

    m_logger.SetMinLevel(newSettings.runtime.logLevel);
    m_logger.Log(LogLevel::Info, "config",
                 "konfigurasyon yuklendi: " + offsetsPath);
    return true;
}

bool RuntimeController::SaveConfigs(const std::string& configDirectory, std::string& error) {
    error.clear();

    AppSettings settingsCopy;
    OffsetsConfig offsetsCopy;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        settingsCopy = m_settings;
        offsetsCopy = m_offsets;
    }

    const SettingsValidation settingsCheck = ValidateSettings(settingsCopy);
    if (!settingsCheck.ok) {
        error = "ayarlar gecersiz, kaydedilmedi: " + JoinErrors(settingsCheck.errors);
        return false;
    }

    const std::filesystem::path directory(configDirectory);
    ConfigLoader loader;
    if (!loader.SaveOffsets((directory / "offsets_config.json").string(), offsetsCopy)) {
        error = "offsets kaydedilemedi: " + loader.LastError();
        return false;
    }
    if (!loader.SaveSettings((directory / "aim_radar_settings.json").string(), settingsCopy)) {
        error = "ayarlar kaydedilemedi: " + loader.LastError();
        return false;
    }

    m_logger.Log(LogLevel::Info, "config", "konfigurasyon kaydedildi: " +
                                                   directory.string());
    return true;
}

void RuntimeController::ClearLog() {
    if (m_logger.Clear()) {
        m_logger.Log(LogLevel::Info, "logging", "log dosyasi temizlendi");
    } else {
        m_logger.Log(LogLevel::Warn, "logging", "log temizlenemedi: " + m_logger.LastError());
    }
}

void RuntimeController::SetLiveLog(bool enabled) {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_settings.runtime.liveTail = enabled;
    }
    m_logger.Logf(LogLevel::Info, "logging", "canli takip: %s",
                  enabled ? "acik" : "kapali");
}

bool RuntimeController::LiveLog() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_settings.runtime.liveTail;
}

std::string RuntimeController::ReadLogTail(size_t maxLines) {
    std::string tail;
    if (!m_logger.ReadTail(maxLines, tail)) {
        return "(log okunamadi)";
    }
    return tail;
}

} // namespace ara
