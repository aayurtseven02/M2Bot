#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

#include "../src/common/config.h"
#include "../src/common/json.h"
#include "../src/dll/validation/live_validator.h"
#include "../src/dll/validation/retry_policy.h"

#ifdef _WIN32
#include <windows.h>

#include <atomic>
#include <thread>

#include "../src/dll/logging/file_logger.h"
#include "../src/dll/mapping/adapter_layer.h"
#include "../src/dll/mapping/data_mapper.h"
#include "../src/dll/memory/memory_reader.h"
#include "../src/dll/memory/pattern_scanner.h"
#include "../src/dll/memory/pointer_chain.h"
#include "../src/dll/transport/ipc_bridge.h"
#endif

namespace {

#define CHECK(condition)                                                                    \
    do {                                                                                    \
        if (!(condition)) {                                                                 \
            std::cerr << "CHECK basarisiz: " << __FILE__ << ":" << __LINE__ << ": "       \
                      << #condition << "\n";                                               \
            return false;                                                                   \
        }                                                                                   \
    } while (false)

bool TestJson() {
    gmb::json::JsonValue root;
    std::string error;
    CHECK(gmb::json::Parse("{\"name\":\"\\u0041\\u00DF\",\"items\":[1,true,null]}", root, error));
    const gmb::json::JsonValue* name = root.Find("name");
    CHECK(name != nullptr);
    CHECK(name->AsString() == "A\xC3\x9F");
    const gmb::json::JsonValue* items = root.Find("items");
    CHECK(items != nullptr && items->IsArray() && items->AsArray().size() == 3);
    CHECK(items->AsArray()[1].AsBool(false));
    CHECK(items->AsArray()[2].IsNull());

    const std::string serialized = gmb::json::Serialize(root, false);
    gmb::json::JsonValue roundtrip;
    CHECK(gmb::json::Parse(serialized, roundtrip, error));
    CHECK(roundtrip.Find("name")->AsString() == name->AsString());

    CHECK(!gmb::json::Parse("{\"broken\":}", root, error));
    return true;
}

bool TestConfig(const std::string& config_path) {
    gmb::BridgeConfig config{};
    std::string error;
    CHECK(gmb::LoadConfigFromFile(config_path, config, error));
    CHECK(config.module.name == "metin2client.bin");
    CHECK(config.creature.name_capacity == 32);
    CHECK(config.validation.max_name_length == 32);
    CHECK(config.runtime.poll_interval_ms >= 10);

    config.runtime.poll_interval_ms = 250;
    config.primary.enabled = 1;
    config.primary.offsets = {0x10, 0x20, 0x00000000u};
    const std::filesystem::path temporary =
        std::filesystem::temp_directory_path() / "gmb_config_roundtrip.json";
    CHECK(gmb::SaveConfigToFile(temporary.string(), config, error));

    gmb::BridgeConfig loaded{};
    CHECK(gmb::LoadConfigFromFile(temporary.string(), loaded, error));
    CHECK(loaded.runtime.poll_interval_ms == 250);
    CHECK(loaded.primary.offsets.size() == 3);
    CHECK(loaded.primary.offsets[1] == 0x20);

    const std::filesystem::path validation_path =
        std::filesystem::path(config_path).parent_path() / "validation_rules.json";
    gmb::ValidationRules standalone_rules{};
    CHECK(gmb::LoadValidationRulesFromFile(validation_path.string(), standalone_rules, error));
    CHECK(standalone_rules.max_name_length == 32);

    std::error_code ec;
    std::filesystem::remove(temporary, ec);
    return true;
}

bool TestValidation() {
    gmb::CreatureSnapshot snapshot{};
    snapshot.hp = 50;
    snapshot.max_hp = 100;
    snapshot.sp = 20;
    snapshot.max_sp = 40;
    snapshot.x = 100.0F;
    snapshot.y = 200.0F;
    snapshot.z = 0.0F;
    const char name[] = "TestHero";
    for (std::size_t i = 0; i < sizeof(name); ++i) snapshot.name[i] = name[i];

    gmb::ValidationRules rules{};
    gmb::LiveValidator validator;
    gmb::ValidationResult result = validator.Validate(snapshot, rules);
    CHECK(result.valid);
    CHECK(result.failure_mask == gmb::ValidationFailureNone);

    snapshot.hp = 101;
    result = validator.Validate(snapshot, rules);
    CHECK(!result.valid);
    CHECK((result.failure_mask & gmb::ValidationFailureHp) != 0);

    snapshot.hp = 50;
    snapshot.x = std::numeric_limits<float>::quiet_NaN();
    result = validator.Validate(snapshot, rules);
    CHECK(!result.valid);
    CHECK((result.failure_mask & gmb::ValidationFailurePosition) != 0);

    gmb::ValidationTracker tracker;
    tracker.Reset();
    snapshot.x = 1.0F;
    CHECK(tracker.Update(snapshot, rules).valid);
    CHECK(tracker.ValidStreak() == 1);
    snapshot.name[0] = '\0';
    CHECK(!tracker.Update(snapshot, rules).valid);
    CHECK(tracker.InvalidStreak() == 1);
    return true;
}

bool TestRetryPolicy() {
    gmb::RuntimeSettings settings{};
    settings.poll_interval_ms = 100;
    settings.retry_base_delay_ms = 50;
    settings.retry_max_delay_ms = 400;
    settings.failures_before_fallback = 2;
    settings.max_retries_before_error = 10;

    gmb::RetryPolicy policy;
    policy.Configure(settings);
    policy.Reset();
    CHECK(policy.CanAttempt(0));

    gmb::RetryDecision first = policy.OnFailure(0, true);
    CHECK(!first.switched_chain);
    CHECK(first.chain == gmb::ChainSelection::Primary);
    CHECK(first.delay_ms >= 50);

    gmb::RetryDecision second = policy.OnFailure(first.delay_ms, true);
    CHECK(second.switched_chain);
    CHECK(second.chain == gmb::ChainSelection::Fallback);

    const gmb::RetryDecision success = policy.OnSuccess(1000);
    CHECK(success.state == gmb::BridgeState::Fallback);
    CHECK(!policy.CanAttempt(1050));
    CHECK(policy.CanAttempt(1100));
    return true;
}

#ifdef _WIN32

struct SimulatedCreature {
    std::int32_t hp;
    std::int32_t max_hp;
    std::int32_t sp;
    std::int32_t max_sp;
    float x;
    float y;
    float z;
    std::uint32_t padding;
    char name[32];
};

static_assert(sizeof(void*) == 4, "Testler x86 olarak calismalidir");
static_assert(sizeof(std::uintptr_t) == 4, "uintptr_t x86 boyutunda olmalidir");
static_assert(sizeof(DWORD) == 4, "DWORD dort bayt olmalidir");
static_assert(offsetof(SimulatedCreature, hp) == 0x00, "HP ofseti");
static_assert(offsetof(SimulatedCreature, max_hp) == 0x04, "MaxHP ofseti");
static_assert(offsetof(SimulatedCreature, sp) == 0x08, "SP ofseti");
static_assert(offsetof(SimulatedCreature, max_sp) == 0x0C, "MaxSP ofseti");
static_assert(offsetof(SimulatedCreature, x) == 0x10, "X ofseti");
static_assert(offsetof(SimulatedCreature, y) == 0x14, "Y ofseti");
static_assert(offsetof(SimulatedCreature, z) == 0x18, "Z ofseti");
static_assert(offsetof(SimulatedCreature, name) == 0x20, "Isim ofseti");

bool TestWindowsIntegration(const std::string& config_path) {
    gmb::MemoryReader reader;
    std::string error;
    CHECK(reader.Open(GetCurrentProcessId()));

    SimulatedCreature simulated{};
    simulated.hp = 75;
    simulated.max_hp = 100;
    simulated.sp = 30;
    simulated.max_sp = 60;
    simulated.x = 123.5F;
    simulated.y = 456.25F;
    simulated.z = 7.0F;
    const char name[] = "SimHero";
    for (std::size_t i = 0; i < sizeof(name); ++i) simulated.name[i] = name[i];

    const std::uintptr_t address = reinterpret_cast<std::uintptr_t>(&simulated);
    CHECK(reader.IsReadable(address, sizeof(simulated)));
    CHECK(!reader.IsReadable(1, sizeof(std::uint32_t)));

    gmb::BridgeConfig config{};
    CHECK(gmb::LoadConfigFromFile(config_path, config, error));
    gmb::RawCreature raw{};
    gmb::DataMapper mapper;
    CHECK(mapper.ReadCreature(reader, config.creature, address, raw, error));
    CHECK(raw.hp == 75 && raw.max_hp == 100);
    CHECK(raw.sp == 30 && raw.max_sp == 60);

    gmb::AdapterLayer adapter;
    const gmb::CreatureSnapshot snapshot = adapter.Adapt(raw, 1, 1234);
    CHECK(std::string(snapshot.name) == "SimHero");
    gmb::LiveValidator validator;
    CHECK(validator.Validate(snapshot, config.validation).valid);

    std::uint32_t final_value = 0x12345678;
    std::uintptr_t pointer_storage = reinterpret_cast<std::uintptr_t>(&final_value);
    gmb::PointerChainConfig chain{};
    chain.enabled = 1;
    chain.base_rva = 0;
    chain.offsets = {0x00000000u};
    gmb::PointerChainResolver resolver;
    gmb::PointerChainResult chain_result{};
    CHECK(resolver.Resolve(chain, reinterpret_cast<std::uintptr_t>(&pointer_storage),
                           reader, chain_result, error));
    CHECK(chain_result.final_address == reinterpret_cast<std::uintptr_t>(&final_value));
    std::uint32_t read_back = 0;
    CHECK(reader.Read(chain_result.final_address, read_back));
    CHECK(read_back == 0x12345678);

    pointer_storage = 0;
    CHECK(!resolver.Resolve(chain, reinterpret_cast<std::uintptr_t>(&pointer_storage),
                            reader, chain_result, error));

    gmb::CompiledPattern pattern{};
    CHECK(gmb::PatternScanner::Compile("55 8B EC ? ? 90", pattern, error));
    CHECK(pattern.bytes.size() == 6);
    CHECK(pattern.wildcards[3] && pattern.wildcards[4]);
    CHECK(!gmb::PatternScanner::Compile("55 ZZ", pattern, error));

    const std::filesystem::path log_path =
        std::filesystem::temp_directory_path() / "gmb_file_logger_test.log";
    gmb::FileLogger logger;
    CHECK(logger.Open(log_path.string(), error));
    logger.Info("Simulasyon log satiri");
    CHECK(logger.IsOpen());
    CHECK(logger.Clear(error));
    logger.Close();
    std::error_code ec;
    std::filesystem::remove(log_path, ec);

    gmb::IpcBridge server;
    gmb::IpcBridge client;
    CHECK(server.CreateServer(error));
    CHECK(client.ConnectClient(error));

    gmb::BridgeTelemetry telemetry{};
    telemetry.state = gmb::BridgeState::Running;
    telemetry.creature.hp = 75;
    telemetry.creature.max_hp = 100;
    telemetry.creature.valid = 1;
    CHECK(server.PublishTelemetry(telemetry));
    gmb::BridgeTelemetry received{};
    CHECK(client.ReadTelemetry(received));
    CHECK(received.state == gmb::BridgeState::Running);
    CHECK(received.creature.hp == 75);

    std::atomic<bool> command_done{false};
    std::thread responder([&]() {
        for (int attempt = 0; attempt < 2000 && !command_done.load(); ++attempt) {
            gmb::SharedCommand command{};
            std::uint32_t sequence = 0;
            if (server.PollCommand(command, sequence)) {
                const bool ok = command.type == gmb::CommandType::Ping;
                server.AcknowledgeCommand(sequence, ok ? 0u : 1u, ok ? "pong" : "yanlis komut");
                command_done.store(true);
                return;
            }
            Sleep(1);
        }
    });

    gmb::SharedCommand command{};
    command.type = gmb::CommandType::Ping;
    std::string response;
    const bool sent = client.SendCommand(command, 2000, response);
    command_done.store(true);
    if (responder.joinable()) responder.join();
    CHECK(sent);
    CHECK(response == "pong");

    CHECK(server.AppendEvent(123, 1, "IPC olay testi"));
    std::vector<gmb::SharedEvent> events;
    CHECK(client.ReadEvents(0, events));
    CHECK(!events.empty());
    CHECK(std::string(events.back().text) == "IPC olay testi");
    client.Close();
    server.Close();
    reader.Close();
    return true;
}

#endif

} // namespace

