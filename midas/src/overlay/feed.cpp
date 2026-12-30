#include "feed.h"

#include <Windows.h>

#include <mutex>
#include <vector>

#include "log.h"

static std::mutex lock;
static std::optional<std::string> message;

static void set_message(std::optional<std::string> value)
{
    std::scoped_lock hold(lock);
    message = std::move(value);
}

std::optional<std::string> latest_message()
{
    std::scoped_lock hold(lock);
    return message;
}

static DWORD WINAPI listen(void *)
{
    const auto name = L"\\\\.\\pipe\\w101-deck-tracker-" + std::to_wstring(GetCurrentProcessId());
    HANDLE pipe = CreateNamedPipeW(
        name.c_str(), PIPE_ACCESS_INBOUND | FILE_FLAG_FIRST_PIPE_INSTANCE,
        PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
        1, 0, 1 << 16, 0, nullptr);
    if (pipe == INVALID_HANDLE_VALUE)
    {
        log_line("could not open the tracker pipe");
        return 1;
    }
    std::vector<char> buffer(1 << 16);
    while (true)
    {
        if (!ConnectNamedPipe(pipe, nullptr) && GetLastError() != ERROR_PIPE_CONNECTED)
        {
            Sleep(500);
            continue;
        }
        log_line("tracker connected");
        DWORD size = 0;
        while (ReadFile(pipe, buffer.data(), static_cast<DWORD>(buffer.size()), &size, nullptr))
            set_message(std::string(buffer.data(), size));
        // Tracker gone: drop the message so a stale overlay does not stay up.
        set_message(std::nullopt);
        DisconnectNamedPipe(pipe);
        log_line("tracker disconnected");
    }
}

void start_feed()
{
    if (HANDLE thread = CreateThread(nullptr, 0, listen, nullptr, 0, nullptr))
        CloseHandle(thread);
}
