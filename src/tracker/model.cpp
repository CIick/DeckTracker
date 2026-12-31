#include "model.h"

DeckState::DeckState(const Cards &all, const Cards &side_deck)
{
    for (const auto &[card, copies] : all)
        if (copies > 0)
            contents[card] = copies;
    for (const auto &[card, copies] : side_deck)
        if (copies > 0)
            side_contents[card] = copies;
}

void DeckState::see_hand(std::vector<HandCard> cards)
{
    for (const HandCard &card : hand)
        if (!std::ranges::contains(cards, card.spell_id, &HandCard::spell_id))
            gone.push_back(card);
    hand = std::move(cards);
    for (const HandCard &card : hand)
    {
        // An enchantment can change a card's template; the one it was drawn as is kept.
        if (taken.find(card.spell_id) || side_taken.find(card.spell_id))
            continue;
        if (card.from_side_deck)
            side_taken[card.spell_id] = card.card;
        else if (!card.enchantment || !was_in_hand(card))
            taken[card.spell_id] = card.card;
    }
}

// An enchanted card can also be a new one, in place of the card and the enchantment it was made from.
// It is no draw, and takes over whatever is known about that card.
bool DeckState::was_in_hand(const HandCard &card)
{
    auto from = std::ranges::find(gone.rbegin(), gone.rend(), card.card, &HandCard::card);
    if (from == gone.rend() && !lists(card.card))
        from = std::ranges::find_if(gone.rbegin(), gone.rend(), [&](const HandCard &old) { return old.card != card.enchantment; });
    if (from == gone.rend())
        return false;
    for (auto *pile : {&taken, &side_taken})
        if (const Template *drawn_as = pile->find(from->spell_id))
        {
            const Template kept = *drawn_as;
            pile->remove(from->spell_id);
            (*pile)[card.spell_id] = kept;
        }
    gone.erase(std::next(from).base());
    return true;
}

void DeckState::round_over() { gone.clear(); }

void DeckState::return_card(std::uint32_t spell_id) { taken.remove(spell_id); }

void DeckState::reshuffle()
{
    Ordered<std::uint32_t, Template> held;
    for (const auto &[id, card] : taken)
        if (std::ranges::contains(hand, id, &HandCard::spell_id))
            held[id] = card;
    taken = held;
}

std::vector<Template> DeckState::drawn() const
{
    std::vector<Template> result;
    for (const auto &[id, card] : taken)
        result.push_back(card);
    return result;
}

static Ordered<Template, DeckState::Copies> count(const Cards &contents, const Ordered<std::uint32_t, Template> &taken)
{
    Ordered<Template, DeckState::Copies> result;
    for (const auto &[card, count] : contents)
        result[card] = {count, count};
    for (const auto &[id, card] : taken)
    {
        DeckState::Copies &copies = result[card];
        if (copies.left > 0)
            --copies.left;
        else
            ++copies.total;
    }
    return result;
}

Ordered<Template, DeckState::Copies> DeckState::copies() const { return count(contents, taken); }
Ordered<Template, DeckState::Copies> DeckState::side_copies() const { return count(side_contents, side_taken); }

int DeckState::left() const
{
    int sum = 0;
    for (const auto &[card, copies] : copies())
        sum += copies.left;
    return sum;
}

int DeckState::total() const
{
    int sum = 0;
    for (const auto &[card, copies] : copies())
        sum += copies.total;
    return sum;
}

double draw_chance(int copies, int cards_left) { return cards_left > 0 ? static_cast<double>(copies) / cards_left : 0; }

void CastLog::planning(std::vector<Event> events)
{
    leftover = std::move(events);
    used = 0;
}

std::vector<Event> CastLog::playing(const std::vector<Event> &events)
{
    if (events == leftover)
        return {};
    std::vector<Event> fresh;
    if (events.size() > used)
        fresh.assign(events.begin() + static_cast<std::ptrdiff_t>(used), events.end());
    used = std::max(used, events.size());
    for (const Event &event : fresh)
        if (event.kind == START_CAST && event.spell)
            ++casts[event.who][event.spell];
    return fresh;
}

void Fighters::see(const std::vector<Fighter> &now)
{
    present.clear();
    for (const Fighter &fighter : now)
    {
        present.insert(fighter.slot);
        by_slot[fighter.slot] = fighter;
    }
}

std::vector<Fighter> Fighters::foes() const
{
    std::vector<Fighter> result;
    for (const auto &[slot, fighter] : by_slot)
        if (!fighter.mine)
            result.push_back(fighter);
    return result;
}

std::optional<bool> Fighters::won() const
{
    bool any = false, standing = false, standing_here = false;
    for (const Fighter &foe : foes())
    {
        any = true;
        if (foe.health > 0)
        {
            standing = true;
            standing_here |= present.contains(foe.slot);
        }
    }
    if (any && !standing)
        return true;
    return standing_here ? std::optional(false) : std::nullopt;
}
