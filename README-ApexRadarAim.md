# ApexRadarAim Suite

**x64 / Windows / C++17** — harici bellek okuma, canlı doğrulama, 2D radar
izdüşümü ve nişan açısı (aim) hesaplama çerçevesi. Hedef süreç:
`r5apex_dx12.exe`.

> Bu arşiv **yalnızca ApexRadarAim Suite** projesini içerir. Depodaki M2Bot
> (Metin2 otomasyonu, `Bot/`) projesi bu pakete **dahil edilmemiştir**.

---

## 1. İçerik

```
ApexRadarAim-Suite/
├── README.md                        # bu dosya
├── CMakeLists.txt                   # x64 zorunlu, C++17, CTest
├── config/
│   ├── offsets_config.json          # RVA / alan ofsetleri / primary+fallback
│   └── aim_radar_settings.json      # aim / radar / runtime / retry
├── src/
│   ├── main.cpp                     # konsol uygulaması + --dry-run
│   ├── config/                      # offsets.h, settings.h, config_loader
│   ├── memory/                      # süreç, modül, okuyucu, pointer zinciri
│   ├── scanner/                     # entity scanner, validator, retry policy
│   ├── math/                        # vector3, angle, radar, aim solver
│   ├── radar/                       # projection, renderer (ASCII/PPM)
│   ├── logging/                     # zaman damgalı dosya loglayıcı
│   └── controls/                    # runtime controller
├── tests/
│   └── math_and_bounds_tests.cpp    # 15 başlık, 430+ kontrol
├── docs/
│   └── architecture_and_updates.md  # mimari + güncelleme kalibrasyon listesi
├── scripts/
│   └── build_x64.bat                # vswhere + vcvars64 + CMake + CTest
├── bin/x64/
│   ├── ApexRadarAim.exe             # MinGW-w64 statik önizleme (x64)
│   └── OKUBENI.txt
└── .github/workflows/
    └── apexradar_build.yml          # Linux test + Windows x64 CI
```

---

## 2. Gereksinimler

- Windows 10/11 **x64**
- Visual Studio 2022 (MSVC v143) veya MinGW-w64
- CMake ≥ 3.20
- (İsteğe bağlı) Python 3 — yalnızca geliştirme/doğrulama için

---

## 3. Derleme

Önerilen (Visual Studio 2022, otomatik `vcvars64`):

```bat
scripts\build_x64.bat
```

Elle:

```bat
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

Çıktı: `build\Release\ApexRadarAim.exe` (+ `config\` kopyası).

> 32-bit yapılandırma `CMakeLists.txt` tarafından **reddedilir**
> (`CMAKE_SIZEOF_VOID_P == 8` zorunlu).

---

## 4. Çalıştırma

```bat
REM Canlı bellek erişimi olmadan hat testi (radar + aim + config)
ApexRadarAim.exe --dry-run

REM PID ile
ApexRadarAim.exe --pid 20924

REM Süreç adıyla
ApexRadarAim.exe --process r5apex_dx12.exe

REM 30 saniye, etkileşimsiz
ApexRadarAim.exe --pid 20924 --seconds 30 --headless
```

Konsol komutları (etkileşimli mod):

```
S  Başlat / devam      P  Duraklat        N  Anında tara
F  Fallback ↔ Ana      + / -  FOV         * / /  Smoothing
R  Radar ölçeği        C  Config yükle   W  Config kaydet
L  Log temizle         T  Canlı takip     Q  Güvenli çıkış
```

Argümanlar: `--pid`, `--process`, `--config`, `--log`, `--seconds`, `--frames`,
`--headless`, `--dry-run`, `--no-aim`, `--no-radar`, `--help`.

---

## 5. Konfigürasyon

Tüm adres/ofset ve parametreler `config/` altındaki iki JSON dosyasındadır;
koda gömülü canlı adres yoktur.

- `offsets_config.json`: `primary` ve `fallback` offset profilleri, entity
  yerleşimi, kemik ofsetleri, yakalama limitleri.
- `aim_radar_settings.json`: FOV, smoothing, menzil, kemik, radar boyutu/ölçeği,
  yenileme hızı, retry/fallback davranışı.

Ayrıntılı şema: `docs/architecture_and_updates.md` Bölüm 7.

---

## 6. Testler

```bat
ctest --test-dir build -C Release --output-on-failure
```

Kapsam: vektör/açı matematiği, FOV/smoothing, aim çözücü, radar dönüşümü,
JSON ayrıştırıcı, pointer zinciri, bellek okuma sınırları, offset doğrulaması,
config round-trip, entity scanner, radar çizimi, retry/fallback, loglayıcı,
runtime controller yaşam döngüsü.

---

## 7. ⚠️ Oyun güncellemesi

Tüm RVA/ofset değerleri **örnektir**. `r5apex_dx12.exe` güncellendiğinde modül
tabanları, entity listesi, kamera ve kemik yerleşimleri değişir. Güncelleme
sonrası **`docs/architecture_and_updates.md` Bölüm 11**'deki 10 maddelik
kalibrasyon listesini uygulayın. PE parmak izi (`TimeDateStamp`, `SizeOfImage`)
loglanır; `buildTag` alanını güncel tutun.

---

## 8. Tasarım sınırları

- **Salt okunur:** `WriteProcessMemory` yoktur.
- **Girdi enjeksiyonu yoktur:** nişan adımı `AimSolution` olarak dışa aktarılır.
- Oyun hizmet şartlarına aykırı kullanım ve hesap yasaklanması riski
  kullanıcıya aittir; bu kod tabanı test/diagnostik amaçlı bir mühendislik
  çerçevesidir.
