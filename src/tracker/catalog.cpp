#include "catalog.h"

#include <Windows.h>

#include <ranges>

#include "shelf.h"

// The numbers the game's files use for the fields read here. Each is worked out
// from the field's name and type, so they stay the same from patch to patch.
namespace field
{
constexpr std::uint32_t templates = 1656531664; // TemplateManifest m_serializedTemplates
constexpr std::uint32_t file = 3117322428, id = 2301988666; // TemplateLocation m_filename, m_id
constexpr std::uint32_t name = 1717359772, display_name = 2446900370, rank = 3152361374, school = 2035693400,
                        image = 2391520543, treasure = 1749096414, cloaked = 7349510, kind = 3580785905; // SpellTemplate
constexpr std::uint32_t pips = 1828528860, shadow_pips = 2569883346, x_pips = 1088376340; // SpellRank
constexpr std::uint32_t equip_effects = 836628351;                                         // ItemTemplate m_equipEffects
constexpr std::uint32_t effect_name = 2029161513, spell_name = 2688485244, copies = 1269498237; // ProvideSpellEffectInfo
}

static std::string lower(std::string_view text)
{
    std::string result(text);
    for (char &letter : result)
        if (letter >= 'A' && letter <= 'Z')
            letter += 'a' - 'A';
    return result;
}

static std::string_view file_name(std::string_view path) { return path.substr(path.find_last_of("/\\") + 1); }

static std::string_view without(std::string_view text, std::string_view ending)
{
    return text.ends_with(ending) ? text.substr(0, text.size() - ending.size()) : text;
}

static bool is_gui(std::string_view path) { return path.starts_with("GUI/") || path.starts_with("Fonts/"); }

Catalog::Catalog(const std::filesystem::path &game_data, std::filesystem::path cards)
    : root(game_data / "Root.wad", [](std::string_view) { return true; }),
      shared(game_data / "_Shared-WorldData.wad", is_gui), card_folder(std::move(cards))
{
    for (const Archive *archive : {&shared, &root})
        for (const std::string_view path : archive->paths())
        {
            if (is_gui(path))
                gui_files[lower(path)] = {archive, path};
            if (path.starts_with("GUI/SummonedImages/"))
                pictures[lower(file_name(path))] = {archive, path};
        }
    manifest = root.read("TemplateManifest.xml");
    for (const Object &entry : Object::load(manifest).objects(field::templates))
    {
        const std::string_view path = entry.text(field::file);
        const Template id = entry.number(field::id, 4);
        files[id] = path;
        if (path.starts_with("Spells/"))
            spell_files[without(file_name(path), ".xml")] = id;
    }
}

std::string_view Catalog::file_of(Template id) const
{
    const auto found = files.find(id);
    return found == files.end() ? std::string_view() : found->second;
}

std::vector<Template> Catalog::spells() const
{
    std::vector<Template> result;
    for (const auto &[id, path] : files)
        if (path.starts_with("Spells/"))
            result.push_back(id);
    return result;
}

