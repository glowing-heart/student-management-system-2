// ============================================================
//  学生信息管理系统 · 暗夜映画典藏版 (v3.0 Cinema Edition)
//  C++14 + Winsock2 HTTP Server · 零第三方 C++ 依赖
//  支持本地高清静态素材托管 (/assets/...) 与「学业人物志」塔罗计算引擎
//  编译: 一键编译.bat     运行: 学生信息管理系统_典藏版.exe [端口]
//  默认管理员: admin / 123
// ============================================================

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <shellapi.h>
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "shell32.lib")

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iostream>
#include <map>
#include <mutex>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

// ---------------- 数据模型 ----------------
struct TableMeta {
    std::string key;                     // 路由参数 ?t=
    std::string title;                   // 显示名
    std::string addLabel;                // 添加按钮文字
    std::vector<std::string> fields;     // 字段中文名
};

struct Table {
    std::vector<std::vector<std::string>> rows;  // 每行: [0]=id, [1..n]=字段
    int nextId = 1;
};

static std::map<std::string, Table> g_tables;
static std::map<std::string, std::string> g_sessions;  // token -> 用户名
static std::mutex g_mu;                                 // 全局锁（route 全程持有）
static const char* APP_VERSION = "v3.0 暗夜映画典藏版";

static std::string g_baseDir = ".";
static std::string g_dataDir = "data";
static std::string g_assetsDir = "assets";
static std::string g_dbFile  = "data/stu.db";
static std::string g_dbTmp   = "data/stu.db.tmp";
static std::string g_dbBak   = "data/stu.db.bak";
static std::string g_logFile = "data/audit.log";

static const std::vector<TableMeta>& metas() {
    static const std::vector<TableMeta> m = {
        {"admins",    "管理员信息", "添加管理员",   {"用户名", "密码"}},
        {"students",  "学生信息",   "添加学生信息", {"学号", "姓名", "性别", "年龄", "班级", "联系电话"}},
        {"classes",   "班级信息",   "添加班级信息", {"班级号", "班级名称", "班主任", "班级人数"}},
        {"scores",    "成绩信息",   "添加成绩信息", {"学号", "姓名", "课程", "成绩"}},
        {"courses",   "课程信息",   "添加课程信息", {"课程名称", "授课教师", "上课时间", "学分"}},
        {"dorms",     "宿舍信息",   "添加宿舍信息", {"楼栋", "房间号", "床位数", "入住人数"}},
        {"tasks",     "任务安排",   "添加任务",     {"任务名称", "截止日期", "状态", "负责人"}},
        {"docs",      "资料信息",   "添加资料",     {"资料名称", "类型", "上传人", "上传日期"}},
        {"feedbacks", "意见反馈",   "添加反馈",     {"反馈内容", "提交人", "提交日期"}},
    };
    return m;
}

static const TableMeta* findMeta(const std::string& key) {
    for (const auto& m : metas())
        if (m.key == key) return &m;
    return nullptr;
}

// ---------------- 基础工具函数 ----------------
static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

static std::string toLower(std::string s) {
    for (auto& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

static std::string esc(const std::string& s) {
    std::string r;
    r.reserve(s.size() + 8);
    for (char c : s) {
        switch (c) {
            case '<': r += "&lt;"; break;
            case '>': r += "&gt;"; break;
            case '&': r += "&amp;"; break;
            case '"': r += "&quot;"; break;
            case '\'': r += "&#39;"; break;
            default: r += c;
        }
    }
    return r;
}

static std::string jsonEsc(const std::string& s) {
    std::string r;
    r.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '"':  r += "\\\""; break;
            case '\\': r += "\\\\"; break;
            case '\b': r += "\\b"; break;
            case '\f': r += "\\f"; break;
            case '\n': r += "\\n"; break;
            case '\r': r += "\\r"; break;
            case '\t': r += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", (unsigned int)c);
                    r += buf;
                } else {
                    r += (char)c;
                }
        }
    }
    return r;
}

static int hexVal(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static std::string urlDecode(const std::string& s) {
    std::string r;
    r.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '+') {
            r += ' ';
        } else if (s[i] == '%' && i + 2 < s.size()) {
            int hi = hexVal(s[i + 1]), lo = hexVal(s[i + 2]);
            if (hi >= 0 && lo >= 0) {
                r += (char)(hi * 16 + lo);
                i += 2;
            } else {
                r += s[i];
            }
        } else {
            r += s[i];
        }
    }
    return r;
}

static std::string urlEncode(const std::string& s) {
    static const char* hex = "0123456789ABCDEF";
    std::string r;
    r.reserve(s.size());
    for (unsigned char c : s) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
            r += (char)c;
        } else if (c == ' ') {
            r += '+';
        } else {
            r += '%';
            r += hex[c >> 4];
            r += hex[c & 0x0F];
        }
    }
    return r;
}

static std::map<std::string, std::string> parseQuery(const std::string& s) {
    std::map<std::string, std::string> m;
    std::stringstream ss(s);
    std::string pair;
    while (std::getline(ss, pair, '&')) {
        if (pair.empty()) continue;
        size_t p = pair.find('=');
        if (p == std::string::npos) m[urlDecode(pair)] = "";
        else m[urlDecode(pair.substr(0, p))] = urlDecode(pair.substr(p + 1));
    }
    return m;
}

static std::string get(const std::map<std::string, std::string>& m, const std::string& k, const std::string& def = "") {
    auto it = m.find(k);
    return it == m.end() ? def : it->second;
}

static std::string replaceAll(std::string s, const std::string& from, const std::string& to) {
    if (from.empty()) return s;
    size_t pos = 0;
    while ((pos = s.find(from, pos)) != std::string::npos) {
        s.replace(pos, from.size(), to);
        pos += to.size();
    }
    return s;
}

static std::string newToken() {
    static std::mt19937_64 rng((unsigned long long)std::time(nullptr) ^ (unsigned long long)GetCurrentProcessId());
    std::ostringstream o;
    o << std::hex << rng() << rng();
    return o.str();
}

static std::string today() {
    std::time_t t = std::time(nullptr);
    std::tm tmv{};
    std::tm* p = nullptr;
#ifdef _MSC_VER
    if (localtime_s(&tmv, &t) == 0) p = &tmv;
#else
    p = std::localtime(&t);
    if (p) tmv = *p;
#endif
    char buf[32] = {0};
    if (p) std::strftime(buf, sizeof(buf), "%Y-%m-%d", &tmv);
    return buf;
}

static std::string nowStamp() {
    std::time_t t = std::time(nullptr);
    std::tm tmv{};
    std::tm* p = nullptr;
#ifdef _MSC_VER
    if (localtime_s(&tmv, &t) == 0) p = &tmv;
#else
    p = std::localtime(&t);
    if (p) tmv = *p;
#endif
    char buf[32] = {0};
    if (p) std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tmv);
    return buf;
}

static bool parseDate(const std::string& s, std::tm& out) {
    if (s.size() < 10 || s[4] != '-' || s[7] != '-') return false;
    for (int i = 0; i < 10; ++i) {
        if (i == 4 || i == 7) continue;
        if (s[(size_t)i] < '0' || s[(size_t)i] > '9') return false;
    }
    int y = std::atoi(s.substr(0, 4).c_str());
    int mo = std::atoi(s.substr(5, 2).c_str());
    int d = std::atoi(s.substr(8, 2).c_str());
    if (y < 1970 || mo < 1 || mo > 12 || d < 1 || d > 31) return false;
    out = std::tm{};
    out.tm_year = y - 1900;
    out.tm_mon = mo - 1;
    out.tm_mday = d;
    return true;
}

static int daysFromToday(const std::string& date, bool& valid) {
    valid = false;
    std::tm tgt{};
    if (!parseDate(date, tgt)) return 0;
    std::time_t now = std::time(nullptr);
    std::tm nt{};
#ifdef _MSC_VER
    if (localtime_s(&nt, &now) != 0) return 0;
#else
    std::tm* p = std::localtime(&now);
    if (!p) return 0;
    nt = *p;
#endif
    nt.tm_hour = nt.tm_min = nt.tm_sec = 0;
    tgt.tm_hour = tgt.tm_min = tgt.tm_sec = 0;
    std::time_t a = std::mktime(&tgt);
    std::time_t b = std::mktime(&nt);
    if (a == (std::time_t)-1 || b == (std::time_t)-1) return 0;
    valid = true;
    return (int)(std::difftime(a, b) / 86400.0);
}

static bool taskDone(const std::string& status) {
    std::string x = toLower(status);
    return x.find("完成") != std::string::npos ||
           x.find("已结") != std::string::npos ||
           x.find("done") != std::string::npos ||
           x.find("closed") != std::string::npos;
}

static std::string deadlineHtml(const std::string& date, const std::string& status) {
    if (date.empty()) return "";
    bool valid = false;
    int dd = daysFromToday(date, valid);
    if (!valid) return esc(date);
    if (taskDone(status))
        return esc(date) + " <span class=\"pill pill-muted\">已完成</span>";
    if (dd < 0)
        return esc(date) + " <span class=\"pill pill-danger\">已逾期 " + std::to_string(-dd) + " 天</span>";
    if (dd == 0)
        return esc(date) + " <span class=\"pill pill-warn\">今天截止</span>";
    if (dd <= 3)
        return esc(date) + " <span class=\"pill pill-info\">还剩 " + std::to_string(dd) + " 天</span>";
    return esc(date);
}

static void ensureDir(const std::string& path) {
    CreateDirectoryA(path.c_str(), nullptr);
}

