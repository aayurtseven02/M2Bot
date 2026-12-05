# ApexRadarAim Suite - x64 Windows (C++17) yapilandirmasi
# ---------------------------------------------------------------------------
# * Hedef mimari: x64 (_WIN64). 32-bit yapilandirma acikca reddedilir.
# * Windows disi platformlarda yalnizca tasima edilebilir cekirdek ve birim
#   testleri derlenir (canli bellek erisimi yoktur).
# * Tum kaynaklar `src/` altinda; offset/ayar dosyalari `config/` altinda.
# ---------------------------------------------------------------------------
cmake_minimum_required(VERSION 3.20)

project(ApexRadarAimSuite
        VERSION 1.0.0
        DESCRIPTION "ApexRadarAim Suite - external radar/aim calculation framework (x64)"
        LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(POLICY CMP0077)
    cmake_policy(SET CMP0077 NEW)
endif()

# ---------------------------------------------------------------------------
# Mimari kontrolu
# ---------------------------------------------------------------------------
if(WIN32)
    if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
        message(FATAL_ERROR
            "ApexRadarAim Suite yalnizca x64 icin derlenir.\n"
            "Visual Studio generator kullanirken -A x64 verin "
            "(ornek: cmake -S . -B build -G \"Visual Studio 17 2022\" -A x64).")
    endif()
else()
    message(STATUS "Windows disi platform: canli bellek erisimi devre disi, "
                   "tasinabilir cekirdek + testler derlenecek.")
endif()

find_package(Threads REQUIRED)

# ---------------------------------------------------------------------------
# Tasinabilir cekirdek kutuphanesi
# ---------------------------------------------------------------------------
set(ARA_CORE_SOURCES
    src/config/config_loader.cpp
    src/logging/file_logger.cpp
    src/math/angle_math.cpp
    src/math/radar_math.cpp
    src/math/aim_solver.cpp
    src/memory/process_handle.cpp
    src/memory/module_resolver.cpp
    src/memory/memory_reader.cpp
    src/memory/pointer_chain.cpp
    src/scanner/validator.cpp
    src/scanner/entity_scanner.cpp
    src/scanner/retry_policy.cpp
    src/radar/radar_projection.cpp
    src/radar/radar_renderer.cpp
    src/controls/runtime_controller.cpp
)

add_library(ara_core STATIC ${ARA_CORE_SOURCES})
target_include_directories(ara_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(ara_core PUBLIC Threads::Threads)

if(MSVC)
    target_compile_options(ara_core PRIVATE /W4 /permissive- /utf-8 /EHsc /MP)
    target_compile_definitions(ara_core PUBLIC
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        _WIN32_WINNT=0x0A00
        _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(ara_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(WIN32)
    # EnumProcessModulesEx / GetModuleInformation / GetModuleBaseNameW
    target_link_libraries(ara_core PUBLIC psapi)
endif()

# ---------------------------------------------------------------------------
# Uygulama
# ---------------------------------------------------------------------------
add_executable(ApexRadarAim src/main.cpp)
target_link_libraries(ApexRadarAim PRIVATE ara_core)

if(MSVC)
    target_compile_options(ApexRadarAim PRIVATE /W4 /permissive- /utf-8 /EHsc)
    set_property(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" PROPERTY VS_STARTUP_PROJECT ApexRadarAim)
endif()

# Konfigurasyon ve log klasorlerini cikti dizinine kopyala.
add_custom_command(TARGET ApexRadarAim POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:ApexRadarAim>/config"
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:ApexRadarAim>/logs"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/config/offsets_config.json"
            "$<TARGET_FILE_DIR:ApexRadarAim>/config/offsets_config.json"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/config/aim_radar_settings.json"
            "$<TARGET_FILE_DIR:ApexRadarAim>/config/aim_radar_settings.json"
    COMMENT "Konfigurasyon dosyalari cikti dizinine kopyalaniyor")

# ---------------------------------------------------------------------------
# Testler
# ---------------------------------------------------------------------------
enable_testing()

add_executable(math_and_bounds_tests tests/math_and_bounds_tests.cpp)
target_link_libraries(math_and_bounds_tests PRIVATE ara_core)

if(MSVC)
    target_compile_options(math_and_bounds_tests PRIVATE /W4 /permissive- /utf-8 /EHsc)
else()
    target_compile_options(math_and_bounds_tests PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_test(NAME math_and_bounds COMMAND math_and_bounds_tests)

# ---------------------------------------------------------------------------
# Kurulum
# ---------------------------------------------------------------------------
install(TARGETS ApexRadarAim
        RUNTIME DESTINATION .)

install(FILES
        config/offsets_config.json
        config/aim_radar_settings.json
        DESTINATION config)

install(FILES docs/architecture_and_updates.md
        DESTINATION docs)

install(FILES README.md
        DESTINATION .
        OPTIONAL)
