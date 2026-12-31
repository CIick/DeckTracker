#pragma once
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

// Something in the game's memory was not where or what it should be. Normal for
// a moment, because the game changes its lists while they are read.
struct ReadError : std::runtime_error
{
    using runtime_error::runtime_error;
};

using Address = std::uint64_t;

// Reads the game's memory, and never writes to it. Windows does the reading, so
// an address that has just gone bad is a ReadError and not a crash.
class Memory
{
public:
    explicit Memory(void *process) : process(process) {}

    void read(Address at, void *into, std::size_t size) const;

    template <typename Value> Value get(Address at) const
    {
        Value value;
        read(at, &value, sizeof(value));
        return value;
    }

    // The game's own containers, by the address of the container itself.
    std::string text(Address at) const;                    // std::string
    std::vector<Address> shared_vector(Address at) const;  // std::vector<shared_ptr>
    std::vector<Address> shared_list(Address at) const;    // std::list<shared_ptr>
    std::vector<Address> list(Address at) const;           // std::list, where each item is
    std::vector<Address> map(Address at) const;            // std::map, where each item is, in no order

    // Every place in the game's code that looks like this, such as "48 8B ?? E8".
    std::vector<Address> find_code(std::string_view pattern) const;

private:
    void *process;
};