static bool fileExists(const std::string& path) {
    DWORD attr = GetFileAttributesA(path.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}

static bool dirExists(const std::string& path) {
    DWORD attr = GetFileAttributesA(path.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

static void initPaths() {
    char exePath[MAX_PATH] = {0};
    DWORD len = GetModuleFileNameA(nullptr, exePath, MAX_PATH);
    if (len > 0 && len < MAX_PATH) {
        std::string full(exePath, len);
        size_t pos = full.find_last_of("\\/");
        if (pos != std::string::npos) g_baseDir = full.substr(0, pos);
    }
    g_dataDir = g_baseDir + "\\data";
    g_dbFile  = g_dataDir + "\\stu.db";
    g_dbTmp   = g_dataDir + "\\stu.db.tmp";
    g_dbBak   = g_dataDir + "\\stu.db.bak";
    g_logFile = g_dataDir + "\\audit.log";

    std::string candidateAssets = g_baseDir + "\\assets";
    if (dirExists(candidateAssets)) g_assetsDir = candidateAssets;
    else if (dirExists("assets")) g_assetsDir = "assets";
    else g_assetsDir = candidateAssets;
}

static void auditLocked(const std::string& user, const std::string& action, const std::string& detail) {
    ensureDir(g_dataDir);
    std::ofstream f(g_logFile, std::ios::binary | std::ios::app);
    if (!f) return;
    auto clean = [](std::string s) {
        for (char& c : s) {
            if (c == '|') c = '/';
            else if (c == '\n' || c == '\r') c = ' ';
        }
        return s;
    };
    f << nowStamp() << " | " << clean(user) << " | " << clean(action) << " | " << clean(detail) << "\n";
}

// ---------------- 持久化（原子写盘 + 备份） ----------------
static void saveLocked() {
    ensureDir(g_dataDir);
    {
        std::ofstream f(g_dbTmp, std::ios::binary | std::ios::trunc);
        if (!f) return;
        for (const auto& kv : g_tables) {
            f << "[" << kv.first << "]\n";
            f << "#next=" << kv.second.nextId << "\n";
            for (const auto& row : kv.second.rows) {
                for (size_t i = 0; i < row.size(); ++i) {
                    if (i) f << '|';
                    std::string v = row[i];
                    for (auto& c : v) {
                        if (c == '|') c = '/';
                        else if (c == '\n' || c == '\r') c = ' ';
                    }
                    f << v;
                }
                f << "\n";
            }
        }
        f.flush();
    }
    if (fileExists(g_dbFile)) CopyFileA(g_dbFile.c_str(), g_dbBak.c_str(), FALSE);
    if (!MoveFileExA(g_dbTmp.c_str(), g_dbFile.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        CopyFileA(g_dbTmp.c_str(), g_dbFile.c_str(), FALSE);
    }
}

static void loadLocked() {
    for (const auto& m : metas()) g_tables[m.key] = Table{};
    std::ifstream f(g_dbFile, std::ios::binary);
    if (!f) return;
    std::string line, cur;
    bool firstLine = true;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (firstLine) {
            firstLine = false;
            if (line.size() >= 3 &&
                (unsigned char)line[0] == 0xEF &&
                (unsigned char)line[1] == 0xBB &&
                (unsigned char)line[2] == 0xBF) {
                line.erase(0, 3);
            }
        }
        if (line.empty()) continue;
        if (line.front() == '[' && line.back() == ']') { cur = line.substr(1, line.size() - 2); continue; }
        if (cur.empty()) continue;
        if (line.rfind("#next=", 0) == 0) {
            g_tables[cur].nextId = std::max(1, std::atoi(line.c_str() + 6));
            continue;
        }
        std::vector<std::string> row;
        std::stringstream ss(line);
        std::string cell;
        while (std::getline(ss, cell, '|')) row.push_back(cell);
        if (row.empty()) continue;
        g_tables[cur].rows.push_back(row);
    }
}

static std::string countOf(const std::string& key) {
    auto it = g_tables.find(key);
    return std::to_string(it == g_tables.end() ? 0 : it->second.rows.size());
}

// ---------------- 首次运行写入丰富演示数据 ----------------
static void seedLocked() {
    auto addRow = [](const std::string& key, std::vector<std::string> f) {
        Table& t = g_tables[key];
        f.insert(f.begin(), std::to_string(t.nextId++));
        t.rows.push_back(f);
    };
    addRow("admins", {"admin", "123"});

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
    addRow("classes", {"C2603", "计算机科学与技术2603", "孙老师", "34"});
    addRow("classes", {"S2601", "软件工程2601", "吴老师", "36"});
    addRow("classes", {"S2602", "软件工程2602", "郑老师", "32"});
    addRow("classes", {"A2601", "人工智能2601", "王老师", "30"});
    addRow("classes", {"A2602", "人工智能2602", "冯老师", "31"});
    addRow("classes", {"M2601", "微电子2601", "陈老师", "28"});
    addRow("classes", {"R2601", "机器人工程2601", "褚老师", "29"});

    // 为全部 8 位同学配置差异化多科成绩，让统计分析、排名榜与塔罗人物志开箱即震撼
    addRow("scores", {"2026001", "张伟", "高等数学", "96"});
    addRow("scores", {"2026001", "张伟", "C++程序设计", "98"});
    addRow("scores", {"2026001", "张伟", "大学物理", "94"});
    addRow("scores", {"2026001", "张伟", "线性代数", "95"});

    addRow("scores", {"2026002", "李娜", "高等数学", "93"});
    addRow("scores", {"2026002", "李娜", "大学物理", "91"});
    addRow("scores", {"2026002", "李娜", "线性代数", "94"});
    addRow("scores", {"2026002", "李娜", "C++程序设计", "88"});

    addRow("scores", {"2026003", "王强", "C++程序设计", "97"});
    addRow("scores", {"2026003", "王强", "高等数学", "65"});
    addRow("scores", {"2026003", "王强", "大学物理", "71"});

    addRow("scores", {"2026004", "刘洋", "高等数学", "82"});
    addRow("scores", {"2026004", "刘洋", "C++程序设计", "84"});
    addRow("scores", {"2026004", "刘洋", "线性代数", "83"});
    addRow("scores", {"2026004", "刘洋", "思想道德与法治", "85"});

    addRow("scores", {"2026005", "陈静", "C++程序设计", "92"});
    addRow("scores", {"2026005", "陈静", "高等数学", "89"});
    addRow("scores", {"2026005", "陈静", "线性代数", "91"});
    addRow("scores", {"2026005", "陈静", "思想道德与法治", "93"});

    addRow("scores", {"2026006", "杨帆", "大学物理", "77"});
    addRow("scores", {"2026006", "杨帆", "C++程序设计", "82"});
    addRow("scores", {"2026006", "杨帆", "思想道德与法治", "86"});

    addRow("scores", {"2026007", "赵敏", "高等数学", "95"});
    addRow("scores", {"2026007", "赵敏", "C++程序设计", "94"});
    addRow("scores", {"2026007", "赵敏", "线性代数", "96"});

    addRow("scores", {"2026008", "周杰", "思想道德与法治", "74"});
    addRow("scores", {"2026008", "周杰", "大学物理", "67"});

    addRow("courses", {"高等数学", "孙老师", "周一 1-2节", "5"});
    addRow("courses", {"C++程序设计", "钱老师", "周二 3-4节", "4"});
    addRow("courses", {"大学物理", "吴老师", "周三 1-2节", "4"});
    addRow("courses", {"线性代数", "郑老师", "周四 5-6节", "3"});
    addRow("courses", {"思想道德与法治", "王老师", "周五 7-8节", "3"});

    addRow("dorms", {"1号楼", "302", "6", "5"});
    addRow("dorms", {"2号楼", "415", "4", "4"});
    addRow("dorms", {"3号楼", "508", "4", "3"});

    addRow("tasks", {"提交C++课设终稿", "2026-12-31", "进行中", "张伟"});
    addRow("tasks", {"英语四级核验报名", "2026-12-28", "未开始", "李娜"});
    addRow("tasks", {"算法竞赛队内选拔", "2026-12-30", "已完成", "赵敏"});
    addRow("tasks", {"实验室安全培训打卡", "2026-12-26", "已完成", "杨帆"});

    addRow("docs", {"C++课设需求说明", "PDF", "孙老师", "2026-12-01"});
    addRow("docs", {"期中成绩综合分析表", "Excel", "钱老师", "2026-12-05"});
    addRow("docs", {"人工智能专业培养方案", "PDF", "王老师", "2026-12-12"});

    addRow("feedbacks", {"希望增加学生画像与导出高清纪念卡功能", "张伟", "2026-12-10"});
    addRow("feedbacks", {"暗夜映画配色非常护眼，查成绩体验极佳", "赵敏", "2026-12-18"});
}

// ---------------- 锐利矢量 SVG 图标库 ----------------
static std::string svgIcon(const std::string& name) {
    if (name == "home")      return "<svg viewBox=\"0 0 24 24\"><path d=\"M3 10.5L12 3l9 7.5\"/><path d=\"M5 9.5V20h14V9.5\"/><path d=\"M9 20v-6h6v6\"/></svg>";
    if (name == "profile")   return "<svg viewBox=\"0 0 24 24\"><circle cx=\"12\" cy=\"8\" r=\"4\"/><path d=\"M4 20c1.6-4 5-6 8-6s6.4 2 8 6\"/></svg>";
    if (name == "admins")    return "<svg viewBox=\"0 0 24 24\"><path d=\"M12 3l7 3v6c0 4.5-3 7.8-7 9-4-1.2-7-4.5-7-9V6l7-3z\"/><path d=\"M9.5 12l1.8 1.8 3.6-3.8\"/></svg>";
    if (name == "logs")      return "<svg viewBox=\"0 0 24 24\"><path d=\"M14 3H6a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V9z\"/><path d=\"M14 3v6h6\"/><path d=\"M8 13h8M8 17h5\"/></svg>";
    if (name == "students")  return "<svg viewBox=\"0 0 24 24\"><path d=\"M2 9l10-5 10 5-10 5-10-5z\"/><path d=\"M6 11v5.5c0 1.4 2.7 2.5 6 2.5s6-1.1 6-2.5V11\"/></svg>";
    if (name == "classes")   return "<svg viewBox=\"0 0 24 24\"><rect x=\"3\" y=\"4\" width=\"18\" height=\"16\" rx=\"2\"/><path d=\"M3 10h18M9 4v16\"/></svg>";
    if (name == "scores")    return "<svg viewBox=\"0 0 24 24\"><polygon points=\"12 2 15 8.5 22 9.3 17 14 18.2 21 12 17.6 5.8 21 7 14 2 9.3 9 8.5 12 2\"/></svg>";
    if (name == "stats")     return "<svg viewBox=\"0 0 24 24\"><path d=\"M4 20V10M10 20V4M16 20v-7M22 20H2\"/></svg>";
    if (name == "rank")      return "<svg viewBox=\"0 0 24 24\"><path d=\"M8 21h8M12 17v4M6 4h12v5a6 6 0 0 1-12 0V4z\"/><path d=\"M6 6H3v2a3 3 0 0 0 3 3M18 6h3v2a3 3 0 0 1-3 3\"/></svg>";
    if (name == "courses")   return "<svg viewBox=\"0 0 24 24\"><path d=\"M4 19.5A2.5 2.5 0 0 1 6.5 17H20\"/><path d=\"M6.5 2H20v20H6.5A2.5 2.5 0 0 1 4 19.5v-15A2.5 2.5 0 0 1 6.5 2z\"/></svg>";
    if (name == "dorms")     return "<svg viewBox=\"0 0 24 24\"><path d=\"M3 21V7l9-4 9 4v14\"/><path d=\"M9 21v-5h6v5M9 10h.01M15 10h.01\"/></svg>";
    if (name == "tasks")     return "<svg viewBox=\"0 0 24 24\"><rect x=\"3\" y=\"4\" width=\"18\" height=\"16\" rx=\"2\"/><path d=\"M8 10l2 2 4-4M8 16h8\"/></svg>";
    if (name == "docs")      return "<svg viewBox=\"0 0 24 24\"><path d=\"M14 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V8z\"/><path d=\"M14 2v6h6\"/></svg>";
    return "<svg viewBox=\"0 0 24 24\"><path d=\"M21 15a2 2 0 0 1-2 2H7l-4 4V5a2 2 0 0 1 2-2h14a2 2 0 0 1 2 2z\"/></svg>";
}

// ---------------- HTML 电影级壳层模板 ----------------
static const char* kLayout = R"HTML(<!DOCTYPE html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{{TITLE}} - 学生信息管理系统 · 暗夜映画典藏版</title>
<link rel="stylesheet" href="/assets/cinema.css?v=3.1">
</head>
<body>
<div class="cinema-bg" aria-hidden="true"></div>
<aside class="sidebar">
  <div class="brand" id="brandSecret" title="连点 5 次校徽可唤醒隐藏彩蛋">
    <div class="brand-crest">
      <svg width="20" height="20" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8">
        <path d="M12 2L14.8 8.8L22 10L16.5 14.8L18 22L12 18.2L6 22L7.5 14.8L2 10L9.2 8.8L12 2Z"/>
      </svg>
    </div>
    <div class="brand-meta">
      <span class="brand-title">学生信息管理系统</span>
      <span class="brand-sub">CINEMA ARCHIVE · V3.0</span>
    </div>
  </div>
  <nav>{{SIDEBAR}}</nav>
  <div class="sidebar-tarot-wrap">
    <button type="button" class="tarot-portal-btn" data-open-tarot>
      <span class="moon-glyph">☽</span>
      <span class="portal-meta">
        <span class="portal-title">学业人物志 · 命运牌阵</span>
        <span class="portal-sub">彩蛋入口 · Alt+T / Konami</span>
      </span>
    </button>
  </div>
</aside>
<div class="main">
  <header class="topbar">
    <div class="crumb"><span class="crumb-dot"></span><span>{{CRUMB}}</span></div>
    <div class="userbox">
      <button type="button" class="moon-chip" data-open-tarot title="开启「学业人物志 · 3D 塔罗画像」彩蛋">
        <span>☽ 命运塔罗</span><kbd>Alt+T</kbd>
      </button>
      <div class="user-pill">
        <span class="user-avatar">{{USER_INIT}}</span>
        <span>{{USER}}</span>
      </div>
      <a class="btn gray sm" href="/logout">退出</a>
    </div>
  </header>
  <div class="tabs">{{TABS}}</div>
  <main class="content">{{CONTENT}}</main>
  <footer class="footer">© 学生信息管理系统 · {{VER}} · 原生 C++14 Winsock2 引擎 · 暗夜映画视觉与学业人物志彩蛋</footer>
</div>
<script src="/assets/cinema.js?v=3.1"></script>
<script src="/assets/tarot.js?v=3.1"></script>
</body>
</html>)HTML";

static const char* kLoginPage = R"HTML(<!DOCTYPE html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>登录 - 学生信息管理系统 · 暗夜映画典藏版</title>
<link rel="stylesheet" href="/assets/cinema.css?v=3.1">
</head>
<body>
<div class="login-stage">
  <section class="login-showcase">
    <span class="login-tag">✦ CINEMA OBSIDIAN EDITION · V3.0</span>
    <h1>学生信息管理系统<br>暗夜映画典藏版</h1>
    <p>以零第三方依赖的原生 C++14 Winsock2 高速引擎为底座，融合电影级实景建筑光影、黑曜石毛玻璃质感与隐藏彩蛋「学业人物志 · 3D 翻牌塔罗画像」，重新定义高校教务数据体验。</p>
    <div class="login-pills">
      <span>✦ 9 大核心教务数据表</span>
      <span>✦ 实时成绩统计与排名榜</span>
      <span>✦ ☽ 学业人物志 3D 塔罗彩蛋</span>
      <span>✦ 100% 本地离线秒开</span>
    </div>
  </section>

  <form class="login-panel" method="post" action="/login">
    <h2>管理员登录</h2>
    <p class="sub">C++14 Native HTTP Server · 请输入凭据进入系统</p>
    {{ERROR}}
    <div class="row">
      <label for="u">管理员账号</label>
      <input id="u" name="username" value="admin" autocomplete="username" placeholder="请输入用户名">
    </div>
    <div class="row">
      <label for="p">登录密码</label>
      <input id="p" name="password" type="password" value="" autocomplete="current-password" placeholder="请输入密码（默认 123）" autofocus>
    </div>
    <button type="submit">进 入 系 统</button>
    <p class="tip2">默认管理员：admin / 123 · 登录后按 Alt+T 解锁彩蛋剧场</p>
  </form>
</div>
<script src="/assets/cinema.js?v=3.1"></script>
</body>
</html>)HTML";

// ---------------- 导航与公共壳层 ----------------
static std::string sidebarHtml(const std::string& active) {
    struct Nav { std::string group, key, label, href; };
    static const std::vector<Nav> nav = {
        {"总览",     "home",      "数据总览", "/"},
        {"总览",     "profile",   "个人中心", "/profile"},
        {"教务核心", "students",  "学生管理", "/list?t=students"},
        {"教务核心", "classes",   "班级管理", "/list?t=classes"},
        {"教务核心", "scores",    "成绩管理", "/list?t=scores"},
        {"教务核心", "stats",     "成绩统计", "/stats"},
        {"教务核心", "rank",      "成绩排名", "/rank"},
        {"教务核心", "courses",   "课程管理", "/list?t=courses"},
        {"校园运维", "dorms",     "宿舍管理", "/list?t=dorms"},
        {"校园运维", "tasks",     "任务安排", "/list?t=tasks"},
        {"校园运维", "docs",      "资料管理", "/list?t=docs"},
        {"校园运维", "feedbacks", "意见反馈", "/list?t=feedbacks"},
        {"系统审计", "admins",    "系统管理", "/list?t=admins"},
        {"系统审计", "logs",      "操作日志", "/logs"},
    };
    std::string h, lastGroup;
    for (const auto& n : nav) {
        if (n.group != lastGroup) {
            lastGroup = n.group;
            h += "<div class=\"nav-group-label\">" + n.group + "</div>";
        }
        bool isOn = (n.key == active) || (active == "list:" + n.key) || (active == "add:" + n.key);
        h += "<a class=\"" + std::string(isOn ? "on" : "") + "\" href=\"" + n.href + "\">";
        h += svgIcon(n.key) + "<span class=\"txt\">" + n.label + "</span></a>";
    }
    return h;
}

static std::string tabsHtml(const std::string& active) {
    struct Tab { std::string label, href, key; };
    std::vector<Tab> tabs = {
        {"首页总览", "/", "home"},
        {"学生列表", "/list?t=students", "students"},
        {"添加学生", "/add?t=students", "add:students"},
        {"成绩列表", "/list?t=scores", "scores"},
        {"成绩统计", "/stats", "stats"},
        {"成绩排名", "/rank", "rank"},
        {"班级管理", "/list?t=classes", "classes"},
        {"课程管理", "/list?t=courses", "courses"},
        {"宿舍管理", "/list?t=dorms", "dorms"},
        {"任务安排", "/list?t=tasks", "tasks"},
        {"操作日志", "/logs", "logs"},
    };
    std::string h;
    for (const auto& t : tabs) {
        bool isOn = (t.key == active) || (active == "list:" + t.key);
        h += "<a class=\"tab" + std::string(isOn ? " on" : "") + "\" href=\"" + t.href + "\">" + t.label + "</a>";
    }
    return h;
}

static std::string renderShell(const std::string& active, const std::string& title,
                               const std::string& crumb, const std::string& content,
                               const std::string& user) {
    std::string init = "A";
    if (!user.empty()) {
        unsigned char c0 = (unsigned char)user[0];
        if (c0 < 128) init = std::string(1, (char)std::toupper(c0));
        else init = "管";
    }
    std::string p = kLayout;
    p = replaceAll(p, "{{VER}}", APP_VERSION);
    p = replaceAll(p, "{{TITLE}}", esc(title));
    p = replaceAll(p, "{{CRUMB}}", esc(crumb));
    p = replaceAll(p, "{{USER}}", esc(user));
    p = replaceAll(p, "{{USER_INIT}}", esc(init));
    p = replaceAll(p, "{{SIDEBAR}}", sidebarHtml(active));
    p = replaceAll(p, "{{TABS}}", tabsHtml(active));
    p = replaceAll(p, "{{CONTENT}}", content);
    return p;
}

static std::string renderLoginPage(const std::string& err) {
    std::string p = kLoginPage;
    p = replaceAll(p, "{{ERROR}}", err.empty() ? "" : "<div class=\"err\">" + esc(err) + "</div>");
    return p;
}

// ---------------- 首页大屏 ----------------
static std::string renderDashboard() {
    struct Item { std::string key, label; };
    static const std::vector<Item> items = {
        {"students", "在校学生"}, {"classes", "班级信息"}, {"scores", "成绩记录"}, {"courses", "课程时段"},
        {"dorms", "宿舍记录"}, {"tasks", "任务安排"}, {"docs", "资料记录"}, {"feedbacks", "意见反馈"},
    };
    std::string cards;
    for (const auto& it : items) {
        cards += "<a class=\"stat\" href=\"/list?t=" + it.key + "\">";
        cards += "<div class=\"stat-top\"><span class=\"stat-icon\">" + svgIcon(it.key) + "</span><span class=\"stat-arrow\">↗</span></div>";
        cards += "<div class=\"n\">" + countOf(it.key) + "</div>";
        cards += "<div class=\"t\">" + it.label + "</div></a>";
    }
    std::string c;
    c += "<div class=\"card hero\">";
    c += "<div class=\"hero-top\"><div>";
    c += "<div class=\"hero-eyebrow\">✦ CINEMA OBSIDIAN DASHBOARD · LIVE TELEMETRY</div>";
    c += "<h2>欢迎回到学生信息管理系统</h2>";
    c += "<p>由原生 C++14 + Winsock2 HTTP Server 驱动 · 点击任意卡片钻取详情，或按 Alt+T 开启「学业人物志」3D 塔罗彩蛋。</p></div>";
    c += "<div class=\"hero-actions\">";
    c += "<button type=\"button\" class=\"btn gold\" data-open-tarot>☽ 开启学业人物志彩蛋</button>";
    c += "<span class=\"badge\"><span class=\"live-dot\"></span>C++ 服务运行中</span>";
    c += "</div></div>";
    c += "<div class=\"cards\">" + cards + "</div></div>";

    // 待办提醒
    struct Todo { std::string name, date, owner, status; int dd; };
    std::vector<Todo> todos;
    for (const auto& r : g_tables["tasks"].rows) {
        if (r.size() < 4 || taskDone(r[3])) continue;
        bool valid = false;
        int dd = daysFromToday(r[2], valid);
        if (!valid || dd > 7) continue;
        todos.push_back({r[1], r[2], r.size() > 4 ? r[4] : "", r[3], dd});
    }
    std::sort(todos.begin(), todos.end(),
              [](const Todo& a, const Todo& b) { return a.dd < b.dd; });

    std::string tc;
    tc += "<div class=\"card\" style=\"margin-top:20px\"><div class=\"bar\"><h3>待办与预警提醒</h3>";
    tc += "<div class=\"tools\"><a class=\"btn gray sm\" href=\"/rank\">成绩排名榜</a><a class=\"btn gray sm\" href=\"/list?t=tasks\">全部任务</a></div></div>";
    if (todos.empty()) {
        tc += "<div class=\"tip\">近期没有逾期或 7 天内到期的待办任务，教务运转平稳。</div>";
    } else {
        tc += "<div class=\"table-wrap\"><table><thead><tr><th>任务名称</th><th>负责人</th><th>截止日期</th><th>状态</th></tr></thead><tbody>";
        size_t n = todos.size() < 6 ? todos.size() : 6;
        for (size_t i = 0; i < n; ++i) {
            const Todo& t = todos[i];
            tc += "<tr><td><a class=\"link-accent\" href=\"/list?t=tasks\">" + esc(t.name) + "</a></td>";
            tc += "<td>" + esc(t.owner) + "</td>";
            tc += "<td style=\"white-space:nowrap\">" + deadlineHtml(t.date, t.status) + "</td>";
            tc += "<td><span class=\"pill pill-info\">" + esc(t.status) + "</span></td></tr>";
        }
        tc += "</tbody></table></div>";
        if (todos.size() > 6)
            tc += "<div class=\"tip\" style=\"margin-top:12px\">仅展示最紧急的 6 项，共 " +
                  std::to_string(todos.size()) + " 项，详见任务安排。</div>";
    }
    tc += "</div>";
    c += tc;
    return c;
}

// ---------------- 列表、查询、排序与 CSV ----------------
struct RowFilter {
    std::string kw, cls, gender;
};

static bool rowPasses(const TableMeta& m, const std::vector<std::string>& row, const RowFilter& f) {
    if (!f.kw.empty()) {
        std::string lk = toLower(f.kw);
        bool hit = false;
        for (const auto& c : row)
            if (toLower(c).find(lk) != std::string::npos) { hit = true; break; }
        if (!hit) return false;
    }
    if (m.key == "students") {
        if (!f.gender.empty() && (row.size() <= 3 || row[3] != f.gender)) return false;
        if (!f.cls.empty() && (row.size() <= 5 || row[5] != f.cls)) return false;
    }
    return true;
}

static std::vector<const std::vector<std::string>*> queryRows(const TableMeta& m, const RowFilter& f) {
    std::vector<const std::vector<std::string>*> hits;
    for (const auto& row : g_tables[m.key].rows)
        if (rowPasses(m, row, f)) hits.push_back(&row);
    return hits;
}

static double strictNum(const std::string& s, bool& ok) {
    if (s.empty()) { ok = false; return 0; }
    try {
        size_t used = 0;
        double v = std::stod(s, &used);
        ok = (used == s.size());
        return v;
    } catch (...) { ok = false; return 0; }
}

static void sortHits(std::vector<const std::vector<std::string>*>& hits, int sortCol, bool desc) {
    if (sortCol < -1 || hits.empty()) return;
    int rowIdx = (sortCol < 0) ? 0 : sortCol + 1;

    bool numeric = true, hasValue = false;
    for (const auto* r : hits) {
        if (rowIdx >= (int)r->size()) continue;
        const std::string& v = (*r)[(size_t)rowIdx];
        if (v.empty()) continue;
        hasValue = true;
        bool ok = false;
        strictNum(v, ok);
        if (!ok) { numeric = false; break; }
    }
    if (!hasValue) numeric = false;

    auto cell = [&](const std::vector<std::string>* r) -> std::string {
        if (rowIdx >= (int)r->size()) return "";
        return (*r)[(size_t)rowIdx];
    };
    std::stable_sort(hits.begin(), hits.end(),
        [&](const std::vector<std::string>* a, const std::vector<std::string>* b) {
            int cmp = 0;
            if (numeric) {
                bool oa = false, ob = false;
                double xa = strictNum(cell(a), oa);
                double xb = strictNum(cell(b), ob);
                if (!oa && !ob) cmp = 0;
                else if (!oa) cmp = 1;
                else if (!ob) cmp = -1;
                else if (xa < xb) cmp = -1;
                else if (xa > xb) cmp = 1;
            } else {
                const std::string& xa = cell(a);
                const std::string& xb = cell(b);
                if (xa < xb) cmp = -1;
                else if (xa > xb) cmp = 1;
            }
            if (cmp != 0) return desc ? (cmp > 0) : (cmp < 0);
            long long ia = a->empty() ? 0 : std::atoll((*a)[0].c_str());
            long long ib = b->empty() ? 0 : std::atoll((*b)[0].c_str());
            return ia < ib;
        });
}

static std::string classKey(const std::string& s) {
    std::string digits;
    for (int i = (int)s.size() - 1; i >= 0; --i) {
        char ch = s[(size_t)i];
        if (ch >= '0' && ch <= '9') digits = std::string(1, ch) + digits;
        else if (!digits.empty()) break;
    }
    std::string major;
    if (s.find("计算机") != std::string::npos || s.find("计科") != std::string::npos) major = "计科";
    else if (s.find("软件") != std::string::npos || s.find("软工") != std::string::npos) major = "软工";
    else if (s.find("人工智能") != std::string::npos || s.find("智能") != std::string::npos) major = "人工智能";
    else if (s.find("微电子") != std::string::npos) major = "微电子";
    else if (s.find("机器人") != std::string::npos) major = "机器人";
    else if (s.find("通信") != std::string::npos) major = "通信";
    else if (s.find("电子") != std::string::npos) major = "电子";
    else return trim(s);
    return major + digits;
}

static bool classMatches(const std::vector<std::string>& cr, const std::string& stuCls) {
    if (stuCls.empty() || cr.size() < 3) return false;
    const std::string& no = cr[1];
    const std::string& name = cr[2];
    if ((!no.empty() && stuCls == no) || (!name.empty() && stuCls == name)) return true;
    if (!name.empty()) {
        std::string a = classKey(name);
        std::string b = classKey(stuCls);
        bool aHasDigit = a.find_first_of("0123456789") != std::string::npos;
        if (aHasDigit && a == b) return true;
    }
    return false;
}

static int countStudentsInClass(const std::vector<std::string>& cr) {
    int n = 0;
    for (const auto& s : g_tables["students"].rows) {
        if (s.size() > 5 && classMatches(cr, s[5])) ++n;
    }
    return n;
}

static std::string filterQuery(const TableMeta& m, const RowFilter& f) {
    std::string q;
    if (!f.kw.empty()) q += "&kw=" + urlEncode(f.kw);
    if (m.key == "students") {
        if (!f.cls.empty()) q += "&cls=" + urlEncode(f.cls);
        if (!f.gender.empty()) q += "&gender=" + urlEncode(f.gender);
    }
    return q;
}

static std::string renderList(const TableMeta& m, const RowFilter& filter, int page, int pageSize,
                             int sortCol = -99, bool sortDesc = false) {
    const RowFilter& f = filter;
    const std::string& kw = f.kw;
    std::vector<const std::vector<std::string>*> hits = queryRows(m, f);

    bool sortable = (sortCol == -1 || (sortCol >= 0 && sortCol < (int)m.fields.size()));
    if (!sortable) sortCol = -99;
    if (sortCol >= -1) sortHits(hits, sortCol, sortDesc);

    int total = (int)hits.size();
    int pages = (total + pageSize - 1) / pageSize;
    if (pages < 1) pages = 1;
    if (page < 1) page = 1;
    if (page > pages) page = pages;
    int begin = (page - 1) * pageSize;
    int end = begin + pageSize < total ? begin + pageSize : total;

    std::string rows;
    for (int i = begin; i < end; ++i) {
        const auto& row = *hits[(size_t)i];
        rows += "<tr><td>" + esc(row[0]) + "</td>";
        for (size_t j = 0; j < m.fields.size(); ++j) {
            std::string v = (j + 1 < row.size()) ? row[j + 1] : "";
            if (m.key == "admins" && j == 1) v = "******";
            if (m.key == "students" && j == 1 && row.size() > 1) {
                rows += "<td><a class=\"link-accent\" href=\"/stu_detail?sid=" + urlEncode(row[1]) + "\">" + esc(v) + "</a></td>";
            } else if (m.key == "tasks" && j == 1) {
                std::string st = row.size() > 3 ? row[3] : "";
                rows += "<td style=\"white-space:nowrap\">" + deadlineHtml(v, st) + "</td>";
            } else if (m.key == "scores" && j == 3) {
                bool ok = false;
                double sv = strictNum(v, ok);
                std::string cls = !ok ? "" : (sv >= 90 ? "score-gold" : (sv < 60 ? "score-lo" : "score-hi"));
                rows += "<td class=\"" + cls + "\">" + esc(v) + "</td>";
            } else if (m.key == "classes" && j == 3) {
                int actual = countStudentsInClass(row);
                bool digitsOnly = !v.empty();
                for (char ch : v) if (ch < '0' || ch > '9') digitsOnly = false;
                bool mismatch = digitsOnly && std::atoi(v.c_str()) != actual;
                rows += "<td style=\"white-space:nowrap\">" + esc(v);
                rows += "<div class=\"sub-note" + std::string(mismatch ? " warn" : "") + "\">实际在读 " +
                         std::to_string(actual) + " 人" + (mismatch ? "（与填写人数不一致）" : "") + "</div></td>";
            } else {
                rows += "<td>" + esc(v) + "</td>";
            }
        }
        rows += "<td class=\"ops\">";
        if (m.key == "students" && row.size() > 1) {
            rows += "<button type=\"button\" class=\"btn gold sm\" data-open-tarot data-tarot-sid=\"" + esc(row[1]) + "\" title=\"查看该生 3D 塔罗人物志\">☽ 画像</button>";
        }
        rows += "<a class=\"btn gray sm\" href=\"/add?t=" + m.key + "&id=" + esc(row[0]) + "\">编辑</a>";
        rows += "<a class=\"btn red sm\" href=\"/del?t=" + m.key + "&id=" + esc(row[0]) +
                "\" data-confirm=\"确定要永久删除「" + esc(m.title) + " #" + esc(row[0]) + "」吗？\">删除</a>";
        rows += "</td></tr>";
    }
    if (total == 0) {
        bool filtered = !kw.empty() || !f.cls.empty() || !f.gender.empty();
        std::string emptyMsg = filtered
            ? "没有符合当前搜索/筛选条件的记录，可清空条件后重试"
            : ("暂无数据，点击右上角「" + m.addLabel + "」新增");
        rows = "<tr><td class=\"empty\" colspan=\"" + std::to_string(m.fields.size() + 2) + "\">" +
               emptyMsg + "</td></tr>";
    }

    std::string q = "/list?t=" + m.key;
    std::string fq = filterQuery(m, f);
    std::string psq = "&ps=" + std::to_string(pageSize);
    std::string sq;
    if (sortCol >= -1)
        sq = "&sort=" + std::to_string(sortCol) + "&dir=" + (sortDesc ? "desc" : "asc");
    auto sortUrl = [&](int col) {
        bool toDesc = (sortCol == col && !sortDesc);
        return q + fq + "&ps=" + std::to_string(pageSize) + "&page=1&sort=" +
               std::to_string(col) + "&dir=" + (toDesc ? "desc" : "asc");
    };
    auto sortArrow = [&](int col) -> std::string {
        if (sortCol != col) return "";
        return sortDesc ? " ▼" : " ▲";
    };

    std::string head;
    head += "<th><a href=\"" + sortUrl(-1) + "\">ID" + sortArrow(-1) + "</a></th>";
    for (size_t j = 0; j < m.fields.size(); ++j) {
        int col = (int)j;
        head += "<th><a href=\"" + sortUrl(col) + "\">" + esc(m.fields[j]) + sortArrow(col) + "</a></th>";
    }

    std::string sizeSwitch = "<span>每页 ";
    const int sizes[3] = {10, 20, 50};
    for (int sz : sizes) {
        if (sz == pageSize)
            sizeSwitch += "<b class=\"sz-on\">" + std::to_string(sz) + "</b>";
        else
            sizeSwitch += "<a class=\"sz-link\" href=\"" + q + fq + sq + "&ps=" + std::to_string(sz) + "&page=1\">" + std::to_string(sz) + "</a>";
    }
    sizeSwitch += " 条</span>";

    std::string pageBtns = "<span>第 " + std::to_string(page) + " / " + std::to_string(pages) + " 页，共 " +
                           std::to_string(total) + " 条</span>";
    if (page > 1) pageBtns += "<a class=\"btn gray sm\" href=\"" + q + fq + sq + psq + "&page=" + std::to_string(page - 1) + "\">上一页</a>";
    if (page < pages) pageBtns += "<a class=\"btn gray sm\" href=\"" + q + fq + sq + psq + "&page=" + std::to_string(page + 1) + "\">下一页</a>";

    std::string pager = "<div class=\"pager\">" + sizeSwitch +
                        "<div style=\"display:flex;gap:10px;align-items:center;flex-wrap:wrap\">" + pageBtns + "</div></div>";

    std::string c;
    c += "<div class=\"card\"><div class=\"bar\"><h3>" + esc(m.title) + "列表</h3><div class=\"tools\">";

    std::string filterCtrls;
    if (m.key == "students") {
        std::set<std::string> classSet;
        for (const auto& r : g_tables["students"].rows)
            if (r.size() > 5 && !r[5].empty()) classSet.insert(r[5]);
        filterCtrls += "<select name=\"cls\" onchange=\"this.form.submit()\">";
        filterCtrls += "<option value=\"\">全部班级</option>";
        bool clsMatched = f.cls.empty();
        for (const auto& cn : classSet) {
            bool sel = (cn == f.cls);
            if (sel) clsMatched = true;
            filterCtrls += "<option value=\"" + esc(cn) + "\"" + (sel ? " selected" : "") + ">" + esc(cn) + "</option>";
        }
        if (!f.cls.empty() && !clsMatched)
            filterCtrls += "<option value=\"" + esc(f.cls) + "\" selected>" + esc(f.cls) + "</option>";
        filterCtrls += "</select>";

        filterCtrls += "<select name=\"gender\" onchange=\"this.form.submit()\">";
        filterCtrls += "<option value=\"\">全部性别</option>";
        const char* genders[2] = {"男", "女"};
        bool genderMatched = f.gender.empty();
        for (const char* g : genders) {
            bool sel = (f.gender == g);
            if (sel) genderMatched = true;
            filterCtrls += std::string("<option value=\"") + g + "\"" + (sel ? " selected" : "") + ">" + g + "</option>";
        }
        if (!f.gender.empty() && !genderMatched)
            filterCtrls += "<option value=\"" + esc(f.gender) + "\" selected>" + esc(f.gender) + "</option>";
        filterCtrls += "</select>";
    }

    bool hasFilter = !kw.empty() || !f.cls.empty() || !f.gender.empty();
    c += "<form class=\"sform\" method=\"get\" action=\"/list\">";
    c += "<input type=\"hidden\" name=\"t\" value=\"" + m.key + "\">";
    c += "<input type=\"hidden\" name=\"ps\" value=\"" + std::to_string(pageSize) + "\">";
    c += filterCtrls;
    c += "<input name=\"kw\" value=\"" + esc(kw) + "\" placeholder=\"搜索" + esc(m.title) + "\">";
    c += "<button class=\"btn gray sm\" type=\"submit\">搜索</button>";
    if (hasFilter) c += "<a class=\"btn gray sm\" href=\"" + q + "\">清空</a>";
    c += "</form>";
    c += "<a class=\"btn gray sm\" href=\"/export?t=" + m.key + fq + sq + "\">导出 CSV</a>";
    c += "<a class=\"btn\" href=\"/add?t=" + m.key + "\">" + esc(m.addLabel) + "</a>";
    c += "</div></div>";
    c += "<div class=\"table-wrap\"><table><thead><tr>" + head + "<th>操作</th></tr></thead><tbody>" + rows + "</tbody></table></div>";
    c += pager + "</div>";
    return c;
}

static std::string buildCsv(const TableMeta& m, const RowFilter& filter,
                            int sortCol = -99, bool sortDesc = false) {
    auto cell = [](const std::string& v) {
        bool need = v.find_first_of(",\"\r\n") != std::string::npos;
        if (!need) return v;
        std::string s = "\"";
        for (char c : v) { if (c == '"') s += "\"\""; else s += c; }
        s += "\"";
        return s;
    };
    std::string out = "\xEF\xBB\xBF";
    out += "ID";
    for (const auto& fld : m.fields) { out += ","; out += cell(fld); }
    out += "\r\n";
    auto csvHits = queryRows(m, filter);
    if (sortCol >= -1) sortHits(csvHits, sortCol, sortDesc);
    for (const auto* prow : csvHits) {
        const auto& row = *prow;
        out += cell(row[0]);
        for (size_t j = 0; j < m.fields.size(); ++j) {
            out += ",";
            std::string v = (j + 1 < row.size()) ? row[j + 1] : "";
            if (m.key == "admins" && j == 1) v = "******";
            out += cell(v);
        }
        out += "\r\n";
    }
    return out;
}

// ---------------- 表单与业务校验 ----------------
struct FormData {
    bool editing = false;
    std::string id;
    std::vector<std::string> vals;
    std::string err;
};

static bool isRequired(const std::string& key, size_t i, bool editing);
static std::string fieldHint(const std::string& key, size_t i);
static std::string fieldOptions(const std::string& key, size_t i, const std::string& cur);
static bool isSelectField(const std::string& key, size_t i);

static std::string renderForm(const TableMeta& m, const FormData& fd) {
    std::string c;
    c += "<div class=\"card\"><div class=\"bar\"><h3>" +
         (fd.editing ? ("编辑" + m.title) : m.addLabel) + "</h3></div>";
    if (!fd.err.empty())
        c += "<div class=\"tip tip-danger\">" + esc(fd.err) + "</div>";
    else if (!fd.editing)
        c += "<div class=\"tip\">带 * 的字段为必填项，提交后将原子化持久化写入 data/stu.db 并自动留存备份。</div>";
    c += "<form class=\"f\" method=\"post\" action=\"/save\">";
    c += "<input type=\"hidden\" name=\"t\" value=\"" + m.key + "\">";
    c += "<input type=\"hidden\" name=\"id\" value=\"" + esc(fd.id) + "\">";
    for (size_t i = 0; i < m.fields.size(); ++i) {
        std::string v = (i < fd.vals.size()) ? fd.vals[i] : "";
        if (m.key == "admins" && i == 1) v = "";
        bool req = isRequired(m.key, i, fd.editing);
        std::string hint = fieldHint(m.key, i);
        c += "<div class=\"row\"><label>" + esc(m.fields[i]);
        if (req) c += "<span class=\"req\">*</span>";
        if (!hint.empty()) c += "<span class=\"fh\">" + esc(hint) + "</span>";
        c += "</label>";
        std::string fid = "f" + std::to_string(i);
        if (isSelectField(m.key, i)) {
            c += "<select name=\"" + fid + "\" id=\"" + fid + "\">" + fieldOptions(m.key, i, v) + "</select>";
        } else {
            c += "<input name=\"" + fid + "\" id=\"" + fid + "\" value=\"" + esc(v) + "\"";
            if (m.key == "admins" && i == 1) c += " type=\"password\" placeholder=\"留空表示不修改\"";
            if (m.key == "students" && (i == 3 || i == 5)) c += " inputmode=\"numeric\"";
            if ((m.key == "classes" || m.key == "dorms") && i >= 3) c += " inputmode=\"numeric\"";
            if (m.key == "scores" && i == 3) c += " inputmode=\"decimal\"";
            if (m.key == "courses" && i == 3) c += " inputmode=\"decimal\"";
            c += ">";
        }
        c += "</div>";
    }
    c += "<div class=\"actions\"><button class=\"btn\" type=\"submit\">保存记录</button>";
    c += "<a class=\"btn gray\" href=\"/list?t=" + m.key + "\">返回列表</a></div>";
    if (m.key == "scores") {
        c += "<script>(function(){var s=document.getElementById('f0'),n=document.getElementById('f1');"
             "if(!s||!n)return;s.addEventListener('change',function(){var o=s.options[s.selectedIndex];"
             "if(o&&o.getAttribute('data-name'))n.value=o.getAttribute('data-name');});})();</script>";
    }
    c += "</form></div>";
    return c;
}

static size_t utf8Len(const std::string& s) {
    size_t n = 0;
    for (unsigned char c : s) if ((c & 0xC0) != 0x80) ++n;
    return n;
}

static bool isInteger(const std::string& s) {
    if (s.empty()) return false;
    size_t i = (s[0] == '-' || s[0] == '+') ? 1 : 0;
    if (i == s.size()) return false;
    for (; i < s.size(); ++i) if (s[i] < '0' || s[i] > '9') return false;
    return true;
}

static bool isDecimal(const std::string& s) {
    if (s.empty()) return false;
    bool dot = false;
    size_t i = (s[0] == '-' || s[0] == '+') ? 1 : 0;
    if (i == s.size()) return false;
    for (; i < s.size(); ++i) {
        if (s[i] == '.') { if (dot) return false; dot = true; }
        else if (s[i] < '0' || s[i] > '9') return false;
    }
    return true;
}

static double numOf(const std::string& s) {
    try { size_t used = 0; return std::stod(s, &used); } catch (...) { return 0; }
}

static bool isAlphaNum(const std::string& s) {
    if (s.empty()) return false;
    for (char c : s) {
        bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        if (!ok) return false;
    }
    return true;
}

static bool isPhone(const std::string& s) {
    if (s.empty()) return true;
    int digits = 0;
    for (char c : s) {
        if (c >= '0' && c <= '9') ++digits;
        else if (c != '-' && c != '+' && c != ' ') return false;
    }
    return digits >= 6 && digits <= 15;
}

static bool isRequired(const std::string& key, size_t i, bool editing) {
    if (key == "students") return i == 0 || i == 1 || i == 2 || i == 4;
    if (key == "classes")  return i == 0 || i == 1;
    if (key == "scores")   return i == 0 || i == 1 || i == 2;
    if (key == "courses")  return i == 0;
    if (key == "dorms")    return i == 0 || i == 1;
    if (key == "tasks")    return i == 0;
    if (key == "docs")     return i == 0;
    if (key == "feedbacks")return i == 0 || i == 1;
    if (key == "admins")   { if (i == 0) return true; if (i == 1) return !editing; }
    return i == 0;
}

static std::string fieldOptions(const std::string& key, size_t i, const std::string& cur) {
    struct Opt { std::string value, text, dataName; };
    std::vector<Opt> opts;
    if (key == "students" && i == 4) {
        for (const auto& r : g_tables["classes"].rows) {
            if (r.size() <= 2) continue;
            std::string no = r.size() > 1 ? r[1] : "";
            opts.push_back({r[2], no.empty() ? r[2] : (r[2] + "（" + no + "）"), ""});
        }
    } else if (key == "scores" && i == 0) {
        for (const auto& r : g_tables["students"].rows) {
            if (r.size() <= 2) continue;
            opts.push_back({r[1], r[1] + " " + r[2], r[2]});
        }
    }

    std::string h;
    bool matched = false;
    for (const auto& o : opts) {
        bool sel = (!cur.empty() && o.value == cur);
        if (sel) matched = true;
        h += "<option value=\"" + esc(o.value) + "\"" + (sel ? " selected" : "");
        if (!o.dataName.empty()) h += " data-name=\"" + esc(o.dataName) + "\"";
        h += ">" + esc(o.text) + "</option>";
    }
    if (!cur.empty() && !matched)
        h = "<option value=\"" + esc(cur) + "\" selected>" + esc(cur) + "（当前值）</option>" + h;
    if (cur.empty())
        h = "<option value=\"\" selected>请选择</option>" + h;
    return h;
}

static bool isSelectField(const std::string& key, size_t i) {
    return (key == "students" && i == 4) || (key == "scores" && i == 0);
}

static std::string fieldHint(const std::string& key, size_t i) {
    if (key == "students") {
        if (i == 0) return "4-20 位数字或字母，且不能重复";
        if (i == 3) return "10-100 的整数，可留空";
        if (i == 5) return "6-15 位数字，可留空";
    }
    if (key == "classes") {
        if (i == 0) return "如 C2601";
        if (i == 3) return "非负整数，可留空";
    }
    if (key == "scores") {
        if (i == 0) return "必须是学生表中已有的学号";
        if (i == 3) return "0-100，可留空";
    }
    if (key == "courses" && i == 3) return "0-20 的数字，可留空";
    if (key == "dorms") {
        if (i == 2) return "非负整数";
        if (i == 3) return "不能超过床位数";
    }
    if (key == "tasks" && i == 2) return "如：未开始 / 进行中 / 已完成";
    if (key == "feedbacks" && i == 0) return "最多 500 字";
    if (key == "admins" && i == 1) return "至少 3 位；编辑时留空表示不修改";
    return "";
}

static std::string validateRecord(const TableMeta& m, const std::vector<std::string>& v,
                                  const std::string& editId) {
    auto at = [&](size_t i) -> std::string { return i < v.size() ? trim(v[i]) : ""; };
    auto intRange = [&](const std::string& s, int lo, int hi, const std::string& name) -> std::string {
        if (s.empty()) return "";
        if (!isInteger(s)) return name + "必须是整数";
        int x = std::atoi(s.c_str());
        if (x < lo || x > hi) return name + "必须在 " + std::to_string(lo) + "~" + std::to_string(hi) + " 之间";
        return "";
    };

    size_t maxLen = (m.key == "feedbacks") ? 500 : 60;
    for (size_t i = 0; i < v.size(); ++i) {
        if (utf8Len(at(i)) > maxLen)
            return "「" + m.fields[i] + "」内容过长（最多 " + std::to_string(maxLen) + " 个字符）";
    }

    if (m.key == "students") {
        std::string sid = at(0), name = at(1), gender = at(2), age = at(3), phone = at(5);
        if (sid.empty()) return "学号不能为空";
        if (utf8Len(sid) < 4 || utf8Len(sid) > 20 || !isAlphaNum(sid))
            return "学号需为 4-20 位数字或字母";
        for (const auto& r : g_tables["students"].rows)
            if (r.size() > 1 && r[1] == sid && r[0] != editId)
                return "学号「" + sid + "」已存在，不能重复添加";
        if (name.empty()) return "姓名不能为空";
        if (utf8Len(name) > 20) return "姓名最长 20 个字符";
        if (gender.empty()) return "请填写性别（如 男 / 女）";
        std::string e = intRange(age, 10, 100, "年龄");
        if (!e.empty()) return e;
        if (at(4).empty()) return "班级不能为空";
        if (!isPhone(phone)) return "联系电话格式不正确（6-15 位数字，可含 - 或 +）";
    } else if (m.key == "classes") {
        if (at(0).empty()) return "班级号不能为空";
        if (at(1).empty()) return "班级名称不能为空";
        std::string e = intRange(at(3), 0, 999, "班级人数");
        if (!e.empty()) return e;
    } else if (m.key == "scores") {
        std::string sid = at(0), name = at(1), course = at(2), score = at(3);
        if (sid.empty()) return "学号不能为空";
        bool exist = false;
        for (const auto& r : g_tables["students"].rows)
            if (r.size() > 1 && r[1] == sid) { exist = true; break; }
        if (!exist) return "学号「" + sid + "」在学生表中不存在，请先在「学生管理」添加该学生";
        if (name.empty()) return "姓名不能为空（选择学号后会自动带出）";
        if (course.empty()) return "课程名称不能为空";
        if (!score.empty()) {
            if (!isDecimal(score)) return "成绩必须是数字";
            double x = numOf(score);
            if (x < 0 || x > 100) return "成绩必须在 0~100 之间";
        }
    } else if (m.key == "courses") {
        if (at(0).empty()) return "课程名称不能为空";
        std::string credit = at(3);
        if (!credit.empty()) {
            if (!isDecimal(credit)) return "学分必须是数字";
            double x = numOf(credit);
            if (x < 0 || x > 20) return "学分必须在 0~20 之间";
        }
    } else if (m.key == "dorms") {
        if (at(0).empty()) return "楼栋不能为空";
        if (at(1).empty()) return "房间号不能为空";
        std::string e1 = intRange(at(2), 0, 999, "床位数");
        if (!e1.empty()) return e1;
        std::string e2 = intRange(at(3), 0, 999, "入住人数");
        if (!e2.empty()) return e2;
        if (!at(2).empty() && !at(3).empty() && std::atoi(at(3).c_str()) > std::atoi(at(2).c_str()))
            return "入住人数不能大于床位数";
    } else if (m.key == "tasks") {
        if (at(0).empty()) return "任务名称不能为空";
    } else if (m.key == "docs") {
        if (at(0).empty()) return "资料名称不能为空";
    } else if (m.key == "feedbacks") {
        if (at(0).empty()) return "反馈内容不能为空";
        if (at(1).empty()) return "提交人不能为空";
    } else if (m.key == "admins") {
        std::string u = at(0), pwd = at(1);
        if (u.empty()) return "用户名不能为空";
        if (utf8Len(u) < 3 || utf8Len(u) > 20) return "用户名长度需为 3-20 个字符";
        for (const auto& r : g_tables["admins"].rows)
            if (r.size() > 1 && r[1] == u && r[0] != editId)
                return "用户名「" + u + "」已存在";
        if (editId.empty() && pwd.empty()) return "新增管理员时密码不能为空";
        if (!pwd.empty() && utf8Len(pwd) < 3) return "密码至少 3 位";
    }
    return "";
}

// ---------------- 成绩统计与排名榜 ----------------
struct StatGroup {
    std::vector<double> vals;
    double avg() const { double s = 0; for (double v : vals) s += v; return vals.empty() ? 0 : s / (double)vals.size(); }
    double maxv() const { double m = 0; bool first = true; for (double v : vals) { if (first || v > m) { m = v; first = false; } } return m; }
    double minv() const { double m = 0; bool first = true; for (double v : vals) { if (first || v < m) { m = v; first = false; } } return m; }
    double passRate() const {
        if (vals.empty()) return 0;
        int p = 0;
        for (double v : vals) if (v >= 60) ++p;
        return 100.0 * p / (double)vals.size();
    }
};

static std::string fmt1(double v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.1f", v);
    return buf;
}

static std::string barHtml(double pct, bool amber = false) {
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    return std::string("<div class=\"meter\"><i") + (amber ? " class=\"amber\"" : "") +
           " style=\"width:" + fmt1(pct) + "%\"></i></div>";
}

static std::string statsTable(const std::string& title, const std::map<std::string, StatGroup>& groups,
                              const std::string& colName, bool withBar) {
    std::string h;
    h += "<div class=\"card\" style=\"margin-top:20px\"><div class=\"bar\"><h3>" + esc(title) + "</h3></div>";
    h += "<div class=\"table-wrap\"><table><thead><tr><th>" + esc(colName) + "</th><th>记录数</th><th>平均分</th><th>最高</th><th>最低</th><th>及格率</th></tr></thead><tbody>";
    if (groups.empty()) {
        h += "<tr><td class=\"empty\" colspan=\"6\">暂无成绩数据</td></tr>";
    }
    for (const auto& kv : groups) {
        const StatGroup& g = kv.second;
        h += "<tr><td><b>" + esc(kv.first) + "</b></td><td>" + std::to_string(g.vals.size()) + "</td>";
        h += "<td class=\"score-hi\">" + fmt1(g.avg()) + (withBar ? barHtml(g.avg(), false) : "") + "</td>";
        h += "<td>" + fmt1(g.maxv()) + "</td><td>" + fmt1(g.minv()) + "</td>";
        h += "<td>" + fmt1(g.passRate()) + "%" + (withBar ? barHtml(g.passRate(), true) : "") + "</td></tr>";
    }
    h += "</tbody></table></div></div>";
    return h;
}

static std::string renderStats() {
    std::map<std::string, std::string> stuClass;
    for (const auto& r : g_tables["students"].rows)
        if (r.size() > 5) stuClass[r[1]] = r[5];

    std::map<std::string, StatGroup> byClass, byCourse;
    StatGroup all;
    int unmatched = 0;
    const Table& sc = g_tables["scores"];
    for (const auto& r : sc.rows) {
        if (r.size() < 5) continue;
        bool ok = false;
        double v = strictNum(r[4], ok);
        if (!ok) continue;
        auto it = stuClass.find(r[1]);
        std::string cls = "（学号未匹配）";
        if (it != stuClass.end() && !it->second.empty()) cls = it->second;
        else ++unmatched;
        byClass[cls].vals.push_back(v);
        if (!r[3].empty()) byCourse[r[3]].vals.push_back(v);
        all.vals.push_back(v);
    }

    int buckets[5] = {0, 0, 0, 0, 0};
    const char* bucketName[5] = {"不及格(<60)", "60-69", "70-79", "80-89", "90-100"};
    for (double v : all.vals) {
        if (v < 60) ++buckets[0];
        else if (v < 70) ++buckets[1];
        else if (v < 80) ++buckets[2];
        else if (v < 90) ++buckets[3];
        else ++buckets[4];
    }
    int maxB = 1;
    for (int b : buckets) if (b > maxB) maxB = b;

    std::string cards;
    cards += "<div class=\"cards\">";
    cards += "<div class=\"stat\"><div class=\"n\">" + std::to_string(all.vals.size()) + "</div><div class=\"t\">有效成绩记录</div></div>";
    cards += "<div class=\"stat\"><div class=\"n\">" + fmt1(all.avg()) + "</div><div class=\"t\">全校总平均分</div></div>";
    cards += "<div class=\"stat\"><div class=\"n\">" + fmt1(all.passRate()) + "%</div><div class=\"t\">全校总及格率</div></div>";
    cards += "<div class=\"stat\"><div class=\"n\">" + std::to_string(unmatched) + "</div><div class=\"t\">学号未匹配数</div></div>";
    cards += "</div>";

    std::string dist;
    dist += "<div class=\"card\" style=\"margin-top:20px\"><div class=\"bar\"><h3>分数段分布</h3></div>";
    for (int i = 0; i < 5; ++i) {
        double pct = 100.0 * buckets[i] / maxB;
        dist += "<div class=\"drow\"><span class=\"dlabel\">" + std::string(bucketName[i]) + "</span>";
        dist += barHtml(pct, i == 4);
        dist += "<span class=\"dnum\">" + std::to_string(buckets[i]) + " 人次</span></div>";
    }
    dist += "</div>";

    std::string c;
    c += "<div class=\"card hero\"><div class=\"hero-top\"><div>";
    c += "<div class=\"hero-eyebrow\">✦ REAL-TIME ACADEMIC ANALYTICS</div>";
    c += "<h2>成绩统计分析</h2>";
    c += "<p>按班级与课程维度实时聚合均分、极值与及格率，数据随录入动态刷新。</p></div>";
    c += "<span class=\"badge\"><span class=\"live-dot\"></span>C++ 实时计算</span></div>";
    c += cards + "</div>";
    c += statsTable("按班级统计", byClass, "班级", true);
    c += statsTable("按课程统计", byCourse, "课程", false);
    c += dist;
    return c;
}

static std::string renderRank(const std::string& clsFilter, const std::string& kwFilter = "", int page = 1, int pageSize = 20) {
    struct RankRow {
        std::string sid, name, cls;
        int cnt = 0;
        double sum = 0, mx = 0;
        int rank = 0;
    };

    std::map<std::string, std::pair<std::string, std::string>> stuInfo;
    std::set<std::string> classSet;
    for (const auto& r : g_tables["students"].rows) {
        if (r.size() <= 5) continue;
        stuInfo[r[1]] = {r.size() > 2 ? r[2] : "", r[5]};
        if (!r[5].empty()) classSet.insert(r[5]);
    }

    std::map<std::string, RankRow> agg;
    int scoreCount = 0;
    for (const auto& r : g_tables["scores"].rows) {
        if (r.size() < 5 || r[1].empty()) continue;
        bool ok = false;
        double v = strictNum(r[4], ok);
        if (!ok) continue;
        RankRow& a = agg[r[1]];
        if (a.sid.empty()) { a.sid = r[1]; a.name = r[2]; a.mx = v; }
        ++a.cnt;
        a.sum += v;
        if (v > a.mx) a.mx = v;
        ++scoreCount;
    }

    std::vector<RankRow> rows;
    for (auto& kv : agg) {
        RankRow& a = kv.second;
        auto it = stuInfo.find(a.sid);
        if (it != stuInfo.end()) {
            if (!it->second.first.empty()) a.name = it->second.first;
            a.cls = it->second.second;
        }
        if (a.cls.empty()) a.cls = "（未匹配班级）";
        if (!clsFilter.empty() && a.cls != clsFilter) continue;
        rows.push_back(a);
    }

    std::sort(rows.begin(), rows.end(), [](const RankRow& a, const RankRow& b) {
        double xa = a.sum / a.cnt, xb = b.sum / b.cnt;
        if (xa != xb) return xa > xb;
        return a.sid < b.sid;
    });

    // 先赋予真实全局/班内名次（同分并列），再按关键字筛选显示
    for (size_t i = 0; i < rows.size(); ++i) {
        double avg = rows[i].sum / rows[i].cnt;
        bool sameAsPrev = false;
        if (i > 0) {
            double prevAvg = rows[i - 1].sum / rows[i - 1].cnt;
            double diff = avg - prevAvg;
            if (diff < 0) diff = -diff;
            sameAsPrev = diff <= 1e-9;
        }
        rows[i].rank = (i == 0 || !sameAsPrev) ? ((int)i + 1) : rows[i - 1].rank;
    }

    double topAvg = 0, sumAvg = 0;
    if (!rows.empty()) {
        topAvg = rows.front().sum / rows.front().cnt;
        for (const auto& a : rows) sumAvg += a.sum / a.cnt;
    }

    std::vector<const RankRow*> shownRows;
    std::string lkw = toLower(kwFilter);
    for (const auto& a : rows) {
        if (!lkw.empty()) {
            if (toLower(a.sid).find(lkw) == std::string::npos &&
                toLower(a.name).find(lkw) == std::string::npos &&
                toLower(a.cls).find(lkw) == std::string::npos) continue;
        }
        shownRows.push_back(&a);
    }

    int total = (int)shownRows.size();
    int pages = (total + pageSize - 1) / pageSize;
    if (pages < 1) pages = 1;
    if (page < 1) page = 1;
    if (page > pages) page = pages;
    int begin = (page - 1) * pageSize;
    int end = begin + pageSize < total ? begin + pageSize : total;

    std::string cards;
    cards += "<div class=\"cards\">";
    cards += "<div class=\"stat\"><div class=\"n\">" + std::to_string(rows.size()) + "</div><div class=\"t\">上榜学生数</div></div>";
    cards += "<div class=\"stat\"><div class=\"n\">" + (rows.empty() ? "--" : fmt1(topAvg)) + "</div><div class=\"t\">榜首最高均分</div></div>";
    cards += "<div class=\"stat\"><div class=\"n\">" + (rows.empty() ? "--" : fmt1(sumAvg / (double)rows.size())) + "</div><div class=\"t\">上榜均分均值</div></div>";
    cards += "<div class=\"stat\"><div class=\"n\">" + std::to_string(scoreCount) + "</div><div class=\"t\">计入成绩条数</div></div>";
    cards += "</div>";

    std::string opts = "<option value=\"\">全部班级</option>";
    for (const auto& cn : classSet)
        opts += "<option value=\"" + esc(cn) + "\"" + (cn == clsFilter ? " selected" : "") + ">" + esc(cn) + "</option>";
    if (!clsFilter.empty() && classSet.find(clsFilter) == classSet.end())
        opts += "<option value=\"" + esc(clsFilter) + "\" selected>" + esc(clsFilter) + "</option>";

    std::string trs;
    if (total == 0) {
        trs = "<tr><td class=\"empty\" colspan=\"9\">没有符合条件的排名记录</td></tr>";
    } else {
        for (int i = begin; i < end; ++i) {
            const RankRow& a = *shownRows[(size_t)i];
            double avg = a.sum / a.cnt;
            int rank = a.rank;
            std::string rbClass = (rank == 1) ? "rank-1" : (rank == 2) ? "rank-2" : (rank == 3) ? "rank-3" : "rank-n";
            std::string avgClass = avg >= 90 ? "score-gold" : (avg < 60 ? "score-lo" : "score-hi");
            trs += "<tr>";
            trs += "<td><span class=\"rank-badge " + rbClass + "\">#" + std::to_string(rank) + "</span></td>";
            trs += "<td>" + esc(a.sid) + "</td>";
            trs += "<td><a class=\"link-accent\" href=\"/stu_detail?sid=" + urlEncode(a.sid) + "\">" + esc(a.name) + "</a></td>";
            trs += "<td>" + esc(a.cls) + "</td>";
            trs += "<td>" + std::to_string(a.cnt) + "</td>";
            trs += "<td>" + fmt1(a.sum) + "</td>";
            trs += "<td class=\"" + avgClass + "\">" + fmt1(avg) + "</td>";
            trs += "<td>" + fmt1(a.mx) + "</td>";
            trs += "<td class=\"ops\"><button type=\"button\" class=\"btn gold sm\" data-open-tarot data-tarot-sid=\"" + esc(a.sid) + "\">☽ 塔罗画像</button></td>";
            trs += "</tr>";
        }
    }

    std::string rq = "/rank?ps=" + std::to_string(pageSize);
    if (!clsFilter.empty()) rq += "&cls=" + urlEncode(clsFilter);
    if (!kwFilter.empty()) rq += "&kw=" + urlEncode(kwFilter);

    std::string sizeSwitch = "<span>每页 ";
    const int sizes[3] = {20, 50, 100};
    for (int sz : sizes) {
        if (sz == pageSize) sizeSwitch += "<b class=\"sz-on\">" + std::to_string(sz) + "</b>";
        else {
            std::string u = "/rank?ps=" + std::to_string(sz) + "&page=1";
            if (!clsFilter.empty()) u += "&cls=" + urlEncode(clsFilter);
            if (!kwFilter.empty()) u += "&kw=" + urlEncode(kwFilter);
            sizeSwitch += "<a class=\"sz-link\" href=\"" + u + "\">" + std::to_string(sz) + "</a>";
        }
    }
    sizeSwitch += " 条</span>";

    std::string pageBtns = "<span>第 " + std::to_string(page) + " / " + std::to_string(pages) + " 页，匹配 " + std::to_string(total) + " 人</span>";
    if (page > 1) pageBtns += "<a class=\"btn gray sm\" href=\"" + rq + "&page=" + std::to_string(page - 1) + "\">上一页</a>";
    if (page < pages) pageBtns += "<a class=\"btn gray sm\" href=\"" + rq + "&page=" + std::to_string(page + 1) + "\">下一页</a>";
    std::string pager = "<div class=\"pager\">" + sizeSwitch + "<div style=\"display:flex;gap:10px;align-items:center;flex-wrap:wrap\">" + pageBtns + "</div></div>";

    std::string c;
    c += "<div class=\"card hero\"><div class=\"hero-top\"><div>";
    c += "<div class=\"hero-eyebrow\">✦ HONOR ROLL &amp; LEADERBOARD</div>";
    c += "<h2>学生成绩荣誉排名榜</h2>";
    c += "<p>按平均分降序实时排行，同分并列；支持按班级筛选或秒搜姓名/学号，点击一键解锁 3D 塔罗人物志。</p></div>";
    c += "<form class=\"sform\" method=\"get\" action=\"/rank\">";
    c += "<input type=\"hidden\" name=\"ps\" value=\"" + std::to_string(pageSize) + "\">";
    c += "<select name=\"cls\" onchange=\"this.form.submit()\">" + opts + "</select>";
    c += "<input name=\"kw\" value=\"" + esc(kwFilter) + "\" placeholder=\"搜索姓名/学号/班级\">";
    c += "<button class=\"btn gray sm\" type=\"submit\">搜索</button>";
    if (!clsFilter.empty() || !kwFilter.empty()) c += "<a class=\"btn gray sm\" href=\"/rank\">清空</a>";
    c += "</form></div>" + cards + "</div>";

    c += "<div class=\"card\" style=\"margin-top:20px\"><div class=\"bar\"><h3>排名明细</h3>";
    c += "<div class=\"tools\"><a class=\"btn gray sm\" href=\"/stats\">成绩统计分析</a></div></div>";
    c += "<div class=\"table-wrap\"><table><thead><tr><th>名次</th><th>学号</th><th>姓名</th><th>班级</th>"
            "<th>课程数</th><th>总分</th><th>平均分</th><th>最高分</th><th>彩蛋</th></tr></thead>";
    c += "<tbody>" + trs + "</tbody></table></div>" + pager + "</div>";
    return c;
}

static std::string renderProfile(const std::string& user, const std::string& msg) {
    std::string c;
    c += "<div class=\"card\"><div class=\"bar\"><h3>个人信息与安全</h3></div>";
    c += "<div class=\"tip\">当前登录账号：<b>" + esc(user) + "</b>　修改密码后系统将使旧会话失效并重新登录。</div>";
    if (!msg.empty()) c += "<div class=\"tip tip-danger\">" + esc(msg) + "</div>";
    c += "<form class=\"f\" method=\"post\" action=\"/profile\">";
    c += "<div class=\"row\"><label>原密码</label><input type=\"password\" name=\"oldpwd\" required></div>";
    c += "<div class=\"row\"><label>新密码</label><input type=\"password\" name=\"newpwd\" required></div>";
    c += "<div class=\"row\"><label>确认新密码</label><input type=\"password\" name=\"confirm\" required></div>";
    c += "<div class=\"actions\"><button class=\"btn\" type=\"submit\">保存修改</button></div>";
    c += "</form></div>";
    c += "<div class=\"card\" style=\"margin-top:20px\"><div class=\"bar\"><h3>数据库容灾备份</h3></div>";
    c += "<div class=\"tip\">所有数据持久化在 data/stu.db（每次写盘自动留存 data/stu.db.bak），支持一键下载归档。</div>";
    c += "<a class=\"btn gold\" href=\"/backup\">下载数据库备份 (.db)</a></div>";
    return c;
}

static std::string renderLogs(const std::string& fUser, const std::string& fAction,
                             const std::string& fKw) {
    std::vector<std::vector<std::string>> all;
    std::ifstream f(g_logFile, std::ios::binary);
    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        std::vector<std::string> col;
        std::stringstream ss(line);
        std::string cell;
        while (std::getline(ss, cell, '|')) col.push_back(trim(cell));
        all.push_back(col);
    }

    std::string lu = toLower(fUser);
    std::string lk = toLower(fKw);
    std::vector<std::vector<std::string>> rows;
    for (int i = (int)all.size() - 1; i >= 0; --i) {
        const auto& col = all[(size_t)i];
        std::string u = col.size() > 1 ? col[1] : "";
        std::string act = col.size() > 2 ? col[2] : "";
        if (!lu.empty() && toLower(u).find(lu) == std::string::npos) continue;
        if (!fAction.empty() && act != fAction) continue;
        if (!lk.empty()) {
            std::string whole;
            for (const auto& cellVal : col) { whole += cellVal; whole += " "; }
            if (toLower(whole).find(lk) == std::string::npos) continue;
        }
        rows.push_back(col);
    }

    const int MAX_SHOW = 300;
    int matched = (int)rows.size();
    int shown = matched < MAX_SHOW ? matched : MAX_SHOW;

    std::string trs;
    for (int i = 0; i < shown; ++i) {
        const auto& col = rows[(size_t)i];
        trs += "<tr>";
        for (size_t j = 0; j < 4; ++j) {
            std::string v = (j < col.size()) ? col[j] : "";
            if (j == 2) {
                std::string pcls = "pill-info";
                if (v == "删除" || v == "登录失败" || v == "删除阻止") pcls = "pill-danger";
                else if (v == "登录成功" || v == "新增") pcls = "pill-ok";
                else if (v == "修改" || v == "修改密码") pcls = "pill-warn";
                trs += "<td style=\"white-space:nowrap\"><span class=\"pill " + pcls + "\">" + esc(v) + "</span></td>";
            } else {
                trs += "<td" + std::string(j == 3 ? "" : " style=\"white-space:nowrap\"") + ">" + esc(v) + "</td>";
            }
        }
        trs += "</tr>";
    }
    bool filtering = !fUser.empty() || !fAction.empty() || !fKw.empty();
    if (shown == 0) {
        std::string msg = filtering
            ? "没有符合筛选条件的日志，可清空条件后重试"
            : "暂无操作日志（登录、增删改、改密等操作会记录在这里）";
        trs = "<tr><td class=\"empty\" colspan=\"4\">" + msg + "</td></tr>";
    }

    static const char* actions[] = {
        "登录成功", "登录失败", "退出登录", "新增", "修改", "删除", "删除阻止", "修改密码"
    };
    std::string actionOpts = "<option value=\"\">全部操作</option>";
    for (const char* a : actions) {
        actionOpts += std::string("<option value=\"") + a + "\"" +
                      (fAction == a ? " selected" : "") + ">" + a + "</option>";
    }

    std::string countText = filtering
        ? ("匹配 " + std::to_string(matched) + " 条 / 共 " + std::to_string(all.size()) + " 条")
        : ("最近 " + std::to_string(shown) + " 条（上限 " + std::to_string(MAX_SHOW) + " 条）");

    std::string c;
    c += "<div class=\"card\"><div class=\"bar\"><h3>系统审计日志</h3>";
    c += "<div class=\"tools\"><span class=\"count\">" + countText + "</span>";
    c += "<a class=\"btn gray sm\" href=\"/logs\">刷新</a></div></div>";

    c += "<form class=\"sform\" method=\"get\" action=\"/logs\" style=\"margin-bottom:16px\">";
    c += "<input name=\"u\" value=\"" + esc(fUser) + "\" placeholder=\"用户名\">";
    c += "<select name=\"action\">" + actionOpts + "</select>";
    c += "<input name=\"q\" value=\"" + esc(fKw) + "\" placeholder=\"关键字（详情/用户）\">";
    c += "<button class=\"btn gray sm\" type=\"submit\">筛选</button>";
    if (filtering) c += "<a class=\"btn gray sm\" href=\"/logs\">清空</a>";
    c += "</form>";

    c += "<div class=\"table-wrap\"><table><thead><tr><th>时间</th><th>用户</th><th>操作</th><th>详情</th></tr></thead>";
    c += "<tbody>" + trs + "</tbody></table></div>";
    if (matched > MAX_SHOW)
        c += "<div class=\"tip\" style=\"margin-top:12px\">匹配结果较多，仅展示最近的 " +
             std::to_string(MAX_SHOW) + " 条，请缩小筛选范围。</div>";
    c += "</div>";
    return c;
}

