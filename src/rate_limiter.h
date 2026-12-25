/**
 * @file rate_limiter.h
 * Keeps us inside Riot's request limits.
 */
#pragma once

#include <chrono>
#include <deque>
#include <vector>

/**
 * Sliding-window rate limiter.
 *
 * Each rule says "at most `maxRequests` in any interval of length `window`".
 * We remember when recent requests were sent. A new request is allowed at time
 * t if, for every rule, fewer than maxRequests were sent in (t - window, t].
 */
class RateLimiter {
public:
    using Clock = std::chrono::steady_clock;
    struct Rule {
        std::size_t maxRequests;
        Clock::duration window;
    };

    explicit RateLimiter(std::vector<Rule> rules);

    /** @return how long to wait from `now` before a request is allowed. */
    Clock::duration waitTime(Clock::time_point now) const;

    /** Records that a request was sent at `now`. */
    void record(Clock::time_point now);

    /** Sleeps until a request is allowed, then records it. */
    void acquire();

private:
    std::vector<Rule> rules_;
    std::size_t capacity_ = 0;            ///< largest maxRequests of any rule
    std::deque<Clock::time_point> sent_;  ///< send times, oldest first
};
