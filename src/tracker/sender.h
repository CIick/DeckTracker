#pragma once
#include <cstdint>
#include <vector>

#include "deck_code.h"
#include "memory.h"

// Changes the equipped deck the way the game's own deck page does: it asks the
// game to send its messages for adding or removing a card. The server checks each
// one, as always, and the game then updates itself from the server's answers.
//
// This is the only code that calls anything in the game. The few functions it
// needs are found by how the game's own "add card" code uses them.
class Sender
{
public:
    explicit Sender(const Memory &memory); // throws ReadError if they are not there

    // Must run on the thread that handles the game's window.
    void send(std::uint64_t deck, const std::vector<DeckChange> &changes) const;

private:
    void send(std::uint64_t deck, const DeckChange &change) const;

    Address start, set_name, field, set_int, set_id, set_byte, finish, release, end; // functions
    Address messages, connection;                                                    // globals
};