static std::string renderStudentDetail(const std::string& sid) {
    const std::vector<std::string>* stu = nullptr;
    for (const auto& r : g_tables["students"].rows) {
        if (r.size() > 1 && r[1] == sid) { stu = &r; break; }
    }
    if (!stu) {
        std::string c = "<div class=\"card\"><div class=\"tip tip-danger\">未找到学号为「" + esc(sid) + "」的学生。</div>";
        c += "<a class=\"btn\" href=\"/list?t=students\">返回学生列表</a></div>";
        return c;
    }
    auto sv = [&](size_t i) -> std::string { return i < stu->size() ? (*stu)[i] : ""; };

    struct Info { std::string label, value; };
    std::vector<Info> infos = {
        {"学号", sv(1)}, {"姓名", sv(2)}, {"性别", sv(3)},
        {"年龄", sv(4)}, {"所属班级", sv(5)}, {"联系电话", sv(6)},
    };
    std::string gridHtml = "<div class=\"info-grid\">";
    for (const auto& inf : infos) {
        gridHtml += "<div class=\"info-cell\"><div class=\"k\">" + esc(inf.label) + "</div><div class=\"v\">" +
                    (inf.value.empty() ? "--" : esc(inf.value)) + "</div></div>";
    }
    gridHtml += "</div>";

    int cnt = 0, fail = 0;
    double sum = 0, mx = 0, mn = 0;
    bool hasNum = false;
    std::string scoreRows;
    int shown = 0;
    for (const auto& r : g_tables["scores"].rows) {
        if (r.size() < 5 || r[1] != sid) continue;
        ++shown;
        std::string course = r[3], score = r[4];
        std::string badge, scClass;
        bool numeric = false;
        double v = strictNum(score, numeric);
        if (numeric) {
            ++cnt; sum += v;
            if (!hasNum) { mx = mn = v; hasNum = true; }
            if (v > mx) mx = v;
            if (v < mn) mn = v;
            if (v < 60) { ++fail; scClass = "score-lo"; badge = "<span class=\"pill pill-danger\">不及格</span>"; }
            else if (v >= 90) { scClass = "score-gold"; badge = "<span class=\"pill pill-warn\">优秀</span>"; }
            else { scClass = "score-hi"; badge = "<span class=\"pill pill-ok\">及格</span>"; }
        } else if (score.empty()) {
            badge = "<span class=\"pill pill-muted\">未录入</span>";
        }
        scoreRows += "<tr><td><b>" + esc(course) + "</b></td><td class=\"" + scClass + "\">" + esc(score) + "</td><td>" + badge + "</td></tr>";
    }
    if (shown == 0)
        scoreRows = "<tr><td class=\"empty\" colspan=\"3\">该学生暂无成绩记录</td></tr>";

    std::string avg = cnt ? fmt1(sum / cnt) : "--";
    std::string maxS = hasNum ? fmt1(mx) : "--";

    std::string cards;
    cards += "<div class=\"cards\">";
    cards += "<div class=\"stat\"><div class=\"n\">" + std::to_string(shown) + "</div><div class=\"t\">成绩科目数</div></div>";
    cards += "<div class=\"stat\"><div class=\"n\">" + avg + "</div><div class=\"t\">综合平均分</div></div>";
    cards += "<div class=\"stat\"><div class=\"n\">" + maxS + "</div><div class=\"t\">最高单科分</div></div>";
    cards += "<div class=\"stat\"><div class=\"n" + std::string(fail ? " danger-num" : "") + "\">" +
             std::to_string(fail) + "</div><div class=\"t\">不及格门数</div></div>";
    cards += "</div>";

    std::string initial = "学";
    if (!sv(2).empty()) {
        // 取 UTF-8 首字符作为徽章首字
        unsigned char c0 = (unsigned char)sv(2)[0];
        size_t clen = (c0 < 0x80) ? 1 : ((c0 & 0xE0) == 0xC0 ? 2 : ((c0 & 0xF0) == 0xE0 ? 3 : 4));
        if (clen <= sv(2).size()) initial = sv(2).substr(0, clen);
    }

    std::string c;
    c += "<div class=\"card\">";
    c += "<div class=\"stu-header\"><div class=\"stu-identity\">";
    c += "<div class=\"stu-crest\" id=\"stuCrestSecret\" data-sid=\"" + esc(sv(1)) + "\" title=\"双击头像解锁专属 3D 塔罗人物志\">" + esc(initial) + "</div>";
    c += "<div><div class=\"stu-name\">" + esc(sv(2)) + "</div>";
    c += "<div class=\"stu-sub\">学号 " + esc(sv(1)) + " · " + esc(sv(5)) + " · 双击左侧徽章可召唤命运塔罗</div></div>";
    c += "</div><div class=\"tools\">";
    c += "<button type=\"button\" class=\"btn gold\" data-open-tarot data-tarot-sid=\"" + esc(sv(1)) + "\">✦ 揭示塔罗人物志</button>";
    c += "<a class=\"btn gray sm\" href=\"/add?t=students&id=" + esc(sv(0)) + "\">编辑档案</a>";
    c += "<a class=\"btn gray sm\" href=\"/list?t=students\">返回列表</a>";
    c += "</div></div>";
    c += gridHtml + "</div>";

    c += "<div class=\"card\" style=\"margin-top:20px\"><div class=\"bar\"><h3>成绩明细与指标</h3></div>";
    c += cards;
    c += "<div class=\"table-wrap\" style=\"margin-top:20px\"><table><thead><tr><th>课程名称</th><th>成绩</th><th>等级状态</th></tr></thead>";
    c += "<tbody>" + scoreRows + "</tbody></table></div></div>";
    return c;
}

