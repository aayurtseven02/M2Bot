# GameMemoryBridge Suite — Win32 x86 GUI Çalıştırma Kılavuzu

## 1. Amaç ve güvenlik sınırları

GameMemoryBridge Suite iki parçadan oluşur:

- **`GameMemoryBridgeHost.exe`**: Dear ImGui + DirectX 11 + Win32 masaüstü kontrol merkezi. Konsol penceresi açmaz. Harici `OpenProcess`/`ReadProcessMemory`/`WriteProcessMemory` ile çalışır; eski DLL veya IPC olmadan da okumaya/yazmaya devam eder.
- **`GameMemoryBridge.dll`**: İsteğe bağlı, salt okunur izleme ve named shared-memory IPC bileşeni. Host artık DLL enjeksiyonuna bağımlı değildir.

Yalnızca sahip olduğunuz veya açıkça test/analiz yetkiniz olan süreçlerde kullanın. Paket anti-cheat, handle koruması veya imza denetimi atlatmaz; kernel sürücüsü, shellcode, gizli PE eşleme ya da kalıcılık kullanmaz.

**Önemli:** `config/offsets_default.json` içindeki HP/konum referansları bu proje için verilen test referanslarıdır. Entity listesi, karakter adı/seviye/job, wallhack, hareket/vuruş hızı, no-knockback ve ışınlanma yazma mekanizmaları istemciye göre değişir. Bu alanlar için `host` yapılandırmasında doğrulanmış zincir/ofset verilmedikçe host yazma yapmaz; okuma ve diğer otomasyon çalışmaya devam eder. Test PID'si, modül tabanı veya geçici SP heap adresleri koda gömülmez.

## 2. Mimari

```text
GameMemoryBridgeHost.exe (Win32 / x86 / C++17)
   ├─ GuiApp (ImGui + DX11, yalnızca render thread)
   ├─ IBotController / BotController (ayrı worker thread, 10 ms döngü)
   │    ├─ watchdog: süreç tarama, otomatik bağlanma, kopunca yeniden bağlanma
   │    ├─ otomasyon: HP/SP, skill, toplama, balık, mesaj, kasma, acil durdurma
   │    └─ kuyruk: bağlan, yenile, ışınlan, harita algıla
   ├─ IMemoryBridge / ExternalMemoryBridge
   │    ├─ Toolhelp + modül base çözümleme
   │    ├─ MemoryReader: VirtualQueryEx + boyut doğrulamalı RPM/WPM
   │    ├─ HP/SP ASCII ayrıştırıcı, dinamik SP keşfi, AOB fallback
   │    ├─ entity/identity/wallhack/hız yazma arabirimleri
   │    └─ Win32 oyun HWND bulma
   ├─ IInputService / Win32InputService (PostMessage veya SendInput)
   └─ ProfileStore (uygulama yanı profiles/*.json)
```

UI thread üzerinde süreç taraması, bellek taraması, reconnect beklemesi, `Sleep` veya bot döngüsü yoktur. `IMemoryBridge` ve `IInputService` sınırları sayesinde bellek/okuma ve otomasyon test edilebilir ve değiştirilebilir.

### x86 sözleşmesi

- CMake, `CMAKE_SIZEOF_VOID_P != 4` ise yapılandırmayı durdurur; Visual Studio için `-A Win32` zorunludur.
- `static_assert` ile `sizeof(void*) == 4`, `sizeof(std::uintptr_t) == 4`, `sizeof(DWORD) == 4` doğrulanır.
- Adres/ofset toplaması ayrı yapılır ve taşma kontrol edilir; pointer yalnızca `std::uint32_t` okunarak dereference edilir.
- Her okuma/yazma öncesi `VirtualQueryEx` ile `MEM_COMMIT`, uygun koruma ve `PAGE_NOACCESS`/`PAGE_GUARD` yokluğu doğrulanır.
- `ReadProcessMemory` için `bytesRead == sizeof(T)` şarttır; kısa okuma başarısız sayılır.
- ASCII HP/SP okuması NUL ile sınırlıdır, en fazla yapılandırılan kapasite kadar okur, yalnızca yazdırılabilir ASCII kabul eder; boş/bozuk veride güvenle başarısız olur.

## 3. Gereksinimler

