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
    CHECK(lines[10] == "cast\t1\tPixie\tFire\tx.png\t1\t");
    CHECK(lines.size() == 11);
}

// --- the tracking loop, fed made-up snapshots

struct FakeGame : Source
{
    std::function<std::optional<Snapshot>()> next = [] { return std::nullopt; };
    std::function<bool()> world = [] { return true; };
    std::function<std::optional<Box>(Path)> where = [](Path) { return std::nullopt; };
    Cards chosen = cards({{CAT, 3}}), from_gear = cards({{WAND, 1}});
    bool found = true;

    bool in_world() const override { return found; }
    std::optional<Snapshot> snapshot() override { return next(); }
    EquippedDeck deck() override { return {"Deck", chosen, from_gear}; }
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
    loop.game.found = false;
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
            CHECK(loop.sent.back() == Tracker::HIDE);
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
    CHECK(loop.sent.back() == Tracker::HIDE);
    CHECK((loop.record.of("1x3") == std::pair(0, 1))); // fled
}

TEST(the_settings_page_shows_my_deck_outside_a_duel)
{
    const std::string font = "font\tfancy\t43\t1,2,1";
    Loop loop({font});
    bool open = false;
    loop.game.where = [&](Path path) {
        CHECK(std::string(*(path.end() - 1)) == "ButtonBackground"); // outside a duel nothing else is looked for
        return open ? std::optional(Box{0, 0, 1, 1}) : std::nullopt;
    };
    CHECK(loop.step() == Tracker::HIDE);
    open = true;
    const std::string shown = loop.step();
    CHECK(shown.contains("count\t0\t4\t4"));
    CHECK(shown.ends_with("\nsettings\t0.00000\t0.00000\t1.00000\t1.00000\n" + font));
    CHECK(loop.step() == shown);
    open = false;
    CHECK(loop.step() == Tracker::HIDE);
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
        return loop.sent.back();
    };
    CHECK(after(1, true).contains("count\t1\t2\t3"));
    CHECK(after(5, std::nullopt) != Tracker::HIDE); // a failed look at the windows is not a logout
    CHECK(after(1, false) != Tracker::HIDE);        // nor is a blink
    CHECK(after(1, true) != Tracker::HIDE);
    CHECK(after(3, false) == Tracker::HIDE);
    CHECK(after(5, std::nullopt) == Tracker::HIDE);
    CHECK(after(5, false) == Tracker::HIDE); // and the leftover does not start it again
    CHECK((loop.record.of("1x3") == std::pair(0, 0)));
    CHECK(after(1, true).contains("count\t1\t2\t3")); // back in, with the duel still on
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
