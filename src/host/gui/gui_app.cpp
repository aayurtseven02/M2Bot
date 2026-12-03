#include "gui_app.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iterator>
#include <string>
#include <system_error>
#include <vector>

#include <dwmapi.h>
#include <shellapi.h>
#include <wincodec.h>

#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"

#include "../bridge/external_bridge.h"
#include "../profile_store.h"

#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(
    HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);

namespace gmb::host {
namespace {

GuiApp* g_app_instance = nullptr;

const MapPreset kMapPresets[] = {
    {"shinsoo_1", "Şinsoo 1. Köy", 102400.0F, 128000.0F},
    {"shinsoo_2", "Şinsoo 2. Köy", 102400.0F, 128000.0F},
    {"chunjo_1", "Çünjo 1. Köy", 102400.0F, 128000.0F},
    {"chunjo_2", "Çünjo 2. Köy", 102400.0F, 128000.0F},
    {"jinno_1", "Jinno 1. Köy", 102400.0F, 128000.0F},
    {"jinno_2", "Jinno 2. Köy", 102400.0F, 128000.0F},
    {"ork_vadisi", "Ork Vadisi", 102400.0F, 128000.0F},
    {"yongbi_colu", "Yongbi Çölü", 153600.0F, 153600.0F},
    {"sohan_dagi", "Sohan Dağı", 102400.0F, 128000.0F},
    {"doyyumhwan", "Doyyumhwan", 153600.0F, 153600.0F},
    {"orumcek_1", "Örümcek Zindanı 1. Kat", 76800.0F, 102400.0F},
    {"orumcek_2", "Örümcek Zindanı 2. Kat", 76800.0F, 102400.0F},
    {"seytan_kulesi", "Şeytan Kulesi", 102400.0F, 128000.0F},
    {"hayalet_orman", "Hayalet Orman", 153600.0F, 153600.0F},
    {"kizil_orman", "Kızıl Orman", 153600.0F, 153600.0F},
    {"surgun_1", "Sürgün Mağarası 1. Kat", 153600.0F, 153600.0F},
    {"surgun_2", "Sürgün Mağarası 2. Kat", 153600.0F, 153600.0F},
    {"buyulu_orman", "Büyülü Orman", 76800.0F, 76800.0F}
};

constexpr int kMapKeyCount = static_cast<int>(sizeof(kMapPresets) / sizeof(kMapPresets[0]));

struct KeyOption {
    const char* name;
    int vk;
};

const KeyOption kKeyOptions[] = {
    {"1", '1'}, {"2", '2'}, {"3", '3'}, {"4", '4'}, {"5", '5'}, {"6", '6'},
    {"7", '7'}, {"8", '8'}, {"9", '9'}, {"0", '0'},
    {"F1", VK_F1}, {"F2", VK_F2}, {"F3", VK_F3}, {"F4", VK_F4},
    {"F5", VK_F5}, {"F6", VK_F6}, {"F7", VK_F7}, {"F8", VK_F8},
    {"F9", VK_F9}, {"F10", VK_F10}, {"F11", VK_F11}, {"F12", VK_F12},
    {"Q", 'Q'}, {"E", 'E'}, {"R", 'R'}, {"T", 'T'}, {"Z", 'Z'}, {"X", 'X'},
    {"C", 'C'}, {"V", 'V'}, {"Space", VK_SPACE}, {"Enter", VK_RETURN},
    {"Tab", VK_TAB}, {"Shift", VK_SHIFT}, {"Ctrl", VK_CONTROL}
};

const char* KeyName(int vk) {
    for (const KeyOption& option : kKeyOptions) {
        if (option.vk == vk) return option.name;
    }
    return "?";
}

bool KeySelector(const char* label, int& vk) {
    bool changed = false;
    if (ImGui::BeginCombo(label, KeyName(vk))) {
        for (const KeyOption& option : kKeyOptions) {
            const bool selected = option.vk == vk;
            if (ImGui::Selectable(option.name, selected)) {
                vk = option.vk;
                changed = true;
            }
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    return changed;
}

ImU32 EntityColor(EntityKind kind) {
    switch (kind) {
    case EntityKind::Monster: return IM_COL32(255, 70, 85, 245);
    case EntityKind::Metin: return IM_COL32(0, 230, 235, 245);
    case EntityKind::Boss: return IM_COL32(60, 235, 110, 245);
    case EntityKind::Npc: return IM_COL32(70, 145, 255, 245);
    case EntityKind::Player: return IM_COL32(190, 90, 255, 245);
    default: return IM_COL32(200, 200, 200, 220);
    }
}

bool EntityVisible(const AutomationSettings& settings, EntityKind kind) {
    switch (kind) {
    case EntityKind::Monster: return settings.radar_show_monsters;
    case EntityKind::Metin: return settings.radar_show_metins;
    case EntityKind::Boss: return settings.radar_show_bosses;
    case EntityKind::Npc: return settings.radar_show_npcs;
    case EntityKind::Player: return settings.radar_show_players;
    default: return true;
    }
}

bool LoadTextureWic(ID3D11Device* device, const std::wstring& path,
                    ID3D11ShaderResourceView** output) {
    *output = nullptr;
    IWICImagingFactory* factory = nullptr;
    IWICBitmapDecoder* decoder = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICFormatConverter* converter = nullptr;

    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&factory));
    if (SUCCEEDED(hr)) {
        hr = factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                                WICDecodeMetadataCacheOnLoad, &decoder);
    }
    if (SUCCEEDED(hr)) hr = decoder->GetFrame(0, &frame);
    if (SUCCEEDED(hr)) hr = factory->CreateFormatConverter(&converter);
    if (SUCCEEDED(hr)) {
        hr = converter->Initialize(frame, GUID_WICPixelFormat32bppRGBA,
                                   WICBitmapDitherTypeNone, nullptr, 0.0,
                                   WICBitmapPaletteTypeCustom);
    }

    UINT width = 0;
    UINT height = 0;
    if (SUCCEEDED(hr)) hr = converter->GetSize(&width, &height);
    if (SUCCEEDED(hr) && (width == 0 || height == 0 || width > 16384 || height > 16384)) {
        hr = E_INVALIDARG;
    }

    std::vector<std::uint8_t> pixels;
    if (SUCCEEDED(hr)) {
        const std::size_t stride = static_cast<std::size_t>(width) * 4;
        const std::size_t size = stride * height;
        pixels.resize(size);
        hr = converter->CopyPixels(nullptr, static_cast<UINT>(stride),
                                   static_cast<UINT>(size), pixels.data());
        if (SUCCEEDED(hr)) {
            D3D11_TEXTURE2D_DESC description{};
            description.Width = width;
            description.Height = height;
            description.MipLevels = 1;
            description.ArraySize = 1;
            description.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            description.SampleDesc.Count = 1;
            description.Usage = D3D11_USAGE_DEFAULT;
            description.BindFlags = D3D11_BIND_SHADER_RESOURCE;

            D3D11_SUBRESOURCE_DATA initial{};
            initial.pSysMem = pixels.data();
            initial.SysMemPitch = static_cast<UINT>(stride);

            ID3D11Texture2D* texture = nullptr;
            hr = device->CreateTexture2D(&description, &initial, &texture);
            if (SUCCEEDED(hr)) {
                hr = device->CreateShaderResourceView(texture, nullptr, output);
                texture->Release();
            }
        }
    }

    if (converter != nullptr) converter->Release();
    if (frame != nullptr) frame->Release();
    if (decoder != nullptr) decoder->Release();
    if (factory != nullptr) factory->Release();
    return SUCCEEDED(hr) && *output != nullptr;
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    if (g_app_instance != nullptr) {
        return g_app_instance->HandleMessage(hwnd, message, wparam, lparam);
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

} // namespace

const MapPreset* MapPresets(int& count) {
    count = kMapKeyCount;
    return kMapPresets;
}

GuiApp::~GuiApp() {
    Shutdown();
}

bool GuiApp::Initialize(HINSTANCE instance, IBotController& controller,
                        const HostMemoryProfile& profile,
                        const std::string& config_status) {
    instance_ = instance;
    controller_ = &controller;
    profile_ = profile;
    config_status_ = config_status;
    map_count_ = kMapKeyCount;
    map_textures_.assign(static_cast<std::size_t>(map_count_), nullptr);
    map_texture_tried_.assign(static_cast<std::size_t>(map_count_), false);

    ImGui_ImplWin32_EnableDpiAwareness();

    WNDCLASSEXW window_class{};
    window_class.cbSize = sizeof(window_class);
    window_class.style = CS_CLASSDC;
    window_class.lpfnWndProc = &WindowProc;
    window_class.hInstance = instance_;
    window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    window_class.lpszClassName = L"GameMemoryBridgeHostWindow";
    if (RegisterClassExW(&window_class) == 0) return false;

    const int screen_width = GetSystemMetrics(SM_CXSCREEN);
    const int screen_height = GetSystemMetrics(SM_CYSCREEN);
    const int width = std::min(1320, screen_width - 80);
    const int height = std::min(860, screen_height - 80);
    normal_rect_.left = std::max(0, (screen_width - width) / 2);
    normal_rect_.top = std::max(0, (screen_height - height) / 2);
    normal_rect_.right = normal_rect_.left + width;
    normal_rect_.bottom = normal_rect_.top + height;

    hwnd_ = CreateWindowExW(
        0, window_class.lpszClassName,
        L"GameMemoryBridge — Win32 x86 Kontrol Merkezi",
        WS_OVERLAPPEDWINDOW, normal_rect_.left, normal_rect_.top, width, height,
        nullptr, nullptr, instance_, nullptr);
    if (hwnd_ == nullptr) return false;
    g_app_instance = this;
    SetWindowLongPtrW(hwnd_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));

    BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd_, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));

    if (!CreateDevice()) {
        MessageBoxW(hwnd_, L"DirectX 11 aygiti olusturulamadi.",
                    L"GameMemoryBridge", MB_ICONERROR | MB_OK);
        return false;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;

    ApplyStyle();
    LoadFonts();
    if (!ImGui_ImplWin32_Init(hwnd_) || !ImGui_ImplDX11_Init(device_, device_context_)) {
        return false;
    }
    imgui_initialized_ = true;
    CreateRenderTarget();

    std::string profile_error;
    EnsureDefaultProfiles(profile_error);
    RefreshProfiles();
    AutomationSettings settings = controller_->Settings();
    const auto kasma = std::find(profile_names_.begin(), profile_names_.end(), "Kasma");
    if (kasma != profile_names_.end()) {
        AutomationSettings loaded{};
        if (LoadProfile("Kasma", loaded, profile_error)) {
            settings = loaded;
            selected_profile_ = static_cast<int>(kasma - profile_names_.begin());
            controller_->UpdateSettings(settings);
            ApplyCompact(settings.compact_mode);
            ApplyTopmost(settings.always_on_top);
        }
    }
    std::snprintf(profile_name_, sizeof(profile_name_), "%s", "Kasma");
    std::snprintf(message_buffer_, sizeof(message_buffer_), "%s",
                  settings.auto_message_text.c_str());
    message_buffer_ready_ = true;
    if (!config_status_.empty()) SetStatus(config_status_);

    ShowWindow(hwnd_, SW_SHOWDEFAULT);
    UpdateWindow(hwnd_);
    running_ = true;
    return true;
}

bool GuiApp::CreateDevice() {
    DXGI_SWAP_CHAIN_DESC description{};
    description.BufferCount = 2;
    description.BufferDesc.Width = 0;
    description.BufferDesc.Height = 0;
    description.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    description.BufferDesc.RefreshRate.Numerator = 60;
    description.BufferDesc.RefreshRate.Denominator = 1;
    description.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    description.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    description.OutputWindow = hwnd_;
    description.SampleDesc.Count = 1;
    description.SampleDesc.Quality = 0;
    description.Windowed = TRUE;
    description.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    const D3D_FEATURE_LEVEL feature_levels[] = {
        D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0
    };
    D3D_FEATURE_LEVEL selected_level = D3D_FEATURE_LEVEL_11_0;
    HRESULT result = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, feature_levels,
        static_cast<UINT>(std::size(feature_levels)), D3D11_SDK_VERSION,
        &description, &swap_chain_, &device_, &selected_level, &device_context_);
    if (result == DXGI_ERROR_UNSUPPORTED) {
        result = D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, feature_levels,
            static_cast<UINT>(std::size(feature_levels)), D3D11_SDK_VERSION,
            &description, &swap_chain_, &device_, &selected_level, &device_context_);
    }
    if (FAILED(result)) return false;
    CreateRenderTarget();
    return true;
}

void GuiApp::CreateRenderTarget() {
    if (swap_chain_ == nullptr) return;
    ID3D11Texture2D* back_buffer = nullptr;
    if (SUCCEEDED(swap_chain_->GetBuffer(0, IID_PPV_ARGS(&back_buffer)))) {
        device_->CreateRenderTargetView(back_buffer, nullptr, &render_target_);
        back_buffer->Release();
    }
}

void GuiApp::CleanupRenderTarget() {
    if (render_target_ != nullptr) {
        render_target_->Release();
        render_target_ = nullptr;
    }
}

void GuiApp::CleanupDevice() {
    CleanupRenderTarget();
    ReleaseMapTextures();
    if (swap_chain_ != nullptr) {
        swap_chain_->Release();
        swap_chain_ = nullptr;
    }
    if (device_context_ != nullptr) {
        device_context_->Release();
        device_context_ = nullptr;
    }
    if (device_ != nullptr) {
        device_->Release();
        device_ = nullptr;
    }
}

void GuiApp::ApplyStyle() {
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowPadding = ImVec2(10.0F, 10.0F);
    style.FramePadding = ImVec2(8.0F, 5.0F);
    style.ItemSpacing = ImVec2(8.0F, 7.0F);
    style.ItemInnerSpacing = ImVec2(7.0F, 5.0F);
    style.ScrollbarSize = 13.0F;
    style.WindowBorderSize = 1.0F;
    style.ChildBorderSize = 1.0F;
    style.FrameBorderSize = 1.0F;
    style.WindowRounding = 9.0F;
    style.ChildRounding = 7.0F;
    style.FrameRounding = 6.0F;
    style.PopupRounding = 6.0F;
    style.ScrollbarRounding = 8.0F;
    style.GrabRounding = 6.0F;
    style.TabRounding = 6.0F;

    ImVec4* colors = style.Colors;
    colors[ImGuiCol_Text] = ImVec4(0.90F, 0.95F, 1.00F, 1.00F);
    colors[ImGuiCol_TextDisabled] = ImVec4(0.48F, 0.58F, 0.68F, 1.00F);
    colors[ImGuiCol_WindowBg] = ImVec4(0.025F, 0.040F, 0.072F, 0.99F);
    colors[ImGuiCol_ChildBg] = ImVec4(0.040F, 0.063F, 0.110F, 0.94F);
    colors[ImGuiCol_PopupBg] = ImVec4(0.045F, 0.070F, 0.120F, 0.99F);
    colors[ImGuiCol_Border] = ImVec4(0.05F, 0.65F, 0.75F, 0.34F);
    colors[ImGuiCol_BorderShadow] = ImVec4(0.0F, 0.0F, 0.0F, 0.0F);
    colors[ImGuiCol_FrameBg] = ImVec4(0.07F, 0.12F, 0.20F, 1.00F);
    colors[ImGuiCol_FrameBgHovered] = ImVec4(0.09F, 0.24F, 0.34F, 1.00F);
    colors[ImGuiCol_FrameBgActive] = ImVec4(0.08F, 0.32F, 0.43F, 1.00F);
    colors[ImGuiCol_TitleBg] = ImVec4(0.02F, 0.04F, 0.08F, 1.00F);
    colors[ImGuiCol_TitleBgActive] = ImVec4(0.03F, 0.10F, 0.16F, 1.00F);
    colors[ImGuiCol_Button] = ImVec4(0.07F, 0.22F, 0.33F, 1.00F);
    colors[ImGuiCol_ButtonHovered] = ImVec4(0.08F, 0.40F, 0.51F, 1.00F);
    colors[ImGuiCol_ButtonActive] = ImVec4(0.05F, 0.55F, 0.62F, 1.00F);
    colors[ImGuiCol_Header] = ImVec4(0.07F, 0.24F, 0.34F, 1.00F);
    colors[ImGuiCol_HeaderHovered] = ImVec4(0.08F, 0.40F, 0.50F, 1.00F);
    colors[ImGuiCol_HeaderActive] = ImVec4(0.06F, 0.48F, 0.55F, 1.00F);
    colors[ImGuiCol_Separator] = ImVec4(0.10F, 0.45F, 0.55F, 0.45F);
    colors[ImGuiCol_CheckMark] = ImVec4(0.20F, 0.95F, 0.95F, 1.00F);
    colors[ImGuiCol_SliderGrab] = ImVec4(0.13F, 0.72F, 0.82F, 1.00F);
    colors[ImGuiCol_SliderGrabActive] = ImVec4(0.20F, 0.92F, 0.98F, 1.00F);
    colors[ImGuiCol_Tab] = ImVec4(0.05F, 0.16F, 0.25F, 1.00F);
    colors[ImGuiCol_TabHovered] = ImVec4(0.07F, 0.43F, 0.52F, 1.00F);
    colors[ImGuiCol_TabSelected] = ImVec4(0.06F, 0.32F, 0.42F, 1.00F);
    colors[ImGuiCol_PlotHistogram] = ImVec4(0.12F, 0.65F, 0.86F, 1.00F);
    colors[ImGuiCol_TextSelectedBg] = ImVec4(0.08F, 0.50F, 0.60F, 0.45F);
}

