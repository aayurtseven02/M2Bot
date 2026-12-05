// ApexRadarAim Suite - Matematik, sinir ve yasam dongusu testleri
// ---------------------------------------------------------------------------
// Harici test kutuphanesi kullanilmaz; ayni dosya Linux (g++) ve Windows
// (MSVC) uzerinde derlenip calistirilabilir. Agir Windows API'lerine bagimli
// katmanlar (gercek ReadProcessMemory) yerine `MockMemoryReader` kullanilir.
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
#include "memory/pointer_chain.h"
#include "radar/radar_projection.h"
#include "radar/radar_renderer.h"
#include "scanner/entity_scanner.h"
#include "scanner/retry_policy.h"
#include "scanner/validator.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <limits>
#include <map>
#include <string>
#include <thread>
#include <vector>

namespace {

int g_failures = 0;
int g_checks = 0;

#define CHECK(condition)                                                          \
    do {                                                                          \
        ++g_checks;                                                               \
        if (!(condition)) {                                                       \
            std::printf("  FAIL %s:%d -> %s\n", __FILE__, __LINE__, #condition);  \
            ++g_failures;                                                         \
        }                                                                         \
    } while (false)

#define CHECK_NEAR(actual, expected, epsilon)                                     \
    do {                                                                          \
        ++g_checks;                                                               \
        const double lhs_ = static_cast<double>(actual);                          \
        const double rhs_ = static_cast<double>(expected);                        \
        if (std::fabs(lhs_ - rhs_) > (epsilon)) {                                 \
            std::printf("  FAIL %s:%d -> %s=%.6f, beklenen=%.6f (+-%.6f)\n",      \
                        __FILE__, __LINE__, #actual, lhs_, rhs_,                  \
                        static_cast<double>(epsilon));                            \
            ++g_failures;                                                         \
        }                                                                         \
    } while (false)

// ---------------------------------------------------------------------------
// Sahte bellek okuyucu
// ---------------------------------------------------------------------------
class MockMemoryReader final : public ara::IMemoryReader {
public:
    bool valid = true;
    std::map<uint64_t, std::vector<uint8_t>> memory;
    mutable ara::ReadStats stats;

    template <typename T>
    void Put(uint64_t address, const T& value) {
        std::vector<uint8_t> bytes(sizeof(T));
        std::memcpy(bytes.data(), &value, sizeof(T));
        memory[address] = std::move(bytes);
    }

    void PutVector3(uint64_t address, float x, float y, float z) {
        Put(address, ara::Vector3(x, y, z));
    }

    void PutBytes(uint64_t address, const void* data, size_t size) {
        std::vector<uint8_t> bytes(size);
        std::memcpy(bytes.data(), data, size);
        memory[address] = std::move(bytes);
    }

    bool IsValid() const override { return valid; }

    bool ReadRaw(uint64_t address, void* buffer, std::size_t size) override {
        ++stats.attempts;
        if (!valid || buffer == nullptr || size == 0) {
            ++stats.failures;
            return false;
        }
        auto it = memory.find(address);
        if (it == memory.end() || it->second.size() < size) {
            ++stats.failures;
            return false;
        }
        std::memcpy(buffer, it->second.data(), size);
        ++stats.successes;
        stats.bytesRead += size;
        return true;
    }

    bool IsReadable(uint64_t address, std::size_t size) const override {
        auto it = memory.find(address);
        return it != memory.end() && it->second.size() >= size;
    }

    ara::ReadStats Stats() const override { return stats; }
    void ResetStats() override { stats = ara::ReadStats(); }
};

std::string FindRepoFile(const std::string& relative) {
    namespace fs = std::filesystem;
    const char* prefixes[] = { "", "../", "../../", "../../../" };
    std::error_code ec;
    for (const char* prefix : prefixes) {
        const fs::path candidate = fs::path(prefix) / relative;
        if (fs::exists(candidate, ec)) {
            return candidate.string();
        }
    }
    return {};
}

std::string TempFilePath(const std::string& name) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path directory = fs::temp_directory_path(ec);
    if (ec) {
        return name;
    }
    return (directory / ("ara_test_" + name)).string();
}

// ---------------------------------------------------------------------------
// 1) Vektor matematigi
// ---------------------------------------------------------------------------
void TestVectorMath() {
    std::printf("[1] Vektor matematigi\n");

    const ara::Vector3 a(3.0f, 4.0f, 0.0f);
    CHECK_NEAR(a.Length(), 5.0, 1e-5);
    CHECK_NEAR(a.Length2D(), 5.0, 1e-5);

    const ara::Vector3 b(0.0f, 0.0f, 12.0f);
    CHECK_NEAR(a.DistanceTo(b), 13.0, 1e-5);

    ara::Vector3 normalized;
    CHECK(a.TryNormalize(normalized));
    CHECK_NEAR(normalized.Length(), 1.0, 1e-5);

    CHECK(!ara::Vector3(0.0f, 0.0f, 0.0f).TryNormalize(normalized));
    CHECK_NEAR(normalized.Length(), 0.0, 1e-6);

    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    CHECK(!ara::Vector3(nan, 0.0f, 0.0f).IsFinite());
    CHECK(!ara::Vector3(0.0f, inf, 0.0f).IsFinite());
    CHECK(ara::Vector3(1.0f, 2.0f, 3.0f).IsFinite());
    CHECK(!ara::ViewAngles(nan, 0.0f).IsFinite());
    CHECK(!ara::Vector2(inf, 0.0f).IsFinite());

    float distance = -1.0f;
    CHECK(ara::TryDistance(ara::Vector3(0, 0, 0), ara::Vector3(0, 0, 2), distance));
    CHECK_NEAR(distance, 2.0, 1e-6);
    CHECK(!ara::TryDistance(ara::Vector3(nan, 0, 0), ara::Vector3(0, 0, 2), distance));

    ara::Matrix4x4 matrix;
    CHECK(!matrix.IsUsable());
    matrix.m[0][0] = 1.0f;
    CHECK(matrix.IsUsable());
    matrix.m[3][3] = nan;
    CHECK(!matrix.IsFinite());
}

// ---------------------------------------------------------------------------
// 2) Aci matematigi
// ---------------------------------------------------------------------------
void TestAngleMath() {
    std::printf("[2] Aci matematigi\n");

    using ara::math::NormalizeDegrees180;
    using ara::math::NormalizeDegrees360;

    CHECK_NEAR(NormalizeDegrees180(190.0f), -170.0, 1e-4);
    CHECK_NEAR(NormalizeDegrees180(-190.0f), 170.0, 1e-4);
    CHECK_NEAR(NormalizeDegrees180(360.0f), 0.0, 1e-4);
    CHECK_NEAR(NormalizeDegrees180(-360.0f), 0.0, 1e-4);
    CHECK_NEAR(NormalizeDegrees180(1080.0f + 45.0f), 45.0, 1e-4);
    CHECK(NormalizeDegrees180(90.0f) > -180.0f && NormalizeDegrees180(90.0f) <= 180.0f);

    CHECK_NEAR(NormalizeDegrees360(-90.0f), 270.0, 1e-4);
    CHECK_NEAR(NormalizeDegrees360(450.0f), 90.0, 1e-4);
    CHECK_NEAR(NormalizeDegrees360(std::numeric_limits<float>::quiet_NaN()), 0.0, 1e-6);

    CHECK_NEAR(ara::math::ClampPitch(120.0f), 89.0, 1e-6);
    CHECK_NEAR(ara::math::ClampPitch(-120.0f), -89.0, 1e-6);
    CHECK_NEAR(ara::math::ClampPitch(std::numeric_limits<float>::quiet_NaN()), 0.0, 1e-6);

    const ara::ViewAngles clamped = ara::math::ClampAngles(ara::ViewAngles(100.0f, 540.0f));
    CHECK_NEAR(clamped.pitch, 89.0, 1e-5);
    CHECK_NEAR(clamped.yaw, -180.0, 1e-5); // (-180, 180] araligi

    CHECK_NEAR(ara::math::AngleDeltaDegrees(10.0f, 350.0f), 20.0, 1e-4);
    CHECK_NEAR(ara::math::AngleDeltaDegrees(350.0f, 10.0f), -20.0, 1e-4);
    CHECK_NEAR(ara::math::AngularDistanceDegrees(ara::ViewAngles(0, 0), ara::ViewAngles(0, 90)),
               90.0, 1e-4);

    ara::ViewAngles angles;
    CHECK(ara::math::ComputeAnglesToTarget(ara::Vector3(0, 0, 0), ara::Vector3(10, 0, 0), angles));
    CHECK_NEAR(angles.yaw, 0.0, 1e-4);
    CHECK_NEAR(angles.pitch, 0.0, 1e-4);

    CHECK(ara::math::ComputeAnglesToTarget(ara::Vector3(0, 0, 0), ara::Vector3(0, 10, 0), angles));
    CHECK_NEAR(angles.yaw, 90.0, 1e-4);

    CHECK(ara::math::ComputeAnglesToTarget(ara::Vector3(0, 0, 0), ara::Vector3(10, 0, 10), angles));
    CHECK_NEAR(angles.pitch, 45.0, 1e-4);
    CHECK_NEAR(angles.yaw, 0.0, 1e-4);

    // Ayni nokta -> aci tanimsiz, fonksiyon false donmeli.
    CHECK(!ara::math::ComputeAnglesToTarget(ara::Vector3(5, 5, 5), ara::Vector3(5, 5, 5), angles));
    // NaN girdi reddedilmeli.
    const float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK(!ara::math::ComputeAnglesToTarget(ara::Vector3(nan, 0, 0), ara::Vector3(1, 0, 0), angles));

    CHECK(ara::math::AnglesWithinFov(ara::ViewAngles(0, 0), ara::ViewAngles(2, 3), 8.0f));
    CHECK(!ara::math::AnglesWithinFov(ara::ViewAngles(0, 0), ara::ViewAngles(0, 10), 8.0f));
    CHECK(!ara::math::AnglesWithinFov(ara::ViewAngles(0, 0), ara::ViewAngles(0, 0), 0.0f));
    CHECK(!ara::math::AnglesWithinFov(ara::ViewAngles(0, 0), ara::ViewAngles(0, 0), 200.0f));

    // Yumusatma: hedefi asmamali.
    CHECK_NEAR(ara::math::SmoothAngleStep(0.0f, 100.0f, 1.0f), 50.0, 1e-4);
    CHECK_NEAR(ara::math::SmoothAngleStep(0.0f, 100.0f, 0.0f), 100.0, 1e-4);
    CHECK_NEAR(ara::math::SmoothAngleStep(100.0f, 100.0f, 5.0f), 0.0, 1e-6);

    const ara::ViewAngles smoothed =
        ara::math::SmoothTowards(ara::ViewAngles(0.0f, 179.0f), ara::ViewAngles(0.0f, -179.0f), 1.0f);
    CHECK_NEAR(smoothed.yaw, -180.0, 1e-3); // en kisa yol uzerinden

    const ara::ViewAngles clampedStep =
        ara::math::ClampStep(ara::ViewAngles(30.0f, 40.0f), 10.0f);
    const float magnitude = std::sqrt(clampedStep.yaw * clampedStep.yaw +
                                      clampedStep.pitch * clampedStep.pitch);
    CHECK(magnitude <= 10.0f + 1e-3f);

    CHECK(ara::math::IsValidAngles(ara::ViewAngles(89.0f, 179.0f)));
    CHECK(!ara::math::IsValidAngles(ara::ViewAngles(91.0f, 0.0f)));
    CHECK(!ara::math::IsValidAngles(ara::ViewAngles(nan, 0.0f)));
}

// ---------------------------------------------------------------------------
// 3) Aim cozucusu
// ---------------------------------------------------------------------------
void TestAimSolver() {
    std::printf("[3] Aim cozucusu\n");

    ara::math::AimSolver solver;
    ara::math::AimParams params;
    params.fovDegrees = 10.0f;
    params.smoothing = 2.0f;
    params.maxDistance = 300.0f;
    params.minDistance = 1.0f;
    params.maxStepDegrees = 30.0f;

    const ara::Vector3 eye(0.0f, 0.0f, 1.7f);
    const ara::ViewAngles current(0.0f, 0.0f);
    const ara::Vector3 target(50.0f, 1.0f, 1.7f);

    const ara::math::AimSolution solution = solver.Solve(eye, current, target, params);
    CHECK(solution.valid);
    CHECK(solution.reason == ara::math::AimRejectReason::None);
    CHECK_NEAR(solution.distance, 50.0, 0.05);
    CHECK(solution.step.yaw > 0.0f);
    CHECK(std::fabs(solution.step.yaw) <= std::fabs(solution.targetAngles.yaw));
    CHECK_NEAR(solution.resolved.yaw, current.yaw + solution.step.yaw, 1e-4);

    // FOV disi hedef.
    const ara::math::AimSolution outside =
        solver.Solve(eye, current, ara::Vector3(0.0f, 50.0f, 1.7f), params);
    CHECK(!outside.valid);
    CHECK(outside.reason == ara::math::AimRejectReason::OutsideFov);

    // Menzil disi.
    ara::math::AimParams farParams = params;
    farParams.maxDistance = 10.0f;
    const ara::math::AimSolution tooFar =
        solver.Solve(eye, current, ara::Vector3(50.0f, 0.0f, 1.7f), farParams);
    CHECK(!tooFar.valid);
    CHECK(tooFar.reason == ara::math::AimRejectReason::TargetTooFar);

    // Cok yakin.
    ara::math::AimParams closeParams = params;
    closeParams.minDistance = 4.0f;
    const ara::math::AimSolution tooClose =
        solver.Solve(eye, current, ara::Vector3(2.0f, 0.0f, 1.7f), closeParams);
    CHECK(!tooClose.valid);
    CHECK(tooClose.reason == ara::math::AimRejectReason::TargetTooClose);

    // Devre disi.
    ara::math::AimParams disabled = params;
    disabled.enabled = false;
    CHECK(!solver.Solve(eye, current, target, disabled).valid);

    // Gecersiz parametre.
    ara::math::AimParams invalid = params;
    invalid.fovDegrees = 0.0f;
    CHECK(!ara::math::AimSolver::ValidateParams(invalid));
    invalid = params;
    invalid.smoothing = -1.0f;
    CHECK(!ara::math::AimSolver::ValidateParams(invalid));
    invalid = params;
    invalid.maxStepDegrees = 0.0f;
    CHECK(!ara::math::AimSolver::ValidateParams(invalid));

    // NaN hedef.
    const float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK(!solver.Solve(eye, current, ara::Vector3(nan, 0.0f, 0.0f), params).valid);

    // Yumusatma adimi hedefi asmaz; maxStep siniri uygulanir.
    ara::math::AimParams bigStep = params;
    bigStep.smoothing = 0.0f;
    bigStep.maxStepDegrees = 5.0f;
    const ara::math::AimSolution limited =
        solver.Solve(eye, ara::ViewAngles(0, 0), ara::Vector3(40.0f, 5.0f, 1.7f), bigStep);
    CHECK(limited.valid);
    CHECK(std::fabs(limited.step.yaw) <= 5.0f + 1e-4f);

    // Konum tahmini sinirlanir.
    const ara::Vector3 predicted = ara::math::AimSolver::PredictPosition(
        ara::Vector3(0, 0, 0), ara::Vector3(100, 0, 0), 10.0f);
    CHECK_NEAR(predicted.x, 25.0, 1e-3); // 250 ms ile sinirli
    const ara::Vector3 unchanged = ara::math::AimSolver::PredictPosition(
        ara::Vector3(1, 2, 3), ara::Vector3(nan, 0, 0), 0.1f);
    CHECK_NEAR(unchanged.x, 1.0, 1e-6);
}

// ---------------------------------------------------------------------------
// 4) Radar matematigi
// ---------------------------------------------------------------------------
void TestRadarMath() {
    std::printf("[4] Radar matematigi\n");

    ara::math::RadarInput input;
    input.localPosition = ara::Vector3(0, 0, 0);
    input.localYawDegrees = 0.0f;
    input.range = 250.0f;
    input.scale = 1.0f;
    input.centerX = 30.0f;
    input.centerY = 15.0f;

    ara::math::RadarPoint point;
    // Yaw 0 = +X yonu ileri. +Y (kuzey) oyuncunun solundadir.
    CHECK(ara::math::WorldToRadar(input, ara::Vector3(0, 100, 0), point));
    CHECK_NEAR(point.x, -70.0, 1e-4);
    CHECK_NEAR(point.y, 15.0, 1e-4);
    CHECK(!point.behind);
    CHECK_NEAR(point.distance, 100.0, 1e-4);
    CHECK_NEAR(point.bearingDegrees, -90.0, 1e-4); // sol

    // +X tam ileri -> ekranda yukari.
    CHECK(ara::math::WorldToRadar(input, ara::Vector3(100, 0, 0), point));
    CHECK_NEAR(point.x, 30.0, 1e-4);
    CHECK_NEAR(point.y, -85.0, 1e-4);
    CHECK_NEAR(point.bearingDegrees, 0.0, 1e-4);

    // -Y sag taraf -> ekranda saga, bearing +90.
    CHECK(ara::math::WorldToRadar(input, ara::Vector3(0, -50, 0), point));
    CHECK(!point.behind);
    CHECK_NEAR(point.x, 80.0, 1e-4);
    CHECK_NEAR(point.bearingDegrees, 90.0, 1e-4);

    // -X arkada.
    CHECK(ara::math::WorldToRadar(input, ara::Vector3(-50, 0, 0), point));
    CHECK(point.behind);
    CHECK_NEAR(point.y, 65.0, 1e-4);

    // Oyuncu 90 derece sola (kuzeye) bakiyorsa kuzeydeki hedef ileridedir.
    input.localYawDegrees = 90.0f;
    CHECK(ara::math::WorldToRadar(input, ara::Vector3(0, 100, 0), point));
    CHECK_NEAR(point.x, 30.0, 1e-4);
    CHECK_NEAR(point.y, -85.0, 1e-4);

    // Menzil kirpma.
    input.localYawDegrees = 0.0f;
    CHECK(ara::math::WorldToRadar(input, ara::Vector3(0, 1000, 0), point));
    CHECK(point.clamped);
    CHECK_NEAR(point.x, 30.0 - 250.0, 1e-4);
    CHECK_NEAR(point.y, 15.0, 1e-4);
    input.clampToRange = false;
    CHECK(ara::math::WorldToRadar(input, ara::Vector3(0, 1000, 0), point));
    CHECK(!point.clamped);

    // Gecersiz girdi.
    CHECK(!ara::math::WorldToRadar(input, ara::Vector3(std::numeric_limits<float>::quiet_NaN(), 0, 0), point));
    input.scale = 0.0f;
    CHECK(!ara::math::WorldToRadar(input, ara::Vector3(0, 1, 0), point));

    CHECK_NEAR(ara::math::BearingDegrees(0.0f, ara::Vector3(0, 0, 0), ara::Vector3(10, 0, 0)), 0.0, 1e-4);
    CHECK_NEAR(ara::math::BearingDegrees(0.0f, ara::Vector3(0, 0, 0), ara::Vector3(0, -10, 0)), 90.0, 1e-4);
    CHECK_NEAR(ara::math::BearingDegrees(0.0f, ara::Vector3(0, 0, 0), ara::Vector3(-10, 0, 0)), -180.0, 1e-4);
    CHECK(std::strcmp(ara::math::CompassLabel(0.0f), "N") == 0);
    CHECK(std::strcmp(ara::math::CompassLabel(90.0f), "E") == 0);
    CHECK(std::strcmp(ara::math::CompassLabel(-90.0f), "W") == 0);
    CHECK_NEAR(ara::math::SanitizeScale(-1.0f), 0.1, 1e-6);
}

// ---------------------------------------------------------------------------
// 5) JSON ayristirici
// ---------------------------------------------------------------------------
void TestJsonParser() {
    std::printf("[5] JSON ayristirici\n");

    ara::json::Value value;
    std::string error;
    const std::string document = R"({
        "name": "r5apex_dx12",
        "count": 3,
        "ratio": 1.5e2,
        "flag": true,
        "nested": { "array": [1, 2, { "deep": "değer" }] },
        "escaped": "satır\nbaşı\t\"tırnak\" \\ /",
        "hex": "0x1E1D4E8"
    })";

    CHECK(ara::json::Parse(document, value, error));
    CHECK(value.IsObject());
    CHECK(value.Find("name") != nullptr);
    CHECK(value.Find("name")->AsString("") == "r5apex_dx12");
    CHECK(value.Find("count")->AsInt64(0) == 3);
    CHECK_NEAR(value.Find("ratio")->AsFloat(0.0f), 150.0, 1e-4);
    CHECK(value.Find("flag")->AsBool(false));
    CHECK(value.Find("nested.array[0]")->AsInt64(0) == 1);
    CHECK(value.Find("nested.array[2].deep")->AsString("") == "değer");
    CHECK(value.Find("hex")->AsUint64(0) == 0x1E1D4E8ULL);
    CHECK(value.Find("eksik.yol") == nullptr);
    CHECK(value.Find("nested.array[9]") == nullptr);
    CHECK(value.Find("") == &value);

    const std::string escaped = value.Find("escaped")->AsString("");
    CHECK(escaped.find('\n') != std::string::npos);
    CHECK(escaped.find('\t') != std::string::npos);
    CHECK(escaped.find('"') != std::string::npos);
    CHECK(escaped.find('\\') != std::string::npos);

    // Hatali belgeler.
    CHECK(!ara::json::Parse("{", value, error));
    CHECK(!error.empty());
    CHECK(!ara::json::Parse("{\"a\": 1,}", value, error));
    CHECK(!ara::json::Parse("[] trailing", value, error));
    CHECK(!ara::json::Parse("{\"a\": 01}", value, error));
    CHECK(!ara::json::Parse(std::string(200, '[') + std::string(200, ']'), value, error));
    CHECK(!ara::json::Parse("", value, error));

    // Derinlik siniri.
    ara::json::ParseLimits limits;
    limits.maxDepth = 2;
    CHECK(!ara::json::Parse("{\"a\": {\"b\": {\"c\": 1}}}", value, error, limits));

    // Yinelenen anahtar: son deger kazanir.
    CHECK(ara::json::Parse("{\"a\": 1, \"a\": 2}", value, error));
    CHECK(value.Find("a")->AsInt64(0) == 2);

    CHECK(ara::json::Escape("a\"b\\c\n") == "a\\\"b\\\\c\\n");
}

