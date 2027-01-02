#include "应用上下文容器.h"
#include "SHA256密码加密.h"
#include "通用工具函数.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <algorithm>
#include <fstream>

AppContext::AppContext(const AppConfig& cfg)
    : config(cfg),
      storage(new TextFileStorage(cfg.dataDir)),
      startTime(std::time(nullptr)),
      auditLogPath(cfg.dataDir + "/audit.log") {}

bool AppContext::saveLocked() {
    return storage->save(tables);
}

bool AppContext::loadOrInitLocked() {
    if (storage->load(tables) && !tables["admins"].rows.empty()) {
        return true;
    }
    if (storage->recoverFromBackup(tables) && !tables["admins"].rows.empty()) {
        return true;
    }
    tables.clear();
    seedLocked();
    return saveLocked();
}

void AppContext::seedLocked() {
    auto addRow = [&](const std::string& key, std::vector<std::string> fields) {
        Table& t = tables[key];
        fields.insert(fields.begin(), std::to_string(t.nextId++));
        t.rows.push_back(fields);
    };
    addRow("admins", {"admin", hashPasswordSalted("123"), "superadmin"});
    addRow("admins", {"teacher", hashPasswordSalted("123"), "teacher"});
    addRow("admins", {"guest", hashPasswordSalted("123"), "viewer"});
    addRow("students", {"2026001", "张伟", "男", "19", "计科2601", "13800000001"});
    addRow("students", {"2026002", "李娜", "女", "19", "计科2601", "13800000002"});
    addRow("students", {"2026003", "王强", "男", "20", "计科2602", "13800000003"});
    addRow("students", {"2026004", "刘洋", "男", "19", "计科2602", "13800000004"});
    addRow("students", {"2026005", "陈静", "女", "18", "软工2601", "13800000005"});
    addRow("students", {"2026006", "杨帆", "男", "19", "软工2601", "13800000006"});
    addRow("students", {"2026007", "赵敏", "女", "20", "人工智能2601", "13800000007"});
    addRow("students", {"2026008", "周杰", "男", "19", "人工智能2601", "13800000008"});

    addRow("classes", {"C2601", "计算机科学与技术2601", "孙老师", "35"});
    addRow("classes", {"C2602", "计算机科学与技术2602", "钱老师", "33"});
    addRow("classes", {"S2601", "软件工程2601", "吴老师", "36"});
    addRow("classes", {"A2601", "人工智能2601", "王老师", "30"});

    addRow("scores", {"2026001", "张伟", "高等数学", "92"});
    addRow("scores", {"2026001", "张伟", "C++程序设计", "95"});
    addRow("scores", {"2026002", "李娜", "大学物理", "88"});

    addRow("courses", {"高等数学", "孙老师", "周一 1-2节", "5"});
    addRow("courses", {"C++程序设计", "钱老师", "周二 3-4节", "4"});
    addRow("courses", {"大学物理", "吴老师", "周三 1-2节", "4"});

    addRow("dorms", {"1号楼", "302", "6", "5"});
    addRow("dorms", {"2号楼", "415", "4", "4"});

    addRow("tasks", {"提交C++课设", "2026-12-25", "进行中", "张伟"});
    addRow("tasks", {"英语四级报名", "2026-12-20", "未开始", "李娜"});

    addRow("docs", {"C++课设需求说明", "PDF", "孙老师", "2026-12-01"});
    addRow("docs", {"期中成绩表", "Excel", "钱老师", "2026-12-05"});

    addRow("feedbacks", {"希望增加导出Excel功能", "张伟", "2026-12-10"});
}


void AppContext::auditLocked(const std::string& user, const std::string& action, const std::string& detail) {
    CreateDirectoryA(config.dataDir.c_str(), nullptr);
    std::ofstream f(auditLogPath, std::ios::app | std::ios::binary);
    if (!f.is_open()) return;
    std::string clean = detail;
    for (char& c : clean) if (c == '\r' || c == '\n') c = ' ';
    f << nowDateTime() << " | " << user << " | " << action << " | " << clean << "\n";
}

std::vector<AuditEntry> AppContext::readAuditLogsLocked(const std::string& fUser, const std::string& fAction,
                                                        const std::string& fQuery, size_t maxRows) const {
    std::vector<AuditEntry> all;
    std::ifstream f(auditLogPath, std::ios::binary);
    if (!f.is_open()) return all;
    std::string line;
    std::string lq = toLower(trim(fQuery));
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        std::vector<std::string> parts;
        size_t start = 0;
        for (int k = 0; k < 3; ++k) {
            size_t p = line.find(" | ", start);
            if (p == std::string::npos) break;
            parts.push_back(line.substr(start, p - start));
            start = p + 3;
        }
        parts.push_back(line.substr(start));
        if (parts.size() < 4) continue;
        AuditEntry e{parts[0], parts[1], parts[2], parts[3]};
        if (!fUser.empty() && e.user != fUser) continue;
        if (!fAction.empty() && e.action != fAction) continue;
        if (!lq.empty()) {
            std::string hay = toLower(e.user + " " + e.action + " " + e.detail);
            if (hay.find(lq) == std::string::npos) continue;
        }
        all.push_back(e);
    }
    std::reverse(all.begin(), all.end());
    if (all.size() > maxRows) all.resize(maxRows);
    return all;
}

void AppContext::pruneExpiredSessionsLocked() {
    std::time_t now = std::time(nullptr);
    for (auto it = sessions.begin(); it != sessions.end(); ) {
        if (now - it->second.lastActive > config.sessionTimeoutSec) it = sessions.erase(it);
        else ++it;
    }
}
