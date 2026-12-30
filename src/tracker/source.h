#pragma once
#include <initializer_list>
#include <optional>
#include <string>
#include <vector>

#include "model.h"
#include "view.h"

enum class Phase : std::int32_t
{
    starting = 0,
    pre_planning = 1,
    planning = 2,
    pre_execution = 3,
    execution = 4,
    resolution = 5,
    victory = 6,
    ended = 7,
    max = 10,
};

struct Snapshot
{
    Phase phase;
    int round;
    std::vector<HandCard> hand;
    std::vector<Fighter> fighters;
    int my_slot;
    std::vector<Event> events;
    Pips pips;
};

struct EquippedDeck
{
    std::string name;
    Cards chosen, from_gear;
};

using Path = std::initializer_list<const char *>; // names of windows, each inside the one before

// Where the tracker gets what it knows about the game. Any of these may throw ReadError.
struct Source
{
    virtual ~Source() = default;
    virtual bool in_world() const = 0;              // whether a character has been found since the game started
    virtual std::optional<Snapshot> snapshot() = 0; // the duel I am in, if any
    virtual EquippedDeck deck() = 0;
    virtual bool exists(Path path) = 0;              // whether there is such a window, visible or not
    virtual std::optional<Box> box(Path path) = 0;   // where it is; nothing unless all of the path is visible
};
