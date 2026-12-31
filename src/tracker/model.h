#pragma once
// Deck counting, draw chances and opponents' casts. No game code here.
#include <algorithm>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

// A small map that keeps the order things were added in.
template <typename Key, typename Value> class Ordered
{
public:
    Value *find(const Key &key)
    {
        const auto at = std::ranges::find(items, key, &std::pair<Key, Value>::first);
        return at == items.end() ? nullptr : &at->second;
    }
    const Value *find(const Key &key) const { return const_cast<Ordered *>(this)->find(key); }
    Value &operator[](const Key &key)
    {
        if (Value *value = find(key))
            return *value;
        return items.emplace_back(key, Value{}).second;
    }
    void remove(const Key &key)
    {
        std::erase_if(items, [&](const auto &item) { return item.first == key; });
    }
    auto begin() const { return items.begin(); }
    auto end() const { return items.end(); }
    std::size_t size() const { return items.size(); }
    bool operator==(const Ordered &) const = default;

private:
    std::vector<std::pair<Key, Value>> items;
};

using Template = std::uint32_t;        // the game's number for a kind of card
using Cards = Ordered<Template, int>;  // how many of each

struct HandCard
{
    std::uint32_t spell_id; // one physical card in a duel
    Template card;
    bool from_side_deck = false; // treasure cards are drawn from a separate pile, with the Draw button
    bool from_gear = false;
    Template enchantment = 0; // the spell it was enchanted with, or 0
    bool operator==(const HandCard &) const = default;
};

// What is left in my deck, worked out from what has been drawn.
//
// The game is never told the contents of the shuffled deck, so this is
// "everything the deck started with, minus every card that has shown up".
class DeckState
{
public:
    struct Copies
    {
        int left = 0, total = 0;
        bool operator==(const Copies &) const = default;
    };

    DeckState() = default;
    explicit DeckState(const Cards &contents, const Cards &side_deck = {});
    void see_hand(std::vector<HandCard> cards);
    void round_over(); // the cards that left the hand so far were played or discarded, not enchanted
    void return_card(std::uint32_t spell_id); // a card went back into the deck (a fizzle)
    void reshuffle();                         // everything not in hand went back

    std::size_t hand_size() const { return hand.size(); }
    std::vector<Template> drawn() const; // oldest first
    Ordered<Template, Copies> copies() const; // cards not known about are added
    Ordered<Template, Copies> side_copies() const; // the same for the side deck
    int left() const;
    int total() const;
    bool lists(Template card) const { return contents.find(card); } // whether the deck started with one

private:
    bool was_in_hand(const HandCard &card);

    Cards contents, side_contents;
    Ordered<std::uint32_t, Template> taken; // spell_id -> what it was when first seen
    Ordered<std::uint32_t, Template> side_taken; // from the side deck; the game stops marking them after a round
    std::vector<HandCard> hand, gone; // gone: what left the hand in this round
};

// Chance that the next card drawn is one of `copies`.
double draw_chance(int copies, int cards_left);

// The kinds of event in the game's list of what happens in a round that are used here
enum : std::int32_t
{
    START_CAST = 0x00,
    MISS = 0x17,
    RESHUFFLE = 0x28,
    ACTION_DONE = 0x56,
};

struct Event
{
    std::int32_t kind, who;    // who: the place in the circle of the one acting
    std::uint32_t spell;       // its template; for ACTION_DONE, the spell_id of the card used
    std::uint64_t address = 0; // where the event is, to tell a new list from a leftover
    bool operator==(const Event &) const = default;
};

// Turns the event list, read again and again, into "who cast what", counting each cast once.
//
// The game keeps a round's events into the next round's planning phase, after
// the round number has moved on. So lists are only read while a round plays out,
// and one that is unchanged since planning is a leftover from the round before.
class CastLog
{
public:
    void planning(std::vector<Event> events);
    std::vector<Event> playing(const std::vector<Event> &events); // returns the new ones

    Ordered<std::int32_t, Cards> casts;

private:
    std::size_t used = 0;
    std::vector<Event> leftover;
};

struct Fighter
{
    std::int32_t slot;
    std::string name;
    std::int32_t health;
    bool mine; // on my team
};

// Everyone who has been in the duel, with the health they were last seen at. The
// game drops a defeated opponent from its list; it is kept here, so that its
// casts stay on screen and the result can still be worked out.
class Fighters
{
public:
    void see(const std::vector<Fighter> &now);
    std::vector<Fighter> foes() const;

    // True if every opponent was seen to go down, false if one still stands (I died
    // or fled). Nothing if living opponents just vanished, which happens when a duel
    // is torn down after a disconnect: that is not a result.
    std::optional<bool> won() const;

private:
    Ordered<std::int32_t, Fighter> by_slot;
    std::set<std::int32_t> present;
};

struct Pips
{
    int normal = 0, power = 0, shadow = 0; // a power pip is worth two for spells of my own school
    std::string school;
};

struct DuelState
{
    DeckState deck;
    std::string deck_id;    // for the record
    std::string deck_name;
    std::set<Template> gear; // cards only my gear provides
    int round = 0;
    Pips pips;
    bool planning = true; // choosing a card, rather than watching the round play out
    Fighters fighters;
    CastLog log;
};
