# M2Bot — Kapsamlı External C++20 Otomasyon, Bellek Tarayıcı ve DirectX 11 Overlay

![Version](https://img.shields.io/badge/Version-v2.6.0-cyan)
![Platform](https://img.shields.io/badge/Platform-Windows%20(x86%20%2F%20x64)-blue)
![Language](https://img.shields.io/badge/Language-C%2B%2B20-orange)
![Graphics](https://img.shields.io/badge/Overlay-DirectX%2011%20%2B%20ImGui%201.93-green)
![Architecture](https://img.shields.io/badge/Mode-External%20Memory-red)

> **GameMemoryBridge Suite (C++17 / Win32 x86) — Dear ImGui + DirectX 11 kontrol merkezi:** `GameMemoryBridgeHost.exe` artık konsol yerine Türkçe koyu lacivert bir masaüstü uygulamasıdır. `.bin` modül tabanını ve PID'yi otomatik çözer, tek istemciye kendiliğinden bağlanır, oyun kapanınca watchdog ile yeniden bağlanır; HP/SP/konum okumasını, dinamik SP keşfini ve otomasyonu ayrı worker thread'de yürütür. Arayüzde canlı oyuncu kartı, radar, ışınlanma haritası, karakter modülleri, HP/SP–skill–kasma–toplama–balık–mesaj otomasyonu, `Kasma.json`/`Balik.json` profilleri, arka plan inputu ve **F10 acil durdurma** bulunur. Derleme: `scripts\build_x86.bat` veya `cmake -S . -B build -G "Visual Studio 17 2022" -A Win32`; ayrıntılar: **[docs/runbook.md](docs/runbook.md)**. HP/SP için `int32`, `uint32`, `float32` ve sınırlı NUL-sonlu ASCII (`3337/3337`, `3337 / 3337`) desteklenir. Entity/kimlik/hız/wallhack ofsetleri hedefe özeldir ve doğrulanmadan yazma yapılmaz; test PID'si, base veya geçici SP heap adresleri koda gömülmez.
>
> **v2.6.0 Güncellemesi:** **Bölgesel Alan Toplama (Çevre Süpürme)** eklendi — toplu çekme sırasında belirlenen yarıçaptaki (`250–2500`) 8 noktayı dolaşıp uzakta kalan tüm yang ve itemleri toplar ve merkeze geri döner.
>
> **v2.5.1 Güncellemesi:** `Harita & Işınlan` sekmesine 20 bölge profili ve 18 gerçek Metin2 harita görseli (1./2. Köyler, Ork Vadisi, Çöl, Sohan, Doyyumhwan, Hwang Tapınağı, Yılan Vadisi, Devler Diyarı, Jungrang, Hayalet/Kızıl Orman, Sürgün 1-2) entegre edildi.
>
> **v2.5.0 Güncellemesi:** Adım 4 (`[LP-Flat]`) için 2 seviyeli kalıcı pointer çözümleyici (`rva=0x0` canlı varlık listeleri için) ve `Harita & Işınlan` sekmesine gerçek harita görseli (`maps\<harita>.png` / `.jpg`, DirectX 11 + WIC) yükleme desteği eklendi.
>
> **v2.4.1 Güncellemesi:** Radar tarama havuzu genişletildi (`65536` slot / `4096` aday), radar tablosu `200` varlığa çıkarıldı, canlı `Canavar / Metin / Boss` sayaçları ile `OffType` uyarısı eklendi ve `/W4` sıfır uyarıya geri getirildi.
>
> **v2.4.0 Güncellemesi:** Işınlanma `Radar` sekmesinden ayrılıp ayrı **`Harita & Işınlan`** sekmesine taşındı — 15 Metin2 harita profili, tam harita koordinat ızgarası, canlı karakter/varlık işareti ve harita üzerinde tıklanan noktaya anında ışınlanma eklendi.
>
> **v2.3.2 Güncellemesi:** Oto Kasma hedefe yaklaşma ve menzil içi saldırı düzeltmesi — artık `Oto Kasma` açıldığında radardaki hedefe otomatik adım adım gidiyor ve hedef yakın menzile girmeden boşa saldırı yapmıyor.
>
> **v2.3.1 Güncellemesi:** A'dan Z'ye kod denetimi düzeltmeleri — `/W4` sıfır uyarı temizliği, hız/wallhack kaydı sonrası kalıcı yeşil bildirim şeridi, Adım 3 (X/Y) tablo üstü hızlı onay & kaydet çubuğu, hedef kopmasında bellek anlık görüntüsü temizliği ve güncel `offsets.example.ini`.
>
> **v2.3.0 Güncellemesi:** Tek tuşla Hareket Hızı (`F8` aç/kapat, `Num*` / `Num/` artır/azalt, `Float32`/`UInt32`/`UInt16` desteği + 2 adımlı hızlı ofset bulucu) eklendi.
>
> **v2.2.0 Güncellemesi:** Tek tuşla Vuruş Hızı (`F6`, hız artır/azalt `Num+`/`Num-`, `Float32`/`UInt32`/`UInt16` desteği + 2 adımlı hızlı ofset bulucu) ve tek tuşla Wallhack (`F7` + hızlı ofset ayarlayıcı) eklendi.
>
> **v2.1.2 Güncellemesi:** Adım 3 (Harita Konumu X/Y) aday tablosuna satır içi `Işınla +100` canlı test butonu eklendi.
>
> **v2.1.1 Güncellemesi:** Hızlı HP + SP Bulucu `Kaydet & Kapat` akışı, başarıyla kaydedildi bildirimi, arama kutusunun otomatik daraltılması/yeniden açılması ve sihirbaz aşama (`wizardStage`) senkronizasyonu düzeltildi.
>
> **v2.1.0 Güncellemesi:** Windows PE sürüm kaynağı (`Version.h` / `Bot.rc`), `MpValueType` ayrı SP veri tipi desteği, doğrudan ASCII HP/SP (`offHP == 0` / `offMP == 0`), otomatik `EntityList` mod/stride/koordinat ofset kilitleme, `Ofsetler & Ayarlar` gelişmiş modül/liste düzenleyicisi, kayıpsız `UnknownNext` geri alma, taşma güvenlikleri ve UTF-8 tanı raporu kaydı eklendi.

**M2Bot**, Metin2 istemcisi (`metin2client.bin` veya özel süreç adı) için **DLL enjeksiyonu olmadan (External)** geliştirilmiş C++20 tabanlı bir otomasyon, dahili bellek tarayıcı ve DirectX 11 + Dear ImGui kontrol paneli / şeffaf oyun içi overlay uygulamasıdır.

> **Önemli İlke:** Projede hiçbir canlı sunucuya ait **sabit (hardcoded) bellek adresi bulunmaz**. Tüm adres ve yapı ofsetleri `offsets.ini`, `profiles/` klasörü veya program içindeki **Tarayıcı (Değer Tarayıcı + Yapı İnceleyici)** sekmesi aracılığıyla dinamik olarak tanımlanır.

### Arayüz Genel Önizlemesi

![M2Bot Arayüz Genel Önizlemesi](m2bot_ui_preview.png)
*(Soldan sağa: `Kontrol`, yeni 4 adımlı `Tarayıcı -> Kolay Sihirbaz` ve `Gelişmiş Değer + Pointer Zinciri Tarayıcı` sekmeleri)*

---

## İçindekiler

1. [Neler Yapıldı? (Proje Mimarisi ve Yenilikler)](#1-neler-yapıldı-proje-mimarisi-ve-yenilikler)
2. [Nasıl Çalışır? (Teknik Akış ve Durum Makineleri)](#2-nasıl-çalışır-teknik-akış-ve-durum-makineleri)
3. [Ne Yapılmalı? (Kurulum, Derleme ve İlk Ayarlar)](#3-ne-yapılmalı-kurulum-derleme-ve-ilk-ayarlar)
4. [Sekmeler ve Tüm Özelliklerin Kullanım Rehberi](#4-sekmeler-ve-tüm-özelliklerin-kullanım-rehberi)
5. [offsets.ini ve Otomatik Profil Referansı](#5-offsetsini-ve-otomatik-profil-referansı)
6. [Nelere Dikkat Edilmeli? (Güvenlik, Stabilite ve Performans)](#6-nelere-dikkat-edilmeli-güvenlik-stabilite-ve-performans)
7. [Sorun Giderme — "Ne Olursa Ne Yapılır?"](#7-sorun-giderme--ne-olursa-ne-yapılır)
8. [Geliştirici Notları ve Birim Testleri](#8-geliştirici-notları-ve-birim-testleri)

---

## 1. Neler Yapıldı? (Proje Mimarisi ve Yenilikler)

Proje sıfırdan temiz bir **External C++20** mimarisine taşındı; derleme kalıntıları temizlendi ve hem otomasyon hem ofset bulma tarafı modüler hale getirildi:

```text
M2Bot/
├── .gitignore                  # Derleme artıkları, imgui.ini, offsets.ini ve profiles/ hariç tutma
├── README.md                   # Bu kapsamlı teknik ve kullanım kılavuzu
├── M2Bot.zip                   # Tüm kaynak kod, Visual Studio çözümü ve belgelerin tek parça ZIP paketi
├── m2bot_ui_preview.png        # 3 ana sekmenin yan yana birleşik önizlemesi
├── docs/images/                # Sekme bazlı arayüz ekran görüntüleri
│   ├── tab_kontrol.png
│   ├── tab_radar.png
│   ├── tab_tarayici.png        # 4 adımlı Kolay Ofset Sihirbazı
│   ├── tab_tarayici_gelismis.png # Değer + Bilinmeyen İlk + 3-seviye Pointer Tarayıcı
│   ├── tab_yapi.png            # Snapshot karşılaştırmalı Yapı İnceleyici
│   └── tab_ofsetler.png
├── tests/
│   └── test_bot_logic.cpp      # Saf C++20 otomasyon, scanner, profil ve INI birim testleri
└── Bot/Bot/
    ├── Bot.slnx                # Visual Studio çözümü (Win32 x86 & x64)
    ├── Bot.vcxproj             # MSBuild ayarları (C++20, /utf-8, NOMINMAX, bin/ ve obj/ yolları)
    ├── Main.cpp                # Win32/DX11 döngüsü, Panel/Overlay modu, INSERT/F10 kısayolları
    ├── Bot.h / Bot.cpp         # Otomasyon motoru, 5 sekmeli ImGui arayüzü, Scanner & Makrolar
    ├── BotLogic.h              # Windows bağımsız saf C++20 mantık, durum makineleri ve matematik
    ├── Memory.h                # External RPM/WPM, x86/x64 algılama, PE parmak izi, VirtualQueryEx
    ├── Offsets.h               # OffsetConfig, hex/zincir ayrıştırıcı, UTF-8 INI ve profil yolları
    ├── offsets.example.ini     # Bot.exe yanına "offsets.ini" olarak kopyalanacak örnek şablon
    └── imgui/                  # Dear ImGui v1.93.2 WIP + Win32/DX11 backend dosyaları
```

### Temel İyileştirmeler ve Eklenen Sistemler

* **Mimariden Bağımsız Bellek Motoru (`Memory.h`):**
  * `IsWow64Process` ile hedef sürecin **x86 (`4` bayt pointer)** veya **x64 (`8` bayt pointer)** olduğunu otomatik algılar.
  * Yazma izni (`PROCESS_VM_WRITE`) alınamayan durumlarda çökmeden **Salt Okunur (Read-Only Fallback)** moda geçer ve arayüzde hata koduyla bildirir.
  * Tek seferlik toplu bellek okuma (`EntitySliceLayout`) ve güvenli pointer zinciri çözümü (`ReadPointerChainAddress`) kullanır.
* **PE Parmak İziyle Otomatik İstemci Profili (`Offsets.h` + `Memory.h`):**
  * Bağlanılan oyun istemcisinin PE başlığından `TimeDateStamp` + `SizeOfImage` bilgisini okuyarak benzersiz istemci kimliği üretir (ör. `65A1B2C3_01234000`).
  * `profiles/<surec>_<timestamp>_<size>.ini` dosyası mevcutsa bağlantı anında ofsetleri **otomatik yükler**.
* **Sıfır Bilgiyle Adım Adım Ofset Bulma Aracı (`Tarayıcı` Sekmesi):**
  * **Kolay Sihirbaz (`Kolay Sihirbaz` alt sekmesi):** Hiç bellek veya tersine mühendislik bilgisi olmayan kullanıcılar için 4 adımlı rehberli akış: *(1)* Varsayılan **Oto (Hepsi)** (`UInt16` / `UInt32` / `Float32` / `Float64`, hizasız 1-bayt adımlı tarama) + tek tık **"Otomatik HP + LocalPlayer Bul"** (`HpValueType` otomatik kaydedilir), yanlış filtreleme sonrası anında geri dönmek için **`Geri Al`** ve şifreli/ölçekli sunucu canı için **`Bilinmeyen İlk → Değişti`** akışı → *(2)* **3-seviyeli otomatik Pointer Zinciri Tarayıcı** (`[+XY]` / `[+Max]` doğrulama etiketleriyle statik `LocalPlayer + PlayerChain + OffHP` bulur) → *(3)* **Snapshot / Hareket Yakalayıcı (`4096 B`)** ve konum ayrı bir yapıdaysa **`Ayrı X/Y Tara (Yürüyerek Konum Bul)`** (`CoordBase` + `CoordChain`) → *(4)* **`EntityListBase` Otomatik Bulucu** (ayrı `CoordBase` desteği ve kaydetmeden önce canlı okuma uyarısı dahil).
  * **Gelişmiş Tarayıcı (`Gelişmiş Tarayıcı` alt sekmesi):** `2.000.000` aday kapasiteli **`UInt32` / `Float32` / `Oto (Hepsi)` / `UInt16` / `Float64`** tarayıcı, `Geri Al` adımı, **"Bilinmeyen İlk" (Unknown Initial Value)** anlık görüntü (x86'da 768 MB / x64'te 1536 MB'a kadar) taraması ve bağımsız `1–5` seviyeli statik pointer zinciri bulucu (`LocalPlayer` / `TargetVID` / `Coord` / `ManaBase` atamalı).
  * **Yapı İnceleyici (`Yapı İnceleyici` alt sekmesi):** `512 / 1024 / 2048 / 4096 B` yapı inceleme, **Snapshot Al + Değişim / X-Y Adayı / HP Adayı / Hız (~1.0)** filtreleri (kilitli liste dondurma destekli) ve `[+]` menüsüyle tüm ofsetlere (`OffMP`, `OffMaxMP`, `OffType`, `OffIsDead`, `OffAttackSpeed`, `OffWallhack`) tek tıkla atama.
* **Bağımsız HP/Konum Telemetrisi & Canlı Teşhis (`BotLogic.h` + `Bot.cpp`):**
  * HP (`HpValueType` ile `UInt32`/`Float32`/`UInt16`/`Float64`) ve Konum (`LocalPlayer` veya ayrı `CoordBase`) birbirinden **bağımsız** okunur; yalnızca biri yanlışsa diğerini gizlemez ve `Kontrol` / Adım 3–4 üzerinde tam olarak hangi alanın eksik ya da geçersiz olduğunu (`Teşhis: ...`) açıklar.
* **Tam Kapsamlı Otomasyon Özellikleri (`BotLogic.h` + `Bot.cpp`):**
  * **Oto Kasma (`autoFarm`) + Hedef Önceliği:** Canavar, Metin Taşı ve Boss hedeflerini filtreler; `En Yakın`, `Önce Metin Taşı`, `Önce Boss`, `Önce Metin & Boss` önceliği sunar ve isteğe bağlı hedefe adım adım yaklaşır.
  * **Toplu Çekme & Alan İçi Çoklu Vuruş (AoE):** Yarıçap içindeki mobları karakterin önüne toplar (Metin taşları hariç tutulabilir) ve `Etki Alanı Yarıçapı` içindeki tüm hedefler arasında `TargetVID` kilitlemesini döngüyle kaydırarak toplu vuruş sağlar.
  * **HP / Mana (SP) Potu + Pot Bitince Durdurma:** Ardışık pot denemelerine rağmen HP yükselmiyorsa potların bittiğini algılayıp saldırıyı, çekmeyi ve oto kasmayı güvenli şekilde durdurur.
  * **Öldüğünde Yeniden Kalkma & İyileşip Devam Etme:** Ölüm algılayınca saldırıyı durdurur, gecikme sonrası kalkma tuşunu basar, kalktıktan sonra hedef HP yüzdesine kadar pot basar ve HP dolunca saldırıya devam eder.
  * **4 Slotlu Skill Rotasyonu & Oto Alan İtem Toplama:** Her biri bağımsız bekleme süreli 4 yetenek slotu ve düşen eşya toplama tuş makrosu.
  * **Vuruş Hızı Arttırma & Wallhack:** Yapılandırılan `OffAttackSpeed` ve `OffWallhack` ofsetleriyle kontrollü yazma ve geri yükleme; ek olarak saldırı tuş aralığı optimizasyonu.
  * **Etkileşimli Harita Radar & Teleport (`Radar` Sekmesi):** Canavar / Metin / Boss renk kodları, imleç koordinat önizleme ve **haritada tıklanan noktaya veya girilen X/Y koordinatına teleport**.
  * **Oto Mesaj Makrosu:** Bloklamayan zamanlayıcı ile periyodik Unicode sohbet mesajı gönderimi.

---

## 2. Nasıl Çalışır? (Teknik Akış ve Durum Makineleri)

### Ana Döngü (`Main.cpp` → `GameAutomationEngine::Tick`)

1. **Başlangıç:** `Bot.exe` açılır, kendi klasöründeki `offsets.ini` varsa yüklenir.
2. **Süreç Takibi (1000 ms / 500 ms):** Hedef süreç (`ProcessName`) taranır. Çoklu istemci açıksa **`İstemci Seç`** listesinden PID seçilebilir.
3. **Bağlantı ve Profil Yükleme:** `Attach()` başarılı olduğunda:
   * Hedef mimari (`x86`/`x64`) ve erişim seviyesi (`R/W` veya `Salt Okunur`) tespit edilir.
   * `ReadModuleFingerprint()` çalıştırılarak `profiles/` altında eşleşen istemci profili varsa otomatik yüklenir.
4. **Kare Başı İşleme (`Tick`):**
   * `UpdatePlayerAndEntities`: `Tarama Aralığı` (`scanIntervalMs`, varsayılan `40 ms`) dolunca oyuncunun `HP`, `MaxHP`, `MP`, `MaxMP`, `PosX`, `PosY`, `IsDead` değerleri ve etraftaki varlık listesi tek toplu bellek okumasıyla (`EntitySliceLayout`) çekilir.
   * **Durum Makineleri Güncellenir:**
     * **Ölüm Kurtarma (`StepDeathRecovery`):** `Alive` → `DeadWaiting` (kalkma tuşu) → `RecoveringHP` (HP `Devam HP Eşiği`ne gelene kadar sadece pot) → `Alive` (saldırıya devam).
     * **Pot Bitiş Koruması (`PotionDepletionTracker`):** Her HP potu denemesinde önceki HP ile karşılaştırma yapılır. Ardışık `Boş Pot Deneme Limiti` kadar artmama tespit edilirse `outOfPots = true` olur ve saldırı durdurulur.
   * `ProcessMemoryMods`: `Wallhack` ve `Vuruş Hızı` ofsetleri aktifse uygular, kapatıldığında eski/varsayılan değerini belleğe geri yazar.
   * `ProcessAutomation`: Potlar, AoE/tekli `TargetVID` kilitleme + saldırı, alan toplama, 4 slotlu skill rotasyonu ve oto mesaj sırayla çalıştırılır.
   * `StepValueScan` / `StepPointerScan` / `StepEntityListScan`: Tarama ve pointer zinciri analizi sırasında arayüz donmasın diye her karede en fazla **12 ms** bütçe kullanarak 1 MB bloklar halinde artımlı bellek taraması yürütür.

### Tuş ve Mesaj Gönderimi (Bloklamayan Kuyruk)

`Bot.cpp`, `Sleep()` kullanmadan `m_pendingKeyReleases` kuyruğuyla tuşları basılı tutup bırakır:
* **Arka Plan (`PostMessageW`):** Oyun penceresi arka planda veya simge durumunda değilken doğrudan pencereye `WM_KEYDOWN` / `WM_KEYUP` (ve sohbet için `WM_CHAR`) gönderir.
* **Ön Plan (`SendInput`):** Yalnızca oyun penceresi odaklanmış (`GetForegroundWindow() == hwnd`) durumdayken donanım tarama kodu (`KEYEVENTF_SCANCODE`) ve `KEYEVENTF_UNICODE` gönderir.

---

## 3. Ne Yapılmalı? (Kurulum, Derleme ve İlk Ayarlar)

### Adım 1: İndirme ve Derleme (Windows + Visual Studio)

* Repoyu tek parça arşiv olarak indirmek isterseniz doğrudan kök dizindeki **[`M2Bot.zip`](M2Bot.zip)** paketini indirip klasöre çıkarabilirsiniz (içerisinde tüm C++20 kaynak kodları, Dear ImGui dosyaları, `Bot.slnx`, `offsets.example.ini`, `README.md` ve görseller yer alır; çalıştırılabilir `.exe` için Windows üzerinde aşağıdaki Visual Studio adımıyla derleme gerekir).

1. `Bot/Bot/Bot.slnx` dosyasını Visual Studio ile açın.
2. **Çözüm Platformu** olarak hedef oyunun mimarisini seçin:
   * Çoğu Metin2 istemcisi **32-bit** olduğu için **Win32 (`x86`)** önerilir.
   * 64-bit istemcilerde **x64** seçin.
3. `Release` yapılandırmasında derleyin. Çıktı: `Bot/Bot/bin/<Platform>/Release/Bot.exe`.

### Adım 2: İlk Çalıştırma ve Yönetici İzni

* Sadece HP/MP okuma, Radar ve tuş basma için normal kullanıcı yetkisi çoğu zaman yeterlidir.
* **Çekme (Magnet), AoE `TargetVID` kilitleme, Teleport, Wallhack ve Bellek Vuruş Hızı** gibi belleğe yazma özellikleri için `Bot.exe`'ye sağ tıklayıp **Yönetici olarak çalıştır** seçin.
* `Bot/Bot/offsets.example.ini` dosyasını `Bot.exe` ile aynı klasöre **`offsets.ini`** adıyla kopyalayın.

### Adım 3: Sıfır Bilgiyle Ofset Bulma (`Tarayıcı -> Kolay Sihirbaz`)

Cheat Engine veya tersine mühendislik bilmeden tüm ofsetleri bulmak için **`Tarayıcı -> Kolay Sihirbaz`** sekmesindeki 4 adımı sırayla izleyin (her adım tamamlandığında başlığında yeşil **`[Tamam]`** etiketi görünür):

1. **Süreç Bağlantısı:** **Ofsetler & Ayarlar** sekmesinde `Süreç Adı` alanının oyun exe/bin adıyla (ör. `metin2client.bin`) aynı olduğundan emin olup **Uygula**'ya basın. Üstte `Bağlı: ...` yazısını görmelisiniz.
2. **Adım 1 & 2 (Tek Tık Otomatik Keşif) — İlk Değeri Verin, Gerisini Bot Bulsun:**
   * Varsayılan **`Oto (Int+Float)`** tipi hem tam sayı hem ondalıklı HP kullanan sunucuları tek seferde tarar.
   * Oyundaki mevcut veya **Full HP** değerinizi (ör. `2872`) yazıp yeşil **`Otomatik HP + LocalPlayer Bul (Tek Tık)`** butonuna basın.
   * Başka hiçbir butona basmadan **oyunda 1–2 vuruş hasar alıp can yenilenirken birkaç saniye bekleyin**:
     * Bot canlı bellek izleme ile can düşüş + yenilenme örüntüsünü, bellek hizalamasını ve hemen yanındaki sabit `MaxHP` kardeş alanını (`±64 B`) puanlayarak gerçek **`HP`** ve **`MaxHP`** adreslerini otomatik yakalar (sürekli titreyen arayüz/zamanlayıcı değerlerini eler).
     * Ardından kendisi `1–3` seviyeli yazılabilir statik pointer taramasını ve **~600 ms çoklu örnekleme kararlılık doğrulamasını (`[SABİT]` / `[OYNAK]`)** çalıştırır; ilk aday oynak veya geçici döngü pointer'ı çıkarsa yedek adaylara otomatik geçer ve yalnızca **`[SABİT]`** doğrulanan **`LocalPlayer`**, **`PlayerChain`**, **`OffHP`** ve **`OffMaxHP`** alanlarını atar!
   * *(İsteğe bağlı manuel yöntem:* **`İlk Tara`** sonrası **`Daralt (Tam)`**, **`Azaldı`**, **`Arttı`**, **`Değişti`** veya sabit `MaxHP` için **`Aynı`** butonlarıyla kendiniz daraltıp **`HP Seç`** -> **`LocalPlayer Pointer Bul`** -> **`[SABİT]`** satırı **`LP Ata`** adımlarını kullanabilirsiniz.)
3. **Adım 3 — `MaxHP`, `X`, `Y`, `VID` ve `MP` (Hareket Yakalayıcı & `Ayrı X/Y Tara`):**
   * *(Otomatik keşif kullanıldıysa `Snapshot` hazırdır; yoksa önce **`1. Snapshot Al`** butonuna basın.)*
   * Oyunda birkaç adım yürüyüp **`2. Yürüdüm -> X/Y Bul`**'a basın. Sadece gerçek harita koordinatı gibi değişen float alanları listelenir; **`X`** ve **`Y`** butonlarıyla atayın.
   * Konum ayrı bir yapıdaysa **`Ayrı X/Y Tara`** bölümünde **`1. Tara`** -> oyunda yürüyüp **`2. Yürüdüm`** -> **oyunda sabit durup `3. Sabit Durdum`** adımlarıyla yalnızca dururken sabit kalan gerçek `(X, Y)` çiftini bırakın; ardından **`Pointer Bul`** ile otomatik **`[SABİT]`** `CoordBase` atayın.
   * **`MaxHP Adayı`** butonundan **`HP`**, **`Max`**, **`VID`** ve **`MP`** alanlarını tek tıkla atayın. (`Yapı İnceleyici` alt sekmesindeki **`+`** menüsüyle `OffType`, `OffIsDead`, `OffAttackSpeed` ve `OffWallhack` da atanabilir.)
4. **Adım 4 — Canavar Listesi (`EntityListBase`) Bul & Kaydet:**
   * **`EntityListBase Otomatik Bul`** butonuna basın. Bot karakterinizi ve etraftaki canlı varlıkları içeren statik listeyi (gerekirse 1 seviye yönetici zinciriyle `EntityListChain`) otomatik bulur.
   * **`EL Ata`** (isteğe bağlı olarak alttaki **`VID ... Tara`** butonlarıyla `TargetVIDOffset`) sonrası **`Tüm Ofsetleri Kaydet (offsets.ini + Profil)`** butonuna basın. Artık aynı oyun derlemesi her açıldığında `profiles/` altından ofsetler **otomatik yüklenecektir**.

---

## 4. Sekmeler ve Tüm Özelliklerin Kullanım Rehberi

### Kısayollar

| Tuş | İşlev |
| :--- | :--- |
| **`INSERT`** | Panel modunda pencereyi gizler/gösterir; Overlay modunda menüyü açar/kapatır |
| **`F10`** | **Acil Durdurma:** Tüm otomasyonu, çekmeyi, Wallhack/hız modlarını ve basılı tuşları anında durdurur |

### 1. `Kontrol` Sekmesi

<img src="docs/images/tab_kontrol.png" alt="Kontrol Sekmesi" width="380" />

* **Üst Telemetri:** Yeşil/sarı/kırmızı `HP` çubuğu, mavi `MP` çubuğu (ofset girilmişse), koordinat, en yakın/öncelikli hedef `[Kategori]`, menzil/etki alanı sayacı ve canlı durum uyarıları (`Pot tükendi!`, `Ölü`, `Kalkıyor`).
* **Bölüm 1 — Oto Kasma, Metin/Boss & Alan Vuruşu:**
  * `Oto Kasma`: Hedef önceliği + saldırı + kurtarma döngüsünü çalıştırır.
  * `Alan İçi Çoklu Vuruş (AoE)`: Etki alanı yarıçapı içindeki tüm canlı moblara sırayla `TargetVID` kilitleyip vurur.
  * `Canavarlar / Metin Taşları / Bosslar` + `Hedef Önceliği`: Sadece istediğiniz türlere ve istediğiniz öncelikte saldırır.
  * `Uzak Metin/Boss'a Yaklaş (Adım)`: Öncelikli hedef menzil dışındaysa adım boyuyla yanına yaklaşır.
* **Bölüm 2 — HP / Mana Potu, Ölüm Kurtarma & Skill:**
  * `Oto Pot (HP)` + `Pot Bitince Saldırıyı Durdur`: HP belirlenen deneme sayısı boyunca artmazsa saldırıyı durdurur; pot doldurduktan sonra **`Sıfırla & Devam`** ile devam edebilirsiniz.
  * `Oto Mana / SP Potu`: `OffMP` / `OffMaxMP` giriliyse MP eşiğinin altında mana potu basar.
  * `Öldüğünde Yeniden Kalk + HP Dolunca Devam`: Ölüm -> kalkma tuşu -> HP dolana kadar bekle & pot bas -> otomatik saldırıya dön.
  * `Çoklu Skill Rotasyonu (4 Slot)`: Her biri bağımsız aç/kapa, tuş ve saniye süreli 4 skill.
* **Bölüm 3 — Toplu Çekme, Alan Toplama, Hız & Wallhack:**
  * `Toplu Çekme / Demet Yap`: Moblara `Ön Mesafe (X)` / `Yan Mesafe (Y)` koordinatı yazar; `Metin Taşlarını Çekme Hariç Tut` ile taşları yerinde bırakır.
  * `Oto Alan Düşen İtem Toplama`: Bağımsız bekleme süreli eşya toplama.
  * `Vuruş Hızı Arttırma`: `OffAttackSpeed` varsa bellek değerini günceller; ayrıca tuş saldırı aralığını hızlandırır.
  * `Wallhack`: `OffWallhack` tanımlıysa engel geçiş baytını uygular.
* **Bölüm 4 — Oto Mesaj (Sohbet Makrosu):**
  * Mesaj metni ve saniye aralığı belirleyip otomatik veya `Şimdi Mesaj Gönder` ile tek seferlik gönderim yapabilirsiniz.

### 2. `Radar` Sekmesi (Etkileşimli Harita & Teleport)

<img src="docs/images/tab_radar.png" alt="Radar ve Harita Teleport Sekmesi" width="380" />

* **Renk Kodları:** Yeşil = Karakter, Sarı = Seçili Öncelikli Hedef, Mavi = Metin Taşı, Mor = Boss, Kırmızı = Canavar, Turkuaz `+` = Son Teleport Noktası.
* **Tıklayarak Teleport:** İmleci radar üzerinde gezdirince dünya `(X, Y)` koordinatı görünür. **`Tıklayınca Işınlan`** işaretliyken harita üzerinde tıkladığınız yere (veya sağ taraftaki `X` / `Y` kutularından **`Koordinata Işınlan`** butonuyla) karakter ışınlanır.
* **Canlı Varlık Tablosu:** Yakındaki hedeflerin `VID`, `HP`, `Mesafe` ve `Kategori` (`Canavar`, `Metin`, `Boss`) bilgilerini listeler.

### 3. `Tarayıcı` Sekmesi (Kolay Sihirbaz, Gelişmiş Tarayıcı & Yapı İnceleyici)

<p float="left">
  <img src="docs/images/tab_tarayici.png" alt="Kolay Sihirbaz" width="280" />
  <img src="docs/images/tab_tarayici_gelismis.png" alt="Gelişmiş Değer ve Pointer Tarayıcı" width="280" />
  <img src="docs/images/tab_yapi.png" alt="Snapshot Karşılaştırmalı Yapı İnceleyici" width="280" />
</p>

* **`Kolay Sihirbaz`:** Hiç ofset bilgisi olmadan 4 adımda (`HP Bul` → `LocalPlayer Pointer Zinciri` → `Hareket Yakalayıcı ile MaxHP/X/Y/VID` → `EntityListBase Otomatik Bul & Kaydet`) botu tamamen hazırlar.
* **`Gelişmiş Tarayıcı`:** `2.000.000` sonuç kapasiteli **`UInt32` / `Float32` / `Oto (Int + Float)`** tarayıcı, **"Bilinmeyen İlk"** anlık bellek yakalama ve `1–5` seviyeli bağımsız **Pointer Zinciri Tarayıcı** (`TargetVIDOffset` / `LocalPlayer` / `CoordBase` / `ManaBase`) sunar.
* **`Yapı İnceleyici`:** `512 / 1024 / 2048 B` yapı alanlarını canlı okur; **Snapshot Al**, **Değişenler**, **X/Y Adayı**, **HP/Max Adayı**, **Hız (≈1.0)** filtreleri ve `[+]` menüsüyle tüm ofsetleri (`OffMP`, `OffMaxMP`, `OffType`, `OffIsDead`, `OffAttackSpeed`, `OffWallhack`) atar.

### 4. `Ofsetler & Ayarlar` Sekmesi

<img src="docs/images/tab_ofsetler.png" alt="Ofsetler ve Ayarlar Sekmesi" width="380" />

* Üstte bağlı istemcinin **İstemci Kimliği (`TimeDateStamp_SizeOfImage`)** ve profil durumu görünür.
* `Tuş Yöntemi` (`Arka Plan PostMessage` / `Ön Plan SendInput`), `Şeffaf Overlay Modu`, `Her Zaman Üstte`, `Tarama Aralığı` ve tüm hex ofsetler buradan düzenlenir.
* Otomasyon eşikleri, tuş atamaları, yetenek slotları ve pencere tercihleri **`settings.ini`** dosyasına kaydedilir (program kapanışında otomatik kaydedilir, açılışta yüklenir). Güç/saldırı/hack anahtarları (`Oto Kasma`, `Çekme`, `Wallhack`, `Vuruş Hızı`) güvenlik gereği açılışta kapalı başlar.

### 5. `Günlük` Sekmesi
* Bağlantı, profil yükleme, ölüm/kalkma, pot bitişi, teleport ve ofset değişikliklerini zaman damgasıyla gösterir.

---

## 5. `offsets.ini` ve Otomatik Profil Referansı

| Anahtar | Bölüm | Açıklama |
| :--- | :--- | :--- |
| `ProcessName` | `[Target]` | Hedef oyun süreci (ör. `metin2client.bin`) |
| `LocalPlayer` / `LocalPlayerModule` / `PlayerChain` | `[Addresses]` | Oyuncu taban RVA'sı, opsiyonel DLL adı ve pointer zinciri (`0x10, 0x4`) |
| `CoordBase` / `CoordBaseModule` / `CoordChain` | `[Addresses]` | *(Opsiyonel)* Konum (`X`/`Y`) ayrı bir yapıdaysa konum tabanı RVA'sı, DLL'i ve zinciri |
| `ManaBase` / `ManaBaseModule` / `ManaChain` | `[Addresses]` | *(Opsiyonel)* SP/Mana ayrı bir yapıdaysa taban RVA'sı, DLL'i ve zinciri |
| `EntityListBase` / `EntityListModule` / `EntityListChain` | `[Addresses]` | Varlık listesi işaretçisinin modül RVA'sı, opsiyonel DLL'i ve yönetici zinciri (`0x18`) |
| `EntityListMode` / `EntityListStride` / `EntityListSlotOffset` | `[Addresses]` | Liste tipi (`0=Array`, `1=MSVC std::map`, `2=MSVC std::unordered_map`), strided tablo adımı ve pointer yuvası |
| `TargetVIDOffset` / `TargetVIDModule` / `TargetVIDChain` | `[Addresses]` | Seçili hedef VID adresi, opsiyonel DLL'i ve pointer zinciri |
| `HpValueType` / `MpValueType` | `[EntityOffsets]` | HP ve opsiyonel ayrı SP bellek veri tipi (`0=UInt32`, `1=Float32`, `2=UInt16`, `3=Float64`, `4=ASCII Metin`, `MpValueType=-1` → HP ile aynı) |
| `OffHP` / `OffMaxHP` | `[EntityOffsets]` | Can ve maksimum can ofseti |
| `OffMP` / `OffMaxMP` | `[EntityOffsets]` | Mana (SP) ve maksimum mana ofseti (opsiyonel) |
| `OffVID` | `[EntityOffsets]` | Varlık benzersiz kimlik (VID) ofseti |
| `OffPosX` / `OffPosY` | `[EntityOffsets]` | Oyuncu dünya X ve Y koordinat ofsetleri (`float`) |
| `EntityOffPosX` / `EntityOffPosY` | `[EntityOffsets]` | *(Opsiyonel)* Varlık yapısındaki X/Y ofseti oyuncununkinden farklıysa kullanılır (`0` = `OffPosX/Y`) |
| `OffType` / `OffIsDead` | `[EntityOffsets]` | Varlık tipi (`uint32`) ve ölüm bayrağı (`uint8`) |
| `OffAttackSpeed` / `OffWallhack` | `[EntityOffsets]` | Vuruş hızı (`float`) ve wallhack baytı (`uint8`) ofsetleri |
| `EntityCount` | `[Scan]` | Taranacak maksimum varlık slotu (`1`–`4096`) |
| `FilterByType` | `[Scan]` | `1` ise varlıkları `MonsterTypeId` / `MetinTypeId` / `BossTypeId` ile filtreler |
| `MonsterTypeId` / `MetinTypeId` / `BossTypeId` | `[Scan]` | Sunucuya göre varlık tip kimlikleri (hex) |
| `BossMinMaxHP` | `[Scan]` | `> 0` ise `MaxHP >= BossMinMaxHP` olan hedefleri otomatik `Boss` sayar |
| `WallhackOnValue` / `WallhackOffValue` | `[Scan]` | Wallhack açık/kapalı iken yazılacak bayt değeri (varsayılan `1` / `0`) |

---

## 6. Nelere Dikkat Edilmeli? (Güvenlik, Stabilite ve Performans)

1. **Mimari Eşleşmesi:** 32-bit istemciye 32-bit (`Win32`), 64-bit istemciye 64-bit (`x64`) derleme ile bağlanmanız önerilir (`Memory.h` x64 derlemeden WOW64 x86 okumayı da destekler, ancak Toolhelp modül taraması eşleşen mimaride en kararlıdır).
2. **Ofsetleri Sıfır Bırakmayın:** `OffWallhack`, `OffAttackSpeed`, `OffMP` veya `TargetVIDOffset` değerleri `0x0` iken sistem o alana bellek yazması yapmaz; yalnızca geçerli ofset tanımlıysa yazar. Yine de yanlış bir ofset girmek oyun istemcisinin beklenmedik davranışına veya çökmesine yol açabilir.
3. **Aşırı Teleport, Çekme ve Vuruş Hızı Değerleri:**
   * Haritada tek adımda çok uzak koordinata teleport olmak veya `Adım Boyu` / `Vuruş Hızı` çarpanını çok yüksek (`5x–10x`) tutmak oyun sunucusu tarafından geri atma (rubberband), senkron bozulması veya bağlantının kesilmesine neden olabilir.
   * `Uzak Metin/Boss'a Yaklaş` açıkken adım boyunu makul (`250–400`), `Çekim Mesafesi`ni görüş menziliyle uyumlu (`1500–3000`) tutun.
4. **Pot Bitince Durdurma Eşikleri:** Sunucu gecikmesi yüksekse pot bastıktan hemen sonra HP güncellenmeyebilir. Yanlış alarm almamak için `HP Pot Bekleme (ms)` değerini `500–800 ms`, `Boş Pot Deneme Limiti`ni en az `4–6` bırakın.
5. **Yönetici İzni Gerekliliği:** Yazma işlemi yapmayan özelliklerde gereksiz yönetici izni gerekmez; ancak `Çekme`, `TargetVID`, `Teleport`, `Wallhack` ve `OffAttackSpeed` için yönetici izni şarttır.
6. **Acil Durumlarda `F10`:** Karakter takılırsa, yanlış pencereye mesaj yazmaya başlarsa veya anında durdurmak isterseniz **`F10`** tuşuna basın.

---

## 7. Sorun Giderme — "Ne Olursa Ne Yapılır?"

| Karşılaşılan Durum | Olası Neden | Ne Yapılmalı? |
| :--- | :--- | :--- |
| **`Salt okunur mod` uyarısı çıkıyor; çekme / teleport / target lock çalışmıyor** | `Bot.exe` normal kullanıcı yetkisiyle açılmış veya oyunun erişim izni kısıtlı | `Bot.exe`'yi kapatıp **Yönetici olarak çalıştır** ile yeniden açın ve **`Yeniden Bağlan`**'a basın. |
| **`Bağlı` görünüyor ama `HP: -- / --` veya `Konum: --, --` yazıyor** | Yanlış aday (ör. arayüz/HUD HP kopyası, sahte koordinat) seçilmiştir ya da bu sunucuda HP ve Konum ayrı bellek yapılarındadır (`CoordBase` gerekli) | `Kontrol` altındaki **`Teşhis:`** satırına bakın. Adım 2'de **`[+XY] [+Max] [SABİT]`** etiketli zinciri seçin, HP 16-bit/float ise `Ofsetler -> HP Veri Tipi`'ni kontrol edin ve konum `LocalPlayer` içinde çıkmıyorsa Adım 3'teki **`Ayrı X/Y Tara`** ile yürüyüp **`CoordBase`** atayın. |
| **Can/konum sabitken `Kontrol` sekmesinde HP veya X/Y sürekli değişiyor (titriyor)** | Tarayıcı geçici/döngüsel bir taban pointer'ı (her karede başka nesneye/sayaca bakan) veya zamanlayıcı/kamera alanını yakalamış | `Teşhis:` satırında `Taban adresi sürekli değişiyor` uyarısı varsa Adım 2'de **`[OYNAK]`** yerine en üstteki **`[SABİT]`** pointer zincirini seçin; `Ayrı X/Y Tara` içinde yürüyüp `2. Yürüdüm` yaptıktan sonra oyunda kıpırdamadan **`3. Sabit Durdum`** butonuna basıp **`[Sabit]`** adayı seçin. |
| **Oyun güncellendi veya başka sunucuya geçildi, tüm veriler bozuldu** | Yeni istemci derlemesinin bellek düzeni değişmiştir | `Tarayıcı` ile yeni ofsetleri bulun ve `Ofsetler & Ayarlar`dan **"Bu İstemci İçin Otomatik Profil Kaydet"** butonuna basın. Eski sunucuya dönerseniz eski profil otomatik yüklenir. |
| **`DURUM: Pot tükendi! Saldırı durduruldu.` uyarısı çıktı** | Gerçekten HP potu bitti VEYA `Pot Tuşu` yanlış slotta / sunucu gecikmesinden erken tetiklendi | Çantanızı kontrol edip pot ekleyin veya `HP Pot Tuşu`'nu doğrulayın; `Boş Pot Deneme Limiti`'ni artırın ve arayüzdeki **`Sıfırla & Devam`** butonuna basın. |
| **Karakter ölünce yeniden kalkmıyor** | `Öldüğünde Yeniden Kalk` kapalı, `Kalkma Tuşu` uyumsuz veya oyun sadece fare tıklaması bekliyor | `Kontrol -> Bölüm 2` altından özelliği açın, `Kalkma Tuşu`'nu (`Enter` / `Space`) deneyin. Oyun içi dirilme gecikmesi uzunsa `Kalkma Gecikmesi`'ni `3000–5000 ms` yapın. |
| **Karakter kalktı ama hiç saldırmıyor** | `Devam HP Eşiği` (ör. `%85`) henüz dolmamış veya pot bitiş koruması tetiklenmiş | Üstteki durum satırına bakın: `HP dolana kadar pot basılıyor` yazıyorsa pot basmasını bekleyin (veya `Devam HP Eşiği`ni düşürün). `Pot tükendi` yazıyorsa **`Sıfırla & Devam`**'a basın. |
| **Canavarlar yerine NPC'lere/oyunculara yöneliyor** | `Tip Filtresi (OffType ile)` kapalı veya `MonsterTypeId` / `MetinTypeId` yanlış | `Ofsetler & Ayarlar`dan `OffType` değerini girin, `Tip Filtresi`'ni açın ve Canavar/Metin/Boss ID'lerini tanımlayın. |
| **Metin taşlarını da çekmeye çalışıp bozuyor** | `Metin Taşlarını Çekme Hariç Tut` kapalı veya `MetinTypeId` tanımlı değil | `Kontrol -> Bölüm 3` altından **`Metin Taşlarını Çekme Hariç Tut`** kutusunu işaretleyin ve `OffType` / `MetinTypeId` değerlerini girin. |
| **Arka planda oyun tuşları ve oto mesaj işlemiyor** | Oyun penceresi odak dışı `PostMessageW` mesajlarını yoksayıyor olabilir | `Ofsetler & Ayarlar` sekmesinden `Tuş Yöntemi`ni **`Ön Plan (SendInput)`** yapın (oyun penceresi ön plandayken çalışır). |
| **Değer Tarayıcı `Sonuç limiti (2.000.000) doldu` uyarısı veriyor** | Çok yaygın bir değer (ör. `0` veya `100`) arandı | Uyarı normaldir; oyunda aradığınız değeri değiştirin (hasar alın / hareket edin), **`Sonraki`** veya **`Daralt`** (`Değişti`, `Azaldı`, `Tam`) ile daraltın. |
| **Overlay modunda arka plandaki oyuna tıklanmıyor** | Menü penceresi oyun ekranının tam üstünü kapatıyor veya açık bir açılır liste var | **`INSERT`** tuşuyla overlay menüsünü geçici gizleyin veya menü başlığından kenara sürükleyin. |

---

## 8. Geliştirici Notları ve Birim Testleri

Platformdan bağımsız tüm mantık (`Offsets.h`, `BotLogic.h`) Windows SDK gerektirmeden herhangi bir C++20 derleyicisiyle doğrudan test edilebilir:

```bash
g++ -std=c++20 -Wall -Wextra -Wpedantic -Werror -O2 tests/test_bot_logic.cpp -o test_bot_logic
./test_bot_logic
```

**Test Kapsamı:**
* Hex ve pointer zinciri ayrıştırma / biçimlendirme (`Offsets.h`, `EntityListChain` dahil)
* UTF-8 / Türkçe karakterli dosya yolları (`Masaüstü` dahil) ve `profiles/` otomatik dizin oluşturma + INI gidiş-dönüş doğrulaması
* `Bot/Bot/offsets.example.ini` şablon doğrulaması
* Cooldown zamanlayıcıları, ölü karakter pot koruması, HP/MP yüzde hesapları ve `EntitySliceLayout` toplu okuma ofset çıkarımı
* Canavar / Metin / Boss sınıflandırması, öncelik sıralaması ve AoE etki alanı döngü seçimi
* Pot bitiş koruması, ölüm → yeniden kalkma → iyileşme → devam etme durum makinesi
* Etkileşimli radar piksel → dünya koordinatı dönüşümü ve adım yaklaşma matematiği
* Artımlı değer tarama (`UInt32` / `Float32`, **Bilinmeyen İlk** fark tarama `ScanBufferUnknownDiff`, 32/64-bit ters-BFS pointer eşleştirme `FindPointerMatchesInBuffer`, karmaşıklık puanlama, varlık tutarlılık filtresi `IsPlausibleEntityRecord`) ve snapshot karşılaştırmalı Yapı İnceleyici çözümlemesi (`DecodeStructRows`)
