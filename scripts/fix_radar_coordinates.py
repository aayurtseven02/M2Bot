#!/usr/bin/env python3
"""C:\\GMB icin radar koordinat sistemi yamasi.

Entity listesi local/map koordinati, oyuncu zinciri global koordinat
dondurdugunde 41 varlik okunsa bile radar menzil disi kalir. Self entity
referans alinarak entity koordinatlari oyuncu koordinat sistemine tasinir.
"""
from pathlib import Path
import shutil
import subprocess
import sys

MARKER = "GMB_RADAR_COORDINATE_FIX_V1"
OLD = '''        if (has_self_pos && !frame.player.position_valid) { frame.player.x = self_x; frame.player.y = self_y; frame.player.position_valid = true; frame.player.valid = true; last_known_player_x_ = self_x; last_known_player_y_ = self_y; has_last_known_player_pos_ = true; }
        for (Entity& item : frame.entities) { item.distance = Distance2D(frame.player.x, frame.player.y, item.x, item.y); }'''
NEW = '''        if (has_self_pos && !frame.player.position_valid) { frame.player.x = self_x; frame.player.y = self_y; frame.player.position_valid = true; frame.player.valid = true; last_known_player_x_ = self_x; last_known_player_y_ = self_y; has_last_known_player_pos_ = true; }
        // GMB_RADAR_COORDINATE_FIX_V1
        // Entity listesi local/map, oyuncu zinciri global koordinat dondurebilir.
        // Self entity iki listede de ayni fiziksel nokta oldugundan farki ofset
        // olarak kullan ve entity koordinatlarini oyuncu sistemine tasi.
        if (has_self_pos) {
            const float offset_x = frame.player.x - self_x;
            const float offset_y = frame.player.y - self_y;
            if (std::isfinite(offset_x) && std::isfinite(offset_y) &&
                std::fabs(offset_x) <= 2000000.0F &&
                std::fabs(offset_y) <= 2000000.0F) {
                for (Entity& item : frame.entities) {
                    item.x += offset_x;
                    item.y += offset_y;
                }
            }
        }
        for (Entity& item : frame.entities) { item.distance = Distance2D(frame.player.x, frame.player.y, item.x, item.y); }'''


def main() -> int:
    root = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(r"C:\GMB")
    target = root / "src" / "host" / "bridge" / "external_bridge.cpp"
    if not target.is_file():
        print(f"HATA: dosya bulunamadi: {target}")
        return 2

    text = target.read_text(encoding="utf-8")
    if MARKER in text:
        print("Yama zaten uygulanmis; yeniden uygulanmadi.")
    else:
        if OLD not in text:
            print("HATA: beklenen ReadEntities blogu bulunamadi.")
            print("Dosya farkli bir surumde olabilir; hicbir degisiklik yapilmadi.")
            return 3
        backup = target.with_name(target.name + ".bak_radar")
        shutil.copy2(target, backup)
        target.write_text(text.replace(OLD, NEW, 1), encoding="utf-8")
        print(f"Yedek: {backup}")
        print(f"Guncellendi: {target}")

    build_dir = root / "build"
    if build_dir.is_dir():
        print("Derleme basliyor...")
        result = subprocess.run(
            ["cmake", "--build", str(build_dir), "--config", "Release",
             "--target", "GameMemoryBridgeHost"],
            cwd=str(root),
        )
        if result.returncode != 0:
            print(f"HATA: derleme basarisiz (kod {result.returncode}).")
            return result.returncode
        print("Derleme tamamlandi. GameMemoryBridgeHost.exe yeniden baslatilmali.")
    else:
        print("build klasoru yok; dosyayi kendi build yonteminle derle.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