int main(int argc, char** argv) {
    const std::string config_path = argc > 1 ? argv[1] : "config/offsets_default.json";
    int failures = 0;
    auto run = [&](const char* name, bool (*test)()) {
        if (test()) {
            std::cout << "[OK] " << name << "\n";
        } else {
            std::cout << "[HATA] " << name << "\n";
            ++failures;
        }
    };

    run("JSON", &TestJson);
    run("Validasyon", &TestValidation);
    run("RetryPolicy", &TestRetryPolicy);

    if (TestConfig(config_path)) {
        std::cout << "[OK] Config\n";
    } else {
        std::cout << "[HATA] Config\n";
        ++failures;
    }

#ifdef _WIN32
    if (TestWindowsIntegration(config_path)) {
        std::cout << "[OK] Windows x86 entegrasyon\n";
    } else {
        std::cout << "[HATA] Windows x86 entegrasyon\n";
        ++failures;
    }
#else
    std::cout << "[BILGI] Windows entegrasyon testleri yalnizca Win32/x86 hedefinde calisir.\n";
#endif

    if (failures != 0) {
        std::cerr << failures << " test grubu basarisiz.\n";
        return EXIT_FAILURE;
    }
    std::cout << "Tum GameMemoryBridge simulasyon testleri gecti.\n";
    return EXIT_SUCCESS;
}
