#include "reader.h"

#include <Windows.h>

#include <algorithm>
#include <mutex>
#include <unordered_map>

// Where things are inside the game's objects
namespace at
{
constexpr Address id = 72, item_template = 88, parent = 208, behaviors = 224, children = 392; // ClientObject
constexpr Address behavior_template = 88, behavior_name = 72, behavior_items = 120;           // behaviours
constexpr Address left_out = 136, left_out_card = 28, left_out_copies = 32;                   // deck behaviour, and an entry
constexpr Address template_id = 128, display_name = 168;                                      // WizGameObjectTemplate
constexpr Address deck_card = 72, deck_enchantment = 76, deck_copies = 80;                   // SpellData
constexpr Address spells = 128, spell = 72;                                                   // spellbook, SpellIDTracker
constexpr Address duels = 8, duel = 40;                                                       // ClientDuelManager, and an entry
constexpr Address people = 80, resolver = 136, round = 192, phase = 196;                      // Duel
constexpr Address owner = 112, team = 144, school = 148, pips = 152, health = 252, hand = 272, slot = 356; // CombatParticipant
constexpr Address normal_pips = 80, power_pips = 81, shadow_pips = 89;                        // PipCount
constexpr Address hand_cards = 72;                                                             // Hand
constexpr Address enchantment = 80, card = 128, treasure = 197, from_gear = 199, side_deck = 200, spell_id = 204; // Spell
constexpr Address events = 80, event_kind = 72, event_who = 76, event_spell = 88;             // CombatResolver, CombatEvent
constexpr Address window_name = 80, windows = 112;                                             // Window
}

// The part of GameClient that holds my character's id and the object tree. The
// exact places move with game patches, so they are found by what is in them.
constexpr Address REGION = 0x20000;
constexpr std::size_t REGION_WORDS = 0x4000 / 8;

constexpr std::uint64_t RETRY_MS = 30'000; // a search through the game's code takes a moment

// --- finding things

// The address of a global that the game's code at `code` uses, `skip` bytes in.
Address Reader::global(Address &known, const char *code, int skip)
{
    if (!known)
    {
        std::uint64_t &later = search_after[code];
        if (GetTickCount64() < later)
            throw ReadError("part of the game was not found");
        later = GetTickCount64() + RETRY_MS;
        const auto found = memory.find_code(code);
        if (found.size() != 1)
            throw ReadError("part of the game was not found");
        known = found[0] + skip + 4 + memory.get<std::int32_t>(found[0] + skip);
    }
    const auto value = memory.get<Address>(known);
    if (!value)
        throw ReadError("the game is not ready");
    return value;
}

std::pair<Address, Address> Reader::find_character(Address client) const
{
    std::vector<std::uint64_t> words(REGION_WORDS);
    memory.read(client + REGION, words.data(), REGION_WORDS * 8);
    std::unordered_map<std::uint64_t, Address> where;
    for (std::size_t i = 0; i < words.size(); ++i)
        if (words[i])
            where.emplace(words[i], REGION + i * 8);
    for (std::size_t i = 0; i < words.size(); ++i)
    {
        const Address root = words[i];
        if (root <= 0x10000 || root >= 0x7FFFFFFFFFFF || root % 8)
            continue;
        try
        {
            if (memory.get<Address>(root + at::parent))
                continue; // has a parent, so it is not the root
            for (const Address child : memory.shared_vector(root + at::children))
            {
                const auto id = where.find(memory.get<std::uint64_t>(child + at::id));
                if (id != where.end() && behavior(child, "WizardEquipmentBehavior"))
                    return {REGION + i * 8, id->second};
            }
        }
        catch (const ReadError &)
        {
            // not an object at all
        }
    }
    throw ReadError("no character in the world yet");
}

Reader::World Reader::world()
{
    const Address client = global(client_at, "48 8B ?? ?? ?? ?? ?? 48 8B ?? 80 B8 ?? ?? ?? ?? 00 74 ?? 4C 8B", 3);
    if (!in_world())
        character_at = find_character(client);
    const auto root = memory.get<Address>(client + character_at.first);
    if (!root)
        throw ReadError("not in the world");
    return {memory.get<std::uint64_t>(client + character_at.second), memory.shared_vector(root + at::children)};
}

