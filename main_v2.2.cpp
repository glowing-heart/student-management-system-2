// ============================================================
//  学生信息管理系统  (C++14 + Winsock2 HTTP Server)
//  单文件、零第三方依赖，MSVC / MinGW 均可编译
//  编译: build.bat     运行: student_system.exe [端口]
//  登录: admin / 123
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
static const char* APP_VERSION = "v2.2";
static const char* DB_FILE = "data/stu.db";
static const char* DB_TMP  = "data/stu.db.tmp";
static const char* DB_BAK  = "data/stu.db.bak";
static const char* LOG_FILE = "data/audit.log";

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

// ---------------- 工具函数 ----------------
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

static std::string esc(const std::string& s) {  // HTML 转义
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
                r += s[i];  // 非法转义原样保留，不抛异常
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
    p = std::localtime(&t);  // 本程序仅在初始化默认值时调用，单线程场景足够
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

// 解析 YYYY-MM-DD 日期；非法返回 false
static bool parseDate(const std::string& s, std::tm& out) {
    if (s.size() < 10 || s[4] != '-' || s[7] != '-') return false;
    for (int i = 0; i < 10; ++i) {
        if (i == 4 || i == 7) continue;
        if (s[i] < '0' || s[i] > '9') return false;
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

// 目标日期距今天的天数：负数=已过去，0=今天，正数=未来；valid=false 表示无法解析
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

// 任务是否已完成（状态文本包含“完成/已结/done”）
static bool taskDone(const std::string& status) {
    std::string x = toLower(status);
    return x.find("完成") != std::string::npos ||
           x.find("已结") != std::string::npos ||
           x.find("done") != std::string::npos ||
           x.find("closed") != std::string::npos;
}

// 截止日期单元格：日期 + 逾期/临期彩色徽标（已完成则弱化）
static std::string deadlineHtml(const std::string& date, const std::string& status) {
    if (date.empty()) return "";
    bool valid = false;
    int dd = daysFromToday(date, valid);
    if (!valid) return esc(date);
    if (taskDone(status))
        return esc(date) + " <span style=\"color:#9aabb8;font-size:12px\">已完成</span>";
    if (dd < 0)
        return esc(date) + " <span style=\"color:#fff;background:#d9534f;border-radius:10px;padding:1px 8px;font-size:12px;white-space:nowrap\">已逾期 " +
               std::to_string(-dd) + " 天</span>";
    if (dd == 0)
        return esc(date) + " <span style=\"color:#fff;background:#e69500;border-radius:10px;padding:1px 8px;font-size:12px;white-space:nowrap\">今天截止</span>";
    if (dd <= 3)
        return esc(date) + " <span style=\"color:#fff;background:#2b7fd4;border-radius:10px;padding:1px 8px;font-size:12px;white-space:nowrap\">还剩 " +
               std::to_string(dd) + " 天</span>";
    return esc(date);
}

// 不依赖 std::filesystem（兼容老版本编译器）
static void ensureDir(const char* path) {
    CreateDirectoryA(path, nullptr);  // 已存在时返回 ERROR_ALREADY_EXISTS，忽略即可
}

static bool fileExists(const char* path) {
    DWORD attr = GetFileAttributesA(path);
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}

// 审计日志：调用方已持有 g_mu；只记录动作与对象，绝不记录密码
static void auditLocked(const std::string& user, const std::string& action, const std::string& detail) {
    ensureDir("data");
    std::ofstream f(LOG_FILE, std::ios::binary | std::ios::app);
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

// ---------------- 持久化（文本格式，无第三方库） ----------------
// 格式: [表名] / #next=N / 每行 "id|字段1|字段2..."
static void saveLocked() {
    ensureDir("data");
    // 先完整写入临时文件，再替换正式文件，避免写到一半被强杀/断电导致库损坏
    {
        std::ofstream f(DB_TMP, std::ios::binary | std::ios::trunc);
        if (!f) return;
        for (const auto& kv : g_tables) {
            f << "[" << kv.first << "]\n";
            f << "#next=" << kv.second.nextId << "\n";
            for (const auto& row : kv.second.rows) {
                for (size_t i = 0; i < row.size(); ++i) {
                    if (i) f << '|';
                    std::string v = row[i];
                    for (auto& c : v) {           // 清洗分隔符，保证可回读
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
    // 替换前把上一版正式库留一份备份（覆盖式），误删/误改后可从 stu.db.bak 找回
    if (fileExists(DB_FILE)) CopyFileA(DB_FILE, DB_BAK, FALSE);
    if (!MoveFileExA(DB_TMP, DB_FILE, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        // 个别环境 MoveFileEx 失败时的兜底：直接复制覆盖
        CopyFileA(DB_TMP, DB_FILE, FALSE);
    }
}

static void loadLocked() {
    for (const auto& m : metas()) g_tables[m.key] = Table{};
    std::ifstream f(DB_FILE, std::ios::binary);
    if (!f) return;
    std::string line, cur;
    bool firstLine = true;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (firstLine) {  // 去掉记事本可能保存的 UTF-8 BOM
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

// ---------------- 首次运行写入演示数据（与截图里的数字一致） ----------------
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

    addRow("scores", {"2026001", "张伟", "高等数学", "92"});
    addRow("scores", {"2026001", "张伟", "C++程序设计", "95"});
    addRow("scores", {"2026002", "李娜", "大学物理", "88"});

    addRow("courses", {"高等数学", "孙老师", "周一 1-2节", "5"});
    addRow("courses", {"C++程序设计", "钱老师", "周二 3-4节", "4"});
    addRow("courses", {"大学物理", "吴老师", "周三 1-2节", "4"});
    addRow("courses", {"线性代数", "郑老师", "周四 5-6节", "3"});
    addRow("courses", {"思想道德与法治", "王老师", "周五 7-8节", "3"});

    addRow("dorms", {"1号楼", "302", "6", "5"});
    addRow("dorms", {"2号楼", "415", "4", "4"});

    addRow("tasks", {"提交C++课设", "2026-12-25", "进行中", "张伟"});
    addRow("tasks", {"英语四级报名", "2026-12-20", "未开始", "李娜"});

    addRow("docs", {"C++课设需求说明", "PDF", "孙老师", "2026-12-01"});
    addRow("docs", {"期中成绩表", "Excel", "钱老师", "2026-12-05"});

    addRow("feedbacks", {"希望增加导出Excel功能", "张伟", "2026-12-10"});
}

// ---------------- HTML 模板 ----------------
static const char* kLayout = R"HTML(<!DOCTYPE html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{{TITLE}} - 学生信息管理系统</title>
<style>
*{box-sizing:border-box;margin:0;padding:0}
body{font-family:"Microsoft YaHei","PingFang SC",system-ui,sans-serif;background:#eef2f6;color:#22303c;font-size:14px}
.sidebar{position:fixed;left:0;top:0;bottom:0;width:212px;background:#26374a;overflow-y:auto;z-index:10}
.brand{height:60px;display:flex;align-items:center;padding:0 18px;color:#fff;font-size:17px;font-weight:700;letter-spacing:.5px;border-bottom:1px solid #33475d}
.sidebar a{display:flex;align-items:center;gap:8px;padding:12px 18px;color:#c9d6e2;text-decoration:none;border-left:3px solid transparent}
.sidebar a:hover{background:#1f2d3d;color:#fff}
.sidebar a.on{background:#16232f;color:#fff;border-left-color:#17a2a2;font-weight:600}
.main{margin-left:212px;min-height:100vh;display:flex;flex-direction:column}
.topbar{height:60px;background:#fff;border-bottom:1px solid #dde5ec;display:flex;align-items:center;justify-content:space-between;padding:0 20px}
.crumb{color:#5b6b7b;font-size:13px}
.userbox{display:flex;align-items:center;gap:12px;color:#33475d}
.tabs{display:flex;gap:6px;background:#fff;padding:8px 16px 0;border-bottom:1px solid #dde5ec;overflow-x:auto;white-space:nowrap}
.tab{padding:8px 14px;font-size:13px;color:#5b6b7b;background:#f5f8fa;border:1px solid #dde5ec;border-bottom:none;border-radius:6px 6px 0 0;text-decoration:none;flex:0 0 auto}
.tab:hover{color:#12766f}
.tab.on{background:#fff;color:#12766f;font-weight:700;border-top:2px solid #17a2a2}
.content{padding:20px;flex:1}
.card{background:#fff;border-radius:12px;padding:22px;box-shadow:0 1px 6px rgba(20,40,60,.07)}
.hero{background:linear-gradient(135deg,#f8fbff,#e9f5f4)}
.hero-top{display:flex;justify-content:space-between;align-items:flex-start;gap:16px}
.hero h2{font-size:21px;color:#1b2a39}
.hero p{color:#6b7c8c;margin-top:8px;font-size:13px}
.badge{background:#12807a;color:#fff;padding:7px 14px;border-radius:6px;font-size:12px;white-space:nowrap}
.cards{display:grid;grid-template-columns:repeat(4,1fr);gap:16px;margin-top:22px}
.stat{background:#fff;border:1px solid #e6edf3;border-radius:10px;text-align:center;padding:24px 10px}
a.stat{display:block;text-decoration:none;color:inherit;transition:transform .15s,box-shadow .15s,border-color .15s;cursor:pointer}
a.stat:hover{border-color:#17a2a2;box-shadow:0 6px 18px rgba(18,128,122,.14);transform:translateY(-2px)}
.stat .n{font-size:34px;font-weight:700;color:#12807a;line-height:1.1}
.stat .t{color:#6b7c8c;margin-top:8px;font-size:13px}
.bar{display:flex;justify-content:space-between;align-items:center;margin-bottom:16px;gap:12px;flex-wrap:wrap}
.bar h3{font-size:16px;color:#1b2a39}
.count{color:#7a8b9a;font-size:13px;margin-right:10px}
.tools{display:flex;gap:10px;align-items:center;flex-wrap:wrap}
.tools form.sform{display:flex;gap:6px;align-items:center;margin:0;flex-wrap:wrap}
.tools form.sform input{width:190px;padding:7px 10px;border:1px solid #d5dfe8;border-radius:6px;font-family:inherit;font-size:13px}
.tools form.sform select{padding:7px 8px;border:1px solid #d5dfe8;border-radius:6px;font-family:inherit;font-size:13px;background:#fff;max-width:170px}
.tools form.sform input:focus,.tools form.sform select:focus{outline:none;border-color:#17a2a2}
.pager{display:flex;gap:10px;align-items:center;justify-content:flex-end;margin-top:14px;color:#7a8b9a;font-size:13px}
.meter{height:8px;background:#e8eff4;border-radius:4px;overflow:hidden;margin-top:6px;min-width:80px}
.meter i{display:block;height:100%;border-radius:4px;transition:width .3s}
.drow{display:grid;grid-template-columns:110px 1fr 60px;gap:12px;align-items:center;margin-top:10px;font-size:13px;color:#44586a}
.dlabel{text-align:right;color:#5b6b7b}
.dnum{color:#12807a;font-weight:600}
.btn{display:inline-block;padding:8px 15px;border-radius:6px;background:#12807a;color:#fff;text-decoration:none;border:none;cursor:pointer;font-size:13px;font-family:inherit}
.btn:hover{background:#0e6b66}
.btn.gray{background:#7a8b9a}.btn.gray:hover{background:#697a89}
.btn.red{background:#d9534f}.btn.red:hover{background:#c9302c}
.btn.sm{padding:5px 10px;font-size:12px}
table{width:100%;border-collapse:collapse}
th,td{padding:11px 12px;text-align:left;border-bottom:1px solid #eef2f6}
th{background:#f7fafc;color:#44586a;font-size:13px;font-weight:600}
tr:hover td{background:#fbfdfe}
td.ops{white-space:nowrap}
.empty{text-align:center;color:#9aabb8;padding:32px 0 !important}
form.f{max-width:560px;margin-top:6px}
form.f .row{margin-bottom:16px}
form.f label{display:block;color:#44586a;margin-bottom:7px;font-size:13px}
form.f label .req{color:#d9534f;margin-left:2px}
form.f label .fh{color:#9aabb8;font-weight:normal;font-size:12px;margin-left:6px}
form.f input,form.f select{width:100%;padding:10px 12px;border:1px solid #d5dfe8;border-radius:6px;font-size:14px;font-family:inherit;background:#fff;box-sizing:border-box}
form.f input:focus,form.f select:focus{outline:none;border-color:#17a2a2;box-shadow:0 0 0 3px rgba(23,162,162,.12)}
.actions{display:flex;gap:10px;margin-top:22px}
.tip{background:#f3f9f9;border-left:3px solid #17a2a2;padding:10px 14px;color:#5b6b7b;font-size:13px;border-radius:4px;margin-bottom:18px}
.footer{padding:14px 20px;color:#8a9aa8;font-size:12px;text-align:center}
.login-box{min-height:100vh;display:flex;align-items:center;justify-content:center;background:linear-gradient(135deg,#26374a,#12807a)}
.login{background:#fff;padding:38px 34px;border-radius:14px;width:360px;box-shadow:0 18px 40px rgba(0,0,0,.22)}
.login h1{font-size:20px;text-align:center;color:#1b2a39}
.login p.sub{text-align:center;color:#8a9aa8;font-size:12px;margin:8px 0 24px}
.login .row{margin-bottom:16px}
.login label{display:block;color:#44586a;margin-bottom:7px;font-size:13px}
.login input{width:100%;padding:11px 13px;border:1px solid #d5dfe8;border-radius:6px;font-size:14px;font-family:inherit}
.login input:focus{outline:none;border-color:#17a2a2;box-shadow:0 0 0 3px rgba(23,162,162,.12)}
.login button{width:100%;padding:11px;background:#12807a;color:#fff;border:none;border-radius:6px;font-size:15px;cursor:pointer;font-family:inherit}
.login button:hover{background:#0e6b66}
.err{background:#fdecea;color:#c9302c;padding:9px 12px;border-radius:6px;font-size:13px;margin-bottom:16px}
@media(max-width:900px){.cards{grid-template-columns:repeat(2,1fr)}.sidebar{width:62px}.sidebar a span.txt{display:none}.brand{font-size:0}.main{margin-left:62px}}
</style>
</head>
<body>
<aside class="sidebar">
  <div class="brand">学生信息管理系统</div>
  <nav>{{SIDEBAR}}</nav>
</aside>
<div class="main">
  <header class="topbar">
    <div class="crumb">{{CRUMB}}</div>
    <div class="userbox"><span>👤 {{USER}}</span><a class="btn gray sm" href="/logout">退出</a></div>
  </header>
  <div class="tabs">{{TABS}}</div>
  <main class="content">{{CONTENT}}</main>
  <footer class="footer">© Jack · 学生信息管理系统 {{VER}} · C++ Winsock2 HTTP Server</footer>
</div>
</body>
</html>)HTML";

static const char* kLoginPage = R"HTML(<!DOCTYPE html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>登录 - 学生信息管理系统</title>
<style>
*{box-sizing:border-box;margin:0;padding:0}
body{font-family:"Microsoft YaHei","PingFang SC",system-ui,sans-serif}
.login-box{min-height:100vh;display:flex;align-items:center;justify-content:center;background:linear-gradient(135deg,#26374a,#12807a)}
.login{background:#fff;padding:38px 34px;border-radius:14px;width:360px;box-shadow:0 18px 40px rgba(0,0,0,.22)}
.login h1{font-size:20px;text-align:center;color:#1b2a39}
.login p.sub{text-align:center;color:#8a9aa8;font-size:12px;margin:8px 0 24px}
.login .row{margin-bottom:16px}
.login label{display:block;color:#44586a;margin-bottom:7px;font-size:13px}
.login input{width:100%;padding:11px 13px;border:1px solid #d5dfe8;border-radius:6px;font-size:14px;font-family:inherit}
.login input:focus{outline:none;border-color:#17a2a2;box-shadow:0 0 0 3px rgba(23,162,162,.12)}
.login button{width:100%;padding:11px;background:#12807a;color:#fff;border:none;border-radius:6px;font-size:15px;cursor:pointer;font-family:inherit}
.login button:hover{background:#0e6b66}
.err{background:#fdecea;color:#c9302c;padding:9px 12px;border-radius:6px;font-size:13px;margin-bottom:16px}
.tip2{text-align:center;color:#9aabb8;font-size:12px;margin-top:18px}
</style>
</head>
<body>
<div class="login-box">
  <form class="login" method="post" action="/login">
    <h1>学生信息管理系统</h1>
    <p class="sub">C++ + Winsock2 · 请先登录</p>
    {{ERROR}}
    <div class="row"><label>用户名</label><input name="username" value="admin" autocomplete="username"></div>
    <div class="row"><label>密码</label><input name="password" type="password" value="" autocomplete="current-password"></div>
    <button type="submit">登 录</button>
    <p class="tip2">默认管理员：admin / 123</p>
  </form>
</div>
</body>
</html>)HTML";

// ---------------- 页面片段 ----------------
static std::string sidebarHtml(const std::string& active) {
    struct Nav { std::string key, label, href, icon; };
    static const std::vector<Nav> nav = {
        {"home",      "首页",     "/",                  "🏠"},
        {"profile",   "个人中心", "/profile",           "👤"},
        {"admins",    "系统管理", "/list?t=admins",     "⚙️"},
        {"logs",      "操作日志", "/logs",              "📝"},
        {"students",  "学生管理", "/list?t=students",   "🎓"},
        {"classes",   "班级管理", "/list?t=classes",    "🏫"},
        {"scores",    "成绩管理", "/list?t=scores",     "⭐"},
        {"stats",     "成绩统计", "/stats",             "📊"},
        {"rank",      "成绩排名", "/rank",              "🏅"},
        {"courses",   "课程管理", "/list?t=courses",    "📚"},
        {"dorms",     "宿舍管理", "/list?t=dorms",      "🛏️"},
        {"tasks",     "任务管理", "/list?t=tasks",      "🗒️"},
        {"docs",      "资料管理", "/list?t=docs",       "📄"},
        {"feedbacks", "意见反馈", "/list?t=feedbacks",  "💬"},
    };
    std::string h;
    for (const auto& n : nav) {
        h += "<a class=\"" + std::string(n.key == active ? "on" : "") + "\" href=\"" + n.href + "\">";
        h += n.icon + " <span class=\"txt\">" + n.label + "</span></a>";
    }
    return h;
}

static std::string tabsHtml(const std::string& active) {
    struct Tab { std::string label, href, key; };
    std::vector<Tab> tabs = {
        {"首页", "/", "home"},
        {"个人信息修改", "/profile", "profile"},
    };
    for (const auto& m : metas()) {
        tabs.push_back({m.title + "列表", "/list?t=" + m.key, "list:" + m.key});
        tabs.push_back({m.addLabel, "/add?t=" + m.key, "add:" + m.key});
        if (m.key == "scores") tabs.push_back({"成绩统计", "/stats", "stats"});
    }
    std::string h;
    for (const auto& t : tabs) {
        h += "<a class=\"tab" + std::string(t.key == active ? " on" : "") + "\" href=\"" + t.href + "\">" + t.label + "</a>";
    }
    return h;
}

static std::string renderShell(const std::string& active, const std::string& title,
                               const std::string& crumb, const std::string& content,
                               const std::string& user) {
    std::string p = kLayout;
    p = replaceAll(p, "{{VER}}", APP_VERSION);
    p = replaceAll(p, "{{TITLE}}", esc(title));
    p = replaceAll(p, "{{CRUMB}}", esc(crumb));
    p = replaceAll(p, "{{USER}}", esc(user));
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

static std::string renderDashboard() {
    struct Item { std::string key, label; };
    static const std::vector<Item> items = {
        {"students", "在校学生"}, {"classes", "班级信息"}, {"scores", "成绩记录"}, {"courses", "课程时段"},
        {"dorms", "宿舍记录"}, {"tasks", "任务安排"}, {"docs", "资料记录"}, {"feedbacks", "意见反馈"},
    };
    std::string cards;
    for (const auto& it : items) {
        cards += "<a class=\"stat\" href=\"/list?t=" + it.key + "\"><div class=\"n\">" + countOf(it.key) +
                 "</div><div class=\"t\">" + it.label + "</div></a>";
    }
    std::string c;
    c += "<div class=\"card hero\">";
    c += "<div class=\"hero-top\"><div><h2>欢迎使用学生信息管理系统</h2>";
    c += "<p>由原生 C++ + Winsock2 HTTP Server + 内置文本持久化引擎驱动</p></div>";
    c += "<span class=\"badge\">C++ 服务运行中</span></div>";
    c += "<div class=\"cards\">" + cards + "</div></div>";

    // 待办提醒：未完成且已逾期或 7 天内到期的任务，按紧急程度排序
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
    tc += "<div class=\"card\" style=\"margin-top:18px\"><div class=\"bar\"><h3>待办提醒</h3>";
    tc += "<div class=\"tools\"><a class=\"btn gray sm\" href=\"/list?t=tasks\">全部任务</a></div></div>";
    if (todos.empty()) {
        tc += "<div class=\"tip\">近期没有逾期或 7 天内到期的任务。</div>";
    } else {
        tc += "<table><thead><tr><th>任务</th><th>负责人</th><th>截止日期</th><th>状态</th></tr></thead><tbody>";
        size_t n = todos.size() < 6 ? todos.size() : 6;
        for (size_t i = 0; i < n; ++i) {
            const Todo& t = todos[i];
            tc += "<tr><td><a style=\"color:#12807a;font-weight:600;text-decoration:none\" href=\"/list?t=tasks\">" +
                  esc(t.name) + "</a></td>";
            tc += "<td>" + esc(t.owner) + "</td>";
            tc += "<td style=\"white-space:nowrap\">" + deadlineHtml(t.date, t.status) + "</td>";
            tc += "<td>" + esc(t.status) + "</td></tr>";
        }
        tc += "</tbody></table>";
        if (todos.size() > 6)
            tc += "<div class=\"tip\" style=\"margin-top:8px\">仅显示最紧急的 6 项，共 " +
                  std::to_string(todos.size()) + " 项，详见任务管理。</div>";
    }
    tc += "</div>";
    c += tc;
    return c;
}

// 列表查询条件：kw 全字段模糊；cls/gender 仅用于学生表精确筛选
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
        // 行结构：[0]id [1]学号 [2]姓名 [3]性别 [4]年龄 [5]班级 [6]电话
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

// 严格数值解析：整个字符串必须是数字（允许小数），空串/带单位均视为非数值
static double strictNum(const std::string& s, bool& ok) {
    if (s.empty()) { ok = false; return 0; }
    try {
        size_t used = 0;
        double v = std::stod(s, &used);
        ok = (used == s.size());
        return v;
    } catch (...) { ok = false; return 0; }
}

// 对查询结果按列排序。sortCol：-1=ID 列；>=0=业务字段序号（row[col+1]）；< -1=不排序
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
                // 空值在升/降序下都排到最后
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
            return ia < ib;  // 平局始终按 ID 升序，保证顺序确定
        });
}

// 筛选条件对应的 URL 查询串片段（含前导 &），供分页/条数/导出链接复用
// 班级名称归一化：把“计算机科学与技术2601/计科2601”“软件工程2601/软工2601”
// 等不同写法归并为“专业简称 + 末尾班号”，用于班级表与学生表的关联核对。
static std::string classKey(const std::string& s) {
    std::string digits;
    for (int i = (int)s.size() - 1; i >= 0; --i) {
        char ch = s[(size_t)i];
        if (ch >= '0' && ch <= '9') digits = std::string(1, ch) + digits;
        else if (!digits.empty()) break;  // 只取末尾连续数字段
    }
    std::string major;
    if (s.find("计算机") != std::string::npos || s.find("计科") != std::string::npos) major = "计科";
    else if (s.find("软件") != std::string::npos || s.find("软工") != std::string::npos) major = "软工";
    else if (s.find("人工智能") != std::string::npos || s.find("智能") != std::string::npos) major = "人工智能";
    else if (s.find("微电子") != std::string::npos) major = "微电子";
    else if (s.find("机器人") != std::string::npos) major = "机器人";
    else if (s.find("通信") != std::string::npos) major = "通信";
    else if (s.find("电子") != std::string::npos) major = "电子";
    else return trim(s);  // 识别不出的专业不做归并，保留原值走精确匹配
    return major + digits;
}

// 判断一名学生的班级文本是否属于某个班级行。
// 班级行：[0]id [1]班级号 [2]班级名称 [3]班主任 [4]人数
static bool classMatches(const std::vector<std::string>& cr, const std::string& stuCls) {
    if (stuCls.empty() || cr.size() < 3) return false;
    const std::string& no = cr[1];
    const std::string& name = cr[2];
    if ((!no.empty() && stuCls == no) || (!name.empty() && stuCls == name)) return true;
    if (!name.empty()) {
        std::string a = classKey(name);
        std::string b = classKey(stuCls);
        // 归一结果必须带数字班号且相同，避免空专业被错误合并
        bool aHasDigit = a.find_first_of("0123456789") != std::string::npos;
        if (aHasDigit && a == b) return true;
    }
    return false;
}

// 实时统计某个班级下的学生人数（按学生表“班级”列匹配）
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
                // 姓名作为“成绩档案”入口
                rows += "<td><a href=\"/stu_detail?sid=" + urlEncode(row[1]) +
                        "\" style=\"color:#12807a;font-weight:600;text-decoration:none\">" + esc(v) + "</a></td>";
            } else if (m.key == "tasks" && j == 1) {
                // 截止日期（row[2]）+ 状态（row[3]）逾期徽标
                std::string st = row.size() > 3 ? row[3] : "";
                rows += "<td style=\"white-space:nowrap\">" + deadlineHtml(v, st) + "</td>";
            } else if (m.key == "classes" && j == 3) {
                // 班级人数：保留手填值，并展示按学生表实时统计的实际人数
                int actual = countStudentsInClass(row);
                bool digitsOnly = !v.empty();
                for (char ch : v) if (ch < '0' || ch > '9') digitsOnly = false;
                bool mismatch = digitsOnly && std::atoi(v.c_str()) != actual;
                rows += "<td style=\"white-space:nowrap\">" + esc(v);
                rows += "<div style=\"font-size:12px;color:" +
                         std::string(mismatch ? "#d9534f" : "#9aabb8") + "\">实际在读 " +
                         std::to_string(actual) + " 人" +
                         (mismatch ? "（与填写人数不一致）" : "") + "</div></td>";
            } else {
                rows += "<td>" + esc(v) + "</td>";
            }
        }
        rows += "<td class=\"ops\"><a class=\"btn gray sm\" href=\"/add?t=" + m.key + "&id=" + esc(row[0]) + "\">编辑</a> ";
        rows += "<a class=\"btn red sm\" href=\"/del?t=" + m.key + "&id=" + esc(row[0]) +
                "\" onclick=\"return confirm('确定要删除这条记录吗？')\">删除</a></td></tr>";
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
    std::string fq = filterQuery(m, f);  // 已包含 kw / cls / gender
    std::string psq = "&ps=" + std::to_string(pageSize);
    std::string sq;  // 排序参数片段
    if (sortCol >= -1)
        sq = "&sort=" + std::to_string(sortCol) + "&dir=" + (sortDesc ? "desc" : "asc");
    auto sortUrl = [&](int col) {
        bool toDesc = (sortCol == col && !sortDesc);  // 同列再点：升转降；换列默认升
        return q + fq + "&ps=" + std::to_string(pageSize) + "&page=1&sort=" +
               std::to_string(col) + "&dir=" + (toDesc ? "desc" : "asc");
    };
    auto sortArrow = [&](int col) -> std::string {
        if (sortCol != col) return "";
        return sortDesc ? " ▼" : " ▲";
    };

    // 可点击排序的表头（含 ID 列）
    const std::string thStyle = "color:inherit;text-decoration:none;white-space:nowrap";
    std::string head;
    head += "<th><a style=\"" + thStyle + "\" href=\"" + sortUrl(-1) + "\">ID" + sortArrow(-1) + "</a></th>";
    for (size_t j = 0; j < m.fields.size(); ++j) {
        int col = (int)j;
        head += "<th><a style=\"" + thStyle + "\" href=\"" + sortUrl(col) + "\">" +
                esc(m.fields[j]) + sortArrow(col) + "</a></th>";
    }

    // 每页条数切换（保留搜索关键字，切换后回到第 1 页）
    std::string sizeSwitch;
    sizeSwitch += "<span>每页 ";
    const int sizes[3] = {10, 20, 50};
    for (int sz : sizes) {
        if (sz == pageSize)
            sizeSwitch += "<b style=\"color:#12807a;margin:0 2px\">" + std::to_string(sz) + "</b>";
        else
            sizeSwitch += "<a style=\"margin:0 2px;text-decoration:none;color:#5b6b7b\" href=\"" +
                          q + fq + sq + "&ps=" + std::to_string(sz) + "&page=1\">" + std::to_string(sz) + "</a>";
    }
    sizeSwitch += " 条</span>";

    std::string pageBtns;
    pageBtns += "<span>第 " + std::to_string(page) + " / " + std::to_string(pages) + " 页，共 " +
                std::to_string(total) + " 条</span>";
    if (page > 1) pageBtns += "<a class=\"btn gray sm\" href=\"" + q + fq + sq + psq + "&page=" + std::to_string(page - 1) + "\">上一页</a>";
    if (page < pages) pageBtns += "<a class=\"btn gray sm\" href=\"" + q + fq + sq + psq + "&page=" + std::to_string(page + 1) + "\">下一页</a>";

    std::string pager;
    pager += "<div class=\"pager\" style=\"justify-content:space-between;flex-wrap:wrap\">";
    pager += sizeSwitch;
    pager += "<div style=\"display:flex;gap:10px;align-items:center;flex-wrap:wrap\">" + pageBtns + "</div>";
    pager += "</div>";

    std::string c;
    c += "<div class=\"card\"><div class=\"bar\"><h3>" + esc(m.title) + "列表</h3>";
    c += "<div class=\"tools\">";
    // 学生表额外提供班级、性别精确筛选（班级选项取学生表实际出现过的值，兼容历史简称）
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
    if (hasFilter) c += "<a class=\"btn gray sm\" href=\"" + q + "\">清空条件</a>";
    c += "</form>";
    c += "<a class=\"btn gray sm\" href=\"/export?t=" + m.key + fq + sq + "\">导出 CSV</a>";
    c += "<a class=\"btn\" href=\"/add?t=" + m.key + "\">" + esc(m.addLabel) + "</a>";
    c += "</div></div>";
    c += "<table><thead><tr>" + head + "<th>操作</th></tr></thead><tbody>" + rows + "</tbody></table>";
    c += pager;
    c += "</div>";
    return c;
}

// CSV 导出（带 UTF-8 BOM，Excel 打开中文不乱码）；只导出符合当前搜索/筛选的行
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

// 表单数据（新增 / 编辑 / 校验失败回填 都用它）
struct FormData {
    bool editing = false;
    std::string id;
    std::vector<std::string> vals;  // 与 m.fields 一一对应
    std::string err;
};

// 定义在后面的“表单校验”区，这里先声明供 renderForm 使用
static bool isRequired(const std::string& key, size_t i, bool editing);
static std::string fieldHint(const std::string& key, size_t i);
static std::string fieldOptions(const std::string& key, size_t i, const std::string& cur);
static bool isSelectField(const std::string& key, size_t i);

static std::string renderForm(const TableMeta& m, const FormData& fd) {
    std::string c;
    c += "<div class=\"card\"><div class=\"bar\"><h3>" +
         (fd.editing ? ("编辑" + m.title) : m.addLabel) + "</h3></div>";
    if (!fd.err.empty())
        c += "<div class=\"tip\" style=\"border-left-color:#d9534f;background:#fdecea;color:#c9302c\">" +
             esc(fd.err) + "</div>";
    else if (!fd.editing)
        c += "<div class=\"tip\">带 * 的字段建议填写完整，保存后会写入 data/stu.db</div>";
    c += "<form class=\"f\" method=\"post\" action=\"/save\">";
    c += "<input type=\"hidden\" name=\"t\" value=\"" + m.key + "\">";
    c += "<input type=\"hidden\" name=\"id\" value=\"" + esc(fd.id) + "\">";
    for (size_t i = 0; i < m.fields.size(); ++i) {
        std::string v = (i < fd.vals.size()) ? fd.vals[i] : "";
        if (m.key == "admins" && i == 1) v = "";  // 密码不回显
        bool req = isRequired(m.key, i, fd.editing);
        std::string hint = fieldHint(m.key, i);
        c += "<div class=\"row\"><label>" + esc(m.fields[i]);
        if (req) c += "<span class=\"req\">*</span>";
        if (!hint.empty()) c += "<span class=\"fh\">" + esc(hint) + "</span>";
        c += "</label>";
        std::string fid = "f" + std::to_string(i);
        if (isSelectField(m.key, i)) {
            c += "<select name=\"" + fid + "\" id=\"" + fid + "\">";
            c += fieldOptions(m.key, i, v);
            c += "</select>";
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
    c += "<div class=\"actions\"><button class=\"btn\" type=\"submit\">保存</button>";
    c += "<a class=\"btn gray\" href=\"/list?t=" + m.key + "\">返回列表</a></div>";
    if (m.key == "scores") {
        // 选择学号后自动把对应姓名带到姓名框（仅在手动切换时触发，不覆盖编辑回显）
        c += "<script>(function(){var s=document.getElementById('f0'),n=document.getElementById('f1');"
             "if(!s||!n)return;s.addEventListener('change',function(){var o=s.options[s.selectedIndex];"
             "if(o&&o.getAttribute('data-name'))n.value=o.getAttribute('data-name');});})();</script>";
    }
    c += "</form></div>";
    return c;
}

// ---------------- 表单校验与填写提示 ----------------
static size_t utf8Len(const std::string& s) {  // 按 UTF-8 字符计数，避免一个汉字算 3 字节
    size_t n = 0;
    for (unsigned char c : s) if ((c & 0xC0) != 0x80) ++n;
    return n;
}

static bool isInteger(const std::string& s) {
    if (s.empty()) return false;
    size_t i = 0;
    if (s[0] == '-' || s[0] == '+') i = 1;
    if (i == s.size()) return false;
    for (; i < s.size(); ++i) if (s[i] < '0' || s[i] > '9') return false;
    return true;
}

static bool isDecimal(const std::string& s) {
    if (s.empty()) return false;
    bool dot = false;
    size_t i = 0;
    if (s[0] == '-' || s[0] == '+') i = 1;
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
    if (s.empty()) return true;  // 电话允许留空
    int digits = 0;
    for (char c : s) {
        if (c >= '0' && c <= '9') ++digits;
        else if (c != '-' && c != '+' && c != ' ') return false;
    }
    return digits >= 6 && digits <= 15;
}

// 字段是否必填（editing 仅影响“编辑管理员时密码可留空”）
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

// 下拉选项：返回 <option> 列表；cur 为当前值，匹配不到时补一个“当前值”避免编辑丢数据
static std::string fieldOptions(const std::string& key, size_t i, const std::string& cur) {
    struct Opt { std::string value, text, dataName; };
    std::vector<Opt> opts;
    if (key == "students" && i == 4) {
        // classes 行：[0]id [1]班级号 [2]班级名称 [3]班主任 [4]人数
        for (const auto& r : g_tables["classes"].rows) {
            if (r.size() <= 2) continue;
            std::string no = r.size() > 1 ? r[1] : "";
            opts.push_back({r[2], no.empty() ? r[2] : (r[2] + "（" + no + "）"), ""});
        }
    } else if (key == "scores" && i == 0) {
        // students 行：[0]id [1]学号 [2]姓名 ...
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

// 保存前业务校验，返回第一条错误；返回空串表示通过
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

    // 通用长度保护（按字符数）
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

// ---------------- 成绩统计 ----------------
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

static std::string barHtml(double pct, const char* color = "#12807a") {
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    return std::string("<div class=\"meter\"><i style=\"width:") + fmt1(pct) + "%;background:" + color + "\"></i></div>";
}

static std::string statsTable(const std::string& title, const std::map<std::string, StatGroup>& groups,
                              const std::string& colName, bool withBar) {
    std::string h;
    h += "<div class=\"card\" style=\"margin-top:18px\"><div class=\"bar\"><h3>" + esc(title) + "</h3></div>";
    h += "<table><thead><tr><th>" + esc(colName) + "</th><th>记录数</th><th>平均分</th><th>最高</th><th>最低</th><th>及格率</th></tr></thead><tbody>";
    if (groups.empty()) {
        h += "<tr><td class=\"empty\" colspan=\"6\">暂无成绩数据</td></tr>";
    }
    for (const auto& kv : groups) {
        const StatGroup& g = kv.second;
        h += "<tr><td>" + esc(kv.first) + "</td><td>" + std::to_string(g.vals.size()) + "</td>";
        h += "<td>" + fmt1(g.avg()) + (withBar ? barHtml(g.avg()) : "") + "</td>";
        h += "<td>" + fmt1(g.maxv()) + "</td><td>" + fmt1(g.minv()) + "</td>";
        h += "<td>" + fmt1(g.passRate()) + "%" + (withBar ? barHtml(g.passRate(), "#d9822b") : "") + "</td></tr>";
    }
    h += "</tbody></table></div>";
    return h;
}

static std::string renderStats() {
    // 学号 -> 班级（学生行：[0]=ID [1]=学号 [2]=姓名 [3]=性别 [4]=年龄 [5]=班级 [6]=电话）
    std::map<std::string, std::string> stuClass;
    for (const auto& r : g_tables["students"].rows)
        if (r.size() > 5) stuClass[r[1]] = r[5];

    std::map<std::string, StatGroup> byClass, byCourse;
    StatGroup all;
    int unmatched = 0;
    const Table& sc = g_tables["scores"];
    for (const auto& r : sc.rows) {
        // 行结构：[0]=ID [1]=学号 [2]=姓名 [3]=课程 [4]=成绩
        if (r.size() < 5) continue;
        double v = 0;
        bool ok = false;
        try {
            size_t used = 0;
            v = std::stod(r[4], &used);
            ok = used > 0;
        } catch (...) { ok = false; }
        if (!ok) continue;
        auto it = stuClass.find(r[1]);
        std::string cls = "（学号未匹配）";
        if (it != stuClass.end() && !it->second.empty()) cls = it->second;
        else ++unmatched;
        byClass[cls].vals.push_back(v);
        if (!r[3].empty()) byCourse[r[3]].vals.push_back(v);
        all.vals.push_back(v);
    }

    // 分数段分布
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
    cards += "<div class=\"stat\"><div class=\"n\">" + std::to_string(all.vals.size()) + "</div><div class=\"t\">成绩记录</div></div>";
    cards += "<div class=\"stat\"><div class=\"n\">" + fmt1(all.avg()) + "</div><div class=\"t\">总平均分</div></div>";
    cards += "<div class=\"stat\"><div class=\"n\">" + fmt1(all.passRate()) + "%</div><div class=\"t\">总及格率</div></div>";
    cards += "<div class=\"stat\"><div class=\"n\">" + std::to_string(unmatched) + "</div><div class=\"t\">学号未匹配</div></div>";
    cards += "</div>";

    std::string dist;
    dist += "<div class=\"card\" style=\"margin-top:18px\"><div class=\"bar\"><h3>分数段分布</h3></div>";
    for (int i = 0; i < 5; ++i) {
        double pct = 100.0 * buckets[i] / maxB;
        dist += "<div class=\"drow\"><span class=\"dlabel\">" + std::string(bucketName[i]) + "</span>";
        dist += barHtml(pct, "#12807a");
        dist += "<span class=\"dnum\">" + std::to_string(buckets[i]) + " 人</span></div>";
    }
    dist += "</div>";

    std::string c;
    c += "<div class=\"card hero\"><div class=\"hero-top\"><div><h2>成绩统计分析</h2>";
    c += "<p>按班级 / 按课程统计平均分、最高最低分与及格率，成绩为数值时自动计入</p></div>";
    c += "<span class=\"badge\">C++ 实时计算</span></div>";
    c += cards;
    c += "</div>";
    c += statsTable("按班级统计", byClass, "班级", true);
    c += statsTable("按课程统计", byCourse, "课程", false);
    c += dist;
    return c;
}

// 学生成绩排名榜：按学号聚合数值成绩，计算平均分/总分/门数，支持按班级筛选
static std::string renderRank(const std::string& clsFilter) {
    struct RankRow {
        std::string sid, name, cls;
        int cnt = 0;
        double sum = 0, mx = 0;
    };

    // 学号 -> 学生表中的姓名/班级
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
        if (a.sid.empty()) {
            a.sid = r[1];
            a.name = r[2];  // 成绩表里的姓名作为兜底
            a.mx = v;
        }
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

    double topAvg = 0, sumAvg = 0;
    if (!rows.empty()) {
        topAvg = rows.front().sum / rows.front().cnt;
        for (const auto& a : rows) sumAvg += a.sum / a.cnt;
    }

    std::string cards;
    cards += "<div class=\"cards\">";
    cards += "<div class=\"stat\"><div class=\"n\">" + std::to_string(rows.size()) + "</div><div class=\"t\">上榜学生</div></div>";
    cards += "<div class=\"stat\"><div class=\"n\">" + (rows.empty() ? "--" : fmt1(topAvg)) + "</div><div class=\"t\">最高平均分</div></div>";
    cards += "<div class=\"stat\"><div class=\"n\">" + (rows.empty() ? "--" : fmt1(sumAvg / rows.size())) + "</div><div class=\"t\">平均分之均值</div></div>";
    cards += "<div class=\"stat\"><div class=\"n\">" + std::to_string(scoreCount) + "</div><div class=\"t\">计入成绩条数</div></div>";
    cards += "</div>";

    std::string opts = "<option value=\"\">全部班级</option>";
    for (const auto& cn : classSet)
        opts += "<option value=\"" + esc(cn) + "\"" + (cn == clsFilter ? " selected" : "") + ">" + esc(cn) + "</option>";
    if (!clsFilter.empty() && classSet.find(clsFilter) == classSet.end())
        opts += "<option value=\"" + esc(clsFilter) + "\" selected>" + esc(clsFilter) + "</option>";

    std::string trs;
    if (rows.empty()) {
        trs = "<tr><td class=\"empty\" colspan=\"8\">该班级暂无可统计的数值成绩</td></tr>";
    } else {
        int rank = 0;
        for (size_t i = 0; i < rows.size(); ++i) {
            const RankRow& a = rows[i];
            double avg = a.sum / a.cnt;
            bool sameAsPrev = false;
            if (i > 0) {
                double prevAvg = rows[i - 1].sum / rows[i - 1].cnt;
                double diff = avg - prevAvg;
                if (diff < 0) diff = -diff;
                sameAsPrev = diff <= 1e-9;
            }
            if (i == 0 || !sameAsPrev)
                rank = (int)i + 1;  // 与上一名平均分不同才更新名次，同分并列
            std::string medal = (rank == 1) ? " 🥇" : (rank == 2) ? " 🥈" : (rank == 3) ? " 🥉" : "";
            std::string avgColor = avg < 60 ? "#d9534f" : "#12807a";
            trs += "<tr>";
            trs += "<td style=\"font-weight:700;white-space:nowrap\">" + std::to_string(rank) + medal + "</td>";
            trs += "<td>" + esc(a.sid) + "</td>";
            trs += "<td><a style=\"color:#12807a;font-weight:600;text-decoration:none\" href=\"/stu_detail?sid=" +
                   urlEncode(a.sid) + "\">" + esc(a.name) + "</a></td>";
            trs += "<td>" + esc(a.cls) + "</td>";
            trs += "<td>" + std::to_string(a.cnt) + "</td>";
            trs += "<td>" + fmt1(a.sum) + "</td>";
            trs += "<td style=\"color:" + avgColor + ";font-weight:700\">" + fmt1(avg) + "</td>";
            trs += "<td>" + fmt1(a.mx) + "</td>";
            trs += "</tr>";
        }
    }

    std::string c;
    c += "<div class=\"card hero\"><div class=\"hero-top\"><div><h2>学生成绩排名榜</h2>";
    c += "<p>按平均分降序排列，同分并列；仅统计可解析为数字的成绩，点击姓名可查看成绩档案。</p></div>";
    c += "<form class=\"sform\" method=\"get\" action=\"/rank\"><select name=\"cls\" onchange=\"this.form.submit()\">" +
         opts + "</select>";
    if (!clsFilter.empty())
        c += "<a class=\"btn gray sm\" href=\"/rank\">清空</a>";
    c += "</form></div>" + cards + "</div>";

    c += "<div class=\"card\" style=\"margin-top:18px\"><div class=\"bar\"><h3>排名明细</h3>";
    c += "<div class=\"tools\"><a class=\"btn gray sm\" href=\"/stats\">成绩统计分析</a></div></div>";
    c += "<table><thead><tr><th>名次</th><th>学号</th><th>姓名</th><th>班级</th>"
            "<th>课程数</th><th>总分</th><th>平均分</th><th>最高分</th></tr></thead>";
    c += "<tbody>" + trs + "</tbody></table></div>";
    return c;
}

static std::string renderProfile(const std::string& user, const std::string& msg) {
    std::string c;
    c += "<div class=\"card\"><div class=\"bar\"><h3>个人信息修改</h3></div>";
    c += "<div class=\"tip\">当前登录账号：" + esc(user) + "　修改密码后需要重新登录。</div>";
    if (!msg.empty()) c += "<div class=\"tip\" style=\"border-left-color:#d9534f;background:#fdecea;color:#c9302c\">" + esc(msg) + "</div>";
    c += "<form class=\"f\" method=\"post\" action=\"/profile\">";
    c += "<div class=\"row\"><label>原密码</label><input type=\"password\" name=\"oldpwd\" required></div>";
    c += "<div class=\"row\"><label>新密码</label><input type=\"password\" name=\"newpwd\" required></div>";
    c += "<div class=\"row\"><label>确认新密码</label><input type=\"password\" name=\"confirm\" required></div>";
    c += "<div class=\"actions\"><button class=\"btn\" type=\"submit\">保存修改</button></div>";
    c += "</form></div>";
    c += "<div class=\"card\" style=\"margin-top:18px\"><div class=\"bar\"><h3>数据备份</h3></div>";
    c += "<div class=\"tip\">全部数据保存在服务器的 data/stu.db 文件中，建议定期下载备份；也可以直接复制该文件或 data/stu.db.bak。</div>";
    c += "<a class=\"btn\" href=\"/backup\">下载数据备份 (.db)</a></div>";
    return c;
}

static std::string renderLogs(const std::string& fUser, const std::string& fAction,
                             const std::string& fKw) {
    std::vector<std::vector<std::string>> all;
    std::ifstream f(LOG_FILE, std::ios::binary);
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

    // 倒序读取后按 用户 / 动作类型 / 关键字 过滤
    std::string lu = toLower(fUser);
    std::string lk = toLower(fKw);
    std::vector<std::vector<std::string>> rows;
    for (int i = (int)all.size() - 1; i >= 0; --i) {
        const auto& col = all[(size_t)i];
        std::string user = col.size() > 1 ? col[1] : "";
        std::string action = col.size() > 2 ? col[2] : "";
        if (!lu.empty() && toLower(user).find(lu) == std::string::npos) continue;
        if (!fAction.empty() && action != fAction) continue;
        if (!lk.empty()) {
            std::string whole;
            for (const auto& c : col) { whole += c; whole += " "; }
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
            trs += "<td" + std::string(j == 3 ? "" : " style=\"white-space:nowrap\"") + ">" + esc(v) + "</td>";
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
        : ("最近 " + std::to_string(shown) + " 条（最多 " + std::to_string(MAX_SHOW) + " 条）");

    std::string c;
    c += "<div class=\"card\"><div class=\"bar\"><h3>操作日志</h3>";
    c += "<div class=\"tools\"><span class=\"count\">" + countText + "</span>";
    c += "<a class=\"btn gray sm\" href=\"/logs\">刷新</a></div></div>";

    c += "<form class=\"sform\" method=\"get\" action=\"/logs\" style=\"margin-bottom:14px\">";
    c += "<input name=\"u\" value=\"" + esc(fUser) + "\" placeholder=\"用户名\">";
    c += "<select name=\"action\">" + actionOpts + "</select>";
    c += "<input name=\"q\" value=\"" + esc(fKw) + "\" placeholder=\"关键字（详情/用户等）\">";
    c += "<button class=\"btn gray sm\" type=\"submit\">筛选</button>";
    if (filtering) c += "<a class=\"btn gray sm\" href=\"/logs\">清空条件</a>";
    c += "</form>";

    c += "<table><thead><tr><th>时间</th><th>用户</th><th>操作</th><th>详情</th></tr></thead>";
    c += "<tbody>" + trs + "</tbody></table>";
    if (matched > MAX_SHOW)
        c += "<div class=\"tip\" style=\"margin-top:8px\">匹配结果较多，仅展示最近的 " +
             std::to_string(MAX_SHOW) + " 条，请用条件缩小范围。</div>";
    c += "</div>";
    return c;
}

// 学生成绩档案：基本信息 + 该学号全部成绩与简单统计
static std::string renderStudentDetail(const std::string& sid) {
    const std::vector<std::string>* stu = nullptr;
    for (const auto& r : g_tables["students"].rows) {
        if (r.size() > 1 && r[1] == sid) { stu = &r; break; }
    }
    if (!stu) {
        std::string c = "<div class=\"card\"><div class=\"tip\">未找到学号为「" + esc(sid) + "」的学生。</div>";
        c += "<a class=\"btn\" href=\"/list?t=students\">返回学生列表</a></div>";
        return c;
    }
    auto sv = [&](size_t i) -> std::string { return i < stu->size() ? (*stu)[i] : ""; };

    struct Info { std::string label, value; };
    std::vector<Info> infos = {
        {"学号", sv(1)}, {"姓名", sv(2)}, {"性别", sv(3)},
        {"年龄", sv(4)}, {"班级", sv(5)}, {"联系电话", sv(6)},
    };
    std::string infoRows;
    for (size_t i = 0; i < infos.size(); i += 2) {
        infoRows += "<tr>";
        for (size_t k = i; k < i + 2 && k < infos.size(); ++k) {
            infoRows += "<th style=\"width:90px;background:#f7fafc\">" + esc(infos[k].label) + "</th>";
            infoRows += "<td style=\"width:220px\">" + esc(infos[k].value) + "</td>";
        }
        if (i + 1 >= infos.size()) { infoRows += "<th></th><td></td>"; }
        infoRows += "</tr>";
    }

    int cnt = 0, fail = 0;
    double sum = 0, mx = 0, mn = 0;
    bool hasNum = false;
    std::string scoreRows;
    int shown = 0;
    for (const auto& r : g_tables["scores"].rows) {
        if (r.size() < 5 || r[1] != sid) continue;
        ++shown;
        std::string course = r[3], score = r[4];
        std::string badge;
        double v = 0;
        bool numeric = !score.empty();
        if (numeric) {
            try { size_t used = 0; v = std::stod(score, &used); numeric = used > 0; }
            catch (...) { numeric = false; }
        }
        if (numeric) {
            ++cnt; sum += v;
            if (!hasNum) { mx = mn = v; hasNum = true; }
            if (v > mx) mx = v;
            if (v < mn) mn = v;
            if (v < 60) { ++fail; badge = "<span style=\"color:#d9534f;font-weight:600\">不及格</span>"; }
            else badge = "<span style=\"color:#12807a;font-weight:600\">及格</span>";
        } else if (score.empty()) {
            badge = "<span style=\"color:#9aabb8\">未录入</span>";
        }
        scoreRows += "<tr><td>" + esc(course) + "</td><td>" + esc(score) + "</td><td>" + badge + "</td></tr>";
    }
    if (shown == 0)
        scoreRows = "<tr><td class=\"empty\" colspan=\"3\">该学生暂无成绩记录</td></tr>";

    std::string avg = cnt ? fmt1(sum / cnt) : "--";
    std::string maxS = hasNum ? fmt1(mx) : "--";
    std::string minS = hasNum ? fmt1(mn) : "--";

    std::string cards;
    cards += "<div class=\"cards\">";
    cards += "<div class=\"stat\"><div class=\"n\">" + std::to_string(shown) + "</div><div class=\"t\">成绩记录</div></div>";
    cards += "<div class=\"stat\"><div class=\"n\">" + avg + "</div><div class=\"t\">平均分</div></div>";
    cards += "<div class=\"stat\"><div class=\"n\">" + maxS + "</div><div class=\"t\">最高分</div></div>";
    cards += "<div class=\"stat\"><div class=\"n\"" + std::string(fail ? " style=\"color:#d9534f\"" : "") + ">" +
             std::to_string(fail) + "</div><div class=\"t\">不及格门数</div></div>";
    cards += "</div>";

    std::string c;
    c += "<div class=\"card\"><div class=\"bar\"><h3>学生档案 · " + esc(sv(2)) + "</h3>";
    c += "<div class=\"tools\">";
    c += "<a class=\"btn gray sm\" href=\"/add?t=students&id=" + esc(sv(0)) + "\">编辑信息</a>";
    c += "<a class=\"btn gray sm\" href=\"/list?t=students\">返回列表</a>";
    c += "</div></div>";
    c += "<table style=\"margin-bottom:8px\"><tbody>" + infoRows + "</tbody></table>";
    c += "</div>";
    c += "<div class=\"card\" style=\"margin-top:18px\"><div class=\"bar\"><h3>成绩记录</h3></div>";
    c += cards;
    c += "<table style=\"margin-top:18px\"><thead><tr><th>课程</th><th>成绩</th><th>状态</th></tr></thead>";
    c += "<tbody>" + scoreRows + "</tbody></table></div>";
    return c;
}

// ---------------- HTTP ----------------
struct Request {
    std::string method, path, rawQuery, body;
    std::map<std::string, std::string> headers, query, form, cookies;
};

struct Response {
    int status = 200;
    std::string contentType = "text/html; charset=utf-8";
    std::string body;
    std::vector<std::string> extraHeaders;
};

static std::string buildResponse(const Response& r) {
    std::ostringstream o;
    o << "HTTP/1.1 " << r.status << " "
      << (r.status == 200 ? "OK" : r.status == 302 ? "Found" : r.status == 404 ? "Not Found" : "Error")
      << "\r\n";
    o << "Content-Type: " << r.contentType << "\r\n";
    o << "Content-Length: " << r.body.size() << "\r\n";
    o << "Connection: close\r\nCache-Control: no-store\r\n";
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

// ---------------- 业务路由（全程持有 g_mu） ----------------
static Response route(Request& req) {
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

    if (user.empty()) return redirect("/login");

    // 首页
    if (req.path == "/" || req.path == "/index.html") {
        Response r;
        r.body = renderShell("home", "首页", "首页 / 数据总览", renderDashboard(), user);
        return r;
    }

    // 个人中心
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
                        if (row[2] != oldp) { msg = "原密码不正确"; }
                        else { row[2] = np; found = true; }
                        break;
                    }
                }
                if (found && msg.empty()) {
                    saveLocked();
                    auditLocked(user, "修改密码", "");
                    g_sessions.clear();  // 强制重新登录
                    Response r = redirect("/login");
                    r.extraHeaders.push_back("Set-Cookie: SID=; Path=/; Max-Age=0");
                    return r;
                }
            }
            Response r;
            r.body = renderShell("profile", "个人信息修改", "个人中心 / 修改密码", renderProfile(user, msg), user);
            return r;
        }
        Response r;
        r.body = renderShell("profile", "个人信息修改", "个人中心 / 修改密码", renderProfile(user, ""), user);
        return r;
    }

    // 列表（支持搜索 kw 与分页 page）
    if (req.path == "/list") {
        const TableMeta* m = findMeta(get(req.query, "t"));
        if (!m) { Response r; r.body = renderShell("home", "错误", "错误", "<div class=\"card\">未知的数据表</div>", user); return r; }
        RowFilter rf;
        rf.kw = trim(get(req.query, "kw"));
        rf.cls = trim(get(req.query, "cls"));
        rf.gender = trim(get(req.query, "gender"));
        int page = std::atoi(get(req.query, "page", "1").c_str());
        int ps = std::atoi(get(req.query, "ps", "10").c_str());
        if (ps != 10 && ps != 20 && ps != 50) ps = 10;  // 只允许固定档位
        int sortCol = -99;
        std::string sortStr = get(req.query, "sort");
        if (!sortStr.empty()) sortCol = std::atoi(sortStr.c_str());
        bool sortDesc = get(req.query, "dir") == "desc";
        Response r;
        r.body = renderShell(m->key, m->title, m->title + " / 列表",
                             renderList(*m, rf, page, ps, sortCol, sortDesc), user);
        return r;
    }

    // 导出 CSV（跟随当前搜索/筛选）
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

    // 学生成绩档案
    if (req.path == "/stu_detail") {
        std::string sid = get(req.query, "sid");
        Response r;
        r.body = renderShell("students", "学生档案", "学生管理 / 成绩档案", renderStudentDetail(sid), user);
        return r;
    }

    // 成绩统计
    if (req.path == "/stats") {
        Response r;
        r.body = renderShell("stats", "成绩统计", "成绩管理 / 统计分析", renderStats(), user);
        return r;
    }

    // 成绩排名榜
    if (req.path == "/rank") {
        std::string cls = trim(get(req.query, "cls"));
        Response r;
        r.body = renderShell("rank", "成绩排名", "成绩管理 / 排名榜", renderRank(cls), user);
        return r;
    }

    // 操作日志（可按用户/动作/关键字筛选）
    if (req.path == "/logs") {
        std::string lu = trim(get(req.query, "u"));
        std::string la = trim(get(req.query, "action"));
        std::string lq = trim(get(req.query, "q"));
        Response r;
        r.body = renderShell("logs", "操作日志", "系统管理 / 操作日志", renderLogs(lu, la, lq), user);
        return r;
    }

    // 数据备份下载（每次保存都已落盘，直接读当前库文件）
    if (req.path == "/backup") {
        std::ifstream bf(DB_FILE, std::ios::binary);
        std::ostringstream bss;
        bss << bf.rdbuf();
        Response r;
        r.contentType = "application/octet-stream";
        r.extraHeaders.push_back("Content-Disposition: attachment; filename=\"stu_backup_" + today() + ".db\"");
        r.body = bss.str();
        return r;
    }

    // 添加 / 编辑表单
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
                             m->title + " / " + (fd.editing ? "编辑" : "添加"), renderForm(*m, fd), user);
        return r;
    }

    // 保存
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

        // 统一业务校验（必填、格式、范围、唯一、关联存在性、跨字段）
        std::string verr = validateRecord(*m, vals, idStr);
        if (!verr.empty()) {
            fd.err = verr;
            Response r;
            r.body = renderShell(fd.editing ? ("list:" + m->key) : ("add:" + m->key), m->title,
                                 m->title + " / " + (fd.editing ? "编辑" : "添加"), renderForm(*m, fd), user);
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
                    if (m->key == "admins" && i == 1 && vals[i].empty()) continue;  // 密码留空则不改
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

    // 删除
    if (req.path == "/del") {
        const TableMeta* m = findMeta(get(req.query, "t"));
        if (!m) return redirect("/");
        std::string id = get(req.query, "id");
        auto& rows = g_tables[m->key].rows;

        // 班级删除保护：仍有学生关联时拒绝删除，避免产生无班级学生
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
                    card += "<div class=\"tip\" style=\"border-left-color:#d9534f;background:#fdecea;color:#c9302c\">班级「" +
                            esc(cname) + "」下仍有 <b>" + std::to_string(cnt) +
                            "</b> 名学生，不能删除。请先把这些学生调整到其他班级后再操作。</div>";
                    if (!names.empty())
                        card += "<div class=\"tip\">关联学生例如：" + names + (cnt > shown ? " 等" : "") + "</div>";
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
    r.body = renderShell("home", "404", "404", "<div class=\"card\">页面不存在，<a href=\"/\">返回首页</a></div>", user);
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

// 双击 exe 启动失败时停住控制台，避免黑窗一闪而过看不到原因；
// 带 --no-browser 的命令行/自动化运行不等待输入。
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

    ensureDir("data");
    try {
        std::lock_guard<std::mutex> lk(g_mu);
        for (const auto& m : metas()) g_tables[m.key] = Table{};
        // 主库丢失但有备份时自动恢复
        if (!fileExists(DB_FILE) && fileExists(DB_BAK)) CopyFileA(DB_BAK, DB_FILE, FALSE);
        bool exists = fileExists(DB_FILE);
        if (exists) loadLocked();
        bool adminsEmpty = g_tables["admins"].rows.empty();
        if (!exists || adminsEmpty) {
            if (!exists) seedLocked();
            else g_tables["admins"].rows.push_back({"1", "admin", "123"});  // 兜底，防止锁死
            saveLocked();
            std::cout << "已初始化数据文件: " << DB_FILE << std::endl;
        }
    } catch (const std::exception& e) {
        std::cerr << "\n[数据加载或保存失败] " << e.what() << std::endl;
        std::cerr << "可把 data 目录下的 stu.db 改名后重启以重建演示数据，"
                     "或用 stu.db.bak 恢复。" << std::endl;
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
    // 注意：Windows 下不能设 SO_REUSEADDR——它允许两个进程绑定同一端口，
    // 会让“端口占用自动顺延”失效。监听 socket 正常关闭后可立即重新绑定。

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons((u_short)port);

    // 指定端口被占用时，自动向后尝试最多 20 个端口，避免双击后直接退出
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
        std::cerr << "端口 " << port << "~" << (port + 19)
                  << " 均被占用。可换个端口启动，例如：student_system.exe 8100" << std::endl;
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
    std::cout << "==============================================" << std::endl;
    std::cout << " 学生信息管理系统 " << APP_VERSION << " 已启动" << std::endl;
    if (actualPort != port) std::cout << " 注意: 默认端口 " << port << " 被占用，已自动改用 " << actualPort << std::endl;
    std::cout << " 请用浏览器打开: " << url << std::endl;
    std::cout << " 默认账号: admin   密码: 123" << std::endl;
    std::cout << " 按 Ctrl+C 停止服务" << std::endl;
    std::cout << "==============================================" << std::endl;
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
