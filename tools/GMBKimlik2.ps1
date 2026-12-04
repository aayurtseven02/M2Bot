# GMBKimlik2.ps1
# KIMLIK blogunu yenisiyle degistirir:
#  - isim: pencere basligi YOK, varliklar uzerinde ofset oylamasi
#  - seviye: HP degeri DWORD/float aranir, -16 bayt LEVEL
#  - sinif: irk alani (varlik irki buyuktur olcutu)
#  - ust baslikta canli durum: N/L/R ofsetleri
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
Copy-Item $f "$f.bak_kimlik2_$(Get-Date -f yyyyMMdd_HHmmss)" -Force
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
$c2=([regex]::Matches($t,'k_name_read')).Count
Write-Host "kimlik=$c1 isimoy=$([int]($c2 -gt 0)) denge=$($open -eq $close)" -ForegroundColor Cyan
if($c1 -ne 1 -or $c2 -lt 1 -or $open -ne $close){ Write-Host 'DOGRULAMA BASARISIZ' -ForegroundColor Red; return }
Write-Host 'Derleniyor...' -ForegroundColor Yellow
powershell -NoProfile -ExecutionPolicy Bypass -File C:\GMB\build_radar_fix.ps1 2>&1 | Tee-Object C:\GMB\build_log.txt | Out-Null
$log=Get-Content C:\GMB\build_log.txt -ErrorAction SilentlyContinue
$err=$log | Select-String -Pattern 'error C|error MSB' | Select-Object -First 8
if($err){ Write-Host 'DERLEME HATASI:' -ForegroundColor Red; foreach($x in $err){ Write-Host $x.Line -ForegroundColor Red } }
else { Write-Host 'DERLEME BASARILI' -ForegroundColor Green }
