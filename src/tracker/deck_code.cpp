#include "deck_code.h"

#include <algorithm>
#include <array>
#include <stdexcept>

// A code is base64 of: the 3 bytes that spell "Wiz1" in base64 (the format's name
// and version), the main deck, the side deck, the gear's cards, and a checksum.
// Each part is a count, then for each card its number in 4 bytes, for the side
// deck its enchantment, and how many. Counts are 7 bits to a byte, lowest first.
constexpr std::string_view LETTERS = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
constexpr std::string_view START = "Wiz1";
constexpr int MOST_CARDS = 500; // far more than any deck holds, but few enough to send

template <typename Key> static int total(const Ordered<Key, int> &cards)
{
    int sum = 0;
    for (const auto &[card, copies] : cards)
        sum += copies;
    return sum;
}

template <typename Key> static bool alike(const Ordered<Key, int> &a, const Ordered<Key, int> &b)
{
    const auto sorted = [](const Ordered<Key, int> &cards) {
        std::vector<std::pair<Key, int>> result;
        for (const auto &item : cards)
            if (item.second > 0)
                result.push_back(item);
        std::ranges::sort(result);
        return result;
    };
    return sorted(a) == sorted(b);
}

int DeckList::size() const { return total(main) + total(side) + total(gear); }

bool DeckList::same(const DeckList &other) const
{
    return alike(main, other.main) && alike(side, other.side) && alike(gear, other.gear);
}

static std::uint32_t checksum(std::string_view bytes) // CRC-32
{
    std::uint32_t sum = 0xFFFFFFFF;
    for (const char byte : bytes)
    {
        sum ^= static_cast<std::uint8_t>(byte);
        for (int bit = 0; bit < 8; ++bit)
            sum = sum >> 1 ^ (sum & 1 ? 0xEDB88320 : 0);
    }
    return ~sum;
}

static void put_word(std::string &out, std::uint32_t value)
{
    for (int i = 0; i < 4; ++i)
        out += static_cast<char>(value >> i * 8);
}

static void put_count(std::string &out, std::uint32_t value)
{
    for (; value > 127; value >>= 7)
        out += static_cast<char>(value | 128);
    out += static_cast<char>(value);
}

static std::string to_base64(std::string_view bytes)
{
    std::string text;
    std::uint32_t held = 0;
    int bits = 0;
    for (const char byte : bytes)
    {
        held = held << 8 | static_cast<std::uint8_t>(byte);
        for (bits += 8; bits >= 6; bits -= 6)
            text += LETTERS[held >> (bits - 6) & 63];
    }
    if (bits)
        text += LETTERS[held << (6 - bits) & 63];
    return text;
}

static std::string from_base64(std::string_view text)
{
    std::string bytes;
    std::uint32_t held = 0;
    int bits = 0;
    for (const char letter : text)
    {
        const auto value = LETTERS.find(letter);
        if (value == LETTERS.npos)
            break;
        held = held << 6 | static_cast<std::uint32_t>(value);
        if ((bits += 6) >= 8)
            bytes += static_cast<char>(held >> (bits -= 8));
    }
    return bytes;
}

std::string to_code(const DeckList &deck)
{
    std::string bytes = from_base64(START);
    const auto count = [&](const auto &cards) {
        put_count(bytes, static_cast<std::uint32_t>(std::ranges::count_if(cards, [](const auto &item) { return item.second > 0; })));
    };
    const auto plain = [&](const Cards &cards) {
        count(cards);
        for (const auto &[card, copies] : cards)
            if (copies > 0)
                put_word(bytes, card), put_count(bytes, copies);
    };
    plain(deck.main);
    count(deck.side);
    for (const auto &[card, copies] : deck.side)
        if (copies > 0)
            put_word(bytes, card.card), put_count(bytes, card.enchantment), put_count(bytes, copies);
    plain(deck.gear);
    put_word(bytes, checksum(bytes));
    return to_base64(bytes);
}

// Reads the bytes of a code from the front.
struct Bytes
{
    std::string_view left;

