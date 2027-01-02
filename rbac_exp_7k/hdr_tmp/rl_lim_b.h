#pragma once
#include <ctime>
#include <map>
#include <string>

class LoginRateLimiter {
public:
    explicit LoginRateLimiter(int maxAttempts = 5, int lockSeconds = 60);
    bool isLocked(const std::string& key, int& remainingSec);
    void recordFailure(const std::string& key);
    void recordSuccess(const std::string& key);

private:
    struct Entry {
        int failures = 0;
        std::time_t lockedUntil = 0;
    };
    int maxAttempts_;
    int lockSeconds_;
    std::map<std::string, Entry> entries_;
};
