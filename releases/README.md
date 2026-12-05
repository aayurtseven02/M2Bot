# Yayın Paketleri

## ApexRadarAim-Suite-v1.0.1-x64.rar  ✅ (yalnızca bu proje)

- **Boyut:** ~1,45 MiB (RAR4, store yöntemi — sıkıştırmasız)
- **İçerik:** **44 dosya**, yalnızca ApexRadarAim Suite:
  `src/`, `config/`, `docs/`, `scripts/`, `tests/math_and_bounds_tests.cpp`,
  `CMakeLists.txt`, `README.md`, `.github/workflows/apexradar_build.yml`,
  `bin/x64/ApexRadarAim.exe` (MinGW-w64 statik önizleme) + `OKUBENI.txt`
- **M2Bot dahil değildir:** `Bot/`, `tests/test_bot_logic.cpp` ve M2Bot
  README/CI dosyaları arşive **konmamıştır**; iki proje artık ayrıdır.
- **Doğrulama:** resmî unrar (WASM) ile 44/44 dosya çıkarıldı, içerik kaynak
  ağaçla bayt-bayt aynı; arşivde "Bot" eşleşmesi yok.
- **Kendi kendine yeterli:** arşiv açılıp `cmake` + `ctest` ile derlenip test
  edildi (430+ kontrol geçti, `--dry-run` çalıştı).
- **Not:** Tüm RVA/ofset değerleri örnektir; oyun güncellemesinden sonra
  `docs/architecture_and_updates.md` Bölüm 11'e göre yeniden kalibre edilmelidir.

Bütünlük doğrulaması:

```bash
sha256sum -c ApexRadarAim-Suite-v1.0.1-x64.rar.sha256
```

GitHub arayüzünde dosyayı açıp **Download raw file** ile indirebilirsiniz.
M2Bot projesi depoda kendi `Bot/` klasöründe, bu arşivden bağımsız durur.
