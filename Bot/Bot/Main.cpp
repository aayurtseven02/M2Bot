#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <dwmapi.h>
#include <d3d11.h>
#include <tchar.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>
#include "imgui/imgui.h"
#include "imgui/imgui_impl_win32.h"
#include "imgui/imgui_impl_dx11.h"
#include "Memory.h"
#include "Bot.h"

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dwmapi.lib")

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace {

ID3D11Device* g_pd3dDevice = nullptr;
ID3D11DeviceContext* g_pd3dDeviceContext = nullptr;
IDXGISwapChain* g_pSwapChain = nullptr;
ID3D11RenderTargetView* g_mainRenderTargetView = nullptr;
bool g_isOverlayMode = false;

struct WindowSearchCtx {
    DWORD pid = 0;
    HWND bestHwnd = nullptr;
    long long bestArea = -1;
};

BOOL CALLBACK EnumGameWindowsProc(HWND hwnd, LPARAM lParam) {
    auto* ctx = reinterpret_cast<WindowSearchCtx*>(lParam);
    if (!ctx) {
        return FALSE;
    }

    DWORD windowPid = 0;
    GetWindowThreadProcessId(hwnd, &windowPid);
    if (windowPid != ctx->pid) {
        return TRUE;
    }

    if (!IsWindowVisible(hwnd) || GetWindow(hwnd, GW_OWNER) != nullptr) {
        return TRUE;
    }

    RECT rc{};
    if (!GetWindowRect(hwnd, &rc)) {
        return TRUE;
    }

    const long long width = static_cast<long long>(rc.right - rc.left);
    const long long height = static_cast<long long>(rc.bottom - rc.top);
    if (width < 200 || height < 150) {
        return TRUE;
    }

    const long long area = width * height;
    if (area > ctx->bestArea) {
        ctx->bestArea = area;
        ctx->bestHwnd = hwnd;
    }
    return TRUE;
}

HWND FindMainGameWindow(DWORD pid) {
    if (pid == 0) {
        return nullptr;
    }
    WindowSearchCtx ctx{};
    ctx.pid = pid;
    EnumWindows(EnumGameWindowsProc, reinterpret_cast<LPARAM>(&ctx));
    return ctx.bestHwnd;
}

std::string WideToUtf8(const std::wstring& wide) {
    if (wide.empty()) {
        return {};
    }
    const int needed = WideCharToMultiByte(
        CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) {
        return {};
    }
    std::string utf8(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(
        CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), utf8.data(), needed, nullptr, nullptr);
    return utf8;
}

std::string GetExecutableDirPath(const wchar_t* fileName) {
    wchar_t exePath[MAX_PATH]{};
    const DWORD len = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) {
        return WideToUtf8(fileName);
    }

    std::wstring path(exePath, len);
    const size_t slash = path.find_last_of(L"\\/");
    if (slash != std::wstring::npos) {
        path.resize(slash + 1);
    } else {
        path.clear();
    }
    path += fileName;
    return WideToUtf8(path);
}

void LoadTurkishUiFont(ImGuiIO& io) {
    wchar_t winDir[MAX_PATH]{};
    const UINT len = GetWindowsDirectoryW(winDir, MAX_PATH);
    if (len > 0 && len < MAX_PATH) {
        std::wstring fontPathW(winDir, len);
        fontPathW += L"\\Fonts\\segoeui.ttf";
        if (GetFileAttributesW(fontPathW.c_str()) != INVALID_FILE_ATTRIBUTES) {
            const std::string fontPathUtf8 = WideToUtf8(fontPathW);
            if (io.Fonts->AddFontFromFileTTF(fontPathUtf8.c_str(), 16.0f) != nullptr) {
                return;
            }
        }
    }
    io.Fonts->AddFontDefault();
}

