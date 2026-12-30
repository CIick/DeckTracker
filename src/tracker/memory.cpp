#include "memory.h"

#include <Windows.h>
#include <Psapi.h>

#include <charconv>

void Memory::read(Address at, void *into, std::size_t size) const
{
    SIZE_T done = 0;
    if (at < 0x10000 || !ReadProcessMemory(process, reinterpret_cast<const void *>(at), into, size, &done) || done != size)
        throw ReadError("unreadable memory");
}

std::string Memory::text(Address at) const
{
    const auto length = get<std::int32_t>(at + 16);
    if (length < 1 || length > 5000)
        return {};
    std::string value(length, '\0');
    read(length >= 16 ? get<Address>(at) : at, value.data(), value.size()); // short ones are kept in place
    return value;
}

std::vector<Address> Memory::shared_vector(Address at) const
{
    const auto ends = get<std::pair<Address, Address>>(at);
    if (ends.second <= ends.first)
        return {};
    const auto count = (ends.second - ends.first) / 16;
    if (count > 1000)
        throw ReadError("a vector is too long");
    std::vector<std::pair<Address, Address>> pointers(count);
    if (count)
        read(ends.first, pointers.data(), count * 16);
    std::vector<Address> result;
    for (const auto &[item, counter] : pointers)
        result.push_back(item);
    return result;
}

std::vector<Address> Memory::list(Address at) const
{
    const auto head = get<Address>(at);
    const auto count = get<std::int32_t>(at + 8);
    if (count > 100'000)
        throw ReadError("a list is too long");
    std::vector<Address> result;
    Address node = head;
    for (int i = 0; i < count; ++i)
    {
        node = get<Address>(node);
        if (node == head)
            throw ReadError("a list ended early");
        result.push_back(node + 16);
    }
    return result;
}

std::vector<Address> Memory::shared_list(Address at) const
{
    std::vector<Address> result = list(at);
    for (Address &item : result)
        item = get<Address>(item);
    return result;
}

std::vector<Address> Memory::map_values(Address at) const
{
    struct Node
    {
        Address left, parent, right;
        std::uint8_t colour, is_nil;
        Address key, value;
    };
    static_assert(offsetof(Node, is_nil) == 0x19 && offsetof(Node, value) == 0x28);
    std::vector<Address> result;
    const auto head = get<Address>(at);
    std::vector<Address> waiting{get<Address>(head + 8)};
    while (!waiting.empty())
    {
        const Address next = waiting.back();
        waiting.pop_back();
        if (!next || next == head)
            continue;
        const auto node = get<Node>(next);
        if (node.is_nil)
            continue;
        if (result.size() > 1000)
            throw ReadError("a map is too large");
        result.push_back(node.value);
        waiting.push_back(node.right);
        waiting.push_back(node.left);
    }
    return result;
}

std::vector<Address> Memory::find_code(std::string_view pattern) const
{
    std::vector<int> wanted; // -1 for any byte
    for (std::size_t i = 0; i < pattern.size(); i += 3)
    {
        int byte = -1;
        std::from_chars(pattern.data() + i, pattern.data() + i + 2, byte, 16);
        wanted.push_back(byte);
    }
    std::size_t first = 0;
    while (wanted[first] < 0)
        ++first;

    HMODULE game = nullptr;
    DWORD needed = 0;
    MODULEINFO module{};
    if (!EnumProcessModules(process, &game, sizeof(game), &needed) ||
        !GetModuleInformation(process, game, &module, sizeof(module)))
        throw ReadError("the game's code was not found");

    std::vector<Address> found;
    std::vector<std::uint8_t> bytes;
    const auto start = reinterpret_cast<Address>(module.lpBaseOfDll);
    MEMORY_BASIC_INFORMATION region{};
    for (Address at = start; at < start + module.SizeOfImage; at = reinterpret_cast<Address>(region.BaseAddress) + region.RegionSize)
    {
        if (!VirtualQueryEx(process, reinterpret_cast<const void *>(at), &region, sizeof(region)))
            break;
        if (region.State != MEM_COMMIT || !(region.Protect & (PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)))
            continue;
        const auto base = reinterpret_cast<Address>(region.BaseAddress);
        bytes.resize(region.RegionSize);
        read(base, bytes.data(), bytes.size());
        for (std::size_t i = 0; i + wanted.size() <= bytes.size(); ++i)
        {
            if (bytes[i + first] != wanted[first])
                continue;
            std::size_t same = first;
            while (same < wanted.size() && (wanted[same] < 0 || bytes[i + same] == wanted[same]))
                ++same;
            if (same == wanted.size())
                found.push_back(base + i);
        }
    }
    return found;
}
