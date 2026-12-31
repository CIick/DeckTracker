#pragma once
#include <optional>
#include <string>

// Passes the tracker's latest message to the overlay script, which runs on the
// game's drawing thread.
void set_message(const std::string &message);
std::optional<std::string> latest_message(); // nothing until there is one

// And what the player asks for on the overlay's pages, the other way.
struct Request
{
    enum class Kind
    {
        paste,       // look at this deck code
        import_deck, // make my deck like the last one pasted
    } kind;
    std::string text;
};
void add_request(Request request);
std::optional<Request> wait_for_request(unsigned milliseconds); // the oldest, as soon as there is one
