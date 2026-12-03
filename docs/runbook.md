# GameMemoryBridge Suite — x86 Çalıştırma ve Sorun Giderme Kılavuzu

## 1. Amaç ve sınırlar

GameMemoryBridge Suite; açıkça belirtilen bir **Win32/x86** hedef süreçte, kullanıcı tarafından sağlanan modül/RVA/pattern ve pointer zinciri tanımlarıyla `HP`, `SP`, `Pos (X,Y,Z)` ve `Name` verilerini salt okunur izler. Veriyi canlı validasyondan geçirir, sonucu paylaşımlı bellek IPC üzerinden host paneline taşır.

Paket şunları **yapmaz**:

- Anti-cheat, korumalı süreç, handle kısıtı veya imza denetimi atlatmaz.
- Gizli/manuel PE eşleme, shellcode, kernel sürücüsü veya kalıcılık kullanmaz.
- Oyuna veri yazmaz, input/makro göndermez, otomasyon veya hile işlevi sağlamaz.
- Herkese açık bir sunucuya ait hazır adres/ofset içermez. Varsayılan zincirler bu nedenle kapalıdır.

Yalnızca sahip olduğunuz veya açıkça test/analiz yetkiniz olan süreçlerde kullanın.

## 2. Mimari akış

```text
Hedef x86 process
   │  Host --pid ... (LoadLibraryW ile açık DLL yükleme)
   ▼
GameMemoryBridge.dll
   │  DllMain: yalnızca monitor thread oluştur / dur bayrağı
   ▼
Monitor thread
   ├─ ModuleResolver       → metin2client.bin / .bin base
   ├─ PatternScanner       → opsiyonel pattern + offset (+ dereference)
   ├─ PointerChainResolver → Base → Offset1 → Offset2 → Final
   ├─ MemoryReader         → VirtualQueryEx + ReadProcessMemory
   ├─ DataMapper           → HP/SP/Pos/Name alan okuma
   ├─ AdapterLayer         → sabit boyutlu CreatureSnapshot
   ├─ LiveValidator        → aralık, sonluluk, isim, ardışık örnek kontrolü
   ├─ RetryPolicy          → exponential backoff + fallback geçişi
   └─ IpcBridge            → Local\GameMemoryBridgeSuite.Shared.v1
                                  │
                                  ▼
                    GameMemoryBridgeHost.exe
                    ├─ StateStore / LogicEngine
                    ├─ HealthMonitor
                    ├─ CommandController
                    └─ DashboardUi (canlı gösterge + log + tuş/komut)
```

### x86 sözleşmesi

- CMake, `CMAKE_SIZEOF_VOID_P != 4` ise yapılandırmayı durdurur.
- `MemoryReader` ve testlerde `sizeof(void*) == 4`, `sizeof(uintptr_t) == 4`, `sizeof(DWORD) == 4` doğrulanır.
- Pointer dereference yalnızca `std::uint32_t` okur.
- Adres toplama ile dereference ayrıdır. `base + RVA/offset` taşması ayrıca kontrol edilir.
- Her pointer adresi sıfır, okunabilir `MEM_COMMIT` sayfası ve `ReadProcessMemory` bayt sayısı açısından doğrulanır.
- `PAGE_NOACCESS`, `PAGE_GUARD` ve yürütülebilir-only gibi okunamayan sayfalar reddedilir.

## 3. Gereksinimler

- Windows 10/11 veya Windows Server 2019+
- Visual Studio 2022, **Desktop development with C++**
- MSVC v143 **x86/x64 derleyici ve Win32 hedefi**
- CMake 3.20+
- Windows 10/11 SDK

> Visual Studio yükleyicisinde “MSVC v143 - VS 2022 C++ x64/x86 build tools” bileşeninin kurulu olması gerekir. Yalnızca x64 toolchain yeterli değildir.

## 4. Derleme

Depo kökünde:

```bat
scripts\build_x86.bat
```

Betik sırasıyla:

1. `build\x86` altında **Visual Studio 17 2022 / Win32** yapılandırması üretir.
2. `Release` yapılandırmasını derler.
3. `simulation_tests` testlerini CTest ile çalıştırır.
4. `config` klasörünü çalışma dizinine kopyalar.

