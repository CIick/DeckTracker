#pragma once
#include <filesystem>
#include <string>

// Folder of this project, from deck_tracker.txt next to the game.
extern std::filesystem::path project_dir;

void log_line(const std::string &text);