void ApplyNeonCyberStyle() {
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 8.0f;
    style.ChildRounding = 6.0f;
    style.FrameRounding = 5.0f;
    style.PopupRounding = 6.0f;
    style.GrabRounding = 4.0f;
    style.TabRounding = 6.0f;
    style.ScrollbarRounding = 6.0f;
    style.WindowBorderSize = 1.0f;
    style.ChildBorderSize = 1.0f;
    style.FrameBorderSize = 1.0f;
    style.WindowPadding = ImVec2(10.0f, 10.0f);
    style.FramePadding = ImVec2(8.0f, 4.0f);
    style.ItemSpacing = ImVec2(8.0f, 6.0f);

    ImVec4* colors = style.Colors;
    colors[ImGuiCol_Text] = ImVec4(0.91f, 0.96f, 1.00f, 1.00f);
    colors[ImGuiCol_TextDisabled] = ImVec4(0.48f, 0.62f, 0.78f, 0.85f);
    colors[ImGuiCol_WindowBg] = ImVec4(0.04f, 0.05f, 0.10f, 0.94f);
    colors[ImGuiCol_ChildBg] = ImVec4(0.05f, 0.07f, 0.14f, 0.78f);
    colors[ImGuiCol_PopupBg] = ImVec4(0.05f, 0.07f, 0.14f, 0.97f);
    colors[ImGuiCol_Border] = ImVec4(0.00f, 0.80f, 0.98f, 0.36f);
    colors[ImGuiCol_BorderShadow] = ImVec4(0.85f, 0.18f, 0.82f, 0.10f);
    colors[ImGuiCol_TitleBg] = ImVec4(0.04f, 0.06f, 0.12f, 1.00f);
    colors[ImGuiCol_TitleBgActive] = ImVec4(0.06f, 0.12f, 0.24f, 1.00f);
    colors[ImGuiCol_FrameBg] = ImVec4(0.07f, 0.12f, 0.22f, 0.90f);
    colors[ImGuiCol_FrameBgHovered] = ImVec4(0.10f, 0.20f, 0.36f, 0.96f);
    colors[ImGuiCol_FrameBgActive] = ImVec4(0.13f, 0.28f, 0.48f, 1.00f);
    colors[ImGuiCol_Button] = ImVec4(0.08f, 0.21f, 0.38f, 0.96f);
    colors[ImGuiCol_ButtonHovered] = ImVec4(0.12f, 0.34f, 0.58f, 1.00f);
    colors[ImGuiCol_ButtonActive] = ImVec4(0.18f, 0.48f, 0.76f, 1.00f);
    colors[ImGuiCol_Header] = ImVec4(0.08f, 0.24f, 0.44f, 0.85f);
    colors[ImGuiCol_HeaderHovered] = ImVec4(0.12f, 0.36f, 0.62f, 0.95f);
    colors[ImGuiCol_HeaderActive] = ImVec4(0.18f, 0.48f, 0.78f, 1.00f);
    colors[ImGuiCol_CheckMark] = ImVec4(0.00f, 0.96f, 1.00f, 1.00f);
    colors[ImGuiCol_SliderGrab] = ImVec4(0.00f, 0.88f, 1.00f, 1.00f);
    colors[ImGuiCol_SliderGrabActive] = ImVec4(0.95f, 0.28f, 0.84f, 1.00f);
    colors[ImGuiCol_Tab] = ImVec4(0.06f, 0.10f, 0.20f, 0.96f);
    colors[ImGuiCol_TabSelected] = ImVec4(0.08f, 0.42f, 0.68f, 1.00f);
    colors[ImGuiCol_TabHovered] = ImVec4(0.14f, 0.32f, 0.56f, 1.00f);
    colors[ImGuiCol_Separator] = ImVec4(0.00f, 0.82f, 0.98f, 0.30f);
    colors[ImGuiCol_PlotHistogram] = ImVec4(0.00f, 0.92f, 0.98f, 1.00f);
    colors[ImGuiCol_ScrollbarBg] = ImVec4(0.03f, 0.05f, 0.10f, 0.85f);
    colors[ImGuiCol_ScrollbarGrab] = ImVec4(0.08f, 0.38f, 0.58f, 0.85f);
    colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.00f, 0.72f, 0.92f, 0.95f);
}

