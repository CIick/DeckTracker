#pragma once
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

#include "archive.h"
#include "model.h"
#include "picture.h"

struct SpellInfo
{
    Template id = 0;
    std::string name, cost;
    int sort_cost = 0;
    std::string school, image;
    bool treasure = false, cloaked = false;
    std::string kind; // Damage, Heal, Charm, Ward, Jinx and so on
};

// What the message to the overlay needs to know about spells
struct Spells
{
    virtual ~Spells() = default;
    virtual const SpellInfo &spell(Template id) = 0;
    virtual std::string art(const std::string &image) = 0;  // name of a row-shaped picture, or "" if it has none
    virtual std::string icon(const std::string &image) = 0; // the same for a small square one
    virtual std::string card(const SpellInfo &spell, bool from_gear) = 0; // the whole card, or ""
};

// The pictures that would do for a spell's whole card, best first. The game draws cards from gear in blue
// and treasure cards in gold; without a picture of that, the usual one has the same name, numbers and text.
std::vector<std::string> card_names(const SpellInfo &spell, bool from_gear);

// Spell names, costs, schools and card art, read from the game's own files.
class Catalog : public Spells
{
public:
    // cards: a folder with pictures of whole cards, which need not exist
    Catalog(const std::filesystem::path &game_data, std::filesystem::path cards);

    const SpellInfo &spell(Template id) override;
    std::string art(const std::string &image) override;
    std::string icon(const std::string &image) override;
    std::string card(const SpellInfo &spell, bool from_gear) override;

    std::optional<std::string> translate(std::string_view code); // text for a code such as Spells_00000129
    const Cards &item_cards(Template id);                        // cards a piece of gear puts in the deck
    std::string school(Template id) const;                       // name of a magic school, such as Fire

    std::string gui(std::string_view path) const; // a file under GUI or Fonts, in any mix of capitals
    std::vector<Template> spells() const;         // every one the game has

private:
    std::string_view file_of(Template id) const;
    std::string summoned(const std::string &image, const std::string &folder, Picture (*make)(const Picture &));

    Archive root, shared;
    std::filesystem::path card_folder;
    std::string manifest; // the views below are into this
    std::unordered_map<Template, std::string_view> files;
    std::unordered_map<std::string_view, Template> spell_files;
    std::unordered_map<std::string, std::pair<const Archive *, std::string_view>> gui_files, pictures; // by lower-case path, and by name
    std::unordered_map<Template, SpellInfo> known;
    std::unordered_map<Template, Cards> gear;
    std::map<std::string, std::unordered_map<std::string, std::string>, std::less<>> tables;
    std::unordered_map<std::string, bool> drawn; // whether a picture could be made
};
