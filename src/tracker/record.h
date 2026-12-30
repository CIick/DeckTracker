#pragma once
#include <filesystem>
#include <string>
#include <utility>

#include "model.h"

// The same for the same cards in any order; changes when a card changes. It is
// the deck list itself, such as "101x3,205x1".
std::string deck_id(const Cards &cards);

// Win-loss history, a text file with one line for each duel:
//   when it ended <tab> won or lost <tab> rounds <tab> deck list <tab> deck name
// Lines are only ever added, so several open games can share the file.
class Record
{
public:
    explicit Record(std::filesystem::path file) : file(std::move(file)) {}

    bool add(const DuelState &duel, bool won); // false if it could not be saved
    std::pair<int, int> of(const std::string &deck); // wins, losses

private:
    std::filesystem::path file;
    std::uintmax_t size_read = 0;
    Ordered<std::string, std::pair<int, int>> decks;
};
