#include "math/aim_solver.h"
#include "math/angle_math.h"

#include <algorithm>
#include <cmath>

namespace ara {
namespace math {

const char* ToString(AimRejectReason reason) {
    switch (reason) {
        case AimRejectReason::None: return "yok";
        case AimRejectReason::Disabled: return "aim devre disi";
        case AimRejectReason::InvalidInput: return "gecersiz girdi (NaN/Inf)";
        case AimRejectReason::InvalidParameters: return "gecersiz parametre";
        case AimRejectReason::TargetTooClose: return "hedef cok yakin";
        case AimRejectReason::TargetTooFar: return "hedef menzil disi";
        case AimRejectReason::OutsideFov: return "hedef FOV disinda";
        case AimRejectReason::InvalidAngles: return "gecersiz bakis acisi";
        case AimRejectReason::NoTarget: return "hedef yok";
        case AimRejectReason::Count: break;
    }
    return "bilinmeyen";
}

bool AimSolver::ValidateParams(const AimParams& params) {
    if (!std::isfinite(params.fovDegrees) || params.fovDegrees <= 0.0f ||
        params.fovDegrees > 180.0f) {
        return false;
    }
    if (!std::isfinite(params.smoothing) || params.smoothing < 0.0f ||
        params.smoothing > 100.0f) {
        return false;
    }
    if (!std::isfinite(params.maxDistance) || params.maxDistance <= 0.0f ||
        params.maxDistance > 100000.0f) {
        return false;
    }
    if (!std::isfinite(params.minDistance) || params.minDistance < 0.0f ||
        params.minDistance >= params.maxDistance) {
        return false;
    }
    if (!std::isfinite(params.maxStepDegrees) || params.maxStepDegrees <= 0.0f ||
        params.maxStepDegrees > 180.0f) {
        return false;
    }
    return true;
}

Vector3 AimSolver::PredictPosition(const Vector3& position,
                                   const Vector3& velocity,
                                   float seconds) {
    if (!position.IsFinite() || !velocity.IsFinite() || !std::isfinite(seconds)) {
        return position;
    }
    // 250 ms'den uzun tahminler pratikte guvenilir degildir.
    const float clamped = std::max(0.0f, std::min(0.25f, seconds));
    Vector3 predicted(position.x + velocity.x * clamped,
                      position.y + velocity.y * clamped,
                      position.z + velocity.z * clamped);
    if (!predicted.IsFinite()) {
        return position;
    }
    return predicted;
}

AimSolution AimSolver::Solve(const Vector3& eye,
                             const ViewAngles& currentAngles,
                             const Vector3& targetPosition,
                             const AimParams& params) const {
    AimSolution solution;

    if (!params.enabled) {
        solution.reason = AimRejectReason::Disabled;
        return solution;
    }
    if (!ValidateParams(params)) {
        solution.reason = AimRejectReason::InvalidParameters;
        return solution;
    }
    if (!eye.IsFinite() || !targetPosition.IsFinite() || !currentAngles.IsFinite()) {
        solution.reason = AimRejectReason::InvalidInput;
        return solution;
    }
    if (!IsValidAngles(currentAngles)) {
        solution.reason = AimRejectReason::InvalidAngles;
        return solution;
    }

    float distance = 0.0f;
    if (!TryDistance(eye, targetPosition, distance)) {
        solution.reason = AimRejectReason::InvalidInput;
        return solution;
    }
    solution.distance = distance;

    if (distance < params.minDistance) {
        solution.reason = AimRejectReason::TargetTooClose;
        return solution;
    }
    if (distance > params.maxDistance) {
        solution.reason = AimRejectReason::TargetTooFar;
        return solution;
    }

    ViewAngles desired;
    if (!ComputeAnglesToTarget(eye, targetPosition, desired)) {
        solution.reason = AimRejectReason::InvalidInput;
        return solution;
    }
    if (params.invertPitch) {
        desired.pitch = ClampPitch(-desired.pitch);
    }

    const float fovDelta = AngularDistanceDegrees(currentAngles, desired);
    solution.fovDeltaDegrees = fovDelta;
    if (!AnglesWithinFov(currentAngles, desired, params.fovDegrees)) {
        solution.reason = AimRejectReason::OutsideFov;
        return solution;
    }

    ViewAngles step = AngleDelta(desired, currentAngles);
    step.yaw *= SmoothingAlpha(params.smoothing);
    step.pitch *= SmoothingAlpha(params.smoothing);

    if (!params.clampPitch) {
        // Ozellikle test/diagnostik icin pitch sinirlamasi kapatilabilir.
        step.pitch = std::isfinite(step.pitch) ? step.pitch : 0.0f;
    }
    step = ClampStep(step, params.maxStepDegrees);

    ViewAngles resolved = currentAngles;
    resolved.yaw = NormalizeDegrees180(resolved.yaw + step.yaw);
    resolved.pitch = params.clampPitch ? ClampPitch(resolved.pitch + step.pitch)
                                       : (resolved.pitch + step.pitch);

    if (!step.IsFinite() || !resolved.IsFinite()) {
        solution.reason = AimRejectReason::InvalidInput;
        return solution;
    }

    solution.valid = true;
    solution.reason = AimRejectReason::None;
    solution.targetAngles = desired;
    solution.step = step;
    solution.resolved = resolved;
    return solution;
}

} // namespace math
} // namespace ara
