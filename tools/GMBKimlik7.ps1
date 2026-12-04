# GMBKimlik7.ps1
#  - ISIM : 'C4L4NTOR' bellekte aranir, ofset nesne icinden/isaretciden olculur
#  - SEVIYE: oyuncu nesnesinde 31 olan DWORD; +16/+20/+24 baytinda panel HP'si varsa LEVEL
#            (ek olarak HP taramasi -16/-12/-20 yedegi duruyor)
#  - SINIF: irk alani (race % 4)
#  - eksik alan varsa Nick alaninda teshis: N<ofset> L<adres> h<eslesme> R<irk> P<hp> V<seviye ofseti>
$ErrorActionPreference='Continue'
Add-Type -AssemblyName System.IO.Compression
$b64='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'
$ms=New-Object IO.MemoryStream(,[Convert]::FromBase64String($b64))
$gz=New-Object IO.Compression.GZipStream($ms,[IO.Compression.CompressionMode]::Decompress)
$blok=(New-Object IO.StreamReader($gz,[Text.Encoding]::UTF8)).ReadToEnd().TrimEnd()
if($blok.Length -lt 1500){ throw 'payload bozuk' }
$f='C:\GMB\src\host\bridge\external_bridge.cpp'
$t=[IO.File]::ReadAllText($f)
$anchor='    frame.player = player;'
$mk='    // GMB_KIMLIK_V1'
if($t.IndexOf($anchor) -lt 0){ throw 'frame.player kopya noktasi yok' }
Copy-Item $f "$f.bak_kimlik7_$(Get-Date -f yyyyMMdd_HHmmss)" -Force
$open=([regex]::Matches($t,'\{')).Count-([regex]::Matches($t,'\}')).Count
$i=$t.IndexOf($mk)
$j=$t.IndexOf($anchor)
if($i -ge 0 -and $i -lt $j){
  $t=$t.Remove($i,$j-$i).Insert($i,$blok+"`r`n"+"`r`n")
  Write-Host 'eski kimlik blogu degistirildi' -ForegroundColor Green
} elseif($j -ge 0){
  $t=$t.Insert($j,$blok+"`r`n"+"`r`n")
  Write-Host 'kimlik blogu eklendi' -ForegroundColor Green
}
[IO.File]::WriteAllText($f,$t,(New-Object Text.UTF8Encoding($false)))
$t=[IO.File]::ReadAllText($f)
$close=([regex]::Matches($t,'\{')).Count-([regex]::Matches($t,'\}')).Count
$c1=([regex]::Matches($t,'// GMB_KIMLIK_V1')).Count
$c2=([regex]::Matches($t,'k_cal_done')).Count
$c3=([regex]::Matches($t,'kLevelOff|k_level_off')).Count
$bad=([regex]::Matches($t,'Gm\(\)\.name_off')).Count
Write-Host "kimlik=$c1 isimkal=$([int]($c2 -gt 0)) seviyekal=$([int]($c3 -gt 0)) gm=$bad denge=$($open -eq $close)" -ForegroundColor Cyan
if($c1 -ne 1 -or $c2 -lt 1 -or $c3 -lt 1 -or $bad -ne 0 -or $open -ne $close){ Write-Host 'DOGRULAMA BASARISIZ' -ForegroundColor Red; return }
Write-Host 'Derleniyor...' -ForegroundColor Yellow
powershell -NoProfile -ExecutionPolicy Bypass -File C:\GMB\build_radar_fix.ps1 2>&1 | Tee-Object C:\GMB\build_log.txt | Out-Null
$log=Get-Content C:\GMB\build_log.txt -ErrorAction SilentlyContinue
$err=$log | Select-String -Pattern 'error C|error MSB' | Select-Object -First 8
if($err){ Write-Host 'DERLEME HATASI:' -ForegroundColor Red; foreach($x in $err){ Write-Host $x.Line -ForegroundColor Red } }
else { Write-Host 'DERLEME BASARILI' -ForegroundColor Green }