Address Reader::behavior(Address object, std::string_view name) const
{
    for (const Address item : memory.shared_vector(object + at::behaviors))
    {
        if (!item)
            continue;
        const auto kind = memory.get<Address>(item + at::behavior_template);
        if (kind && memory.text(kind + at::behavior_name) == name)
            return item;
    }
    return 0;
}

// --- my deck

std::pair<SideCard, int> Reader::treasure(Address entry) const
{
    return {{memory.get<Template>(entry + at::deck_card), memory.get<Template>(entry + at::deck_enchantment)},
            memory.get<std::int32_t>(entry + at::deck_copies)};
}

EquippedDeck Reader::deck()
{
    const auto [my_id, objects] = world();
    const auto me = std::ranges::find_if(objects, [&](Address object) { return memory.get<std::uint64_t>(object + at::id) == my_id; });
    if (me == objects.end())
        throw ReadError("my character is not loaded");
    const Address equipment = behavior(*me, "WizardEquipmentBehavior");
    if (!equipment)
        throw ReadError("my equipment is not loaded");

    EquippedDeck result{.name = "Deck"};
    Address deck = 0;
    for (const Address item : memory.shared_list(equipment + at::behavior_items))
    {
        const auto kind = item ? memory.get<Address>(item + at::item_template) : 0;
        if (!kind)
            continue;
        for (const auto &[card, copies] : catalog.item_cards(memory.get<Template>(kind + at::template_id)))
            result.cards.gear[card] += copies;
        if (const Address found = behavior(item, "BasicDeckBehavior"))
        {
            if (const auto name = catalog.translate(memory.text(kind + at::display_name)); name && !name->empty())
                result.name = *name;
            if (!deck)
            {
                deck = found;
                result.id = memory.get<std::uint64_t>(item + at::id);
            }
        }
    }
    if (!deck)
        return result;
    // The side deck is in the same list: treasure cards, which include anything with an enchantment.
    for (const Address entry : memory.shared_list(deck + at::behavior_items))
    {
        if (!entry)
            continue;
        const auto [card, copies] = treasure(entry);
        if (card.enchantment || catalog.spell(card.card).treasure)
            result.cards.side[card] += copies;
        else
            result.cards.main[card.card] += copies;
    }

    // Cards from gear that I switched off. The deck also has these as a string, but only as they were at login.
    for (const Address entry : memory.map(deck + at::left_out))
    {
        const auto card = memory.get<Template>(entry + at::left_out_card);
        const auto copies = memory.get<std::uint16_t>(entry + at::left_out_copies);
        if (int *count = result.cards.gear.find(card))
        {
            const int off = std::min<int>(*count, copies);
            *count -= off;
            result.left_out[card] += off;
        }
    }

    if (const Address book = behavior(*me, "BasicSpellbookBehavior"))
        for (const Address entry : memory.shared_list(book + at::spells))
            if (entry)
                result.known.insert(memory.get<Template>(entry + at::spell));
    if (const Address book = behavior(*me, "BasicTreasureBookBehavior"))
        for (const Address entry : memory.shared_list(book + at::behavior_items))
            if (entry)
            {
                const auto [card, copies] = treasure(entry);
                result.owned[card] += copies;
            }
    return result;
}

// --- the duel

std::string Reader::name_of(std::uint64_t owner, const std::vector<Address> &objects)
{
    if (const auto known = names.find(owner); known != names.end())
        return known->second;
    for (const Address object : objects)
        if (memory.get<std::uint64_t>(object + at::id) == owner)
        {
            const auto kind = memory.get<Address>(object + at::item_template);
            const auto name = kind ? catalog.translate(memory.text(kind + at::display_name)) : std::nullopt;
            if (name && !name->empty())
                return names[owner] = *name;
            break;
        }
    return "Opponent";
}

