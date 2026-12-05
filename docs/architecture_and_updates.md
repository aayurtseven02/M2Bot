# ApexRadarAim Suite — Mimari ve Güncelleme Kılavuzu

> **Kapsam:** Bu belge, `r5apex_dx12.exe` hedefli **x64 (Win32 API, C++17)** harici
> bellek okuma, canlı doğrulama, radar izdüşümü ve nişan açısı hesaplama
> çerçevesinin mimarisini, konfigürasyon şemasını ve **oyun güncellemesi sonrası
> hangi değerlerin yeniden kalibre edilmesi gerektiğini** açıklar.
>
> **Önemli:** Depodaki tüm RVA/ofset değerleri **örnektir**. Hiçbir canlı sunucuya
> ait sabit adres koda gömülü değildir; her şey `config/*.json` üzerinden gelir.
> Oyun güncellemesinden sonra bu değerler doğrulanmadan paket çalışmaz.

---

## 1. Genel Bakış

Suite dört bağımsız katmandan oluşur:

| Katman | Sorumluluk | Platform bağımlılığı |
|---|---|---|
| **Bellek** (`src/memory/`) | Süreç açma, modül tabanı, pointer zinciri, sınır kontrollü okuma | Windows API (izole edilmiş) |
| **Tarama** (`src/scanner/`) | Entity listesi okuma, canlı doğrulama, retry/fallback | Taşınabilir (arayüz üzerinden) |
| **Matematik** (`src/math/`) | Yaw/Pitch, normalizasyon, FOV, smoothing, radar dönüşümü | Tamamen taşınabilir |
| **Sunum** (`src/radar/`, `src/logging/`, `src/controls/`) | Radar çizimi, log, yaşam döngüsü, ayar yönetimi | Tamamen taşınabilir |

Taşınabilirlik bilinçli bir tasarım kararıdır: `IMemoryReader` arayüzü sayesinde
tüm tarama/radar/aim hattı, gerçek süreç olmadan `MockMemoryReader` ile test
edilebilir. Windows'a özel kod yalnızca `#ifdef _WIN32` bloklarında yaşar.

---

## 2. Dizin Yapısı

```
.
├── CMakeLists.txt                     # x64 zorunlu, C++17, testler dahil
├── scripts/
│   └── build_x64.bat                  # vswhere + vcvars64 + CMake + CTest
├── config/
│   ├── offsets_config.json            # RVA / alan ofsetleri / yakalama limitleri
│   └── aim_radar_settings.json        # aim, radar, runtime, retry ayarları
├── src/
│   ├── main.cpp                       # konsol uygulaması + dry-run hattı
│   ├── config/
│   │   ├── offsets.h                  # OffsetChain, OffsetProfile, EntityLayout
│   │   ├── settings.h                 # Aim/Radar/Runtime/Retry ayarları
│   │   └── config_loader.{h,cpp}      # gömülü JSON ayrıştırıcı + yükleyici/kaydedici
│   ├── memory/
│   │   ├── process_handle.{h,cpp}     # RAII süreç tanıtıcısı (x64 doğrulaması)
│   │   ├── module_resolver.{h,cpp}    # Toolhelp32 + PSAPI, PE parmak izi
│   │   ├── memory_reader.{h,cpp}      # VirtualQueryEx + ReadProcessMemory
│   │   └── pointer_chain.{h,cpp}      # zincir ayrıştırma/çözümleme
│   ├── scanner/
│   │   ├── entity_scanner.{h,cpp}     # yerel oyuncu + entity listesi + kemik
│   │   ├── validator.{h,cpp}          # canlı doğrulama, offset doğrulaması
│   │   └── retry_policy.{h,cpp}       # exponential backoff + fallback geçişi
│   ├── math/
│   │   ├── vector3.h                  # Vector3/Vector2/ViewAngles/Matrix4x4
│   │   ├── angle_math.{h,cpp}         # yaw/pitch, normalize, FOV, smoothing
│   │   ├── radar_math.{h,cpp}         # dünya → radar düzlemi
│   │   └── aim_solver.{h,cpp}         # nişan çözümü, konum tahmini
│   ├── radar/
│   │   ├── radar_projection.{h,cpp}   # WorldSnapshot → RadarFrame
│   │   └── radar_renderer.{h,cpp}     # ASCII tuval + PPM dışa aktarım
│   ├── logging/
│   │   └── file_logger.{h,cpp}        # GetLocalTime, fopen_s, snprintf, fflush
│   └── controls/
│       └── runtime_controller.{h,cpp} # Start/Stop/Pause/ScanNow/Fallback/ayar/log
├── tests/
│   └── math_and_bounds_tests.cpp      # 15 başlık, 430+ kontrol
└── docs/
    └── architecture_and_updates.md    # bu belge
```

