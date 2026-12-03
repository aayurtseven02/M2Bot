#ifndef GMB_RETRY_POLICY_H
#define GMB_RETRY_POLICY_H

#include <cstdint>

#include "../transport/shared_snapshot.h"

namespace gmb {

struct RetryDecision {
    BridgeState state = BridgeState::Retry;
    ChainSelection chain = ChainSelection::Primary;
    std::uint32_t delay_ms = 0;
    bool switched_chain = false;
};

class RetryPolicy {
public:
    void Configure(const RuntimeSettings& settings);
    void Reset(ChainSelection chain = ChainSelection::Primary);
    void ForceChain(ChainSelection chain);

    bool CanAttempt(std::int64_t now_ms) const;
    RetryDecision OnSuccess(std::int64_t now_ms);
    RetryDecision OnFailure(std::int64_t now_ms, bool fallback_available);

    ChainSelection CurrentChain() const { return chain_; }
    std::uint32_t ConsecutiveFailures() const { return consecutive_failures_; }
    std::uint32_t TotalRetries() const { return total_retries_; }
    std::int64_t NextAttemptMs() const { return next_attempt_ms_; }

private:
    std::uint32_t ComputeDelay() const;

    RuntimeSettings settings_{};
    ChainSelection chain_ = ChainSelection::Primary;
    std::uint32_t consecutive_failures_ = 0;
    std::uint32_t total_retries_ = 0;
    std::int64_t next_attempt_ms_ = 0;
};

} // namespace gmb

#endif