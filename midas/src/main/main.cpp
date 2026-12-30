// Entry point. Modelled on Midas (github.com/MidasModLoader/Midas), but loaded in
// place of msimg32.dll, a small Windows library the game imports at startup.
//
// Left out on purpose: Midas's hardware ID spoofer, its console, and its hooks on
// game functions. Hooked here: Direct3D presenting a frame, and the window's
// messages, for clicks on the overlay's own settings (see overlay/input.h).
#include <Windows.h>

#include <fstream>
#include <iterator>
#include <mutex>

#include "overlay/feed.h"
#include "overlay/log.h"
#include "overlay/renderer.h"

std::filesystem::path project_dir;

extern "C" void passthrough_nothing() {}
extern "C" BOOL WINAPI passthrough_initialize(HINSTANCE, DWORD, void *) { return TRUE; }

void log_line(const std::string &text)
{
    static std::mutex lock;
    std::scoped_lock hold(lock);
    std::ofstream file(project_dir / "run" / "midas.log", std::ios::app);
    SYSTEMTIME now;
    GetLocalTime(&now);
    char stamp[32];
    wsprintfA(stamp, "%02d:%02d:%02d [%lu] ", now.wHour, now.wMinute, now.wSecond, GetCurrentProcessId());
    file << stamp << text << "\n";
}

static std::filesystem::path game_exe()
{
    wchar_t path[MAX_PATH];
    const DWORD length = GetModuleFileNameW(nullptr, path, MAX_PATH);
    return length < MAX_PATH ? std::filesystem::path(path) : std::filesystem::path();
}

// Runs the tracker for this client, without a window. It closes itself with the game.
static void keep_tracker_running()
{
    const auto python = project_dir / ".venv" / "Scripts" / "pythonw.exe";
    for (int attempt = 0; attempt < 5; ++attempt)
    {
        std::wstring command =
            L"\"" + python.wstring() + L"\" -m tracker watch " + std::to_wstring(GetCurrentProcessId());
        STARTUPINFOW startup{.cb = sizeof(startup)};
        PROCESS_INFORMATION process{};
        if (!CreateProcessW(python.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                            project_dir.c_str(), &startup, &process))
        {
            log_line("could not start the tracker, error " + std::to_string(GetLastError()));
            return;
        }
        log_line("tracker started");
        CloseHandle(process.hThread);
        WaitForSingleObject(process.hProcess, INFINITE);
        CloseHandle(process.hProcess);
        log_line("tracker stopped");
        Sleep(5000);
    }
}

static DWORD WINAPI start(void *)
{
    // "Turn on" writes the project folder here; "Turn off" removes the file.
    std::ifstream file(game_exe().parent_path() / "deck_tracker.txt", std::ios::binary);
    const std::string folder{std::istreambuf_iterator<char>(file), {}};
    file.close(); // this thread lives as long as the game, and "Turn off" deletes the file
    if (folder.empty())
        return 0;
    project_dir = std::filesystem::path(std::u8string(folder.begin(), folder.end()));
    std::error_code error;
    std::filesystem::create_directories(project_dir / "run", error);
    if (error)
        return 0;

    log_line("loaded");
    start_feed();
    if (!install_renderer())
    {
        log_line("could not hook Direct3D; no overlay");
        return 0;
    }
    log_line("renderer hooked");
    keep_tracker_running();
    return 0;
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, void *)
{
    if (reason != DLL_PROCESS_ATTACH)
        return TRUE;
    DisableThreadLibraryCalls(module);
    // Other programs in the game's folder may load this too; only the game matters.
    if (_wcsicmp(game_exe().filename().c_str(), L"WizardGraphicalClient.exe") != 0)
        return TRUE;
    // The thread does not run until the game has finished loading its libraries.
    if (HANDLE thread = CreateThread(nullptr, 0, start, nullptr, 0, nullptr))
        CloseHandle(thread);
    return TRUE;
}
