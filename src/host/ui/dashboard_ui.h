#ifndef GMB_DASHBOARD_UI_H
#define GMB_DASHBOARD_UI_H

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

#include "../core/logic_engine.h"
#include "../core/state_store.h"

namespace gmb {

class DashboardUi {
public:
    bool Initialize();
    void Shutdown();
    void Render(const LogicView& view, const HostState& state,
                const std::string& input_line, const std::string& config_path);
    void ShowFatal(const std::string& message);

private:
    static std::string Bar(double ratio, int width);
    static std::string ShortTime(std::uint64_t timestamp_ms);
    static const char* ColorForState(BridgeState state);

    HANDLE output_ = nullptr;
    bool initialized_ = false;
    bool first_render_ = true;
};

} // namespace gmb

#endif