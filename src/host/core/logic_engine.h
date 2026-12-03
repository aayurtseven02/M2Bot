#ifndef GMB_LOGIC_ENGINE_H
#define GMB_LOGIC_ENGINE_H

#include <cstdint>
#include <string>
#include <vector>

#include "state_store.h"

namespace gmb {

struct LogicView {
    BridgeTelemetry telemetry{};
    HealthReport health{};
    bool ipc_connected = false;
    bool data_fresh = false;
    double hp_ratio = 0.0;
    double sp_ratio = 0.0;
    std::string state_text;
    std::string chain_text;
    std::string error_text;
};

class LogicEngine {
public:
    LogicView Build(const HostState& state, std::uint64_t now_ms);
    std::vector<std::string> ConsumeNotices();

private:
    bool have_previous_ = false;
    BridgeState previous_state_ = BridgeState::Stopped;
    ChainSelection previous_chain_ = ChainSelection::Primary;
    std::vector<std::string> notices_;
};

} // namespace gmb

#endif