#include "archive.h"

#include <stb_image.h>

#include <cstring>
#include <stdexcept>

template <typename Value> static Value take_value(std::string_view &data)
{
    Value value;
    if (data.size() < sizeof(value))
        throw std::runtime_error("a game file ended early");
    std::memcpy(&value, data.data(), sizeof(value));
    data.remove_prefix(sizeof(value));
    return value;
}

static std::string take_text(std::string_view &data, std::size_t size)
{
    if (data.size() < size)
        throw std::runtime_error("a game file ended early");
    std::string text(data.substr(0, size));
    data.remove_prefix(size);
    return text;
}

static std::string unpack(std::string_view packed, std::size_t size)
{
    std::string result(size, '\0');
    const int done = stbi_zlib_decode_buffer(result.data(), static_cast<int>(size), packed.data(), static_cast<int>(packed.size()));
    if (done != static_cast<int>(size))
        throw std::runtime_error("a game file could not be unpacked");
    return result;
}

Archive::Archive(const std::filesystem::path &path, const std::function<bool(std::string_view)> &keep)
    : file(path, std::ios::binary)
{
    const auto next = [this]<typename Value>(Value &value) { file.read(reinterpret_cast<char *>(&value), sizeof(value)); };
    char magic[5];
    std::uint32_t version = 0, count = 0;
    file.read(magic, sizeof(magic));
    next(version);
    next(count);
    if (!file || std::memcmp(magic, "KIWAD", 5) != 0)
        throw std::runtime_error("not a game archive: " + path.filename().string());
    if (version >= 2)
        file.ignore(1);

    std::vector<Entry> kept;
    std::string name;
    for (std::uint32_t i = 0; i < count; ++i)
    {
        Entry entry;
        std::uint8_t packed;
        std::uint32_t checksum, length;
        next(entry.offset);
        next(entry.size);
        next(entry.packed_size);
        next(packed);
        next(checksum);
        next(length);
        if (!file || length == 0 || length > 1000)
            throw std::runtime_error("a game archive is damaged");
        entry.packed = packed != 0;
        name.resize(length);
        file.read(name.data(), length);
        name.pop_back(); // the zero at its end
        if (keep(name))
        {
            names.push_back(name);
            kept.push_back(entry);
        }
    }
    if (!file)
        throw std::runtime_error("a game archive is damaged");
    for (std::size_t i = 0; i < names.size(); ++i)
        entries[names[i]] = kept[i];
}

std::string Archive::read(std::string_view path) const
{
    const auto found = entries.find(path);
    if (found == entries.end())
        throw std::runtime_error("not in the game's files: " + std::string(path));
    const Entry &entry = found->second;
    std::string raw(entry.packed ? entry.packed_size : entry.size, '\0');
    file.clear();
    file.seekg(entry.offset);
    file.read(raw.data(), static_cast<std::streamsize>(raw.size()));
    if (!file)
        throw std::runtime_error("a game archive could not be read");
    return entry.packed ? unpack(raw, entry.size) : raw;
}

// The length of a text or a list: one byte when it is short enough, otherwise four.
static std::size_t take_length(std::string_view &data)
{
    if (!data.empty() && data[0] & 1)
        return take_value<std::uint32_t>(data) >> 1;
    return take_value<std::uint8_t>(data) >> 1;
}

Object Object::load(std::string &content)
{
    std::string_view data = content;
    constexpr std::uint32_t short_lengths = 2, may_be_packed = 8;
    if (take_text(data, 4) != "BINd")
        throw std::runtime_error("not an object file");
    const auto options = take_value<std::uint32_t>(data);
    if (!(options & short_lengths))
        throw std::runtime_error("an object file of an unknown kind");
    if (options & may_be_packed && take_value<std::uint8_t>(data))
    {
        const auto size = take_value<std::uint32_t>(data);
        content = unpack(data, size);
        data = content;
    }
    const auto object = take(data);
    if (!object)
        throw std::runtime_error("an empty object file");
    return *object;
}

std::optional<Object> Object::take(std::string_view &data)
{
    if (take_value<std::uint32_t>(data) == 0) // its type
        return std::nullopt;
    const std::size_t size = (take_value<std::uint32_t>(data) + 7) / 8 - 4; // stored in bits, itself included
    if (size > data.size())
        throw std::runtime_error("a game file ended early");
    const Object object(data.substr(0, size));
    data.remove_prefix(size);
    return object;
}

std::string_view Object::find(std::uint32_t field) const
{
    // Fields start on whole bytes. Their sizes are in bits, and count the ones skipped to get there.
    for (std::size_t end = 0; end + 64 <= fields.size() * 8;)
    {
        const std::size_t start = (end + 7) / 8;
        std::uint32_t head[2]; // size, itself included; which field
        if (start + sizeof(head) > fields.size())
            break;
        std::memcpy(head, fields.data() + start, sizeof(head));
        end += head[0];
        const std::size_t after = (end + 7) / 8;
        if (after < start + sizeof(head) || after > fields.size())
            throw std::runtime_error("a game file is damaged");
        if (head[1] == field)
            return fields.substr(start + sizeof(head), after - start - sizeof(head));
    }
    return {};
}

std::uint32_t Object::number(std::uint32_t field, int bytes) const
{
    const std::string_view data = find(field);
    std::uint32_t value = 0;
    if (data.size() >= static_cast<std::size_t>(bytes))
        std::memcpy(&value, data.data(), bytes);
    return value;
}

std::string_view Object::text(std::uint32_t field) const
{
    std::string_view data = find(field);
    if (data.empty())
        return {};
    const std::size_t size = take_length(data);
    return data.substr(0, size);
}

std::optional<Object> Object::object(std::uint32_t field) const
{
    std::string_view data = find(field);
    return data.empty() ? std::nullopt : take(data);
}

std::vector<Object> Object::objects(std::uint32_t field) const
{
    std::string_view data = find(field);
    std::vector<Object> result;
    if (data.empty())
        return result;
    for (std::size_t left = take_length(data); left > 0; --left)
        if (const auto object = take(data))
            result.push_back(*object);
    return result;
}