static std::string to_utf8(std::wstring_view text)
{
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string result(size, '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), size, nullptr, nullptr);
    return result;
}

std::optional<std::string> Catalog::translate(std::string_view code)
{
    const auto split = std::min(code.find('_'), code.size());
    const std::string_view name = code.substr(0, split), key = code.substr(std::min(split + 1, code.size()));
    auto table = tables.find(name);
    if (table == tables.end())
    {
        table = tables.emplace(name, std::unordered_map<std::string, std::string>()).first;
        try
        {
            const std::string raw = root.read("Locale/en-US/" + std::string(name) + ".lang");
            std::wstring text(raw.size() / 2, L'\0');
            std::memcpy(text.data(), raw.data(), text.size() * 2);
            // after a header line: key, translator's note, text, and again
            std::string last_key;
            std::size_t start = 0;
            for (int line = 0; start < text.size(); ++line)
            {
                const auto end = std::min(text.find_first_of(L"\r\n", start), text.size());
                const std::wstring_view part = std::wstring_view(text).substr(start, end - start);
                if (line % 3 == 1)
                    last_key = to_utf8(part);
                else if (line && line % 3 == 0)
                    table->second[last_key] = to_utf8(part);
                start = end + (text.compare(end, 2, L"\r\n") == 0 ? 2 : 1);
            }
        }
        catch (const std::runtime_error &)
        {
            // there is no such table
        }
    }
    const auto found = table->second.find(std::string(key));
    return found == table->second.end() ? std::nullopt : std::optional(found->second);
}

const SpellInfo &Catalog::spell(Template id)
{
    if (const auto found = known.find(id); found != known.end())
        return found->second;
    SpellInfo info{.id = id};
    try
    {
        std::string content = root.read(file_of(id));
        const Object data = Object::load(content);
        const auto rank = data.object(field::rank);
        const int pips = rank ? static_cast<int>(rank->number(field::pips, 1)) : 0;
        const int shadow = rank ? static_cast<int>(rank->number(field::shadow_pips, 1)) : 0;
        const bool x = rank && rank->flag(field::x_pips);
        info.name = translate(data.text(field::display_name)).value_or("");
        if (info.name.empty())
            info.name = data.text(field::name);
        info.cost = x ? "X" : shadow ? std::to_string(pips) + "+" + std::to_string(shadow) : std::to_string(pips);
        info.sort_cost = x ? 14 : pips + shadow;
        info.school = data.text(field::school);
        info.image = file_name(data.text(field::image));
        info.treasure = data.flag(field::treasure);
        info.cloaked = data.flag(field::cloaked);
        info.kind = data.text(field::kind);
    }
    catch (const std::runtime_error &)
    {
        info = {.id = id, .name = "Unknown " + std::to_string(id), .cost = "?", .sort_cost = 99};
    }
    return known[id] = info;
}

const Cards &Catalog::item_cards(Template id)
{
    if (const auto found = gear.find(id); found != gear.end())
        return found->second;
    Cards cards;
    if (const auto path = file_of(id); !path.empty())
    {
        try
        {
            std::string content = root.read(path);
            for (const Object &effect : Object::load(content).objects(field::equip_effects))
            {
                if (effect.text(field::effect_name) != "ProvideSpell")
                    continue;
                const auto spell = spell_files.find(effect.text(field::spell_name));
                if (spell != spell_files.end())
                    cards[spell->second] += std::max(1, static_cast<int>(effect.number(field::copies, 4)));
            }
        }
        catch (const std::runtime_error &)
        {
            // an item that cannot be read adds nothing
        }
    }
    return gear[id] = cards;
}

std::string Catalog::school(Template id) const
{
    const auto path = file_of(id);
    return path.starts_with("MagicSchools/") ? std::string(without(file_name(path), "School.xml")) : "";
}

std::string Catalog::gui(std::string_view path) const
{
    const auto found = gui_files.find(lower(path));
    if (found == gui_files.end())
        throw std::runtime_error("not in the game's files: " + std::string(path));
    return found->second.first->read(found->second.second);
}

std::string Catalog::summoned(const std::string &image, const std::string &folder, Picture (*make)(const Picture &))
{
    if (image.empty())
        return {};
    const std::string name = folder + "/" + image.substr(0, image.find_last_of('.')) + ".png";
    auto done = drawn.find(name);
    if (done == drawn.end())
    {
        bool made = false;
        try
        {
            if (const auto found = pictures.find(lower(image)); found != pictures.end())
            {
                put_picture(name, make(read_picture(found->second.first->read(found->second.second))));
                made = true;
            }
        }
        catch (const std::runtime_error &)
        {
            // the row goes without
        }
        done = drawn.emplace(name, made).first;
    }
    return done->second ? name : "";
}

static Picture inner(const Picture &picture, double left, double top, double right, double bottom)
{
    const int w = picture.width, h = picture.height;
    return picture.crop(static_cast<int>(w * left), static_cast<int>(h * top), static_cast<int>(w * right), static_cast<int>(h * bottom));
}

std::string Catalog::art(const std::string &image)
{
    return summoned(image, "art", [](const Picture &picture) {
        // The picture is a disc with a ring; this is a band through the middle of it, faded in from the left.
        Picture band = inner(picture, 0.12, 0.36, 0.88, 0.55).resize(160, 40);
        for (int y = 0; y < band.height; ++y)
            for (int x = 0; x < band.width; ++x)
                band.at(x, y)[3] = static_cast<std::uint8_t>(std::min(255, 255 * x / 72));
        return band;
    });
}

std::string Catalog::icon(const std::string &image)
{
    return summoned(image, "icons", [](const Picture &picture) { return inner(picture, 0.14, 0.14, 0.86, 0.86).resize(64, 64); });
}

std::vector<std::string> card_names(const SpellInfo &spell, bool from_gear)
{
    const std::string plain = "cards/" + std::to_string(spell.id);
    std::string name = plain, item = plain + "_item";
    for (const auto &[on, word] : {std::pair(spell.treasure, "_treasure"), {spell.cloaked, "_cloaked"}})
        if (on)
            name += word, item += word;
    std::vector<std::string> names{name + ".png"};
    if (from_gear)
        names.insert(names.begin(), item + ".png");
    if (name != plain)
        names.push_back(plain + ".png");
    return names;
}

std::string Catalog::card(const SpellInfo &spell, bool from_gear)
{
    for (const std::string &name : card_names(spell, from_gear))
    {
        auto done = drawn.find(name);
        if (done == drawn.end())
        {
            bool made = false;
            try
            {
                std::ifstream file(card_folder / std::filesystem::path(name).filename(), std::ios::binary);
                if (file)
                {
                    put_picture(name, read_picture(std::string(std::istreambuf_iterator<char>(file), {})));
                    made = true;
                }
            }
            catch (const std::runtime_error &)
            {
            }
            done = drawn.emplace(name, made).first;
        }
        if (done->second)
            return name;
    }
    return "";
}
