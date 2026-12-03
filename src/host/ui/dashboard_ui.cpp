#include "dashboard_ui.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

namespace gmb {
namespace {

constexpr const char* kReset = "\x1b[0m";
constexpr const char* kBold = "\x1b[1m";
constexpr const char* kGreen = "\x1b[32m";
constexpr const char* kYellow = "\x1b[33m";
constexpr const char* kRed = "\x1b[31m";
constexpr const char* kCyan = "\x1b[36m";
constexpr const char* kGray = "\x1b[90m";

std::string LevelName(std::uint32_t level) {
    switch (level) {
    case 0: return "DEBUG";
    case 1: return "INFO";
    case 2: return "WARN";
    case 3: return "ERROR";
    default: return "LOG";
    }
}

const char* LevelColor(std::uint32_t level) {
    switch (level) {
    case 2: return kYellow;
    case 3: return kRed;
    default: return kGray;
    }
}

} // namespace

bool DashboardUi::Initialize() {
    output_ = GetStdHandle(STD_OUTPUT_HANDLE);
    if (output_ == INVALID_HANDLE_VALUE || output_ == nullptr) {
        return false;
    }
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    DWORD mode = 0;
    if (GetConsoleMode(output_, &mode)) {
        SetConsoleMode(output_, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    }
    CONSOLE_CURSOR_INFO cursor{};
    if (GetConsoleCursorInfo(output_, &cursor)) {
        cursor.bVisible = FALSE;
        SetConsoleCursorInfo(output_, &cursor);
    }
    initialized_ = true;
    first_render_ = true;
    return true;
}

void DashboardUi::Shutdown() {
    if (!initialized_) return;
    std::fputs("\x1b[0m\x1b[?25h\x1b[2J\x1b[H", stdout);
    std::fflush(stdout);
    initialized_ = false;
}

std::string DashboardUi::Bar(double ratio, int width) {
    ratio = std::clamp(ratio, 0.0, 1.0);
    const int filled = static_cast<int>(ratio * width + 0.5);
    std::string result = "[";
    for (int i = 0; i < width; ++i) {
        result += i < filled ? '#' : '-';
    }
    result += "]";
    return result;
}

std::string DashboardUi::ShortTime(std::uint64_t timestamp_ms) {
    if (timestamp_ms == 0) return "--";
    const std::uint64_t seconds = timestamp_ms / 1000;
    const std::uint64_t milliseconds = timestamp_ms % 1000;
    char buffer[64] = {};
    std::snprintf(buffer, sizeof(buffer), "%llu.%03llu s",
                  static_cast<unsigned long long>(seconds),
                  static_cast<unsigned long long>(milliseconds));
    return std::string(buffer);
}

const char* DashboardUi::ColorForState(BridgeState state) {
    switch (state) {
    case BridgeState::Running: return kGreen;
    case BridgeState::Fallback: return kYellow;
    case BridgeState::Retry: return kYellow;
    case BridgeState::Error: return kRed;
    case BridgeState::Paused: return kGray;
    default: return kCyan;
    }
}

void DashboardUi::Render(const LogicView& view, const HostState& state,
                         const std::string& input_line, const std::string& config_path) {
    if (!initialized_) return;
    std::ostringstream out;
    if (first_render_) {
        out << "\x1b[2J";
        first_render_ = false;
    }
    out << "\x1b[H";
    out << kBold << kCyan
        << "GameMemoryBridge Suite | x86 (Win32) | C++17" << kReset << "\n";
    out << "===============================================================================\n";
    out << "Durum : " << ColorForState(view.telemetry.state) << view.state_text << kReset
        << "   Zincir: " << view.chain_text
        << "   IPC: " << (view.ipc_connected ? "BAGLI" : "BEKLENIYOR") << "\n";
    out << "Hata  : " << view.error_text
        << "   Retry: " << view.telemetry.retry_count
        << "   Ardisik hata: " << view.telemetry.consecutive_failures << "\n";
    out << "Modul : " << (view.telemetry.module_name[0] == '\0' ? "-" : view.telemetry.module_name)
        << "   Base: 0x" << std::hex << std::setw(8) << std::setfill('0')
        << view.telemetry.module_base << std::dec << std::setfill(' ')
        << "   Final: 0x" << std::hex << std::setw(8) << std::setfill('0')
        << view.telemetry.resolved_address << std::dec << std::setfill(' ') << "\n";
    out << "Sağlık: " << (view.health.healthy ? kGreen : kYellow) << view.health.message << kReset
        << "   Heartbeat: " << view.health.heartbeat_age_ms << " ms" << "\n";
    out << "-------------------------------------------------------------------------------\n";

    const CreatureSnapshot& creature = view.telemetry.creature;
    out << "HP    : " << std::setw(10) << creature.hp << " / " << std::setw(10) << creature.max_hp
        << "  " << Bar(view.hp_ratio, 24) << "\n";
    out << "SP    : " << std::setw(10) << creature.sp << " / " << std::setw(10) << creature.max_sp
        << "  " << Bar(view.sp_ratio, 24) << "\n";
    out << std::fixed << std::setprecision(2);
    out << "Pos   : X=" << creature.x << "  Y=" << creature.y << "  Z=" << creature.z << "\n";
    out << "Name  : " << (creature.name[0] == '\0' ? "-" : creature.name) << "\n";
    out << "Veri  : " << (view.data_fresh ? "TAZE / GECERLI" : "GECERSIZ / BEKLENIYOR")
        << "   Ornek: " << creature.sample_id
        << "   Zaman: " << ShortTime(creature.timestamp_ms) << "\n";
    out << "-------------------------------------------------------------------------------\n";
    out << "F1 Baslat  F2 Durdur  F3 Devam  F4 Yeniden Tara  F5 Fallback  F6 Ana Zincir\n";
    out << "F7 Poll-   F8 Poll+   F9 Validasyon Ornegi  F10 ACIL DURDUR  F11 Yukle F12 Kaydet\n";
    out << "L Log Temizle  T Canli Takip  Q Cikis   |   Komut icin yazip Enter'a basin (help)\n";
    out << "Polling: " << view.telemetry.settings.poll_interval_ms << " ms"
        << "   Gerekli validasyon: " << view.telemetry.settings.required_valid_samples
        << "   Canli takip: " << (view.telemetry.settings.live_log_tail ? "ACIK" : "KAPALI") << "\n";
    out << "Config: " << (config_path.empty() ? "-" : config_path) << "\n";
    out << "Durum mesaji: " << view.telemetry.status_text << "\n";
    if (!state.notice.empty()) {
        out << kYellow << "Son islem: " << state.notice << kReset << "\n";
    }
    out << "-------------------------------------------------------------------------------\n";
    out << "Canli log / olay akisi:\n";

    if (view.telemetry.settings.live_log_tail == 0) {
        out << kGray << "Canli takip kapali (Ctrl+T ile acin)." << kReset << "\n";
    } else {
        const std::size_t max_lines = 8;
        const std::size_t begin = state.events.size() > max_lines ? state.events.size() - max_lines : 0;
        for (std::size_t i = begin; i < state.events.size(); ++i) {
            const SharedEvent& event = state.events[i];
            out << LevelColor(event.level) << "[" << LevelName(event.level) << "] "
                << event.text << kReset << "\n";
        }
        if (state.events.empty()) {
            out << kGray << "Henüz olay yok." << kReset << "\n";
        }
    }
    out << "-------------------------------------------------------------------------------\n";
    out << "> " << input_line << "\x1b[K";

    const std::string text = out.str();
    std::string painted;
    painted.reserve(text.size() + 256);
    for (const char ch : text) {
        if (ch == '\n') {
            painted += "\x1b[K\n";
        } else {
            painted.push_back(ch);
        }
    }
    std::fwrite(painted.data(), 1, painted.size(), stdout);
    std::fflush(stdout);
}

void DashboardUi::ShowFatal(const std::string& message) {
    std::fprintf(stderr, "GameMemoryBridgeHost hatasi: %s\n", message.c_str());
}

} // namespace gmb