// ---------------------------------------------------------------------------
// 6) Pointer zinciri
// ---------------------------------------------------------------------------
void TestPointerChain() {
    std::printf("[6] Pointer zinciri\n");

    std::vector<uint64_t> offsets;
    std::string error;

    CHECK(ara::ParsePointerChain("0x10, 0x24, 8", offsets, error));
    CHECK(offsets.size() == 3);
    CHECK(offsets[0] == 0x10 && offsets[1] == 0x24 && offsets[2] == 8);
    CHECK(ara::FormatPointerChain(offsets) == "0x10, 0x24, 0x8");

    CHECK(ara::ParsePointerChain("", offsets, error));
    CHECK(offsets.empty());

    CHECK(!ara::ParsePointerChain("0x10, xyz", offsets, error));
    CHECK(!error.empty());
    CHECK(!ara::ParsePointerChain("-4", offsets, error));
    CHECK(!ara::ParsePointerChain("0x10,,0x20", offsets, error));
    CHECK(!ara::ParsePointerChain("0x", offsets, error));

    // Derinlik siniri.
    std::string deep;
    for (size_t i = 0; i < ara::kMaxPointerDepth + 1; ++i) {
        deep += (i == 0 ? "0x8" : ", 0x8");
    }
    CHECK(!ara::ParsePointerChain(deep, offsets, error));

    // Basarili cozumleme: base + 0x10 -> 0x1000; 0x1000 + 0x8 -> 0x2000
    MockMemoryReader reader;
    reader.Put<uint64_t>(0x510, 0x1000ULL); // zincir: 0x500 + 0x10 -> 0x1000
    reader.Put<uint64_t>(0x1008, 0x2000ULL); // 0x1000 + 0x8 -> 0x2000

    uint64_t resolved = 0;
    CHECK(ara::ResolvePointerChain(reader, 0x500, { 0x10, 0x8 }, resolved, error));
    CHECK(resolved == 0x2000ULL);

    // Null ara isaretci.
    reader.Put<uint64_t>(0x1000, 0ULL);
    CHECK(!ara::ResolvePointerChain(reader, 0x1000, { 0x0, 0x8 }, resolved, error));
    CHECK(error.find("null") != std::string::npos);

    // Basarisiz okuma.
    CHECK(!ara::ResolvePointerChain(reader, 0x900000, { 0x0 }, resolved, error));

    // Taban null.
    CHECK(!ara::ResolvePointerChain(reader, 0, {}, resolved, error));

    // OffsetChain: dolaylama yok -> taban dogrudan doner.
    ara::OffsetChain inlineChain;
    inlineChain.module = "client.dll";
    inlineChain.rva = 0x1000;
    CHECK(ara::ResolveOffsetChain(reader, 0x100000, inlineChain, resolved, error));
    CHECK(resolved == 0x101000ULL);

    // Dolaylama var -> isaretci okunur.
    ara::OffsetChain chain;
    chain.module = "client.dll";
    chain.rva = 0x200;
    chain.offsets = { 0x0 };
    reader.Put<uint64_t>(0x100200, 0x777000ULL);
    CHECK(ara::ResolveOffsetChain(reader, 0x100000, chain, resolved, error));
    CHECK(resolved == 0x777000ULL);

    // RVA tanimsiz.
    chain.rva = 0;
    CHECK(!ara::ResolveOffsetChain(reader, 0x100000, chain, resolved, error));

    // Gecersiz okuyucu.
    reader.valid = false;
    CHECK(!ara::ResolvePointerChain(reader, 0x1000, { 0x8 }, resolved, error));
}

