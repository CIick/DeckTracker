#include "sender.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>

// The game's code for "add this card" and "remove this card", from filling in the
// message to throwing away what it was sent from
constexpr const char *SEND =
    "48 8B 0F E8 ?? ?? ?? ?? 8B D8 48 8D 15 ?? ?? ?? ?? 48 8D 4D ?? E8 ?? ?? ?? ?? 8B D3 48 8B C8 E8 ?? ?? ?? ?? "
    "48 8B 8E ?? ?? 00 00 48 8B 01 48 8D 55 ?? FF 90 ?? 00 00 00 48 8B D8 48 8D 15 ?? ?? ?? ?? 48 8D 4D ?? E8 ?? ?? ?? ?? "
    "48 8B D3 48 8B C8 E8 ?? ?? ?? ?? 48 8B 1D ?? ?? ?? ?? 4C 8D 45 ?? 48 8D 55 ?? 48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 90 "
    "4C 8B 0B 45 33 C0 48 8B D0 48 8B CB 41 FF 91 80 00 00 00 90 48 8B 55 ?? 48 83 FA 10 72 ?? 48 FF C2 48 8B 4D ?? "
    "48 8B C1 48 81 FA 00 10 00 00 72 ?? 48 83 C2 27 48 8B 49 F8 48 2B C1 48 83 C0 F8 48 83 F8 1F 76 ?? FF 15 ?? ?? ?? ?? CC "
    "E8 ?? ?? ?? ?? 90 48 8D 4D ?? E8 ?? ?? ?? ??";
constexpr const char *START = "BA 10 00 00 00 48 8D 4D ?? E8 ?? ?? ?? ?? 90 48 8B 0F E8";
constexpr const char *NAME = "48 89 45 ?? 4C 8D 45 ?? 48 8D 55 ?? 48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 90 48 8B 55 ?? 48 83 FA 10 72";
constexpr const char *EXCLUDE = "48 8D 15 ?? ?? ?? ?? 48 8D 4D ?? E8 ?? ?? ?? ?? 8B D6 48 8B C8 E8 ?? ?? ?? ?? 48 8B 1D";
constexpr Address SEND_FUNCTION = 0x80; // in the table of the connection's functions

// Where the code at `at` points: its addresses count from the end of the instruction.
static Address target(const Memory &memory, Address at) { return at + 4 + memory.get<std::int32_t>(at); }

static void expect(const Memory &memory, Address at, std::string_view word)
{
    std::string found(word.size() + 1, '?');
    memory.read(at, found.data(), found.size());
    if (found != std::string(word) + '\0')
        throw ReadError("the game's deck messages have changed");
}

// The one answer all the matches agree on
static Address agreed(const std::vector<Address> &answers)
{
    if (answers.empty() || std::ranges::any_of(answers, [&](Address answer) { return answer != answers[0]; }))
        throw ReadError("the game's deck messages were not found");
    return answers[0];
}

Sender::Sender(const Memory &memory)
{
    const auto sends = memory.find_code(SEND);
    const auto at = [&](int skip) {
        std::vector<Address> answers;
        for (const Address code : sends)
            answers.push_back(target(memory, code + skip));
        return agreed(answers);
    };
    field = at(22);
    set_int = at(32);
    set_id = at(82);
    connection = at(89);
    messages = at(104);
    finish = at(109);
    release = at(192);
    end = at(202);
    for (const Address code : sends)
    {
        expect(memory, target(memory, code + 13), "SpellID");
        expect(memory, target(memory, code + 62), "DeckID");
    }
    if (at(71) != field)
        throw ReadError("the game's deck messages have changed");

    std::vector<Address> starts, names;
    for (const Address code : memory.find_code(START))
        starts.push_back(target(memory, code + 10));
    start = agreed(starts);
    for (const Address code : memory.find_code(NAME)) // other code of this shape uses another global
        if (target(memory, code + 15) == messages)
            names.push_back(target(memory, code + 20));
    set_name = agreed(names);

    const auto excludes = memory.find_code(EXCLUDE);
    if (excludes.size() != 1 || target(memory, excludes[0] + 12) != field)
        throw ReadError("the game's item card switch was not found");
    expect(memory, target(memory, excludes[0] + 3), "Exclude");
    set_byte = target(memory, excludes[0] + 22);
}

void Sender::send(std::uint64_t deck, const std::vector<DeckChange> &changes) const
{
    for (const DeckChange &change : changes)
        send(deck, change);
}

void Sender::send(std::uint64_t deck, const DeckChange &change) const
{
    using Kind = DeckChange::Kind;
    const auto call = []<typename... Arguments>(Address function, Arguments... arguments) {
        return reinterpret_cast<void *(*)(Arguments...)>(function)(arguments...);
    };
    void *const factory = *reinterpret_cast<void **>(messages);
    void *const line = *reinterpret_cast<void **>(connection);
    if (!factory || !line)
        return;

    const bool side = change.kind == Kind::add_side || change.kind == Kind::remove_side;
    const std::string name = change.kind == Kind::add           ? "MSG_ADDSPELLTODECK"
                             : change.kind == Kind::remove      ? "MSG_REMOVESPELLFROMDECK"
                             : change.kind == Kind::add_side    ? "MSG_ADDTREASURESPELLTODECK"
                             : change.kind == Kind::remove_side ? "MSG_REMOVETREASURESPELLFROMDECK" // back to my book
                                                                : "MSG_UPDATEITEMSPELLEXCLUSIONLIST";
    alignas(16) std::byte record[256]{}; // the game's own takes 64
    call(start, static_cast<void *>(record), 16);
    call(set_name, factory, static_cast<void *>(record), &name);
    const auto part = [&](const char *word) { return call(field, static_cast<void *>(record), word); };
    if (side)
        call(set_int, part("EnchantmentID"), static_cast<int>(change.card.enchantment));
    call(set_int, part("SpellID"), static_cast<int>(change.card.card));
    call(set_id, part("DeckID"), static_cast<const std::uint64_t *>(&deck));
    if (change.kind == Kind::switch_on || change.kind == Kind::switch_off)
        call(set_byte, part("Exclude"), change.kind == Kind::switch_off ? 1 : 0);

    // The game puts a std::string here, whose memory only the game can free.
    struct Text
    {
        union
        {
            char *far_text;
            char near_text[16];
        };
        std::size_t size, room;
    } text;
    void *const ready = call(finish, factory, &text, static_cast<void *>(record));
    void **const functions = *static_cast<void ***>(line);
    call(reinterpret_cast<Address>(functions[SEND_FUNCTION / sizeof(void *)]), line, ready, 0);
    if (text.room >= 16)
    {
        char *block = text.far_text;
        std::size_t size = text.room + 1;
        if (size >= 4096) // large blocks start a little earlier
        {
            size += 39;
            block = reinterpret_cast<char **>(block)[-1];
        }
        call(release, static_cast<void *>(block), size);
    }
    call(end, static_cast<void *>(record));
}