void GuiApp::LoadFonts() {
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();

    ImVector<ImWchar> ranges;
    ImFontGlyphRangesBuilder builder;
    builder.AddRanges(io.Fonts->GetGlyphRangesDefault());
    static const ImWchar extra_ranges[] = {
        0x0100, 0x017F, 0x011E, 0x011F, 0x0130, 0x0131, 0x015E, 0x015F,
        0x2000, 0x206F, 0x20BA, 0x20BA, 0
    };
    builder.AddRanges(extra_ranges);
    builder.AddText("ĞğİıŞşÇçÖöÜü₺—•·");
    builder.BuildRanges(&ranges);

    char windows_directory[MAX_PATH] = {};
    ImFont* font = nullptr;
    if (GetWindowsDirectoryA(windows_directory,
                             static_cast<UINT>(std::size(windows_directory))) > 0) {
        const std::string font_path =
            std::string(windows_directory) + "\\Fonts\\segoeui.ttf";
        if (std::filesystem::exists(gmb::Utf8Path(font_path))) {
            ImFontConfig config{};
            config.OversampleH = 2;
            config.OversampleV = 2;
            config.PixelSnapH = false;
            font = io.Fonts->AddFontFromFileTTF(font_path.c_str(), 19.0F,
                                                &config, ranges.Data);
        }
    }
    if (font == nullptr) io.Fonts->AddFontDefault();
    io.FontGlobalScale = 1.0F;
}

