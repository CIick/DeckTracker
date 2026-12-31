#pragma once
#include <map>
#include <utility>

#include "catalog.h"
#include "memory.h"
#include "source.h"

// Source::exists and Source::box, from a given window
bool window_exists(const Memory &memory, Address root, Path path);
std::optional<Box> window_box(const Memory &memory, Address root, Path path);

// Where the menu of the game's settings page is, if that is open. Quick enough to
// ask in every frame, which is how the button beside it comes and goes with it.
// Only for the drawing thread, and nothing until a Reader has found the windows.
std::optional<Box> settings_page();

// The game, by reading its memory. The layouts are those wizwalker found
// (github.com/Deimos-Wizard101/Wizwalker).
class Reader : public Source
{
public:
    Reader(const Memory &memory, Catalog &catalog) : memory(memory), catalog(catalog) {}

    bool in_world() const override { return character_at.first != 0; }
    std::optional<Snapshot> snapshot() override;
    EquippedDeck deck() override;
    bool exists(Path path) override;
    std::optional<Box> box(Path path) override;

private:
    struct World
    {
        std::uint64_t my_id;
        std::vector<Address> objects; // everything in the zone
    };
    World world();
    std::pair<Address, Address> find_character(Address client) const;
    Address global(Address &known, const char *code, int skip);
    Address behavior(Address object, std::string_view name) const; // 0 if it has none
    std::pair<SideCard, int> treasure(Address entry) const; // a card and its copies, in a deck or a treasure book
    std::string name_of(std::uint64_t owner, const std::vector<Address> &objects);
    Address root_window();

    Memory memory;
    Catalog &catalog;
    Address client_at = 0, duels_at = 0;     // the game's globals
    std::pair<Address, Address> character_at; // offsets in GameClient of the object tree and of my id
    std::pair<Address, std::uint32_t> window_at;
    std::map<std::string, std::uint64_t> search_after; // when to look again for what was not found
    std::map<std::uint64_t, std::string> names;
};
