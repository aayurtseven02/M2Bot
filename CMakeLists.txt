cmake_minimum_required(VERSION 3.20)

project(GameMemoryBridgeSuite VERSION 2.0.0 LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "GameMemoryBridge Suite yalnizca Windows/Win32 uzerinde derlenir.")
endif()

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "GameMemoryBridge Suite kesinlikle x86 (Win32) gerektirir. CMake'i -A Win32 ile yapilandirin.")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(GMB_OUTPUT_DIR "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${GMB_OUTPUT_DIR}")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${GMB_OUTPUT_DIR}")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")

foreach(CONFIG_TYPE Debug Release RelWithDebInfo MinSizeRel)
    string(TOUPPER "${CONFIG_TYPE}" CONFIG_UPPER)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${CONFIG_UPPER} "${GMB_OUTPUT_DIR}")
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_${CONFIG_UPPER} "${GMB_OUTPUT_DIR}")
    set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY_${CONFIG_UPPER} "${CMAKE_BINARY_DIR}/lib")
endforeach()

function(gmb_apply_compiler_settings target)
    target_compile_features(${target} PUBLIC cxx_std_17)
    target_compile_definitions(${target} PRIVATE
        NOMINMAX
        WIN32_LEAN_AND_MEAN
        _CRT_SECURE_NO_WARNINGS
        UNICODE
        _UNICODE
        GMB_X86_ONLY=1)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /EHsc /utf-8)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

add_library(gmb_common STATIC
    src/common/config.cpp
    src/dll/validation/live_validator.cpp
    src/dll/validation/retry_policy.cpp
)
target_include_directories(gmb_common PUBLIC "${CMAKE_SOURCE_DIR}/src")
gmb_apply_compiler_settings(gmb_common)

add_library(gmb_windows_core STATIC
    src/dll/logging/file_logger.cpp
    src/dll/mapping/adapter_layer.cpp
    src/dll/mapping/data_mapper.cpp
    src/dll/memory/memory_reader.cpp
    src/dll/memory/module_resolver.cpp
    src/dll/memory/pattern_scanner.cpp
    src/dll/memory/pointer_chain.cpp
    src/dll/transport/ipc_bridge.cpp
)
target_include_directories(gmb_windows_core PUBLIC "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(gmb_windows_core PUBLIC gmb_common psapi)
gmb_apply_compiler_settings(gmb_windows_core)

add_library(GameMemoryBridge SHARED
    src/dll/dllmain.cpp
    src/dll/monitor_thread.cpp
)
set_target_properties(GameMemoryBridge PROPERTIES
    PREFIX ""
    OUTPUT_NAME "GameMemoryBridge"
    SUFFIX ".dll")
target_link_libraries(GameMemoryBridge PRIVATE gmb_windows_core)
gmb_apply_compiler_settings(GameMemoryBridge)

add_subdirectory(third_party/imgui)

add_executable(GameMemoryBridgeHost WIN32
    src/host/main.cpp
    src/host/app_types.h
    src/host/profile_store.cpp
    src/host/profile_store.h
    src/host/bot/bot_controller.cpp
    src/host/bot/bot_controller.h
    src/host/bot/input_service.cpp
    src/host/bot/input_service.h
    src/host/bridge/external_bridge.cpp
    src/host/bridge/external_bridge.h
    src/host/bridge/host_profile.cpp
    src/host/bridge/host_profile.h
    src/host/gui/gui_app.cpp
    src/host/gui/gui_app.h
)
target_include_directories(GameMemoryBridgeHost PRIVATE
    "${CMAKE_SOURCE_DIR}/src"
    "${CMAKE_SOURCE_DIR}/src/host"
    "${CMAKE_SOURCE_DIR}/third_party/imgui"
)
target_link_libraries(GameMemoryBridgeHost PRIVATE
    gmb_windows_core
    imgui
    d3d11
    dxgi
    dwmapi
    windowscodecs
    ole32
    shell32
    user32
    gdi32
    winmm
)
gmb_apply_compiler_settings(GameMemoryBridgeHost)
if(MSVC)
    target_link_libraries(GameMemoryBridgeHost PRIVATE d3dcompiler)
else()
    target_link_libraries(GameMemoryBridgeHost PRIVATE d3dcompiler_47)
endif()
if(NOT MSVC)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        target_link_options(GameMemoryBridgeHost PRIVATE -municode -Wl,/subsystem:windows)
    else()
        target_link_options(GameMemoryBridgeHost PRIVATE -mwindows -municode)
    endif()
endif()

add_custom_command(TARGET GameMemoryBridgeHost POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${CMAKE_SOURCE_DIR}/config"
            "$<TARGET_FILE_DIR:GameMemoryBridgeHost>/config"
    COMMAND "${CMAKE_COMMAND}" -E make_directory
            "$<TARGET_FILE_DIR:GameMemoryBridgeHost>/maps"
    COMMENT "Config ve maps klasorleri calisma dizinine hazirlaniyor")

enable_testing()
add_executable(simulation_tests
    tests/simulation_tests.cpp
)
target_link_libraries(simulation_tests PRIVATE gmb_windows_core)
gmb_apply_compiler_settings(simulation_tests)
add_test(NAME game_memory_bridge_simulation
    COMMAND simulation_tests "${CMAKE_SOURCE_DIR}/config/offsets_default.json")
set_tests_properties(game_memory_bridge_simulation PROPERTIES
    WORKING_DIRECTORY "${GMB_OUTPUT_DIR}")
