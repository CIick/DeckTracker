#pragma once
#include <filesystem>
#include <string>

// Where the tracker keeps its few files: DeckTracker in the user's local app data.
extern std::filesystem::path data_dir;

void log_line(const std::string &text); // to log.txt in that folder
