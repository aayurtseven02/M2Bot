// ApexRadarAim Suite - 2B radar donusumu
// ---------------------------------------------------------------------------
// Oyuncunun konumu ve Yaw acisina gore cevre varliklarinin radar duzlemindeki
// goreli konumunu, mesafesini ve yonunu hesaplar. Cikti, ekran koordinatidir
// (X saga, Y asagi buyur).
// ---------------------------------------------------------------------------
#pragma once

#include "math/vector3.h"

namespace ara {
namespace math {

// Radar tuvali ve olcek bilgisi. `range` dunya birimi (metre), `scale`
// dunya birimi -> piksel carpanidir. `scale`, `range` ve tuval boyutu
// tutarli olmalidir; aksi halde noktalar kirpilir.
struct RadarInput {
    Vector3 localPosition;
    float localYawDegrees = 0.0f;
    float range = 250.0f;
    float scale = 0.2f;
    float centerX = 0.0f;
    float centerY = 0.0f;
    bool clampToRange = true;
    bool rotateWithPlayer = true;
};

// Tek bir varligin radar uzerindeki izdusumu.
struct RadarPoint {
    float x = 0.0f;
    float y = 0.0f;
    float distance = 0.0f;       // dunya birimi
    float bearingDegrees = 0.0f; // oyuncunun onune gore (-180, 180]
    bool behind = false;         // oyuncunun arkasinda mi
    bool clamped = false;        // range sinirina kirpildi mi
    bool valid = false;
};

// Dunya noktasini radar duzlemine tasir. Gecersiz girdide false doner.
bool WorldToRadar(const RadarInput& input, const Vector3& world, RadarPoint& out);

// Iki nokta arasindaki kerteriz (bearing) acisi; oyuncunun baktigi yon 0.
float BearingDegrees(float localYawDegrees, const Vector3& from, const Vector3& to);

// Aciyi 8 yonlu pusula etiketine cevirir (N, NE, E ...).
const char* CompassLabel(float bearingDegrees);

// Radar ciziminde kullanilacak mesafe olcegini guvenli araliga ceker.
float SanitizeScale(float scale);

} // namespace math
} // namespace ara
