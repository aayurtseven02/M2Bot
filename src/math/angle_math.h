// ApexRadarAim Suite - Aci matematigi
// ---------------------------------------------------------------------------
// 3B dunya uzayindan Yaw/Pitch uretimi, aci normalizasyonu, FOV filtresi ve
// yumusatma (smoothing) yardimcilari. Tum fonksiyonlar NaN/Inf girdilere
// karsi savunmalidir ve sifira bolme yapmaz.
// ---------------------------------------------------------------------------
#pragma once

#include "math/vector3.h"

#include <cstddef>

namespace ara {
namespace math {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;
constexpr float kRadToDeg = 57.295779513082320876f;
constexpr float kDegToRad = 0.017453292519943295f;

// Apex'te pitch bu sinirin disina tasarsa kamera ters doner.
constexpr float kPitchLimit = 89.0f;

// Dereceyi (-180, 180] araligina indirger.
float NormalizeDegrees180(float degrees);

// Dereceyi [0, 360) araligina indirger.
float NormalizeDegrees360(float degrees);

// Pitch'i guvenli sinirlara ceker; NaN girdide 0 dondurur.
float ClampPitch(float pitch);

// Acilari gecerli araliga getirir (yaw normalize, pitch clamp).
ViewAngles ClampAngles(const ViewAngles& angles);

// Hedef ile mevcut aci arasindaki en kisa isaretli fark (-180, 180].
float AngleDeltaDegrees(float targetDegrees, float currentDegrees);

// Iki bakis acisi arasindaki isaretli fark (pitch ve yaw).
ViewAngles AngleDelta(const ViewAngles& target, const ViewAngles& current);

// Iki bakis acisi arasindaki toplam acisal uzaklik (derece).
// Tam daire kapsama yakinligi icin kosinus yerine bilesen tabanli
// hesaplama kullanilir.
float AngularDistanceDegrees(const ViewAngles& a, const ViewAngles& b);

// Kamera/goz konumundan hedef noktasina Yaw ve Pitch hesaplar.
// Ayni nokta veya gecersiz girdi durumunda false doner ve `out` degismez.
bool ComputeAnglesToTarget(const Vector3& eye, const Vector3& target, ViewAngles& out);

// Hedef aci, mevcut bakis acisinin FOV konisi icinde mi?
bool AnglesWithinFov(const ViewAngles& current, const ViewAngles& target, float fovDegrees);

// Tek eksende yumusatilmis adim: `smoothing` buyudukce hareket yavaslar.
// Donen deger hedefe asla asmaz (overshoot yok).
float SmoothAngleStep(float currentDegrees, float targetDegrees, float smoothing);

// Iki bakis acisi arasinda yumusatilmis tek karelik adim.
ViewAngles SmoothTowards(const ViewAngles& current, const ViewAngles& target, float smoothing);

// Adimi `maxStepDegrees` ile sinirlar (buyuk sicramalari engeller).
ViewAngles ClampStep(const ViewAngles& step, float maxStepDegrees);

// Bakis acisinin gecerli olup olmadigini denetler (finite + pitch siniri).
bool IsValidAngles(const ViewAngles& angles);

// Yumusatma katsayisini [0,1] araligina indirger.
float SmoothingAlpha(float smoothing);

} // namespace math
} // namespace ara