std::optional<Snapshot> Reader::snapshot()
{
    const auto [my_id, objects] = world();
    const Address manager = global(duels_at, "?? ?? ?? ?? ?? ?? ?? E8 ?? ?? ?? ?? 90 ?? ?? ?? ?? ?? ?? ?? 48 85 C9 74 ?? 0F 28 45", 3);
    for (const Address entry : memory.map(manager + at::duels))
    {
        const auto duel = memory.get<Address>(entry + at::duel);
        const auto people = memory.shared_vector(duel + at::people);
        const auto me = std::ranges::find_if(people, [&](Address person) { return memory.get<std::uint64_t>(person + at::owner) == my_id; });
        if (me == people.end())
            continue;

        Snapshot result{.phase = memory.get<Phase>(duel + at::phase),
                        .round = memory.get<std::int32_t>(duel + at::round),
                        .my_slot = memory.get<std::int32_t>(*me + at::slot)};
        const auto phase = static_cast<int>(result.phase);
        if (phase < 0 || (phase > 7 && phase != 10))
            throw ReadError("not a duel");

        if (const auto hand = memory.get<Address>(*me + at::hand))
            for (const Address card : memory.shared_list(hand + at::hand_cards))
            {
                // Some gear puts treasure cards in the main deck.
                const bool from_gear = memory.get<std::uint8_t>(card + at::from_gear) != 0;
                const bool treasure = memory.get<std::uint8_t>(card + at::treasure) != 0;
                result.hand.push_back({memory.get<std::uint32_t>(card + at::spell_id), memory.get<Template>(card + at::card),
                                       memory.get<std::uint8_t>(card + at::side_deck) || (treasure && !from_gear), from_gear,
                                       memory.get<Template>(card + at::enchantment)});
            }

        const auto my_team = memory.get<std::int32_t>(*me + at::team);
        for (const Address person : people)
        {
            const bool mine = memory.get<std::int32_t>(person + at::team) == my_team;
            result.fighters.push_back({memory.get<std::int32_t>(person + at::slot),
                                       mine ? "" : name_of(memory.get<std::uint64_t>(person + at::owner), objects),
                                       memory.get<std::int32_t>(person + at::health), mine});
        }

        if (const auto resolver = memory.get<Address>(duel + at::resolver))
            for (const Address event : memory.list(resolver + at::events))
                result.events.push_back({memory.get<std::int32_t>(event + at::event_kind), memory.get<std::int32_t>(event + at::event_who),
                                         memory.get<std::uint32_t>(event + at::event_spell), event});

        if (const auto pips = memory.get<Address>(*me + at::pips))
            result.pips = {memory.get<std::uint8_t>(pips + at::normal_pips), memory.get<std::uint8_t>(pips + at::power_pips),
                           memory.get<std::uint8_t>(pips + at::shadow_pips), catalog.school(memory.get<Template>(*me + at::school))};
        return result;
    }
    return std::nullopt;
}

// --- the game's windows

// Dozens of places in the game's code load the root window in the same way: from
// a global, then from a fixed place in what that points to. The most common one is it.
static std::mutex shared_lock;
static std::pair<Address, std::uint32_t> shared_window_at; // the same place, for settings_page

Address Reader::root_window()
{
    const auto follow = [this](const std::pair<Address, std::uint32_t> &where) {
        const auto holder = memory.get<Address>(where.first);
        return holder ? memory.get<Address>(holder + where.second) : 0;
    };
    if (!window_at.first)
    {
        std::uint64_t &later = search_after["windows"];
        if (GetTickCount64() < later)
            throw ReadError("the game's windows were not found");
        later = GetTickCount64() + RETRY_MS;
        Ordered<std::pair<Address, std::uint32_t>, int> found;
        for (const Address code : memory.find_code("48 8B 0D ?? ?? ?? ?? 48 8B 89 ?? 01 00 00 E8"))
            ++found[{code + 7 + memory.get<std::int32_t>(code + 3), memory.get<std::uint32_t>(code + 10)}];
        std::vector<std::pair<std::pair<Address, std::uint32_t>, int>> likely(found.begin(), found.end());
        std::ranges::stable_sort(likely, std::ranges::greater(), [](const auto &item) { return item.second; });
        likely.resize(std::min<std::size_t>(likely.size(), 5));
        for (const auto &[where, count] : likely)
        {
            try
            {
                if (const Address window = follow(where); window && memory.text(window + at::window_name) == "Root")
                {
                    window_at = where;
                    std::scoped_lock hold(shared_lock);
                    shared_window_at = where;
                    break;
                }
            }
            catch (const ReadError &)
            {
                // that global was something else
            }
        }
    }
    const Address root = window_at.first ? follow(window_at) : 0;
    if (!root)
        throw ReadError("the game has no windows yet");
    return root;
}

