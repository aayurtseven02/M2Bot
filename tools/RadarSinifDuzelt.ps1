# RadarSinifDuzelt.ps1  (kopyala-yapistir)
# Radar yanlis sinifi (vtable 0x60E94C) birakip OYUNCUNUN KENDI sinifina geciyor:
#   oyuncu nesnesi vtable = module + 0x5FCDB0, konum +0xF4/+0xF8/+0xFC, isim +0x9B8
#   bu sinifin nesneleri karakterlerdir (mob, tas, boss, npc, oyuncu)
$f='C:\GMB\src\host\bridge\external_bridge.cpp'
$t=[IO.File]::ReadAllText($f)
$nl=[string][char]13+[string][char]10
$nm='                    { std::string gmb_nm; char gmb_nb[25]{}; if (reader_.ReadBytes(object + 0x9B8, gmb_nb, 24) && gmb_nb[0] != 0) { std::string gmb_c(gmb_nb); bool gmb_ok = gmb_c.size() >= 2; for (char gmb_ch : gmb_c) { const unsigned char gmb_cc = static_cast<unsigned char>(gmb_ch); if (gmb_cc < 0x20 || gmb_cc > 0x7E) { gmb_ok = false; break; } } if (gmb_ok) gmb_nm = gmb_c; } entity.name = gmb_nm; }'
$k=0
if($t.Contains($nm)){ Write-Host 'zaten uygulanmis' -ForegroundColor DarkGray; $k=-1 }
if($k -ge 0){
 if($t.Contains('module_.base + 0x60E94Cu);')){ $t=$t.Replace('module_.base + 0x60E94Cu);','module_.base + 0x5FCDB0u);'); $k++ }
 if($t.Contains('!reader_.Read(object + 0x04, x) ||')){ $t=$t.Replace('!reader_.Read(object + 0x04, x) ||','!reader_.Read(object + 0xF4, x) ||'); $k++ }
 if($t.Contains('!reader_.Read(object + 0x08, y) ||')){ $t=$t.Replace('!reader_.Read(object + 0x08, y) ||','!reader_.Read(object + 0xF8, y) ||'); $k++ }
 if($t.Contains('!reader_.Read(object + 0x0C, z) ||')){ $t=$t.Replace('!reader_.Read(object + 0x0C, z) ||','!reader_.Read(object + 0xFC, z) ||'); $k++ }
 if($t.Contains('entity.x_offset = 0x04; entity.y_offset = 0x08;')){ $t=$t.Replace('entity.x_offset = 0x04; entity.y_offset = 0x08;','entity.x_offset = 0xF4; entity.y_offset = 0xF8;'); $k++ }
 if($t.Contains('entity.id = static_cast<std::uint64_t>(object);')){ $t=$t.Replace('entity.id = static_cast<std::uint64_t>(object);','entity.id = static_cast<std::uint64_t>(object);'+$nl+$nm); $k++ }
 if($t.Contains('entity.name = "Varlik #" +')){ $t=$t.Replace('entity.name = "Varlik #" +','if (entity.name.empty()) entity.name = "Karakter #" +'); $k++ }
 if($t.Contains('h2_try < 6')){ $t=$t.Replace('h2_try < 6','h2_try < 0'); $k++ }
 if($t.Contains('cm_try < 5')){ $t=$t.Replace('cm_try < 5','cm_try < 0'); $k++ }
 Copy-Item $f "$f.bak_sinif_$(Get-Date -f yyyyMMdd_HHmmss)" -Force
 [IO.File]::WriteAllText($f,$t,(New-Object Text.UTF8Encoding($false)))
 Write-Host "YAMA OK ($k degisiklik)" -ForegroundColor Green
} else { Write-Host 'degisiklik yok' -ForegroundColor DarkGray }
powershell -NoProfile -ExecutionPolicy Bypass -File C:\GMB\build_radar_fix.ps1
