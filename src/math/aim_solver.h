// ApexRadarAim Suite - Nisan alma (aim) cozucusu
// ---------------------------------------------------------------------------
// Kamera/goz konumu ile hedef noktasi arasindaki aciyi hesaplar, FOV
// filtresinden gecirir ve yumusatilmis tek karelik donus adimini uretir.
// Hicbir asama bellek okumasi yapmaz; tamamen deterministiktir ve birim
// testleriyle dogrulanabilir.
// ---------------------------------------------------------------------------
#pragma once

#include "math/vector3.h"

#include <cstdint>

namespace ara {
namespace math {

enum class AimRejectReason : uint32_t {
    None = 0,
    Disabled,
    InvalidInput,
    InvalidParameters,
    TargetTooClose,
    TargetTooFar,
    OutsideFov,
    InvalidAngles,
    NoTarget,
    Count
};

const char* ToString(AimRejectReason reason);

struct AimParams {
    bool enabled = true;
    float fovDegrees = 8.0f;      // hedef arama konisi
    float smoothing = 3.0f;       // 0 = aninda kilit
    float maxDistance = 250.0f;   // metre
    float minDistance = 1.0f;     // bundan yakin hedefler yok sayilir
    float maxStepDegrees = 25.0f; // tek karede izin verilen aci sicramasi
    bool invertPitch = false;     // bazi oyun surumlerinde isaret ters
    bool clampPitch = true;
};

struct AimSolution {
    bool valid = false;
    AimRejectReason reason = AimRejectReason::None;
    ViewAngles targetAngles;  // hedefe tam kilit icin gereken aci
    ViewAngles step;          // bu kare uygulanacak aci farki
    ViewAngles resolved;      // mevcut + step (uygulanmis hali)
    float fovDeltaDegrees = 0.0f;
    float distance = 0.0f;

    const char* ReasonText() const { return ToString(reason); }
};

class AimSolver {
public:
    AimSolution Solve(const Vector3& eye,
                      const ViewAngles& currentAngles,
                      const Vector3& targetPosition,
                      const AimParams& params) const;

    // Hareketli hedefler icin dogrusal konum tahmini. `seconds` sinirlidir
    // ve gecersiz girdi oldugu gibi dondurulur.
    static Vector3 PredictPosition(const Vector3& position,
                                   const Vector3& velocity,
                                   float seconds);

    static bool ValidateParams(const AimParams& params);
};

} // namespace math
} // namespace ara