LRESULT GuiApp::HandleMessage(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    if (imgui_initialized_) {
        if (ImGui_ImplWin32_WndProcHandler(hwnd, message, wparam, lparam)) return 0;
    }
    switch (message) {
    case WM_SIZE:
        if (device_ != nullptr && wparam != SIZE_MINIMIZED) {
            CleanupRenderTarget();
            const UINT width = static_cast<UINT>(LOWORD(lparam));
            const UINT height = static_cast<UINT>(HIWORD(lparam));
            if (swap_chain_ != nullptr && width > 0 && height > 0) {
                swap_chain_->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0);
            }
            CreateRenderTarget();
        }
        return 0;
    case WM_DPICHANGED:
        if (lparam != 0) {
            const RECT* suggested = reinterpret_cast<const RECT*>(lparam);
            SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
                         suggested->right - suggested->left,
                         suggested->bottom - suggested->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
        }
        return 0;
    case WM_CLOSE:
        running_ = false;
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

void GuiApp::SetStatus(const std::string& text) {
    std::snprintf(status_text_, sizeof(status_text_), "%s", text.c_str());
}

void GuiApp::RefreshProfiles() {
    profile_names_ = ListProfiles();
    if (profile_names_.empty()) {
        selected_profile_ = 0;
        return;
    }
    selected_profile_ = std::clamp(selected_profile_, 0,
                                   static_cast<int>(profile_names_.size()) - 1);
}

void GuiApp::ApplyTopmost(bool topmost) {
    if (hwnd_ == nullptr) return;
    SetWindowPos(hwnd_, topmost ? HWND_TOPMOST : HWND_NOTOPMOST,
                 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

void GuiApp::ApplyCompact(bool compact) {
    if (hwnd_ == nullptr || compact == compact_applied_) return;
    compact_applied_ = compact;
    if (compact) {
        GetWindowRect(hwnd_, &normal_rect_);
        SetWindowPos(hwnd_, nullptr, normal_rect_.left, normal_rect_.top, 580, 610,
                     SWP_NOZORDER | SWP_NOACTIVATE);
    } else {
        SetWindowPos(hwnd_, nullptr, normal_rect_.left, normal_rect_.top,
                     normal_rect_.right - normal_rect_.left,
                     normal_rect_.bottom - normal_rect_.top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
    }
}

void GuiApp::ReleaseMapTextures() {
    for (ID3D11ShaderResourceView*& texture : map_textures_) {
        if (texture != nullptr) {
            texture->Release();
            texture = nullptr;
        }
    }
    std::fill(map_texture_tried_.begin(), map_texture_tried_.end(), false);
}

void GuiApp::LoadMapTexturesFor(int index) {
    if (device_ == nullptr || index < 0 || index >= map_count_) return;
    if (map_texture_tried_[static_cast<std::size_t>(index)]) return;
    map_texture_tried_[static_cast<std::size_t>(index)] = true;

    std::error_code ec;
    const std::filesystem::path maps_directory =
        gmb::Utf8Path(ApplicationDirectory()) / L"maps";
    std::filesystem::create_directories(maps_directory, ec);
    const std::wstring key = Utf8ToWide(kMapPresets[index].key);
    const std::filesystem::path candidates[] = {
        maps_directory / (key + L".png"),
        maps_directory / (key + L".jpg"),
        maps_directory / (key + L".jpeg"),
        maps_directory / (key + L".bmp")
    };
    for (const std::filesystem::path& candidate : candidates) {
        if (!std::filesystem::exists(candidate, ec)) continue;
        ID3D11ShaderResourceView* texture = nullptr;
        if (LoadTextureWic(device_, candidate.wstring(), &texture)) {
            map_textures_[static_cast<std::size_t>(index)] = texture;
        }
        break;
    }
}

void GuiApp::RenderTopBar(const ControllerSnapshot& snapshot,
                          AutomationSettings& settings, bool& changed) {
    ImGui::TextColored(ImVec4(0.30F, 0.90F, 1.00F, 1.0F), "GameMemoryBridge");
    if (!compact_applied_) {
        ImGui::SameLine();
        ImGui::TextDisabled("Win32 x86 | C++17");
    }
    ImGui::SameLine();
    const ImVec4 state_color = snapshot.frame.connected
                                   ? ImVec4(0.25F, 0.95F, 0.55F, 1.0F)
                                   : ImVec4(1.00F, 0.65F, 0.20F, 1.0F);
    ImGui::TextColored(state_color, "%s", snapshot.frame.connection_text.c_str());

    ImGui::Separator();
    ImGui::Text("İstemci:");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(compact_applied_ ? 220.0F : 310.0F);
    std::string current_label = "Oyun aranıyor...";
    if (snapshot.frame.connected) {
        current_label = "PID " + std::to_string(snapshot.frame.pid);
        if (!snapshot.frame.player.name.empty()) {
            current_label += " — " + snapshot.frame.player.name;
        }
    } else if (!snapshot.processes.empty()) {
        current_label = std::to_string(snapshot.processes.size()) + " istemci bulundu";
    }
    if (ImGui::BeginCombo("##ClientCombo", current_label.c_str())) {
        for (const ProcessClient& client : snapshot.processes) {
            std::string label = "PID " + std::to_string(client.pid);
            if (!client.character.empty()) label += " — " + client.character;
            else label += " — " + client.executable;
            const bool selected = client.pid == snapshot.frame.selected_pid;
            if (ImGui::Selectable(label.c_str(), selected)) {
                controller_->RequestConnect(client.pid);
            }
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::Button("Yenile##RefreshClients")) {
        controller_->RequestRefresh();
        SetStatus("İstemci listesi yenileniyor...");
    }
    if (!compact_applied_) {
        ImGui::SameLine();
        if (ImGui::Checkbox("Otomatik bağlan", &settings.auto_connect)) changed = true;
        ImGui::SameLine();
        if (ImGui::Checkbox("Arka plan girişi", &settings.background_input)) changed = true;
        ImGui::SameLine();
    } else {
        ImGui::NewLine();
    }
    if (ImGui::Checkbox("Üstte tut", &settings.always_on_top)) {
        ApplyTopmost(settings.always_on_top);
        changed = true;
    }
    ImGui::SameLine();
    if (ImGui::Button(compact_applied_ ? "Normal##Compact" : "Kompakt##Compact")) {
        settings.compact_mode = !compact_applied_;
        ApplyCompact(settings.compact_mode);
        changed = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("_##Minimize")) ShowWindow(hwnd_, SW_MINIMIZE);
    ImGui::SameLine();
    if (!snapshot.emergency_stopped) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.62F, 0.06F, 0.10F, 1.0F));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.85F, 0.10F, 0.14F, 1.0F));
        if (ImGui::Button("ACİL DURDUR (F10)")) controller_->TriggerEmergencyStop();
        ImGui::PopStyleColor(2);
    } else if (ImGui::Button("Acil durdurmayı kaldır")) {
        controller_->ClearEmergencyStop();
    }

    ImGui::Text("Profil:");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(compact_applied_ ? 115.0F : 150.0F);
    const char* profile_preview = profile_names_.empty()
                                      ? "-"
                                      : profile_names_[static_cast<std::size_t>(selected_profile_)].c_str();
    if (ImGui::BeginCombo("##ProfileCombo", profile_preview)) {
        for (int i = 0; i < static_cast<int>(profile_names_.size()); ++i) {
            const bool selected = i == selected_profile_;
            if (ImGui::Selectable(profile_names_[static_cast<std::size_t>(i)].c_str(),
                                  selected)) {
                selected_profile_ = i;
                std::snprintf(profile_name_, sizeof(profile_name_), "%s",
                              profile_names_[static_cast<std::size_t>(i)].c_str());
            }
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(compact_applied_ ? 100.0F : 140.0F);
    ImGui::InputText("##ProfileName", profile_name_, sizeof(profile_name_));
    ImGui::SameLine();
    if (ImGui::Button("Kaydet##SaveProfile")) {
        std::string error;
        if (SaveProfile(profile_name_, settings, error)) {
            SetStatus(std::string("Profil kaydedildi: ") + profile_name_);
            RefreshProfiles();
        } else {
            SetStatus("Profil kaydedilemedi: " + error);
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Yükle##LoadProfile")) {
        AutomationSettings loaded{};
        std::string error;
        if (LoadProfile(profile_name_, loaded, error)) {
            settings = loaded;
            std::snprintf(message_buffer_, sizeof(message_buffer_), "%s",
                          settings.auto_message_text.c_str());
            message_buffer_ready_ = true;
            const auto found = std::find(profile_names_.begin(), profile_names_.end(),
                                         SanitizeProfileName(profile_name_));
            if (found != profile_names_.end()) {
                selected_profile_ = static_cast<int>(found - profile_names_.begin());
            }
            ApplyCompact(settings.compact_mode);
            ApplyTopmost(settings.always_on_top);
            SetStatus(std::string("Profil yüklendi: ") + profile_name_);
            changed = true;
        } else {
            SetStatus("Profil yüklenemedi: " + error);
        }
    }
    if (!compact_applied_) {
        ImGui::SameLine();
        ImGui::TextDisabled("%s", status_text_);
    }
    ImGui::Separator();
}

void GuiApp::RenderPlayerCard(const GameFrame& frame, const AutomationSettings& settings) {
    const float height = compact_applied_ ? 196.0F : 164.0F;
    ImGui::BeginChild("PlayerCard", ImVec2(0.0F, height), true);
    const PlayerFrame& player = frame.player;

    const char* nick = player.name.empty() ? "-" : player.name.c_str();
    const char* job = player.job.empty() ? "Bilinmiyor" : player.job.c_str();
    ImGui::TextColored(ImVec4(0.38F, 0.93F, 1.00F, 1.0F), "Sınıf/Job: %s", job);
    ImGui::SameLine(compact_applied_ ? 220.0F : 250.0F);
    ImGui::Text("Nick: %s", nick);
    if (!compact_applied_) {
        ImGui::SameLine(520.0F);
        ImGui::Text("Seviye: %u", static_cast<unsigned int>(player.level));
        ImGui::SameLine(720.0F);
    } else {
        ImGui::Text("Seviye: %u", static_cast<unsigned int>(player.level));
        ImGui::SameLine(220.0F);
    }
    ImGui::TextColored(frame.connected ? ImVec4(0.30F, 0.95F, 0.55F, 1.0F)
                                       : ImVec4(1.00F, 0.55F, 0.25F, 1.0F),
                       "%s", frame.connected ? "BAĞLI" : "BAĞLANTI YOK");

    const int hp_percent = player.max_hp > 0
                               ? static_cast<int>(std::clamp<std::int64_t>(
                                     static_cast<std::int64_t>(player.hp) * 100 /
                                         player.max_hp,
                                     0, 100))
                               : 0;
    const int sp_percent = player.max_sp > 0
                               ? static_cast<int>(std::clamp<std::int64_t>(
                                     static_cast<std::int64_t>(player.sp) * 100 /
                                         player.max_sp,
                                     0, 100))
                               : 0;
    char hp_text[96] = {};
    char sp_text[96] = {};
    std::snprintf(hp_text, sizeof(hp_text), "HP  %d / %d  (%%%d)",
                  player.hp, player.max_hp, hp_percent);
    std::snprintf(sp_text, sizeof(sp_text), "SP  %d / %d  (%%%d)%s",
                  player.sp, player.max_sp, sp_percent,
                  player.sp_valid ? "" : "  [dinamik aranıyor]");

    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(0.86F, 0.12F, 0.18F, 1.0F));
    ImGui::ProgressBar(player.max_hp > 0
                           ? static_cast<float>(player.hp) / static_cast<float>(player.max_hp)
                           : 0.0F,
                       ImVec2(-1.0F, 23.0F), hp_text);
    ImGui::PopStyleColor();
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(0.12F, 0.42F, 0.95F, 1.0F));
    ImGui::ProgressBar(player.max_sp > 0
                           ? static_cast<float>(player.sp) / static_cast<float>(player.max_sp)
                           : 0.0F,
                       ImVec2(-1.0F, 23.0F), sp_text);
    ImGui::PopStyleColor();

    int map_count = 0;
    const MapPreset* maps = MapPresets(map_count);
    const int map_index = std::clamp(settings.selected_map, 0, map_count - 1);
    ImGui::Text("Dünya X: %.1f   Y: %.1f", player.x, player.y);
    if (compact_applied_) {
        ImGui::Text("Harita: %s", maps[map_index].name);
    } else {
        ImGui::SameLine(280.0F);
        ImGui::Text("Harita: %s", maps[map_index].name);
        ImGui::SameLine(600.0F);
    }
    ImGui::Text("PID: %u  Base: 0x%08X", static_cast<unsigned int>(frame.pid),
                static_cast<unsigned int>(frame.module_base));
    if (!player.position_valid) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(1.0F, 0.7F, 0.2F, 1.0F),
                           "Konum/HP adresi sessizce yeniden çözülüyor");
    }
    ImGui::EndChild();
}

void GuiApp::RenderQuickModes(AutomationSettings& settings, bool& changed) {
    const float width = ImGui::GetContentRegionAvail().x;
    struct ModeButton {
        QuickMode mode;
        const char* label;
        ImVec4 color;
        ImVec4 active;
    };
    const ModeButton super_mode{QuickMode::SuperFarm,
                                "SÜPER KASMA (Çek + Dolaş + Kes + Topla)",
                                ImVec4(0.04F, 0.34F, 0.15F, 1.0F),
                                ImVec4(0.06F, 0.62F, 0.25F, 1.0F)};
    const ModeButton modes[] = {
        {QuickMode::StaticFarm, "SABİT DEMET (Yerinde Çek + Topla)",
         ImVec4(0.06F, 0.23F, 0.52F, 1.0F), ImVec4(0.10F, 0.42F, 0.85F, 1.0F)},
        {QuickMode::Roam, "DOLAŞARAK KES (Mob Mob)",
         ImVec4(0.02F, 0.40F, 0.46F, 1.0F), ImVec4(0.03F, 0.68F, 0.72F, 1.0F)}
    };

    auto activate = [&](QuickMode mode) {
        if (settings.quick_mode == mode && settings.farm_enabled) {
            settings.quick_mode = QuickMode::None;
            settings.farm_enabled = false;
            settings.pull_enabled = false;
            SetStatus("Hızlı kasma modu kapatıldı.");
        } else {
            settings.quick_mode = mode;
            settings.farm_enabled = true;
            settings.pickup_enabled = true;
            settings.target_monsters = true;
            settings.target_metins = true;
            settings.target_bosses = true;
            if (mode == QuickMode::SuperFarm) {
                settings.pull_enabled = true;
                SetStatus("SÜPER KASMA aktif.");
            } else if (mode == QuickMode::StaticFarm) {
                settings.pull_enabled = true;
                settings.use_current_center = true;
                SetStatus("SABİT DEMET aktif.");
            } else {
                settings.pull_enabled = false;
                SetStatus("DOLAŞARAK KES aktif.");
            }
        }
        changed = true;
    };

    const bool super_active = settings.quick_mode == QuickMode::SuperFarm &&
                              settings.farm_enabled;
    ImGui::PushStyleColor(ImGuiCol_Button,
                          super_active ? super_mode.active : super_mode.color);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, super_mode.active);
    if (ImGui::Button(super_mode.label, ImVec2(width, 34.0F))) {
        activate(QuickMode::SuperFarm);
    }
    ImGui::PopStyleColor(2);

    const float half = (width - 8.0F) * 0.5F;
    for (int i = 0; i < 2; ++i) {
        if (i == 1) ImGui::SameLine();
        const bool active = settings.quick_mode == modes[i].mode && settings.farm_enabled;
        ImGui::PushStyleColor(ImGuiCol_Button,
                              active ? modes[i].active : modes[i].color);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, modes[i].active);
        if (ImGui::Button(modes[i].label, ImVec2(half, 31.0F))) {
            activate(modes[i].mode);
        }
        ImGui::PopStyleColor(2);
    }
}

