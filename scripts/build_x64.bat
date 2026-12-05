@echo off
REM ==========================================================================
REM ApexRadarAim Suite - Windows x64 derleme betigi
REM --------------------------------------------------------------------------
REM * Visual Studio 2022 + CMake 3.20+ gerektirir.
REM * vcvars64.bat otomatik bulunur (vswhere). Bulunamazsa mevcut ortam
REM   kullanilir ve uyari verilir.
REM * Cikti: build\Release\ApexRadarAim.exe + config\*.json + logs\
REM ==========================================================================
setlocal EnableExtensions EnableDelayedExpansion

set "SCRIPT_DIR=%~dp0"
set "ROOT=%SCRIPT_DIR%.."
pushd "%ROOT%" || (echo [HATA] Proje dizinine girilemedi. & exit /b 1)

echo.
echo === ApexRadarAim Suite x64 derlemesi ===
echo Proje: %CD%
echo.

REM --- CMake var mi? ---
where cmake >nul 2>nul
if errorlevel 1 (
    echo [HATA] CMake bulunamadi. https://cmake.org/download/ adresinden kurun
    echo        ve CMake'i PATH'e ekleyin.
    popd
    exit /b 1
)

REM --- Visual Studio ortamini hazirla ---
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" (
    for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSPATH=%%i"
)
if defined VSPATH (
    if exist "%VSPATH%\VC\Auxiliary\Build\vcvars64.bat" (
        echo [1/5] Visual Studio x64 ortami: %VSPATH%
        call "%VSPATH%\VC\Auxiliary\Build\vcvars64.bat" >nul
    ) else (
        echo [UYARI] vcvars64.bat bulunamadi, mevcut ortam kullanilacak.
    )
) else (
    echo [UYARI] vswhere bulunamadi, mevcut ortam kullanilacak.
)

REM --- Mimari dogrulama ---
if /I "%VSCMD_ARG_TGT_ARCH%"=="" (
    echo [BILGI] Hedef mimari degiskeni tanimsiz; CMake -A x64 kullanilacak.
) else (
    if /I not "%VSCMD_ARG_TGT_ARCH%"=="x64" (
        echo [HATA] Aktif arac zinciri x64 degil (%VSCMD_ARG_TGT_ARCH%).
        popd
        exit /b 1
    )
)

REM --- Temiz yapilandirma ---
if exist build (
    echo [2/5] Eski build dizini temizleniyor...
    rmdir /s /q build
)
if errorlevel 1 (
    echo [HATA] build dizini silinemedi.
    popd
    exit /b 1
)

echo [3/5] CMake yapilandirmasi (x64, Release)...
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DCMAKE_CONFIGURATION_TYPES=Release
if errorlevel 1 (
    echo [HATA] CMake yapilandirmasi basarisiz.
    popd
    exit /b 1
)

echo [4/5] Derleme...
cmake --build build --config Release --parallel
if errorlevel 1 (
    echo [HATA] Derleme basarisiz.
    popd
    exit /b 1
)

echo [5/5] Testler...
ctest --test-dir build -C Release --output-on-failure
if errorlevel 1 (
    echo [HATA] Testler basarisiz.
    popd
    exit /b 1
)

REM --- Cikti kontrolu ve hazirlik ---
set "OUT=build\Release"
if not exist "%OUT%\ApexRadarAim.exe" (
    echo [HATA] ApexRadarAim.exe uretilmedi.
    popd
    exit /b 1
)
if not exist "%OUT%\config" mkdir "%OUT%\config"
if not exist "%OUT%\logs" mkdir "%OUT%\logs"
copy /y config\offsets_config.json "%OUT%\config\" >nul
copy /y config\aim_radar_settings.json "%OUT%\config\" >nul

echo.
echo === TAMAM ===
echo Cikti: %OUT%\ApexRadarAim.exe
echo Kullanim: "%OUT%\ApexRadarAim.exe" --pid 20924
echo Ornek   : "%OUT%\ApexRadarAim.exe" --dry-run
echo.
popd
exit /b 0