---

## 3. Uçtan Uca Akış

```
Hedef Süreç (r5apex_dx12.exe / PID 20924)
        │  OpenProcess(QUERY_LIMITED_INFORMATION | VM_READ)
        ▼
ProcessHandle ──► IsWow64Process2 / IsWow64Process ──► x64 değilse RED
        │
        ▼
ModuleResolver ──► Toolhelp32 (yedek: EnumProcessModulesEx)
        │           client.dll taban + boyut + PE TimeDateStamp
        ▼
ResolveAddresses ──► OffsetChain: modül tabanı + RVA + deref adımları
        │            (her adımda null / taşma / okuma kontrolü)
        ▼
EntityScanner ──► local player (pos, eye, team) + viewAngles
        │         └► entity listesi (chunk modeli) + kemik matrisi
        ▼
EntityValidator ──► null / aralık / NaN / takım / sağlık / lifeState / mesafe
        │
        ├── GEÇERLİ ──► WorldSnapshot
        │                  │
        │                  ├─► AimSolver ──► ViewAngles adımı (FOV + smoothing)
        │                  └─► RadarProjection ──► RadarFrame ──► RadarRenderer
        │                                                        (ASCII / PPM)
        │                  ▼
        │               RuntimeController ──► log + durum + UI
        │
        └── GEÇERSİZ ──► RetryPolicy
                           ├─ üstel geri çekilme + jitter
                           ├─ N ardışık hatada Primary → Fallback
                           ├─ başarıda sayaç sıfırlama (mod yapışkan)
                           └─ maxAttempts aşılırsa Faulted + Paused
```

---

## 4. Katman Sorumlulukları

### 4.1 `process_handle`
- `OpenByName` / `OpenByPid`; `PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ`.
- PID 0 ve 4 (System) reddedilir.
- `IsTarget64Bit`: önce `IsWow64Process2` (Win10+), yoksa `IsWow64Process`.
  64-bit olmayan hedef `ProcessOpenError::Not64Bit` ile reddedilir.
- RAII: yıkıcıda `CloseHandle`. `NativeHandle()` opak `void*` döndürür, böylece
  başlık `<windows.h>` içermez.

### 4.2 `module_resolver`
- `TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32` ile modül listesi; başarısızsa
  `EnumProcessModulesEx(LIST_MODULES_ALL)`.
- `ResolveRva`: modül boyutu ve adres taşması kontrolü (`base + rva`).
- `ObtainFingerprint`: `IMAGE_DOS_HEADER` → `e_lfanew ≤ 0x1000` → `IMAGE_NT_HEADERS64`
  imza kontrolü → `TimeDateStamp` + `SizeOfImage`. Bu değerler güncelleme
  tespitinde `buildTag` ile birlikte loglanır.

### 4.3 `memory_reader`
Okuma sırası (her okumada):

1. `address != 0`, `size ∈ [1, kMaxSingleReadBytes]`
2. `address < 0x7FFFFFFF0000` (**x64 kullanıcı modu sınırı**) ve `address + size` taşmıyor
3. `VirtualQueryEx` döngüsü: `MEM_COMMIT`, `(Protect & (PAGE_NOACCESS | PAGE_GUARD |
   PAGE_TARGETS_INVALID)) == 0`, okunabilir koruma bayraklarından en az biri
