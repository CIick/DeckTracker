#include "desk.h"

#include <algorithm>
#include <cstdio>
#include <stdexcept>
#include <tuple>

// A deck on its way out can look like the wanted one for a moment, so it has to stay so.
constexpr double SETTLED_SECONDS = 0.25;
constexpr double SILENT_SECONDS = 3; // no change for this long: the server has turned the rest down

static std::string cards(int count) { return std::to_string(count) + (count == 1 ? " card" : " cards"); }

void Desk::note(const std::string &new_state, const std::string &new_text)
{
    state = new_state;
    text = new_text;
}

void Desk::paste(const std::string &pasted_text)
{
    if (importing)
        return;
    try
    {
        pasted = from_code(pasted_text);
        note("ready", "");
    }
    catch (const std::invalid_argument &error)
    {
        pasted.reset();
        note("bad", error.what());
    }
}

void Desk::import(bool in_duel, double time)
{
    if (importing || !pasted)
        return;
    if (in_duel)
        return note("bad", "You cannot change your deck during a duel.");
    if (!mine || !mine->id)
        return note("bad", "You have no deck equipped.");
    const DeckList target = possible(*mine, *pasted);
    if (!target.size())
        return note("bad", "You have none of these cards, so your deck was left as it is.");
    if (mine->cards.same(target))
        return note("done", target.same(*pasted) ? "Your deck is already like this." : "Your deck already has all of these cards that you own.");

    const auto plan = import_plan(*mine, target);
    say("importing a deck with " + std::to_string(plan.size()) + " changes; the code of the one before: " + to_code(mine->cards));
    if (!send(mine->id, plan))
        return note("bad", "This version of the game is not supported yet. Your deck was not changed.");
    importing = Import{target, time, time, std::nullopt, mine->cards};
    note("busy", "Importing...");
}

void Desk::forget()
{
    mine.reset();
    pasted.reset();
    importing.reset();
    note("", "");
}

void Desk::see(EquippedDeck now, double time)
{
    mine = std::move(now);
    if (!importing)
        return;
    if (!mine->cards.same(importing->seen))
    {
        importing->seen = mine->cards;
        importing->changed = time;
    }
    if (!mine->cards.same(importing->target))
        importing->done.reset();
    else if (!importing->done)
        importing->done = time;
    if (importing->done && time - *importing->done >= SETTLED_SECONDS)
        finish(true, *importing->done);
    else if (time - importing->changed >= SILENT_SECONDS)
        finish(false, time);
}

void Desk::finish(bool complete, double time)
{
    const DeckList target = importing->target;
    char seconds[32];
    snprintf(seconds, sizeof(seconds), "%.1f seconds", time - importing->started);
    importing.reset();
    const int put_in = mine->cards.size(), wanted = pasted ? pasted->size() : target.size();
    if (complete && target.size() == wanted)
        note("done", "Imported " + cards(put_in) + " in " + seconds + ".");
    else if (complete)
        note("partly", "Imported " + std::to_string(put_in) + " of " + cards(wanted) + " in " + seconds + ". You do not have the ones in red.");
    else
    {
        // Named, because the reason is the game's: too many for this deck, or not allowed here
        std::string names;
        const auto missing = [&](const auto &asked, const auto &there) {
            for (const auto &[card, copies] : asked)
            {
                const int *found = there.find(card);
                if (const int short_by = copies - (found ? *found : 0); short_by > 0)
                    names += (names.empty() ? "" : ", ") + std::to_string(short_by) + " " + spells.spell(SideCard{card}.card).name;
            }
        };
        missing(target.main, mine->cards.main);
        missing(target.side, mine->cards.side);
        missing(target.gear, mine->cards.gear);
        note("partly", names.empty() ? "The game kept some of your old cards in the deck." : "The game did not accept " + names + ".");
    }
    say("import: " + text);
}

std::string Desk::lines() const
{
    const auto plain = [](std::string value) {
        std::ranges::replace_if(value, [](char letter) { return letter == '\t' || letter == '\n'; }, ' ');
        return value;
    };
    std::string result;
    if (mine && mine->id)
        result += "\ncode\t" + to_code(mine->cards) + "\t" + plain(mine->name);
    if (!state.empty())
        result += "\ndesk\t" + state + "\t" + plain(text);
    if (pasted)
        result += "\npasted\t" + to_code(*pasted);
    const DeckList *shown = pasted ? &*pasted : mine ? &mine->cards : nullptr;
    if (!shown)
        return result;

    const DeckList have = pasted ? (mine ? possible(*mine, *pasted) : DeckList{}) : *shown;
    const auto section = [&](const char *name, const auto &wanted, const auto &owned, bool from_gear) {
        std::vector<std::tuple<int, std::string, std::string>> rows;
        for (const auto &[card, copies] : wanted)
        {
            const SpellInfo &spell = spells.spell(SideCard{card}.card);
            const int *there = owned.find(card);
            rows.emplace_back(spell.sort_cost, spell.name,
                              "\nslot\t" + std::string(name) + "\t" + spell.cost + "\t" + plain(spell.name) + "\t" + spell.school + "\t" +
                                  std::to_string(copies) + "\t" + std::to_string(there ? *there : 0) + "\t" + spells.card(spell, from_gear) +
                                  "\t" + spell.kind + "\t" + spells.icon(spell.image));
        }
        std::ranges::sort(rows);
        for (const auto &[cost, spell_name, row] : rows)
            result += row;
    };
    section("main", shown->main, have.main, false);
    section("side", shown->side, have.side, false);
    section("gear", shown->gear, have.gear, true);
    return result;
}
