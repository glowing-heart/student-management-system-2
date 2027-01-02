#include "文本数据库存储.h"
#include "数据模型定义.h"
#include <fstream>
#include <sstream>
#include <cstdlib>

static std::string cleanField(std::string s) {
    // 仍未完整转义，v020 起开始尝试过滤部分字符
    for (char& c : s) { if (c == '\r') c = ' '; }
    return s;
}

bool saveAllTables(const std::string& path) {
    // 注意: 直接打开 data/stu.db，未创建 data 目录且直接覆写原文件无临时备份
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f.is_open()) return false;
    for (const auto& m : getMetas()) {
        const Table& t = g_tables[m.key];
        f << "[" << m.key << "]\n";
        f << "#next=" << t.nextId << "\n";
        for (const auto& row : t.rows) {
            for (size_t i = 0; i < row.size(); ++i) {
                if (i) f << "|";
                f << cleanField(row[i]);
            }
            f << "\n";
        }
    }
    return true;
}

bool loadAllTables(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f.is_open()) return false;
    g_tables.clear();
    std::string line, sec;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        if (line.front() == '[' && line.back() == ']') {
            sec = line.substr(1, line.size() - 2);
            continue;
        }
        if (line.rfind("#next=", 0) == 0) {
            g_tables[sec].nextId = std::atoi(line.substr(6).c_str());
            continue;
        }
        std::vector<std::string> row;
        std::stringstream ss(line);
        std::string cell;
        while (std::getline(ss, cell, '|')) row.push_back(cell);
        if (!sec.empty() && !row.empty()) g_tables[sec].rows.push_back(row);
    }
    return true;
}
