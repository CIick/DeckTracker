#include "tracker.h"

// Reads can fail for a moment while the game rebuilds its lists. Only a duel that
// has been gone this long is over.
constexpr double GONE_SECONDS = 1.5;
constexpr double WINDOWS_SECONDS = 0.3;
constexpr double PREVIEW_SECONDS = 1;

// The health globe and the rest around it. The game makes it when a character enters the world and removes
// it on logout; WorldView itself stays, and holds the character page too.
constexpr Path WORLD = {"WorldView", "windowHUD"};
constexpr Path DECK_COUNTER = {"WorldView", "PlanningPhase", "Alignment", "PlanningPhaseSubWindow",
                               "SpellSelection", "Hand", "DeckCounter"};

static bool playing_out(Phase phase) { return phase == Phase::execution || phase == Phase::resolution; }
static bool over(Phase phase) { return phase == Phase::victory || phase == Phase::ended || phase == Phase::max; }

void Tracker::step()
{
    std::optional<Snapshot> now;
    try
    {
        now = game.snapshot();
    }
    catch (const ReadError &)
    {
        // looked at again in a moment
    }
    const double time = outside.clock();
    find_windows(time);
    const bool logged_out = now && !playing;
    if (logged_out)
        now.reset(); // the game keeps the old duel in memory

    if (now && over(now->phase))
    {
        // Never starts a duel, so a finished one still in memory is recorded once.
        // Duel ids are no help here: the game reuses them.
        if (duel)
        {
            update(*now);
            finish(false);
        }
    }
    else if (now)
    {
        if (!duel && (duel = equipped())) // if it could not be read, tried again next time
            outside.say("duel started: " + duel->deck_name + ", " + std::to_string(duel->deck.total()) + " cards");
        if (duel)
        {
            seen = time;
            update(*now);
        }
    }
    else if (duel && time - seen > GONE_SECONDS)
        finish(logged_out); // or fled, or the game moved us out
    if (!duel)
        show_preview(time);
}

void Tracker::find_windows(double now)
{
    if (now - windows_at < WINDOWS_SECONDS)
        return;
    windows_at = now;
    places.clear();
    if (!game.in_world())
        return;
    try
    {
        playing = game.exists(WORLD);
        if (duel)
            if (const auto counter = game.box(DECK_COUNTER))
                places.push_back(place("counter", *counter));
    }
    catch (const ReadError &)
    {
        // windows come and go while they are read
    }
}

// Outside a duel there is only the design picker, which shows my equipped deck. It is
// ready before the settings page opens, so that the two can appear together.
void Tracker::show_preview(double now)
{
    if (!game.in_world())
        return outside.show(HIDE);
    if (now - preview_at >= PREVIEW_SECONDS || desk.busy())
    {
        preview_at = now;
        if (auto deck = equipped())
            preview = std::move(deck);
        else if (!playing)
        {
            preview.reset(); // that character has left
            desk.forget();
        }
    }
    show(preview ? *preview : DuelState{.deck_name = "No deck"});
}

void Tracker::show(const DuelState &state)
{
    std::string message = render(state, record.of(state.deck_id), spells);
    if (!duel)
        message += std::string("\n") + IDLE;
    for (const std::string &line : places)
        message += "\n" + line;
    message += desk.lines();
    for (const std::string &line : fonts)
        message += "\n" + line;
    outside.show(message);
}

std::optional<DuelState> Tracker::equipped()
{
    EquippedDeck deck;
    try
    {
        deck = game.deck();
    }
    catch (const ReadError &)
    {
        return std::nullopt;
    }
    // Records are kept by everything in the deck. The side deck is a pile of its own.
    Cards all = deck.cards.main, listed = deck.cards.main, side;
    for (const auto &[card, copies] : deck.cards.side)
        listed[card.card] += copies, side[card.card] += copies;
    DuelState result{.deck_id = deck_id(listed), .deck_name = deck.name, .round = 1};
    for (const auto &[card, copies] : deck.cards.gear)
    {
        all[card] += copies;
        if (!deck.cards.main.find(card))
            result.gear.insert(card);
    }
    desk.see(std::move(deck), outside.clock());
    result.deck = DeckState(all, side);
    return result;
}

void Tracker::update(const Snapshot &now)
{
    duel->round = now.round;
    duel->pips = now.pips;
    duel->planning = !playing_out(now.phase);
    duel->fighters.see(now.fighters);
    duel->deck.see_hand(now.hand);
    for (const HandCard &card : now.hand)
        if (card.from_gear && !duel->deck.lists(card.card))
            duel->gear.insert(card.card); // from something worn that does not say so in the game's files
    if (playing_out(now.phase))
        duel->deck.round_over();
    if (playing_out(now.phase))
        apply(duel->log.playing(now.events), now.my_slot);
    else if (!over(now.phase))
        duel->log.planning(now.events);
    show(*duel);
}

void Tracker::apply(const std::vector<Event> &events, int my_slot)
{
    bool missed = false;
    for (const Event &event : events)
    {
        if (event.who != my_slot)
            continue;
        if (event.kind == MISS)
            missed = true;
        else if (event.kind == RESHUFFLE)
            duel->deck.reshuffle();
        else if (event.kind == ACTION_DONE)
        {
            if (missed)
                duel->deck.return_card(event.spell);
            missed = false;
        }
    }
}

void Tracker::finish(bool logged_out)
{
    const DuelState done = std::move(*duel);
    duel.reset();
    const auto won = done.fighters.won();
    if (!won || (logged_out && !*won)) // after logging out, nobody had won yet
    {
        outside.say("duel ended without a result; not recorded");
        return;
    }
    if (!record.add(done, *won))
        outside.say("the result could not be saved");
    const auto [wins, losses] = record.of(done.deck_id);
    outside.say(std::string("duel over: ") + (*won ? "won" : "lost") + ", record " + std::to_string(wins) + "-" + std::to_string(losses));
}
