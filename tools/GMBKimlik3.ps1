# GMBKimlik3.ps1
# Onceki kimlik blogunu (Gm() kullanan surum) kaldirip bagimsiz surumu koyar.
#  - isim: varlik nesneleri uzerinde ofset oylamasi (pencere basligi yok, Gm() yok)
#  - seviye: HP degeri DWORD/float aranir, -16 bayt LEVEL
#  - sinif: irk alani (race % 4)
#  - varlik isimleri de ayni ofsetten doldurulur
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
Copy-Item $f "$f.bak_kimlik3_$(Get-Date -f yyyyMMdd_HHmmss)" -Force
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
$bad=([regex]::Matches($t,'Gm\(\)\.name_off')).Count
Write-Host "kimlik=$c1 isimoy=$([int]($c2 -gt 0)) gm=$bad denge=$($open -eq $close)" -ForegroundColor Cyan
if($c1 -ne 1 -or $c2 -lt 1 -or $bad -ne 0 -or $open -ne $close){ Write-Host 'DOGRULAMA BASARISIZ' -ForegroundColor Red; return }
Write-Host 'Derleniyor...' -ForegroundColor Yellow
powershell -NoProfile -ExecutionPolicy Bypass -File C:\GMB\build_radar_fix.ps1 2>&1 | Tee-Object C:\GMB\build_log.txt | Out-Null
$log=Get-Content C:\GMB\build_log.txt -ErrorAction SilentlyContinue
$err=$log | Select-String -Pattern 'error C|error MSB' | Select-Object -First 8
if($err){ Write-Host 'DERLEME HATASI:' -ForegroundColor Red; foreach($x in $err){ Write-Host $x.Line -ForegroundColor Red } }
else { Write-Host 'DERLEME BASARILI' -ForegroundColor Green }