Başarılı çıktı:

```text
build\x86\bin\GameMemoryBridge.dll
build\x86\bin\GameMemoryBridgeHost.exe
build\x86\bin\simulation_tests.exe
build\x86\bin\config\offsets_default.json
build\x86\bin\config\validation_rules.json
```

Elle yapılandırma:

```bat
cmake -S . -B build\x86 -G "Visual Studio 17 2022" -A Win32
cmake --build build\x86 --config Release --parallel
ctest --test-dir build\x86 -C Release --output-on-failure
```

`-A Win32` unutulursa CMake, pointer boyutunu 8 görüp yapılandırmayı reddeder.

## 5. İlk yapılandırma

Varsayılan `primary_chain.enabled` ve `fallback_chain.enabled` değerleri `false` olur. Bu bir eksik değil, yanlış adrese okuma yapılmasını önleyen güvenlik varsayılanıdır. İzleme başlatmadan önce gerçek test sürecinize ait değerleri girin.

### 5.1 Modül ve `.bin` base

```json
"module": {
  "name": "metin2client.bin",
  "base_rva": "0x00000000",
  "pattern": "",
  "pattern_offset": "0x00000000",
  "dereference_pattern": false
}
```

- `name`: Toolhelp modül listesindeki dosya adı. Boş bırakılırsa ana modül seçilir; normalde boş bırakmayın.
- `pattern` boşsa: `bin_base = module_base + base_rva`.
- `pattern` doluysa: `bin_base = pattern_match + pattern_offset`.
- `dereference_pattern=true` ise bulunan adresteki x86 pointer okunur ve base olarak kullanılır.
- Pattern tokenları `48 8B ? ? 90` veya `48 8B ?? ?? 90` biçimindedir. `?` ve `??` wildcard'dır.

### 5.2 Pointer zincirleri

```json
"primary_chain": {
  "name": "primary",
  "enabled": true,
  "base_rva": "0x00123450",
  "offsets": ["0x10", "0x28", "0x0"]
}
```

Çözümleme:

```text
cursor = bin_base + base_rva
for each offset:
    pointer = *(uint32_t*)cursor       // ayrı dereference adımı
    pointer != 0 ve hedef sayfa kontrolü
    cursor = pointer + offset          // taşma ve sayfa kontrolü
final = cursor
```

`offsets` boşsa `final = bin_base + base_rva` olur. En fazla 16 offset kabul edilir. Fallback aynı yapıdadır; `name` alanı `fallback` olur ve `enabled` bağımsızdır.

### 5.3 Creature alanları

```json
"creature": {
  "hp": "0x00",
  "max_hp": "0x04",
  "sp": "0x08",
  "max_sp": "0x0C",
  "position_x": "0x10",
  "position_y": "0x14",
  "position_z": "0x18",
  "name": "0x20",
  "name_capacity": 32,
  "hp_type": "int32",
  "sp_type": "int32",
  "position_type": "float32",
  "has_sp": true,
  "has_position": true,
  "has_name": true
}
```

- `*_type`: `int32`, `uint32`, `float32`. `hp_type` ve `sp_type` ayrıca `ascii` kabul eder; yazım büyük/küçük harf duyarsızdır (`ASCII`, `Ascii` vb.).
- `ascii` kipinde `hp` veya `sp` ofseti NUL ile sonlanan bir metni gösterir. Okuma en fazla **32 bayt** ile sınırlıdır; her bayt okunabilirlik kontrolünden geçer, yalnızca yazdırılabilir ASCII (`0x20`–`0x7E`) kabul edilir. Metin 32 bayt içinde NUL ile bitmiyorsa, boşsa veya bozuk karakter içeriyorsa örnek başarısız olur.
- Desteklenen ASCII biçimleri: `3337`, `3337/3337`, `3337 / 3337`, `878/878` ve boşlukla ayrılmış `3337 3337`. İlk sayı mevcut değer, `/` (veya boşluk) sonrasındaki ikinci sayı maksimum değerdir. Tek sayıda maksimum, validation'ı gereksiz yere düşürmemek için mevcut değere eşitlenir.
- ASCII kipinde `max_hp` / `max_sp` ofsetleri okunmaz; maksimum değer aynı metinden alınır. `hp_type=ascii`, `sp_type=int32` gibi bağımsız seçimler yapılabilir.
- `has_sp`, `has_position`, `has_name` olmayan alanları okumayı kapatır.
- `name_capacity` 1–63 aralığındadır. Okuma sabit kapasiteyle yapılır ve hedef snapshot her zaman `\0` ile sonlandırılır.
- Offsetler **final adrese görecelidir**, process mutlak adresi değildir.

