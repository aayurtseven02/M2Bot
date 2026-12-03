#ifndef GMB_COMMAND_CONTROLLER_H
#define GMB_COMMAND_CONTROLLER_H

#include <cstdint>
#include <string>

#include "../../common/config.h"
#include "../../dll/transport/ipc_bridge.h"
#include "../core/state_store.h"

namespace gmb {

class CommandController {
public:
    CommandController(IpcBridge& ipc, StateStore& store);

    bool Start(std::string& message);
    bool Stop(std::string& message);
    bool Resume(std::string& message);
    bool Rescan(std::string& message);
    bool UseFallback(std::string& message);
    bool UsePrimary(std::string& message);
    bool SetPollInterval(std::uint32_t interval_ms, std::string& message);
    bool SetRequiredValidSamples(std::uint32_t count, std::string& message);
    bool SetValidationStrict(bool strict, std::string& message);
    bool LoadConfig(const std::string& path, std::string& message);
    bool SaveConfig(const std::string& path, std::string& message);
    bool ClearLog(std::string& message);
    bool SetLiveTail(bool enabled, std::string& message);
    bool EmergencyStop(std::string& message);
    bool Shutdown(std::string& message);
    bool Ping(std::string& message);

    bool ExecuteLine(const std::string& line, std::string& message);
    std::uint32_t PollInterval() const { return config_.runtime.poll_interval_ms; }
    bool LiveTail() const { return live_tail_; }

private:
    bool Send(CommandType type, std::int32_t argument, const std::string& text,
              std::string& message);

    IpcBridge& ipc_;
    StateStore& store_;
    BridgeConfig config_ = DefaultConfig();
    bool live_tail_ = true;
};

} // namespace gmb

#endif