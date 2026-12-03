cmake_minimum_required(VERSION 3.20)

project(GameMemoryBridgeSuite VERSION 1.0.0 LANGUAGES CXX)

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
target_link_libraries(gmb_windows_core PUBLIC gmb_common Psapi)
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

add_executable(GameMemoryBridgeHost
    src/host/main.cpp
    src/host/controls/command_controller.cpp
    src/host/core/injector.cpp
    src/host/core/logic_engine.cpp
    src/host/core/state_store.cpp
    src/host/diagnostics/health_monitor.cpp
    src/host/ui/dashboard_ui.cpp
)
target_link_libraries(GameMemoryBridgeHost PRIVATE gmb_windows_core)
gmb_apply_compiler_settings(GameMemoryBridgeHost)

add_custom_command(TARGET GameMemoryBridgeHost POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${CMAKE_SOURCE_DIR}/config"
            "$<TARGET_FILE_DIR:GameMemoryBridgeHost>/config"
    COMMENT "Config dosyalari calisma dizinine kopyalaniyor")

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