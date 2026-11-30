# M2Bot — Kapsamlı External C++20 Otomasyon, Bellek Tarayıcı ve DirectX 11 Overlay

![Platform](https://img.shields.io/badge/Platform-Windows%20(x86%20%2F%20x64)-blue)
![Language](https://img.shields.io/badge/Language-C%2B%2B20-orange)
![Graphics](https://img.shields.io/badge/Overlay-DirectX%2011%20%2B%20ImGui%201.93-green)
![Architecture](https://img.shields.io/badge/Mode-External%20Memory-red)

**M2Bot**, Metin2 istemcisi (`metin2client.bin` veya özel süreç adı) için **DLL enjeksiyonu olmadan (External)** geliştirilmiş C++20 tabanlı bir otomasyon, dahili bellek tarayıcı ve DirectX 11 + Dear ImGui kontrol paneli / şeffaf oyun içi overlay uygulamasıdır.

> **Önemli İlke:** Projede hiçbir canlı sunucuya ait **sabit (hardcoded) bellek adresi bulunmaz**. Tüm adres ve yapı ofsetleri `offsets.ini`, `profiles/` klasörü veya program içindeki **Tarayıcı (Değer Tarayıcı + Yapı İnceleyici)** sekmesi aracılığıyla dinamik olarak tanımlanır.

### Arayüz Genel Önizlemesi

![M2Bot Arayüz Genel Önizlemesi](m2bot_ui_preview.png)
*(Soldan sağa: `Kontrol`, etkileşimli `Radar & Teleport` ve dahili `Tarayıcı & Yapı İnceleyici` sekmeleri)*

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
│   ├── tab_tarayici.png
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
* **Dahili Değer Tarayıcı & Yapı İnceleyici (`Tarayıcı` Sekmesi):**
  * Harici program açmadan `UInt32` (HP, MaxHP, MP, VID) ve `Float32` (PosX, PosY) taraması (`Tam`, `Değişti`, `Aynı`, `Arttı`, `Azaldı`) yapar.
  * Ana modül içindeki statik adresleri yeşil vurgular (`+0xRVA`), tek tıkla **`LP`** (`LocalPlayer`), **`EL`** (`EntityListBase`) veya Yapı İnceleyici üzerinden **`HP`**, **`Max`**, **`MP`**, **`X`**, **`Y`**, **`VID`** ataması yapar.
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
   * `StepValueScan`: Değer tarayıcı açıksa UI donmasın diye her karede en fazla **12 ms** bütçe kullanarak 1 MB bloklar halinde artımlı tarama yapar.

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

### Adım 3: Dahili `Tarayıcı` ile Hızlı Ofset Bulma (İlk Kurulum)

Ofsetleri bilmiyorsanız harici araç açmadan şu sırayı izleyin:

1. **Süreç Adı:** **Ofsetler & Ayarlar** sekmesinde `Süreç Adı` alanının oyun exe/bin adıyla (ör. `metin2client.bin`) aynı olduğundan emin olup **Uygula**'ya basın. Üstte `Bağlı: ...` yazısını görmelisiniz.
2. **HP Adresini Bulma:**
   * **`Tarayıcı`** sekmesine geçin.
   * Tip: `UInt32 (HP/VID)` seçin, oyundaki mevcut canınızı (ör. `7420`) yazıp **İlk Tara**'ya basın.
   * Oyunda hasar alın veya pot basın; yeni HP değerini yazıp **Sonraki Tarama** (`Tam` veya `Azaldı`/`Arttı`) ile sonucu 1–2 adrese düşürün.
3. **Yapı Ofsetlerini Tek Tıkla Atama:**
   * Bulunan sonucun yanındaki **`İncele`** butonuna basın. Alt tarafta **Yapı İnceleyici** açılır.
   * Aynı tabloda gördüğünüz HP değerinin satırında **`HP`**, hemen altındaki MaxHP satırında **`Max`**, MP satırında **`MP`**, hareket ettikçe değişen X/Y float satırlarında **`X`** ve **`Y`**, VID satırında **`VID`** butonlarına basın.
4. **Statik Taban Adresi (`LP` / `EL`) & Profil Kaydı:**
   * Tarayıcıda yeşil renkte (`+0x...` RVA) görünen adreslerde **`LP`** (`LocalPlayer`) veya **`EL`** (`EntityListBase`) butonlarıyla ana işaretçiyi atayın.
   * İşiniz bitince **`Ofsetler & Ayarlar`** sekmesine gidip **Kaydet (offsets.ini)** ve ardından **"Bu İstemci İçin Otomatik Profil Kaydet (profiles/)"** butonuna basın.
   * Artık aynı oyun derlemesi her açıldığında `profiles/` altından ofsetler **otomatik yüklenecektir**.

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

### 3. `Tarayıcı` Sekmesi

<img src="docs/images/tab_tarayici.png" alt="Dahili Değer Tarayıcı ve Yapı İnceleyici" width="380" />

* Üstte artımlı **Değer Tarayıcı**, altta canlı **Yapı İnceleyici (Struct Dissector)** bulunur.

### 4. `Ofsetler & Ayarlar` Sekmesi

<img src="docs/images/tab_ofsetler.png" alt="Ofsetler ve Ayarlar Sekmesi" width="380" />

* Üstte bağlı istemcinin **İstemci Kimliği (`TimeDateStamp_SizeOfImage`)** ve profil durumu görünür.
* `Tuş Yöntemi` (`Arka Plan PostMessage` / `Ön Plan SendInput`), `Şeffaf Overlay Modu`, `Her Zaman Üstte`, `Tarama Aralığı` ve tüm hex ofsetler buradan düzenlenir.

### 5. `Günlük` Sekmesi
* Bağlantı, profil yükleme, ölüm/kalkma, pot bitişi, teleport ve ofset değişikliklerini zaman damgasıyla gösterir.

---

## 5. `offsets.ini` ve Otomatik Profil Referansı

| Anahtar | Bölüm | Açıklama |
| :--- | :--- | :--- |
| `ProcessName` | `[Target]` | Hedef oyun süreci (ör. `metin2client.bin`) |
| `LocalPlayer` / `PlayerChain` | `[Addresses]` | Oyuncu taban RVA'sı ve opsiyonel pointer zinciri (`0x10, 0x4`) |
| `EntityListBase` | `[Addresses]` | Varlık listesi işaretçisinin modül RVA'sı |
| `TargetVIDOffset` / `TargetVIDChain` | `[Addresses]` | Seçili hedef VID adresi ve opsiyonel pointer zinciri |
| `OffHP` / `OffMaxHP` | `[EntityOffsets]` | Can ve maksimum can ofseti |
| `OffMP` / `OffMaxMP` | `[EntityOffsets]` | Mana (SP) ve maksimum mana ofseti (opsiyonel) |
| `OffVID` | `[EntityOffsets]` | Varlık benzersiz kimlik (VID) ofseti |
| `OffPosX` / `OffPosY` | `[EntityOffsets]` | Dünya X ve Y koordinat ofsetleri (`float`) |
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
| **`Bağlı` görünüyor ama `HP: -- / --` ve `Konum: --, --` yazıyor** | `LocalPlayer`, `PlayerChain`, `OffHP`, `OffMaxHP`, `OffPosX` veya `OffPosY` yanlış ya da `0x0` | `Ofsetler & Ayarlar` sekmesini kontrol edin veya **`Tarayıcı`** sekmesinden HP değerini tarayıp `Yapı İnceleyici` ile ofsetleri yeniden atayın. |
| **Oyun güncellendi veya başka sunucuya geçildi, tüm veriler bozuldu** | Yeni istemci derlemesinin bellek düzeni değişmiştir | `Tarayıcı` ile yeni ofsetleri bulun ve `Ofsetler & Ayarlar`dan **"Bu İstemci İçin Otomatik Profil Kaydet"** butonuna basın. Eski sunucuya dönerseniz eski profil otomatik yüklenir. |
| **`DURUM: Pot tükendi! Saldırı durduruldu.` uyarısı çıktı** | Gerçekten HP potu bitti VEYA `Pot Tuşu` yanlış slotta / sunucu gecikmesinden erken tetiklendi | Çantanızı kontrol edip pot ekleyin veya `HP Pot Tuşu`'nu doğrulayın; `Boş Pot Deneme Limiti`'ni artırın ve arayüzdeki **`Sıfırla & Devam`** butonuna basın. |
| **Karakter ölünce yeniden kalkmıyor** | `Öldüğünde Yeniden Kalk` kapalı, `Kalkma Tuşu` uyumsuz veya oyun sadece fare tıklaması bekliyor | `Kontrol -> Bölüm 2` altından özelliği açın, `Kalkma Tuşu`'nu (`Enter` / `Space`) deneyin. Oyun içi dirilme gecikmesi uzunsa `Kalkma Gecikmesi`'ni `3000–5000 ms` yapın. |
| **Karakter kalktı ama hiç saldırmıyor** | `Devam HP Eşiği` (ör. `%85`) henüz dolmamış veya pot bitiş koruması tetiklenmiş | Üstteki durum satırına bakın: `HP dolana kadar pot basılıyor` yazıyorsa pot basmasını bekleyin (veya `Devam HP Eşiği`ni düşürün). `Pot tükendi` yazıyorsa **`Sıfırla & Devam`**'a basın. |
| **Canavarlar yerine NPC'lere/oyunculara yöneliyor** | `Tip Filtresi (OffType ile)` kapalı veya `MonsterTypeId` / `MetinTypeId` yanlış | `Ofsetler & Ayarlar`dan `OffType` değerini girin, `Tip Filtresi`'ni açın ve Canavar/Metin/Boss ID'lerini tanımlayın. |
| **Metin taşlarını da çekmeye çalışıp bozuyor** | `Metin Taşlarını Çekme Hariç Tut` kapalı veya `MetinTypeId` tanımlı değil | `Kontrol -> Bölüm 3` altından **`Metin Taşlarını Çekme Hariç Tut`** kutusunu işaretleyin ve `OffType` / `MetinTypeId` değerlerini girin. |
| **Arka planda oyun tuşları ve oto mesaj işlemiyor** | Oyun penceresi odak dışı `PostMessageW` mesajlarını yoksayıyor olabilir | `Ofsetler & Ayarlar` sekmesinden `Tuş Yöntemi`ni **`Ön Plan (SendInput)`** yapın (oyun penceresi ön plandayken çalışır). |
| **Değer Tarayıcı `Sonuç limiti (50000) doldu` uyarısı veriyor** | Çok yaygın bir değer (ör. `0` veya `100`) arandı | Uyarı normaldir; oyunda aradığınız değeri değiştirin (hasar alın / hareket edin), tip/değeri güncelleyip **`Sonraki Tarama`** ile (`Değişti`, `Azaldı`, `Tam`) daraltın. |
| **Overlay modunda arka plandaki oyuna tıklanmıyor** | Menü penceresi oyun ekranının tam üstünü kapatıyor veya açık bir açılır liste var | **`INSERT`** tuşuyla overlay menüsünü geçici gizleyin veya menü başlığından kenara sürükleyin. |

---

## 8. Geliştirici Notları ve Birim Testleri

Platformdan bağımsız tüm mantık (`Offsets.h`, `BotLogic.h`) Windows SDK gerektirmeden herhangi bir C++20 derleyicisiyle doğrudan test edilebilir:

```bash
g++ -std=c++20 -Wall -Wextra -Wpedantic -Werror -O2 tests/test_bot_logic.cpp -o test_bot_logic
./test_bot_logic
```

**Test Kapsamı:**
* Hex ve pointer zinciri ayrıştırma / biçimlendirme (`Offsets.h`)
* UTF-8 / Türkçe karakterli dosya yolları (`Masaüstü` dahil) ve `profiles/` otomatik dizin oluşturma + INI gidiş-dönüş doğrulaması
* `Bot/Bot/offsets.example.ini` şablon doğrulaması
* Cooldown zamanlayıcıları, ölü karakter pot koruması, HP/MP yüzde hesapları ve `EntitySliceLayout` toplu okuma ofset çıkarımı
* Canavar / Metin / Boss sınıflandırması, öncelik sıralaması ve AoE etki alanı döngü seçimi
* Pot bitiş koruması, ölüm → yeniden kalkma → iyileşme → devam etme durum makinesi
* Etkileşimli radar piksel → dünya koordinatı dönüşümü ve adım yaklaşma matematiği
* Artımlı değer tarama (`UInt32` / `Float32`, RVA hesaplama, tüm daraltma modları) ve Yapı İnceleyici çözümlemesi
