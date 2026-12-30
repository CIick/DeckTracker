#pragma once
#include <memory>
#include <string>

#include "picture.h"

// Pictures made by the tracker, for the overlay to draw by name. They are only
// kept in memory: nothing from the game is saved to disk.
void put_picture(const std::string &name, Picture picture);
bool has_picture(const std::string &name);
std::shared_ptr<const Picture> find_picture(const std::string &name); // null if there is none

// The game's text font, a TrueType file.
void put_font(std::string file);
std::shared_ptr<const std::string> find_font(); // null until it is known
