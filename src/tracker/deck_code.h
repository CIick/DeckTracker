#pragma once
// Deck codes: a whole deck as a short text to share, and what to change to get from one deck to another.
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "model.h"

// A card for the side deck. Treasure cards can carry an enchantment.
struct SideCard
{
    Template card = 0, enchantment = 0;
    auto operator<=>(const SideCard &) const = default;
};
using SideCards = Ordered<SideCard, int>;

struct DeckList
{
    Cards main;
    SideCards side; // treasure cards
    Cards gear;     // cards from my gear that are switched on
    int size() const;
    bool same(const DeckList &other) const; // whatever the order
};

// My equipped deck, with what I could put in it
struct EquippedDeck
{
    std::string name;
    DeckList cards;
    Cards left_out;             // cards from my gear that are switched off
    std::uint64_t id = 0;       // the deck item's own number; 0 without a deck
    std::set<Template> known;   // spells I have learned
    SideCards owned;            // treasure cards in my book, not in the deck
};

std::string to_code(const DeckList &deck);

// Finds the deck code in a text. Throws std::invalid_argument, with a reason for
// the player, if there is none or any part of it is damaged.
DeckList from_code(std::string_view text);

struct DeckChange
{
    enum class Kind
    {
        remove, remove_side, switch_off,
        add, add_side, switch_on,
    } kind;
    SideCard card;
    bool operator==(const DeckChange &) const = default;
};

// As much of the wanted deck as I have the cards for
DeckList possible(const EquippedDeck &now, const DeckList &wanted);

// Empties the deck, the side deck and the gear's cards, then puts in `target`: one change for each copy.
std::vector<DeckChange> import_plan(const EquippedDeck &now, const DeckList &target);
