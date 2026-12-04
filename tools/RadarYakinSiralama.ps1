# RadarYakinSiralama.ps1  (kopyala-yapistir surumu)
# Radar listesini mesafeye gore sirala, en yakin 96 tanesini tut.
# Tum C++ metni tirnak icinde: ciplak kod yok, here-string yok, indirme yok.
$f='C:\GMB\src\host\bridge\external_bridge.cpp'
$t=[IO.File]::ReadAllText($f)
if($t.Contains('GMB_RADAR_SORT_V1')){
  Write-Host 'zaten ekli' -ForegroundColor DarkGray
}else{
  $i=$t.IndexOf('        // GMB_VTABLE_RADAR_DEBUG_V1')
  if($i -lt 0){ throw 'debug marker bulunamadi' }
  $c="        // GMB_RADAR_SORT_V1`r`n        std::sort(frame.entities.begin(), frame.entities.end(), [](const Entity& a, const Entity& b) { return a.distance < b.distance; });`r`n        if (frame.entities.size() > 96) frame.entities.resize(96);`r`n"
  Copy-Item $f "$f.bak_sort_$(Get-Date -f yyyyMMdd_HHmmss)" -Force
  [IO.File]::WriteAllText($f, $t.Insert($i,$c), (New-Object Text.UTF8Encoding($false)))
  Write-Host 'YAMA OK' -ForegroundColor Green
}
powershell -NoProfile -ExecutionPolicy Bypass -File C:\GMB\build_radar_fix.ps1