void RenderNeon3DBackdrop(ImDrawList* draw, const ImVec2& pos, const ImVec2& size, float timeSec) {
    if (!draw || size.x < 40.0f || size.y < 40.0f) {
        return;
    }

    const ImVec2 maxPos(pos.x + size.x, pos.y + size.y);
    draw->PushClipRect(pos, maxPos, true);

    // Subtle top cyan-to-magenta cyber aurora glow
    draw->AddRectFilledMultiColor(
        pos,
        ImVec2(maxPos.x, pos.y + size.y * 0.45f),
        IM_COL32(0, 120, 185, 22),
        IM_COL32(145, 25, 175, 22),
        IM_COL32(25, 10, 45, 6),
        IM_COL32(0, 35, 65, 6));

    // 3D perspective synthwave floor grid in lower half
    const float horizonY = pos.y + size.y * 0.58f;
    const float bottomY = maxPos.y;
    const float centerX = pos.x + size.x * 0.5f;
    const float gridHeight = std::max(20.0f, bottomY - horizonY);

    draw->AddLine(
        ImVec2(pos.x, horizonY),
        ImVec2(maxPos.x, horizonY),
        IM_COL32(0, 225, 255, 38),
        1.0f);

    constexpr int kRayCount = 10;
    for (int i = -kRayCount; i <= kRayCount; ++i) {
        const float frac = static_cast<float>(i) / static_cast<float>(kRayCount);
        const float topX = centerX + frac * size.x * 0.18f;
        const float botX = centerX + frac * size.x * 1.15f;
        const ImU32 rayCol = (i == 0) ? IM_COL32(220, 60, 235, 34) : IM_COL32(0, 180, 240, 22);
        draw->AddLine(ImVec2(topX, horizonY), ImVec2(botX, bottomY), rayCol, 1.0f);
    }

    const float scroll = std::fmod(timeSec * 0.35f, 1.0f);
    constexpr int kDepthRows = 7;
    for (int r = 0; r < kDepthRows; ++r) {
        const float t = (static_cast<float>(r) + scroll) / static_cast<float>(kDepthRows);
        const float perspT = t * t;
        const float y = horizonY + perspT * gridHeight;
        const int alpha = static_cast<int>(10.0f + perspT * 30.0f);
        draw->AddLine(ImVec2(pos.x, y), ImVec2(maxPos.x, y), IM_COL32(0, 200, 255, alpha), 1.0f);
    }

    // Floating holographic corner accents
    for (int k = 0; k < 4; ++k) {
        const float phase = timeSec * 0.7f + static_cast<float>(k) * 1.57f;
        const float nx = pos.x + size.x * (0.16f + 0.22f * static_cast<float>(k)) + std::sin(phase) * 12.0f;
        const float ny = pos.y + size.y * (0.20f + 0.14f * static_cast<float>(k % 2)) + std::cos(phase * 1.3f) * 8.0f;
        const ImU32 col = (k % 2 == 0) ? IM_COL32(0, 235, 255, 28) : IM_COL32(235, 65, 225, 28);
        draw->AddCircle(ImVec2(nx, ny), 10.0f + static_cast<float>(k % 2) * 5.0f, col, 16, 1.0f);
    }

    draw->PopClipRect();
}

void CreateRenderTarget() {
    if (!g_pSwapChain || !g_pd3dDevice) {
        return;
    }
    ID3D11Texture2D* pBackBuffer = nullptr;
    if (SUCCEEDED(g_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer))) && pBackBuffer) {
        g_pd3dDevice->CreateRenderTargetView(pBackBuffer, nullptr, &g_mainRenderTargetView);
        pBackBuffer->Release();
    }
}

void CleanupRenderTarget() {
    if (g_mainRenderTargetView) {
        g_mainRenderTargetView->Release();
        g_mainRenderTargetView = nullptr;
    }
}

bool CreateDeviceD3D(HWND hWnd) {
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Width = 0;
    sd.BufferDesc.Height = 0;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hWnd;
    sd.SampleDesc.Count = 1;
    sd.SampleDesc.Quality = 0;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    UINT createDeviceFlags = 0;
    D3D_FEATURE_LEVEL featureLevel{};
    const D3D_FEATURE_LEVEL featureLevelArray[2] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };

    HRESULT res = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, createDeviceFlags,
        featureLevelArray, 2, D3D11_SDK_VERSION, &sd,
        &g_pSwapChain, &g_pd3dDevice, &featureLevel, &g_pd3dDeviceContext);
    if (res == DXGI_ERROR_UNSUPPORTED) {
        res = D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_WARP, nullptr, createDeviceFlags,
            featureLevelArray, 2, D3D11_SDK_VERSION, &sd,
            &g_pSwapChain, &g_pd3dDevice, &featureLevel, &g_pd3dDeviceContext);
    }
    if (FAILED(res)) {
        return false;
    }

    CreateRenderTarget();
    return (g_mainRenderTargetView != nullptr);
}