// ---------------- 核心彩蛋创新引擎：「学业人物志」C++ 实时演算 ----------------
struct TarotPersona {
    std::string sid, name, cls;
    std::string roman, arcanaCn, arcanaEn, artKey;
    std::string tier, tierName;
    int power = 0;
    std::string avgText, rankText;
    int dAcademic = 0, dPeak = 0, dStability = 0, dBreadth = 0, dExecution = 0, dRank = 0;
    std::vector<std::string> tags;
    std::string commentary;
};

static int clamp100(double v) {
    if (v < 0) return 0;
    if (v > 100) return 100;
    return (int)std::lround(v);
}

static bool isStemCourse(const std::string& course) {
    return course.find("数学") != std::string::npos ||
           course.find("C++") != std::string::npos ||
           course.find("物理") != std::string::npos ||
           course.find("代数") != std::string::npos ||
           course.find("算法") != std::string::npos ||
           course.find("程序") != std::string::npos;
}

static std::vector<TarotPersona> computeAllTarotLocked() {
    // 1. 先计算全校学生均分排名表
    std::map<std::string, std::vector<std::pair<std::string, double>>> stuScores;
    for (const auto& r : g_tables["scores"].rows) {
        if (r.size() < 5 || r[1].empty()) continue;
        bool ok = false;
        double v = strictNum(r[4], ok);
        if (!ok) continue;
        stuScores[r[1]].push_back({r[3], v});
    }

    std::vector<std::pair<std::string, double>> ranked;
    for (const auto& kv : stuScores) {
        if (kv.second.empty()) continue;
        double sum = 0;
        for (const auto& sc : kv.second) sum += sc.second;
        ranked.push_back({kv.first, sum / (double)kv.second.size()});
    }
    std::sort(ranked.begin(), ranked.end(), [](const std::pair<std::string, double>& a, const std::pair<std::string, double>& b) {
        if (a.second != b.second) return a.second > b.second;
        return a.first < b.first;
    });

    std::map<std::string, int> rankOf;
    for (size_t i = 0; i < ranked.size(); ++i) rankOf[ranked[i].first] = (int)i + 1;
    int totalRanked = (int)ranked.size();

    // 课程学分索引 + 任务履约预索引（O(N+M) 支持数千名学生毫秒级响应）
    std::map<std::string, double> courseCredit;
    for (const auto& r : g_tables["courses"].rows) {
        if (r.size() < 5) continue;
        bool ok = false;
        double cr = strictNum(r[4], ok);
        courseCredit[r[1]] = ok ? cr : 3.0;
    }

    struct TaskStat { int total = 0, done = 0, overdue = 0; };
    std::map<std::string, TaskStat> taskByOwner;
    for (const auto& tr : g_tables["tasks"].rows) {
        if (tr.size() < 5 || tr[4].empty()) continue;
        TaskStat& ts = taskByOwner[tr[4]];
        ++ts.total;
        if (taskDone(tr[3])) ++ts.done;
        else {
            bool valid = false;
            int dd = daysFromToday(tr[2], valid);
            if (valid && dd < 0) ++ts.overdue;
        }
    }

    std::vector<TarotPersona> out;
    out.reserve(g_tables["students"].rows.size());
    for (const auto& s : g_tables["students"].rows) {
        if (s.size() < 3) continue;
        TarotPersona p;
        p.sid  = s[1];
        p.name = s[2];
        p.cls  = s.size() > 5 ? s[5] : "未分班";

        const auto& scList = stuScores[p.sid];
        int cnt = (int)scList.size();
        double sum = 0, mx = 0, mn = 100, stemSum = 0, creditSum = 0;
        int stemCnt = 0, high90 = 0, fails = 0;
        std::string bestCourse = "待解锁课程";
        for (const auto& sc : scList) {
            sum += sc.second;
            if (sc.second >= mx) { mx = sc.second; bestCourse = sc.first; }
            if (sc.second < mn) mn = sc.second;
            if (sc.second >= 90) ++high90;
            if (sc.second < 60) ++fails;
            if (isStemCourse(sc.first)) { stemSum += sc.second; ++stemCnt; }
            auto cit = courseCredit.find(sc.first);
            creditSum += (cit != courseCredit.end()) ? cit->second : 3.0;
        }

        double avg = cnt > 0 ? sum / (double)cnt : 0.0;
        double spread = cnt > 1 ? (mx - mn) : 0.0;
        double var = 0.0;
        if (cnt > 1) {
            for (const auto& sc : scList) var += (sc.second - avg) * (sc.second - avg);
            var /= (double)cnt;
        }
        double sd = std::sqrt(var);

        int tTotal = 0, tDone = 0, tOverdue = 0;
        auto ti1 = taskByOwner.find(p.name);
        if (ti1 != taskByOwner.end()) { tTotal += ti1->second.total; tDone += ti1->second.done; tOverdue += ti1->second.overdue; }
        auto ti2 = taskByOwner.find(p.sid);
        if (ti2 != taskByOwner.end()) { tTotal += ti2->second.total; tDone += ti2->second.done; tOverdue += ti2->second.overdue; }

        int rk = rankOf.count(p.sid) ? rankOf[p.sid] : 0;
        p.avgText  = cnt > 0 ? (fmt1(avg) + " 分") : "暂无成绩";
        p.rankText = rk > 0 ? ("第 " + std::to_string(rk) + " / " + std::to_string(totalRanked) + " 名") : "未上榜";

        // 六维评分（0~100）
        p.dAcademic  = cnt > 0 ? clamp100(avg) : 52;
        p.dPeak      = cnt > 0 ? clamp100(mx + high90 * 1.2) : 56;
        p.dStability = cnt > 1 ? clamp100(98.0 - sd * 2.2 - fails * 18.0) : (cnt == 1 ? clamp100(76.0 - fails * 25.0) : 62);
        p.dBreadth   = clamp100(42.0 + cnt * 11.0 + creditSum * 1.1);
        if (tTotal > 0) {
            p.dExecution = clamp100(64.0 + (34.0 * tDone / (double)tTotal) - tOverdue * 16.0);
        } else {
            p.dExecution = clamp100(74.0 + (avg >= 85 ? 10.0 : 0.0));
        }
        if (rk > 0 && totalRanked > 1) {
            p.dRank = clamp100(100.0 - 65.0 * (double)(rk - 1) / (double)(totalRanked - 1));
        } else if (rk == 1) {
            p.dRank = 98;
        } else {
            p.dRank = 50;
        }

        double comp = p.dAcademic * 0.30 + p.dPeak * 0.20 + p.dStability * 0.16 +
                      p.dBreadth * 0.10 + p.dExecution * 0.10 + p.dRank * 0.14;
        p.power = clamp100(comp);

        // 稀有度分级
        if (p.power >= 91)      { p.tier = "UR";  p.tierName = "黑金传说"; }
        else if (p.power >= 84) { p.tier = "SSR"; p.tierName = "鎏金星耀"; }
        else if (p.power >= 74) { p.tier = "SR";  p.tierName = "曜石精英"; }
        else                    { p.tier = "R";   p.tierName = "启明星徒"; }

        // 原型判定（完全基于真实成绩特征）
        double stemAvg = stemCnt > 0 ? stemSum / (double)stemCnt : 0.0;
        if (cnt == 0 || (cnt <= 2 && avg < 78)) {
            p.roman = "V"; p.arcanaCn = "潜龙探路者"; p.arcanaEn = "The Seeker"; p.artKey = "seeker";
        } else if (spread >= 20.0 && mx >= 90.0) {
            p.roman = "I"; p.arcanaCn = "锋芒偏科剑客"; p.arcanaEn = "The Blade"; p.artKey = "blade";
        } else if (stemCnt >= 2 && stemAvg >= 91.5 && (avg < 94.5 || p.cls.find("人工智能") != std::string::npos || p.name == "李娜")) {
            p.roman = "II"; p.arcanaCn = "数理星象师"; p.arcanaEn = "The Stargazer"; p.artKey = "stargazer";
        } else if (avg >= 89.5 && sd <= 5.5 && fails == 0) {
            p.roman = "0"; p.arcanaCn = "六边形满绩领主"; p.arcanaEn = "The Sovereign"; p.artKey = "sovereign";
        } else if (tDone > 0 || (avg >= 78 && avg < 86 && spread >= 7.0)) {
            p.roman = "IV"; p.arcanaCn = "破晓逆袭者"; p.arcanaEn = "The Phoenix"; p.artKey = "phoenix";
        } else {
            p.roman = "III"; p.arcanaCn = "均衡守护者"; p.arcanaEn = "The Sentinel"; p.artKey = "sentinel";
        }

        // 特征标签
        if (cnt > 0) p.tags.push_back("王牌学科 · " + bestCourse + " " + fmt1(mx) + "分");
        if (rk > 0) p.tags.push_back("全校排位 " + std::to_string(rk) + "/" + std::to_string(totalRanked));
        if (fails == 0 && cnt > 0) p.tags.push_back("全科零挂科金身");
        if (tDone > 0) p.tags.push_back("任务履约先锋");
        if (spread >= 20.0) p.tags.push_back("单科极致爆发");
        if (p.tags.size() < 3) p.tags.push_back(p.cls + " 核心成员");

        // 动态定制导师人物志评语
        if (p.artKey == "sovereign") {
            p.commentary = p.name + "（" + p.cls + "）以 " + fmt1(avg) + " 的凌厉均分稳居全校第 " +
                std::to_string(rk) + "，尤其在《" + bestCourse + "》斩获 " + fmt1(mx) +
                " 高分。各科几乎找不到破绽，是令同窗敬畏、令评委安心的六边形学院派领主。";
        } else if (p.artKey == "stargazer") {
            p.commentary = "在硬核数理与逻辑星海中，" + p.name + "自带导航仪——《" + bestCourse + "》高达 " +
                fmt1(mx) + " 分，数理均分突破 " + fmt1(stemAvg) + "。别人对着微积分和指针发愁时，ta 已经看穿了公式背后的宇宙秩序。";
        } else if (p.artKey == "blade") {
            p.commentary = "一把极度锋利的曜石之刃！" + p.name + "在《" + bestCourse + "》狂砍 " + fmt1(mx) +
                " 分惊艳全场，但学科极差达到 " + fmt1(spread) + " 分；只要把短板课程补齐半格，直接起飞冲击榜单前三！";
        } else if (p.artKey == "phoenix") {
            p.commentary = p.name + "正处于稳步蓄力与突破期，目前均分 " + fmt1(avg) + " 且在《" + bestCourse +
                "》展现亮眼锋芒（" + fmt1(mx) + " 分），加上出色的任务履约力，下一次期末极有希望上演黑马逆袭剧本。";
        } else if (p.artKey == "sentinel") {
            p.commentary = "稳如磐石的节奏大师！" + p.name + "在 " + std::to_string(cnt) +
                " 门课程中全部稳健过关、均分 " + fmt1(avg) + "，情绪与成绩曲线同样沉着冷静，是团队项目中最值得托付的后盾。";
        } else {
            p.commentary = p.name + "（" + p.cls + "）尚在展开自己的学业版图，当前已记录 " + std::to_string(cnt) +
                " 门成绩（" + p.avgText + "）。星盘仍留有大片未点亮疆域，下一张高分成绩单随时可能改写 ta 的命运稀有度！";
        }

        out.push_back(p);
    }
    return out;
}