### 5.4 Validasyon

`config/validation_rules.json` bağımsız validasyon şablonudur. DLL'nin kullandığı etkin kurallar `offsets_default.json` içindeki `validation` nesnesidir. Özel bir config kullanıyorsanız bu nesneyi birlikte güncelleyin.

Önemli alanlar:

| Alan | Anlam |
|---|---|
| `min_max_hp`, `max_hp_limit` | `max_hp` kabul aralığı |
| `allow_dead` | `hp == 0` kabul edilsin mi |
| `allow_hp_above_max` | `hp > max_hp` kabul edilsin mi |
| `require_sp` | SP kontrolleri zorunlu mu |
| `max_abs_coordinate` | X/Y ve gerekiyorsa Z için mutlak sınır |
| `require_name` | İsim zorunlu mu |
| `min_name_length`, `max_name_length` | İsim uzunluğu |
| `require_z` | Z sonluluğu ve sınırı zorunlu mu |

Ayrıca runtime'daki `required_valid_samples`, geçerli bir örneğin kaç ardışık validasyondan sonra yayınlanacağını belirler.

ASCII HP/SP için önerilen validation sınırları `min_max_hp=0`, `max_hp_limit=2000000000`, `min_max_sp=0`, `max_sp_limit=2000000000` şeklindedir. Oyun içi gösterge `hp > max_hp` gibi geçici/uyumsuz değerler üretebiliyorsa `allow_hp_above_max=true` kullanılabilir. SP'nin validation'a dâhil edilmesi gerekiyorsa `require_sp=true` yapılmalıdır; okuma hatası `has_sp=true` iken zaten örneği geçersiz kılar.

### 5.5 Retry/fallback

| Alan | Varsayılan | Anlam |
|---|---:|---|
| `poll_interval_ms` | 100 | Geçerli örnekleme aralığı |
| `retry_base_delay_ms` | 100 | İlk retry beklemesi |
| `retry_max_delay_ms` | 5000 | Exponential backoff tavanı |
| `failures_before_fallback` | 3 | Ana zincirden fallback'e geçiş eşiği |
| `max_retries_before_error` | 12 | Durumun `HATA` olarak gösterileceği eşik |
| `required_valid_samples` | 1 | Ardışık geçerli validasyon sayısı |
| `autostart` | true | DLL config yüklenince izlemeyi başlat |

Fallback'e geçildikten sonra başarılı okuma `FALLBACK` durumunda kalır. Kullanıcı `F6` veya `primary` komutuyla ana zincire dönebilir. `HATA` durumunda kontrollü retry devam eder; thread kilitlenmez.

## 6. Çalıştırma

### 6.1 Host ile DLL yükleme

```bat
cd build\x86\bin
GameMemoryBridgeHost.exe --pid 1234 --autostart
```

Host:

1. Hedefin x86 olduğunu `IsWow64Process` ile kontrol eder.
2. `GameMemoryBridge.dll` yolunu hedefe `WriteProcessMemory` ile yazar.
3. Hedefteki `kernel32!LoadLibraryW` adresini çözüp uzak thread ile DLL'i yükler.
4. DLL monitor IPC sunucusunu açınca host bağlanır.
5. `--config` verildiyse config'i DLL'e yükletir; `--autostart` ile başlatır.

DLL zaten yüklüyse:

```bat
GameMemoryBridgeHost.exe --pid 1234 --no-inject
```

