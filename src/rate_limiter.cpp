#include "rate_limiter.h"

#include <algorithm>
#include <thread>
#include <utility>

RateLimiter::RateLimiter(std::vector<Rule> rules) : rules_(std::move(rules)) {
    for (const Rule& rule : rules_) capacity_ = std::max(capacity_, rule.maxRequests);
}

RateLimiter::Clock::duration RateLimiter::waitTime(Clock::time_point now) const {
    Clock::duration wait = Clock::duration::zero();
    for (const Rule& rule : rules_) {
        if (sent_.size() < rule.maxRequests) continue;
        // The next request is allowed once the maxRequests-th most recent one
        // has left the window.
        const Clock::time_point blocking = sent_[sent_.size() - rule.maxRequests];
        wait = std::max(wait, blocking + rule.window - now);
    }
    return wait;
}

void RateLimiter::record(Clock::time_point now) {
    sent_.push_back(now);
    // Older entries can never block a request, so memory use stays bounded.
    if (sent_.size() > capacity_) sent_.pop_front();
}

void RateLimiter::acquire() {
    std::this_thread::sleep_for(waitTime(Clock::now()));
    record(Clock::now());
}
