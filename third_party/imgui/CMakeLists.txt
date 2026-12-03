add_library(imgui STATIC
    imgui.cpp
    imgui_draw.cpp
    imgui_tables.cpp
    imgui_widgets.cpp
    imgui_impl_win32.cpp
    imgui_impl_dx11.cpp
)

target_include_directories(imgui PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(imgui PRIVATE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    _CRT_SECURE_NO_WARNINGS
)
target_link_libraries(imgui PUBLIC d3d11 dxgi)
if(MSVC)
    target_compile_options(imgui PRIVATE /W3 /EHsc /utf-8)
else()
    target_compile_options(imgui PRIVATE -Wall -Wextra)
endif()