Yalnızca mevcut IPC'ye bağlanmak için `--pid` tamamen atlanabilir; sağlık panelinde süreç “bilinmiyor” olur.

### 6.2 Konsol paneli

Panelde:

- `HP`, `SP`, `Pos`, `Name`
- `GEÇERLİ / GEÇERSİZ / RETRY / FALLBACK / HATA` durumu
- aktif zincir, retry sayacı, modül base/final adres
- heartbeat ve süreç sağlığı
- polling, validasyon ve canlı takip ayarları
- canlı olay akışı
- komut giriş satırı

gösterilir.

### 6.3 Tuşlar

| Tuş | İşlev |
|---|---|
| `F1` | Başlat |
| `F2` | Durdur / duraklat |
| `F3` | Devam et |
| `F4` | Anında yeniden tara / yenile |
| `F5` | Fallback zincire geç |
| `F6` | Ana zincire geç |
| `F7` | Polling aralığını 50 ms azalt |
| `F8` | Polling aralığını 50 ms artır |
| `F9` | Gerekli ardışık validasyonu `1 → 3 → 5` çevir |
| `F10` | **Acil güvenli durdurma** |
| `F11` | Mevcut config'i yükle |
| `F12` | DLL'nin etkin config'ini kaydet |
| `Ctrl+L` | Log dosyasını ve panel olaylarını temizle |
| `Ctrl+T` | Canlı log takibini aç/kapat |
| `Esc` | Komut satırını temizle |

### 6.4 Metin komutları

Komut satırına yazıp `Enter` ile çalıştırılır:

```text
start | stop | resume | rescan
fallback | primary
poll 100
validation samples 3
validation strict
validation relaxed
load config\offsets_default.json
save config\offsets_saved.json
clearlog
tail on | tail off
emergency
ping
help
quit
```

`stop` monitor thread'i değil, örneklemeyi durdurur. `emergency` örneklemeyi kilitler ve snapshot'ı geçersizler; devam için `F1`/`start` gerekir. `shutdown` DLL monitor döngüsünü kapatır; DLL bellekte yüklü kalır.

## 7. Loglama ve yaşam döngüsü

- DLL logu varsayılan olarak DLL'nin bulunduğu klasördeki `GameMemoryBridge.log` dosyasına yazılır.
- Zaman damgası `GetLocalTime` ile üretilir; `__TIME__` kullanılmaz.
- Dosya `fopen_s`, biçimleme `snprintf`, dayanıklılık `fflush` ile yapılır.
- Monitor thread `std::atomic<bool>` ve condition variable kullanır.
- `DllMain` içinde dosya açma, config parse, pattern tarama, `WaitForSingleObject` veya join yapılmaz. Dur bayrağı kısa bekleme dilimlerinde, uzun bir tarama sürüyorsa tarama bittiğinde işlenir.
- Kontrollü kapanış için host `shutdown` komutu gönderilebilir. Host çıkışında `F10` eşdeğeri güvenlik durdurması uygulanır; DLL otomatik unload edilmez.

## 8. IPC ve sağlık

Paylaşımlı blok `SharedBlock` sabit boyutlu ve pointersızdır. Alanlar:

- seqlock korumalı `BridgeTelemetry`
- tek outstanding komut slotu ve ACK sequence
- 32 slotlu olay halkası
- `magic`, `version`, `struct_size` uyumluluk denetimi

Host `HealthMonitor` her 500 ms'de:

- IPC bağlantısını,
- hedef PID biliniyorsa sürecin yaşadığını,
- son DLL heartbeat yaşını,
- son geçerli örnek yaşını,
- DLL `HATA` durumunu

kontrol eder. Heartbeat 3 saniyeyi aşarsa panel uyarı verir.

## 9. Testler

`tests/simulation_tests.cpp` şunları doğrular:

