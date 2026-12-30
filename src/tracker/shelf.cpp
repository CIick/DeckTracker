#include "shelf.h"

#include <mutex>
#include <unordered_map>

// The tracker and the game's drawing run on different threads.
static std::mutex lock;
static std::unordered_map<std::string, std::shared_ptr<const Picture>> pictures;
static std::shared_ptr<const std::string> font;

void put_picture(const std::string &name, Picture picture)
{
    auto shared = std::make_shared<const Picture>(std::move(picture));
    std::scoped_lock hold(lock);
    pictures[name] = std::move(shared);
}

bool has_picture(const std::string &name) { return find_picture(name) != nullptr; }

std::shared_ptr<const Picture> find_picture(const std::string &name)
{
    std::scoped_lock hold(lock);
    const auto found = pictures.find(name);
    return found == pictures.end() ? nullptr : found->second;
}

void put_font(std::string file)
{
    std::scoped_lock hold(lock);
    font = std::make_shared<const std::string>(std::move(file));
}

std::shared_ptr<const std::string> find_font()
{
    std::scoped_lock hold(lock);
    return font;
}
