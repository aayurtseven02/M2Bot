#ifndef GMB_IPC_BRIDGE_H
#define GMB_IPC_BRIDGE_H

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "shared_snapshot.h"

namespace gmb {

class IpcBridge {
public:
    IpcBridge() = default;
    ~IpcBridge();

    IpcBridge(const IpcBridge&) = delete;
    IpcBridge& operator=(const IpcBridge&) = delete;

    bool CreateServer(std::string& error);
    bool ConnectClient(std::string& error);
    void Close();
    bool IsConnected() const { return view_ != nullptr; }

    bool PublishTelemetry(const BridgeTelemetry& telemetry);
    bool ReadTelemetry(BridgeTelemetry& telemetry) const;

    bool PollCommand(SharedCommand& command, std::uint32_t& sequence) const;
    bool AcknowledgeCommand(std::uint32_t sequence, std::uint32_t result_code,
                            const std::string& message);

    bool SendCommand(const SharedCommand& command, std::uint32_t timeout_ms,
                     std::string& message);

    bool AppendEvent(std::uint64_t timestamp_ms, std::uint32_t level,
                     const std::string& text);
    bool ReadEvents(std::uint64_t last_sequence,
                    std::vector<SharedEvent>& events) const;

private:
    static volatile LONG* SequencePointer(std::int32_t* value);
    static volatile LONG* SequencePointer(std::uint32_t* value);

    HANDLE mapping_ = nullptr;
    SharedBlock* view_ = nullptr;
    bool server_ = false;
    std::uint32_t next_command_id_ = 0;
    mutable std::mutex command_mutex_;
};

} // namespace gmb

#endif