#pragma once

// Runs OnFrame(width, height) from deck_tracker.luau. Must be called between ImGui::NewFrame and Render.
void run_frame(float width, float height);