- Windows 10/11
- Visual Studio 2022, **Desktop development with C++**
- MSVC v143 **x86 build tools** ve Windows 10/11 SDK
- CMake 3.20+
- Dear ImGui `third_party/imgui` altında kaynak olarak gelir; ayrı paket indirme gerekmez.

## 4. Derleme

Depo kökünde:

```bat
scripts\build_x86.bat
```

veya elle:

```bat
cmake -S . -B build -G "Visual Studio 17 2022" -A Win32
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

Başarılı çıktı:

```text
build\bin\GameMemoryBridgeHost.exe
build\bin\GameMemoryBridge.dll
build\bin\simulation_tests.exe
build\bin\config\offsets_default.json
build\bin\config\validation_rules.json
build\bin\config\host_profile.example.json
build\bin\maps\                 (harita görselleri için boş klasör)
```

`-A Win32` unutulursa CMake x64 hedefi reddeder.

## 5. Çalıştırma

```bat
cd build\bin
GameMemoryBridgeHost.exe
```

- Host açılışta `metin2client.bin` süreçlerini tarar. Tek istemci varsa kendiliğinden bağlanır; birden fazla varsa üst bardan **PID + karakter adı** ile seçim yapılır.
- Oyun kapanırsa watchdog bağlantıyı bırakır ve oyun yeniden açıldığında süreci, modül tabanını ve adresleri sessizce yeniden çözer. Karakter/map değişiminde geçici HP/SP/konum hatası uygulamayı kapatmaz.
- `--config <dosya>` özel JSON yükler; `--pid <PID>` başlangıçta belirli süreci seçer. Zorunlu kurulum/offset sihirbazı yoktur.
- **F10** her an acil durdurur: otomasyon ve bellek değişiklikleri kapatılır, özgün bellek değerleri geri yazılır.

### Arayüz

- **Oyuncu kartı:** sınıf/job, nick, seviye, HP/SP `current / max` ve yüzde, canlı X/Y, harita, bağlantı/PID/base.
- **Hızlı modlar:** `SÜPER KASMA`, `SABİT DEMET`, `DOLAŞARAK KES`; aktif durum renkleri ve acil durdurma.
- **Radar:** merkezde oyuncu + yön, kırmızı mob, turkuaz Metin, yeşil boss, mavi NPC, mor oyuncu; zoom/menzil/filtre, hover isim/tür/mesafe, yakın oyuncu sesli uyarı veya geçici duraklatma.
- **Işınlanma Haritası:** otomatik/manuel map, `maps/` PNG/JPG/BMP yükleme, klasörü aç/yenile, ızgara, canlı yeşil oyuncu, `Canlı: (X, Y) [Minimap: X, Y]`, hover crosshair ve isteğe bağlı tıkla/manuel ışınlanma.
- **Karakter:** wallhack, hareket hızı, vuruş hızı, no-knockback; yalnızca doğrulanmış `host` ofsetleri varsa yazar.
- **Otomasyon:** HP/SP eşik/tuş/ms, skill `1–6` ve `F1–F4`, kasma merkezi/yarıçap, çekme, hedef filtre/öncelik, toplama, dirilme, balık ve zamanlı Normal/Shout mesaj.
- **Profil:** `Kasma.json` ve `Balik.json` ilk çalıştırmada oluşturulur; `Kaydet`/`Yükle` ile JSON profil yönetimi.
- **Görünüm:** koyu lacivert tema, turkuaz ince kenarlıklar, Segoe UI Türkçe glyph'leri, üste sabitleme, kompakt mod ve daraltılabilir canlı log.

## 6. Yapılandırma

`config/offsets_default.json` içindeki `host` bölümü GUI hosta özeldir. `config/host_profile.example.json` aynı alanların açıklamalı şablonudur.

### 6.1 HP ve konum

```json
"primary_chain": { "enabled": true, "base_rva": "0x7772D4", "offsets": ["0x730"] },
"creature": { "hp": "0x55", "hp_type": "ascii" }
```

HP adresi: `[[module_base + 0x7772D4] + 0x730] + 0x55`; içerik `3337/3337` veya `3337 / 3337` biçiminde okunur. ASCII maksimumu aynı metinden alınır.

```json
"fallback_chain": { "enabled": true, "base_rva": "0x2DD34C", "offsets": ["0x00000000"] },
"creature": { "position_x": "0x5CC", "position_y": "0x5D0" }
```

Konum: `pos_base = *(uint32_t*)(module_base + 0x2DD34C)`; X `float` `pos_base + 0x5CC`, Y `float` `pos_base + 0x5D0`. Minimap gösterimi `abs(X)/100`, `abs(Y)/100`.

### 6.2 Dinamik SP

`host.sp_dynamic_scan=true` iken SP önce `sp_chain`, sonra HP nesnesine göreli `sp_offset`, sonra `sp_aob`, en son bellekteki ASCII `current/max` adaylarıyla çözülür. Adaylar doğrulanmadan kullanılırsa eski/yanlış değer gösterilebilir; bu nedenle aday doğrulaması ve periyodik yeniden çözümleme yapılır. SP geçici olarak bulunamazsa HP, konum ve otomasyon çalışmaya devam eder.

AOB tanımlamak için:

```json
"host": {
  "sp_aob": "55 8B EC 83 EC ??. A1",
  "sp_aob_offset": "0x00000000",
  "sp_aob_relative": false
}
```

`?` / `??` wildcard'dır. `sp_aob_relative=true` ise eşleşme + ofsetteki 32-bit displacement RIP-benzeri biçimde `operand + 4 + displacement` adresine çevrilir.

### 6.3 Entity, kimlik ve yazma modülleri

`host.entities` varsayılan olarak kapalıdır. Gerçek entity listesi için `list_chain`, `count`, `stride`, `type/name/hp/x/y` ofsetleri ve tip değerleri doğrulanarak girilmelidir. `host.identity`, `host.movement_speed`, `host.attack_speed`, `host.wallhack`, `host.no_knockback` için de aynı kural geçerlidir: `configured=true` yapılmadan yazma yapılmaz.

## 7. Harita görselleri

Uygulama dizinindeki `maps/` klasörüne şu adlarla PNG/JPG/JPEG/BMP koyun:

```text
shinsoo_1, shinsoo_2, chunjo_1, chunjo_2, jinno_1, jinno_2,
ork_vadisi, yongbi_colu, sohan_dagi, doyyumhwan, orumcek_1,
orumcek_2, seytan_kulesi, hayalet_orman, kizil_orman, surgun_1,
surgun_2, buyulu_orman
```

Görsel yoksa koordinat ızgarası kullanılır. `Harita klasörünü aç` ve `Görselleri yenile` düğmeleri çalışma zamanında klasörü yönetir. Harita dünya boyutları `MapPresets` içinde kalibre edilebilir.

## 8. Testler

```bat
ctest --test-dir build -C Release --output-on-failure
```

Testler JSON, sınırlı ASCII parser, validasyon, retry, config ve Win32/x86 entegrasyonlarını (bellek okuyucu, pointer zinciri, pattern, IPC, mapping, dosya logu) çalıştırır. Test sonucu:

```text
[OK] JSON
[OK] ASCII deger parser
[OK] Validasyon
[OK] RetryPolicy
[OK] Config
Tum GameMemoryBridge simulasyon testleri gecti.
```

## 9. Sorun giderme

- **Oyun bulunamadı:** `Yenile` düğmesine basın; süreç adı `metin2client.bin` değilse `host.process_name` güncelleyin.
- **Bağlı ama HP/SP yok:** Adresler sessizce yeniden çözülür. `config/offsets_default.json` içindeki base RVA ve zincirler hedef istemciyle eşleşmelidir.
- **Salt okunur bağlandı:** Işınlanma/hız/wallhack için hostu yönetici çalıştırın; HP/SP/radar okuması salt okunur devam eder.
- **SP sürekli aranıyor:** `sp_chain`/`sp_aob` tanımlayın veya dinamik taramayı açık bırakın; geçici SP heap adresini confige yazmayın.
- **Wallhack/hız çalışmıyor:** İlgili `host` girdisinde `configured=false` veya zincir geçersiz; uygulama yanlış adrese yazmak yerine işlemi atlar.
- **Harita görseli yok:** Dosya adını `maps/<key>.png` yapın ve `Görselleri yenile` düğmesine basın.
- **Log dosyası:** `GameMemoryBridgeHost.log` uygulama dizininde tutulur.
