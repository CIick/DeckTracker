#pragma once
#include <string>
#include <vector>

class Catalog;

// Makes the pictures the deck panels and the design page are built from, out of
// the game's own art and fonts, and puts them on the shelf under "book/".
// Returns a line for the overlay about each font: its name, line height and
// letter widths. Throws std::runtime_error if the game's files have changed.
std::vector<std::string> make_book(const Catalog &game);
