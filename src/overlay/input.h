#pragma once
#include <functional>
#include <string>

struct HWND__;

// The overlay leaves the game's input alone, except for left clicks on areas it
// asks for: its buttons on the settings page and the pages they open. Areas last one frame, so
// a script that stops drawing also stops taking clicks. All in frame coordinates.
void take_clicks(float x, float y, float width, float height, bool pass);
void finish_click_areas(); // call after the script has run

// The oldest click taken and not yet read; false when there is none.
bool next_click(float &x, float &y);

// Called every frame with the window drawn to and the size of its frame.
void watch_window(HWND__ *window, unsigned frame_width, unsigned frame_height);

bool alt_held(); // only while the game is the window in front

// Whether Ctrl+V was pressed since the last frame. The game does not see it for as long as this is asked in every frame.
bool paste_pressed();

std::string clipboard_text(); // "" if there is none
bool copy_text(const std::string &text);

// Does this on the thread that handles the game's window, soon. False if there is no window yet.
bool on_game_thread(std::function<void()> work);