    std::uint8_t byte()
    {
        if (left.empty())
            throw std::invalid_argument("This deck code is damaged.");
        const auto value = static_cast<std::uint8_t>(left[0]);
        left.remove_prefix(1);
        return value;
    }
    std::uint32_t word()
    {
        std::uint32_t value = 0;
        for (int i = 0; i < 4; ++i)
            value |= static_cast<std::uint32_t>(byte()) << i * 8;
        return value;
    }
    std::uint32_t count()
    {
        std::uint32_t value = 0;
        for (int shift = 0; shift < 35; shift += 7)
        {
            const auto part = byte();
            value |= static_cast<std::uint32_t>(part & 127) << shift;
            if (part < 128)
                return value;
        }
        throw std::invalid_argument("This deck code is damaged.");
    }
    int copies()
    {
        const auto value = count();
        if (!value || value > MOST_CARDS)
            throw std::invalid_argument("This deck code is damaged.");
        return static_cast<int>(value);
    }
};

static DeckList read_code(std::string_view letters)
{
    const std::string bytes = from_base64(letters);
    if (bytes.size() < 10)
        throw std::invalid_argument("This deck code is cut short.");
    const std::string_view content = std::string_view(bytes).substr(0, bytes.size() - 4);
    if (Bytes{std::string_view(bytes).substr(bytes.size() - 4)}.word() != checksum(content))
        throw std::invalid_argument("This deck code is damaged or cut short.");

    Bytes in{content.substr(3)};
    DeckList deck;
    const auto plain = [&](Cards &cards) {
        for (auto left = in.count(); left; --left)
        {
            const Template card = in.word();
            cards[card] += in.copies();
        }
    };
    plain(deck.main);
    for (auto left = in.count(); left; --left)
    {
        SideCard card{in.word()};
        card.enchantment = in.count();
        deck.side[card] += in.copies();
    }
    plain(deck.gear);
    if (!in.left.empty() || deck.size() > MOST_CARDS)
        throw std::invalid_argument("This deck code is damaged.");
    if (!deck.size())
        throw std::invalid_argument("This deck code is for an empty deck.");
    return deck;
}

DeckList from_code(std::string_view text)
{
    const auto start = text.find(START);
    if (start == text.npos)
        throw std::invalid_argument("That is not a deck code. They start with Wiz1.");
    text.remove_prefix(start);
    const auto end = std::ranges::find_if(text, [](char letter) { return LETTERS.find(letter) == LETTERS.npos; }) - text.begin();
    try
    {
        return read_code(text.substr(0, end));
    }
    catch (const std::invalid_argument &)
    {
        // Some programs break a long line in two.
        std::string joined;
        for (const char letter : text)
            if (!std::string_view(" \t\r\n").contains(letter))
                joined += letter;
        return read_code(std::string_view(joined).substr(0, joined.find_first_not_of(LETTERS)));
    }
}

DeckList possible(const EquippedDeck &now, const DeckList &wanted)
{
    DeckList result;
    for (const auto &[card, copies] : wanted.main)
        if (now.known.contains(card) || now.cards.main.find(card))
            result.main[card] = copies;
    const auto held = [](const auto &cards, const auto &card) {
        const int *copies = cards.find(card);
        return copies ? *copies : 0;
    };
    for (const auto &[card, copies] : wanted.side)
        if (const int most = std::min(copies, held(now.owned, card) + held(now.cards.side, card)); most > 0)
            result.side[card] = most;
    for (const auto &[card, copies] : wanted.gear)
        if (const int most = std::min(copies, held(now.left_out, card) + held(now.cards.gear, card)); most > 0)
            result.gear[card] = most;
    return result;
}

std::vector<DeckChange> import_plan(const EquippedDeck &now, const DeckList &target)
{
    using Kind = DeckChange::Kind;
    std::vector<DeckChange> plan;
    const auto each = [&](Kind kind, const auto &cards) {
        for (const auto &[card, copies] : cards)
            plan.insert(plan.end(), std::max(0, copies), {kind, SideCard{card}});
    };
    each(Kind::remove, now.cards.main);
    each(Kind::remove_side, now.cards.side);
    each(Kind::switch_off, now.cards.gear);
    each(Kind::add, target.main);
    each(Kind::add_side, target.side);
    each(Kind::switch_on, target.gear);
    return plan;
}
