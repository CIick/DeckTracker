#pragma once
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "desk.h"
#include "memory.h"
#include "record.h"
#include "source.h"

// Reads the duel, keeps count, and says what the overlay should show.
class Tracker
{
public:
    // What it needs from outside, so that it can be tested without the game
    struct Outside
    {
        std::function<void(const std::string &)> show; // the message for the overlay
        std::function<void(const std::string &)> say;  // a line for the log
        std::function<double()> clock;                 // in seconds
        Desk::Send send = [](auto, const auto &) { return false; }; // changes to my deck, for the game
    };

    Tracker(Source &game, Spells &spells, Record &record, std::vector<std::string> fonts, Outside outside)
        : game(game), spells(spells), record(record), fonts(std::move(fonts)), outside(std::move(outside)),
          desk(spells, this->outside.send, this->outside.say) {}

    void step(); // call again and again

    // From the page for importing a deck
    void paste(const std::string &text) { desk.paste(text); }
    void import_deck() { desk.import(duel.has_value(), outside.clock()); }
    bool importing() const { return desk.busy(); } // then step() should be called more often

    static constexpr const char *HIDE = "hide"; // the message for showing nothing
    static constexpr const char *IDLE = "idle"; // in a message for the design picker only: there is no duel

private:
    void find_windows(double now);
    void show_preview(double now);
    void show(const DuelState &duel);
    std::optional<DuelState> equipped();
    void update(const Snapshot &now);
    void apply(const std::vector<Event> &events, int my_slot);
    void finish(bool logged_out);

    Source &game;
    Spells &spells;
    Record &record;
    std::vector<std::string> fonts; // for the page on which a design is picked
    Outside outside;
    Desk desk;

    std::optional<DuelState> duel, preview;
    double seen = 0, windows_at = -1000, preview_at = -1000;
    bool playing = true; // whether a character is in the world, as far as is known
    std::vector<std::string> places;
};

// Tracks the game this DLL is in, for as long as it runs.
void run_tracker();