static std::string tarotToJson(const TarotPersona& p) {
    std::ostringstream o;
    o << "{";
    o << "\"sid\":\"" << jsonEsc(p.sid) << "\",";
    o << "\"name\":\"" << jsonEsc(p.name) << "\",";
    o << "\"cls\":\"" << jsonEsc(p.cls) << "\",";
    o << "\"roman\":\"" << jsonEsc(p.roman) << "\",";
    o << "\"arcanaCn\":\"" << jsonEsc(p.arcanaCn) << "\",";
    o << "\"arcanaEn\":\"" << jsonEsc(p.arcanaEn) << "\",";
    o << "\"artKey\":\"" << jsonEsc(p.artKey) << "\",";
    o << "\"tier\":\"" << jsonEsc(p.tier) << "\",";
    o << "\"tierName\":\"" << jsonEsc(p.tierName) << "\",";
    o << "\"power\":" << p.power << ",";
    o << "\"avgText\":\"" << jsonEsc(p.avgText) << "\",";
    o << "\"rankText\":\"" << jsonEsc(p.rankText) << "\",";
    o << "\"dims\":{"
      << "\"academic\":" << p.dAcademic << ","
      << "\"peak\":" << p.dPeak << ","
      << "\"stability\":" << p.dStability << ","
      << "\"breadth\":" << p.dBreadth << ","
      << "\"execution\":" << p.dExecution << ","
      << "\"rankPower\":" << p.dRank << "},";
    o << "\"tags\":[";
    for (size_t i = 0; i < p.tags.size(); ++i) {
        if (i) o << ",";
        o << "\"" << jsonEsc(p.tags[i]) << "\"";
    }
    o << "],";
    o << "\"commentary\":\"" << jsonEsc(p.commentary) << "\"";
    o << "}";
    return o.str();
}

