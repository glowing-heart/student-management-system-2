#pragma once
#include "配置文件加载.h"
#include "数据模型定义.h"
#include "文本数据库存储.h"
#include "防暴力破解限流器.h"
#include <atomic>
#include <ctime>
#include <map>
#include <memory>
#include <mutex>
#include <string>

struct AuditEntry {
    std::string time;
    std::string user;
    std::string action;
    std::string detail;
};

class AppContext {
public:
    explicit AppContext(const AppConfig& cfg);
    bool loadOrInitLocked();
    bool saveLocked();
    void seedLocked();

    void auditLocked(const std::string& user, const std::string& action, const std::string& detail);
    std::vector<AuditEntry> readAuditLogsLocked(const std::string& fUser, const std::string& fAction,
                                                const std::string& fQuery, size_t maxRows = 300) const;
    void pruneExpiredSessionsLocked();

    AppConfig config;
    std::unique_ptr<TextFileStorage> storage;
    std::map<std::string, Table> tables;
    std::map<std::string, SessionInfo> sessions;
    mutable std::mutex mu;
    LoginRateLimiter rateLimiter;


    std::time_t startTime = 0;
    std::atomic<uint64_t> totalRequests{0};
    std::atomic<uint64_t> totalLatencyUs{0};
    std::string auditLogPath;
};
