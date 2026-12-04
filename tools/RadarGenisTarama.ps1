# RadarGenisTarama.ps1  (kopyala-yapistir)
# 1) A348'de +0x0C Z degil -> isfinite(z) filtresi kaldiriliyor (nesneler elenmesin)
# 2) tam tarama butcesi 512MB -> 1200MB (daha fazla aktor bulunsun)
# 3) izlenen bolge sayisi 8 -> 32 (artimli tarama daha genis alani kapsasin)
# 4) oyuncunun kendi aktoru listeden cikariliyor (mesafe < 5)
$f='C:\GMB\src\host\bridge\external_bridge.cpp'
$t=[IO.File]::ReadAllText($f)
$nl=[string][char]13+[string][char]10
$a=$t.IndexOf('    // GMB_VTABLE_RADAR_V1')
$b=$t.IndexOf('        // GMB_RADAR_SORT_V1')
if($a -lt 0 -or $b -le $a){ throw 'V2 blok sinirlari bulunamadi' }
$seg=$t.Substring($a,$b-$a)
if($seg.Contains('1200ull')){
  Write-Host 'zaten uygulanmis' -ForegroundColor DarkGray
}else{
  $seg=$seg.Replace('!std::isfinite(z) ||','false ||')
  $seg=$seg.Replace('std::size_t budget = 512ull * 1024ull * 1024ull;','std::size_t budget = 1200ull * 1024ull * 1024ull;')
  $seg=$seg.Replace('if (s_radar_regions.size() < 8) {','if (s_radar_regions.size() < 32) {')
  $seg=$seg.Replace('                    frame.entities.push_back(std::move(entity));','                    if (entity.distance < 5.0F) continue;'+$nl+'                    frame.entities.push_back(std::move(entity));')
  $nt=$t.Substring(0,$a)+$seg+$t.Substring($b)
  Copy-Item $f "$f.bak_genis_$(Get-Date -f yyyyMMdd_HHmmss)" -Force
  [IO.File]::WriteAllText($f,$nt,(New-Object Text.UTF8Encoding($false)))
  Write-Host 'YAMA OK' -ForegroundColor Green
}
Select-String -Path $f -Pattern 'distance < 5.0F','1200ull','size\(\) < 32\)' | ForEach-Object { "$($_.LineNumber): $($_.Line.Trim())" }
powershell -NoProfile -ExecutionPolicy Bypass -File C:\GMB\build_radar_fix.ps1
