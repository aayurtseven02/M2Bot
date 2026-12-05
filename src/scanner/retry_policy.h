// ApexRadarAim Suite - Akilli retry / fallback stratejisi
// ---------------------------------------------------------------------------
// Okuma veya dogrulama basarisiz oldugunda:
//   1) Ustel geri cekilme (exponential backoff) + sinirli jitter uygulanir.
//   2) Ard arda `switchAfterConsecutiveFailures` hata sonrasi, yapilandirilmissa
//      yedek offset profiline gecirilir (OffsetMode::Primary -> Fallback).
//   3) Basarili bir karede sayaclar sifirlanir ve mod geri alinmaz; boylece
//      profil "yapiskan" kalir (gereksiz salinim onlenir).
// Tasarim deterministiktir: ayni tohum (seed) ayni gecikme dizisini uretir,
// bu da birim testlerinde dogrulanabilirlik saglar.
// ---------------------------------------------------------------------------
#pragma once

#include "config/settings.h"

#include <cstdint>
#include <random>
#include <string>

namespace ara {

enum class OffsetMode : uint32_t {
    Primary = 0,
    Fallback = 1
};

const char* ToString(OffsetMode mode);

struct RetryConfig {
    uint32_t maxAttempts = 0; // 0 = sinirsiz
    uint32_t baseDelayMs = 250;
    uint32_t maxDelayMs = 5000;
    double backoffMultiplier = 1.8;
    uint32_t switchAfterConsecutiveFailures = 3;
    bool allowFallback = true;
    uint32_t maxJitterMs = 120;
    uint32_t seed = 0x5EED1234u;
};

struct RetryState {
    OffsetMode mode = OffsetMode::Primary;
    uint32_t attempt = 0;               // ardisik deneme sayaci
    uint32_t consecutiveFailures = 0;
    uint64_t totalFailures = 0;
    uint64_t totalSuccesses = 0;
    uint32_t switchedCount = 0;
    uint32_t lastDelayMs = 0;
};

class RetryPolicy {
public:
    RetryPolicy() = default;
    explicit RetryPolicy(const RetryConfig& config);

    void SetConfig(const RetryConfig& config);
    const RetryConfig& Config() const { return m_config; }

    static RetryConfig FromSettings(const RetrySettings& settings);

    // Basarili kare: sayaclar sifirlanir.
    void OnSuccess(RetryState& state);

    // Basarisiz kare: gecikmeyi hesaplar. `switched` true ise mod degisti.
    // Donen deger, bu denemenin gecikmesi (ms).
    uint32_t OnFailure(RetryState& state, bool& switched, std::string& note);

    // Deneme sinirina ulasildi mi? (maxAttempts == 0 -> sinirsiz)
    bool Exhausted(const RetryState& state) const;

    // Manuel mod degistirme (kullanici arayuzu / test).
    static void ForceMode(RetryState& state, OffsetMode mode);
    static void Reset(RetryState& state, OffsetMode mode = OffsetMode::Primary);

    static bool ValidateConfig(const RetryConfig& config, std::string& error);

private:
    uint32_t Jitter();
    RetryConfig m_config;
    std::minstd_rand m_rng { 0x5EED1234u };
};

} // namespace ara