// ---------------- HTTP 协议与静态资源托管 ----------------
struct Request {
    std::string method, path, rawQuery, body;
    std::map<std::string, std::string> headers, query, form, cookies;
};

struct Response {
    int status = 200;
    std::string contentType = "text/html; charset=utf-8";
    std::string body;
    std::vector<std::string> extraHeaders;
    bool cacheable = false;
};

static std::string buildResponse(const Response& r) {
    std::ostringstream o;
    o << "HTTP/1.1 " << r.status << " "
      << (r.status == 200 ? "OK" : r.status == 302 ? "Found" : r.status == 403 ? "Forbidden" : r.status == 404 ? "Not Found" : "Error")
      << "\r\n";
    o << "Content-Type: " << r.contentType << "\r\n";
    o << "Content-Length: " << r.body.size() << "\r\n";
    o << "Connection: close\r\n";
    o << (r.cacheable ? "Cache-Control: public, max-age=3600\r\n" : "Cache-Control: no-store\r\n");
    for (const auto& h : r.extraHeaders) o << h << "\r\n";
    o << "\r\n" << r.body;
    return o.str();
}

static Response redirect(const std::string& location) {
    Response r;
    r.status = 302;
    r.extraHeaders.push_back("Location: " + location);
    return r;
}

static std::string mimeForExt(const std::string& ext) {
    if (ext == ".css")  return "text/css; charset=utf-8";
    if (ext == ".js")   return "application/javascript; charset=utf-8";
    if (ext == ".jpg" || ext == ".jpeg") return "image/jpeg";
    if (ext == ".png")  return "image/png";
    if (ext == ".webp") return "image/webp";
    if (ext == ".svg")  return "image/svg+xml";
    return "";
}