// ---------------------------------------------------------------------------
// 7) Bellek okuyucu yardimcilari (sinir kontrolleri)
// ---------------------------------------------------------------------------
void TestMemoryReaderHelpers() {
    std::printf("[7] Bellek okuyucu sinirlari\n");

    MockMemoryReader reader;
    const ara::Vector3 position(1.0f, 2.0f, 3.0f);
    reader.Put<ara::Vector3>(0x1000, position);

    ara::Vector3 read;
    CHECK(reader.ReadVector3(0x1000, read));
    CHECK_NEAR(read.y, 2.0, 1e-6);

    reader.Put<ara::Vector3>(0x2000, ara::Vector3(std::numeric_limits<float>::quiet_NaN(), 0, 0));
    CHECK(!reader.ReadVector3(0x2000, read));

    reader.Put<float>(0x3000, 10.0f);
    reader.Put<float>(0x3004, 20.0f);
    ara::ViewAngles angles;
    CHECK(reader.ReadViewAngles(0x3000, 0, 4, angles));
    CHECK_NEAR(angles.pitch, 10.0, 1e-6);
    CHECK_NEAR(angles.yaw, 20.0, 1e-6);
    CHECK(!reader.ReadViewAngles(std::numeric_limits<uint64_t>::max(), 4, 8, angles));

    const char* text = "Player01";
    reader.PutBytes(0x4000, text, 9);
    std::string name;
    CHECK(reader.ReadCString(0x4000, name, 9));
    CHECK(name == "Player01");
    const char bad[] = { 'A', '\x01', 'B', '\0' };
    reader.PutBytes(0x4100, bad, sizeof(bad));
    CHECK(!reader.ReadCString(0x4100, name, 4));
    CHECK(!reader.ReadCString(0x4000, name, 0));

    uint8_t buffer[16] = {};
    CHECK(reader.ReadArray(0x4000, buffer, sizeof(uint8_t), 9));
    CHECK(!reader.ReadArray(0x4000, buffer, sizeof(uint8_t),
                            static_cast<size_t>(ara::kMaxSingleReadBytes) + 1));
    CHECK(!reader.ReadArray(0x4000, buffer, sizeof(uint64_t), SIZE_MAX / 4));

    uint64_t missingValue = 0;
    CHECK(!reader.Read<uint64_t>(0xDEAD0000, missingValue));

    const ara::ReadStats stats = reader.Stats();
    CHECK(stats.attempts > 0);
    CHECK(stats.successes > 0);
    CHECK(stats.failures > 0);
    CHECK(stats.SuccessRate() > 0.0);
    reader.ResetStats();
    CHECK(reader.Stats().attempts == 0);
}

