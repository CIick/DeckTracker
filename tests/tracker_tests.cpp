// Tests of the tracker, without the game:
//
//   tracker_tests                             run them
//
// and ways to see what it reads from an installed game:
//
//   tracker_tests spells <GameData>           every spell, one per line
//   tracker_tests gear <GameData> <id>...     the cards that pieces of gear add
//   tracker_tests pictures <GameData> <out>   the pictures it makes, as raw pixels
//   tracker_tests watch <pid> <seconds>       the messages for the overlay of a running game
#include <Windows.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <deque>
#include <fstream>
#include <iostream>
#include <map>

#include "../src/tracker/book.h"
#include "../src/tracker/catalog.h"
#include "../src/tracker/desk.h"
#include "../src/tracker/reader.h"
#include "../src/tracker/shelf.h"
#include "../src/tracker/tracker.h"

static int failures = 0;
static const char *current = "";

#define CHECK(what)                                                              \
    do                                                                           \
        if (!(what))                                                             \
        {                                                                        \
            ++failures;                                                          \
            printf("FAILED %s, line %d: %s\n", current, __LINE__, #what);        \
        }                                                                        \
    while (false)

struct Test
{
    const char *name;
    void (*run)();
};
static std::vector<Test> &tests()
{
    static std::vector<Test> all;
    return all;
}
#define TEST(name)                                                 \
    static void name();                                            \
    static const int added_##name = (tests().push_back({#name, name}), 0); \
    static void name()

constexpr Template CAT = 1, BLADE = 2, PIXIE = 3, WAND = 4;
using Copies = DeckState::Copies;

static Cards cards(std::initializer_list<std::pair<Template, int>> list)
{
    Cards result;
    for (const auto &[card, copies] : list)
        result[card] = copies;
    return result;
}
static DeckState deck() { return DeckState(cards({{CAT, 3}, {BLADE, 3}, {PIXIE, 3}, {WAND, 8}})); }
static Copies copies(const DeckState &deck, Template card)
{
    const auto all = deck.copies();
    const Copies *found = all.find(card);
    return found ? *found : Copies{-1, -1};
}

// --- deck counting

TEST(nothing_drawn_leaves_the_whole_deck)
{
    CHECK(deck().left() == 17 && deck().total() == 17 && deck().hand_size() == 0);
}

TEST(drawn_cards_leave_the_deck_once)
{
    DeckState d = deck();
    for (int i = 0; i < 5; ++i) // read many times per round
        d.see_hand({{10, CAT}, {11, CAT}, {12, PIXIE}});
    CHECK((copies(d, CAT) == Copies{1, 3}));
    CHECK((copies(d, PIXIE) == Copies{2, 3}));
    CHECK(d.left() == 14 && d.total() == 17 && d.hand_size() == 3);
}

TEST(a_played_or_discarded_card_does_not_go_back)
{
    DeckState d = deck();
    d.see_hand({{10, CAT}, {11, CAT}});
    d.see_hand({{11, CAT}});
    CHECK((copies(d, CAT) == Copies{1, 3}));
    CHECK(d.hand_size() == 1);
}

TEST(a_spell_runs_out)
{
    DeckState d = deck();
    d.see_hand({{10, CAT}, {11, CAT}, {12, CAT}});
    CHECK((copies(d, CAT) == Copies{0, 3}));
}

TEST(side_deck_cards_do_not_come_out_of_the_main_deck)
{
    DeckState d = deck();
    d.see_hand({{10, CAT}, {90, CAT, true}});
    CHECK((copies(d, CAT) == Copies{2, 3}));
    CHECK(d.hand_size() == 2);
}

TEST(enchanting_a_card_does_not_count_as_another_draw)
{
    DeckState d = deck();
    d.see_hand({{10, CAT}});
    d.see_hand({{10, 999}});
    CHECK(d.left() == 16);
    CHECK((copies(d, 999) == Copies{-1, -1}));
}

constexpr Template COLOSSAL = 485049421;

TEST(an_enchanted_card_that_is_a_new_one_is_not_another_draw)
{
    DeckState d = deck();
    d.see_hand({{10, CAT}, {11, PIXIE}, {90, COLOSSAL, true}});
    const int left = d.left();
    d.see_hand({{12, CAT, false, false, COLOSSAL}, {11, PIXIE}});
    CHECK((copies(d, CAT) == Copies{2, 3}));
    CHECK(d.left() == left && d.total() == 17);
    d.return_card(12); // it fizzled
    CHECK((copies(d, CAT) == Copies{3, 3}));
}

TEST(an_enchanted_card_with_a_new_template_is_not_another_draw)
{
    DeckState d = deck();
    d.see_hand({{10, CAT}, {90, COLOSSAL, true}});
    d.see_hand({{10, CAT}}); // the two do not have to leave together
    d.see_hand({});
    d.see_hand({{12, 999, false, false, COLOSSAL}});
    CHECK((copies(d, CAT) == Copies{2, 3}));
    CHECK((copies(d, 999) == Copies{-1, -1}));
    CHECK(d.left() == 16 && d.total() == 17);
}

TEST(a_treasure_card_stays_one_when_the_marks_go)
{
    DeckState d = deck();
    d.see_hand({{90, CAT, true}, {91, COLOSSAL, true}});
    d.see_hand({{90, CAT}, {91, COLOSSAL, true}}); // no longer marked
    CHECK(d.left() == 17 && d.total() == 17);
    d.see_hand({{92, CAT, false, false, COLOSSAL}}); // enchanted
    CHECK(d.left() == 17 && d.total() == 17);
}

TEST(the_side_deck_is_a_pile_of_its_own)
{
    DeckState d(cards({{CAT, 3}}), cards({{CAT, 2}, {BLADE, 8}}));
    const auto side = [&](Template card) { return *d.side_copies().find(card); };
    CHECK((side(CAT) == Copies{2, 2}) && (side(BLADE) == Copies{8, 8}));
    CHECK(d.left() == 3 && d.total() == 3);
    d.see_hand({{90, CAT, true}, {91, BLADE, true}, {10, CAT}});
    d.see_hand({{90, CAT}, {10, CAT}}); // one was played, and the other is no longer marked
    CHECK((side(CAT) == Copies{1, 2}) && (side(BLADE) == Copies{7, 8}));
    CHECK((copies(d, CAT) == Copies{2, 3}));
    d.see_hand({{92, CAT, false, false, COLOSSAL}}); // enchanted; whichever of the two it was, nothing was drawn
    d.reshuffle();
    CHECK((side(CAT) == Copies{1, 2}) && (side(BLADE) == Copies{7, 8}));
    d.see_hand({{93, PIXIE, true}}); // one that was not listed
    CHECK((side(PIXIE) == Copies{0, 1}));
}

TEST(a_card_drawn_enchanted_is_a_draw)
{
    DeckState d = deck();
    d.see_hand({{10, CAT}});
    d.see_hand({}); // played
    d.round_over();
    d.see_hand({{12, CAT, false, false, COLOSSAL}});
    CHECK((copies(d, CAT) == Copies{1, 3}));
}

TEST(a_fizzled_card_returns_and_can_be_drawn_again)
{
    DeckState d = deck();
    d.see_hand({{10, CAT}});
    d.see_hand({});
    d.return_card(10);
    CHECK(d.left() == 17);
    d.see_hand({{10, CAT}});
    CHECK(d.left() == 16);
}

TEST(a_reshuffle_returns_everything_but_the_hand)
{
    DeckState d = deck();
    d.see_hand({{10, CAT}, {11, PIXIE}});
    d.see_hand({{11, PIXIE}});
    d.reshuffle();
    CHECK((copies(d, CAT) == Copies{3, 3}));
    CHECK((copies(d, PIXIE) == Copies{2, 3}));
    CHECK(d.left() == 16);
}

TEST(a_card_missing_from_the_deck_list_is_added)
{
    DeckState d = deck();
    d.see_hand({{10, 77}});
    CHECK((copies(d, 77) == Copies{0, 1}));
    CHECK(d.left() == 17 && d.total() == 18);
    d.see_hand({{10, 77}, {11, 77}});
    CHECK((copies(d, 77) == Copies{0, 2}));
}

TEST(draw_chances)
{
    CHECK(draw_chance(3, 17) == 3.0 / 17);
    CHECK(draw_chance(0, 10) == 0 && draw_chance(4, 4) == 1 && draw_chance(0, 0) == 0);
    DeckState d = deck();
    d.see_hand({{10, CAT}, {11, WAND}, {12, WAND}});
    double sum = 0;
    for (const auto &[card, count] : d.copies())
        sum += draw_chance(count.left, d.left());
    CHECK(std::abs(sum - 1) < 1e-9);
}

// --- opponents' casts

static std::vector<Event> cast(int who, Template spell, std::uint32_t card, std::uint64_t at)
{
    return {{START_CAST, who, spell, at}, {ACTION_DONE, who, card, at + 1}};
}

TEST(casts_are_counted_once_across_reads_and_rounds)
{
    CastLog log;
    log.planning({});
    const auto first = cast(0, CAT, 50, 100);
    log.playing({first[0]});
    log.playing(first);
    log.playing(first);
    // the next round begins while the old events are still there
    log.planning(first);
    log.playing(first);
    CHECK(log.casts.size() == 1 && log.casts[0] == cards({{CAT, 1}}));
    auto second = cast(0, CAT, 51, 200);
    for (const Event &event : cast(1, PIXIE, 60, 210))
        second.push_back(event);
    log.playing(second);
    CHECK(log.casts.size() == 2 && log.casts[0] == cards({{CAT, 2}}) && log.casts[1] == cards({{PIXIE, 1}}));
}

TEST(new_events_are_reported_once)
{
    CastLog log;
    const std::vector<Event> events{{START_CAST, 4, CAT, 1}, {MISS, 4, CAT, 2}};
    CHECK(log.playing(events) == events);
    CHECK(log.playing(events).empty());
}

// --- result and record

static const Fighter ME{4, "", 100, true};

TEST(won_only_when_every_opponent_is_down)
{
    Fighters fighters;
    fighters.see({ME});
    CHECK(!fighters.won());
    fighters.see({ME, {0, "A", 0, false}, {1, "B", 5, false}});
    CHECK(fighters.won() == false);
    fighters.see({ME, {0, "A", 0, false}, {1, "B", 0, false}});
    CHECK(fighters.won() == true);
}

TEST(a_defeated_opponent_dropped_from_the_list_counts_as_down)
{
    // seen live: the victory phase lists only my side
    Fighters fighters;
    fighters.see({ME, {0, "Lost Soul", 55, false}});
    fighters.see({ME, {0, "Lost Soul", 0, false}});
    fighters.see({ME});
    CHECK(fighters.won() == true);
    CHECK(fighters.foes().size() == 1 && fighters.foes()[0].name == "Lost Soul");
}

TEST(living_opponents_vanishing_is_not_a_result)
{
    // seen live: rejoining a duel after a disconnect, just as it is torn down
    Fighters fighters;
    fighters.see({ME, {0, "Lost Soul", 55, false}});
    fighters.see({ME});
    CHECK(!fighters.won().has_value());
}

TEST(dying_is_a_loss)
{
    Fighters fighters;
    fighters.see({{4, "", 0, true}, {0, "Lost Soul", 55, false}});
    CHECK(fighters.won() == false);
}

static std::filesystem::path empty_folder()
{
    const auto folder = std::filesystem::temp_directory_path() / ("deck_tracker_tests_" + std::to_string(GetCurrentProcessId()));
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    return folder;
}

TEST(the_record_survives_a_restart_and_is_per_deck)
{
    const auto file = empty_folder() / "record.txt";
    DuelState one{.deck_id = "1x3", .deck_name = "One\tdeck\n", .round = 4}, two{.deck_id = "1x2", .deck_name = "Two", .round = 2};
    {
        Record record(file);
        CHECK((record.of("1x3") == std::pair(0, 0)));
        CHECK(record.add(one, true) && record.add(one, false) && record.add(two, true));
        CHECK((record.of("1x3") == std::pair(1, 1)));
    }
    Record record(file), another_game(file);
    CHECK((record.of("1x3") == std::pair(1, 1)) && (record.of("1x2") == std::pair(1, 0)));
    another_game.add(two, false);
    CHECK((record.of("1x2") == std::pair(1, 1)));
    std::ofstream(file, std::ios::app) << "damaged\n\nx\tx\tx\tx\tx\n";
    CHECK((record.of("1x2") == std::pair(1, 1)));
}

TEST(a_deck_is_known_by_its_cards)
{
    CHECK(deck_id(cards({{3, 4}, {1, 2}})) == "1x2,3x4");
    CHECK(deck_id(cards({{1, 2}, {3, 4}})) == "1x2,3x4");
    CHECK(deck_id(cards({{1, 2}, {3, 0}})) == "1x2");
}

// --- the message sent to the overlay

struct FakeSpells : Spells
{
    std::map<Template, SpellInfo> known;
    bool pictures = false;
    const SpellInfo &spell(Template id) override
    {
        return known.try_emplace(id, SpellInfo{.id = id, .name = std::to_string(id), .cost = "1", .sort_cost = 1}).first->second;
    }
    std::string art(const std::string &) override { return pictures ? "x.png" : ""; }
    std::string icon(const std::string &) override { return pictures ? "icon.png" : ""; }
    std::string card(const SpellInfo &spell, bool from_gear) override
    {
        return pictures && spell.id != PIXIE ? std::to_string(spell.id) + (from_gear ? "g.png" : ".png") : "";
    }
};

static std::vector<std::string> split(const std::string &text)
{
    std::vector<std::string> lines(1);
    for (const char letter : text)
        letter == '\n' ? (void)lines.emplace_back() : lines.back().push_back(letter);
    return lines;
}

TEST(the_message_merges_lookalikes_and_lists_opponents)
{
    FakeSpells spells;
    spells.pictures = true;
    for (const auto &[id, name] : std::map<Template, std::string>{{CAT, "Fire Cat"}, {BLADE, "Blade"}, {PIXIE, "Pixie"}, {WAND, "Fire Cat"}})
        spells.known[id] = {.id = id, .name = name, .cost = "1", .sort_cost = 1, .school = "Fire", .image = "x", .kind = "Damage"};
    DuelState duel{.deck = deck(), .deck_name = "My Deck", .gear = {WAND}, .round = 3, .pips = {2, 1, 0, "Fire"}};
    duel.deck.see_hand({{10, CAT}});
    duel.fighters.see({ME, {0, "Lost Soul", 55, false}});
    duel.log.playing(cast(0, PIXIE, 50, 1));
    const auto lines = split(render(duel, {2, 1}, spells));
    CHECK(lines[0] == "deck\tMy Deck\t2\t1");
    CHECK(lines[1] == "round\t3");
    CHECK(lines[2] == "count\t1\t16\t17");
    CHECK(lines[3] == "pips\t2\t1\t0\tFire");
    CHECK(lines[4] == "phase\tplanning");
    CHECK(lines[6] == "card\t1\tFire Cat\tFire\tx.png\t10\t11\t62\t1.png|4g.png\tDamage\ticon.png");
    CHECK(lines[8] == "drawn\t2"); // the second row, Fire Cat
    CHECK(lines[9] == "foe\tLost Soul");
    CHECK(lines[10] == "cast\t1\tPixie\tFire\tx.png\t1\t\tDamage\ticon.png");
    CHECK(lines.size() == 11);
}

TEST(the_message_has_the_side_deck_and_its_odds)
{
    FakeSpells spells;
    DuelState duel{.deck = DeckState(cards({{CAT, 3}}), cards({{BLADE, 3}, {WAND, 1}}))};
    duel.deck.see_hand({{90, BLADE, true}});
    std::string sent = render(duel, {0, 0}, spells);
    CHECK(sent.contains("\ncount\t1\t3\t3\n"));
    CHECK(sent.contains("\nside\t3\t4\nsidecard\t1\t2\t\t\t2\t3\t67\t\t\t\nsidecard\t1\t4\t\t\t1\t1\t33\t"));
    duel.deck = DeckState(cards({{CAT, 3}}));
    CHECK(!render(duel, {0, 0}, spells).contains("side"));
}

// --- the tracking loop, fed made-up snapshots

struct FakeGame : Source
{
    std::function<std::optional<Snapshot>()> next = [] { return std::nullopt; };
    std::function<bool()> world = [] { return true; };
    std::function<std::optional<Box>(Path)> where = [](Path) { return std::nullopt; };
    Cards chosen = cards({{CAT, 3}}), from_gear = cards({{WAND, 1}});
    SideCards side;
    bool found = true;

    bool in_world() const override { return found; }
    std::optional<Snapshot> snapshot() override { return next(); }
    EquippedDeck deck() override { return {"Deck", {chosen, side, from_gear}}; }
    bool exists(Path) override { return world(); }
    std::optional<Box> box(Path path) override { return where(path); }
};

struct Loop
{
    FakeGame game;
    FakeSpells spells;
    Record record{empty_folder() / "record.txt"};
    double now = 100;
    std::vector<std::string> sent, said;
    Tracker tracker;

    explicit Loop(std::vector<std::string> fonts = {})
        : tracker(game, spells, record, std::move(fonts),
                  {.show = [this](const std::string &text) { sent.push_back(text); },
                   .say = [this](const std::string &text) { said.push_back(text); },
                   .clock = [this] { return now; }})
    {
    }
    const std::string &step(double seconds = 0.5)
    {
        now += seconds;
        tracker.step();
        return sent.back();
    }
    bool shows(const std::string &part) const { return sent.back().contains(part); }
};

static Snapshot snap(Phase phase, std::vector<Fighter> fighters, std::vector<HandCard> hand = {}, std::vector<Event> events = {})
{
    return {.phase = phase, .round = 1, .hand = std::move(hand), .fighters = std::move(fighters), .my_slot = 4, .events = std::move(events)};
}
static const Fighter SOUL{0, "Lost Soul", 55, false}, DEAD_SOUL{0, "Lost Soul", 0, false};

TEST(each_duel_is_recorded_once)
{
    Loop loop;
    const std::vector<std::optional<Snapshot>> one_duel{
        snap(Phase::planning, {ME, SOUL}, {{1, CAT}}), snap(Phase::execution, {ME, DEAD_SOUL}, {{1, CAT}}),
        snap(Phase::victory, {ME}), snap(Phase::victory, {ME}), snap(Phase::ended, {ME}), std::nullopt};
    std::size_t index = 0;
    loop.game.next = [&] { return one_duel[index % one_duel.size()]; };
    for (; index < one_duel.size() * 2; ++index)
    {
        loop.step();
        if (index % 6 == 0)
            CHECK(loop.shows("count\t1\t3\t4"));
        if (index % 6 >= 2)
            CHECK(loop.shows("\nidle"));
    }
    CHECK((loop.record.of("1x3") == std::pair(2, 0)));
}

TEST(a_fizzle_puts_the_card_back)
{
    Loop loop;
    Snapshot now = snap(Phase::planning, {ME, SOUL}, {{1, CAT}});
    loop.game.next = [&] { return now; };
    loop.step();
    now = snap(Phase::execution, {ME, SOUL}, {}, {{START_CAST, 4, CAT, 1}, {MISS, 4, CAT, 2}, {ACTION_DONE, 4, 1, 3}});
    loop.step();
    CHECK(loop.shows("count\t0\t4\t4"));
    now = snap(Phase::planning, {ME, SOUL}, {{2, CAT}}, now.events);
    loop.step();
    CHECK(loop.shows("count\t1\t3\t4"));
    now = snap(Phase::execution, {ME, SOUL}, {}, {{MISS, 0, CAT, 5}, {START_CAST, 4, CAT, 6}, {ACTION_DONE, 4, 2, 7}});
    loop.step();
    CHECK(loop.shows("count\t0\t3\t4")); // someone else's fizzle
}

TEST(an_unexpected_card_from_gear_is_shown_as_one)
{
    Loop loop;
    loop.spells.pictures = true;
    loop.game.next = [] { return snap(Phase::planning, {ME, SOUL}, {{1, CAT}, {2, 777, false, true}, {3, 778}}); };
    loop.step();
    CHECK(loop.shows("777g.png") && loop.shows("778.png") && loop.shows("1.png") && !loop.shows("1g.png"));
}

TEST(a_failed_read_does_not_end_a_duel)
{
    Loop loop;
    bool fails = false;
    loop.game.next = [&]() -> std::optional<Snapshot> {
        if (fails)
            throw ReadError("being rebuilt");
        return snap(Phase::planning, {ME, SOUL}, {{1, CAT}});
    };
    loop.step();
    fails = true;
    const auto messages = loop.sent.size();
    loop.step();
    loop.step();
    CHECK(loop.sent.size() == messages); // what was there stays
    loop.step(2);
    CHECK(loop.shows("\nidle"));
    CHECK((loop.record.of("1x3") == std::pair(0, 1))); // fled
}

TEST(outside_a_duel_my_deck_is_ready_for_the_settings_page)
{
    const std::string font = "font\tfancy\t43\t1,2,1";
    Loop loop({font});
    loop.game.found = false;
    CHECK(loop.step() == Tracker::HIDE); // nobody is in the world yet
    loop.game.found = true;
    const std::string shown = loop.step();
    CHECK(shown.contains("count\t0\t4\t4") && shown.contains("\nidle\n") && shown.ends_with("\n" + font));
    CHECK(loop.step() == shown);
    loop.game.chosen = cards({{CAT, 5}});
    CHECK(loop.step(1).contains("count\t0\t6\t6")); // I changed it
    loop.game.next = [] { return snap(Phase::planning, {ME, SOUL}, {{1, CAT}}); };
    CHECK(!loop.step().contains("\nidle") && loop.shows(font));
}

TEST(the_side_deck_is_not_counted_but_is_part_of_the_record)
{
    Loop loop;
    loop.game.side[{BLADE, 0}] = 2;
    CHECK(loop.step().contains("count\t0\t4\t4"));
    loop.record.add(DuelState{.deck_id = "1x3,2x2"}, true);
    CHECK(loop.step(1).contains("deck\tDeck\t1\t0"));
}

// --- deck codes and importing

static DeckList sample()
{
    DeckList deck{.main = cards({{1953709011, 3}, {CAT, 1}}), .gear = cards({{WAND, 200}})};
    deck.side[{BLADE, 0}] = 2;
    deck.side[{BLADE, 4'000'000'000}] = 1;
    return deck;
}

template <typename Do> static std::string refusal(Do action)
{
    try
    {
        action();
    }
    catch (const std::invalid_argument &error)
    {
        return error.what();
    }
    return "";
}

TEST(a_deck_code_gives_back_the_deck)
{
    const std::string code = to_code(sample());
    CHECK(code.starts_with("Wiz1") && code.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/") == code.npos);
    CHECK(from_code(code).same(sample()));
    CHECK(from_code("My storm deck:\r\n" + code + "\r\nhave fun").same(sample()));
    CHECK(from_code("`" + code + "`").same(sample()));
    CHECK(from_code(code.substr(0, 20) + "\n  " + code.substr(20) + "\n").same(sample()));
    // Codes that people have shared must keep working: this one is never to change.
    DeckList fixed{.main = cards({{103007158, 3}}), .gear = cards({{74836240, 1}})};
    fixed.side[{1145078295, 0}] = 2;
    CHECK(to_code(fixed) == "Wiz1AbbDIwYDAReCQEQAAgEQ6XUEASQhj+I");
}

TEST(a_damaged_deck_code_is_refused)
{
    const std::string code = to_code(sample());
    for (std::size_t i = 0; i < code.size(); ++i)
    {
        std::string wrong = code;
        wrong[i] = wrong[i] == 'A' ? 'B' : 'A';
        if (i + 1 < code.size()) // the last letter can have bits to spare
            CHECK(!refusal([&] { from_code(wrong); }).empty());
        CHECK(!refusal([&] { from_code(code.substr(0, i)); }).empty());
    }
    CHECK(refusal([] { from_code("AAECAf0EAA=="); }) == "That is not a deck code. They start with Wiz1.");
    CHECK(refusal([] { from_code(""); }) == refusal([] { from_code("hello"); }));
    CHECK(refusal([] { from_code(to_code({})); }) == "This deck code is for an empty deck.");
    CHECK(!refusal([] { from_code(to_code({.main = cards({{CAT, 501}})})); }).empty());
}

static EquippedDeck my_deck()
{
    EquippedDeck mine{.name = "Deck", .cards = {.main = cards({{CAT, 2}}), .gear = cards({{WAND, 1}})}, .left_out = cards({{WAND, 2}}),
                      .id = 77, .known = {CAT, PIXIE}};
    mine.cards.side[{BLADE, 0}] = 1;
    mine.owned[{BLADE, 0}] = 1;
    return mine;
}

TEST(importing_empties_all_three_parts_first)
{
    using Kind = DeckChange::Kind;
    DeckList wanted{.main = cards({{PIXIE, 1}, {CAT, 1}}), .gear = cards({{WAND, 2}})};
    wanted.side[{BLADE, 0}] = 2;
    const EquippedDeck mine = my_deck();
    CHECK(possible(mine, wanted).same(wanted));
    CHECK((import_plan(mine, wanted) == std::vector<DeckChange>{
        {Kind::remove, {CAT}}, {Kind::remove, {CAT}}, {Kind::remove_side, {BLADE}}, {Kind::switch_off, {WAND}},
        {Kind::add, {PIXIE}}, {Kind::add, {CAT}}, {Kind::add_side, {BLADE}}, {Kind::add_side, {BLADE}},
        {Kind::switch_on, {WAND}}, {Kind::switch_on, {WAND}}}));

    // Cards I do not have are never asked for.
    wanted.main[BLADE] = 3;
    wanted.side[{BLADE, 0}] = 9;
    wanted.side[{BLADE, PIXIE}] = 1;
    wanted.gear[WAND] = 9;
    wanted.gear[CAT] = 1;
    const DeckList mine_of_it = possible(mine, wanted);
    CHECK((mine_of_it.main == cards({{PIXIE, 1}, {CAT, 1}}) && mine_of_it.gear == cards({{WAND, 3}})));
    CHECK(mine_of_it.side.size() == 1 && *mine_of_it.side.find({BLADE, 0}) == 2);
}

// A server that takes the changes one by one, and turns down what does not fit
struct FakeServer
{
    FakeSpells spells;
    EquippedDeck mine = my_deck();
    std::vector<DeckChange> waiting;
    std::vector<std::string> said;
    std::uint64_t deck = 0;
    int room = 99, sends = 0;
    bool works = true;
    Desk desk{spells,
              [this](std::uint64_t id, const std::vector<DeckChange> &changes) {
                  if (works)
                      deck = id, waiting = changes, ++sends;
                  return works;
              },
              [this](const std::string &text) { said.push_back(text); }};

    void answer(std::size_t count)
    {
        using Kind = DeckChange::Kind;
        for (; count && !waiting.empty(); --count, waiting.erase(waiting.begin()))
        {
            const auto [kind, card] = waiting[0];
            const auto move = [](auto &from, auto &to, const auto &key) {
                if (int *copies = from.find(key); copies && *copies)
                    --*copies, ++to[key];
            };
            if (kind == Kind::remove && !--mine.cards.main[card.card])
                mine.cards.main.remove(card.card);
            else if (kind == Kind::add && mine.cards.size() < room)
                ++mine.cards.main[card.card];
            else if (kind == Kind::remove_side)
                move(mine.cards.side, mine.owned, card);
            else if (kind == Kind::add_side)
                move(mine.owned, mine.cards.side, card);
            else if (kind == Kind::switch_off)
                move(mine.cards.gear, mine.left_out, card.card);
            else if (kind == Kind::switch_on)
                move(mine.left_out, mine.cards.gear, card.card);
        }
    }
    bool shows(const std::string &part) const { return desk.lines().contains(part); }
};

TEST(a_deck_is_imported_and_checked)
{
    FakeServer server;
    Desk &desk = server.desk;
    DeckList wanted{.main = cards({{PIXIE, 3}}), .gear = cards({{WAND, 2}})};
    wanted.side[{BLADE, 0}] = 2;
    desk.see(server.mine, 1);
    CHECK(server.shows("\ncode\t" + to_code(server.mine.cards) + "\tDeck") && server.shows("\nslot\tgear\t1\t4\t\t1\t1\t"));
    desk.import(false, 1);
    CHECK(!server.sends); // nothing was pasted
    desk.paste("nonsense");
    CHECK(server.shows("\ndesk\tbad\t") && !server.shows("\npasted"));
    desk.paste(to_code(wanted));
    CHECK(server.shows("\ndesk\tready\t") && server.shows("\nslot\tside\t1\t2\t\t2\t2\t"));
    desk.import(true, 1);
    CHECK(!server.sends && server.shows("during a duel"));
    desk.import(false, 1);
    CHECK(server.sends == 1 && server.deck == 77 && desk.busy() && server.waiting.size() == 11);
    CHECK(server.said[0].ends_with(to_code(server.mine.cards))); // the way back
    desk.import(false, 1);
    CHECK(server.sends == 1); // one at a time
    server.answer(6);
    desk.see(server.mine, 1.1);
    CHECK(desk.busy());
    server.answer(99);
    desk.see(server.mine, 1.4);
    CHECK(desk.busy());
    desk.see(server.mine, 1.7);
    CHECK(!desk.busy() && server.mine.cards.same(wanted) && server.shows("\ndesk\tdone\tImported 7 cards in 0.4 seconds."));
    desk.import(false, 2);
    CHECK(server.sends == 1 && server.shows("already like this"));
    desk.forget();
    CHECK(desk.lines().empty());
}

TEST(an_import_says_what_is_missing)
{
    FakeServer server;
    Desk &desk = server.desk;
    server.mine.id = 0;
    desk.see(server.mine, 1);
    desk.paste(to_code({.main = cards({{BLADE, 3}})}));
    desk.import(false, 1);
    CHECK(server.shows("no deck equipped"));
    server.mine.id = 77;
    desk.see(server.mine, 1);
    desk.import(false, 1);
    CHECK(!server.sends && server.shows("You have none of these cards"));
    desk.paste(to_code({.main = cards({{PIXIE, 3}, {BLADE, 3}})}));
    CHECK(server.shows("\nslot\tmain\t1\t2\t\t3\t0\t"));
    desk.import(false, 1);
    server.answer(99);
    desk.see(server.mine, 1.2);
    desk.see(server.mine, 1.5);
    CHECK(server.shows("\ndesk\tpartly\tImported 3 of 6 cards in 0.2 seconds."));

    // The deck is too small for the rest.
    server.room = 2;
    desk.paste(to_code({.main = cards({{CAT, 4}})}));
    desk.import(false, 2);
    server.answer(99);
    desk.see(server.mine, 2.2);
    desk.see(server.mine, 5);
    CHECK(desk.busy());
    desk.see(server.mine, 5.3);
    CHECK(!desk.busy() && server.shows("The game did not accept 2 1."));

    server.works = false; // after a patch
    desk.paste(to_code({.main = cards({{PIXIE, 1}})}));
    desk.import(false, 6);
    CHECK(!desk.busy() && server.shows("not supported yet"));
}

TEST(logging_out_hides_a_duel_though_the_game_keeps_it_in_memory)
{
    Loop loop;
    loop.game.from_gear = {};
    std::optional<bool> open;
    loop.game.next = [] { return snap(Phase::planning, {ME, SOUL}, {{1, CAT}}); }; // the same duel for ever
    loop.game.world = [&] { return open ? *open : throw ReadError("being rebuilt"); };
    const auto after = [&](double seconds, std::optional<bool> is_open) {
        open = is_open;
        for (int i = 0; i < seconds * 2; ++i)
            loop.step();
        return loop.shows("\nidle");
    };
    CHECK(!after(1, true) && loop.shows("count\t1\t2\t3"));
    CHECK(!after(5, std::nullopt)); // a failed look at the windows is not a logout
    CHECK(!after(1, false));        // nor is a blink
    CHECK(!after(1, true));
    CHECK(after(3, false));
    CHECK(after(5, std::nullopt));
    CHECK(after(5, false)); // and the leftover does not start it again
    CHECK((loop.record.of("1x3") == std::pair(0, 0)));
    CHECK(!after(1, true) && loop.shows("count\t1\t2\t3")); // back in, with the duel still on
}

// --- reading memory: this program's own, laid out as the game's is

struct FakeWindow
{
    alignas(8) std::uint8_t bytes[200]{};
    std::vector<std::pair<const FakeWindow *, void *>> inside;

    template <typename Value> void put(int at, const Value &value) { memcpy(bytes + at, &value, sizeof(value)); }
    FakeWindow(const char *name, int x, int y, int width, int height, std::vector<const FakeWindow *> children = {})
    {
        memcpy(bytes + 80, name, strlen(name));
        put(96, static_cast<int>(strlen(name)));
        put(156, 1u); // visible
        put(160, std::array{x, y, x + width, y + height});
        for (const FakeWindow *child : children)
            inside.push_back({child, nullptr});
        put(112, inside.data());
        put(120, inside.data() + inside.size());
    }
};

TEST(a_window_is_placed_through_its_parents_and_only_while_all_are_visible)
{
    const Memory memory(GetCurrentProcess());
    const FakeWindow other("Other", 0, 0, 1, 1), button("Button", 5, 6, 50, 30);
    FakeWindow page("Page", 100, 60, 400, 300, {&other, &button});
    const FakeWindow root("Root", 0, 0, 999, 599, {&page});
    const auto at = reinterpret_cast<Address>(&root);
    const auto box = window_box(memory, at, {"Page", "Button"});
    CHECK(box.has_value());
    const Box expected{0.105, 0.11, 0.05, 0.05};
    for (int i = 0; box && i < 4; ++i)
        CHECK(std::abs((*box)[i] - expected[i]) < 1e-9);
    page.put(156, 0u);
    CHECK(!window_box(memory, at, {"Page", "Button"}));
    CHECK(window_exists(memory, at, {"Page", "Button"}) && !window_exists(memory, at, {"Page", "Gone"}));
}

TEST(the_games_containers_are_read)
{
    const Memory memory(GetCurrentProcess());
    const std::string small = "short", large = "a text that is too long to be kept in place";
    // a std::string as the game's compiler lays it out: text or pointer, then length
    struct { union { char text[16]; const char *pointer; }; std::int64_t length; } inside{}, outside{};
    memcpy(inside.text, small.data(), small.size());
    inside.length = static_cast<std::int64_t>(small.size());
    outside.pointer = large.data();
    outside.length = static_cast<std::int64_t>(large.size());
    CHECK(memory.text(reinterpret_cast<Address>(&inside)) == small);
    CHECK(memory.text(reinterpret_cast<Address>(&outside)) == large);

    int a = 0, b = 0;
    const std::vector<std::pair<int *, void *>> shared{{&a, nullptr}, {&b, nullptr}};
    const std::pair ends(shared.data(), shared.data() + shared.size());
    CHECK((memory.shared_vector(reinterpret_cast<Address>(&ends)) == std::vector{reinterpret_cast<Address>(&a), reinterpret_cast<Address>(&b)}));

    struct Node { Node *next, *last; int *value; } head{}, first{}, second{};
    head.next = &first, first.next = &second, second.next = &head;
    first.value = &a, second.value = &b;
    struct { Node *head; std::int64_t size; } list{&head, 2};
    CHECK((memory.shared_list(reinterpret_cast<Address>(&list)) == std::vector{reinterpret_cast<Address>(&a), reinterpret_cast<Address>(&b)}));
    list.size = 3; // changed while it was read
    bool failed = false;
    try { memory.shared_list(reinterpret_cast<Address>(&list)); } catch (const ReadError &) { failed = true; }
    CHECK(failed);
    failed = false;
    try { memory.get<int>(0x123456789000); } catch (const ReadError &) { failed = true; }
    CHECK(failed);
}

// --- pictures

TEST(a_map_in_the_game_is_read)
{
    std::map<std::uint32_t, std::uint16_t> left_out;
    const Memory memory(GetCurrentProcess());
    const auto at = [&] { return memory.map(reinterpret_cast<Address>(&left_out)); };
    CHECK(at().empty());
    for (int i = 1; i <= 40; ++i)
        left_out[i * 7919 % 101] = static_cast<std::uint16_t>(i);
    std::map<std::uint32_t, std::uint16_t> found;
    for (const Address entry : at())
        found[memory.get<std::uint32_t>(entry + 28)] = memory.get<std::uint16_t>(entry + 32);
    CHECK(found == left_out);
}

TEST(resizing_keeps_plain_colours_and_edges)
{
    Picture red(20, 10);
    for (int y = 0; y < 10; ++y)
        for (int x = 0; x < 20; ++x)
        {
            red.at(x, y)[0] = 200;
            red.at(x, y)[3] = x < 10 ? 255 : 0;
        }
    for (const Picture &picture : {red.resize(7, 5), red.resize(50, 30)})
    {
        CHECK(std::abs(picture.at(1, 1)[0] - 200) <= 3 && picture.at(1, 1)[3] >= 240); // the filter ripples a little
        CHECK(picture.at(picture.width - 1, 1)[3] == 0);
    }
    const Picture content = red.crop_to_content();
    CHECK(content.width == 10 && content.height == 10);
    CHECK(content.shrink_to_fit(5).width == 5 && content.shrink_to_fit(50).width == 10);
}

TEST(a_card_from_gear_falls_back_to_the_usual_picture)
{
    using Names = std::vector<std::string>;
    CHECK((card_names({.id = 7}, false) == Names{"cards/7.png"}));
    CHECK((card_names({.id = 7}, true) == Names{"cards/7_item.png", "cards/7.png"}));
    CHECK((card_names({.id = 7, .treasure = true}, true) == Names{"cards/7_item_treasure.png", "cards/7_treasure.png", "cards/7.png"}));
    CHECK((card_names({.id = 7, .treasure = true, .cloaked = true}, false) == Names{"cards/7_treasure_cloaked.png", "cards/7.png"}));
}

TEST(a_damaged_picture_is_refused)
{
    for (const std::string &file : {std::string("DDS "), std::string("nonsense"), std::string("DDS ") + std::string(200, '\xff')})
    {
        bool refused = false;
        try { read_picture(file); } catch (const std::runtime_error &) { refused = true; }
        CHECK(refused);
    }
}

// --- looking at a real game

static void save_raw(const std::filesystem::path &folder, const std::string &name)
{
    const auto picture = find_picture(name);
    if (!picture)
        return;
    std::string file = name;
    std::ranges::replace(file, '/', '~');
    std::ofstream out(folder / (file + ".raw"), std::ios::binary);
    out.write(reinterpret_cast<const char *>(&picture->width), 4);
    out.write(reinterpret_cast<const char *>(&picture->height), 4);
    out.write(reinterpret_cast<const char *>(picture->pixels.data()), static_cast<std::streamsize>(picture->pixels.size()));
}

static int watch(DWORD pid, double seconds)
{
    const HANDLE process = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
    wchar_t path[MAX_PATH];
    DWORD size = MAX_PATH;
    if (!process || !QueryFullProcessImageNameW(process, 0, path, &size))
        return puts("that process could not be opened"), 1;
    Catalog catalog(std::filesystem::path(path).parent_path().parent_path() / "Data" / "GameData", {});
    Reader reader(Memory(process), catalog);
    Record record(empty_folder() / "record.txt");
    const auto clock = [] { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
    std::string last;
    Tracker tracker(reader, catalog, record, {},
                    {.show = [&](const std::string &text) { if (text != last) std::cout << "=== " << clock() << "\n" << (last = text) << std::endl; },
                     .say = [](const std::string &text) { std::cout << "--- " << text << std::endl; }, .clock = clock});
    for (const double end = clock() + seconds; clock() < end; Sleep(100))
        tracker.step();
    return 0;
}

int main(int count, char **arguments)
{
    setvbuf(stdout, nullptr, _IONBF, 0); // so that a crash does not hide which test it was in
    const std::string mode = count > 2 ? arguments[1] : "";
    if (mode == "watch")
        return watch(std::stoul(arguments[2]), count > 3 ? std::stod(arguments[3]) : 10);
    if (!mode.empty())
    {
        Catalog catalog(arguments[2], {});
        if (mode == "spells")
            for (const Template id : catalog.spells())
            {
                const SpellInfo &s = catalog.spell(id);
                std::cout << id << '\t' << s.name << '\t' << s.cost << '\t' << s.sort_cost << '\t' << s.school << '\t' << s.image << '\t'
                          << s.treasure << s.cloaked << '\t' << s.kind << '\n';
            }
        for (int i = 3; mode == "gear" && i < count; ++i)
            std::cout << arguments[i] << '\t' << deck_id(catalog.item_cards(std::stoul(arguments[i]))) << '\n';
        if (mode == "pictures" && count > 3)
        {
            const std::filesystem::path out = arguments[3];
            for (const std::string &font : make_book(catalog))
                std::cout << font << '\n';
            std::ifstream names(out / "names.txt"); // pictures to make besides those of the book, or to save from it
            for (std::string name; std::getline(names, name);)
            {
                if (name.starts_with("art "))
                    name = catalog.art(name.substr(4));
                else if (name.starts_with("icon "))
                    name = catalog.icon(name.substr(5));
                save_raw(out, name);
            }
        }
        return 0;
    }
    for (const Test &test : tests())
    {
        current = test.name;
        const int before = failures;
        try
        {
            test.run();
        }
        catch (const std::exception &error)
        {
            ++failures;
            printf("FAILED %s: %s\n", test.name, error.what());
        }
        if (failures == before)
            printf("ok     %s\n", test.name);
    }
    std::error_code ignored;
    std::filesystem::remove_all(std::filesystem::temp_directory_path() / ("deck_tracker_tests_" + std::to_string(GetCurrentProcessId())), ignored);
    printf("%zu tests, %d problems\n", tests().size(), failures);
    return failures != 0;
}