- JSON parse/serialize ve Unicode escape
- Config yükleme/kaydetme round-trip
- ASCII HP/SP parser: `3337/3337`, `3337 / 3337`, tek sayı, bozuk metin ve taşma reddi
- ASCII HP/SP bellek okuması: 32 bayt sınırı, NUL ve okunabilirlik kontrolü
- HP/SP/pozisyon/isim validasyonu
- Exponential retry ve fallback geçişi
- x86 pointer/DWORD boyutları
- Gerçek `VirtualQueryEx` + `ReadProcessMemory` ile kendi process okuma
- DataMapper ve AdapterLayer
- Pointer zinciri ve sıfır pointer reddi
- Pattern parser/wildcard
- `GetLocalTime` tabanlı dosya logger
- Shared memory telemetry, komut ACK ve olay IPC'si

Linux/macOS üzerinde yalnızca platform bağımsız JSON/config/validasyon/retry testleri derlenebilir; Windows entegrasyon testleri `#ifdef _WIN32` altındadır.

## 10. Sorun giderme

| Belirti | Olası neden | Çözüm |
|---|---|---|
| CMake “kesinlikle x86” hatası | `-A Win32` yok | Build klasörünü silip `scripts\build_x86.bat` çalıştırın |
| `Modul bulunamadi` | Yanlış `module.name` veya süreç kapandı | Modül adını kontrol edin, `F4` ile yenileyin |
| `Yapilandirma gerekli` | Zincir `enabled=false` | Config'de ilgili zinciri etkinleştirip `F11` |
| `Pattern bulunamadi` | Pattern yanlış/derleme farkı | Pattern ve `pattern_offset` değerlerini güncelleyin |
| Sürekli `RETRY` | Base/RVA/offset yanlış veya hedef henüz oluşmadı | Pointer adımlarını ve modül base'i doğrulayın |
| `Pointer hedef sayfasi okunabilir degil` | Ara pointer bozuk/sıfır | Zincir sırasını ve x86 pointer genişliğini kontrol edin |
| `Bellek okumasi basarisiz` | Alan sayfa sınırını aşıyor/erişim kapandı | Creature offset/kapasitesini küçültün/düzeltin |
| Validasyon `HP` hatası | Tip veya offset yanlış | `hp_type`, `max_hp`, `allow_dead` ayarlarını kontrol edin |
| ASCII HP/SP okunamıyor | Metin NUL ile bitmiyor, 32 bayttan uzun veya sayı formatı bozuk | `3337/3337` / `3337 / 3337` biçimini ve ilgili `hp`/`sp` ofsetini doğrulayın |
| Validasyon `Name` hatası | İsim offset/kapasitesi yanlış | `name`, `name_capacity`, `require_name` ayarlarını kontrol edin |
| `IPC bekleniyor` | DLL yüklenmedi veya monitor durdu | DLL yolunu/PID'yi kontrol edin; hostu yeniden başlatın |
| Heartbeat zaman aşımı | DLL thread durdu/process kapandı | Süreci ve logu inceleyin; `F4` veya yeniden enjeksiyon |
| `Enjeksiyon basarisiz` | Mimari, izin veya DLL bağımlılığı | x86 eşleşmesini ve DLL'nin host yanında olduğunu doğrulayın |
| Log açılmıyor | Klasör yazma izni yok | DLL klasörünü veya `log_path` değerini değiştirin |

### Güvenli kapanış sırası

1. `F10` ile örneklemeyi durdurun.
2. Gerekirse `shutdown` ile DLL monitor döngüsünü kapatın.
3. Hosttan `quit` ile çıkın.
4. DLL'i prosessten kaldırmanız gerekiyorsa bunu kendi test harness'ınızın kontrollü `FreeLibrary` akışıyla yapın; host otomatik unload yapmaz.

## 11. Dosya haritası

```text
CMakeLists.txt                  x86/Win32 hedefleri ve CTest
scripts/build_x86.bat           tek komutluk x86 build + test
config/                         varsayılan offset ve validasyon JSON'ları
src/common/                     JSON, config, string yardımcıları
src/dll/                        DllMain, monitor, bellek, validasyon, mapping,
                                logging ve IPC
src/host/                       konsol UI, kontroller, state/logic, sağlık,
                                açık LoadLibrary enjeksiyonu
tests/simulation_tests.cpp      platform bağımsız + Win32 x86 entegrasyon testleri
docs/runbook.md                 bu kılavuz
```
