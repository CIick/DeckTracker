#include "input.h"

#include <Windows.h>
#include <windowsx.h>

#include <deque>
#include <mutex>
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
    watched = window;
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
