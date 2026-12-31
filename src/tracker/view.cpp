#include "view.h"

#include <algorithm>
#include <cstdio>
#include <vector>

static std::string text_of(const std::string &value)
{
    std::string result = value;
    std::ranges::replace_if(result, [](char letter) { return letter == '\t' || letter == '\n'; }, ' ');
    return result;
}
static std::string text_of(int value) { return std::to_string(value); }

template <typename... Fields> static std::string line(const std::string &kind, const Fields &...fields)
{
    return "\n" + (kind + ... + ("\t" + text_of(fields)));
}

std::string place(const std::string &name, const Box &box)
{
    std::string result = name;
    char number[32];
    for (const double part : box)
    {
        snprintf(number, sizeof(number), "\t%.5f", part);
        result += number;
    }
    return result;
}

// Versions of a spell that look the same to the player share a row.
struct Row
{
    std::vector<const SpellInfo *> same;
    int copies = 0, total = 0;
};
using Rows = Ordered<std::pair<std::string, std::string>, Row>;

static Row &row_of(Rows &rows, const SpellInfo &spell)
{
    Row &row = rows[{spell.name, spell.cost}];
    row.same.push_back(&spell);
    return row;
}

static std::vector<Row> by_cost(const Rows &rows)
{
    std::vector<Row> result;
    for (const auto &[key, row] : rows)
        result.push_back(row);
    std::ranges::stable_sort(result, {}, [](const Row &row) { return std::pair(row.same[0]->sort_cost, row.same[0]->name); });
    return result;
}

// The pictures of whole cards there are for a row, one for each version.
static std::string cards_of(const Row &row, Spells &spells, const std::set<Template> &gear)
{
    std::string result;
    for (const SpellInfo *spell : row.same)
        if (const std::string card = spells.card(*spell, gear.contains(spell->id)); !card.empty())
            result += (result.empty() ? "" : "|") + card;
    return result;
}

std::string render(const DuelState &duel, std::pair<int, int> record, Spells &spells)
{
    const int left = duel.deck.left();
    std::string result = line("deck", duel.deck_name, record.first, record.second).substr(1);
    result += line("round", duel.round);
    result += line("count", static_cast<int>(duel.deck.hand_size()), left, duel.deck.total());
    result += line("pips", duel.pips.normal, duel.pips.power, duel.pips.shadow, duel.pips.school);
    result += line("phase", std::string(duel.planning ? "planning" : "playing"));

    Rows rows;
    for (const auto &[card, copies] : duel.deck.copies())
    {
        Row &row = row_of(rows, spells.spell(card));
        row.copies += copies.left;
        row.total += copies.total;
    }
    Ordered<Template, int> numbers; // card -> its row
    int number = 0;
    for (const Row &row : by_cost(rows))
    {
        ++number;
        for (const SpellInfo *spell : row.same)
            numbers[spell->id] = number;
        const SpellInfo &info = *row.same[0];
        char chance[16];
        snprintf(chance, sizeof(chance), "%.0f", 100 * draw_chance(row.copies, left));
        result += line("card", info.cost, info.name, info.school, spells.art(info.image), row.copies, row.total,
                       std::string(chance), cards_of(row, spells, duel.gear), info.kind, spells.icon(info.image));
    }
    result += "\ndrawn";
    for (const Template card : duel.deck.drawn())
        result += "\t" + std::to_string(numbers[card]);

    Rows side;
    int side_left = 0, side_total = 0;
    for (const auto &[card, copies] : duel.deck.side_copies())
    {
        Row &row = row_of(side, spells.spell(card));
        row.copies += copies.left, side_left += copies.left;
        row.total += copies.total, side_total += copies.total;
    }
    if (side_total)
        result += line("side", side_left, side_total);
    for (const Row &row : by_cost(side))
    {
        const SpellInfo &info = *row.same[0];
        char chance[16];
        snprintf(chance, sizeof(chance), "%.0f", 100 * draw_chance(row.copies, side_left));
        result += line("sidecard", info.cost, info.name, info.school, spells.art(info.image), row.copies, row.total,
                       std::string(chance), cards_of(row, spells, {}), info.kind, spells.icon(info.image));
    }

    for (const Fighter &foe : duel.fighters.foes())
    {
        result += line("foe", foe.name);
        Rows casts;
        if (const Cards *seen = duel.log.casts.find(foe.slot))
            for (const auto &[card, times] : *seen)
                row_of(casts, spells.spell(card)).copies += times;
        for (const Row &row : by_cost(casts))
        {
            const SpellInfo &info = *row.same[0];
            result += line("cast", info.cost, info.name, info.school, spells.art(info.image), row.copies, cards_of(row, spells, {}),
                           info.kind, spells.icon(info.image));
        }
    }
    return result;
}