4. `ReadProcessMemory` → `bytesRead == sizeof(T)`
5. `ReadVector3` / `ReadViewAngles` ek olarak `isfinite` doğrulaması yapar

İstatistikler (`ReadStats`) atomiktir: `attempts`, `successes`, `failures`,
`rejections`, `bytesRead`, `SuccessRate()`.

### 4.4 `entity_scanner`
- Yerel oyuncu: konum (`fields.position`), göz (`eyePosition`, varsa; konumdan
  5 m'den uzaksa reddedilir), takım.
- Kamera açıları: `viewAngles` zinciri + `viewPitchOffset` / `viewYawOffset`.
- Entity listesi: `slotsPerChunk != 0` ise **chunk modeli**
  `chunkPtr = [entityList + (slot / slotsPerChunk) * listStride]`,
  `entry = chunk + (slot % slotsPerChunk) * entityStride`,
  `entity = [entry]`. `slotsPerChunk == 0` ise düz dizi modeli.
- Aynı adrese işaret eden yinelenen yuvalar `unordered_set` ile elenir.
- Hiç geçerli entity yoksa tarama **başarısız** sayılır (offset/güncelleme
  belirtisi) ve retry mekanizması tetiklenir.

### 4.5 `validator`
- Entity: null → aralık → slot → finite → sanity yarıçapı → takım → sağlık →
  lifeState → yerel oyuncuya mesafe.
- `ValidateOffsets`: modül/RVA zorunluluğu, pointer derinliği, `entityStride == 8`
  (x64), `maxSlots`, alan ofsetleri, kemik kimlikleri, yakalama limitleri,
  fallback tutarlılığı. Hatalar başlatmayı engeller, uyarılar loglanır.

### 4.6 `retry_policy`
- Gecikme: `min(base * multiplier^(attempt-1), maxDelay) + jitter`.
- `switchAfterConsecutiveFailures` ardışık hatada `Primary → Fallback`.
- Başarıda `consecutiveFailures` sıfırlanır; **mod geri alınmaz** (salınım yok).
- `maxAttempts == 0` → sınırsız; aşılırsa `Faulted` + `Paused`.
- Jitter deterministiktir (`seed`), testler tekrarlanabilir.

### 4.7 `runtime_controller`
- Worker thread + `std::atomic<bool>` durdurma/duraklatma bayrakları.
- `Start` öncesi `ValidateSettings` + `ValidateOffsets`.
- `Stop` / `SafeShutdown`: koşul değişkeni ile **zaman aşımlı** join; zaman
  aşımında thread ayrılır ve `Critical` log yazılır (kapanma bloke edilmez).
- `ScanNow`: çalışırken bir sonraki kareyi zorlar; dururken senkron tarama yapar.
- Canlı ayar: `SetFov`, `SetSmoothing`, `SetRadarScale` (aralık kontrollü).
- Config yükleme yalnızca durdurulmuşken yapılır (yarış önleme).

### 4.8 `main`
- Argümanlar: `--pid`, `--process`, `--config`, `--log`, `--seconds`, `--frames`,
  `--headless`, `--dry-run`, `--no-aim`, `--no-radar`.
- Windows'ta etkileşimli komutlar (`S/P/N/F/+/-/*//R/C/W/L/T/Q`).
- `--dry-run` veya Windows dışı platformda sentetik anlık görüntüyle tüm hat
  çalıştırılır (radar PPM çıktısı dahil), canlı bellek erişimi yapılmaz.

---

## 5. x64 / Windows Kuralları

| Kural | Uygulama |
|---|---|
| `sizeof(void*) == 8` | `main.cpp` ve `process_handle.cpp` içinde `static_assert` |
| 32-bit yapılandırma | `CMakeLists.txt` `FATAL_ERROR` |
| PID tipi | `DWORD` / `uint32_t` |
| Pointer tipi | `uint64_t` / `uintptr_t` (8 bayt) |
| `entityStride` | x64'te zorunlu `8`; doğrulayıcı aksini reddeder |
| Bellek aralığı | `0x7FFFFFFF0000` üstü kullanıcı dışı sayılır |
| `bytesRead` | `ReadRaw` içinde `bytesRead == size` zorunlu |
| Zaman damgası | `GetLocalTime` (`__TIME__` yasak) |
| Dosya açma | `fopen_s` (MSVC), diğer platformda güvenli `fopen` sarmalayıcı |
| Log biçimlendirme | `snprintf` + kritik kayıtta `fflush` |
| Thread durdurma | `std::atomic<bool>` + `condition_variable` |

---

## 6. Veri Yapıları ve Açı Ölçüleri

- **Koordinat sistemi:** Z yukarı; yaw saat yönünün tersi (CCW) pozitif,
  derece cinsinden; `yaw = atan2(dy, dx)`, `pitch = atan2(dz, √(dx²+dy²))`.
- **Normalizasyon:** `NormalizeDegrees180` → **[-180, 180)**;
  `ClampPitch` → **[-89, +89]**.
- **FOV:** `√(Δpitch² + Δyaw²) ≤ fovDegrees` (kosinus yerine bileşen tabanlı;
  180° yakınında sayısal olarak daha kararlı).
- **Smoothing:** `α = 1 / (1 + smoothing)`, `step = Δ × α`; adım hedefi asla
  aşmaz, `maxStepDegrees` ile sınırlanır.
- **Radar:** ileri ekseni `(cos yaw, sin yaw)`, sağ ekseni `(sin yaw, −cos yaw)`.
  `x = cx + right × scale`, `y = cy − forward × scale` (ekran Y aşağı).
  Kerteriz **ekran görelidir**: `0° = ileri`, `+90° = sağ`, `−90° = sol`.
- **Dünya birimi:** Apex metre benzeri birim kullanır; `scale` = piksel/birim.

---

## 7. Konfigürasyon Şeması

### 7.1 `config/offsets_config.json`

| Anahtar | Tip | Açıklama |
|---|---|---|
| `schemaVersion` | sayı | `2` (farklıysa uyarı) |
| `profileName` | string | Log/teşhis etiketi |
| `buildTag` | string | Kalibrasyon sürümü notu |
| `process.name` | string | `r5apex_dx12.exe` |
| `process.examplePid` | sayı | Örnek PID (20924); yalnızca ipucu |
| `process.require64Bit` | bool | x64 zorunluluğu |
| `modules.main` | string | Ana modül adı |
| `modules.client` | string | `client.dll` |
| `primary.*` / `fallback.*` | nesne | `localPlayer`, `entityList`, `viewAngles`, `viewMatrix`, `boneCache` |
| `*.rva` | hex string / sayı | Modül tabanına göre RVA |
| `*.offsets` | dizi | Deref adımları; **boş dizi = satır içi global** |
| `entityLayout.listStride` | sayı | Chunk adımı (ör. 0x78) |
| `entityLayout.entityStride` | sayı | x64'te **8** |
| `entityLayout.slotsPerChunk` | sayı | `0` → düz dizi |
| `entityLayout.maxSlots` | sayı | 1..4096 |
| `entityLayout.viewPitchOffset` | sayı | viewAngles + pitch |
| `entityLayout.viewYawOffset` | sayı | viewAngles + yaw |
| `entityLayout.eyePosition` | sayı | local + göz konumu (0 → konum) |
| `entityLayout.aliveLifeState` | sayı | Canlı kabul edilen `lifeState` |
| `entityLayout.fields.*` | sayı | `position`, `velocity`, `team`, `health`, `maxHealth`, `lifeState`, `index`, `boneCache` |
| `entityLayout.bones.*` | sayı | `boneArray`, `boneStride`, `headBoneId`, `chestBoneId`, `maxBoneId` |
| `capture.maxReadBytes` | sayı | ≤ 1 MiB |
| `capture.sanityRadius` | float | Dünya koordinat akıl sınırı |
| `capture.maxRange` | float | Radar/aim üst menzili |

`offsets` boş ise zincir, RVA'nın **kendisini** adres kabul eder (viewAngles gibi
satır içi global). İşaretçi okunması gerekiyorsa `["0x0"]` yazılmalıdır
(localPlayer, entityList gibi).

