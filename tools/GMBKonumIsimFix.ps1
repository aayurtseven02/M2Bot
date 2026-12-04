# GMBKonumIsimFix.ps1
# 1) eski teshis bloklarini kaldirir
# 2) olcum motorunu ekler (konum ofseti + isim ofseti kendini olcup uygular)
# 3) varlik isimlerini gercek isimle degistirir
# 4) panelde oyuncu ismini nesneden okur
# 5) derleyip sonucu yazar
$ErrorActionPreference='Continue'
Add-Type -AssemblyName System.IO.Compression
$b64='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'
$ms=New-Object IO.MemoryStream(,[Convert]::FromBase64String($b64))
$gz=New-Object IO.Compression.GZipStream($ms,[IO.Compression.CompressionMode]::Decompress)
$payload=(New-Object IO.StreamReader($gz,[Text.Encoding]::UTF8)).ReadToEnd()
function Cut([string]$all,[string]$begin,[string]$end){
  $b=$all.IndexOf($begin); if($b -lt 0){ return '' }
  $b2=$b+$begin.Length
  $e=$all.IndexOf($end,$b2); if($e -lt 0){ $e=$all.Length }
  return $all.Substring($b2,$e-$b2).TrimEnd()
}
$helper=Cut $payload '@@GMB_HELPER@@' '@@GMB_CALL@@'
$call=Cut $payload '@@GMB_CALL@@' '@@GMB_APPLY@@'
$apply=Cut $payload '@@GMB_APPLY@@' '@@GMB_REPL@@'
$repl=Cut $payload '@@GMB_REPL@@' '@@GMB_END@@'
if($helper.Length -lt 500 -or $call.Length -lt 50 -or $apply.Length -lt 50 -or $repl.Length -lt 100){ throw 'payload bozuk' }
$f='C:\GMB\src\host\bridge\external_bridge.cpp'
$t=[IO.File]::ReadAllText($f)
Copy-Item $f "$f.bak_fix_$(Get-Date -f yyyyMMdd_HHmmss)" -Force
$open=([regex]::Matches($t,'\{')).Count-([regex]::Matches($t,'\}')).Count
$mk='    // GMB_VTABLE_RADAR_V1'
$mkIdx=$t.IndexOf($mk); if($mkIdx -lt 0){ throw 'V2 marker yok' }
$st=-1
foreach($a in @('    // GMB_CHARMAP_V3','    // GMB_ENTITY_NAME_V1','    // GMB_OYUNCU_ALAN_V1')){ $p=$t.IndexOf($a); if($p -ge 0 -and ($st -lt 0 -or $p -lt $st)){ $st=$p } }
if($st -ge 0 -and $st -lt $mkIdx){ $t=$t.Remove($st,$mkIdx-$st); Write-Host 'eski teshis bloklari kaldirildi' -ForegroundColor DarkGray }
if($t.IndexOf('GMB_OLCUM_V1') -lt 0){
  $anchor='std::uint64_t TickMs() {'
  $i=$t.IndexOf($anchor); if($i -lt 0){ throw 'TickMs bulunamadi' }
  $t=$t.Insert($i,$helper+"`r`n"+"`r`n")
  Write-Host 'olcum motoru eklendi' -ForegroundColor DarkGray
}
if($t.IndexOf('GMB_OLCUM_V1_CALL') -lt 0){
  $m=$t.IndexOf($mk); $t=$t.Insert($m,$call+"`r`n"+"`r`n")
  Write-Host 'olcum cagrisi eklendi' -ForegroundColor DarkGray
}
if($t.IndexOf('gmb_name') -lt 0){
  $rx='entity\.kind = EntityKind::Monster;\s*entity\.id = static_cast<std::uint64_t>\(object\);\s*entity\.name = "(?:Varlik|Karakter) #" \+\s*std::to_string\(static_cast<unsigned long long>\(object\)\);'
  $mm=[regex]::Matches($t,$rx)
  if($mm.Count -ne 1){ throw ('varlik isim blogu bulunamadi: ' + $mm.Count) }
  $t=[regex]::Replace($t,$rx,$repl)
  Write-Host 'varlik isim blogu degistirildi' -ForegroundColor DarkGray
}
if($t.IndexOf('GMB_OLCUM_V1_APPLY') -lt 0){
  $s=$t.IndexOf('    frame.player = player;')
  if($s -lt 0){ throw 'frame.player kopya noktasi bulunamadi' }
  $t=$t.Insert($s,$apply+"`r`n"+"`r`n")
  Write-Host 'panel isim blogu eklendi' -ForegroundColor DarkGray
}
$close=([regex]::Matches($t,'\{')).Count-([regex]::Matches($t,'\}')).Count
[IO.File]::WriteAllText($f,$t,(New-Object Text.UTF8Encoding($false)))
$cH=([regex]::Matches($t,'struct GmState')).Count
$cC=([regex]::Matches($t,'GMB_OLCUM_V1_CALL')).Count
$cA=([regex]::Matches($t,'GMB_OLCUM_V1_APPLY')).Count
$cN=([regex]::Matches($t,'gmb_name')).Count
$cO=([regex]::Matches($t,'GMB_CHARMAP_V3|GMB_ENTITY_NAME_V1|GMB_OYUNCU_ALAN_V1')).Count
Write-Host "motor=$cH cagri=$cC panel=$cA isim=$cN eski=$cO denge=$($open -eq $close)" -ForegroundColor Cyan
if($cH -ne 1 -or $cC -ne 1 -or $cA -ne 1 -or $cN -lt 3 -or $cO -ne 0 -or $open -ne $close){ Write-Host 'DOGRULAMA BASARISIZ - derlemeye gecmiyorum' -ForegroundColor Red; return }
Write-Host 'Derleniyor...' -ForegroundColor Yellow
powershell -NoProfile -ExecutionPolicy Bypass -File C:\GMB\build_radar_fix.ps1 2>&1 | Tee-Object C:\GMB\build_log.txt | Out-Null
$log=Get-Content C:\GMB\build_log.txt -ErrorAction SilentlyContinue
$err=$log | Select-String -Pattern 'error C|error MSB' | Select-Object -First 8
if($err){ Write-Host 'DERLEME HATASI:' -ForegroundColor Red; foreach($x in $err){ Write-Host $x.Line -ForegroundColor Red } }
else { Write-Host 'DERLEME BASARILI' -ForegroundColor Green }
