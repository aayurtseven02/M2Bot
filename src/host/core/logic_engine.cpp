#include "logic_engine.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace gmb {

LogicView LogicEngine::Build(const HostState& state, std::uint64_t now_ms) {
    LogicView view{};
    view.telemetry = state.telemetry;
    view.health = state.health;
    view.ipc_connected = state.ipc_connected;
    view.state_text = BridgeStateName(state.telemetry.state);
    view.chain_text = ChainSelectionName(state.telemetry.chain);
    view.error_text = BridgeErrorName(state.telemetry.last_error);

    if (state.telemetry.creature.max_hp > 0) {
        view.hp_ratio = static_cast<double>(state.telemetry.creature.hp) /
                        static_cast<double>(state.telemetry.creature.max_hp);
        view.hp_ratio = std::clamp(view.hp_ratio, 0.0, 1.0);
    }
    if (state.telemetry.creature.max_sp > 0) {
        view.sp_ratio = static_cast<double>(state.telemetry.creature.sp) /
                        static_cast<double>(state.telemetry.creature.max_sp);
        view.sp_ratio = std::clamp(view.sp_ratio, 0.0, 1.0);
    }

    const std::uint64_t freshness_limit = std::max<std::uint64_t>(
        1000, static_cast<std::uint64_t>(state.telemetry.settings.poll_interval_ms) * 3);
    view.data_fresh = state.telemetry.creature.valid != 0 &&
                      state.telemetry.creature.timestamp_ms != 0 &&
                      now_ms >= state.telemetry.creature.timestamp_ms &&
                      now_ms - state.telemetry.creature.timestamp_ms <= freshness_limit;

    if (!have_previous_) {
        have_previous_ = true;
    } else {
        if (previous_state_ != state.telemetry.state) {
            notices_.push_back(std::string("Durum: ") + BridgeStateName(previous_state_) +
                               " -> " + BridgeStateName(state.telemetry.state));
        }
        if (previous_chain_ != state.telemetry.chain) {
            notices_.push_back(std::string("Zincir: ") + ChainSelectionName(previous_chain_) +
                               " -> " + ChainSelectionName(state.telemetry.chain));
        }
    }
    previous_state_ = state.telemetry.state;
    previous_chain_ = state.telemetry.chain;
    return view;
}

std::vector<std::string> LogicEngine::ConsumeNotices() {
    std::vector<std::string> result;
    result.swap(notices_);
    return result;
}

} // namespace gmb