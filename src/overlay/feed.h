#pragma once
#include <optional>
#include <string>

// Passes the tracker's latest message to the overlay script, which runs on the
// game's drawing thread.
void set_message(const std::string &message);
std::optional<std::string> latest_message(); // nothing until there is one
