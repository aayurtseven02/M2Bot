// ApexRadarAim Suite - Konsol uygulamasi (xling x64 Windows)
// ---------------------------------------------------------------------------
// Akis: hedef surec -> modul/base cozumleme -> pointer chain/entity list
//       -> canli dogrulama -> radar + aim hesaplama -> log/UI
//
// Kullanim:
//   ApexRadarAim.exe [--pid 20924] [--process r5apex_dx12.exe]
//                    [--config config] [--log logs/apexradar_suite.log]
//                    [--seconds 30] [--frames 900] [--headless] [--dry-run]
//
// `--dry-run` (veya Windows disi platform) canli bellek erisimi yapmadan
// sentetik bir anlik goruntu uzerinde matematik/radar/aim hattini calistirir.
// ---------------------------------------------------------------------------
#include "config/config_loader.h"
#include "config/offsets.h"
#include "config/settings.h"
#include "controls/runtime_controller.h"
#include "logging/file_logger.h"
#include "math/aim_solver.h"
#include "math/angle_math.h"
#include "math/radar_math.h"
#include "memory/memory_reader.h"
#include "memory/module_resolver.h"
#include "memory/process_handle.h"
#include "radar/radar_projection.h"
#include "radar/radar_renderer.h"
#include "scanner/entity_scanner.h"
#include "scanner/retry_policy.h"
#include "scanner/validator.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <conio.h>
#include <windows.h>
#endif

static_assert(sizeof(void*) == 8, "ApexRadarAim Suite yalnizca x64 derlenir");
static_assert(sizeof(uintptr_t) == 8, "uintptr_t 64-bit olmalidir");

namespace {

using Clock = std::chrono::steady_clock;

std::atomic<bool> g_interrupted { false };

void HandleSignal(int) {
    g_interrupted.store(true);
}

struct Options {
    std::string processName = "r5apex_dx12.exe";
    uint32_t pid = 0;
    std::string configDir = "config";
    std::string logPathOverride;
    int seconds = 0;   // 0 = sinirsiz
    uint64_t frames = 0; // 0 = sinirsiz
    bool headless = false;
    bool dryRun = false;
    bool disableAim = false;
    bool showRadar = true;
};

void PrintUsage() {
    std::printf(
        "ApexRadarAim Suite (x64)\n"
        "Kullanim: ApexRadarAim.exe [secenekler]\n"
        "  --pid <N>            Hedef PID (ornek: 20924). Verilmezse surec adiyla aranir.\n"
        "  --process <ad.exe>   Hedef surec adi (varsayilan: r5apex_dx12.exe)\n"
        "  --config <klasor>    Konfigurasyon klasoru (varsayilan: config)\n"
        "  --log <dosya>        Log dosyasi yolu (ayarlari ezer)\n"
        "  --seconds <N>        N saniye sonra otomatik durdur\n"
        "  --frames <N>         N kare sonra otomatik durdur\n"
        "  --headless           Etkilesimsiz mod (klavye komutu yok)\n"
        "  --dry-run            Canli bellek erisimi yok; sentetik hat testi\n"
        "  --no-aim             Aim cozumlemesini kapat\n"
        "  --no-radar           Radar cikisini kapat\n"
        "  --help               Bu metni goster\n");
}

bool ParseArgs(int argc, char** argv, Options& options, std::string& error) {
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i] != nullptr ? argv[i] : "";
        auto nextValue = [&](const char* name) -> std::string {
            if (i + 1 >= argc || argv[i + 1] == nullptr) {
                error = std::string(name) + " icin deger gerekli";
                return {};
            }
            return argv[++i];
        };

