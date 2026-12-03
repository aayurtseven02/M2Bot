#ifndef GMB_GUI_APP_H
#define GMB_GUI_APP_H

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>

#include <cstdint>
#include <string>
#include <vector>

#include "imgui.h"
#include "../app_types.h"
#include "../bot/bot_controller.h"
#include "../bridge/host_profile.h"

namespace gmb::host {

struct MapPreset {
    const char* key;
    const char* name;
    float width;
    float height;
};

const MapPreset* MapPresets(int& count);

class GuiApp {
public:
    GuiApp() = default;
    ~GuiApp();

    GuiApp(const GuiApp&) = delete;
    GuiApp& operator=(const GuiApp&) = delete;

    bool Initialize(HINSTANCE instance, IBotController& controller,
                    const HostMemoryProfile& profile,
                    const std::string& config_status);
    int Run();
    void Shutdown();

    LRESULT HandleMessage(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);

private:
    bool CreateDevice();
    void CleanupDevice();
    void CreateRenderTarget();
    void CleanupRenderTarget();
    void ApplyStyle();
    void LoadFonts();
    void RenderFrame();
    void RenderTopBar(const ControllerSnapshot& snapshot, AutomationSettings& settings,
                      bool& changed);
    void RenderPlayerCard(const GameFrame& frame, const AutomationSettings& settings);
    void RenderQuickModes(AutomationSettings& settings, bool& changed);
    void RenderRadar(const GameFrame& frame, AutomationSettings& settings, bool& changed);
    void RenderMap(const ControllerSnapshot& snapshot, AutomationSettings& settings,
                   bool& changed);
    void RenderCharacter(const GameFrame& frame, AutomationSettings& settings, bool& changed);
    void RenderAutomation(const ControllerSnapshot& snapshot, AutomationSettings& settings,
                          bool& changed);
    void RenderLogs(const ControllerSnapshot& snapshot, AutomationSettings& settings,
                    bool& changed);
    void RefreshProfiles();
    void LoadMapTexturesFor(int index);
    void ReleaseMapTextures();
    void ApplyTopmost(bool topmost);
    void ApplyCompact(bool compact);
    void SetStatus(const std::string& text);

    HWND hwnd_ = nullptr;
    HINSTANCE instance_ = nullptr;
    ID3D11Device* device_ = nullptr;
    ID3D11DeviceContext* device_context_ = nullptr;
    IDXGISwapChain* swap_chain_ = nullptr;
    ID3D11RenderTargetView* render_target_ = nullptr;
    bool running_ = false;
    bool imgui_initialized_ = false;
    bool compact_applied_ = false;
    RECT normal_rect_{100, 100, 1380, 940};

    IBotController* controller_ = nullptr;
    HostMemoryProfile profile_{};
    std::string config_status_;

    std::vector<std::string> profile_names_;
    int selected_profile_ = 0;
    char profile_name_[64] = "Kasma";
    char message_buffer_[512] = {};
    char status_text_[256] = "Hazir";
    bool message_buffer_ready_ = false;

    int map_count_ = 0;
    std::vector<ID3D11ShaderResourceView*> map_textures_;
    std::vector<bool> map_texture_tried_;
    float manual_map_x_ = 0.0F;
    float manual_map_y_ = 0.0F;
    std::uint64_t last_map_detection_ms_ = 0;

    bool heading_valid_ = false;
    float last_player_x_ = 0.0F;
    float last_player_y_ = 0.0F;
    float heading_radians_ = 0.0F;
};

} // namespace gmb::host

#endif
