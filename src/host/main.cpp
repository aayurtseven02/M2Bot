#include <windows.h>
#include <conio.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cwchar>
#include <filesystem>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

#include "../common/string_utils.h"
#include "controls/command_controller.h"
#include "core/injector.h"
#include "core/logic_engine.h"
#include "core/state_store.h"
#include "diagnostics/health_monitor.h"
#include "ui/dashboard_ui.h"

namespace {

std::atomic<bool> g_console_stop{false};

BOOL WINAPI ConsoleHandler(DWORD control_type) {
    switch (control_type) {
    case CTRL_C_EVENT:
    case CTRL_BREAK_EVENT:
    case CTRL_CLOSE_EVENT:
    case CTRL_SHUTDOWN_EVENT:
        g_console_stop.store(true);
        return TRUE;
    default:
        return FALSE;
    }
}

struct Options {
    DWORD pid = 0;
    bool no_inject = false;
    bool autostart = false;
    bool help = false;
    std::wstring dll_path;
    std::wstring config_path;
};

void PrintUsage() {
    std::wcout
        << L"GameMemoryBridgeHost.exe [--pid <PID>] [--dll <GameMemoryBridge.dll>]\n"
        << L"                        [--config <offsets_default.json>] [--no-inject]\n"
        << L"                        [--autostart]\n\n"
        << L"--pid         Hedef x86 surec kimligi. Belirtilmezse mevcut IPC'ye baglanir.\n"
        << L"--dll         Enjekte edilecek x86 DLL. Varsayilan: host yanindaki DLL.\n"
        << L"--config      DLL'e yukletilecek JSON config.\n"
        << L"--no-inject   PID verilse bile enjeksiyon yapma; yalnizca IPC'ye baglan.\n"
        << L"--autostart   IPC baglaninca Baslat komutu gonder.\n";
}

bool ParseOptions(int argc, wchar_t** argv, Options& options, std::string& error) {
    for (int i = 1; i < argc; ++i) {
        const std::wstring argument = argv[i];
        auto next_value = [&](std::wstring& value) -> bool {
            if (i + 1 >= argc) return false;
            value = argv[++i];
            return true;
        };
        if (argument == L"--help" || argument == L"-h" || argument == L"/?") {
            options.help = true;
        } else if (argument == L"--pid") {
            std::wstring value;
            if (!next_value(value)) {
                error = "--pid deger bekliyor";
                return false;
            }
            wchar_t* end = nullptr;
            const unsigned long parsed = std::wcstoul(value.c_str(), &end, 10);
            if (end != value.c_str() + value.size() || parsed == 0) {
                error = "--pid gecersiz";
                return false;
            }
            options.pid = static_cast<DWORD>(parsed);
        } else if (argument == L"--dll") {
            if (!next_value(options.dll_path)) {
                error = "--dll yol bekliyor";
                return false;
            }
        } else if (argument == L"--config") {
            if (!next_value(options.config_path)) {
                error = "--config yol bekliyor";
                return false;
            }
        } else if (argument == L"--no-inject") {
            options.no_inject = true;
        } else if (argument == L"--autostart") {
            options.autostart = true;
        } else {
            error = "Bilinmeyen arguman: " + gmb::WideToUtf8(argument);
            return false;
        }
    }
    return true;
}

std::wstring HostDirectory() {
    wchar_t buffer[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameW(nullptr, buffer, static_cast<DWORD>(std::size(buffer)));
    if (length == 0 || length >= std::size(buffer)) return std::wstring();
    return std::filesystem::path(buffer).parent_path().wstring();
}

std::wstring FullPath(const std::wstring& path) {
    if (path.empty()) return path;
    const DWORD required = GetFullPathNameW(path.c_str(), 0, nullptr, nullptr);
    if (required == 0) return path;
    std::wstring output(required, L'\0');
    const DWORD written = GetFullPathNameW(path.c_str(), required, output.data(), nullptr);
    if (written == 0 || written >= required) return path;
    output.resize(written);
    return output;
}

std::uint64_t NowMs() {
    return static_cast<std::uint64_t>(GetTickCount64());
}

bool IsQuitWord(const std::string& line) {
    std::string value;
    for (const unsigned char ch : line) {
        if (std::isspace(ch) == 0) value.push_back(static_cast<char>(std::tolower(ch)));
    }
    return value == "q" || value == "quit" || value == "exit" || value == "cikis";
}

void HandleFunctionKey(int key, gmb::CommandController& controller,
                       gmb::StateStore& store) {
    std::string message;
    switch (key) {
    case 59: controller.Start(message); break;                 // F1
    case 60: controller.Stop(message); break;                  // F2
    case 61: controller.Resume(message); break;                // F3
    case 62: controller.Rescan(message); break;                // F4
    case 63: controller.UseFallback(message); break;           // F5
    case 64: controller.UsePrimary(message); break;            // F6
    case 65: {                                                 // F7
        const std::uint32_t current = controller.PollInterval();
        const std::uint32_t next = current > 60 ? current - 50 : 10;
        controller.SetPollInterval(next, message);
        break;
    }
    case 66: {                                                 // F8
        const std::uint32_t current = controller.PollInterval();
        const std::uint32_t next = std::min<std::uint32_t>(current + 50, 60000);
        controller.SetPollInterval(next, message);
        break;
    }
    case 67: {                                                 // F9
        const gmb::HostState state = store.Snapshot();
        const std::uint32_t current = state.telemetry.settings.required_valid_samples;
        const std::uint32_t next = current == 1 ? 3 : (current == 3 ? 5 : 1);
        controller.SetRequiredValidSamples(next, message);
        break;
    }
    case 68: controller.EmergencyStop(message); break;          // F10
    case 133: controller.LoadConfig(std::string(), message); break; // F11
    case 134: controller.SaveConfig(std::string(), message); break; // F12
    default: break;
    }
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    Options options{};
    std::string option_error;
    if (!ParseOptions(argc, argv, options, option_error)) {
        std::cerr << "Arguman hatasi: " << option_error << "\n";
        PrintUsage();
        return 2;
    }
    if (options.help) {
        PrintUsage();
        return 0;
    }

    const std::wstring host_directory = HostDirectory();
    if (options.dll_path.empty() && !host_directory.empty()) {
        options.dll_path = (std::filesystem::path(host_directory) / L"GameMemoryBridge.dll").wstring();
    }
    if (options.config_path.empty() && !host_directory.empty()) {
        const std::filesystem::path candidate =
            std::filesystem::path(host_directory) / L"config" / L"offsets_default.json";
        std::error_code ec;
        if (std::filesystem::exists(candidate, ec)) {
            options.config_path = candidate.wstring();
        }
    }

    if (options.pid != 0 && !options.no_inject) {
        const std::wstring full_dll = FullPath(options.dll_path);
        std::string error;
        std::wcout << L"x86 DLL yukleniyor: " << full_dll << L"\n";
        if (!gmb::InjectLibrary(options.pid, full_dll, error)) {
            std::cerr << "Enjeksiyon basarisiz: " << error << "\n";
            return 3;
        }
        std::wcout << L"DLL yukleme istegi tamamlandi.\n";
    }

    SetConsoleCtrlHandler(&ConsoleHandler, TRUE);

    gmb::IpcBridge ipc;
    gmb::StateStore store;
    gmb::CommandController controller(ipc, store);
    gmb::LogicEngine logic;
    gmb::HealthMonitor health(store, options.pid);
    gmb::DashboardUi ui;

    const std::string config_path_utf8 = gmb::WideToUtf8(options.config_path);
    if (!config_path_utf8.empty()) {
        store.SetConfigPath(config_path_utf8);
    }
    if (!ui.Initialize()) {
        std::cerr << "Konsol arayuzu baslatilamadi.\n";
        return 4;
    }
    health.Start();

    bool connected = false;
    bool config_sent = false;
    bool start_sent = false;
    bool quit = false;
    int read_failures = 0;
    std::uint64_t next_connect_ms = 0;
    std::uint64_t next_render_ms = 0;
    std::string input_line;
    std::string message;

    while (!quit && !g_console_stop.load()) {
        const std::uint64_t now = NowMs();

        if (!connected && now >= next_connect_ms) {
            std::string error;
            if (ipc.ConnectClient(error)) {
                connected = true;
                read_failures = 0;
                store.SetConnected(true);
                if (!config_path_utf8.empty() && !config_sent) {
                    controller.LoadConfig(config_path_utf8, message);
                    config_sent = true;
                }
                if (options.autostart && !start_sent) {
                    controller.Start(message);
                    start_sent = true;
                }
            } else {
                store.SetConnected(false);
                next_connect_ms = now + 500;
            }
        }

        if (connected) {
            gmb::BridgeTelemetry telemetry{};
            if (ipc.ReadTelemetry(telemetry)) {
                store.UpdateTelemetry(telemetry);
                read_failures = 0;
                if (telemetry.heartbeat_ms != 0 && now >= telemetry.heartbeat_ms &&
                    now - telemetry.heartbeat_ms > 5000) {
                    ipc.Close();
                    connected = false;
                    config_sent = false;
                    start_sent = false;
                    store.SetConnected(false);
                    next_connect_ms = now + 1000;
                }
            } else if (++read_failures > 200) {
                ipc.Close();
                connected = false;
                config_sent = false;
                start_sent = false;
                store.SetConnected(false);
                next_connect_ms = now + 500;
            }

            const gmb::HostState event_state = store.Snapshot();
            std::vector<gmb::SharedEvent> events;
            if (ipc.ReadEvents(event_state.last_event_sequence, events) && !events.empty()) {
                store.AddEvents(events, controller.LiveTail());
            }
        }

        while (_kbhit()) {
            const int ch = _getch();
            if (ch == 0 || ch == 0xE0) {
                const int extended = _getch();
                HandleFunctionKey(extended, controller, store);
                continue;
            }
            if (ch == '\r') {
                if (!input_line.empty()) {
                    if (IsQuitWord(input_line)) {
                        quit = true;
                    } else {
                        controller.ExecuteLine(input_line, message);
                    }
                    input_line.clear();
                }
                continue;
            }
            if (ch == '\b') {
                if (!input_line.empty()) input_line.pop_back();
                continue;
            }
            if (ch == 27) {
                input_line.clear();
                continue;
            }
            if (ch == 12) { // Ctrl+L
                controller.ClearLog(message);
            } else if (ch == 20) { // Ctrl+T
                controller.SetLiveTail(!controller.LiveTail(), message);
            } else if (ch == ' ' || (ch >= 33 && ch <= 126)) {
                input_line.push_back(static_cast<char>(ch));
            } else if (ch >= 128 && input_line.size() < 240) {
                input_line.push_back(static_cast<char>(ch));
            }
        }

        if (now >= next_render_ms) {
            gmb::HostState state = store.Snapshot();
            gmb::LogicView view = logic.Build(state, now);
            const std::vector<std::string> notices = logic.ConsumeNotices();
            if (!notices.empty()) {
                store.SetNotice(notices.back());
                state = store.Snapshot();
            }
            ui.Render(view, state, input_line, config_path_utf8);
            next_render_ms = now + 100;
        }

        Sleep(10);
    }

    if (connected) {
        controller.EmergencyStop(message);
    }
    health.Stop();
    ipc.Close();
    ui.Shutdown();
    return 0;
}