void GuiApp::RenderRadar(const GameFrame& frame, AutomationSettings& settings,
                         bool& changed) {
    if (frame.player.position_valid) {
        const float dx = frame.player.x - last_player_x_;
        const float dy = frame.player.y - last_player_y_;
        if (heading_valid_ && dx * dx + dy * dy > 4.0F) {
            const float target = std::atan2(dx, dy);
            float delta = target - heading_radians_;
            while (delta > 3.14159265F) delta -= 6.28318530F;
            while (delta < -3.14159265F) delta += 6.28318530F;
            heading_radians_ += delta * 0.35F;
        }
        last_player_x_ = frame.player.x;
        last_player_y_ = frame.player.y;
        heading_valid_ = true;
    }

    const float available = ImGui::GetContentRegionAvail().x;
    const float canvas_size = std::min(450.0F, available * 0.58F);
    const ImVec2 canvas = ImGui::GetCursorScreenPos();
    const ImVec2 center(canvas.x + canvas_size * 0.5F,
                        canvas.y + canvas_size * 0.5F);
    ImGui::InvisibleButton("RadarCanvas", ImVec2(canvas_size, canvas_size));
    const bool hovered = ImGui::IsItemHovered();
    const ImVec2 mouse = ImGui::GetIO().MousePos;

    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(canvas, ImVec2(canvas.x + canvas_size, canvas.y + canvas_size),
                        IM_COL32(5, 12, 24, 245), 8.0F);
    draw->AddRect(canvas, ImVec2(canvas.x + canvas_size, canvas.y + canvas_size),
                  IM_COL32(0, 200, 230, 150), 8.0F, 0, 1.4F);
    draw->PushClipRect(canvas, ImVec2(canvas.x + canvas_size, canvas.y + canvas_size), true);

    const float range = std::max(100.0F, settings.radar_range /
                                               std::max(0.1F, settings.radar_zoom));
    const float scale = (canvas_size * 0.5F - 10.0F) / range;
    for (int ring = 1; ring <= 4; ++ring) {
        draw->AddCircle(center, (canvas_size * 0.5F - 10.0F) * ring / 4.0F,
                        IM_COL32(70, 150, 190, 45), 64, 1.0F);
    }
    draw->AddLine(ImVec2(center.x - canvas_size * 0.5F, center.y),
                  ImVec2(center.x + canvas_size * 0.5F, center.y),
                  IM_COL32(70, 150, 190, 45));
    draw->AddLine(ImVec2(center.x, center.y - canvas_size * 0.5F),
                  ImVec2(center.x, center.y + canvas_size * 0.5F),
                  IM_COL32(70, 150, 190, 45));

    if (settings.farm_enabled) {
        const float farm_center_x = settings.use_current_center
                                        ? frame.player.x
                                        : settings.farm_center_x;
        const float farm_center_y = settings.use_current_center
                                        ? frame.player.y
                                        : settings.farm_center_y;
        const ImVec2 farm_center(
            center.x + (farm_center_x - frame.player.x) * scale,
            center.y - (farm_center_y - frame.player.y) * scale);
        draw->AddCircle(farm_center, settings.farm_radius * scale,
                        IM_COL32(255, 210, 60, 160), 80, 1.5F);
    }

    const Entity* hovered_entity = nullptr;
    float hovered_distance = 12.0F;
    for (const Entity& entity : frame.entities) {
        if (!EntityVisible(settings, entity.kind)) continue;
        if (entity.distance > range) continue;
        const ImVec2 point(center.x + (entity.x - frame.player.x) * scale,
                           center.y - (entity.y - frame.player.y) * scale);
        if (point.x < canvas.x || point.x > canvas.x + canvas_size ||
            point.y < canvas.y || point.y > canvas.y + canvas_size) {
            continue;
        }
        const ImU32 color = EntityColor(entity.kind);
        const float radius = entity.kind == EntityKind::Boss ? 5.5F : 4.0F;
        draw->AddCircleFilled(point, radius, color);
        draw->AddCircle(point, radius + 2.0F, IM_COL32(255, 255, 255, 55), 12, 1.0F);
        if (hovered) {
            const float dx = mouse.x - point.x;
            const float dy = mouse.y - point.y;
            const float pixel_distance = std::sqrt(dx * dx + dy * dy);
            if (pixel_distance < hovered_distance) {
                hovered_distance = pixel_distance;
                hovered_entity = &entity;
            }
        }
    }

    const float direction_x = std::sin(heading_radians_);
    const float direction_y = -std::cos(heading_radians_);
    draw->AddCircleFilled(center, 7.0F, IM_COL32(120, 255, 150, 255));
    draw->AddCircle(center, 10.0F, IM_COL32(120, 255, 150, 130), 20, 1.5F);
    draw->AddLine(center, ImVec2(center.x + direction_x * 22.0F,
                                 center.y + direction_y * 22.0F),
                  IM_COL32(180, 255, 190, 255), 2.5F);
    draw->AddTriangleFilled(
        ImVec2(center.x + direction_x * 29.0F, center.y + direction_y * 29.0F),
        ImVec2(center.x + direction_x * 19.0F - direction_y * 6.0F,
               center.y + direction_y * 19.0F + direction_x * 6.0F),
        ImVec2(center.x + direction_x * 19.0F + direction_y * 6.0F,
               center.y + direction_y * 19.0F - direction_x * 6.0F),
        IM_COL32(150, 255, 175, 255));
    draw->PopClipRect();

    if (hovered_entity != nullptr) {
        ImGui::SetTooltip("%s\nTür: %s\nMesafe: %.0f\nHP: %d / %d",
                          hovered_entity->name.c_str(),
                          EntityKindName(hovered_entity->kind),
                          hovered_entity->distance,
                          hovered_entity->hp, hovered_entity->max_hp);
    }

    ImGui::SameLine();
    ImGui::BeginGroup();
    ImGui::PushItemWidth(210.0F);
    if (ImGui::SliderFloat("Yarıçap##RadarRange", &settings.radar_range,
                           500.0F, 25000.0F, "%.0f")) {
        changed = true;
    }
    if (ImGui::SliderFloat("Zoom##RadarZoom", &settings.radar_zoom,
                           0.25F, 4.0F, "%.2fx")) {
        changed = true;
    }
    if (ImGui::Checkbox("Canavarlar", &settings.radar_show_monsters)) changed = true;
    if (ImGui::Checkbox("Metin taşları", &settings.radar_show_metins)) changed = true;
    if (ImGui::Checkbox("Bosslar", &settings.radar_show_bosses)) changed = true;
    if (ImGui::Checkbox("NPC", &settings.radar_show_npcs)) changed = true;
    if (ImGui::Checkbox("Oyuncular", &settings.radar_show_players)) changed = true;
    if (ImGui::Checkbox("Yakın oyuncu sesli uyarı", &settings.nearby_player_sound)) {
        changed = true;
    }
    if (ImGui::Checkbox("Yakın oyuncuda geçici durdur", &settings.nearby_player_pause)) {
        changed = true;
    }
    if (ImGui::SliderInt("Uyarı aralığı (sn)", &settings.nearby_player_alert_sec,
                         1, 60)) {
        changed = true;
    }
    ImGui::PopItemWidth();
    ImGui::Separator();
    ImGui::TextColored(ImVec4(0.47F, 1.0F, 0.59F, 1.0F), "● Siz");
    ImGui::TextColored(ImVec4(1.0F, 0.27F, 0.33F, 1.0F), "● Canavar");
    ImGui::TextColored(ImVec4(0.0F, 0.90F, 0.92F, 1.0F), "● Metin");
    ImGui::TextColored(ImVec4(0.24F, 0.92F, 0.43F, 1.0F), "● Boss");
    ImGui::TextColored(ImVec4(0.27F, 0.57F, 1.0F, 1.0F), "● NPC");
    ImGui::TextColored(ImVec4(0.74F, 0.35F, 1.0F, 1.0F), "● Oyuncu");
    ImGui::Text("Varlık: %zu", frame.entities.size());
    ImGui::EndGroup();
}

