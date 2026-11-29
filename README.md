# M2Bot — External C++ Otomasyon ve DirectX 11 Overlay

![Platform](https://img.shields.io/badge/Platform-Windows%20(x86)-blue)
![Language](https://img.shields.io/badge/Language-C%2B%2B17-orange)
![Graphics](https://img.shields.io/badge/Overlay-DirectX%2011%20%2B%20ImGui-green)
![Architecture](https://img.shields.io/badge/Mode-External%20Memory-red)

**M2Bot**, Metin2 istemcisi (`metin2client.bin`) için C++ ile geliştirilmiş, **DLL enjeksiyonu gerektirmeyen (External)** bellek okuma/yazma ve **DirectX 11 + Dear ImGui** tabanlı şeffaf arayüz (overlay) projesidir. Karakter ve çevredeki varlık (Entity List) verilerini bellekten okuyarak anlık durum takibi ve otomasyon sağlar.

---

## Özellikler

* **External Bellek Motoru (`Memory.h`):** Windows API (`ReadProcessMemory` / `WriteProcessMemory`) üzerinden güvenli pointer zinciri (pointer chain) okuma ve yazma desteği.
* **DirectX 11 & ImGui Overlay:** Oyun penceresinin üzerine binen, düşük gecikmeli ve sürüklenebilir şeffaf kontrol paneli.
* **Çekme / Demet Yapma (Mob Pull / Magnet):** Belirlenen tarama yarıçapı (`PullDistance`) içerisindeki tüm canlı yaratıkların `X` ve `Y` koordinatlarını karakterin tam önüne (`PosX + 45`, `PosY`) toplayarak alan saldırısı (AoE) yapılmasını sağlar.
* **Oto Pot (Auto Pot):** Karakterin mevcut HP ve Maksimum HP değerlerini bellekten anlık okur; can yüzdesi belirlenen eşiğin altına düştüğünde otomatik olarak iksir tuşuna (`1`) basar.
* **Hedef Kilitleme & Oto Saldırı (Auto Attack):** En yakın canlı hedefin `VID` (Virtual ID) bilgisini bellekten çekip hedefe kilitlenir ve saldırı (`Space`) döngüsünü çalıştırır.
* **Oto Toplama (Auto Pickup):** Yere düşen eşyaları toplamak için otomatik olarak `Z` tuşu simülasyonu yapar.

---

## Proje Yapısı

```text
M2Bot/
├── main.cpp          # Giriş noktası, hedef işlem bağlama, DirectX 11 pencere ve ana döngü
├── Bot.h / Bot.cpp   # Otomasyon motoru, Entity List taraması, Magnet ve ImGui arayüz çizimi
├── Memory.h          # RPM/WPM bellek yönetimi ve çok seviyeli pointer çözümleyici
├── Offsets.h         # Sunucuya özel statik taban adresleri (Base Address) ve ofsetler
└── imgui/            # Dear ImGui kaynak ve DirectX 11 backend dosyaları
