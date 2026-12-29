#include "文本数据库存储.h"
#include "内存数据仓库.h"
#include <fstream>
#include <sstream>

// 架构转折(v018): 放弃 JSON，改用类似 INI + 竖线分隔的纯文本数据库 data/stu.db
bool saveDb(const std::string& path) {
    std::ofstream f(path);
    if (!f.is_open()) return false;
    f << "[students]\n";
    for (const auto& s : g_students) f << s.id << "|" << s.name << "|" << s.cls << "\n";
    f << "[classes]\n";
    for (const auto& c : g_classes) f << c.id << "|" << c.className << "\n";
    return true;
}

bool loadDb(const std::string& path) {
    std::ifstream f(path);
    if (!f.is_open()) return false;
    std::string line, sec;
    g_students.clear();
    g_classes.clear();
    while (std::getline(f, line)) {
        if (line.size() >= 2 && line.front() == '[' && line.back() == ']') {
            sec = line.substr(1, line.size() - 2);
            continue;
        }
        if (sec == "students") {
            std::stringstream ss(line);
            std::string idS, name, cls;
            std::getline(ss, idS, '|');
            std::getline(ss, name, '|');
            std::getline(ss, cls, '|');
            if (!idS.empty()) g_students.push_back({std::atoi(idS.c_str()), name, cls});
        }
    }
    return true;
}
