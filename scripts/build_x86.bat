@echo off
setlocal EnableExtensions

cd /d "%~dp0\.."
if errorlevel 1 (
    echo [HATA] Depo kok dizinine gecilemedi.
    exit /b 1
)

where cmake >nul 2>&1
if errorlevel 1 (
    echo [HATA] cmake PATH icinde bulunamadi. CMake 3.20+ ve Visual Studio 2022 C++ tools gerekli.
    exit /b 1
)

set "BUILD_DIR=%CD%\build\x86"
set "GMB_GENERATOR=Visual Studio 17 2022"
if defined GMB_CMAKE_GENERATOR set "GMB_GENERATOR=%GMB_CMAKE_GENERATOR%"
cmake -S "%CD%" -B "%BUILD_DIR%" -G "%GMB_GENERATOR%" -A Win32
if errorlevel 1 (
    echo [HATA] CMake yapilandirmasi basarisiz. Win32/x86 hedefini ve MSVC v143 araclarini kontrol edin.
    exit /b 1
)

cmake --build "%BUILD_DIR%" --config Release --parallel
if errorlevel 1 (
    echo [HATA] Derleme basarisiz.
    exit /b 1
)

ctest --test-dir "%BUILD_DIR%" -C Release --output-on-failure
if errorlevel 1 (
    echo [HATA] Simulasyon testleri basarisiz.
    exit /b 1
)

echo.
echo [OK] GameMemoryBridge Suite x86 derlendi ve test edildi.
echo [OK] Calistirma dosyalari: "%BUILD_DIR%\bin"
echo [OK] Ornek: "%BUILD_DIR%\bin\GameMemoryBridgeHost.exe" --pid 1234 --autostart
exit /b 0