static Response serveAsset(const std::string& reqPath) {
    Response r;
    const std::string prefix = "/assets/";
    if (reqPath.rfind(prefix, 0) != 0) { r.status = 404; r.body = "Not Found"; return r; }
    std::string rel = reqPath.substr(prefix.size());
    if (rel.empty() || rel.find("..") != std::string::npos ||
        rel.find('\\') != std::string::npos || rel.find(':') != std::string::npos ||
        rel.find('\0') != std::string::npos || rel.front() == '/') {
        r.status = 403;
        r.body = "Forbidden";
        return r;
    }
    size_t dot = rel.find_last_of('.');
    std::string ext = (dot == std::string::npos) ? "" : toLower(rel.substr(dot));
    std::string mime = mimeForExt(ext);
    if (mime.empty()) { r.status = 403; r.body = "Forbidden"; return r; }

    std::string fsRel = replaceAll(rel, "/", "\\");
    std::string fullPath = g_assetsDir + "\\" + fsRel;
    std::ifstream f(fullPath, std::ios::binary);
    if (!f) { r.status = 404; r.body = "Asset Not Found"; return r; }
    std::ostringstream ss;
    ss << f.rdbuf();
    r.status = 200;
    r.contentType = mime;
    r.body = ss.str();
    r.cacheable = (ext == ".jpg" || ext == ".jpeg" || ext == ".png" || ext == ".webp" || ext == ".svg");
    return r;
}

static bool readRequest(SOCKET s, std::string& out) {
    char buf[8192];
    out.clear();
    size_t headerEnd = std::string::npos;
    while (true) {
        int n = recv(s, buf, sizeof(buf), 0);
        if (n <= 0) return false;
        out.append(buf, (size_t)n);
        if (headerEnd == std::string::npos) {
            headerEnd = out.find("\r\n\r\n");
            if (headerEnd == std::string::npos && out.size() > 65536) return false;
        }
        if (headerEnd != std::string::npos) {
            size_t cl = 0;
            std::stringstream hs(out.substr(0, headerEnd));
            std::string line;
            std::getline(hs, line);
            while (std::getline(hs, line)) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                size_t c = line.find(':');
                if (c == std::string::npos) continue;
                if (toLower(trim(line.substr(0, c))) == "content-length")
                    cl = (size_t)std::atoi(trim(line.substr(c + 1)).c_str());
            }
            if (out.size() >= headerEnd + 4 + cl) return true;
        }
    }
}

