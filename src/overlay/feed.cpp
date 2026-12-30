#include "feed.h"

#include <mutex>

static std::mutex lock;
static std::optional<std::string> latest;

void set_message(const std::string &message)
{
    std::scoped_lock hold(lock);
    if (latest != message)
        latest = message;
}

std::optional<std::string> latest_message()
{
    std::scoped_lock hold(lock);
    return latest;
}
