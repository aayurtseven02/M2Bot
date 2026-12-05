#include "scanner/retry_policy.h"

#include <algorithm>
#include <cmath>

namespace ara {

const char* ToString(OffsetMode mode) {
    return (mode == OffsetMode::Fallback) ? "fallback" : "primary";
}

RetryPolicy::RetryPolicy(const RetryConfig& config) {
    SetConfig(config);
}

void RetryPolicy::SetConfig(const RetryConfig& config) {
    m_config = config;

    // Savunmaci sinirlama: bozuk JSON degerleri sonsuz dongu uretmesin.
    m_config.baseDelayMs = std::max<uint32_t>(10u, std::min<uint32_t>(60000u, config.baseDelayMs));
    m_config.maxDelayMs = std::max<uint32_t>(m_config.baseDelayMs,
                                             std::min<uint32_t>(600000u, config.maxDelayMs));
    m_config.backoffMultiplier = std::max(1.0, std::min(10.0, config.backoffMultiplier));
    m_config.switchAfterConsecutiveFailures =
        std::max<uint32_t>(1u, std::min<uint32_t>(1000u, config.switchAfterConsecutiveFailures));
    m_config.maxJitterMs = std::min<uint32_t>(60000u, config.maxJitterMs);
    m_rng.seed(config.seed != 0 ? config.seed : 0x5EED1234u);
}

RetryConfig RetryPolicy::FromSettings(const RetrySettings& settings) {
    RetryConfig config;
    config.maxAttempts = settings.maxAttempts;
    config.baseDelayMs = settings.baseDelayMs;
    config.maxDelayMs = settings.maxDelayMs;
    config.backoffMultiplier = settings.backoffMultiplier;
    config.switchAfterConsecutiveFailures = settings.switchAfterConsecutiveFailures;
    config.allowFallback = settings.allowFallback;
    config.maxJitterMs = settings.maxJitterMs;
    return config;
}

bool RetryPolicy::ValidateConfig(const RetryConfig& config, std::string& error) {
    error.clear();
    if (config.baseDelayMs < 10 || config.baseDelayMs > 60000) {
        error = "baseDelayMs 10..60000 araliginda olmali";
        return false;
    }
    if (config.maxDelayMs < config.baseDelayMs || config.maxDelayMs > 600000) {
        error = "maxDelayMs >= baseDelayMs ve <= 600000 olmali";
        return false;
    }
    if (!std::isfinite(config.backoffMultiplier) || config.backoffMultiplier < 1.0 ||
        config.backoffMultiplier > 10.0) {
        error = "backoffMultiplier 1..10 araliginda olmali";
        return false;
    }
    if (config.switchAfterConsecutiveFailures == 0 ||
        config.switchAfterConsecutiveFailures > 1000) {
        error = "switchAfterConsecutiveFailures 1..1000 araliginda olmali";
        return false;
    }
    return true;
}

uint32_t RetryPolicy::Jitter() {
    if (m_config.maxJitterMs == 0) {
        return 0;
    }
    // minstd_rand deterministik; sabit tohumla testler tekrarlanabilir.
    const uint32_t range = m_config.maxJitterMs;
    return static_cast<uint32_t>(m_rng() % (range + 1u));
}

bool RetryPolicy::Exhausted(const RetryState& state) const {
    if (m_config.maxAttempts == 0) {
        return false;
    }
    return state.consecutiveFailures >= m_config.maxAttempts;
}

void RetryPolicy::OnSuccess(RetryState& state) {
    state.consecutiveFailures = 0;
    state.attempt = 0;
    state.lastDelayMs = 0;
    ++state.totalSuccesses;
}

uint32_t RetryPolicy::OnFailure(RetryState& state, bool& switched, std::string& note) {
    switched = false;
    note.clear();

    ++state.consecutiveFailures;
    ++state.totalFailures;
    ++state.attempt;

    // Ustel geri cekilme: base * multiplier^(attempt-1), maxDelay ile sinirli.
    const double exponent = static_cast<double>(state.attempt - 1);
    double delay = static_cast<double>(m_config.baseDelayMs) *
                   std::pow(m_config.backoffMultiplier, exponent);
    if (!std::isfinite(delay)) {
        delay = static_cast<double>(m_config.maxDelayMs);
    }
    delay = std::min<double>(delay, static_cast<double>(m_config.maxDelayMs));
    delay += static_cast<double>(Jitter());

    uint32_t delayMs = static_cast<uint32_t>(std::min<double>(delay, 600000.0));
    delayMs = std::max<uint32_t>(delayMs, 1u);
    state.lastDelayMs = delayMs;

    if (m_config.allowFallback && state.mode == OffsetMode::Primary &&
        state.consecutiveFailures >= m_config.switchAfterConsecutiveFailures) {
        state.mode = OffsetMode::Fallback;
        state.consecutiveFailures = 0;
        state.attempt = 0;
        ++state.switchedCount;
        switched = true;
        note = "ard arda hatalar nedeniyle yedek offset profiline gecildi";
    } else if (state.mode == OffsetMode::Fallback &&
               state.consecutiveFailures >= m_config.switchAfterConsecutiveFailures) {
        note = "yedek profil de basarisiz; geri cekilme suruyor";
    }

    return delayMs;
}

void RetryPolicy::ForceMode(RetryState& state, OffsetMode mode) {
    state.mode = mode;
    state.attempt = 0;
    state.consecutiveFailures = 0;
}

void RetryPolicy::Reset(RetryState& state, OffsetMode mode) {
    state = RetryState();
    state.mode = mode;
}

} // namespace ara
