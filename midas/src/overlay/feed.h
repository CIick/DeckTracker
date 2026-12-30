#pragma once
#include <optional>
#include <string>

// Listens on \\.\pipe\w101-deck-tracker-<pid> for messages from the tracker.
void start_feed();

// The latest message, or nothing while no tracker is connected.
std::optional<std::string> latest_message();
