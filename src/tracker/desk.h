#pragma once
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "catalog.h"
#include "deck_code.h"

// The "Import deck" page: my deck as a code, and the deck of a code that was pasted.
class Desk
{
public:
    // Asks the game for these changes to the deck with this number; false if it cannot.
    using Send = std::function<bool(std::uint64_t, const std::vector<DeckChange> &)>;
    using Say = std::function<void(const std::string &)>;

    Desk(Spells &spells, Send send, Say say) : spells(spells), send(std::move(send)), say(std::move(say)) {}

    void see(EquippedDeck now, double time); // my deck as it is now
    void forget();                           // that character has left
    void paste(const std::string &text);
    void import(bool in_duel, double time);
    bool busy() const { return importing.has_value(); } // the deck should be read again and again

    std::string lines() const; // for the message to the overlay, each with a line break before it

private:
    struct Import
    {
        DeckList target;
        double started, changed;    // when it began, and when the deck last changed
        std::optional<double> done; // when the deck became the wanted one
        DeckList seen;
    };
    void note(const std::string &state, const std::string &text);
    void finish(bool complete, double time);

    Spells &spells;
    Send send;
    Say say;
    std::optional<EquippedDeck> mine;
    std::optional<DeckList> pasted;
    std::optional<Import> importing;
    std::string state, text;
};
