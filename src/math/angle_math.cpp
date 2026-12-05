#include "math/angle_math.h"

#include <algorithm>
#include <cmath>

namespace ara {
namespace math {
namespace {

bool IsFiniteFloat(float v) {
    return std::isfinite(v);
}

} // namespace

float NormalizeDegrees180(float degrees) {
    if (!IsFiniteFloat(degrees)) {
        return 0.0f;
    }
    // fmod negatif degerlerde isaret korur; bu yuzden +360 ile duzeltilir.
    float wrapped = std::fmod(degrees + 180.0f, 360.0f);
    if (wrapped < 0.0f) {
        wrapped += 360.0f;
    }
    return wrapped - 180.0f;
}

float NormalizeDegrees360(float degrees) {
    if (!IsFiniteFloat(degrees)) {
        return 0.0f;
    }
    float wrapped = std::fmod(degrees, 360.0f);
    if (wrapped < 0.0f) {
        wrapped += 360.0f;
    }
    // -0.0 üretmemek icin.
    return (wrapped == 0.0f) ? 0.0f : wrapped;
}

float ClampPitch(float pitch) {
    if (!IsFiniteFloat(pitch)) {
        return 0.0f;
    }
    return std::max(-kPitchLimit, std::min(kPitchLimit, pitch));
}

ViewAngles ClampAngles(const ViewAngles& angles) {
    ViewAngles result;
    result.pitch = ClampPitch(angles.pitch);
    result.yaw = NormalizeDegrees180(angles.yaw);
    return result;
}

float AngleDeltaDegrees(float targetDegrees, float currentDegrees) {
    if (!IsFiniteFloat(targetDegrees) || !IsFiniteFloat(currentDegrees)) {
        return 0.0f;
    }
    return NormalizeDegrees180(targetDegrees - currentDegrees);
}

ViewAngles AngleDelta(const ViewAngles& target, const ViewAngles& current) {
    ViewAngles delta;
    delta.pitch = AngleDeltaDegrees(target.pitch, current.pitch);
    delta.yaw = AngleDeltaDegrees(target.yaw, current.yaw);
    return delta;
}

float AngularDistanceDegrees(const ViewAngles& a, const ViewAngles& b) {
    if (!a.IsFinite() || !b.IsFinite()) {
        return 0.0f;
    }
    const float dPitch = AngleDeltaDegrees(a.pitch, b.pitch);
    const float dYaw = AngleDeltaDegrees(a.yaw, b.yaw);
    const float distance = std::sqrt(dPitch * dPitch + dYaw * dYaw);
    return IsFiniteFloat(distance) ? distance : 0.0f;
}

bool ComputeAnglesToTarget(const Vector3& eye, const Vector3& target, ViewAngles& out) {
    if (!eye.IsFinite() || !target.IsFinite()) {
        return false;
    }

    const float dx = target.x - eye.x;
    const float dy = target.y - eye.y;
    const float dz = target.z - eye.z;

    const float horizontal = std::sqrt(dx * dx + dy * dy);
    if (!IsFiniteFloat(horizontal)) {
        return false;
    }

    // Ayni nokta: aci tanimsiz, sifira bolme riski var.
    constexpr float kMinHorizontal = 1.0e-4f;
    constexpr float kMinVertical = 1.0e-4f;
    if (horizontal < kMinHorizontal && std::fabs(dz) < kMinVertical) {
        return false;
    }

    ViewAngles result;
    result.yaw = NormalizeDegrees180(std::atan2(dy, dx) * kRadToDeg);
    result.pitch = ClampPitch(std::atan2(dz, horizontal) * kRadToDeg);

    if (!result.IsFinite()) {
        return false;
    }

    out = result;
    return true;
}

bool AnglesWithinFov(const ViewAngles& current, const ViewAngles& target, float fovDegrees) {
    if (!current.IsFinite() || !target.IsFinite()) {
        return false;
    }
    if (!IsFiniteFloat(fovDegrees) || fovDegrees <= 0.0f || fovDegrees > 180.0f) {
        return false;
    }
    const float distance = AngularDistanceDegrees(current, target);
    return distance <= fovDegrees;
}

float SmoothingAlpha(float smoothing) {
    if (!IsFiniteFloat(smoothing) || smoothing <= 0.0f) {
        return 1.0f;
    }
    // smoothing = 0 -> aninda, buyuk degerler -> yavas.
    const float alpha = 1.0f / (1.0f + smoothing);
    return std::max(0.01f, std::min(1.0f, alpha));
}

float SmoothAngleStep(float currentDegrees, float targetDegrees, float smoothing) {
    if (!IsFiniteFloat(currentDegrees) || !IsFiniteFloat(targetDegrees)) {
        return 0.0f;
    }
    const float delta = AngleDeltaDegrees(targetDegrees, currentDegrees);
    const float step = delta * SmoothingAlpha(smoothing);
    if (!IsFiniteFloat(step)) {
        return 0.0f;
    }
    // Sayisal yuvarlama nedeniyle hedefi asmayi engelle.
    if (std::fabs(step) > std::fabs(delta)) {
        return delta;
    }
    return step;
}

ViewAngles SmoothTowards(const ViewAngles& current, const ViewAngles& target, float smoothing) {
    ViewAngles result = ClampAngles(current);
    if (!current.IsFinite() || !target.IsFinite()) {
        return result;
    }

    const ViewAngles clampedTarget = ClampAngles(target);
    const float stepYaw = SmoothAngleStep(result.yaw, clampedTarget.yaw, smoothing);
    const float stepPitch = SmoothAngleStep(result.pitch, clampedTarget.pitch, smoothing);

    result.yaw = NormalizeDegrees180(result.yaw + stepYaw);
    result.pitch = ClampPitch(result.pitch + stepPitch);
    return result;
}

ViewAngles ClampStep(const ViewAngles& step, float maxStepDegrees) {
    ViewAngles result;
    if (!step.IsFinite() || !IsFiniteFloat(maxStepDegrees) || maxStepDegrees <= 0.0f) {
        return result;
    }

    const float yaw = NormalizeDegrees180(step.yaw);
    const float pitch = ClampPitch(step.pitch);
    const float magnitude = std::sqrt(yaw * yaw + pitch * pitch);
    if (magnitude <= maxStepDegrees || magnitude <= 0.0f) {
        result.yaw = yaw;
        result.pitch = pitch;
        return result;
    }

    const float scale = maxStepDegrees / magnitude;
    result.yaw = NormalizeDegrees180(yaw * scale);
    result.pitch = ClampPitch(pitch * scale);
    return result;
}

bool IsValidAngles(const ViewAngles& angles) {
    if (!angles.IsFinite()) {
        return false;
    }
    return std::fabs(angles.pitch) <= kPitchLimit + 0.01f;
}

} // namespace math
} // namespace ara
