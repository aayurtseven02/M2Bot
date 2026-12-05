#include "math/radar_math.h"
#include "math/angle_math.h"

#include <cmath>

namespace ara {
namespace math {
namespace {

constexpr float kMaxScale = 100.0f;
constexpr float kMinRange = 0.5f;

bool IsUsableInput(const RadarInput& input) {
    if (!input.localPosition.IsFinite() || !std::isfinite(input.localYawDegrees)) {
        return false;
    }
    if (!std::isfinite(input.range) || input.range < kMinRange) {
        return false;
    }
    if (!std::isfinite(input.scale) || input.scale <= 0.0f) {
        return false;
    }
    if (!std::isfinite(input.centerX) || !std::isfinite(input.centerY)) {
        return false;
    }
    return true;
}

} // namespace

float SanitizeScale(float scale) {
    if (!std::isfinite(scale) || scale <= 0.0f) {
        return 0.1f;
    }
    return (scale > kMaxScale) ? kMaxScale : scale;
}

float BearingDegrees(float localYawDegrees, const Vector3& from, const Vector3& to) {
    if (!from.IsFinite() || !to.IsFinite() || !std::isfinite(localYawDegrees)) {
        return 0.0f;
    }
    const float dx = to.x - from.x;
    const float dy = to.y - from.y;
    if (std::fabs(dx) < 1.0e-5f && std::fabs(dy) < 1.0e-5f) {
        return 0.0f;
    }

    // Kerteriz ekran-gorelidir: 0 ileri, +90 sag, -90 sol.
    // Oyuncunun ileri ekseni (cos, sin), sag ekseni (sin, -cos) oldugundan
    // bearing = atan2(sag_bilesen, ileri_bilesen) seklinde hesaplanir.
    const float yawRad = localYawDegrees * kDegToRad;
    const float forward = dx * std::cos(yawRad) + dy * std::sin(yawRad);
    const float right = dx * std::sin(yawRad) - dy * std::cos(yawRad);
    if (std::fabs(forward) < 1.0e-5f && std::fabs(right) < 1.0e-5f) {
        return 0.0f;
    }
    const float bearing = std::atan2(right, forward) * kRadToDeg;
    return NormalizeDegrees180(bearing);
}

bool WorldToRadar(const RadarInput& input, const Vector3& world, RadarPoint& out) {
    RadarPoint result;
    if (!IsUsableInput(input) || !world.IsFinite()) {
        out = result;
        return false;
    }

    float dx = world.x - input.localPosition.x;
    float dy = world.y - input.localPosition.y;
    if (!std::isfinite(dx) || !std::isfinite(dy)) {
        out = result;
        return false;
    }

    // Oyuncunun baktigi yon referans alinir: ileri ekseni (cos, sin),
    // sag ekseni ise (sin, -cos) olur (Z yukari, sol el koordinat sistemi).
    const float yawRad = input.localYawDegrees * kDegToRad;
    const float cosYaw = std::cos(yawRad);
    const float sinYaw = std::sin(yawRad);

    float forward = dx * cosYaw + dy * sinYaw;
    float right = dx * sinYaw - dy * cosYaw;

    if (!input.rotateWithPlayer) {
        // Dunya eksenine sabit radar: ileri = +Y, sag = +X.
        forward = dy;
        right = dx;
    }

    if (!std::isfinite(forward) || !std::isfinite(right)) {
        out = result;
        return false;
    }

    const float distance = std::sqrt(dx * dx + dy * dy);
    if (!std::isfinite(distance)) {
        out = result;
        return false;
    }

    bool clamped = false;
    if (input.clampToRange && distance > input.range) {
        const float safeDistance = (distance <= 0.0f) ? 1.0f : distance;
        const float ratio = input.range / safeDistance;
        forward *= ratio;
        right *= ratio;
        clamped = true;
    }

    const float scale = SanitizeScale(input.scale);
    result.x = input.centerX + right * scale;
    result.y = input.centerY - forward * scale;
    result.distance = distance;
    result.bearingDegrees = BearingDegrees(input.localYawDegrees, input.localPosition, world);
    result.behind = forward < 0.0f;
    result.clamped = clamped;

    if (!std::isfinite(result.x) || !std::isfinite(result.y) ||
        !std::isfinite(result.bearingDegrees)) {
        out = RadarPoint();
        return false;
    }

    result.valid = true;
    out = result;
    return true;
}

const char* CompassLabel(float bearingDegrees) {
    if (!std::isfinite(bearingDegrees)) {
        return "?";
    }
    const float bearing = NormalizeDegrees360(bearingDegrees);
    // 22.5 derecelik dilimler: N, NE, E, SE, S, SW, W, NW
    static const char* kLabels[8] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
    const int index = static_cast<int>((bearing + 22.5f) / 45.0f) % 8;
    return kLabels[(index < 0) ? 0 : index];
}

} // namespace math
} // namespace ara