void GuiApp::RenderMap(const ControllerSnapshot& snapshot,
                       AutomationSettings& settings, bool& changed) {
    const GameFrame& frame = snapshot.frame;
    int map_count = 0;
    const MapPreset* maps = MapPresets(map_count);
    settings.selected_map = std::clamp(settings.selected_map, 0, map_count - 1);

    if (settings.automatic_map && frame.connected) {
        const std::uint64_t now = TickMs();
        if (now - last_map_detection_ms_ >= 10000) {
            last_map_detection_ms_ = now;
            controller_->RequestMapDetection();
        }
        if (!snapshot.detected_map_key.empty()) {
            for (int i = 0; i < map_count; ++i) {
                if (snapshot.detected_map_key == maps[i].key &&
                    settings.selected_map != i) {
                    settings.selected_map = i;
                    changed = true;
                    break;
                }
            }
        }
    }

    ImGui::Text("Harita:");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(230.0F);
    if (ImGui::BeginCombo("##MapSelect", maps[settings.selected_map].name)) {
        for (int i = 0; i < map_count; ++i) {
            const bool selected = settings.selected_map == i;
            if (ImGui::Selectable(maps[i].name, selected)) {
                settings.selected_map = i;
                changed = true;
            }
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::Checkbox("Otomatik algıla", &settings.automatic_map)) changed = true;
    ImGui::SameLine();
    if (ImGui::Button("Harita klasörünü aç")) {
        std::error_code ec;
        const std::filesystem::path directory =
            gmb::Utf8Path(ApplicationDirectory()) / L"maps";
        std::filesystem::create_directories(directory, ec);
        ShellExecuteW(nullptr, L"open", directory.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
    ImGui::SameLine();
    if (ImGui::Button("Görselleri yenile")) ReleaseMapTextures();
    ImGui::SameLine();
    if (ImGui::Checkbox("Koordinat ızgarası", &settings.map_show_grid)) changed = true;
    ImGui::SameLine();
    if (ImGui::Checkbox("Tıklayınca ışınlan", &settings.click_to_teleport)) changed = true;

    const MapPreset& preset = maps[settings.selected_map];
    LoadMapTexturesFor(settings.selected_map);
    ID3D11ShaderResourceView* texture =
        map_textures_[static_cast<std::size_t>(settings.selected_map)];

    ImGui::TextColored(ImVec4(0.35F, 0.92F, 1.0F, 1.0F),
                       "Canlı: (%.1f, %.1f) [Minimap: %.0f, %.0f]",
                       frame.player.x, frame.player.y,
                       std::fabs(frame.player.x) / 100.0F,
                       std::fabs(frame.player.y) / 100.0F);
    if (texture != nullptr) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.32F, 0.95F, 0.50F, 1.0F),
                           "Görsel yüklü: maps/%s.png", preset.key);
    } else {
        ImGui::SameLine();
        ImGui::TextDisabled("Görsel yok: maps/%s.png (ızgara kullanılıyor)", preset.key);
    }

    const float map_size = std::min(470.0F, ImGui::GetContentRegionAvail().x * 0.62F);
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 end(origin.x + map_size, origin.y + map_size);
    ImGui::InvisibleButton("TeleportMapCanvas", ImVec2(map_size, map_size));
    const bool hovered = ImGui::IsItemHovered();
    const bool clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
    ImDrawList* draw = ImGui::GetWindowDrawList();

    if (texture != nullptr) {
        draw->AddImage(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(texture)),
                       origin, end);
    } else {
        draw->AddRectFilledMultiColor(origin, end,
                                      IM_COL32(10, 22, 38, 255),
                                      IM_COL32(12, 26, 42, 255),
                                      IM_COL32(5, 13, 26, 255),
                                      IM_COL32(7, 16, 30, 255));
    }
    draw->AddRect(origin, end, IM_COL32(0, 200, 235, 160), 5.0F, 0, 1.4F);
    draw->PushClipRect(origin, end, true);

    auto world_to_map = [&](float x, float y) {
        const float nx = std::clamp(x / preset.width, 0.0F, 1.0F);
        const float ny = std::clamp(std::fabs(y) / preset.height, 0.0F, 1.0F);
        return ImVec2(origin.x + nx * map_size, origin.y + ny * map_size);
    };

    if (settings.map_show_grid) {
        for (int line = 1; line < 5; ++line) {
            const float fraction = static_cast<float>(line) / 5.0F;
            const float x = origin.x + map_size * fraction;
            const float y = origin.y + map_size * fraction;
            draw->AddLine(ImVec2(x, origin.y), ImVec2(x, end.y),
                          IM_COL32(255, 255, 255, 35));
            draw->AddLine(ImVec2(origin.x, y), ImVec2(end.x, y),
                          IM_COL32(255, 255, 255, 35));
            char label_x[24] = {};
            char label_y[24] = {};
            std::snprintf(label_x, sizeof(label_x), "%.0f",
                          preset.width * fraction / 100.0F);
            std::snprintf(label_y, sizeof(label_y), "%.0f",
                          preset.height * fraction / 100.0F);
            draw->AddText(ImVec2(x + 2.0F, origin.y + 2.0F),
                          IM_COL32(220, 235, 255, 150), label_x);
            draw->AddText(ImVec2(origin.x + 3.0F, y + 2.0F),
                          IM_COL32(220, 235, 255, 150), label_y);
        }
    }

    for (const Entity& entity : frame.entities) {
        const ImVec2 point = world_to_map(entity.x, entity.y);
        draw->AddCircleFilled(point, 2.5F, EntityColor(entity.kind));
    }

    if (frame.player.position_valid) {
        const ImVec2 player = world_to_map(frame.player.x, frame.player.y);
        draw->AddCircleFilled(player, 9.0F, IM_COL32(40, 255, 140, 65));
        draw->AddCircleFilled(player, 4.5F, IM_COL32(40, 255, 140, 255));
        draw->AddCircle(player, 7.0F, IM_COL32(255, 255, 255, 210), 20, 1.0F);
    }

    if (hovered) {
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        const float nx = std::clamp((mouse.x - origin.x) / map_size, 0.0F, 1.0F);
        const float ny = std::clamp((mouse.y - origin.y) / map_size, 0.0F, 1.0F);
        const float world_x = nx * preset.width;
        const float world_y = ny * preset.height;
        draw->AddLine(ImVec2(mouse.x, origin.y), ImVec2(mouse.x, end.y),
                      IM_COL32(255, 255, 255, 70));
        draw->AddLine(ImVec2(origin.x, mouse.y), ImVec2(end.x, mouse.y),
                      IM_COL32(255, 255, 255, 70));
        int nearby = 0;
        for (const Entity& entity : frame.entities) {
            if (Distance2D(world_x, world_y, entity.x, entity.y) < 300.0F) ++nearby;
        }
        ImGui::SetTooltip(
            "Harita: %s\nDünya: (%.1f, %.1f)\nMinimap: (%.0f, %.0f)\n"
            "Yakın varlık: %d%s",
            preset.name, world_x, world_y, world_x / 100.0F,
            std::fabs(world_y) / 100.0F, nearby,
            settings.click_to_teleport ? "\n[Sol tık: buraya ışınlan]" : "");
        if (clicked && settings.click_to_teleport) {
            controller_->RequestTeleport(world_x, world_y);
            SetStatus("Harita ışınlanma isteği kuyruğa alındı.");
        }
    }
    draw->PopClipRect();

    ImGui::SameLine();
    ImGui::BeginGroup();
    ImGui::PushItemWidth(175.0F);
    ImGui::Text("Manuel ışınlanma");
    ImGui::InputFloat("X##ManualTeleportX", &manual_map_x_, 100.0F, 1000.0F, "%.0f");
    ImGui::InputFloat("Y##ManualTeleportY", &manual_map_y_, 100.0F, 1000.0F, "%.0f");
    if (ImGui::Button("Koordinata ışınlan", ImVec2(175.0F, 30.0F))) {
        controller_->RequestTeleport(manual_map_x_, manual_map_y_);
        SetStatus("Manuel ışınlanma isteği kuyruğa alındı.");
    }
    if (ImGui::Button("Mevcut konumu yaz", ImVec2(175.0F, 0.0F))) {
        manual_map_x_ = frame.player.x;
        manual_map_y_ = frame.player.y;
    }
    ImGui::PopItemWidth();
    ImGui::TextDisabled("Harita boyutları:\n%.0f x %.0f\nMinimap = dünya / 100",
                        preset.width, preset.height);
    ImGui::EndGroup();
}

