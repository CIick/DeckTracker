#pragma once

// Runs OnFrame(width, height) from midas/mods/deck_tracker.luau, reloading the
// file when it changes. Must be called between ImGui::NewFrame and Render.
void run_frame(float width, float height);
