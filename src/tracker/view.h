#pragma once
#include <array>
#include <string>
#include <utility>

#include "catalog.h"
#include "model.h"

// Turns the duel into the text message the overlay script draws: one line per
// item, with fields separated by tabs (see overlay/deck_tracker.luau).
std::string render(const DuelState &duel, std::pair<int, int> record, Spells &spells);

// x, y, width and height as fractions of the frame, so the frame's size does not matter
using Box = std::array<double, 4>;

// A line for where one of the game's own windows is.
std::string place(const std::string &name, const Box &box);