// ---------------------------------------------------------------------------
// 8) Offset / ayar dogrulamasi
// ---------------------------------------------------------------------------
void TestValidation() {
    std::printf("[8] Offset ve ayar dogrulamasi\n");

    const ara::OffsetsConfig defaults = ara::MakeDefaultOffsets();
    ara::OffsetValidation validation = ara::EntityValidator::ValidateOffsets(defaults);
    CHECK(validation.ok);
    CHECK(validation.errors.empty());

    ara::OffsetsConfig broken = defaults;
    broken.primary.localPlayer.rva = 0;
    validation = ara::EntityValidator::ValidateOffsets(broken);
    CHECK(!validation.ok);
    CHECK(!validation.errors.empty());

    broken = defaults;
    broken.layout.entityStride = 4;
    validation = ara::EntityValidator::ValidateOffsets(broken);
    CHECK(!validation.ok);

    broken = defaults;
    broken.layout.maxSlots = 0;
    validation = ara::EntityValidator::ValidateOffsets(broken);
    CHECK(!validation.ok);

    broken = defaults;
    broken.layout.bones.headBoneId = 200;
    validation = ara::EntityValidator::ValidateOffsets(broken);
    CHECK(!validation.ok);

    broken = defaults;
    broken.capture.maxRange = 0.0f;
    validation = ara::EntityValidator::ValidateOffsets(broken);
    CHECK(!validation.ok);

    broken = defaults;
    broken.primary.entityList.offsets.assign(ara::kMaxPointerDepth + 1, 0x8);
    validation = ara::EntityValidator::ValidateOffsets(broken);
    CHECK(!validation.ok);

    // Fallback ayni RVA -> uyari (hata degil).
    broken = defaults;
    broken.fallback = broken.primary;
    validation = ara::EntityValidator::ValidateOffsets(broken);
    CHECK(validation.ok);
    CHECK(!validation.warnings.empty());

    ara::AppSettings settings;
    CHECK(ara::ValidateSettings(settings).ok);
    settings.aim.fovDegrees = 0.0f;
    CHECK(!ara::ValidateSettings(settings).ok);
    settings = ara::AppSettings();
    settings.radar.width = 4;
    CHECK(!ara::ValidateSettings(settings).ok);
    settings = ara::AppSettings();
    settings.runtime.refreshHz = 0;
    CHECK(!ara::ValidateSettings(settings).ok);
    settings = ara::AppSettings();
    settings.retry.maxDelayMs = 1;
    CHECK(!ara::ValidateSettings(settings).ok);

    // Cift radar boyutu hata degil, uyaridir (merkez noktasi kayar).
    settings = ara::AppSettings();
    settings.radar.width = 61;
    settings.radar.height = 30;
    const ara::SettingsValidation evenSize = ara::ValidateSettings(settings);
    CHECK(evenSize.ok);
    CHECK(!evenSize.warnings.empty());

    // Entity dogrulayicisi.
    ara::EntityValidator validator;
    ara::ValidationLimits limits;
    limits.maxDistance = 100.0f;

    ara::LocalPlayerSnapshot local;
    local.address = 0x1000;
    local.position = ara::Vector3(0, 0, 0);
    local.eyePosition = ara::Vector3(0, 0, 1.7f);
    local.team = 1;
    local.valid = true;
    ara::RejectReason reason = ara::RejectReason::None;
    CHECK(validator.ValidateLocalPlayer(local, limits, reason));

    ara::EntitySnapshot entity;
    entity.address = 0x2000;
    entity.slot = 3;
    entity.position = ara::Vector3(10, 0, 0);
    entity.team = 2;
    entity.health = 100;
    entity.lifeState = 0;
    entity.alive = true;
    CHECK(validator.ValidateEntity(entity, local, limits, reason));

    entity.position = ara::Vector3(200, 0, 0);
    CHECK(!validator.ValidateEntity(entity, local, limits, reason));
    CHECK(reason == ara::RejectReason::OutOfRange);

    entity.position = ara::Vector3(10, 0, 0);
    entity.address = 0;
    CHECK(!validator.ValidateEntity(entity, local, limits, reason));
    CHECK(reason == ara::RejectReason::NullAddress);

    entity.address = 0x2000;
    entity.health = -5;
    CHECK(!validator.ValidateEntity(entity, local, limits, reason));
    CHECK(reason == ara::RejectReason::HealthInvalid);

    entity.health = 100;
    entity.team = 999;
    CHECK(!validator.ValidateEntity(entity, local, limits, reason));
    CHECK(reason == ara::RejectReason::TeamInvalid);

    entity.team = 2;
    entity.lifeState = 1;
    CHECK(!validator.ValidateEntity(entity, local, limits, reason));
    CHECK(reason == ara::RejectReason::DeadEntity);
    limits.allowDead = true;
    CHECK(validator.ValidateEntity(entity, local, limits, reason));
}

