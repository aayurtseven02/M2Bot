#include "retry_policy.h"

#include <algorithm>
#include <cstdint>

namespace gmb {

void RetryPolicy::Configure(const RuntimeSettings& settings) {
    settings_ = settings;
    if (settings_.retry_base_delay_ms == 0) settings_.retry_base_delay_ms = 100;
    if (settings_.retry_max_delay_ms < settings_.retry_base_delay_ms) {
        settings_.retry_max_delay_ms = settings_.retry_base_delay_ms;
    }
    if (settings_.failures_before_fallback == 0) settings_.failures_before_fallback = 3;
}

void RetryPolicy::Reset(ChainSelection chain) {
    chain_ = chain;
    consecutive_failures_ = 0;
    total_retries_ = 0;
    next_attempt_ms_ = 0;
}

void RetryPolicy::ForceChain(ChainSelection chain) {
    chain_ = chain;
    consecutive_failures_ = 0;
    next_attempt_ms_ = 0;
}

bool RetryPolicy::CanAttempt(std::int64_t now_ms) const {
    return now_ms >= next_attempt_ms_;
}

RetryDecision RetryPolicy::OnSuccess(std::int64_t now_ms) {
    consecutive_failures_ = 0;
    next_attempt_ms_ = now_ms + static_cast<std::int64_t>(settings_.poll_interval_ms);
    RetryDecision decision{};
    decision.chain = chain_;
    decision.state = chain_ == ChainSelection::Fallback ? BridgeState::Fallback : BridgeState::Running;
    decision.delay_ms = settings_.poll_interval_ms;
    return decision;
}

RetryDecision RetryPolicy::OnFailure(std::int64_t now_ms, bool fallback_available) {
    ++consecutive_failures_;
    ++total_retries_;

    RetryDecision decision{};
    decision.chain = chain_;
    decision.switched_chain = false;

    if (chain_ == ChainSelection::Primary && fallback_available &&
        consecutive_failures_ >= settings_.failures_before_fallback) {
        chain_ = ChainSelection::Fallback;
        decision.chain = chain_;
        decision.switched_chain = true;
        consecutive_failures_ = 0;
        next_attempt_ms_ = now_ms;
        decision.delay_ms = 0;
        decision.state = BridgeState::Fallback;
        return decision;
    }

    const std::uint32_t delay = ComputeDelay();
    next_attempt_ms_ = now_ms + static_cast<std::int64_t>(delay);
    decision.delay_ms = delay;
    decision.state = consecutive_failures_ >= settings_.max_retries_before_error
                         ? BridgeState::Error
                         : (chain_ == ChainSelection::Fallback ? BridgeState::Fallback : BridgeState::Retry);
    return decision;
}

std::uint32_t RetryPolicy::ComputeDelay() const {
    const std::uint32_t base = std::max<std::uint32_t>(settings_.retry_base_delay_ms, 10);
    const std::uint32_t maximum = std::max(settings_.retry_max_delay_ms, base);
    const std::uint32_t exponent = std::min<std::uint32_t>(
        consecutive_failures_ == 0 ? 0 : consecutive_failures_ - 1, 10);
    std::uint64_t delay = static_cast<std::uint64_t>(base) << exponent;
    if (delay > maximum) delay = maximum;

    // Ayni anda birden fazla kopru retry yaparsa kilitlenmeyi azaltan,
    // tekrarlanabilir kucuk bir geri besleme sapmasi.
    const std::uint32_t jitter_percent = (consecutive_failures_ % 3u) * 5u;
    delay += (delay * jitter_percent) / 100u;
    if (delay > maximum) delay = maximum;
    return static_cast<std::uint32_t>(delay);
}

} // namespace gmb