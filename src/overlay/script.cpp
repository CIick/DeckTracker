#include "script.h"

#include <Windows.h>

#include <imgui.h>
#include <lua.h>
#include <luacode.h>
#include <lualib.h>

#include <cstdlib>
#include <fstream>
#include <iterator>
#include <memory>

#include "feed.h"
#include "input.h"
#include "log.h"
#include "renderer.h"
#include "../tracker/reader.h"

extern "C" IMAGE_DOS_HEADER __ImageBase; // this DLL

static float number(lua_State *L, int index) { return static_cast<float>(luaL_checknumber(L, index)); }

// Colours are written 0xRRGGBBAA in scripts.
static ImU32 colour(lua_State *L, int index)
{
    const auto value = static_cast<unsigned>(luaL_checknumber(L, index));
    return IM_COL32(value >> 24, value >> 16 & 255, value >> 8 & 255, value & 255);
}

static int draw_rect(lua_State *L) // x, y, w, h, colour, rounding?
{
    const ImVec2 at{number(L, 1), number(L, 2)};
    ImGui::GetBackgroundDrawList()->AddRectFilled(at, {at.x + number(L, 3), at.y + number(L, 4)},
                                                  colour(L, 5), static_cast<float>(luaL_optnumber(L, 6, 0)));
    return 0;
}

static int draw_image(lua_State *L) // name, x, y, w, h, tint -> drawn?
{
    IDirect3DTexture9 *art = texture(luaL_checkstring(L, 1));
    const ImVec2 at{number(L, 2), number(L, 3)};
    if (art)
        ImGui::GetBackgroundDrawList()->AddImage(reinterpret_cast<ImTextureID>(art), at,
                                                 {at.x + number(L, 4), at.y + number(L, 5)}, {0, 0}, {1, 1},
                                                 colour(L, 6));
    lua_pushboolean(L, art != nullptr);
    return 1;
}

static int text_width(lua_State *L) // text, size
{
    lua_pushnumber(L, ImGui::GetFont()->CalcTextSizeA(number(L, 2), FLT_MAX, 0, luaL_checkstring(L, 1)).x);
    return 1;
}

static int draw_text(lua_State *L) // text, x, y, size, colour, clip width?
{
    const char *text = luaL_checkstring(L, 1);
    const ImVec2 at{number(L, 2), number(L, 3)};
    const float size = number(L, 4);
    const ImU32 ink = colour(L, 5);
    const ImVec4 clip{at.x, at.y - size, at.x + static_cast<float>(luaL_optnumber(L, 6, 10000)), at.y + size * 2};
    ImDrawList *list = ImGui::GetBackgroundDrawList();
    const ImU32 shadow = IM_COL32(0, 0, 0, ink >> IM_COL32_A_SHIFT);
    const float edge = std::max(1.0f, size / 12);
    for (const ImVec2 offset : {ImVec2{edge, 0}, ImVec2{-edge, 0}, ImVec2{0, edge}, ImVec2{0, -edge}})
        list->AddText(ImGui::GetFont(), size, {at.x + offset.x, at.y + offset.y}, shadow, text, nullptr, 0, &clip);
    list->AddText(ImGui::GetFont(), size, at, ink, text, nullptr, 0, &clip);
    return 0;
}

static int get_mouse(lua_State *L) // -> x, y, or nothing when it is not over the game
{
    float x, y;
    if (!mouse_position(x, y))
        return 0;
    lua_pushnumber(L, x);
    lua_pushnumber(L, y);
    return 2;
}

static int get_message(lua_State *L)
{
    if (const auto message = latest_message())
        lua_pushlstring(L, message->data(), message->size());
    else
        lua_pushnil(L);
    return 1;
}

static int get_settings(lua_State *L) // -> x, y, w, h in fractions of the frame, or nothing when it is closed
{
    const auto place = settings_page();
    if (!place)
        return 0;
    for (const double part : *place)
        lua_pushnumber(L, part);
    return 4;
}

static int take_clicks_in(lua_State *L) // x, y, w, h, pass?
{
    take_clicks(number(L, 1), number(L, 2), number(L, 3), number(L, 4), lua_toboolean(L, 5));
    return 0;
}

static int get_click(lua_State *L) // -> x, y, or nothing
{
    float x, y;
    if (!next_click(x, y))
        return 0;
    lua_pushnumber(L, x);
    lua_pushnumber(L, y);
    return 2;
}

static int paste_code(lua_State *) // the clipboard, to the tracker
{
    add_request({Request::Kind::paste, clipboard_text()});
    return 0;
}

static int import_deck(lua_State *)
{
    add_request({Request::Kind::import_deck, {}});
    return 0;
}