// ---------------------------------------------------------------------------
// 9) Konfigurasyon yukleme / kaydetme
// ---------------------------------------------------------------------------
void TestConfigRoundTrip() {
    std::printf("[9] Konfigurasyon yukle/kaydet\n");

    const std::string offsetsPath = FindRepoFile("config/offsets_config.json");
    const std::string settingsPath = FindRepoFile("config/aim_radar_settings.json");
    CHECK(!offsetsPath.empty());
    CHECK(!settingsPath.empty());

    ara::ConfigLoader loader;
    ara::OffsetsConfig offsets;
    CHECK(loader.LoadOffsets(offsetsPath, offsets));
    CHECK(offsets.processName == "r5apex_dx12.exe");
    CHECK(offsets.examplePid == 20924);
    CHECK(offsets.primary.entityList.rva == 0x1E1E8C8ULL);
    CHECK(offsets.primary.entityList.offsets.size() == 1);
    CHECK(offsets.layout.entityStride == 8);
    CHECK(offsets.layout.maxSlots == 1024);
    CHECK(offsets.capture.maxRange > 0.0f);

    const ara::OffsetValidation validation = ara::EntityValidator::ValidateOffsets(offsets);
    CHECK(validation.ok);

    ara::AppSettings settings;
    CHECK(loader.LoadSettings(settingsPath, settings));
    CHECK(settings.aim.enabled);
    CHECK_NEAR(settings.aim.fovDegrees, 8.0, 1e-6);
    CHECK(settings.runtime.refreshHz == 30);
    CHECK(settings.retry.allowFallback);
    CHECK(ara::ValidateSettings(settings).ok);

    // JSON kaydet -> tekrar yukle -> ayni degerler.
    const std::string tempSettings = TempFilePath("settings.json");
    CHECK(loader.SaveSettings(tempSettings, settings));

    ara::ConfigLoader reloader;
    ara::AppSettings reloaded;
    CHECK(reloader.LoadSettings(tempSettings, reloaded));
    CHECK(reloaded.aim.enabled == settings.aim.enabled);
    CHECK_NEAR(reloaded.aim.fovDegrees, settings.aim.fovDegrees, 1e-5);
    CHECK_NEAR(reloaded.aim.smoothing, settings.aim.smoothing, 1e-5);
    CHECK(reloaded.radar.width == settings.radar.width);
    CHECK(reloaded.radar.glyphEnemy == settings.radar.glyphEnemy);
    CHECK(reloaded.runtime.logLevel == settings.runtime.logLevel);
    CHECK(reloaded.retry.maxAttempts == settings.retry.maxAttempts);
    CHECK_NEAR(reloaded.retry.backoffMultiplier, settings.retry.backoffMultiplier, 1e-9);

    // Offsets kaydet -> tekrar yukle.
    const std::string tempOffsets = TempFilePath("offsets.json");
    CHECK(loader.SaveOffsets(tempOffsets, offsets));
    ara::ConfigLoader offsetsReloader;
    ara::OffsetsConfig reloadedOffsets;
    CHECK(offsetsReloader.LoadOffsets(tempOffsets, reloadedOffsets));
    CHECK(reloadedOffsets.primary.localPlayer.rva == offsets.primary.localPlayer.rva);
    CHECK(reloadedOffsets.fallback.entityList.rva == offsets.fallback.entityList.rva);
    CHECK(reloadedOffsets.layout.fields.position == offsets.layout.fields.position);
    CHECK(reloadedOffsets.layout.bones.headBoneId == offsets.layout.bones.headBoneId);
    CHECK(reloadedOffsets.capture.maxReadBytes == offsets.capture.maxReadBytes);

    // Eksik dosya hatasi.
    ara::ConfigLoader missing;
    ara::AppSettings dummy;
    CHECK(!missing.LoadSettings(TempFilePath("yok_boyle_dosya.json"), dummy));
    CHECK(!missing.LastError().empty());

    std::error_code ec;
    std::filesystem::remove(tempSettings, ec);
    std::filesystem::remove(tempOffsets, ec);
}

// ---------------------------------------------------------------------------
// 10) Entity scanner (sahte bellek uzerinde)
// ---------------------------------------------------------------------------
struct ScannerFixture {
    MockMemoryReader reader;
    ara::OffsetsConfig offsets = ara::MakeDefaultOffsets();
    ara::ResolvedAddresses addresses;

    static constexpr uint64_t kLocalPlayer = 0x0000000000010000ULL;
    static constexpr uint64_t kViewAngles = 0x0000000000020000ULL;
    static constexpr uint64_t kEntityList = 0x0000000000030000ULL;
    static constexpr uint64_t kChunk = 0x0000000000040000ULL;
    static constexpr uint64_t kEntityA = 0x0000000000050000ULL;
    static constexpr uint64_t kEntityB = 0x0000000000060000ULL;

    ScannerFixture() {
        addresses.localPlayer = kLocalPlayer;
        addresses.entityList = kEntityList;
        addresses.viewAngles = kViewAngles;
        addresses.viewMatrix = 0;
        addresses.profileLabel = "test";

        const ara::EntityLayout& layout = offsets.layout;

        reader.PutVector3(kLocalPlayer + layout.fields.position, 0.0f, 0.0f, 0.0f);
        reader.Put<int32_t>(kLocalPlayer + layout.fields.team, 1);
        reader.Put<float>(kViewAngles + layout.viewPitchOffset, 0.0f);
        reader.Put<float>(kViewAngles + layout.viewYawOffset, 0.0f);

        // Chunk isaretcisi + iki entity isaretcisi.
        reader.Put<uint64_t>(kEntityList, kChunk);
        reader.Put<uint64_t>(kChunk, kEntityA);
        reader.Put<uint64_t>(kChunk + layout.entityStride, kEntityB);

        WriteEntity(kEntityA, 20.0f, 0.0f, 0.0f, 2, 100, 0);
        WriteEntity(kEntityB, 0.0f, 30.0f, 0.0f, 1, 80, 0);
    }

    void WriteEntity(uint64_t base, float x, float y, float z, int32_t team,
                     int32_t health, uint8_t lifeState) {
        const ara::EntityLayout& layout = offsets.layout;
        reader.PutVector3(base + layout.fields.position, x, y, z);
        reader.PutVector3(base + layout.fields.velocity, 1.0f, 0.0f, 0.0f);
        reader.Put<int32_t>(base + layout.fields.team, team);
        reader.Put<int32_t>(base + layout.fields.health, health);
        reader.Put<int32_t>(base + layout.fields.maxHealth, 100);
        reader.Put<uint8_t>(base + layout.fields.lifeState, lifeState);
    }
};

