#include "book.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <map>
#include <stdexcept>

#include "catalog.h"
#include "shelf.h"

// Four pictures in one texture: at rest, pointed at, pressed, switched off
static constexpr std::array<const char *, 4> STATES{"rest", "over", "down", "off"};

static void save(const std::string &name, Picture picture) { put_picture("book/" + name + ".png", std::move(picture)); }

// The settings page's round buttons without a picture: what most of them have in common.
static Picture blank_buttons(const Catalog &game)
{
    std::vector<Picture> sheets;
    for (const char *name : {"Video", "Sound", "Privacy", "Realms", "Credits", "Keybind", "Gameplay01"})
        sheets.push_back(read_picture(game.gui("GUI/Buttons/Button_Options_" + std::string(name) + ".dds")));
    Picture result = sheets[0];
    for (std::size_t i = 0; i < result.pixels.size(); ++i)
    {
        std::array<std::uint8_t, 7> values;
        for (std::size_t sheet = 0; sheet < sheets.size(); ++sheet)
            values[sheet] = sheets[sheet].pixels.at(i);
        std::ranges::nth_element(values, values.begin() + 3);
        result.pixels[i] = values[3];
    }
    return result;
}

// A quarter turn: what pointed right points down.
static Picture turned(const Picture &picture)
{
    Picture result(picture.height, picture.width);
    for (int y = 0; y < picture.height; ++y)
        for (int x = 0; x < picture.width; ++x)
            std::copy_n(picture.at(x, y), 4, result.at(picture.height - 1 - y, x));
    return result;
}

static void design_page(const Catalog &game)
{
    const auto picture = [&](const std::string &path) { return read_picture(game.gui("GUI/" + path)); };

    const Picture realms = picture("Backgrounds/Background_Options_Realm.dds");
    const int w = realms.width, h = realms.height;
    save("left", realms.crop(0, 0, w / 2, h));
    // The right page is kept free for the preview: the same paper without the second list.
    save("right", picture("Deck_Background.dds").crop(254, 100, 458, 486).resize(w - w / 2, h));
    save("scroll", picture("QuestPage/Art_Scroll01.dds"));

    const Picture plates = picture("Buttons/Button_Red01.dds"), marks = picture("Buttons/Button_Text_List.dds"),
                  arrows = picture("Buttons/Button_Arrow01.dds"), blanks = blank_buttons(game),
                  cards = picture("Icons/Add-Card-to-Deck.dds").crop_to_content().shrink_to_fit(40),
                  incoming = turned(picture("Art/Arrow_Popup01.dds").crop(84, 0, 128, 32)).resize(30, 38);
    for (int i = 0; i < 4; ++i)
    {
        const std::string state = STATES[i];
        const int x = i % 2, y = i / 2;
        save("plate_" + state, plates.crop(0, i * 32, 128, i * 32 + 32));
        save("mark_" + state, marks.crop(x * 16, y * 16, x * 16 + 16, y * 16 + 16));
        save("arrow_left_" + state, arrows.crop(i * 64, 0, i * 64 + 64, 64));
        save("arrow_right_" + state, arrows.crop(i * 64, 64, i * 64 + 64, 128));
        Picture button = blanks.crop(x * 64, y * 64, x * 64 + 64, y * 64 + 64);
        button.draw(cards, (64 - cards.width) / 2, (64 - cards.height) / 2);
        save("button_" + state, button);
        Picture import = blanks.crop(x * 64, y * 64, x * 64 + 64, y * 64 + 64);
        import.draw(incoming, 17, 14);
        save("import_" + state, import);
    }
    for (const std::string part : {"TL", "T", "TR", "L", "C", "R", "BL", "B", "BR"})
        save("tip_" + part, picture("Tooltip/bubble_" + part + ".png"));
}

// Plates are cut in three, so that the ends keep their shape at any width.
static void save_plate(const std::string &name, const Picture &sheet)
{
    const int w = sheet.width;
    save(name + "_L", sheet.crop(0, 0, 8, 32));
    save(name + "_M", sheet.crop(8, 0, w - 8, 32));
    save(name + "_R", sheet.crop(w - 8, 0, w, 32));
}

