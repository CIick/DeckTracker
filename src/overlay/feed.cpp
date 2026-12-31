#include "feed.h"

#include <chrono>
#include <condition_variable>
#include <deque>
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

static std::deque<Request> requests;
static std::condition_variable added;

void add_request(Request request)
{
    {
        std::scoped_lock hold(lock);
        requests.push_back(std::move(request));
    }
    added.notify_one();
}

std::optional<Request> wait_for_request(unsigned milliseconds)
{
    std::unique_lock hold(lock);
    if (!added.wait_for(hold, std::chrono::milliseconds(milliseconds), [] { return !requests.empty(); }))
        return std::nullopt;
    Request first = std::move(requests.front());
    requests.pop_front();
    return first;
}