void TestEntityScanner() {
    std::printf("[10] Entity scanner\n");

    ScannerFixture fixture;
    ara::EntityScanner scanner(fixture.reader);

    ara::ScannerLimits limits;
    limits.maxEntities = 16;
    limits.maxSlots = 16;
    limits.maxDistance = 200.0f;

    ara::WorldSnapshot snapshot;
    std::string error;
    CHECK(scanner.Scan(fixture.addresses, fixture.offsets, limits, snapshot, error));
    CHECK(error.empty());
    CHECK(snapshot.count == 2);
    CHECK(snapshot.local.valid);
    CHECK_NEAR(snapshot.local.viewAngles.yaw, 0.0, 1e-6);
    CHECK(snapshot.entities[0].enemy);
    CHECK(!snapshot.entities[1].enemy);
    CHECK_NEAR(snapshot.entities[0].distance, 20.0, 0.1);
    CHECK(snapshot.frameId == 1);

    // Ikinci tarama kare numarasini arttirir.
    CHECK(scanner.Scan(fixture.addresses, fixture.offsets, limits, snapshot, error));
    CHECK(snapshot.frameId == 2);

    // Yinelenen isaretci: slot 1 da entity A'yi gosterirse tek kayit kalir.
    ScannerFixture duplicate;
    duplicate.reader.Put<uint64_t>(duplicate.kChunk + duplicate.offsets.layout.entityStride,
                                   duplicate.kEntityA);
    ara::EntityScanner duplicateScanner(duplicate.reader);
    CHECK(duplicateScanner.Scan(duplicate.addresses, duplicate.offsets, limits, snapshot, error));
    CHECK(snapshot.count == 1);
    CHECK(snapshot.rejected >= 1);

    // Gecersiz konum (NaN) -> okuma reddedilir, diger entity kalir.
    ScannerFixture nanEntity;
    nanEntity.reader.PutVector3(nanEntity.kEntityA +
                                    nanEntity.offsets.layout.fields.position,
                                std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f);
    ara::WorldSnapshot nanSnapshot;
    CHECK(ara::EntityScanner(nanEntity.reader)
              .Scan(nanEntity.addresses, nanEntity.offsets, limits, nanSnapshot, error));
    CHECK(nanSnapshot.count == 1);

    // Entity listesi bos -> hata.
    ScannerFixture emptyList;
    emptyList.reader.Put<uint64_t>(emptyList.kChunk, 0ULL);
    emptyList.reader.Put<uint64_t>(emptyList.kChunk + emptyList.offsets.layout.entityStride, 0ULL);
    ara::WorldSnapshot emptySnapshot;
    CHECK(!ara::EntityScanner(emptyList.reader)
               .Scan(emptyList.addresses, emptyList.offsets, limits, emptySnapshot, error));
    CHECK(!error.empty());

    // Local player yok -> hata.
    ScannerFixture noLocal;
    noLocal.addresses.localPlayer = 0;
    CHECK(!ara::EntityScanner(noLocal.reader)
               .Scan(noLocal.addresses, noLocal.offsets, limits, snapshot, error));

    // Kemik okuma: boneCache isaretcisi + kemik dizisi.
    ScannerFixture bones;
    const ara::EntityLayout& layout = bones.offsets.layout;
    const uint64_t boneArray = 0x0000000000070000ULL;
    bones.reader.Put<uint64_t>(bones.kEntityA + layout.fields.boneCache, boneArray);
    bones.reader.PutVector3(boneArray + layout.bones.headBoneId * layout.bones.boneStride,
                            20.0f, 0.0f, 1.8f);
    bones.reader.PutVector3(boneArray + layout.bones.chestBoneId * layout.bones.boneStride,
                            20.0f, 0.0f, 1.2f);
    ara::EntityScanner boneScanner(bones.reader);
    ara::Vector3 head;
    CHECK(boneScanner.ReadBonePosition(bones.kEntityA, ara::BoneTarget::Head, bones.offsets, head));
    CHECK_NEAR(head.z, 1.8, 1e-5);
    ara::Vector3 chest;
    CHECK(boneScanner.ReadBonePosition(bones.kEntityA, ara::BoneTarget::Chest, bones.offsets, chest));
    CHECK_NEAR(chest.z, 1.2, 1e-5);
    CHECK(!boneScanner.ReadBonePosition(0, ara::BoneTarget::Head, bones.offsets, head));

    // Adres cozumleme: modul tabani + zincir.
    MockMemoryReader moduleReader;
    moduleReader.Put<uint64_t>(0x10000000ULL + 0x1000, 0x0000000000090000ULL);
    moduleReader.Put<uint64_t>(0x10000000ULL + 0x2000, 0x00000000000A0000ULL);
    moduleReader.Put<uint64_t>(0x10000000ULL + 0x3000, 0x00000000000B0000ULL);

    ara::OffsetProfile profile;
    profile.label = "primary";
    profile.localPlayer = { "client.dll", 0x1000, { 0x0 } };
    profile.entityList = { "client.dll", 0x2000, { 0x0 } };
    profile.viewAngles = { "client.dll", 0x3000, {} };

    std::map<std::string, uint64_t> bases;
    bases["CLIENT.DLL"] = 0x10000000ULL; // buyuk harf farki tolere edilmeli
    ara::ResolvedAddresses resolved;
    CHECK(ara::ResolveAddresses(moduleReader, bases, profile, resolved, error));
    CHECK(resolved.localPlayer == 0x90000ULL);
    CHECK(resolved.entityList == 0xA0000ULL);
    CHECK(resolved.viewAngles == 0x10003000ULL);
    CHECK(resolved.viewMatrix == 0);

    bases.clear();
    CHECK(!ara::ResolveAddresses(moduleReader, bases, profile, resolved, error));
    CHECK(!error.empty());
}

// ---------------------------------------------------------------------------
// 11) Radar izdusumu ve cizimi
// ---------------------------------------------------------------------------
void TestRadarRendering() {
    std::printf("[11] Radar izdusumu ve cizimi\n");

    ara::WorldSnapshot snapshot;
    snapshot.local.address = 0x1000;
    snapshot.local.position = ara::Vector3(0, 0, 0);
    snapshot.local.eyePosition = ara::Vector3(0, 0, 1.7f);
    snapshot.local.viewAngles = ara::ViewAngles(0, 0);
    snapshot.local.team = 1;
    snapshot.local.valid = true;
    snapshot.frameId = 42;

    auto add = [&snapshot](uint32_t slot, float x, float y, int32_t team, bool alive) {
        ara::EntitySnapshot& entity = snapshot.entities[snapshot.count++];
        entity.slot = slot;
        entity.address = 0x2000 + slot;
        entity.position = ara::Vector3(x, y, 0);
        entity.team = team;
        entity.health = alive ? 100 : 0;
        entity.lifeState = alive ? 0 : 1;
        entity.alive = alive;
        entity.enemy = team != 1;
        entity.valid = true;
        entity.distance = std::sqrt(x * x + y * y);
    };
    add(1, 0.0f, 30.0f, 2, true);
    add(2, 20.0f, 0.0f, 2, true);
    add(3, 0.0f, -20.0f, 1, true);
    add(4, 0.0f, 10.0f, 2, false);

    ara::RadarSettings settings;
    settings.width = 61;
    settings.height = 31;
    settings.scale = 0.2f;
    settings.range = 250.0f;
    settings.showTeam = true;
    settings.showDead = false;

    ara::RadarProjection projection;
    ara::RadarFrame frame;
    std::string error;
    CHECK(projection.Project(snapshot, settings, frame, error));
    CHECK(error.empty());
    CHECK(frame.blips.size() == 3); // olu dusman haric
    CHECK(frame.enemyCount == 2);
    CHECK(frame.teamCount == 1);
    CHECK(frame.hasLocalPlayer);
    CHECK_NEAR(frame.centerX, 30.0, 1e-6);
    CHECK_NEAR(frame.centerY, 15.0, 1e-6);

    bool sawEnemyGlyph = false;
    bool sawTeamGlyph = false;
    for (const ara::RadarBlip& blip : frame.blips) {
        CHECK(ara::RadarProjection::IsInsideFrame(frame, blip.x, blip.y));
        CHECK(std::isfinite(blip.distance));
        if (blip.enemy) {
            sawEnemyGlyph = sawEnemyGlyph || blip.glyph == 'E';
        } else {
            sawTeamGlyph = sawTeamGlyph || blip.glyph == 'T';
        }
    }
    CHECK(sawEnemyGlyph);
    CHECK(sawTeamGlyph);

    // Takim gizli + olu goster.
    settings.showTeam = false;
    settings.showDead = true;
    CHECK(projection.Project(snapshot, settings, frame, error));
    CHECK(frame.blips.size() == 3);
    CHECK(frame.teamCount == 0);

    // Gecersiz ayarlar.
    settings.enabled = false;
    CHECK(!projection.Project(snapshot, settings, frame, error));
    settings = ara::RadarSettings();
    settings.height = 2; // alt sinirin altinda
    CHECK(!projection.Project(snapshot, settings, frame, error));
    settings = ara::RadarSettings();
    settings.scale = 0.0f;
    CHECK(!projection.Project(snapshot, settings, frame, error));

    // Cizim.
    settings = ara::RadarSettings();
    CHECK(projection.Project(snapshot, settings, frame, error));
    ara::RadarRenderer renderer;
    const std::string ascii = renderer.RenderAscii(frame);
    CHECK(ascii.find('@') != std::string::npos);
    CHECK(ascii.find('E') != std::string::npos);
    CHECK(ascii.find("menzil") != std::string::npos);

    std::vector<char> cells;
    int width = 0;
    int height = 0;
    CHECK(renderer.RenderToCanvas(frame, cells, width, height));
    CHECK(width == frame.width);
    CHECK(height == frame.height);
    CHECK(cells.size() == static_cast<size_t>(width) * static_cast<size_t>(height));

    // Cerceve sinirlari.
    CHECK(cells.front() == '+');
    CHECK(cells[static_cast<size_t>(width) - 1] == '+');
    CHECK(cells[cells.size() - 1] == '+');

    // Tuval disi boyut reddedilir.
    ara::RadarFrame huge = frame;
    huge.width = 1000;
    CHECK(!renderer.RenderToCanvas(huge, cells, width, height));

    // PPM cikisi.
    const std::string ppmPath = TempFilePath("radar.ppm");
    CHECK(renderer.SavePpm(ppmPath, frame));
    std::FILE* file = std::fopen(ppmPath.c_str(), "rb");
    CHECK(file != nullptr);
    if (file != nullptr) {
        char header[3] = {};
        CHECK(std::fread(header, 1, 2, file) == 2);
        CHECK(header[0] == 'P' && header[1] == '6');
        std::fclose(file);
    }
    std::error_code ec;
    std::filesystem::remove(ppmPath, ec);
}

