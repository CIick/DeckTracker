#include <Windows.h>

#include <chrono>
#include <memory>

#include "../overlay/feed.h"
#include "../overlay/input.h"
#include "../overlay/log.h"
#include "book.h"
#include "reader.h"
#include "sender.h"
#include "tracker.h"

constexpr DWORD POLL_MS = 100;
// Until a character is in the world, each try is a search through memory.
constexpr DWORD WAITING_MS = 2000;
constexpr DWORD IMPORTING_MS = 15;

// Has the game change my deck, on the thread its own deck page runs on.
static bool change_deck(std::uint64_t deck, const std::vector<DeckChange> &changes)
{
    static std::shared_ptr<const Sender> sender;
    try
    {
        if (!sender)
            sender = std::make_shared<const Sender>(Memory(GetCurrentProcess()));
    }
    catch (const ReadError &error)
    {
        log_line(std::string("cannot change decks: ") + error.what());
        return false;
    }
    return on_game_thread([deck, changes] { sender->send(deck, changes); });
}

void run_tracker()
{
    wchar_t path[MAX_PATH];
    const DWORD length = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (!length || length == MAX_PATH)
        return log_line("the game's folder was not found");
    const auto game_data = std::filesystem::path(path).parent_path().parent_path() / "Data" / "GameData"; // next to Bin

    std::optional<Catalog> catalog;
    std::vector<std::string> fonts;
    try
    {
        catalog.emplace(game_data, data_dir / "cards");
    }
    catch (const std::exception &error)
    {
        return log_line(std::string("the game's files could not be read: ") + error.what());
    }
    try
    {
        fonts = make_book(*catalog);
    }
    catch (const std::exception &error) // a patch moved them; the overlay is plainer without
    {
        log_line(std::string("none of the game's own art: ") + error.what());
    }

    Reader reader(Memory(GetCurrentProcess()), *catalog);
    Record record(data_dir / "record.txt");
    Tracker tracker(reader, *catalog, record, fonts,
                    {.show = set_message, .say = log_line, .clock = [] {
                         return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
                     }, .send = change_deck});
    log_line("tracker ready");
    std::string last_problem;
    while (true)
    {
        try
        {
            tracker.step();
        }
        catch (const std::exception &error)
        {
            if (error.what() != last_problem)
                log_line("tracker: " + (last_problem = error.what()));
        }
        const auto request = wait_for_request(tracker.importing() ? IMPORTING_MS : reader.in_world() ? POLL_MS : WAITING_MS);
        if (request && request->kind == Request::Kind::paste)
            tracker.paste(request->text);
        else if (request)
            tracker.import_deck();
    }
}