static int copy_to_clipboard(lua_State *L) // text -> copied?
{
    lua_pushboolean(L, copy_text(luaL_checkstring(L, 1)));
    return 1;
}

static int is_paste_pressed(lua_State *L)
{
    lua_pushboolean(L, paste_pressed());
    return 1;
}

static int is_alt_held(lua_State *L)
{
    lua_pushboolean(L, alt_held());
    return 1;
}

// The chosen design is one word in a file that every open game shares.
static std::string design;

static std::filesystem::path design_file() { return data_dir / "design.txt"; }

static void read_design()
{
    static std::filesystem::file_time_type seen;
    std::error_code error;
    const auto saved = std::filesystem::last_write_time(design_file(), error);
    if (error || saved == seen)
        return;
    std::ifstream file(design_file());
    std::string word;
    if (file >> word) // empty while another game is writing it: try again
    {
        design = word;
        seen = saved;
    }
}

static int get_design(lua_State *L)
{
    lua_pushlstring(L, design.data(), design.size());
    return 1;
}

static int set_design(lua_State *L)
{
    design = luaL_checkstring(L, 1);
    std::ofstream file(design_file(), std::ios::trunc);
    file << design << "\n";
    if (!file.flush())
        log_line("could not save the chosen design");
    return 0;
}

static int report(lua_State *L)
{
    log_line(luaL_checkstring(L, 1));
    return 0;
}

static std::unique_ptr<lua_State, void (*)(lua_State *)> state{nullptr, lua_close};

static void fail(lua_State *L, const char *what)
{
    const char *reason = lua_tostring(L, -1);
    log_line(std::string(what) + ": " + (reason ? reason : "unknown error"));
    state.reset(); // stay off until the script is saved again
}

static void load_script(std::string_view source)
{
    state.reset(luaL_newstate());
    lua_State *L = state.get();
    luaL_openlibs(L);
    static const luaL_Reg functions[] = {{"rect", draw_rect},   {"image", draw_image},
                                         {"text", draw_text},   {"textWidth", text_width},
                                         {nullptr, nullptr}};
    luaL_register(L, "draw", functions);
    lua_pop(L, 1);
    const auto global = [L](const char *name, lua_CFunction function) {
        lua_pushcfunction(L, function, name);
        lua_setglobal(L, name);
    };
    global("getMessage", get_message);
    global("getMouse", get_mouse);
    global("getSettings", get_settings);
    global("takeClicks", take_clicks_in);
    global("getClick", get_click);
    global("isAltHeld", is_alt_held);
    global("isPastePressed", is_paste_pressed);
    global("pasteCode", paste_code);
    global("importDeck", import_deck);
    global("copyText", copy_to_clipboard);
    global("getDesign", get_design);
    global("setDesign", set_design);
    global("report", report);

    std::size_t size = 0;
    char *code = luau_compile(source.data(), source.size(), nullptr, &size);
    const int status = luau_load(L, "deck_tracker", code, size, 0);
    std::free(code);
    if (status != 0 || lua_pcall(L, 0, 0, 0) != 0)
        return fail(L, "script did not load");
    log_line("script loaded");
}

// The script inside this DLL (see deck_tracker.rc)
static std::string_view built_in_script()
{
    const auto module = reinterpret_cast<HMODULE>(&__ImageBase);
    const HRSRC place = FindResourceW(module, L"SCRIPT", RT_RCDATA);
    const HGLOBAL data = place ? LoadResource(module, place) : nullptr;
    return data ? std::string_view(static_cast<const char *>(LockResource(data)), SizeofResource(module, place)) : "";
}

static void run_script(float width, float height)
{
    // For working on the script: a copy in the data folder is used instead, and again whenever it is saved.
    static const auto path = data_dir / "deck_tracker.luau";
    static std::filesystem::file_time_type loaded;
    static int frames = 0;
    if (frames++ % 60 == 0)
    {
        read_design();
        std::error_code error;
        const auto saved = std::filesystem::last_write_time(path, error);
        if (!error && saved != loaded)
        {
            loaded = saved;
            std::ifstream file(path, std::ios::binary);
            load_script(std::string(std::istreambuf_iterator<char>(file), {}));
        }
        else if (error && frames == 1)
            load_script(built_in_script());
    }
    lua_State *L = state.get();
    if (!L)
        return;
    lua_getglobal(L, "OnFrame");
    lua_pushnumber(L, width);
    lua_pushnumber(L, height);
    if (lua_pcall(L, 2, 0, 0) != 0)
        fail(L, "script stopped");
}

void run_frame(float width, float height)
{
    run_script(width, height);
    finish_click_areas();
}