// ---------------------------------------------------------------------------
// 12) Retry / fallback politikasi
// ---------------------------------------------------------------------------
void TestRetryPolicy() {
    std::printf("[12] Retry ve fallback\n");

    ara::RetryConfig config;
    config.baseDelayMs = 100;
    config.maxDelayMs = 1000;
    config.backoffMultiplier = 2.0;
    config.switchAfterConsecutiveFailures = 3;
    config.allowFallback = true;
    config.maxJitterMs = 0;
    config.seed = 1234;

    std::string error;
    CHECK(ara::RetryPolicy::ValidateConfig(config, error));

    ara::RetryPolicy policy(config);
    ara::RetryState state;
    ara::RetryPolicy::Reset(state);

    bool switched = false;
    std::string note;

    CHECK(policy.OnFailure(state, switched, note) == 100);
    CHECK(!switched);
    CHECK(policy.OnFailure(state, switched, note) == 200);
    CHECK(!switched);
    const uint32_t third = policy.OnFailure(state, switched, note);
    CHECK(switched);
    CHECK(state.mode == ara::OffsetMode::Fallback);
    CHECK(state.switchedCount == 1);
    CHECK(third >= 100 && third <= 1000 + 1);

    // Ustel geri cekilme tavani asmaz.
    for (int i = 0; i < 20; ++i) {
        const uint32_t delay = policy.OnFailure(state, switched, note);
        CHECK(delay <= 1000 + config.maxJitterMs);
    }

    policy.OnSuccess(state);
    CHECK(state.consecutiveFailures == 0);
    CHECK(state.mode == ara::OffsetMode::Fallback); // basari modu geri almaz
    CHECK(state.totalSuccesses == 1);

    // Deneme siniri.
    ara::RetryConfig limited = config;
    limited.maxAttempts = 2;
    limited.allowFallback = false;
    ara::RetryPolicy limitedPolicy(limited);
    ara::RetryState limitedState;
    CHECK(!limitedPolicy.Exhausted(limitedState));
    limitedPolicy.OnFailure(limitedState, switched, note);
    CHECK(!limitedPolicy.Exhausted(limitedState));
    limitedPolicy.OnFailure(limitedState, switched, note);
    CHECK(limitedPolicy.Exhausted(limitedState));

    // Sinirsiz deneme asla tukenmez.
    ara::RetryConfig unlimited = config;
    unlimited.maxAttempts = 0;
    ara::RetryPolicy unlimitedPolicy(unlimited);
    ara::RetryState unlimitedState;
    for (int i = 0; i < 100; ++i) {
        unlimitedPolicy.OnFailure(unlimitedState, switched, note);
    }
    CHECK(!unlimitedPolicy.Exhausted(unlimitedState));

    // Gecersiz yapilandirma.
    ara::RetryConfig bad = config;
    bad.baseDelayMs = 0;
    CHECK(!ara::RetryPolicy::ValidateConfig(bad, error));
    bad = config;
    bad.backoffMultiplier = 0.5;
    CHECK(!ara::RetryPolicy::ValidateConfig(bad, error));
    bad = config;
    bad.switchAfterConsecutiveFailures = 0;
    CHECK(!ara::RetryPolicy::ValidateConfig(bad, error));

    // Deterministik jitter: ayni tohum ayni dizi.
    ara::RetryConfig jittered = config;
    jittered.maxJitterMs = 50;
    jittered.seed = 777;
    ara::RetryPolicy first(jittered);
    ara::RetryPolicy second(jittered);
    ara::RetryState s1;
    ara::RetryState s2;
    for (int i = 0; i < 5; ++i) {
        bool switched1 = false;
        bool switched2 = false;
        const uint32_t d1 = first.OnFailure(s1, switched1, note);
        const uint32_t d2 = second.OnFailure(s2, switched2, note);
        CHECK(d1 == d2);
    }

    CHECK(std::strcmp(ara::ToString(ara::OffsetMode::Fallback), "fallback") == 0);
}

// ---------------------------------------------------------------------------
// 13) Loglayici
// ---------------------------------------------------------------------------
void TestFileLogger() {
    std::printf("[13] Loglayici\n");

    const std::string path = TempFilePath("logger.log");
    {
        ara::FileLogger logger;
        CHECK(logger.Open(path, false, ara::LogLevel::Info));
        CHECK(logger.IsOpen());
        logger.Log(ara::LogLevel::Debug, "test", "bu satir yazilmamali");
        logger.Log(ara::LogLevel::Info, "test", "merhaba dunya");
        logger.Logf(ara::LogLevel::Warn, "test", "deger=%d", 42);
        logger.Flush();
        CHECK(logger.WrittenLines() == 2);

        std::string tail;
        CHECK(logger.ReadTail(10, tail));
        CHECK(tail.find("merhaba dunya") != std::string::npos);
        CHECK(tail.find("deger=42") != std::string::npos);
        CHECK(tail.find("yazilmamali") == std::string::npos);

        // Zaman damgasi bicimi: "YYYY-MM-DD HH:MM:SS.mmm"
        CHECK(tail.size() > 25);
        CHECK(tail[0] == '[');
        CHECK(tail[5] == '-' && tail[8] == '-' && tail[11] == ' ');
        CHECK(tail[14] == ':' && tail[17] == ':');

        // Cok satirli mesaj tek satira indirilir.
        logger.Log(ara::LogLevel::Info, "test", "satir1\nsatir2");
        logger.Flush();
        CHECK(logger.ReadTail(1, tail));
        CHECK(tail.find("satir1 satir2") != std::string::npos);

        CHECK(logger.Clear());
        std::string emptyTail;
        CHECK(logger.ReadTail(5, emptyTail));
        CHECK(emptyTail.find("merhaba") == std::string::npos);
    }

    // Append modu: yeniden acildiginda eski kayit korunur.
    {
        ara::FileLogger logger;
        CHECK(logger.Open(path, true, ara::LogLevel::Trace));
        logger.Log(ara::LogLevel::Info, "test", "ek kayit");
        logger.Flush();
        std::string tail;
        CHECK(logger.ReadTail(10, tail));
        CHECK(tail.find("ek kayit") != std::string::npos);
    }

    ara::LogLevel parsedLevel = ara::LogLevel::Info;
    CHECK(ara::ParseLogLevel("WARN", parsedLevel));
    CHECK(parsedLevel == ara::LogLevel::Warn);
    CHECK(!ara::ParseLogLevel("gecersiz", parsedLevel));

    std::error_code ec;
    std::filesystem::remove(path, ec);
}

