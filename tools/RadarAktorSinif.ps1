# RadarAktorSinif.ps1  (kopyala-yapistir)
# Olculen: CLAS A348 (vtable module+0x60A348) count=136, konum +0x04/+0x08/+0x0C
#   ornek: +04=53727.0 +08=-33282.0  (oyuncu 50527,-34708) -> gercek dunya koordinati
# Radar E94C (40000 nesne, cop) yerine A348 aktor sinifini tarayacak.
$f='C:\GMB\src\host\bridge\external_bridge.cpp'
$t=[IO.File]::ReadAllText($f)
$k=0
if($t.Contains('module_.base + 0x60A348u);')){ Write-Host 'zaten uygulanmis' -ForegroundColor DarkGray; $k=-1 }
if($k -ge 0){
 if($t.Contains('module_.base + 0x5FCDB0u);')){ $t=$t.Replace('module_.base + 0x5FCDB0u);','module_.base + 0x60A348u);'); $k++ }
 elseif($t.Contains('module_.base + 0x60E94Cu);')){ $t=$t.Replace('module_.base + 0x60E94Cu);','module_.base + 0x60A348u);'); $k++ }
 if($t.Contains('!reader_.Read(object + 0xF4, x) ||')){ $t=$t.Replace('!reader_.Read(object + 0xF4, x) ||','!reader_.Read(object + 0x04, x) ||'); $k++ }
 if($t.Contains('!reader_.Read(object + 0xF8, y) ||')){ $t=$t.Replace('!reader_.Read(object + 0xF8, y) ||','!reader_.Read(object + 0x08, y) ||'); $k++ }
 if($t.Contains('!reader_.Read(object + 0xFC, z) ||')){ $t=$t.Replace('!reader_.Read(object + 0xFC, z) ||','!reader_.Read(object + 0x0C, z) ||'); $k++ }
 if($t.Contains('entity.x_offset = 0xF4; entity.y_offset = 0xF8;')){ $t=$t.Replace('entity.x_offset = 0xF4; entity.y_offset = 0xF8;','entity.x_offset = 0x04; entity.y_offset = 0x08;'); $k++ }
 elseif($t.Contains('entity.x_offset = 0x04; entity.y_offset = 0x08;')){ Write-Host 'ofsetler zaten 0x04/0x08' -ForegroundColor DarkGray }
 Copy-Item $f "$f.bak_aktor_$(Get-Date -f yyyyMMdd_HHmmss)" -Force
 [IO.File]::WriteAllText($f,$t,(New-Object Text.UTF8Encoding($false)))
 Write-Host "YAMA OK ($k degisiklik)" -ForegroundColor Green
}
Write-Host '--- kontrol ---' -ForegroundColor Cyan
$v=[IO.File]::ReadAllText($f)
if($v.Contains('module_.base + 0x60A348u);')){ Write-Host 'vtable : A348  OK' -ForegroundColor Green } else { Write-Host 'vtable : A348  YOK' -ForegroundColor Red }
if($v.Contains('!reader_.Read(object + 0x04, x) ||')){ Write-Host 'konum  : +0x04  OK' -ForegroundColor Green } else { Write-Host 'konum  : +0x04  YOK' -ForegroundColor Red }
powershell -NoProfile -ExecutionPolicy Bypass -File C:\GMB\build_radar_fix.ps1