void GuiApp::RenderCharacter(const GameFrame& frame, AutomationSettings& settings,
                             bool& changed) {
    (void)frame;
    ImGui::TextColored(ImVec4(0.35F, 0.92F, 1.0F, 1.0F), "Karakter bellek modülleri");
    ImGui::TextDisabled(
        "Ofset config/offsets_default.json (host) içinde tanımlı değilse yazma yapılmaz; okuma ve bot çalışmaya devam eder.");
    ImGui::Separator();

    if (ImGui::Checkbox("Wallhack", &settings.wallhack)) changed = true;
    ImGui::SameLine();
    ImGui::TextDisabled("Duvar/engel bayrağını yapılandırılmış adreste değiştirir.");
    ImGui::Separator();
    if (ImGui::Checkbox("Hareket hızı", &settings.movement_speed_enabled)) changed = true;
    ImGui::SameLine();
    if (ImGui::Button("Sıfırla##MoveSpeedReset")) {
        settings.movement_speed = 1.0F;
        settings.movement_speed_enabled = false;
        changed = true;
    }
    if (ImGui::SliderFloat("Hareket çarpanı", &settings.movement_speed,
                           0.5F, 6.0F, "%.2fx")) {
        changed = true;
    }

    ImGui::Separator();
    if (ImGui::Checkbox("Vuruş hızı", &settings.attack_speed_enabled)) changed = true;
    ImGui::SameLine();
    if (ImGui::Button("Sıfırla##AttackSpeedReset")) {
        settings.attack_speed = 1.0F;
        settings.attack_speed_enabled = false;
        changed = true;
    }
    if (ImGui::SliderFloat("Vuruş çarpanı", &settings.attack_speed,
                           0.5F, 6.0F, "%.2fx")) {
        changed = true;
    }

    ImGui::Separator();
    if (ImGui::Checkbox("No-knockback / anti-fly", &settings.no_knockback)) changed = true;
    ImGui::TextDisabled(
        "Bu özellikler hedef istemcinin doğrulanmış ofsetlerini gerektirir; yanlış adrese yazma yapılmaz.");
}