        if (arg == "--help" || arg == "-h") {
            PrintUsage();
            std::exit(0);
        } else if (arg == "--pid") {
            const std::string value = nextValue("--pid");
            if (value.empty()) {
                return false;
            }
            char* end = nullptr;
            const unsigned long parsed = std::strtoul(value.c_str(), &end, 10);
            if (end == nullptr || *end != '\0' || parsed == 0 || parsed > 0xFFFFFFFFul) {
                error = "gecersiz PID: " + value;
                return false;
            }
            options.pid = static_cast<uint32_t>(parsed);
        } else if (arg == "--process") {
            options.processName = nextValue("--process");
            if (options.processName.empty()) {
                return false;
            }
        } else if (arg == "--config") {
            options.configDir = nextValue("--config");
            if (options.configDir.empty()) {
                return false;
            }
        } else if (arg == "--log") {
            options.logPathOverride = nextValue("--log");
            if (options.logPathOverride.empty()) {
                return false;
            }
        } else if (arg == "--seconds") {
            options.seconds = std::atoi(nextValue("--seconds").c_str());
            if (options.seconds < 0 || options.seconds > 86400) {
                error = "--seconds 0..86400 araliginda olmali";
                return false;
            }
        } else if (arg == "--frames") {
            const std::string value = nextValue("--frames");
            const unsigned long long parsed = std::strtoull(value.c_str(), nullptr, 10);
            options.frames = static_cast<uint64_t>(parsed);
        } else if (arg == "--headless") {
            options.headless = true;
        } else if (arg == "--dry-run") {
            options.dryRun = true;
        } else if (arg == "--no-aim") {
            options.disableAim = true;
        } else if (arg == "--no-radar") {
            options.showRadar = false;
        } else {
            error = "bilinmeyen arguman: " + arg;
            return false;
        }
    }
    return true;
}

std::string ExeDirectory() {
#ifdef _WIN32
    wchar_t buffer[MAX_PATH] = {};
    const DWORD length = ::GetModuleFileNameW(nullptr, buffer,
                                              static_cast<DWORD>(sizeof(buffer) / sizeof(buffer[0])));
    if (length == 0) {
        return ".";
    }
    const std::wstring path(buffer, length);
    const size_t slash = path.find_last_of(L"\\/");
    if (slash == std::wstring::npos) {
        return ".";
    }
    const std::wstring directory = path.substr(0, slash);
    const int needed = ::WideCharToMultiByte(CP_UTF8, 0, directory.c_str(),
                                             static_cast<int>(directory.size()),
                                             nullptr, 0, nullptr, nullptr);
    if (needed <= 0) {
        return ".";
    }
    std::string result(static_cast<size_t>(needed), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, directory.c_str(),
                          static_cast<int>(directory.size()), result.data(), needed,
                          nullptr, nullptr);
    return result;
#else
    return ".";
#endif
}

// Konfigurasyon klasoru yoksa calistirilabilir dizinine gore dener.
std::string ResolveConfigDirectory(const std::string& requested) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (fs::exists(fs::path(requested) / "offsets_config.json", ec)) {
        return requested;
    }
    const fs::path alternative = fs::path(ExeDirectory()) / requested;
    if (fs::exists(alternative / "offsets_config.json", ec)) {
        return alternative.string();
    }
    return requested;
}

void PrintSeparator() {
    std::printf("--------------------------------------------------------------\n");
}

void PrintStatus(const ara::ControllerStatus& status, bool showRadar) {
    PrintSeparator();
    std::printf("Durum: %-10s  Mod: %-8s  Kare: %llu  Hata: %llu\n",
                ara::ToString(status.state),
                ara::ToString(status.offsetMode),
                static_cast<unsigned long long>(status.frames),
                static_cast<unsigned long long>(status.failedFrames));
    std::printf("Varlik: %-4u  Dusman: %-4u  Takim: %d  Yaw: %7.2f  Pitch: %6.2f\n",
                static_cast<unsigned>(status.entities),
                static_cast<unsigned>(status.enemies),
                status.localTeam,
                static_cast<double>(status.viewAngles.yaw),
                static_cast<double>(status.viewAngles.pitch));
    if (status.aimValid) {
        std::printf("Aim: hedef %.1f m, FOV sapmasi %.2f derece\n",
                    static_cast<double>(status.aimDistance),
                    static_cast<double>(status.aimFovDelta));
    } else {
        std::printf("Aim: hedef yok (%s)\n", ara::math::ToString(status.aimReason));
    }
    if (!status.lastError.empty()) {
        std::printf("Son hata: %s\n", status.lastError.c_str());
    }
    if (showRadar && !status.lastRadar.empty()) {
        std::printf("%s", status.lastRadar.c_str());
    }
}

