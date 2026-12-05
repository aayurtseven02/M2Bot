# Yayın Paketleri

## ApexRadarAim-Suite-v1.0.0-x64.rar

- **Boyut:** ~6,0 MiB (RAR4, store yöntemi — sıkıştırmasız)
- **İçerik:** 73 dosya — `src/`, `config/`, `tests/`, `docs/`, `scripts/`,
  `CMakeLists.txt`, `.github/`, mevcut `Bot/` projesi ve
  `bin/x64/ApexRadarAim.exe` (MinGW-w64 statik önizleme)
- **Doğrulama:** resmî unrar (WASM) ile 73/73 dosya çıkarıldı; içerik
  kaynak dizinle bayt-bayt aynı. `sha256` dosyası ile bütünlük kontrolü yapılabilir.
- **Not:** Tüm RVA/ofset değerleri örnektir; oyun güncellemesinden sonra
  `docs/architecture_and_updates.md` Bölüm 11'e göre yeniden kalibre edilmelidir.

İndirme (git):

```bash
git lfs install   # gerekmez, dosya normal git nesnesidir
git clone --branch arena/2f273411-m2bot https://github.com/aayurtseven02/M2Bot.git
cd M2Bot/releases
sha256sum -c ApexRadarAim-Suite-v1.0.0-x64.rar.sha256
```

GitHub arayüzünde dosyayı açıp **Download raw file** ile de indirebilirsiniz.
