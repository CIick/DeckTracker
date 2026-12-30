#include "record.h"

#include <Windows.h>

#include <algorithm>
#include <ctime>
#include <fstream>
#include <vector>

std::string deck_id(const Cards &cards)
{
    std::vector<std::pair<Template, int>> sorted(cards.begin(), cards.end());
    std::ranges::sort(sorted);
    std::string result;
    for (const auto &[card, copies] : sorted)
        if (copies > 0)
            result += (result.empty() ? "" : ",") + std::to_string(card) + "x" + std::to_string(copies);
    return result;
}

bool Record::add(const DuelState &duel, bool won)
{
    std::string name = duel.deck_name;
    std::ranges::replace_if(name, [](char letter) { return letter == '\t' || letter == '\r' || letter == '\n'; }, ' ');
    const std::string line = std::to_string(std::time(nullptr)) + (won ? "\twon\t" : "\tlost\t") + std::to_string(duel.round) +
                             "\t" + duel.deck_id + "\t" + name + "\n";
    // Opened only to add, in one write: lines from two games never mix.
    const HANDLE handle = CreateFileW(file.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                      nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return false;
    DWORD written = 0;
    const bool saved = WriteFile(handle, line.data(), static_cast<DWORD>(line.size()), &written, nullptr) && written == line.size();
    CloseHandle(handle);
    return saved;
}

std::pair<int, int> Record::of(const std::string &deck)
{
    std::error_code error;
    const auto size = std::filesystem::file_size(file, error);
    if (error)
        return {}; // no duels yet
    if (size != size_read)
    {
        decks = {};
        size_read = size;
        std::ifstream lines(file, std::ios::binary);
        for (std::string line; std::getline(lines, line);)
        {
            std::vector<std::string> parts;
            std::size_t start = 0;
            for (auto end = line.find('\t'); end != line.npos; end = line.find('\t', start))
            {
                parts.push_back(line.substr(start, end - start));
                start = end + 1;
            }
            if (parts.size() < 4 || (parts[1] != "won" && parts[1] != "lost"))
                continue;
            auto &[wins, losses] = decks[parts[3]];
            ++(parts[1] == "won" ? wins : losses);
        }
    }
    const auto *found = decks.find(deck);
    return found ? *found : std::pair(0, 0);
}