### 7.2 `config/aim_radar_settings.json`

| Anahtar | Aralık | Not |
|---|---|---|
| `aim.fovDegrees` | (0, 180] | Hedef arama konisi |
| `aim.smoothing` | [0, 50] | 0 = anında |
| `aim.maxDistance` | (0, 5000] | m |
| `aim.minDistance` | [0, maxDistance) | m |
| `aim.maxStepDegrees` | (0, 90] | Kare başına maksimum dönüş |
| `aim.predictive` / `predictionSeconds` | [0, 0.25] | Doğrusal tahmin |
| `aim.bone` | `head` / `chest` / `pelvis` | Kemik seçimi |
| `radar.width` / `height` | 11..401 / 7..201 | Tek sayı önerilir (uyarı) |
| `radar.scale` | (0, 100] | piksel/birim |
| `radar.range` | (0, 5000] | m |
| `radar.showTeam` / `showDead` | bool | Filtreler |
| `radar.glyphEnemy` / `glyphTeam` | 1-2 karakter | ASCII etiket |
| `runtime.refreshHz` | 1..500 | Kare hızı |
| `runtime.maxEntities` | 1..4096 | Anlık görüntü kapasitesi |
| `runtime.logLevel` | `trace..off` | Log eşiği |
| `runtime.safeShutdownTimeoutMs` | 100..60000 | Join zaman aşımı |
| `retry.*` | — | Geri çekilme ve fallback |

