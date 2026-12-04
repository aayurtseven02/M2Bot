# GMBKimlik8.ps1
#  - ISIM : 'C4L4NTOR' bellek aramasi (nesne ici / isaretci)
#  - SEVIYE: HP'ye BAGIMLI DEGIL. Iki yol:
#      A) oyuncu nesnesinde 31 ve 8..48 bayt sonrasinda HP
#      B) tum bellekte 31 + iki ardisik esit sayi (HP/MAX_HP, 100..200000) sekli
#  - SINIF: irk alani (race % 4)
#  - eksik alan varsa Nick alaninda teshis: N L h R P V S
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
Copy-Item $f "$f.bak_kimlik8_$(Get-Date -f yyyyMMdd_HHmmss)" -Force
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
$c3=([regex]::Matches($t,'k_shape_hits')).Count
$bad=([regex]::Matches($t,'Gm\(\)\.name_off')).Count
Write-Host "kimlik=$c1 isim=$([int]($c2 -gt 0)) seviye=$([int]($c3 -gt 0)) gm=$bad denge=$($open -eq $close)" -ForegroundColor Cyan
if($c1 -ne 1 -or $c2 -lt 1 -or $c3 -lt 1 -or $bad -ne 0 -or $open -ne $close){ Write-Host 'DOGRULAMA BASARISIZ' -ForegroundColor Red; return }
Write-Host 'Derleniyor...' -ForegroundColor Yellow
powershell -NoProfile -ExecutionPolicy Bypass -File C:\GMB\build_radar_fix.ps1 2>&1 | Tee-Object C:\GMB\build_log.txt | Out-Null
$log=Get-Content C:\GMB\build_log.txt -ErrorAction SilentlyContinue
$err=$log | Select-String -Pattern 'error C|error MSB' | Select-Object -First 8
if($err){ Write-Host 'DERLEME HATASI:' -ForegroundColor Red; foreach($x in $err){ Write-Host $x.Line -ForegroundColor Red } }
else { Write-Host 'DERLEME BASARILI' -ForegroundColor Green }