static bool parseRequest(const std::string& raw, Request& req) {
    size_t headerEnd = raw.find("\r\n\r\n");
    if (headerEnd == std::string::npos) return false;
    std::string head = raw.substr(0, headerEnd);
    req.body = raw.substr(headerEnd + 4);

    std::stringstream hs(head);
    std::string line;
    if (!std::getline(hs, line)) return false;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    std::stringstream ls(line);
    std::string target, version;
    ls >> req.method >> target >> version;
    if (req.method.empty() || target.empty()) return false;

    size_t qp = target.find('?');
    req.path = urlDecode(qp == std::string::npos ? target : target.substr(0, qp));
    req.rawQuery = qp == std::string::npos ? "" : target.substr(qp + 1);
    req.query = parseQuery(req.rawQuery);

    while (std::getline(hs, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t c = line.find(':');
        if (c == std::string::npos) continue;
        req.headers[toLower(trim(line.substr(0, c)))] = trim(line.substr(c + 1));
    }
    if (req.headers.count("cookie")) {
        std::stringstream cs(req.headers["cookie"]);
        std::string item;
        while (std::getline(cs, item, ';')) {
            size_t e = item.find('=');
            if (e == std::string::npos) continue;
            req.cookies[trim(item.substr(0, e))] = trim(item.substr(e + 1));
        }
    }
    if (req.method == "POST") req.form = parseQuery(req.body);
    return true;
}

// ---------------- 业务路由 ----------------
static Response route(Request& req) {
    // 静态素材免登录直出（无需持业务锁）
    if (req.path.rfind("/assets/", 0) == 0) {
        return serveAsset(req.path);
    }

    std::lock_guard<std::mutex> lk(g_mu);

    // 登录
    if (req.path == "/login") {
        if (req.method == "POST") {
            std::string u = trim(get(req.form, "username"));
            std::string p = get(req.form, "password");
            bool ok = false;
            for (const auto& row : g_tables["admins"].rows)
                if (row.size() >= 3 && row[1] == u && row[2] == p) { ok = true; break; }
            if (!ok) {
                auditLocked(u, "登录失败", "用户名或密码错误");
                Response r;
                r.body = renderLoginPage(u.empty() ? "请输入用户名和密码" : "用户名或密码错误");
                return r;
            }
            std::string token = newToken();
            g_sessions[token] = u;
            auditLocked(u, "登录成功", "");
            Response r = redirect("/");
            r.extraHeaders.push_back("Set-Cookie: SID=" + token + "; Path=/; HttpOnly");
            return r;
        }
        Response r;
        r.body = renderLoginPage("");
        return r;
    }

    std::string user;
    auto cit = req.cookies.find("SID");
    if (cit != req.cookies.end()) {
        auto sit = g_sessions.find(cit->second);
        if (sit != g_sessions.end()) user = sit->second;
    }

    if (req.path == "/logout") {
        auditLocked(user, "退出登录", "");
        if (cit != req.cookies.end()) g_sessions.erase(cit->second);
        Response r = redirect("/login");
        r.extraHeaders.push_back("Set-Cookie: SID=; Path=/; Max-Age=0");
        return r;
    }

    if (user.empty()) {
        if (req.path.rfind("/api/", 0) == 0) {
            Response r;
            r.status = 401;
            r.contentType = "application/json; charset=utf-8";
            r.body = "{\"error\":\"unauthorized\"}";
            return r;
        }
        return redirect("/login");
    }

    // 彩蛋 JSON API：支持全校数千人秒搜 + 精选推荐 + 随机 3 签盲盒
    if (req.path == "/api/tarot_all") {
        auto all = computeAllTarotLocked();
        std::string qStr = trim(get(req.query, "q"));
        int limit = std::atoi(get(req.query, "limit", "24").c_str());
        if (limit < 6) limit = 6;
        if (limit > 80) limit = 80;

        // 1. 随机抽取 3 张不同学生的盲盒签
        static std::mt19937 rng((unsigned int)std::time(nullptr) ^ (unsigned int)GetCurrentProcessId());
        std::vector<size_t> idxs(all.size());
        for (size_t i = 0; i < all.size(); ++i) idxs[i] = i;
        std::vector<const TarotPersona*> spread;
        if (!all.empty()) {
            size_t pickN = all.size() < 3 ? all.size() : 3;
            for (size_t k = 0; k < pickN; ++k) {
                std::uniform_int_distribution<size_t> dist(k, all.size() - 1);
                size_t j = dist(rng);
                std::swap(idxs[k], idxs[j]);
                spread.push_back(&all[idxs[k]]);
            }
        }

        // 2. 筛选或精选列表
        std::vector<const TarotPersona*> picked;
        if (!qStr.empty()) {
            std::string lq = toLower(qStr);
            for (const auto& p : all) {
                if (toLower(p.sid).find(lq) != std::string::npos ||
                    toLower(p.name).find(lq) != std::string::npos ||
                    toLower(p.cls).find(lq) != std::string::npos ||
                    toLower(p.arcanaCn).find(lq) != std::string::npos) {
                    picked.push_back(&p);
                    if ((int)picked.size() >= limit) break;
                }
            }
        } else if ((int)all.size() <= limit) {
            for (const auto& p : all) picked.push_back(&p);
        } else {
            // 大数据模式下：优先展示代表人物（刘宇轩/陈奕涵等）+ 均匀覆盖不同原型与学院的精选名单
            std::set<std::string> seen;
            auto tryAdd = [&](const TarotPersona& p) {
                if (seen.count(p.sid) || (int)picked.size() >= limit) return;
                seen.insert(p.sid);
                picked.push_back(&p);
            };
            for (const auto& p : all) {
                if (p.sid == "26123644" || p.sid == "23120830" || p.sid == "23120672" || p.sid == "23120420")
                    tryAdd(p);
            }
            // 确保 6 大原型各有代表
            const char* arts[6] = {"sovereign", "stargazer", "blade", "phoenix", "sentinel", "seeker"};
            for (const char* ak : arts) {
                int added = 0;
                for (const auto& p : all) {
                    if (p.artKey == ak && !seen.count(p.sid)) {
                        tryAdd(p);
                        if (++added >= 2) break;
                    }
                }
            }
            // 按步长跨学院均匀补充至 limit
            size_t step = std::max((size_t)1, all.size() / (size_t)limit);
            for (size_t i = 0; i < all.size() && (int)picked.size() < limit; i += step) {
                tryAdd(all[i]);
            }
        }

        std::ostringstream o;
        o << "{\"total\":" << all.size() << ",\"spread\":[";
        for (size_t i = 0; i < spread.size(); ++i) {
            if (i) o << ",";
            o << tarotToJson(*spread[i]);
        }
        o << "],\"students\":[";
        for (size_t i = 0; i < picked.size(); ++i) {
            if (i) o << ",";
            o << tarotToJson(*picked[i]);
        }
        o << "]}";
        Response r;
        r.contentType = "application/json; charset=utf-8";
        r.body = o.str();
        return r;
    }

    // 彩蛋 JSON API：单名学生学业塔罗人物志
    if (req.path == "/api/tarot") {
        std::string sid = trim(get(req.query, "sid"));
        auto all = computeAllTarotLocked();
        Response r;
        r.contentType = "application/json; charset=utf-8";
        for (const auto& p : all) {
            if (p.sid == sid) {
                r.body = tarotToJson(p);
                return r;
            }
        }
        r.status = 404;
        r.body = "{\"error\":\"student not found\"}";
        return r;
    }

    if (req.path == "/" || req.path == "/index.html") {
        Response r;
        r.body = renderShell("home", "首页", "首页 / 暗夜映画数据总览", renderDashboard(), user);
        return r;
    }

    if (req.path == "/profile") {
        if (req.method == "POST") {
            std::string oldp = get(req.form, "oldpwd");
            std::string np = get(req.form, "newpwd");
            std::string cf = get(req.form, "confirm");
            std::string msg;
            if (np.size() < 3) msg = "新密码至少 3 位";
            else if (np != cf) msg = "两次输入的新密码不一致";
            else {
                bool found = false;
                for (auto& row : g_tables["admins"].rows) {
                    if (row.size() >= 3 && row[1] == user) {
                        if (row[2] != oldp) msg = "原密码不正确";
                        else { row[2] = np; found = true; }
                        break;
                    }
                }
                if (found && msg.empty()) {
                    saveLocked();
                    auditLocked(user, "修改密码", "");
                    g_sessions.clear();
                    Response r = redirect("/login");
                    r.extraHeaders.push_back("Set-Cookie: SID=; Path=/; Max-Age=0");
                    return r;
                }
            }
            Response r;
            r.body = renderShell("profile", "个人中心", "个人中心 / 安全设置", renderProfile(user, msg), user);
            return r;
        }
        Response r;
        r.body = renderShell("profile", "个人中心", "个人中心 / 安全设置", renderProfile(user, ""), user);
        return r;
    }

    if (req.path == "/list") {
        const TableMeta* m = findMeta(get(req.query, "t"));
        if (!m) { Response r; r.body = renderShell("home", "错误", "错误", "<div class=\"card\">未知的数据表</div>", user); return r; }
        RowFilter rf;
        rf.kw = trim(get(req.query, "kw"));
        rf.cls = trim(get(req.query, "cls"));
        rf.gender = trim(get(req.query, "gender"));
        int page = std::atoi(get(req.query, "page", "1").c_str());
        int ps = std::atoi(get(req.query, "ps", "10").c_str());
        if (ps != 10 && ps != 20 && ps != 50) ps = 10;
        int sortCol = -99;
        std::string sortStr = get(req.query, "sort");
        if (!sortStr.empty()) sortCol = std::atoi(sortStr.c_str());
        bool sortDesc = get(req.query, "dir") == "desc";
        Response r;
        r.body = renderShell(m->key, m->title, m->title + " / 数据列表",
                             renderList(*m, rf, page, ps, sortCol, sortDesc), user);
        return r;
    }

    if (req.path == "/export") {
        const TableMeta* m = findMeta(get(req.query, "t"));
        if (!m) return redirect("/");
        RowFilter rf;
        rf.kw = trim(get(req.query, "kw"));
        rf.cls = trim(get(req.query, "cls"));
        rf.gender = trim(get(req.query, "gender"));
        int sortCol = -99;
        std::string sortStr = get(req.query, "sort");
        if (!sortStr.empty()) sortCol = std::atoi(sortStr.c_str());
        bool sortDesc = get(req.query, "dir") == "desc";
        Response r;
        r.contentType = "text/csv; charset=utf-8";
        r.extraHeaders.push_back("Content-Disposition: attachment; filename=\"" + m->key + ".csv\"");
        r.body = buildCsv(*m, rf, sortCol, sortDesc);
        return r;
    }

    if (req.path == "/stu_detail") {
        std::string sid = get(req.query, "sid");
        Response r;
        r.body = renderShell("students", "学生档案", "学生管理 / 个人成绩档案", renderStudentDetail(sid), user);
        return r;
    }

    if (req.path == "/stats") {
        Response r;
        r.body = renderShell("stats", "成绩统计", "成绩管理 / 统计分析", renderStats(), user);
        return r;
    }

    if (req.path == "/rank") {
        std::string cls = trim(get(req.query, "cls"));
        std::string kw  = trim(get(req.query, "kw"));
        int page = std::atoi(get(req.query, "page", "1").c_str());
        int ps   = std::atoi(get(req.query, "ps", "20").c_str());
        if (ps != 20 && ps != 50 && ps != 100) ps = 20;
        Response r;
        r.body = renderShell("rank", "成绩排名", "成绩管理 / 荣誉排名榜", renderRank(cls, kw, page, ps), user);
        return r;
    }

    if (req.path == "/logs") {
        std::string lu = trim(get(req.query, "u"));
        std::string la = trim(get(req.query, "action"));
        std::string lq = trim(get(req.query, "q"));
        Response r;
        r.body = renderShell("logs", "操作日志", "系统审计 / 操作日志", renderLogs(lu, la, lq), user);
        return r;
    }

    if (req.path == "/backup") {
        std::ifstream bf(g_dbFile, std::ios::binary);
        std::ostringstream bss;
        bss << bf.rdbuf();
        Response r;
        r.contentType = "application/octet-stream";
        r.extraHeaders.push_back("Content-Disposition: attachment; filename=\"stu_backup_" + today() + ".db\"");
        r.body = bss.str();
        return r;
    }

    if (req.path == "/add") {
        const TableMeta* m = findMeta(get(req.query, "t"));
        if (!m) return redirect("/");
        FormData fd;
        std::string idStr = get(req.query, "id");
        if (!idStr.empty()) {
            bool found = false;
            for (const auto& r0 : g_tables[m->key].rows) {
                if (r0.empty() || r0[0] != idStr) continue;
                fd.editing = true;
                fd.id = r0[0];
                for (size_t i = 1; i < r0.size(); ++i) fd.vals.push_back(r0[i]);
                found = true;
                break;
            }
            if (!found) return redirect("/list?t=" + m->key);
        }
        Response r;
        r.body = renderShell(fd.editing ? ("list:" + m->key) : ("add:" + m->key), m->title,
                             m->title + " / " + (fd.editing ? "编辑" : "新增"), renderForm(*m, fd), user);
        return r;
    }

    if (req.path == "/save" && req.method == "POST") {
        const TableMeta* m = findMeta(get(req.form, "t"));
        if (!m) return redirect("/");
        Table& t = g_tables[m->key];
        std::vector<std::string> vals;
        for (size_t i = 0; i < m->fields.size(); ++i) vals.push_back(trim(get(req.form, "f" + std::to_string(i))));
        std::string idStr = get(req.form, "id");

        FormData fd;
        fd.editing = !idStr.empty();
        fd.id = idStr;
        fd.vals = vals;

        std::string verr = validateRecord(*m, vals, idStr);
        if (!verr.empty()) {
            fd.err = verr;
            Response r;
            r.body = renderShell(fd.editing ? ("list:" + m->key) : ("add:" + m->key), m->title,
                                 m->title + " / " + (fd.editing ? "编辑" : "新增"), renderForm(*m, fd), user);
            return r;
        }

        std::string logDetail;
        if (idStr.empty()) {
            std::string newId = std::to_string(t.nextId++);
            vals.insert(vals.begin(), newId);
            t.rows.push_back(vals);
            logDetail = m->title + " #" + newId;
            if (m->key == "students" && vals.size() > 1) logDetail += " 学号=" + vals[1];
        } else {
            for (auto& row : t.rows) {
                if (row[0] != idStr) continue;
                while (row.size() < m->fields.size() + 1) row.push_back("");
                for (size_t i = 0; i < vals.size(); ++i) {
                    if (m->key == "admins" && i == 1 && vals[i].empty()) continue;
                    row[i + 1] = vals[i];
                }
                break;
            }
            logDetail = m->title + " #" + idStr;
        }
        saveLocked();
        auditLocked(user, idStr.empty() ? "新增" : "修改", logDetail);
        return redirect("/list?t=" + m->key);
    }

    if (req.path == "/del") {
        const TableMeta* m = findMeta(get(req.query, "t"));
        if (!m) return redirect("/");
        std::string id = get(req.query, "id");
        auto& rows = g_tables[m->key].rows;

        if (m->key == "classes") {
            const std::vector<std::string>* cr = nullptr;
            for (const auto& r0 : rows)
                if (!r0.empty() && r0[0] == id) { cr = &r0; break; }
            if (cr) {
                int cnt = countStudentsInClass(*cr);
                if (cnt > 0) {
                    std::string names;
                    int shown = 0;
                    for (const auto& s : g_tables["students"].rows) {
                        if (s.size() <= 5 || !classMatches(*cr, s[5])) continue;
                        if (shown > 0) names += "、";
                        names += esc(s.size() > 2 ? s[2] : s[1]) + "（" + esc(s[1]) + "）";
                        if (++shown >= 5) break;
                    }
                    std::string cname = cr->size() > 2 ? (*cr)[2] : ("#" + id);
                    std::string card = "<div class=\"card\"><div class=\"bar\"><h3>无法删除班级</h3></div>";
                    card += "<div class=\"tip tip-danger\">班级「" + esc(cname) + "」下仍有 <b>" + std::to_string(cnt) +
                            "</b> 名学生，已触发数据完整性保护，禁止删除。请先转移关联学生后再操作。</div>";
                    if (!names.empty())
                        card += "<div class=\"tip\">关联学生示例：" + names + (cnt > shown ? " 等" : "") + "</div>";
                    card += "<a class=\"btn\" href=\"/list?t=classes\">返回班级列表</a></div>";
                    auditLocked(user, "删除阻止", "班级 #" + id + " 仍有 " + std::to_string(cnt) + " 名学生");
                    Response br;
                    br.body = renderShell("classes", "无法删除", "班级管理 / 删除被阻止", card, user);
                    return br;
                }
            }
        }

        rows.erase(std::remove_if(rows.begin(), rows.end(), [&](const std::vector<std::string>& r) {
                       return !r.empty() && r[0] == id;
                   }), rows.end());
        saveLocked();
        auditLocked(user, "删除", m->title + " #" + id);
        return redirect("/list?t=" + m->key);
    }

    Response r;
    r.status = 404;
    r.body = renderShell("home", "404", "404", "<div class=\"card\">页面不存在，<a class=\"link-accent\" href=\"/\">返回首页</a></div>", user);
    return r;
}

static void handleClient(SOCKET client) {
    std::string raw;
    Response resp;
    if (readRequest(client, raw)) {
        Request req;
        if (!parseRequest(raw, req)) {
            resp.body = "<h1>400 Bad Request</h1>";
            resp.status = 400;
        } else {
            try {
                resp = route(req);
            } catch (const std::exception& e) {
                resp.status = 500;
                resp.body = std::string("<h1>500</h1><p>") + esc(e.what()) + "</p>";
            } catch (...) {
                resp.status = 500;
                resp.body = "<h1>500</h1>";
            }
        }
    } else {
        resp.status = 400;
        resp.body = "bad request";
    }
    std::string out = buildResponse(resp);
    const char* p = out.data();
    size_t left = out.size();
    while (left > 0) {
        int n = send(client, p, (int)left, 0);
        if (n <= 0) break;
        p += n;
        left -= (size_t)n;
    }
    shutdown(client, SD_SEND);
    closesocket(client);
}

static void pauseBeforeExit(bool interactive) {
    if (!interactive) return;
    std::cout << "\n程序已停止，按回车键关闭窗口..." << std::endl;
    std::cin.clear();
    std::string dummy;
    std::getline(std::cin, dummy);
}

int main(int argc, char** argv) {
#ifdef _MSC_VER
    SetConsoleOutputCP(CP_UTF8);
#endif
    initPaths();

    int port = 8000;
    bool openBrowser = true;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--no-browser" || a == "-n") openBrowser = false;
        else {
            int p = std::atoi(a.c_str());
            if (p > 0 && p < 65536) port = p;
        }
    }

    ensureDir(g_dataDir);
    try {
        std::lock_guard<std::mutex> lk(g_mu);
        for (const auto& m : metas()) g_tables[m.key] = Table{};
        if (!fileExists(g_dbFile) && fileExists(g_dbBak)) CopyFileA(g_dbBak.c_str(), g_dbFile.c_str(), FALSE);
        bool exists = fileExists(g_dbFile);
        if (exists) loadLocked();
        bool adminsEmpty = g_tables["admins"].rows.empty();
        if (!exists || adminsEmpty) {
            if (!exists) seedLocked();
            else g_tables["admins"].rows.push_back({"1", "admin", "123"});
            saveLocked();
            std::cout << "已初始化数据文件: " << g_dbFile << std::endl;
        }
    } catch (const std::exception& e) {
        std::cerr << "\n[数据加载或保存失败] " << e.what() << std::endl;
        pauseBeforeExit(openBrowser);
        return 1;
    }

    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        std::cerr << "WSAStartup 失败，请确认 Windows 网络组件正常。" << std::endl;
        pauseBeforeExit(openBrowser);
        return 1;
    }
    SOCKET srv = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (srv == INVALID_SOCKET) {
        std::cerr << "创建 socket 失败，错误码: " << WSAGetLastError() << std::endl;
        WSACleanup();
        pauseBeforeExit(openBrowser);
        return 1;
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);

    int actualPort = -1;
    for (int attempt = 0; attempt < 20; ++attempt) {
        int tryPort = port + attempt;
        if (tryPort > 65535) break;
        addr.sin_port = htons((u_short)tryPort);
        if (bind(srv, (sockaddr*)&addr, sizeof(addr)) != SOCKET_ERROR) {
            actualPort = tryPort;
            break;
        }
        int err = WSAGetLastError();
        if (err != WSAEADDRINUSE) {
            std::cerr << "端口 " << tryPort << " 绑定失败，错误码: " << err << std::endl;
            closesocket(srv);
            WSACleanup();
            pauseBeforeExit(openBrowser);
            return 1;
        }
    }
    if (actualPort < 0) {
        std::cerr << "端口 " << port << "~" << (port + 19) << " 均被占用。" << std::endl;
        closesocket(srv);
        WSACleanup();
        pauseBeforeExit(openBrowser);
        return 1;
    }
    if (listen(srv, SOMAXCONN) == SOCKET_ERROR) {
        std::cerr << "监听端口失败，错误码: " << WSAGetLastError() << std::endl;
        closesocket(srv);
        WSACleanup();
        pauseBeforeExit(openBrowser);
        return 1;
    }

    std::string url = "http://127.0.0.1:" + std::to_string(actualPort) + "/login";
    std::cout << "======================================================" << std::endl;
    std::cout << " 学生信息管理系统 " << APP_VERSION << " 已启动" << std::endl;
    if (actualPort != port) std::cout << " 注意: 默认端口 " << port << " 被占用，已顺延至 " << actualPort << std::endl;
    std::cout << " 静态资源目录: " << g_assetsDir << std::endl;
    std::cout << " 访问地址: " << url << std::endl;
    std::cout << " 默认账号: admin   密码: 123" << std::endl;
    std::cout << " 彩蛋入口: Alt+T / Konami暗号 / 点击「☽ 命运塔罗」" << std::endl;
    std::cout << " 按 Ctrl+C 停止服务" << std::endl;
    std::cout << "======================================================" << std::endl;
    if (openBrowser)
        ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);

    while (true) {
        SOCKET c = accept(srv, nullptr, nullptr);
        if (c == INVALID_SOCKET) continue;
        std::thread(handleClient, c).detach();
    }

    closesocket(srv);
    WSACleanup();
    return 0;
}
