cmake_minimum_required(VERSION 3.20)
project(Midas VERSION 0.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Static runtime, so the DLL does not depend on the runtime files in the game folder.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(scripts/deps.cmake)

add_library(Midas SHARED
    src/main/main.cpp
    src/main/msimg32.def
    src/overlay/feed.cpp
    src/overlay/input.cpp
    src/overlay/renderer.cpp
    src/overlay/script.cpp
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_dx9.cpp)

# A Windows library the game imports; it takes the copy in its own folder first.
set_target_properties(Midas PROPERTIES OUTPUT_NAME "msimg32")
target_compile_definitions(Midas PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
target_include_directories(Midas PRIVATE src ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends
    ${minhook_SOURCE_DIR}/include)
target_link_libraries(Midas PRIVATE minhook Luau.Compiler Luau.VM d3d9)

# Runs the overlay script outside the game, for tests/test_overlay.py.
add_executable(overlay_runner ../tests/overlay_runner.cpp)
target_compile_definitions(overlay_runner PRIVATE NOMINMAX)
target_include_directories(overlay_runner PRIVATE ${imgui_SOURCE_DIR})
target_link_libraries(overlay_runner PRIVATE Luau.Compiler Luau.VM)