static void deck_panels(const Catalog &game)
{
    const auto picture = [&](const std::string &path) { return read_picture(game.gui("GUI/" + path)); };

    // The dark leather of the game's lists, as a row and as a sheet
    const Picture leather = picture("Backgrounds/Background_Options_Realm.dds").crop(30, 132, 226, 402);
    save("leather", leather);
    save("leather_row", leather.crop(0, 60, 196, 86));
    save("deck", picture("DeckConfig/Background_Deck.dds"));

    save_plate("blue", picture("Buttons/Button_Blue01.dds").crop(0, 0, 256, 32));
    save_plate("black", picture("Buttons/Button_Text01.dds").crop(0, 0, 256, 32));
    const Picture red = picture("Buttons/Button_Red01.dds");
    for (int i = 0; i < 4; ++i)
        save_plate("red_" + std::string(STATES[i]), red.crop(0, i * 32, 128, i * 32 + 32));
    const Picture frame = picture("Backgrounds/Background_Frame.dds");
    save("gold_side", frame.crop(0, 8, 4, 24));
    save("gold_top", frame.crop(8, 0, 24, 4));

    // Each school's colour is the cloth at the top of its cards.
    for (const std::string school : {"Fire", "Ice", "Storm", "Myth", "Life", "Death", "Balance", "Star", "Sun", "Moon", "Shadow"})
    {
        const Picture blank = picture("Cards/School_" + school + "_Blnk.dds");
        save("cloth_" + school, blank.crop(84, 6, 114, 24));
        save("blank_" + school, blank.crop(0, 0, 128, 196));
        const Picture emblem = picture("Schools/Button_" + school + ".dds");
        const int half = emblem.width / 2;
        save("emblem_" + school, emblem.crop(0, 0, half, half).resize(32, 32));
        save("spent_" + school, emblem.crop(half, half, half * 2, half * 2).resize(32, 32));
    }
    const Picture grey_card = picture("Cards/School_BW_Blnk.dds");
    save("blank", grey_card.crop(0, 0, 128, 196));
    Picture plain = grey_card.crop(84, 6, 114, 24);
    for (std::size_t i = 0; i < plain.pixels.size(); i += 4)
    {
        std::uint8_t *pixel = &plain.pixels[i];
        const int grey = (pixel[0] * 19595 + pixel[1] * 38470 + pixel[2] * 7471 + 0x8000) >> 16;
        // Lightened, as it is only drawn tinted
        pixel[0] = pixel[1] = pixel[2] = static_cast<std::uint8_t>(std::min(255, grey * 5 / 2));
    }
    save("cloth", plain);

    // What a spell does, by the picture the game puts on its card
    for (const auto &[job, file] : std::map<std::string, std::string>{{"Attacks", "Damage"}, {"Blades", "Charm"}, {"Traps", "Jinx"},
                                                                      {"Shields", "Ward"}, {"Heals", "Heal"}, {"Utility", "Manipulation"}})
        save("job_" + job, picture("Icons/Type_" + file + ".dds"));
}

using Attributes = std::map<std::string, std::string, std::less<>>;

// Every <name a="1" b="2"> in one of the game's font files
static std::vector<Attributes> tags(std::string_view xml, std::string_view name)
{
    std::vector<Attributes> result;
    const std::string start = "<" + std::string(name);
    for (auto at = xml.find(start); at != xml.npos; at = xml.find(start, at + 1))
    {
        std::string_view rest = xml.substr(at + start.size());
        if (rest.empty() || !std::string_view(" \t\r\n").contains(rest[0]))
            continue; // the start of a longer name
        rest = rest.substr(0, rest.find('>'));
        Attributes &found = result.emplace_back();
        for (auto equals = rest.find("=\""); equals != rest.npos; equals = rest.find("=\""))
        {
            const auto end = rest.find('"', equals + 2);
            if (end == rest.npos)
                break;
            const auto word = rest.substr(0, equals);
            found[std::string(word.substr(word.find_last_of(" \t\r\n") + 1))] = rest.substr(equals + 2, end - equals - 2);
            rest.remove_prefix(end + 1);
        }
    }
    return result;
}

static int number(const Attributes &tag, std::string_view name)
{
    const auto found = tag.find(name);
    int value = 0;
    if (found == tag.end() || std::from_chars(found->second.data(), found->second.data() + found->second.size(), value).ec != std::errc())
        throw std::runtime_error("a font file is damaged");
    return value;
}

// Saves each letter as a white picture, in two sizes. A letter's widths are: space before, ink, space after.
static std::string letters(const Catalog &game, const std::string &name, const std::string &file)
{
    const std::string xml = game.gui("Fonts/" + file + ".xml");
    std::vector<Picture> pages;
    for (const Attributes &tag : tags(xml, "Page"))
    {
        // one byte of cover per pixel, after a header
        const std::string raw = game.gui("Fonts/" + tag.at("FileName"));
        Picture &page = pages.emplace_back(number(tag, "Width"), number(tag, "Height"));
        for (std::size_t i = 0; i < page.pixels.size(); i += 4)
        {
            page.pixels[i] = page.pixels[i + 1] = page.pixels[i + 2] = 255;
            page.pixels[i + 3] = static_cast<std::uint8_t>(raw.at(128 + i / 4));
        }
    }
    std::map<int, Attributes> glyphs;
    for (Attributes &tag : tags(xml, "Glyph"))
        glyphs[number(tag, "ID")] = tag;

    int height = 0;
    std::string widths;
    for (int code = 32; code < 127; ++code)
    {
        const Attributes &glyph = glyphs.at(code);
        const Picture letter = pages.at(number(glyph, "Page")).crop(number(glyph, "Left"), number(glyph, "Top"), number(glyph, "Right"), number(glyph, "Bottom"));
        height = letter.height;
        const auto half = [](int size) { return std::max(1, static_cast<int>(std::nearbyint(size / 2.0))); };
        // The overlay's textures have no smaller versions, which small text needs to look smooth.
        save(name + "/" + std::to_string(code) + "s", letter.resize(half(letter.width), half(letter.height)));
        save(name + "/" + std::to_string(code), letter);
        // the picture has an empty pixel on each side
        widths += (widths.empty() ? "" : " ") + std::to_string(number(glyph, "A") - 1) + "," + std::to_string(letter.width) + "," +
                  std::to_string(number(glyph, "C") - 1);
    }
    return "font\t" + name + "\t" + std::to_string(height) + "\t" + widths;
}

std::vector<std::string> make_book(const Catalog &game)
{
    try
    {
        put_font(game.gui("Fonts/comicbd.ttf"));
        design_page(game);
        deck_panels(game);
        return {letters(game, "fancy", "WizardFancy"), letters(game, "normal", "WizardNormal")};
    }
    catch (const std::out_of_range &)
    {
        throw std::runtime_error("the game's art is not as expected");
    }
}
