#pragma once
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

// One of the game's .wad files, a kind of zip archive. Only ever read.
class Archive
{
public:
    // Files whose path `keep` turns down cannot be read later; that saves memory.
    Archive(const std::filesystem::path &file, const std::function<bool(std::string_view)> &keep);

    std::string read(std::string_view path) const; // throws std::runtime_error

    // The paths of its files, in the order the archive has them.
    const std::vector<std::string> &paths() const { return names; }

private:
    struct Entry
    {
        std::uint32_t offset, size, packed_size;
        bool packed;
    };
    mutable std::ifstream file;
    std::vector<std::string> names;
    std::unordered_map<std::string_view, Entry> entries;
};

// An object from one of the game's data files. Each of its fields is stored with
// a number that stands for the field's name, so the ones not needed are skipped.
class Object
{
public:
    // From the content of a file. `content` is unpacked in place and must outlive the object.
    static Object load(std::string &content);

    std::uint32_t number(std::uint32_t field, int bytes) const; // 0 when absent
    bool flag(std::uint32_t field) const { return number(field, 1) & 1; }
    std::string_view text(std::uint32_t field) const;
    std::optional<Object> object(std::uint32_t field) const;
    std::vector<Object> objects(std::uint32_t field) const; // leaves out nulls

private:
    explicit Object(std::string_view fields) : fields(fields) {}
    static std::optional<Object> take(std::string_view &data); // reads one and moves past it
    std::string_view find(std::uint32_t field) const;

    std::string_view fields;
};
