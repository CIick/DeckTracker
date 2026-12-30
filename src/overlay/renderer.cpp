#include "renderer.h"

#include <Windows.h>
#include <d3d9.h>

#include <MinHook.h>
#include <imgui.h>
#include <imgui_impl_dx9.h>

#include <climits>
#include <memory>
#include <unordered_map>

#include "input.h"
#include "log.h"
#include "script.h"
#include "../tracker/shelf.h"

// Everything below runs on the game's render thread, except install_renderer.
static IDirect3DDevice9 *active_device = nullptr;
static std::unordered_map<std::string, IDirect3DTexture9 *> textures;

static IDirect3DTexture9 *upload(const Picture &picture)
{
    IDirect3DTexture9 *staging = nullptr, *result = nullptr;
    const UINT width = picture.width, height = picture.height;
    D3DLOCKED_RECT area;
    if (FAILED(active_device->CreateTexture(width, height, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &staging, nullptr)))
        return nullptr;
    if (SUCCEEDED(staging->LockRect(0, &area, nullptr, 0)))
    {
        for (int y = 0; y < picture.height; ++y)
        {
            auto *to = static_cast<std::uint8_t *>(area.pBits) + y * area.Pitch;
            const std::uint8_t *from = picture.at(0, y);
            for (int x = 0; x < picture.width; ++x, to += 4, from += 4)
                to[0] = from[2], to[1] = from[1], to[2] = from[0], to[3] = from[3];
        }
        staging->UnlockRect(0);
        if (SUCCEEDED(active_device->CreateTexture(width, height, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &result, nullptr)) &&
            FAILED(active_device->UpdateTexture(staging, result)))
        {
            result->Release();
            result = nullptr;
        }
    }
    staging->Release();
    return result;
}

IDirect3DTexture9 *texture(const std::string &name)
{
    if (name.empty() || !active_device)
        return nullptr;
    if (auto found = textures.find(name); found != textures.end())
        return found->second;
    const auto picture = find_picture(name);
    IDirect3DTexture9 *result = picture ? upload(*picture) : nullptr;
    if (!result)
        log_line("could not load art " + name);
    return textures[name] = result;
}

// The window drawn to, or null. Also gives the size of its frame.
static HWND shown_window(D3DPRESENT_PARAMETERS &shown)
{
    IDirect3DSwapChain9 *chain = nullptr;
    if (!active_device || FAILED(active_device->GetSwapChain(0, &chain)))
        return nullptr;
    chain->GetPresentParameters(&shown);
    chain->Release();
    D3DDEVICE_CREATION_PARAMETERS made{};
    active_device->GetCreationParameters(&made);
    // Direct3D draws to the focus window when no other window is named.
    return shown.hDeviceWindow ? shown.hDeviceWindow : made.hFocusWindow;
}

bool mouse_position(float &x, float &y)
{
    D3DPRESENT_PARAMETERS shown{};
    const HWND window = shown_window(shown);
    if (!window)
        return false;
    // Judged by the position alone: programs that steer the mouse (wizwalker does)
    // replace GetCursorPos with one whose return value means nothing.
    POINT at{LONG_MIN, LONG_MIN};
    RECT client;
    GetCursorPos(&at);
    const HWND under = WindowFromPoint(at);
    if (under != window && !IsChild(window, under))
        return false; // another window is in front there
    if (!ScreenToClient(window, &at) || !GetClientRect(window, &client) || !PtInRect(&client, at))
        return false;
    // The game stretches its frame to the window.
    x = static_cast<float>(at.x) * shown.BackBufferWidth / client.right;
    y = static_cast<float>(at.y) * shown.BackBufferHeight / client.bottom;
    return true;
}

static void release_textures()
{
    for (auto &[name, item] : textures)
        if (item)
            item->Release();
    textures.clear();
}

static ImFont *game_font = nullptr;

// The tracker finds the game's own font a moment after the start. Until then it is Cambria.
static void find_game_font()
{
    static std::shared_ptr<const std::string> file; // ImGui reads from it for as long as it is used
    if (game_font || (!file && !(file = find_font())))
        return;
    ImGuiIO &io = ImGui::GetIO();
    ImFontConfig config;
    config.FontDataOwnedByAtlas = false;
    game_font = io.Fonts->AddFontFromMemoryTTF(const_cast<char *>(file->data()), static_cast<int>(file->size()), 16.0f, &config);
    if (game_font)
        io.FontDefault = game_font;
}

static void use_device(IDirect3DDevice9 *device)
{
    if (device == active_device)
        return;
    if (active_device)
    {
        release_textures();
        ImGui_ImplDX9_Shutdown();
        ImGui::DestroyContext();
        game_font = nullptr;
    }
    active_device = device;
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    ImGui_ImplDX9_Init(device);
    wchar_t windows[MAX_PATH];
    GetWindowsDirectoryW(windows, MAX_PATH);
    char font[MAX_PATH];
    wsprintfA(font, "%ls\\Fonts\\cambriab.ttf", windows);
    if (!io.Fonts->AddFontFromFileTTF(font, 16.0f))
        io.Fonts->AddFontDefault();
    log_line("drawing on device");
}

