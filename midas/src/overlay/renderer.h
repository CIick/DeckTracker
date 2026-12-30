#pragma once
#include <string>

struct IDirect3DTexture9;

// Hooks Direct3D 9 so the overlay is drawn into the game's own frame.
bool install_renderer();

// A PNG, named by its path inside the run folder, loaded on first use; null if it cannot be loaded.
IDirect3DTexture9 *texture(const std::string &name);

// Where the mouse is in the frame; false when it is not over the game. This only
// asks Windows for the position, so the game still gets every move.
bool mouse_position(float &x, float &y);