// Canli olmayan platformda / --dry-run modunda matematik ve radar hattini
// sentetik veriyle calistirir. Amac: paketin uctan uca dogrulanabilirligi.
int RunDryRun(const ara::AppSettings& settings, const ara::OffsetsConfig& offsets,
              ara::FileLogger& logger) {
    std::printf("=== DRY-RUN (canli bellek erisimi yok) ===\n");
    logger.Log(ara::LogLevel::Info, "main", "dry-run basladi");

    ara::WorldSnapshot snapshot;
    snapshot.local.address = 0x1000;
    snapshot.local.position = ara::Vector3(100.0f, 200.0f, 0.0f);
    snapshot.local.eyePosition = ara::Vector3(100.0f, 200.0f, 1.7f);
    snapshot.local.viewAngles = ara::ViewAngles(0.0f, 45.0f);
    snapshot.local.team = 1;
    snapshot.local.valid = true;
    snapshot.frameId = 1;

    auto addEntity = [&snapshot](uint32_t slot, float x, float y, int32_t team,
                                 int32_t health, bool alive) {
        if (snapshot.count >= snapshot.entities.size()) {
            return;
        }
        ara::EntitySnapshot& entity = snapshot.entities[snapshot.count++];
        entity.slot = slot;
        entity.address = 0x2000 + slot * 0x100;
        entity.position = ara::Vector3(x, y, 0.0f);
        entity.team = team;
        entity.health = health;
        entity.maxHealth = 100;
        entity.lifeState = alive ? 0 : 1;
        entity.alive = alive;
        entity.enemy = (team != snapshot.local.team);
        entity.valid = true;
        entity.distance = snapshot.local.position.DistanceTo(entity.position);
    };

    addEntity(1, 140.0f, 240.0f, 2, 100, true);  // bakis yonunde dusman
    addEntity(2, 60.0f, 180.0f, 2, 100, true);   // arkada kalan dusman
    addEntity(3, 110.0f, 240.0f, 1, 100, true);  // takim arkadasi
    addEntity(4, 130.0f, 210.0f, 2, 0, false);   // olu dusman

    ara::math::AimParams params;
    params.fovDegrees = settings.aim.fovDegrees;
    params.smoothing = settings.aim.smoothing;
    params.maxDistance = settings.aim.maxDistance;
    params.minDistance = settings.aim.minDistance;
    params.maxStepDegrees = settings.aim.maxStepDegrees;
    params.invertPitch = settings.aim.invertPitch;

    ara::math::AimSolver solver;
    ara::math::AimSolution best;
    best.reason = ara::math::AimRejectReason::NoTarget;
    for (size_t i = 0; i < snapshot.count; ++i) {
        const ara::EntitySnapshot& entity = snapshot.entities[i];
        if (!entity.valid || !entity.enemy || !entity.alive) {
            continue;
        }
        const ara::math::AimSolution solution = solver.Solve(
            snapshot.local.eyePosition, snapshot.local.viewAngles, entity.position, params);
        std::printf("Entity %u (%.1f m): %s (FOV sapmasi %.2f)\n",
                    static_cast<unsigned>(entity.slot),
                    static_cast<double>(entity.distance),
                    solution.valid ? "kilit" : solution.ReasonText(),
                    static_cast<double>(solution.fovDeltaDegrees));
        if (solution.valid && (!best.valid || solution.fovDeltaDegrees < best.fovDeltaDegrees)) {
            best = solution;
        }
    }
    if (best.valid) {
        std::printf("Aim step: yaw %+.3f  pitch %+.3f (hedef yaw %.2f, pitch %.2f)\n",
                    static_cast<double>(best.step.yaw),
                    static_cast<double>(best.step.pitch),
                    static_cast<double>(best.targetAngles.yaw),
                    static_cast<double>(best.targetAngles.pitch));
        logger.Logf(ara::LogLevel::Info, "dry-run", "aim hedefi %.1f m, sapma %.2f derece",
                    static_cast<double>(best.distance),
                    static_cast<double>(best.fovDeltaDegrees));
    } else {
        std::printf("Aim: uygun hedef yok (%s)\n", best.ReasonText());
    }

    ara::RadarProjection projection;
    ara::RadarFrame frame;
    std::string radarError;
    if (projection.Project(snapshot, settings.radar, frame, radarError)) {
        ara::RadarRenderer renderer;
        std::printf("%s", renderer.RenderAscii(frame).c_str());
        const std::string outputPath = "logs/radar_demo.ppm";
        if (renderer.SavePpm(outputPath, frame)) {
            std::printf("Radar gorseli: %s\n", outputPath.c_str());
            logger.Log(ara::LogLevel::Info, "dry-run", "radar gorseli yazildi: " + outputPath);
        }
    } else {
        std::printf("Radar izdusumu basarisiz: %s\n", radarError.c_str());
    }

    std::printf("Offset profili: %s (primary RVA'lar: LP=0x%llX, EL=0x%llX)\n",
                offsets.profileName.c_str(),
                static_cast<unsigned long long>(offsets.primary.localPlayer.rva),
                static_cast<unsigned long long>(offsets.primary.entityList.rva));
    std::printf("Dry-run tamamlandi. Log: %s\n", logger.Path().c_str());
    return 0;
}

