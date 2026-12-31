#include "input.h"

#include <Windows.h>
#include <windowsx.h>

#include <algorithm>
#include <deque>
#include <mutex>
#include <utility>
#include <vector>

#include "log.h"

struct Area
{
    float x, y, width, height;
    bool pass; // the game gets the click too
};
struct Click
{
    float x, y;
};

// The window's messages and its frames may be handled on different threads.
static std::mutex lock;
static std::vector<Area> asked, areas;
static std::deque<Click> clicks;
static HWND watched;
static WNDPROC game_procedure;
static bool wide;
static unsigned frame_width, frame_height;
static bool holding; // the press was ours, so its release is too
static bool paste_asked, paste_watched, pasted;
static std::deque<std::function<void()>> jobs;
static UINT job_message;

static bool take(HWND window, LPARAM where)
{
    RECT client;
    if (!GetClientRect(window, &client) || client.right <= 0 || client.bottom <= 0)
        return false;
    std::scoped_lock hold(lock);
    // The game stretches its frame to the window.
    const float x = static_cast<float>(GET_X_LPARAM(where)) * frame_width / client.right;
    const float y = static_cast<float>(GET_Y_LPARAM(where)) * frame_height / client.bottom;
    for (const Area &area : areas)
        if (x >= area.x && x < area.x + area.width && y >= area.y && y < area.y + area.height)
        {
            clicks.push_back({x, y});
            return !area.pass;
        }
    return false;
}

static void do_jobs()
{
    while (true)
    {
        std::function<void()> job;
        {
            std::scoped_lock hold(lock);
            if (jobs.empty())
                return;
            job = std::move(jobs.front());
            jobs.pop_front();
        }
        job();
    }
}

static LRESULT CALLBACK on_message(HWND window, UINT message, WPARAM first, LPARAM second)
{
    if (message == WM_LBUTTONDOWN || message == WM_LBUTTONDBLCLK)
    {
        holding = take(window, second);
        if (holding)
            return 0;
    }
    else if (message == WM_LBUTTONUP && holding)
    {
        holding = false;
        return 0;
    }
    else if (message == WM_KEYDOWN && first == 'V' && GetKeyState(VK_CONTROL) < 0)
    {
        std::scoped_lock hold(lock);
        if (paste_watched)
        {
            pasted = true;
            return 0;
        }
    }
    else if (job_message && message == job_message)
    {
        do_jobs();
        return 0;
    }
    return wide ? CallWindowProcW(game_procedure, window, message, first, second)
                : CallWindowProcA(game_procedure, window, message, first, second);
}

void watch_window(HWND window, unsigned width, unsigned height)
{
    {
        std::scoped_lock hold(lock);
        frame_width = width;
        frame_height = height;
    }
    if (!window || window == watched)
        return;
    {
        std::scoped_lock hold(lock);
        watched = window;
        job_message = RegisterWindowMessageW(L"DeckTracker job");
    }
    wide = IsWindowUnicode(window);
    // Known before the switch: messages can arrive as soon as it is made.
    game_procedure = reinterpret_cast<WNDPROC>(wide ? GetWindowLongPtrW(window, GWLP_WNDPROC)
                                                    : GetWindowLongPtrA(window, GWLP_WNDPROC));
    const auto ours = reinterpret_cast<LONG_PTR>(&on_message);
    if (!(wide ? SetWindowLongPtrW(window, GWLP_WNDPROC, ours) : SetWindowLongPtrA(window, GWLP_WNDPROC, ours)))
        log_line("could not watch the window for clicks");
}

void take_clicks(float x, float y, float width, float height, bool pass)
{
    asked.push_back({x, y, width, height, pass});
}

void finish_click_areas()
{
    std::scoped_lock hold(lock);
    areas.swap(asked);
    asked.clear();
    if (areas.empty())
        clicks.clear();
    paste_watched = std::exchange(paste_asked, false);
    pasted = pasted && paste_watched;
}

bool next_click(float &x, float &y)
{
    std::scoped_lock hold(lock);
    if (clicks.empty())
        return false;
    x = clicks.front().x;
    y = clicks.front().y;
    clicks.pop_front();
    return true;
}

bool alt_held() { return watched && GetForegroundWindow() == watched && GetAsyncKeyState(VK_MENU) < 0; }

bool paste_pressed()
{
    std::scoped_lock hold(lock);
    paste_asked = true;
    return std::exchange(pasted, false);
}

std::string clipboard_text()
{
    std::string text;
    if (!OpenClipboard(watched))
        return text;
    if (const HANDLE data = GetClipboardData(CF_UNICODETEXT))
        if (const auto *letters = static_cast<const wchar_t *>(GlobalLock(data)))
        {
            // Codes are plain ASCII; anything else only has to stay "not a code".
            const std::size_t most = GlobalSize(data) / sizeof(wchar_t);
            for (std::size_t i = 0; i < most && i < 20'000 && letters[i]; ++i)
                text += letters[i] < 128 ? static_cast<char>(letters[i]) : '?';
            GlobalUnlock(data);
        }
    CloseClipboard();
    return text;
}

bool copy_text(const std::string &text)
{
    const HGLOBAL data = GlobalAlloc(GMEM_MOVEABLE, (text.size() + 1) * sizeof(wchar_t));
    auto *letters = data ? static_cast<wchar_t *>(GlobalLock(data)) : nullptr;
    bool copied = false;
    if (letters)
    {
        std::ranges::copy(text, letters); // ASCII only
        letters[text.size()] = 0;
        GlobalUnlock(data);
        if (OpenClipboard(watched))
        {
            copied = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, data);
            CloseClipboard();
        }
    }
    if (data && !copied) // otherwise it is the clipboard's now
        GlobalFree(data);
    return copied;
}

bool on_game_thread(std::function<void()> work)
{
    HWND window;
    {
        std::scoped_lock hold(lock);
        if (!watched)
            return false;
        window = watched;
        jobs.push_back(std::move(work));
    }
    return PostMessageW(window, job_message, 0, 0);
}