Kaydetme işlemi **önce geçici dosyaya** yazar, sonra `rename` ile atomik
değiştirir. Böylece yarım yazılmış JSON oluşmaz.

---

## 8. Loglama

Biçim:

```
[2026-12-05 16:37:00.123] [INFO ] [controller] baslatildi (profil=..., refresh=30 Hz)
```

- Zaman damgası: `GetLocalTime` (Windows) / `localtime_r` — **`__TIME__` kullanılmaz**.
- 8 MiB üzeri dosya `.1` uzantısına döndürülür.
- `Warn` ve üzeri seviyelerde `fflush` ile anında diske yazılır.
- Mesaj içindeki satır sonları tekilleştirilir; canlı takip (`ReadTail`) son N
  satırı döndürür.
- `Clear` dosyayı truncate eder, ardından "log dosyası temizlendi" kaydı düşer.

---

## 9. Derleme ve Çalıştırma

### Windows x64 (Visual Studio 2022)

```bat
scripts\build_x64.bat
build\Release\ApexRadarAim.exe --pid 20924
```

Elle:

```bat
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

### Linux (yalnızca çekirdek + testler)

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Linux'ta uygulama çalışır ancak canlı bellek erişimi yerine `dry-run` hattını
kullanır (radar + aim matematiği sentetik veriyle doğrulanır).

### Komut satırı

| Argüman | Anlam |
|---|---|
| `--pid 20924` | Hedef PID |
| `--process ad.exe` | Ada göre arama |
| `--config config` | Konfigürasyon klasörü |
| `--log yol` | Log dosyası |
| `--seconds N` / `--frames N` | Otomatik durdurma |
| `--headless` | Klavye komutu yok |
| `--dry-run` | Canlı erişim yok |
| `--no-aim` / `--no-radar` | Alt sistemleri kapat |

### Konsol komutları (Windows, etkileşimli)

```
S  Başlat / devam et          P  Duraklat / devam et
N  Anında tara                F  Fallback ↔ Ana offset modu
+ / -  FOV ±0.5               * / /  Smoothing ±0.5
R  Radar ölçeği ×1.1          C  Config yükle
W  Config kaydet              L  Log temizle
T  Canlı takip aç/kapat       Q  Güvenli çıkış
```

---

## 10. Testler

`tests/math_and_bounds_tests.cpp` — 15 başlık, 430+ kontrol:

1. Vektör matematiği ve finite kontrolleri
2. Açı normalizasyonu, pitch clamp, FOV, smoothing sınırları
3. Aim çözücü (FOV, menzil, yakınlık, NaN, maxStep)
4. Radar dönüşümü (döndürme, kerteriz, menzil kırpma)
5. JSON ayrıştırıcı (kaçışlar, derinlik, hatalı belgeler, yinelenen anahtar)
6. Pointer zinciri (ayrıştırma, null adım, taşma, derinlik)
7. Bellek okuyucu sınırları (NaN vektör, `ReadArray` taşması, kontrol karakteri)
8. Offset/ayar doğrulaması (x64 stride, RVA, kemik, fallback uyarısı)
9. Konfigürasyon yükle/kaydet turu
10. Entity scanner (chunk modeli, yinelenen adres, NaN, kemik)
11. Radar izdüşümü + ASCII/PPM çizimi, tuval sınırları
12. Retry/fallback (gecikme dizisi, deterministik jitter, tükenme)
13. Logger (seviye filtresi, zaman damgası biçimi, tail, temizleme)
14. Runtime controller (start/stop/pause/FOV/fallback/tükenme)
15. Süreç tanıtıcısı (platform davranışı, hatalı ad)

---

## 11. ⚠️ Oyun Güncellemesi Sonrası Kontrol Listesi

Her büyük `r5apex_dx12.exe` güncellemesinden sonra **sırayla** kontrol edin.
Bu değerler oyunun bellek yerleşimine bağlıdır ve her sürümde değişebilir.

### 11.1 Zorunlu yeniden kalibrasyon

| # | Bileşen | Konum | Belirti |
|---|---|---|---|
| 1 | `client.dll` modül adı | `modules.client` | Modül bulunamadı logu |
| 2 | `dwLocalPlayer` RVA | `primary.localPlayer.rva` | "local player konumu okunamadı" |
| 3 | `dwEntityList` RVA | `primary.entityList.rva` | "geçerli entity bulunamadı" |
| 4 | Entity list chunk modeli | `listStride`, `slotsPerChunk`, `entityStride` | Entity sayısı 0 veya çöp |
| 5 | `dwViewAngles` RVA + pitch/yaw ofsetleri | `viewAngles.rva`, `viewPitchOffset`, `viewYawOffset` | Yaw sabit/NaN, radar dönmüyor |
| 6 | Entity alan ofsetleri | `fields.position/team/health/lifeState` | Takım/sağlık yanlış, doğrulama reddi |
| 7 | `lifeState` canlı değeri | `aliveLifeState` | Tüm entity'ler "ölü" |
| 8 | Göz konumu ofseti | `eyePosition` | Aim pitch'i kayıyor |
| 9 | Kemik matrisi | `fields.boneCache`, `bones.*` | Kafa hedeflemesi çalışmıyor |
| 10 | Fallback profili | `fallback.*` | Ana profil bozulunca kurtarma yok |

### 11.2 Doğrulama sırası (önerilen)

1. `ApexRadarAim.exe --dry-run` → matematik/radar/config hattı sağlam mı?
2. `--pid <gerçek>` ile başlatın; logda **modül tabanı** ve **PE parmak izi**
   (`TimeDateStamp`, `SizeOfImage`) görün.
3. `ValidateOffsets` hataları varsa uygulama başlamaz — config'i düzeltin.
4. Canlı taramada entity sayısı > 0 olana kadar `fields`/`listStride` kalibre edin.
5. Yaw değeri fare hareketiyle değişiyor mu? Değişmiyorsa viewAngles zinciri
   yanlış (genelde `offsets: ["0x0"]` eksik).
6. Radar merkezinde `@` ve önünde `^` görünmeli; düşmanlar `E` ile işaretlenmeli.
7. Aim için FOV'u küçük tutun (ör. 2-5°), `smoothing` ile sarsıntıyı ayarlayın.
8. Tüm doğrulamalar geçince `W` ile config'i kaydedin ve `buildTag`'i güncelleyin.

### 11.3 Sık görülen güncelleme belirtileri

| Belirti | Olası neden | Çözüm |
|---|---|---|
| "local player adresi geçersiz" | `dwLocalPlayer` RVA değişti | Yeni RVA; fallback'i deneyin |
| Entity sayısı 0, okuma hatası 0 | Chunk modeli değişti | `slotsPerChunk`, `listStride` |
| Tüm entity'ler ölü | `lifeState` ofseti/değeri | `fields.lifeState`, `aliveLifeState` |
| Takım hep 0 | `team` ofseti değişti | `fields.team` |
| Yaw 0 veya sabit | viewAngles zinciri | `viewAngles.offsets = ["0x0"]` |
| Kafa hedefi konumda | boneCache/boneStride | `fields.boneCache`, `bones.boneStride` |
| "modül bulunamadı: client.dll" | Modül adı değişti | `modules.client` |
| PE parmak izi farklı ama çalışıyor | Kısmi güncelleme | `buildTag` güncelle, logla |

### 11.4 Kod tarafında dokunulması GEREKMEYEN yerler

- Matematik (`src/math/`), radar çizimi, JSON ayrıştırıcı, loglama ve testler
  oyun sürümünden bağımsızdır; güncellemede değiştirilmez.
- Pointer/okuma güvenlik zinciri (`memory_reader`, `pointer_chain`) değişmez.
- Entity listesi **modeli** değişirse (`chunk` → farklı yapı) yalnızca
  `EntityScanner::Scan` içindeki adresleme bölümü ve `EntityLayout` güncellenir.

---

## 12. Sorun Giderme

| Hata | Anlam | Çözüm |
|---|---|---|
| `erisim reddedildi` | Süreç korumalı | Yönetici olarak çalıştırın |
| `hedef süreç 64-bit değil` | Yanlış hedef | Doğru `r5apex_dx12.exe` |
| `birden fazla süreç eşleşti` | Çoklu örnek | `--pid` ile seçin |
| `offset konfigürasyonu geçersiz` | Yapısal hata | Logdaki alan adını düzeltin |
| `deneme sınırı aşıldı` | `maxAttempts` doldu | `retry.maxAttempts = 0` veya config düzelt |
| `geçerli entity bulunamadı` | Offset/güncelleme | Bölüm 11 |
| Radar boş | `radar.enabled=false` / menzil | Ayarları kontrol edin |
| Aim çalışmıyor | FOV/menzil/`aim.enabled` | Parametreleri gevşetin |

---

## 13. Tasarım Sınırları ve Güvenlik Notları

- **Girdi enjeksiyonu yoktur:** Paket yalnızca açar, okur, hesaplar ve loglar.
  Nişan adımı `AimSolution` olarak dışa aktarılır; herhangi bir tuş/fare
  sürücüsü veya enjeksiyon kodu içermez.
- **Salt okunur:** Hiçbir `WriteProcessMemory` çağrısı yoktur.
- **Yapılandırma odaklı:** Canlı adres koda gömülü değildir.
- **Anti-hile / ToS:** Üçüncü taraf süreçlere bellek erişimi oyun kurallarına ve
  hizmet şartlarına aykırı olabilir; hesap yasaklanması riski kullanıcıya aittir.
  Bu kod tabanı test/diagnostik amaçlı bir mühendislik çerçevesidir.
- **Yasal:** Yalnızca sahip olduğunuz sistemlerde ve izin verilen ortamlarda
  kullanın.

---

## 14. Sürüm Notları

| Sürüm | Not |
|---|---|
| 1.0.1 | Paket ayrıştırma: RAR artık yalnızca ApexRadarAim Suite dosyalarını içerir (M2Bot/Bot hariç) |
| 1.0.0 | x64 C++17 paketi: merkezi JSON offset/ayar, VirtualQueryEx tabanlı okuma, canlı doğrulama, exponential backoff + fallback, yaw/pitch/FOV/smoothing, 2D radar + PPM, zaman damgalı log, 430+ birim testi |