struct Area
{
    std::int32_t left, top, right, bottom; // relative to the window around it
};

// The part of a Window that says where it is, read in one go: this is done for
// dozens of windows in every frame.
struct WindowPart
{
    char name[16]; // or its address, if it is longer
    std::int32_t name_length;
    std::uint8_t unused[56];
    std::uint32_t flags;
    Area area;
};
static_assert(offsetof(WindowPart, flags) == 156 - at::window_name && offsetof(WindowPart, area) == 160 - at::window_name);

static bool is_named(const Memory &memory, Address window, const WindowPart &part, std::string_view name)
{
    if (part.name_length != static_cast<std::int32_t>(name.size()))
        return false;
    return name.size() < sizeof(part.name) ? name == std::string_view(part.name, name.size())
                                           : name == memory.text(window + at::window_name);
}

bool window_exists(const Memory &memory, Address root, Path path)
{
    std::vector<Address> found{root};
    for (const char *name : path)
    {
        std::vector<Address> inside;
        for (const Address window : found)
            for (const Address child : memory.shared_vector(window + at::windows))
                if (child && memory.text(child + at::window_name) == name)
                    inside.push_back(child);
        found = inside;
    }
    return !found.empty();
}

std::optional<Box> window_box(const Memory &memory, Address root, Path path)
{
    Address window = root;
    const auto frame = memory.get<WindowPart>(window + at::window_name).area;
    Area area{};
    double x = 0, y = 0;
    for (const char *name : path)
    {
        Address next = 0;
        for (const Address child : memory.shared_vector(window + at::windows))
        {
            if (!child)
                continue;
            const auto part = memory.get<WindowPart>(child + at::window_name);
            if (part.flags & 1 && is_named(memory, child, part, name)) // visible
            {
                next = child;
                area = part.area;
                break;
            }
        }
        if (!next)
            return std::nullopt;
        window = next;
        x += area.left, y += area.top;
    }
    const double width = frame.right + 1.0, height = frame.bottom + 1.0;
    if (width <= 1 || height <= 1)
        throw ReadError("the game has no frame yet");
    return Box{x / width, y / height, (area.right - area.left) / width, (area.bottom - area.top) / height};
}

bool Reader::exists(Path path) { return window_exists(memory, root_window(), path); }
std::optional<Box> Reader::box(Path path) { return window_box(memory, root_window(), path); }

// The menu at the bottom of the settings page: Quit, Idle, Help, OK. The Realms and Credits pages do not have it.
constexpr Path SETTINGS = {"WorldView", "DeckConfiguration", "SettingPage", "ButtonBackground"};

std::optional<Box> settings_page()
{
    static std::optional<Box> last;
    std::pair<Address, std::uint32_t> where;
    {
        std::scoped_lock hold(shared_lock);
        where = shared_window_at;
    }
    if (!where.first)
        return std::nullopt;
    const Memory memory(GetCurrentProcess());
    try
    {
        const auto holder = memory.get<Address>(where.first);
        const Address root = holder ? memory.get<Address>(holder + where.second) : 0;
        last = root ? window_box(memory, root, SETTINGS) : std::nullopt;
    }
    catch (const ReadError &)
    {
        // it changed while it was read; the next frame looks again
    }
    return last;
}