void PrintHelpKeys() {
    std::printf(
        "Komutlar: [S] Baslat  [P] Duraklat/Devam  [N] Aninda Tara  [F] Fallback/Ana Mod\n"
        "           [+/-] FOV  [*//] Smoothing  [R] Radar olcegi  [C] Yukle  [W] Kaydet\n"
        "           [L] Log temizle  [T] Canli takip  [Q] Guvenli cikis\n");
}

} // namespace

int main(int argc, char** argv) {
    std::signal(SIGINT, HandleSignal);
    std::signal(SIGTERM, HandleSignal);

    Options options;
    std::string parseError;
    if (!ParseArgs(argc, argv, options, parseError)) {
        std::printf("Arguman hatasi: %s\n", parseError.c_str());
        PrintUsage();
        return 1;
    }

    const std::string configDir = ResolveConfigDirectory(options.configDir);

    // --- Konfigurasyon ---
    ara::ConfigLoader loader;
    ara::OffsetsConfig offsets;
    ara::AppSettings settings;

    if (!loader.LoadOffsets((std::filesystem::path(configDir) / "offsets_config.json").string(),
                            offsets)) {
        std::printf("Offsets yuklenemedi: %s\n", loader.LastError().c_str());
        return 1;
    }
    if (!loader.LoadSettings((std::filesystem::path(configDir) / "aim_radar_settings.json").string(),
                             settings)) {
        std::printf("Ayarlar yuklenemedi: %s\n", loader.LastError().c_str());
        return 1;
    }
    if (options.disableAim) {
        settings.aim.enabled = false;
    }

    // --- Log ---
    ara::FileLogger logger;
    std::string logPath = settings.runtime.logPath;
    if (!options.logPathOverride.empty()) {
        logPath = options.logPathOverride;
    }
    if (!logger.Open(logPath, true, settings.runtime.logLevel)) {
        std::printf("Log acilamadi: %s\n", logger.LastError().c_str());
        return 1;
    }

    logger.Log(ara::LogLevel::Info, "main",
               "ApexRadarAim Suite basliyor (x64, C++17, PID hedefi=" +
                   std::to_string(options.pid) + ", surec=" + options.processName + ")");

    for (const std::string& warning : loader.Warnings()) {
        logger.Log(ara::LogLevel::Warn, "config", warning);
    }

    const ara::OffsetValidation offsetCheck = ara::EntityValidator::ValidateOffsets(offsets);
    for (const std::string& warning : offsetCheck.warnings) {
        logger.Log(ara::LogLevel::Warn, "config", warning);
        std::printf("Uyari: %s\n", warning.c_str());
    }
    if (!offsetCheck.ok) {
        for (const std::string& error : offsetCheck.errors) {
            logger.Log(ara::LogLevel::Error, "config", "offset hatasi: " + error);
            std::printf("Offset hatasi: %s\n", error.c_str());
        }
        return 1;
    }

    if (options.dryRun || !ara::ProcessHandle::IsPlatformSupported()) {
        if (!options.dryRun) {
            std::printf("Bu platformda canli bellek erisimi desteklenmiyor "
                        "(yalnizca Windows x64).\n");
        }
        const int result = RunDryRun(settings, offsets, logger);
        logger.Close();
        return result;
    }

    // --- Hedef surec ---
    ara::ProcessHandle process;
    if (options.pid != 0) {
        const ara::ProcessOpenError openResult = process.OpenByPid(options.pid);
        if (openResult != ara::ProcessOpenError::None) {
            std::printf("PID %u acilamadi: %s\n", static_cast<unsigned>(options.pid),
                        ara::ToString(openResult));
            logger.Log(ara::LogLevel::Error, "process",
                       "PID acilamadi: " + std::string(ara::ToString(openResult)));
            return 2;
        }
    } else {
        std::vector<ara::ProcessInfo> matches;
        const ara::ProcessOpenError openResult =
            process.OpenByName(options.processName, matches);
        if (openResult == ara::ProcessOpenError::MultipleInstances) {
            std::printf("Birden fazla '%s' sureci var. --pid ile secin:\n",
                        options.processName.c_str());
            for (const ara::ProcessInfo& info : matches) {
                std::printf("  PID %u  %s\n", static_cast<unsigned>(info.pid),
                            info.exeName.c_str());
            }
            return 2;
        }
        if (openResult == ara::ProcessOpenError::NotFound) {
            std::printf("Surec bulunamadi: %s (ornek PID: %u)\n",
                        options.processName.c_str(),
                        static_cast<unsigned>(offsets.examplePid));
            logger.Log(ara::LogLevel::Error, "process", "surec bulunamadi: " +
                                                            options.processName);
            return 2;
        }
        if (openResult != ara::ProcessOpenError::None) {
            std::printf("Surec acilamadi: %s\n", ara::ToString(openResult));
            logger.Log(ara::LogLevel::Error, "process",
                       std::string("surec acilamadi: ") + ara::ToString(openResult));
            return 2;
        }
    }

    bool is64Bit = false;
    if (process.IsTarget64Bit(is64Bit) && !is64Bit) {
        std::printf("Hedef surec 64-bit degil; bu paket x64 hedeflidir.\n");
        logger.Log(ara::LogLevel::Error, "process", "hedef surec 64-bit degil");
        return 2;
    }
    logger.Logf(ara::LogLevel::Info, "process", "surec bagli: %s (PID %u)",
                process.ExeName().c_str(), static_cast<unsigned>(process.Pid()));

    // --- Modul cozumleme ---
    ara::ModuleResolver resolver(process);
    std::string moduleError;
    if (!resolver.Refresh(moduleError)) {
        std::printf("Modul listesi alinamadi: %s\n", moduleError.c_str());
        logger.Log(ara::LogLevel::Error, "module", moduleError);
        return 2;
    }

    std::map<std::string, uint64_t> moduleBases;
    for (const ara::ModuleInfo& module : resolver.Modules()) {
        if (module.valid) {
            moduleBases[module.name] = module.base;
        }
    }

    ara::ModuleInfo clientModule;
    if (resolver.Find(offsets.clientModule, clientModule)) {
        logger.Logf(ara::LogLevel::Info, "module", "%s taban=0x%llX boyut=0x%X",
                    clientModule.name.c_str(),
                    static_cast<unsigned long long>(clientModule.base),
                    static_cast<unsigned>(clientModule.size));
        uint32_t timestamp = 0;
        uint32_t imageSize = 0;
        std::string fingerprintError;
        if (resolver.ObtainFingerprint(offsets.clientModule, timestamp, imageSize,
                                       fingerprintError)) {
            logger.Logf(ara::LogLevel::Info, "module",
                        "PE parmak izi: TimeDateStamp=0x%08X SizeOfImage=0x%X (buildTag=%s)",
                        static_cast<unsigned>(timestamp), static_cast<unsigned>(imageSize),
                        offsets.buildTag.c_str());
        } else {
            logger.Log(ara::LogLevel::Warn, "module",
                       "PE parmak izi alinamadi: " + fingerprintError);
        }
    } else {
        logger.Log(ara::LogLevel::Warn, "module",
                   "client modulu bulunamadi: " + offsets.clientModule);
        std::printf("Uyari: '%s' modulu bulunamadi.\n", offsets.clientModule.c_str());
    }

    // --- Okuyucu ve tarayici ---
    ara::MemoryReader reader(process);
    if (!reader.IsValid()) {
        std::printf("Bellek okuyucu baslatilamadi.\n");
        logger.Log(ara::LogLevel::Error, "memory", "bellek okuyucu baslatilamadi");
        return 2;
    }

    ara::EntityScanner scanner(reader, &logger);

    auto scanCallback = [&](const ara::OffsetProfile& profile,
                            ara::WorldSnapshot& snapshot,
                            std::string& error) -> bool {
        ara::ResolvedAddresses addresses;
        if (!ara::ResolveAddresses(reader, moduleBases, profile, addresses, error)) {
            return false;
        }
        ara::ScannerLimits limits;
        limits.maxEntities = settings.runtime.maxEntities;
        limits.maxSlots = offsets.layout.maxSlots;
        limits.maxDistance = std::min(offsets.capture.maxRange,
                                      std::max(settings.aim.maxDistance, settings.radar.range));
        return scanner.Scan(addresses, offsets, limits, snapshot, error);
    };

    ara::RuntimeController controller(settings, offsets, logger, scanCallback);

    std::string startError;
    if (!controller.Start(startError)) {
        std::printf("Baslatilamadi: %s\n", startError.c_str());
        logger.Log(ara::LogLevel::Error, "controller", startError);
        return 2;
    }

    if (!options.headless) {
        PrintHelpKeys();
    }

    const auto startedAt = Clock::now();
    auto lastPrint = startedAt;
    bool running = true;

    while (running) {
        if (g_interrupted.load() || !process.IsAlive()) {
            if (!g_interrupted.load()) {
                logger.Log(ara::LogLevel::Warn, "main", "hedef surec kapandi");
                std::printf("Hedef surec kapandi, cikiliyor.\n");
            }
            break;
        }

        const auto now = Clock::now();
        const auto elapsedSeconds =
            std::chrono::duration_cast<std::chrono::seconds>(now - startedAt).count();
        if (options.seconds > 0 && elapsedSeconds >= options.seconds) {
            break;
        }

        const ara::ControllerStatus status = controller.Status();
        if (options.frames > 0 && status.frames >= options.frames) {
            break;
        }

#ifdef _WIN32
        if (!options.headless && _kbhit()) {
            const int key = _getch();
            switch (key) {
                case 'q':
                case 'Q':
                    running = false;
                    break;
                case 's':
                case 'S': {
                    if (controller.IsRunning()) {
                        controller.Resume();
                        std::printf("Calisiyor (devam edildi).\n");
                    } else {
                        std::string error;
                        if (!controller.Start(error)) {
                            std::printf("Baslatma hatasi: %s\n", error.c_str());
                        }
                    }
                    break;
                }
                case 'p':
                case 'P':
                    if (controller.IsPaused()) {
                        controller.Resume();
                    } else {
                        controller.Pause();
                    }
                    break;
                case 'n':
                case 'N': {
                    std::string error;
                    if (!controller.ScanNow(error)) {
                        std::printf("Tarama hatasi: %s\n", error.c_str());
                    }
                    break;
                }
                case 'f':
                case 'F':
                    controller.ToggleOffsetMode();
                    break;
                case '+':
                    controller.SetFov(settings.aim.fovDegrees + 0.5f);
                    break;
                case '-':
                    controller.SetFov(settings.aim.fovDegrees - 0.5f);
                    break;
                case '*':
                    controller.SetSmoothing(settings.aim.smoothing + 0.5f);
                    break;
                case '/':
                    controller.SetSmoothing(settings.aim.smoothing - 0.5f);
                    break;
                case 'r':
                case 'R':
                    controller.SetRadarScale(settings.radar.scale * 1.1f);
                    break;
                case 'c':
                case 'C': {
                    std::string error;
                    if (!controller.LoadConfigs(configDir, error)) {
                        std::printf("Yukleme hatasi: %s\n", error.c_str());
                    } else {
                        std::printf("Konfigurasyon yuklendi.\n");
                    }
                    break;
                }
                case 'w':
                case 'W': {
                    std::string error;
                    if (!controller.SaveConfigs(configDir, error)) {
                        std::printf("Kaydetme hatasi: %s\n", error.c_str());
                    } else {
                        std::printf("Konfigurasyon kaydedildi.\n");
                    }
                    break;
                }
                case 'l':
                case 'L':
                    controller.ClearLog();
                    break;
                case 't':
                case 'T':
                    controller.SetLiveLog(!controller.LiveLog());
                    break;
                default:
                    break;
            }
        }
#endif

        if (std::chrono::duration_cast<std::chrono::milliseconds>(now - lastPrint).count() >= 1000) {
            lastPrint = now;
            PrintStatus(controller.Status(), options.showRadar && !options.headless);
            if (settings.runtime.liveTail) {
                const std::string tail = controller.ReadLogTail(5);
                if (!tail.empty()) {
                    std::printf("--- log kuyrugu ---\n%s", tail.c_str());
                }
            }
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }

    std::printf("Guvenli kapanis...\n");
    controller.SafeShutdown();
    process.Close();

    const ara::ReadStats stats = reader.Stats();
    logger.Logf(ara::LogLevel::Info, "main",
                "kapanis: okuma=%llu basarili=%llu hata=%llu red=%llu (%.1f%%)",
                static_cast<unsigned long long>(stats.attempts),
                static_cast<unsigned long long>(stats.successes),
                static_cast<unsigned long long>(stats.failures),
                static_cast<unsigned long long>(stats.rejections),
                stats.SuccessRate());
    logger.Close();

    std::printf("Cikildi. Log: %s\n", logPath.c_str());
    return 0;
}
