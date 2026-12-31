// Entry point. The game loads this in place of msimg32.dll, a small Windows
// library it imports at startup, whose functions are passed on to Windows.
//
// Hooked here: Direct3D presenting a frame, and the window's messages, for
// clicks on the overlay's own settings (see overlay/input.h). No game code is
// changed. The game's memory is only read, and its own functions are called
// only to import a deck (see tracker/sender.h). The idea of a DLL with a Luau
// script inside comes from Midas (github.com/MidasModLoader/Midas).
#include <Windows.h>

#include <fstream>
#include <mutex>

#include "overlay/log.h"
#include "overlay/renderer.h"
#include "tracker/tracker.h"

std::filesystem::path data_dir;

extern "C" void passthrough_nothing() {}
extern "C" BOOL WINAPI passthrough_initialize(HINSTANCE, DWORD, void *) { return TRUE; }

void log_line(const std::string &text)
{
    static std::mutex lock;
    std::scoped_lock hold(lock);
    std::ofstream file(data_dir / "log.txt", std::ios::app);
    SYSTEMTIME now;
    GetLocalTime(&now);
    char stamp[48];
    wsprintfA(stamp, "%04d-%02d-%02d %02d:%02d:%02d [%lu] ", now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute,
              now.wSecond, GetCurrentProcessId());
    file << stamp << text << "\n";
}

static DWORD WINAPI start(void *)
{
    wchar_t local[MAX_PATH];
    const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
    if (!length || length >= MAX_PATH)
        return 0;
    data_dir = std::filesystem::path(local) / "DeckTracker";
    std::error_code error;
    std::filesystem::create_directories(data_dir, error);
    if (error)
        return 0;
    if (std::filesystem::file_size(data_dir / "log.txt", error) > 1'000'000 && !error)
        std::filesystem::remove(data_dir / "log.txt", error);

    log_line("loaded");
    if (!install_renderer())
    {
        log_line("could not hook Direct3D; no overlay");
        return 0;
    }
    log_line("renderer hooked");
    run_tracker();
    return 0;
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, void *)
{
    if (reason != DLL_PROCESS_ATTACH)
        return TRUE;
    DisableThreadLibraryCalls(module);
    // Other programs in the game's folder may load this too; only the game matters.
    wchar_t path[MAX_PATH];
    const DWORD length = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (!length || length == MAX_PATH ||
        _wcsicmp(std::filesystem::path(path).filename().c_str(), L"WizardGraphicalClient.exe") != 0)
        return TRUE;
    // The thread does not run until the game has finished loading its libraries.
    if (HANDLE thread = CreateThread(nullptr, 0, start, nullptr, 0, nullptr))
        CloseHandle(thread);
    return TRUE;
}
