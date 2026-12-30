include(FetchContent)
set(FETCHCONTENT_QUIET OFF)

# Luau: the script runtime Midas uses.
set(LUAU_BUILD_CLI OFF CACHE BOOL "" FORCE)
set(LUAU_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(LUAU_STATIC_CRT OFF CACHE BOOL "" FORCE)
FetchContent_Declare(luau
    GIT_REPOSITORY https://github.com/luau-lang/luau.git
    GIT_TAG        0.650
    GIT_SHALLOW    TRUE)

# Dear ImGui: text and shape drawing on Direct3D 9.
FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        v1.92.1
    GIT_SHALLOW    TRUE)

# MinHook: puts the overlay's drawing in front of the game's "show this frame" call.
FetchContent_Declare(minhook
    GIT_REPOSITORY https://github.com/YimMenu/minhook.git
    GIT_TAG        902ab63e0a771547961e132ccc0700d62e2a1423)
FetchContent_MakeAvailable(luau imgui minhook)
