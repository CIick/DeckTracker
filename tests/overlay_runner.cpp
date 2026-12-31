// Runs the overlay script outside the game and prints what it draws, for test_overlay.py.
//
//   overlay_runner script.luau message.txt < frames
//
// Each input line is a frame: width height mouseX mouseY alt design [clickX clickY]. A mouse of -1 is
// not over the game; the design "-" keeps the last one. The answer is one line per call, then ".".
#include <Windows.h>

#include <lua.h>
#include <luacode.h>
#include <lualib.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include <imstb_truetype.h>

static std::string read(const std::string &path)
{
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}

static std::string message, design, font_file;
static stbtt_fontinfo font;
static double mouse_x, mouse_y, click_x, click_y;
static bool alt, clicked;

static double n(lua_State *L, int i)
{
    const double value = luaL_checknumber(L, i);
    if (!(value > -1e6 && value < 1e10))
        luaL_error(L, "argument %d is not a sensible number", i);
    return value;
}

static int rect(lua_State *L)
{
    n(L, 5);
    printf("rect\t%.2f\t%.2f\t%.2f\t%.2f\t%08x\t%.2f\n", n(L, 1), n(L, 2), n(L, 3), n(L, 4),
           static_cast<unsigned>(n(L, 5)), luaL_optnumber(L, 6, 0));
    return 0;
}
static int image(lua_State *L)
{
    const char *file = luaL_checkstring(L, 1);
    static const bool no_book = GetEnvironmentVariableA("NO_BOOK", nullptr, 0) != 0; // the game's art is missing
    if (no_book && std::string(file).starts_with("book/"))
        return lua_pushboolean(L, false), 1;
    printf("image\t%.2f\t%.2f\t%.2f\t%.2f\t%08x\t%s\n", n(L, 2), n(L, 3), n(L, 4), n(L, 5),
           static_cast<unsigned>(n(L, 6)), file);
    lua_pushboolean(L, *file != 0);
    return 1;
}
static int text(lua_State *L)
{
    printf("text\t%.2f\t%.2f\t%.2f\t%.2f\t%08x\t%s\n", n(L, 2), n(L, 3), n(L, 4), luaL_optnumber(L, 6, 10000),
           static_cast<unsigned>(n(L, 5)), luaL_checkstring(L, 1));
    return 0;
}
static int text_width(lua_State *L)
{
    int width = 0;
    for (const char *at = luaL_checkstring(L, 1); *at; ++at)
    {
        int advance, bearing;
        stbtt_GetCodepointHMetrics(&font, static_cast<unsigned char>(*at), &advance, &bearing);
        width += advance;
    }
    lua_pushnumber(L, width * stbtt_ScaleForPixelHeight(&font, static_cast<float>(n(L, 2))));
    return 1;
}
static int get_message(lua_State *L) { return lua_pushlstring(L, message.data(), message.size()), 1; }
static int get_mouse(lua_State *L)
{
    if (mouse_x < 0)
        return 0;
    return lua_pushnumber(L, mouse_x), lua_pushnumber(L, mouse_y), 2;
}
static int get_settings(lua_State *L) // from a line of the message, which only has it in tests
{
    const auto at = message.find("\nsettings\t");
    if (at == std::string::npos)
        return 0;
    std::istringstream in(message.substr(at + 10));
    for (double part; lua_gettop(L) < 4 && in >> part;)
        lua_pushnumber(L, part);
    return lua_gettop(L);
}
static int get_click(lua_State *L)
{
    if (!clicked)
        return 0;
    clicked = false;
    return lua_pushnumber(L, click_x), lua_pushnumber(L, click_y), 2;
}
static int take_clicks(lua_State *L)
{
    printf("%s\t%.2f\t%.2f\t%.2f\t%.2f\n", lua_toboolean(L, 5) ? "passed" : "clicks", n(L, 1), n(L, 2), n(L, 3), n(L, 4));
    return 0;
}
static int is_paste_pressed(lua_State *L) { return lua_pushboolean(L, false), 1; }
static int paste_code(lua_State *) { return puts("paste"), 0; }
static int import_deck(lua_State *) { return puts("import"), 0; }
static int copy_text(lua_State *L)
{
    printf("copy\t%s\n", luaL_checkstring(L, 1));
    return lua_pushboolean(L, true), 1;
}
static int is_alt_held(lua_State *L) { return lua_pushboolean(L, alt), 1; }
static int get_design(lua_State *L) { return lua_pushstring(L, design.c_str()), 1; }
static int set_design(lua_State *L)
{
    design = luaL_checkstring(L, 1);
    printf("design\t%s\n", design.c_str());
    return 0;
}
static int report(lua_State *L)
{
    printf("report\t%s\n", luaL_checkstring(L, 1));
    return 0;
}

int main(int count, char **arguments)
{
    if (count < 3)
        return 2;
    setvbuf(stdout, nullptr, _IOFBF, 1 << 20);
    const std::string source = read(arguments[1]);
    message = read(arguments[2]);
    char windows[MAX_PATH];
    GetWindowsDirectoryA(windows, MAX_PATH);
    char font_path[MAX_PATH] = "";
    GetEnvironmentVariableA("OVERLAY_FONT", font_path, MAX_PATH); // the game writes with another one
    font_file = read(font_path);
    if (font_file.empty())
        font_file = read(std::string(windows) + "\\Fonts\\cambriab.ttf");
    const auto *bytes = reinterpret_cast<const unsigned char *>(font_file.data());
    if (font_file.empty() || !stbtt_InitFont(&font, bytes, stbtt_GetFontOffsetForIndex(bytes, 0)))
        return 3;

    lua_State *L = luaL_newstate();
    luaL_openlibs(L);
    static const luaL_Reg functions[] = {
        {"rect", rect}, {"image", image}, {"text", text}, {"textWidth", text_width}, {nullptr, nullptr}};
    luaL_register(L, "draw", functions);
    lua_pop(L, 1);
    const auto global = [L](const char *name, lua_CFunction function) {
        lua_pushcfunction(L, function, name);
        lua_setglobal(L, name);
    };
    global("getMessage", get_message);
    global("getMouse", get_mouse);
    global("getSettings", get_settings);
    global("takeClicks", take_clicks);
    global("getClick", get_click);
    global("isAltHeld", is_alt_held);
    global("isPastePressed", is_paste_pressed);
    global("pasteCode", paste_code);
    global("importDeck", import_deck);
    global("copyText", copy_text);
    global("getDesign", get_design);
    global("setDesign", set_design);
    global("report", report);
    std::size_t size = 0;
    char *code = luau_compile(source.data(), source.size(), nullptr, &size);
    if (luau_load(L, "deck_tracker", code, size, 0) != 0 || lua_pcall(L, 0, 0, 0) != 0)
    {
        printf("report\t%s\n.\n", lua_tostring(L, -1));
        return 1;
    }
    std::string line;
    while (std::getline(std::cin, line))
    {
        std::istringstream in(line);
        double width, height;
        std::string wanted;
        in >> width >> height >> mouse_x >> mouse_y >> alt >> wanted;
        if (wanted != "-")
            design = wanted;
        clicked = static_cast<bool>(in >> click_x >> click_y);
        lua_getglobal(L, "OnFrame");
        lua_pushnumber(L, width);
        lua_pushnumber(L, height);
        if (lua_pcall(L, 2, 0, 0) != 0)
        {
            printf("report\tOnFrame: %s\n", lua_tostring(L, -1));
            lua_pop(L, 1);
        }
        puts(".");
    }
    return 0;
}
