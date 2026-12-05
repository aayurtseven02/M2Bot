// ApexRadarAim Suite - Calisma zamani ayarlari
// ---------------------------------------------------------------------------
// Aim / radar / runtime / retry parametreleri burada toplanir. Degerler
// `config/aim_radar_settings.json` dosyasindan yuklenir ve yukleme sirasinda
// aralik kontrollerinden gecirilir (ConfigLoader + RuntimeController).
// ---------------------------------------------------------------------------
#pragma once

#include "logging/file_logger.h" // LogLevel

#include <cstdint>
#include <string>
#include <vector>

namespace ara {

// Nisan alinacak kemik.
enum class BoneTarget : uint32_t {
    Head = 0,
    Chest = 1,
    Pelvis = 2
};

const char* ToString(BoneTarget bone);
bool ParseBoneTarget(const std::string& text, BoneTarget& out);

struct AimSettings {
    bool enabled = true;
    float fovDegrees = 8.0f;
    float smoothing = 3.0f;
    float maxDistance = 250.0f;
    float minDistance = 1.0f;
    float maxStepDegrees = 25.0f;
    bool invertPitch = false;
    bool predictive = true;
    float predictionSeconds = 0.02f;
    BoneTarget bone = BoneTarget::Head;
};

struct RadarSettings {
    bool enabled = true;
    int width = 61;
    int height = 31;
    float scale = 0.12f;
    float range = 250.0f;
    bool rotateWithPlayer = true;
    bool showTeam = true;
    bool showDead = false;
    bool clampToEdge = true;
    bool drawGrid = true;
    std::string glyphEnemy = "E";
    std::string glyphTeam = "T";
};

struct RuntimeSettings {
    int refreshHz = 30;
    uint32_t maxEntities = 512;
    bool liveTail = true;
    LogLevel logLevel = LogLevel::Info;
    std::string logPath = "logs/apexradar_suite.log";
    int radarLogEveryFrames = 30;
    int safeShutdownTimeoutMs = 1500;
};

// RetryPolicy'nin JSON karsiligi. 0 deneme sayisi = sinirsiz deneme.
struct RetrySettings {
    uint32_t maxAttempts = 0;
    uint32_t baseDelayMs = 250;
    uint32_t maxDelayMs = 5000;
    double backoffMultiplier = 1.8;
    uint32_t switchAfterConsecutiveFailures = 3;
    bool allowFallback = true;
    uint32_t maxJitterMs = 120;
};

struct AppSettings {
    AimSettings aim;
    RadarSettings radar;
    RuntimeSettings runtime;
    RetrySettings retry;
};

// Ayarlarin tutarliligi (ornegin fov > 0, smoothing >= 0, radar olculeri
// pozitif). Hatalar `errors`e, kabul edilebilir ama supheli degerler
// `warnings`e yazilir.
struct SettingsValidation {
    bool ok = false;
    std::vector<std::string> errors;
    std::vector<std::string> warnings;
};

SettingsValidation ValidateSettings(const AppSettings& settings);

} // namespace ara