void CleanupDeviceD3D() {
    CleanupRenderTarget();
    if (g_pSwapChain) { g_pSwapChain->Release(); g_pSwapChain = nullptr; }
    if (g_pd3dDeviceContext) { g_pd3dDeviceContext->Release(); g_pd3dDeviceContext = nullptr; }
    if (g_pd3dDevice) { g_pd3dDevice->Release(); g_pd3dDevice = nullptr; }
}

bool GetGameClientScreenRect(HWND gameHwnd, RECT& outRect) {
    if (gameHwnd && IsWindow(gameHwnd) && IsWindowVisible(gameHwnd) && !IsIconic(gameHwnd)) {
        RECT client{};
        if (GetClientRect(gameHwnd, &client)) {
            POINT topLeft{ client.left, client.top };
            POINT bottomRight{ client.right, client.bottom };
            if (ClientToScreen(gameHwnd, &topLeft) && ClientToScreen(gameHwnd, &bottomRight)) {
                if ((bottomRight.x - topLeft.x) >= 200 && (bottomRight.y - topLeft.y) >= 150) {
                    outRect = { topLeft.x, topLeft.y, bottomRight.x, bottomRight.y };
                    return true;
                }
            }
        }
    }

    RECT workArea{};
    if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0)) {
        outRect = workArea;
        return true;
    }

    outRect = { 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
    return true;
}

void SetClickThrough(HWND hwnd, bool enable) {
    LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    const bool hasTransparent = (exStyle & WS_EX_TRANSPARENT) != 0;
    if (enable == hasTransparent) {
        return;
    }
    if (enable) {
        exStyle |= WS_EX_TRANSPARENT;
    } else {
        exStyle &= ~WS_EX_TRANSPARENT;
    }
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, exStyle);
}