static void draw_overlay(IDirect3DDevice9 *device)
{
    use_device(device);

    IDirect3DSurface9 *back = nullptr;
    if (FAILED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back)))
        return;
    D3DSURFACE_DESC size;
    back->GetDesc(&size);
    static UINT last_width, last_height;
    if (size.Width != last_width || size.Height != last_height)
    {
        last_width = size.Width;
        last_height = size.Height;
        log_line("frame size " + std::to_string(size.Width) + "x" + std::to_string(size.Height));
    }

    D3DPRESENT_PARAMETERS shown{};
    watch_window(shown_window(shown), size.Width, size.Height);

    // Laid out from the frame's real size every frame, so resizing needs no handling.
    ImGuiIO &io = ImGui::GetIO();
    io.DisplaySize = {static_cast<float>(size.Width), static_cast<float>(size.Height)};
    static ULONGLONG before = GetTickCount64();
    const ULONGLONG now = GetTickCount64();
    io.DeltaTime = std::max(0.001f, static_cast<float>(now - before) / 1000.0f);
    before = now;

    find_game_font();
    ImGui_ImplDX9_NewFrame();
    ImGui::NewFrame();
    run_frame(io.DisplaySize.x, io.DisplaySize.y);
    ImGui::Render();

    IDirect3DSurface9 *target = nullptr, *depth = nullptr;
    D3DVIEWPORT9 viewport;
    DWORD srgb = 0;
    device->GetRenderTarget(0, &target);
    device->GetDepthStencilSurface(&depth);
    device->GetViewport(&viewport);
    device->GetRenderState(D3DRS_SRGBWRITEENABLE, &srgb);
    device->SetRenderTarget(0, back);
    device->SetDepthStencilSurface(nullptr);
    device->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
    if (SUCCEEDED(device->BeginScene()))
    {
        ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
        device->EndScene();
    }
    device->SetRenderState(D3DRS_SRGBWRITEENABLE, srgb);
    device->SetRenderTarget(0, target);
    device->SetDepthStencilSurface(depth);
    device->SetViewport(&viewport);
    if (target)
        target->Release();
    if (depth)
        depth->Release();
    back->Release();
}

using Present = HRESULT(WINAPI *)(IDirect3DDevice9 *, const RECT *, const RECT *, HWND, const RGNDATA *);
using ChainPresent = HRESULT(WINAPI *)(IDirect3DSwapChain9 *, const RECT *, const RECT *, HWND,
                                       const RGNDATA *, DWORD);
using Reset = HRESULT(WINAPI *)(IDirect3DDevice9 *, D3DPRESENT_PARAMETERS *);
static Present real_present;
static ChainPresent real_chain_present;
static Reset real_reset;

static bool presenting = false; // device Present may go through the swap chain's

static HRESULT WINAPI on_present(IDirect3DDevice9 *device, const RECT *from, const RECT *to, HWND window,
                                 const RGNDATA *dirty)
{
    if (device->TestCooperativeLevel() == D3D_OK)
        draw_overlay(device);
    presenting = true;
    const HRESULT result = real_present(device, from, to, window, dirty);
    presenting = false;
    return result;
}

static HRESULT WINAPI on_chain_present(IDirect3DSwapChain9 *chain, const RECT *from, const RECT *to,
                                       HWND window, const RGNDATA *dirty, DWORD flags)
{
    IDirect3DDevice9 *device = nullptr;
    if (!presenting && SUCCEEDED(chain->GetDevice(&device)))
    {
        if (device->TestCooperativeLevel() == D3D_OK)
            draw_overlay(device);
        device->Release();
    }
    return real_chain_present(chain, from, to, window, dirty, flags);
}

static HRESULT WINAPI on_reset(IDirect3DDevice9 *device, D3DPRESENT_PARAMETERS *parameters)
{
    // A device cannot be reset while anything of ours still lives on it.
    if (device == active_device)
    {
        release_textures();
        ImGui_ImplDX9_InvalidateDeviceObjects();
    }
    return real_reset(device, parameters);
}

bool install_renderer()
{
    // All Direct3D 9 devices share their functions, so a throwaway one tells us
    // where the game's are.
    IDirect3D9 *d3d = Direct3DCreate9(D3D_SDK_VERSION);
    if (!d3d)
        return false;
    HWND window = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 8, 8, nullptr, nullptr, nullptr, nullptr);
    D3DPRESENT_PARAMETERS parameters{};
    parameters.Windowed = TRUE;
    parameters.SwapEffect = D3DSWAPEFFECT_DISCARD;
    parameters.hDeviceWindow = window;
    IDirect3DDevice9 *device = nullptr;
    IDirect3DSwapChain9 *chain = nullptr;
    const HRESULT made = d3d->CreateDevice(
        D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, window,
        D3DCREATE_SOFTWARE_VERTEXPROCESSING | D3DCREATE_DISABLE_DRIVER_MANAGEMENT | D3DCREATE_FPU_PRESERVE,
        &parameters, &device);
    bool hooked = false;
    if (SUCCEEDED(made) && SUCCEEDED(device->GetSwapChain(0, &chain)))
    {
        void **functions = *reinterpret_cast<void ***>(device);
        void **chain_functions = *reinterpret_cast<void ***>(chain);
        MH_Initialize();
        hooked = MH_CreateHook(functions[16], &on_reset, reinterpret_cast<void **>(&real_reset)) == MH_OK &&
                 MH_CreateHook(functions[17], &on_present, reinterpret_cast<void **>(&real_present)) == MH_OK &&
                 MH_CreateHook(chain_functions[3], &on_chain_present,
                               reinterpret_cast<void **>(&real_chain_present)) == MH_OK &&
                 MH_EnableHook(MH_ALL_HOOKS) == MH_OK;
    }
    if (chain)
        chain->Release();
    if (device)
        device->Release();
    d3d->Release();
    DestroyWindow(window);
    return hooked;
}