void GuiApp::RenderAutomation(const ControllerSnapshot& snapshot,
                              AutomationSettings& settings, bool& changed) {
    if (!message_buffer_ready_) {
        std::snprintf(message_buffer_, sizeof(message_buffer_), "%s",
                      settings.auto_message_text.c_str());
        message_buffer_ready_ = true;
    }

    if (ImGui::BeginTabBar("AutomationTabs")) {
        if (ImGui::BeginTabItem("HP / SP")) {
            ImGui::TextColored(ImVec4(1.0F, 0.4F, 0.45F, 1.0F), "Otomatik HP potu");
            if (ImGui::Checkbox("HP potu aktif", &settings.hp_enabled)) changed = true;
            if (ImGui::SliderInt("HP eşiği (%)", &settings.hp_percent, 1, 99)) changed = true;
            if (KeySelector("HP tuşu", settings.hp_key)) changed = true;
            if (ImGui::InputInt("HP aralığı (ms)", &settings.hp_interval_ms, 50, 250)) {
                settings.hp_interval_ms = std::clamp(settings.hp_interval_ms, 50, 60000);
                changed = true;
            }
            ImGui::Separator();
            ImGui::TextColored(ImVec4(0.35F, 0.60F, 1.0F, 1.0F), "Otomatik SP potu");
            if (ImGui::Checkbox("SP potu aktif", &settings.sp_enabled)) changed = true;
            if (ImGui::SliderInt("SP eşiği (%)", &settings.sp_percent, 1, 99)) changed = true;
            if (KeySelector("SP tuşu", settings.sp_key)) changed = true;
            if (ImGui::InputInt("SP aralığı (ms)", &settings.sp_interval_ms, 50, 250)) {
                settings.sp_interval_ms = std::clamp(settings.sp_interval_ms, 50, 60000);
                changed = true;
            }
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Skill 1-6 / F1-F4")) {
            ImGui::TextDisabled(
                "Her slot bağımsız açılır; cooldown dolunca arka planda tuş gönderilir.");
            if (ImGui::BeginTable("SkillTable", 4,
                                  ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
                ImGui::TableSetupColumn("Slot");
                ImGui::TableSetupColumn("Aktif");
                ImGui::TableSetupColumn("Tuş");
                ImGui::TableSetupColumn("Cooldown (ms)");
                ImGui::TableHeadersRow();
                for (int i = 0; i < 10; ++i) {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::Text("%s", settings.skills[i].label);
                    ImGui::TableNextColumn();
                    ImGui::PushID(i);
                    if (ImGui::Checkbox("##SkillEnabled", &settings.skills[i].enabled)) {
                        changed = true;
                    }
                    ImGui::TableNextColumn();
                    if (KeySelector("##SkillKey", settings.skills[i].virtual_key)) {
                        changed = true;
                    }
                    ImGui::TableNextColumn();
                    ImGui::SetNextItemWidth(150.0F);
                    if (ImGui::InputInt("##SkillCooldown",
                                        &settings.skills[i].cooldown_ms, 100, 500)) {
                        settings.skills[i].cooldown_ms =
                            std::clamp(settings.skills[i].cooldown_ms, 100, 600000);
                        changed = true;
                    }
                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Kasma / Çekme")) {
            if (ImGui::Checkbox("Otomatik kasma", &settings.farm_enabled)) changed = true;
            if (ImGui::Checkbox("Merkez = oyuncu (kapalıyken sabit merkez)",
                                &settings.use_current_center)) {
                changed = true;
            }
            if (ImGui::Button("Kasma merkezini mevcut konuma ayarla")) {
                settings.farm_center_x = snapshot.frame.player.x;
                settings.farm_center_y = snapshot.frame.player.y;
                settings.use_current_center = false;
                changed = true;
            }
            ImGui::SameLine();
            ImGui::Text("Merkez: (%.0f, %.0f)", settings.farm_center_x,
                        settings.farm_center_y);
            if (ImGui::SliderFloat("Kasma yarıçapı", &settings.farm_radius,
                                   100.0F, 10000.0F, "%.0f")) {
                changed = true;
            }
            ImGui::Separator();
            if (ImGui::Checkbox("Toplu çekme", &settings.pull_enabled)) changed = true;
            if (ImGui::SliderFloat("Çekme menzili", &settings.pull_range,
                                   50.0F, 5000.0F, "%.0f")) {
                changed = true;
            }
            if (ImGui::InputInt("Çekme aralığı (ms)", &settings.pull_interval_ms,
                                50, 250)) {
                settings.pull_interval_ms = std::clamp(settings.pull_interval_ms,
                                                       50, 60000);
                changed = true;
            }
            if (KeySelector("Saldırı tuşu", settings.attack_key)) changed = true;
            ImGui::Separator();
            ImGui::Text("Hedef filtreleri ve öncelikleri (1 = en yüksek)");
            if (ImGui::Checkbox("Canavar", &settings.target_monsters)) changed = true;
            ImGui::SameLine();
            ImGui::SetNextItemWidth(100.0F);
            if (ImGui::InputInt("Öncelik##MonsterPriority",
                                &settings.monster_priority, 1, 1)) {
                settings.monster_priority = std::clamp(settings.monster_priority, 1, 5);
                changed = true;
            }
            if (ImGui::Checkbox("Metin", &settings.target_metins)) changed = true;
            ImGui::SameLine();
            ImGui::SetNextItemWidth(100.0F);
            if (ImGui::InputInt("Öncelik##MetinPriority",
                                &settings.metin_priority, 1, 1)) {
                settings.metin_priority = std::clamp(settings.metin_priority, 1, 5);
                changed = true;
            }
            if (ImGui::Checkbox("Boss", &settings.target_bosses)) changed = true;
            ImGui::SameLine();
            ImGui::SetNextItemWidth(100.0F);
            if (ImGui::InputInt("Öncelik##BossPriority",
                                &settings.boss_priority, 1, 1)) {
                settings.boss_priority = std::clamp(settings.boss_priority, 1, 5);
                changed = true;
            }
            if (ImGui::Checkbox("NPC", &settings.target_npcs)) changed = true;
            ImGui::SameLine();
            ImGui::SetNextItemWidth(100.0F);
            if (ImGui::InputInt("Öncelik##NpcPriority", &settings.npc_priority, 1, 1)) {
                settings.npc_priority = std::clamp(settings.npc_priority, 1, 5);
                changed = true;
            }
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Toplama / Dirilme")) {
            if (ImGui::Checkbox("Otomatik eşya toplama", &settings.pickup_enabled)) {
                changed = true;
            }
            if (KeySelector("Toplama tuşu", settings.pickup_key)) changed = true;
            if (ImGui::InputInt("Toplama aralığı (ms)", &settings.pickup_interval_ms,
                                50, 250)) {
                settings.pickup_interval_ms = std::clamp(settings.pickup_interval_ms,
                                                         50, 60000);
                changed = true;
            }
            ImGui::Separator();
            if (ImGui::Checkbox("Otomatik dirilme", &settings.auto_respawn)) changed = true;
            int respawn_mode = static_cast<int>(settings.respawn_mode);
            if (ImGui::RadioButton("Burada Başla", &respawn_mode,
                                   static_cast<int>(RespawnMode::Here))) {
                settings.respawn_mode = RespawnMode::Here;
                changed = true;
            }
            ImGui::SameLine();
            if (ImGui::RadioButton("Şehirde Başla", &respawn_mode,
                                   static_cast<int>(RespawnMode::Town))) {
                settings.respawn_mode = RespawnMode::Town;
                changed = true;
            }
            if (ImGui::InputInt("Dirilme gecikmesi (ms)", &settings.respawn_delay_ms,
                                250, 500)) {
                settings.respawn_delay_ms = std::clamp(settings.respawn_delay_ms,
                                                       0, 60000);
                changed = true;
            }
            ImGui::TextDisabled(
                "Dirilme pencereleri istemciye göre farklıysa koordinatlar config ile güncellenmelidir.");
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Balık")) {
            const bool fishing = settings.fishing_enabled;
            ImGui::PushStyleColor(ImGuiCol_Button,
                                  fishing ? ImVec4(0.60F, 0.12F, 0.12F, 1.0F)
                                          : ImVec4(0.04F, 0.42F, 0.30F, 1.0F));
            if (ImGui::Button(fishing ? "BALIĞI DURDUR" : "BALIĞI BAŞLAT",
                              ImVec2(220.0F, 34.0F))) {
                settings.fishing_enabled = !settings.fishing_enabled;
                changed = true;
            }
            ImGui::PopStyleColor();
            if (KeySelector("Yem / slot tuşu", settings.fishing_bait_key)) changed = true;
            if (ImGui::InputInt("Yem sayısı", &settings.fishing_bait_count, 1, 10)) {
                settings.fishing_bait_count = std::clamp(settings.fishing_bait_count,
                                                         0, 9999);
                changed = true;
            }
            if (ImGui::InputInt("Min tepki (ms)", &settings.fishing_min_reaction_ms,
                                50, 100)) {
                settings.fishing_min_reaction_ms =
                    std::clamp(settings.fishing_min_reaction_ms, 50, 10000);
                changed = true;
            }
            if (ImGui::InputInt("Maks tepki (ms)", &settings.fishing_max_reaction_ms,
                                50, 100)) {
                settings.fishing_max_reaction_ms = std::clamp(
                    settings.fishing_max_reaction_ms,
                    settings.fishing_min_reaction_ms, 15000);
                changed = true;
            }
            ImGui::Text("Sayaç: %d", snapshot.fishing_count);
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Otomatik Mesaj")) {
            if (ImGui::Checkbox("Zamanlı mesaj aktif", &settings.auto_message_enabled)) {
                changed = true;
            }
            int message_type = settings.auto_message_shout ? 1 : 0;
            if (ImGui::RadioButton("Normal", &message_type, 0)) {
                settings.auto_message_shout = false;
                changed = true;
            }
            ImGui::SameLine();
            if (ImGui::RadioButton("Shout / Bağır", &message_type, 1)) {
                settings.auto_message_shout = true;
                changed = true;
            }
            if (ImGui::InputInt("Aralık (saniye)", &settings.auto_message_interval_sec,
                                5, 30)) {
                settings.auto_message_interval_sec =
                    std::clamp(settings.auto_message_interval_sec, 5, 86400);
                changed = true;
            }
            if (ImGui::InputTextMultiline("Mesaj##AutoMessage", message_buffer_,
                                          sizeof(message_buffer_),
                                          ImVec2(-1.0F, 90.0F))) {
                settings.auto_message_text = message_buffer_;
                changed = true;
            }
            ImGui::TextDisabled(
                "Mesajlar arka plan girişi seçiliyse oyun HWND'sine gönderilir.");
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
}

void GuiApp::RenderLogs(const ControllerSnapshot& snapshot,
                        AutomationSettings& settings, bool& changed) {
    if (ImGui::Checkbox("Canlı log", &settings.show_logs)) changed = true;
    if (!settings.show_logs) return;

    ImGui::SameLine();
    ImGui::TextDisabled("| %s", snapshot.automation_status.c_str());
    ImGui::BeginChild("LiveLog", ImVec2(0.0F, 145.0F), true,
                      ImGuiWindowFlags_HorizontalScrollbar);
    for (const LogLine& line : snapshot.logs) {
        ImVec4 color(0.78F, 0.87F, 0.95F, 1.0F);
        if (line.level == 2) color = ImVec4(1.0F, 0.78F, 0.25F, 1.0F);
        if (line.level == 3) color = ImVec4(1.0F, 0.30F, 0.35F, 1.0F);
        const char* time_text = line.local_time.empty() ? "--:--:--"
                                                        : line.local_time.c_str();
        ImGui::TextColored(color, "[%s] %s", time_text, line.text.c_str());
    }
    if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 30.0F) {
        ImGui::SetScrollHereY(1.0F);
    }
    ImGui::EndChild();
}

void GuiApp::RenderFrame() {
    const ControllerSnapshot snapshot = controller_->Snapshot();
    AutomationSettings settings = snapshot.settings;
    bool changed = false;

    const ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(0.0F, 0.0F));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0F);
    ImGui::Begin("##MainWindow", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    RenderTopBar(snapshot, settings, changed);
    RenderPlayerCard(snapshot.frame, settings);
    RenderQuickModes(settings, changed);

    if (!compact_applied_) {
        ImGui::BeginChild("MainScroll", ImVec2(0.0F, 0.0F), false);
        if (ImGui::BeginTabBar("MainTabs")) {
            if (ImGui::BeginTabItem("Radar")) {
                RenderRadar(snapshot.frame, settings, changed);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Işınlanma Haritası")) {
                RenderMap(snapshot, settings, changed);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Karakter")) {
                RenderCharacter(snapshot.frame, settings, changed);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Otomasyon")) {
                RenderAutomation(snapshot, settings, changed);
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::Separator();
        RenderLogs(snapshot, settings, changed);
        ImGui::EndChild();
    } else {
        ImGui::Separator();
        RenderLogs(snapshot, settings, changed);
        ImGui::TextDisabled(
            "F10 her zaman acil durdurur. Tam panel için Normal düğmesini kullanın.");
    }

    ImGui::End();
    ImGui::PopStyleVar();

    if (changed) controller_->UpdateSettings(settings);
}

int GuiApp::Run() {
    while (running_) {
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
            if (message.message == WM_QUIT) running_ = false;
        }
        if (!running_) break;
        if (IsIconic(hwnd_)) {
            Sleep(25);
            continue;
        }

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        RenderFrame();
        ImGui::Render();

        const float clear_color[4] = {0.018F, 0.028F, 0.052F, 1.0F};
        if (render_target_ != nullptr) {
            device_context_->OMSetRenderTargets(1, &render_target_, nullptr);
            device_context_->ClearRenderTargetView(render_target_, clear_color);
            ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        }
        const HRESULT present = swap_chain_->Present(1, 0);
        if (present == DXGI_STATUS_OCCLUDED) Sleep(20);
    }
    return 0;
}

void GuiApp::Shutdown() {
    ReleaseMapTextures();
    if (imgui_initialized_) {
        ImGui_ImplDX11_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        imgui_initialized_ = false;
    }
    CleanupDevice();
    if (hwnd_ != nullptr) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    if (instance_ != nullptr) {
        UnregisterClassW(L"GameMemoryBridgeHostWindow", instance_);
        instance_ = nullptr;
    }
    if (g_app_instance == this) g_app_instance = nullptr;
}

} // namespace gmb::host
