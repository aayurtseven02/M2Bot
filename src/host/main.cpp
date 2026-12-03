#include <windows.h>
#include <shellapi.h>

#include <cstdint>
#include <cwchar>
#include <filesystem>
#include <cstdlib>
#include <string>

#include "bot/bot_controller.h"
#include "bot/input_service.h"
#include "bridge/external_bridge.h"
#include "bridge/host_profile.h"
#include "common/string_utils.h"
#include "gui/gui_app.h"
#include "profile_store.h"

namespace {

struct Options {
    std::wstring config_path;
    std::uint32_t pid = 0;
    bool help = false;
};

void ShowUsage() {
    MessageBoxW(
        nullptr,
        L"GameMemoryBridgeHost.exe [--config <offsets_default.json>] [--pid <PID>]\n\n"
        L"--config  HP/SP/konum ve host bolumunu iceren JSON dosyasi.\n"
        L"--pid     Baslangicta baglanilacak surec. Belirtilmezse metin2client.bin\n"
        L"          otomatik bulunur; tek istemci varsa kendiliginden baglanilir.\n\n"
        L"F10 her zaman acil durdurur.",
        L"GameMemoryBridge Host",
        MB_OK | MB_ICONINFORMATION);
}

bool ParseOptions(Options& options, std::wstring& error) {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv == nullptr) {
        error = L"Komut satiri okunamadi";
        return false;
    }
    for (int i = 1; i < argc; ++i) {
        const std::wstring argument = argv[i];
        auto next = [&](std::wstring& value) -> bool {
            if (i + 1 >= argc) return false;
            value = argv[++i];
            return true;
        };
        if (argument == L"--help" || argument == L"-h" || argument == L"/?") {
            options.help = true;
        } else if (argument == L"--config") {
            if (!next(options.config_path)) {
                error = L"--config bir yol bekliyor";
                LocalFree(argv);
                return false;
            }
        } else if (argument == L"--pid") {
            std::wstring value;
            if (!next(value)) {
                error = L"--pid bir deger bekliyor";
                LocalFree(argv);
                return false;
            }
            wchar_t* end = nullptr;
            const unsigned long parsed = std::wcstoul(value.c_str(), &end, 10);
            if (end != value.c_str() + value.size() || parsed == 0 ||
                parsed > 0xFFFFFFFFul) {
                error = L"--pid gecersiz";
                LocalFree(argv);
                return false;
            }
            options.pid = static_cast<std::uint32_t>(parsed);
        } else {
            error = L"Bilinmeyen arguman: " + argument;
            LocalFree(argv);
            return false;
        }
    }
    LocalFree(argv);
    return true;
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);

    Options options{};
    std::wstring option_error;
    if (!ParseOptions(options, option_error)) {
        MessageBoxW(nullptr, option_error.c_str(), L"GameMemoryBridge Host",
                    MB_OK | MB_ICONERROR);
        ShowUsage();
        return 2;
    }
    if (options.help) {
        ShowUsage();
        return 0;
    }

    const HRESULT com_result = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool com_initialized = SUCCEEDED(com_result);

    const std::string app_directory = gmb::host::ApplicationDirectory();
    if (options.config_path.empty() && !app_directory.empty()) {
        options.config_path =
            (gmb::Utf8Path(app_directory) / L"config" /
             L"offsets_default.json").wstring();
    }

    gmb::host::HostMemoryProfile profile = gmb::host::DefaultHostProfile();
    std::string config_status;
    if (!options.config_path.empty()) {
        const std::string config_utf8 = gmb::WideToUtf8(options.config_path);
        std::string error;
        if (gmb::host::LoadHostProfile(config_utf8, profile, error)) {
            config_status = "Yapılandırma yüklendi: " + config_utf8;
        } else {
            config_status = "Yapılandırma uyarısı: " + error;
        }
    }

    gmb::host::ExternalMemoryBridge bridge;
    gmb::host::Win32InputService input;
    gmb::host::BotController controller(bridge, input);
    const std::string log_path =
        app_directory.empty()
            ? "GameMemoryBridgeHost.log"
            : gmb::WideToUtf8((gmb::Utf8Path(app_directory) /
                               L"GameMemoryBridgeHost.log").wstring());
    if (!controller.Start(profile, log_path)) {
        MessageBoxW(nullptr, L"Arka plan hizmeti başlatılamadı.",
                    L"GameMemoryBridge Host", MB_OK | MB_ICONERROR);
        if (com_initialized) CoUninitialize();
        return 3;
    }

    if (options.pid != 0) controller.RequestConnect(options.pid);

    gmb::host::GuiApp app;
    if (!app.Initialize(instance, controller, profile, config_status)) {
        controller.Stop();
        if (com_initialized) CoUninitialize();
        return 4;
    }

    const int result = app.Run();
    app.Shutdown();
    controller.Stop();
    if (com_initialized) CoUninitialize();
    return result;
}