// ---------------------------------------------------------------------------
// 14) Runtime controller yasam dongusu + fallback gecisi
// ---------------------------------------------------------------------------
void TestRuntimeController() {
    std::printf("[14] Runtime controller\n");

    const std::string logPath = TempFilePath("controller.log");
    ara::FileLogger logger;
    CHECK(logger.Open(logPath, false, ara::LogLevel::Debug));

    ara::AppSettings settings;
    settings.runtime.refreshHz = 100;
    settings.runtime.radarLogEveryFrames = 5;
    settings.radar.enabled = false; // konsol cikisi testte gerekli degil
    settings.retry.baseDelayMs = 10;
    settings.retry.maxDelayMs = 20;
    settings.retry.maxJitterMs = 0;
    settings.retry.switchAfterConsecutiveFailures = 3;
    settings.retry.allowFallback = true;
    settings.runtime.safeShutdownTimeoutMs = 2000;

    ara::OffsetsConfig offsets = ara::MakeDefaultOffsets();

    std::atomic<int> scanCalls { 0 };
    auto scan = [&scanCalls](const ara::OffsetProfile&, ara::WorldSnapshot& snapshot,
                             std::string& error) -> bool {
        ++scanCalls;
        snapshot = ara::WorldSnapshot();
        snapshot.local.address = 0x1000;
        snapshot.local.position = ara::Vector3(0, 0, 0);
        snapshot.local.eyePosition = ara::Vector3(0, 0, 1.7f);
        snapshot.local.viewAngles = ara::ViewAngles(0, 0);
        snapshot.local.team = 1;
        snapshot.local.valid = true;
        snapshot.frameId = static_cast<uint64_t>(scanCalls.load());

        ara::EntitySnapshot& entity = snapshot.entities[0];
        entity.slot = 1;
        entity.address = 0x2000;
        entity.position = ara::Vector3(30, 1, 0);
        entity.team = 2;
        entity.health = 100;
        entity.maxHealth = 100;
        entity.lifeState = 0;
        entity.alive = true;
        entity.enemy = true;
        entity.valid = true;
        entity.distance = 30.0f;
        snapshot.count = 1;
        if (error.empty()) {
            error.clear();
        }
        return true;
    };

    std::atomic<int> aimOutputs { 0 };
    ara::RuntimeController controller(
        settings, offsets, logger, scan,
        [&aimOutputs](const ara::math::AimSolution& solution) {
            if (solution.valid) {
                ++aimOutputs;
            }
        });

    std::string error;
    CHECK(!controller.IsRunning());
    CHECK(controller.Start(error));
    CHECK(controller.IsRunning());

    // Karelerin islenmesini bekle.
    for (int i = 0; i < 50 && controller.Status().frames < 3; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    ara::ControllerStatus status = controller.Status();
    CHECK(status.frames >= 3);
    CHECK(status.entities == 1);
    CHECK(status.enemies == 1);
    CHECK(scanCalls.load() >= 3);
    CHECK(aimOutputs.load() > 0);

    // Canli ayar degisikligi.
    CHECK(controller.SetFov(12.5f));
    CHECK_NEAR(settings.aim.fovDegrees, 12.5, 1e-5);
    CHECK(!controller.SetFov(-1.0f));
    CHECK(controller.SetSmoothing(5.0f));
    CHECK(!controller.SetSmoothing(-2.0f));
    CHECK(controller.SetRadarScale(0.2f));
    CHECK(!controller.SetRadarScale(0.0f));

    // Duraklat / devam.
    controller.Pause();
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
    CHECK(controller.IsPaused());
    controller.Resume();
    CHECK(!controller.IsPaused());

    // Manuel offset modu.
    controller.ToggleOffsetMode();
    CHECK(controller.CurrentOffsetMode() == ara::OffsetMode::Fallback);
    controller.ToggleOffsetMode();
    CHECK(controller.CurrentOffsetMode() == ara::OffsetMode::Primary);

    // Log yardimcilari.
    CHECK(controller.LiveLog());
    controller.SetLiveLog(false);
    CHECK(!controller.LiveLog());
    controller.ClearLog();
    controller.SetLiveLog(true);

    controller.Stop();
    CHECK(!controller.IsRunning());
    CHECK(controller.Status().state == ara::ControllerState::Stopped);

    // Basarisiz tarama -> fallback gecisi.
    std::atomic<bool> fail { true };
    auto failingScan = [&fail](const ara::OffsetProfile&, ara::WorldSnapshot& snapshot,
                               std::string& error) -> bool {
        if (fail.load()) {
            error = "kasitli okuma hatasi";
            return false;
        }
        snapshot = ara::WorldSnapshot();
        snapshot.local.valid = true;
        snapshot.local.address = 0x1000;
        snapshot.local.position = ara::Vector3(0, 0, 0);
        snapshot.local.eyePosition = ara::Vector3(0, 0, 1.7f);
        snapshot.local.team = 1;
        snapshot.count = 0;
        return true;
    };

    ara::RuntimeController failingController(settings, offsets, logger, failingScan);
    CHECK(failingController.Start(error));
    for (int i = 0; i < 100 && failingController.RetrySnapshot().mode != ara::OffsetMode::Fallback;
         ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    CHECK(failingController.RetrySnapshot().mode == ara::OffsetMode::Fallback);
    CHECK(failingController.Status().failedFrames >= 3);
    CHECK(!failingController.Status().lastError.empty());
    failingController.SafeShutdown();
    CHECK(!failingController.IsRunning());

    // Gecersiz ayarla baslatma reddedilir.
    ara::AppSettings invalidSettings = settings;
    invalidSettings.aim.fovDegrees = 0.0f;
    ara::RuntimeController invalidController(invalidSettings, offsets, logger, scan);
    CHECK(!invalidController.Start(error));
    CHECK(!error.empty());

    // Guard: Start iki kez cagrilirsa ikinci reddedilir.
    ara::RuntimeController doubleStart(settings, offsets, logger, scan);
    CHECK(doubleStart.Start(error));
    CHECK(!doubleStart.Start(error));
    doubleStart.Stop();

    logger.Close();
    std::error_code ec;
    std::filesystem::remove(logPath, ec);
}

// ---------------------------------------------------------------------------
// 15) Surec tanitici (platform davranisi)
// ---------------------------------------------------------------------------
void TestProcessHandle() {
    std::printf("[15] Surec tanitici\n");

    ara::ProcessHandle process;
    CHECK(!process.IsOpen());
    CHECK(process.Pid() == 0);
    CHECK(process.NativeHandle() == nullptr);
    CHECK(!process.IsAlive());

    std::vector<ara::ProcessInfo> matches;
    const ara::ProcessOpenError result = process.OpenByName("kesinlikle_yok_boyle_surec.exe", matches);
    if (ara::ProcessHandle::IsPlatformSupported()) {
        CHECK(result == ara::ProcessOpenError::NotFound);
    } else {
        CHECK(result == ara::ProcessOpenError::UnsupportedPlatform);
    }

    bool is64 = false;
    CHECK(!process.IsTarget64Bit(is64));
    CHECK(!is64);

    process.Close();
    CHECK(!process.IsOpen());
    CHECK(std::strcmp(ara::ToString(ara::ProcessOpenError::AccessDenied),
                      "erisim reddedildi (yonetici olarak calistirin)") == 0);
}

} // namespace

int main() {
    std::printf("=== ApexRadarAim Suite testleri (x64, C++17) ===\n");
    std::printf("sizeof(void*)=%zu, sizeof(uintptr_t)=%zu\n", sizeof(void*),
                sizeof(uintptr_t));

    TestVectorMath();
    TestAngleMath();
    TestAimSolver();
    TestRadarMath();
    TestJsonParser();
    TestPointerChain();
    TestMemoryReaderHelpers();
    TestValidation();
    TestConfigRoundTrip();
    TestEntityScanner();
    TestRadarRendering();
    TestRetryPolicy();
    TestFileLogger();
    TestRuntimeController();
    TestProcessHandle();

    std::printf("--------------------------------------------------------------\n");
    if (g_failures == 0) {
        std::printf("BASARILI: %d kontrol gecti.\n", g_checks);
        return 0;
    }
    std::printf("BASARISIZ: %d/%d kontrol basarisiz.\n", g_failures, g_checks);
    return 1;
}