void ApplyWindowMode(HWND hwnd, HWND gameHwnd, const UiWindowState& state, RECT& savedPanelRect) {
    const bool wasOverlay = g_isOverlayMode;
    g_isOverlayMode = state.overlayMode;

    if (state.overlayMode) {
        if (!wasOverlay) {
            GetWindowRect(hwnd, &savedPanelRect);
        }

        SetWindowLongPtrW(hwnd, GWL_STYLE, static_cast<LONG_PTR>(WS_POPUP | WS_VISIBLE));
        SetWindowLongPtrW(
            hwnd,
            GWL_EXSTYLE,
            static_cast<LONG_PTR>(WS_EX_TOPMOST | WS_EX_LAYERED));

        ImGui_ImplWin32_EnableAlphaCompositing(hwnd);

        RECT targetRect{};
        GetGameClientScreenRect(gameHwnd, targetRect);
        SetWindowPos(
            hwnd,
            HWND_TOPMOST,
            targetRect.left,
            targetRect.top,
            targetRect.right - targetRect.left,
            targetRect.bottom - targetRect.top,
            SWP_FRAMECHANGED | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    } else {
        DWM_BLURBEHIND bb{};
        bb.dwFlags = DWM_BB_ENABLE;
        bb.fEnable = FALSE;
        DwmEnableBlurBehindWindow(hwnd, &bb);

        SetWindowLongPtrW(hwnd, GWL_STYLE, static_cast<LONG_PTR>(WS_OVERLAPPEDWINDOW | WS_VISIBLE));
        SetWindowLongPtrW(
            hwnd,
            GWL_EXSTYLE,
            static_cast<LONG_PTR>(state.alwaysOnTop ? WS_EX_TOPMOST : 0));

        const int width = std::max<int>(480, savedPanelRect.right - savedPanelRect.left);
        const int height = std::max<int>(560, savedPanelRect.bottom - savedPanelRect.top);
        SetWindowPos(
            hwnd,
            state.alwaysOnTop ? HWND_TOPMOST : HWND_NOTOPMOST,
            savedPanelRect.left,
            savedPanelRect.top,
            width,
            height,
            SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    }
}

void UpdateAlwaysOnTop(HWND hwnd, bool alwaysOnTop) {
    if (g_isOverlayMode) {
        return;
    }
    SetWindowPos(
        hwnd,
        alwaysOnTop ? HWND_TOPMOST : HWND_NOTOPMOST,
        0, 0, 0, 0,
        SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam)) {
        return true;
    }

    switch (msg) {
    case WM_SIZE:
        if (g_pd3dDevice != nullptr && wParam != SIZE_MINIMIZED) {
            const UINT width = LOWORD(lParam);
            const UINT height = HIWORD(lParam);
            if (width > 0 && height > 0) {
                CleanupRenderTarget();
                if (SUCCEEDED(g_pSwapChain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0))) {
                    CreateRenderTarget();
                }
            }
        }
        return 0;

    case WM_GETMINMAXINFO:
        if (!g_isOverlayMode && lParam != 0) {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
            mmi->ptMinTrackSize.x = 420;
            mmi->ptMinTrackSize.y = 480;
            return 0;
        }
        break;

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int) {
    ImGui_ImplWin32_EnableDpiAwareness();

    WNDCLASSEXW wc{
        sizeof(WNDCLASSEXW), CS_CLASSDC, WndProc, 0L, 0L,
        hInstance, nullptr, nullptr, nullptr, nullptr,
        L"M2BotPanelClass", nullptr
    };
    RegisterClassExW(&wc);

    RECT savedPanelRect{ 100, 100, 620, 740 };
    HWND hwnd = CreateWindowW(
        wc.lpszClassName,
        L"M2Bot Kontrol Paneli",
        WS_OVERLAPPEDWINDOW,
        savedPanelRect.left,
        savedPanelRect.top,
        savedPanelRect.right - savedPanelRect.left,
        savedPanelRect.bottom - savedPanelRect.top,
        nullptr,
        nullptr,
        wc.hInstance,
        nullptr);

    if (!hwnd || !CreateDeviceD3D(hwnd)) {
        CleanupDeviceD3D();
        if (hwnd) {
            DestroyWindow(hwnd);
        }
        UnregisterClassW(wc.lpszClassName, wc.hInstance);
        return 1;
    }

    ShowWindow(hwnd, SW_SHOWDEFAULT);
    UpdateWindow(hwnd);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    LoadTurkishUiFont(io);
    ApplyNeonCyberStyle();

    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(g_pd3dDevice, g_pd3dDeviceContext);

    MemoryManager memory;
    GameAutomationEngine bot;
    UiWindowState windowState{};

    const std::string baseDir = GetExecutableDirPath(L"");
    const std::string offsetsPath = GetExecutableDirPath(L"offsets.ini");
    const std::string settingsPath = GetExecutableDirPath(L"settings.ini");
    bot.SetBaseDirectory(baseDir);
    bot.SetOffsetsFilePath(offsetsPath);
    bot.SetSettingsFilePath(settingsPath);
    std::error_code fsErr;
    if (std::filesystem::exists(Metin2::PathFromUtf8(offsetsPath), fsErr)) {
        bot.LoadOffsetsFromFile(offsetsPath);
    }
    if (std::filesystem::exists(Metin2::PathFromUtf8(settingsPath), fsErr)) {
        bot.LoadSettingsFromFile(settingsPath);
    }

    bool done = false;
    bool wasAttached = false;
    bool wasInsertDown = false;
    bool wasF10Down = false;
    ULONGLONG lastAttachAttemptTick = 0;
    ULONGLONG lastProcessScanTick = 0;
    ULONGLONG lastOverlaySyncTick = 0;
    std::vector<ProcessMatch> matchingProcesses;
    RECT overlayMenuScreenRect{ 0, 0, 0, 0 };

    while (!done) {
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if (msg.message == WM_QUIT) {
                done = true;
            }
        }
        if (done) {
            break;
        }

        const ULONGLONG nowTick = GetTickCount64();

        // Kısayollar: INSERT (Overlay/Panel gizle-göster), F10 (Acil Durdurma)
        const bool insertDown = (GetAsyncKeyState(VK_INSERT) & 0x8000) != 0;
        if (insertDown && !wasInsertDown) {
            if (windowState.overlayMode) {
                windowState.menuVisible = !windowState.menuVisible;
            } else {
                const bool visible = IsWindowVisible(hwnd) != FALSE;
                ShowWindow(hwnd, visible ? SW_HIDE : SW_SHOW);
                if (!visible) {
                    SetForegroundWindow(hwnd);
                }
            }
        }
        wasInsertDown = insertDown;

        const bool f10Down = (GetAsyncKeyState(VK_F10) & 0x8000) != 0;
        if (f10Down && !wasF10Down) {
            bot.EmergencyStop();
        }
        wasF10Down = f10Down;

        // Coklu istemci taramasi (1 saniyede bir)
        const std::wstring targetExeW = MemoryManager::Utf8ToWide(bot.GetOffsets().processName);
        if (nowTick - lastProcessScanTick >= 1000) {
            lastProcessScanTick = nowTick;
            matchingProcesses = MemoryManager::FindProcessesByName(targetExeW.c_str());
        }

        // Surec baglantisi ve pencere takibi
        if (!memory.IsAttached()) {
            if (wasAttached) {
                wasAttached = false;
                bot.RestoreMemoryMods(memory);
                memory.Close();
                bot.ResetTarget();
                bot.AddLog("Hedef surec baglantisi kesildi.");
            }

            if (nowTick - lastAttachAttemptTick >= 500) {
                lastAttachAttemptTick = nowTick;
                if (memory.Attach(targetExeW.c_str())) {
                    wasAttached = true;
                    HWND gameHwnd = FindMainGameWindow(memory.GetPid());
                    bot.SetTarget(gameHwnd, memory.GetModuleBase());
                    bot.TryAutoLoadProfile(memory);

                    char logBuf[128]{};
                    std::snprintf(
                        logBuf,
                        sizeof(logBuf),
                        "Baglandi: PID %lu (%s)",
                        memory.GetPid(),
                        memory.HasWriteAccess() ? "R/W" : "Salt Okunur");
                    bot.AddLog(logBuf);
                }
            }
        } else {
            HWND currentGameHwnd = bot.GetGameWindow();
            if (!currentGameHwnd || !IsWindow(currentGameHwnd)) {
                if (nowTick - lastAttachAttemptTick >= 500) {
                    lastAttachAttemptTick = nowTick;
                    bot.SetGameWindow(FindMainGameWindow(memory.GetPid()));
                }
            }
            bot.Tick(memory);
        }

        // Overlay modunda oyun penceresi konumu ve tiklama gecirgenligi yonetimi
        if (windowState.overlayMode && (nowTick - lastOverlaySyncTick >= 100)) {
            lastOverlaySyncTick = nowTick;
            RECT desiredRect{};
            GetGameClientScreenRect(bot.GetGameWindow(), desiredRect);
            RECT currentRect{};
            if (GetWindowRect(hwnd, &currentRect)) {
                if (desiredRect.left != currentRect.left ||
                    desiredRect.top != currentRect.top ||
                    desiredRect.right != currentRect.right ||
                    desiredRect.bottom != currentRect.bottom) {
                    SetWindowPos(
                        hwnd,
                        HWND_TOPMOST,
                        desiredRect.left,
                        desiredRect.top,
                        desiredRect.right - desiredRect.left,
                        desiredRect.bottom - desiredRect.top,
                        SWP_NOACTIVATE);
                }
            }
        }

        if (windowState.overlayMode) {
            bool clickThrough = true;
            if (windowState.menuVisible) {
                POINT cursor{};
                if (GetCursorPos(&cursor)) {
                    const bool overMenu = PtInRect(&overlayMenuScreenRect, cursor) != FALSE;
                    const bool popupOrActive =
                        ImGui::IsAnyItemActive() ||
                        ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup);
                    clickThrough = !(overMenu || popupOrActive);
                }
            }
            SetClickThrough(hwnd, clickThrough);
        }

        // Kucultulmus pencerede gereksiz cizim yapma
        if (!windowState.overlayMode && IsIconic(hwnd)) {
            Sleep(16);
            continue;
        }

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        UiCommands cmds{};
        if (!windowState.overlayMode) {
            ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
            ImGui::SetNextWindowSize(io.DisplaySize);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
            ImGui::Begin(
                "M2BotPanel",
                nullptr,
                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove);
            RenderNeon3DBackdrop(
                ImGui::GetWindowDrawList(),
                ImGui::GetWindowPos(),
                ImGui::GetWindowSize(),
                static_cast<float>(ImGui::GetTime()));
            cmds = bot.RenderImGuiControls(memory, matchingProcesses, windowState);
            ImGui::End();
            ImGui::PopStyleVar();
        } else if (windowState.menuVisible) {
            const float bgAlpha = static_cast<float>(std::clamp(windowState.overlayOpacityPercent, 45, 100)) / 100.0f;
            ImGui::SetNextWindowBgAlpha(bgAlpha);
            ImGui::SetNextWindowPos(ImVec2(24.0f, 24.0f), ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowSize(ImVec2(480.0f, 590.0f), ImGuiCond_FirstUseEver);
            ImGui::Begin("M2Bot Overlay (INSERT: Gizle/Göster)");

            const ImVec2 winPos = ImGui::GetWindowPos();
            const ImVec2 winSize = ImGui::GetWindowSize();
            RenderNeon3DBackdrop(
                ImGui::GetWindowDrawList(),
                winPos,
                winSize,
                static_cast<float>(ImGui::GetTime()));
            POINT topLeft{ static_cast<LONG>(winPos.x), static_cast<LONG>(winPos.y) };
            POINT bottomRight{
                static_cast<LONG>(winPos.x + winSize.x),
                static_cast<LONG>(winPos.y + winSize.y)
            };
            ClientToScreen(hwnd, &topLeft);
            ClientToScreen(hwnd, &bottomRight);
            overlayMenuScreenRect = { topLeft.x, topLeft.y, bottomRight.x, bottomRight.y };

            cmds = bot.RenderImGuiControls(memory, matchingProcesses, windowState);
            ImGui::End();
        }

        // UI komutlarini uygula
        if (cmds.requestHideMenu && windowState.overlayMode) {
            windowState.menuVisible = false;
        }
        if (cmds.requestedPid != 0) {
            bot.RestoreMemoryMods(memory);
            bot.ResetTarget();
            if (memory.AttachByPid(cmds.requestedPid, targetExeW.c_str())) {
                wasAttached = true;
                bot.SetTarget(FindMainGameWindow(memory.GetPid()), memory.GetModuleBase());
                bot.TryAutoLoadProfile(memory);
                char logBuf[96]{};
                std::snprintf(logBuf, sizeof(logBuf), "Istemci degistirildi: PID %lu", memory.GetPid());
                bot.AddLog(logBuf);
            } else {
                wasAttached = false;
            }
        } else if (cmds.requestReconnect) {
            bot.RestoreMemoryMods(memory);
            bot.ResetTarget();
            memory.Close();
            wasAttached = false;
            lastAttachAttemptTick = 0;
        }

        if (cmds.overlayModeChanged) {
            windowState.menuVisible = true;
            ApplyWindowMode(hwnd, bot.GetGameWindow(), windowState, savedPanelRect);
        } else if (cmds.alwaysOnTopChanged) {
            UpdateAlwaysOnTop(hwnd, windowState.alwaysOnTop);
        }

        ImGui::Render();

        const float opaqueClear[4] = { 0.03f, 0.04f, 0.08f, 1.00f };
        const float transparentClear[4] = { 0.00f, 0.00f, 0.00f, 0.00f };
        const float* clearColor = windowState.overlayMode ? transparentClear : opaqueClear;

        if (g_mainRenderTargetView) {
            g_pd3dDeviceContext->OMSetRenderTargets(1, &g_mainRenderTargetView, nullptr);
            g_pd3dDeviceContext->ClearRenderTargetView(g_mainRenderTargetView, clearColor);
            ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        }

        const HRESULT presentHr = g_pSwapChain->Present(1, 0);
        if (presentHr == DXGI_STATUS_OCCLUDED) {
            Sleep(16);
        }
    }

    bot.SaveSettingsToFile(settingsPath);
    bot.RestoreMemoryMods(memory);
    bot.ResetTarget();
    memory.Close();

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();

    CleanupDeviceD3D();
    DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    return 0;
}
