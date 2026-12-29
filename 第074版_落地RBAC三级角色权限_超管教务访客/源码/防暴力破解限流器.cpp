#include "防暴力破解限流器.h"

LoginRateLimiter::LoginRateLimiter(int maxAttempts, int lockSeconds)
    : maxAttempts_(maxAttempts), lockSeconds_(lockSeconds) {}

bool LoginRateLimiter::isLocked(const std::string& key, int& remainingSec) {
    remainingSec = 0;
    auto it = entries_.find(key);
    if (it == entries_.end()) return false;
    std::time_t now = std::time(nullptr);
    if (it->second.lockedUntil > now) {
        remainingSec = static_cast<int>(it->second.lockedUntil - now);
        return true;
    }
    if (it->second.lockedUntil != 0 && it->second.lockedUntil <= now) {
        it->second.failures = 0;
        it->second.lockedUntil = 0;
    }
    return false;
}

void LoginRateLimiter::recordFailure(const std::string& key) {
    Entry& e = entries_[key];
    e.failures++;
    if (e.failures >= maxAttempts_) {
        e.lockedUntil = std::time(nullptr) + lockSeconds_;
    }
}

void LoginRateLimiter::recordSuccess(const std::string& key) {
    entries_.erase(key);
}
