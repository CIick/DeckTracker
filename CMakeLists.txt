cmake_minimum_required(VERSION 3.20)
project(DeckTracker LANGUAGES C CXX RC)

# Luau asks for a CMake version that CMake 4 no longer imitates
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Static runtime, so the DLL needs nothing installed.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
add_compile_options("$<$<COMPILE_LANGUAGE:C,CXX>:/utf-8>")

# --- other people's code, at fixed versions

include(FetchContent)
set(FETCHCONTENT_QUIET OFF)
set(LUAU_BUILD_CLI OFF CACHE BOOL "" FORCE)
set(LUAU_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(LUAU_STATIC_CRT OFF CACHE BOOL "" FORCE)
# Luau 0.650: runs the overlay script.
FetchContent_Declare(luau
    GIT_REPOSITORY https://github.com/luau-lang/luau.git
    GIT_TAG        a251bc68a2b70212e53941fd541d16ce523a1e01)
# Dear ImGui 1.92.1: draws text and shapes with Direct3D 9.
FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        5d4126876bc10396d4c6511853ff10964414c776)
# MinHook: puts the overlay's drawing in front of the game's "show this frame" call.
FetchContent_Declare(minhook
    GIT_REPOSITORY https://github.com/YimMenu/minhook.git
    GIT_TAG        902ab63e0a771547961e132ccc0700d62e2a1423)
# stb_image: unpacks the game's files and reads PNG, TGA and JPEG pictures.
FetchContent_Declare(stb
    GIT_REPOSITORY https://github.com/nothings/stb.git
    GIT_TAG        21866938dc8288aec83f31bb02e655a0d3847cd7)
FetchContent_MakeAvailable(luau imgui minhook stb)

# --- the tracker, without anything that touches a running game's window

add_library(tracker STATIC
    src/tracker/archive.cpp
    src/tracker/book.cpp
    src/tracker/catalog.cpp
    src/tracker/deck_code.cpp
    src/tracker/desk.cpp
    src/tracker/memory.cpp
    src/tracker/model.cpp
    src/tracker/picture.cpp
    src/tracker/reader.cpp
    src/tracker/record.cpp
    src/tracker/sender.cpp
    src/tracker/shelf.cpp
    src/tracker/tracker.cpp
    src/tracker/view.cpp)
target_include_directories(tracker PRIVATE ${stb_SOURCE_DIR})
target_compile_options(tracker PRIVATE /W4)

# --- the DLL

add_library(DeckTracker SHARED
    src/main.cpp
    src/msimg32.def
    ${CMAKE_CURRENT_BINARY_DIR}/deck_tracker.rc
    src/overlay/feed.cpp
    src/overlay/input.cpp
    src/overlay/renderer.cpp
    src/overlay/script.cpp
    src/tracker/run.cpp
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_dx9.cpp)
# Visual Studio does not notice when only the script inside the resources has changed, so they are copied then.
add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/deck_tracker.rc
    COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_CURRENT_SOURCE_DIR}/src/deck_tracker.rc ${CMAKE_CURRENT_BINARY_DIR}/deck_tracker.rc
    DEPENDS src/deck_tracker.rc src/overlay/deck_tracker.luau)
# A Windows library the game imports; it takes the copy in its own folder first.
set_target_properties(DeckTracker PROPERTIES OUTPUT_NAME "msimg32")
target_include_directories(DeckTracker PRIVATE src ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends
    ${minhook_SOURCE_DIR}/include)
target_link_libraries(DeckTracker PRIVATE tracker minhook Luau.Compiler Luau.VM d3d9)

# --- tests

# Runs the overlay script outside the game, for tests/test_overlay.py.
add_executable(overlay_runner tests/overlay_runner.cpp)
target_include_directories(overlay_runner PRIVATE ${imgui_SOURCE_DIR})
target_link_libraries(overlay_runner PRIVATE Luau.Compiler Luau.VM)

add_executable(tracker_tests tests/tracker_tests.cpp)
target_link_libraries(tracker_tests PRIVATE tracker)
