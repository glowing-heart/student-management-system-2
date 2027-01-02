#include "文本数据库存储.h"
#include "学生管理.h"
#include <fstream>
#include <iostream>

void saveTextFile(const std::string& path) {
    // BUG(v003): 未检查文件是否打开成功，且用空格分隔字段，遇到“C++ 程序设计”等含空格课程名读取即错位
    std::ofstream ofs(path);
    ofs << g_students.size() << "\n";
    for (const auto& s : g_students) {
        ofs << s.id << " " << s.name << " " << s.cls << " " << s.age << "\n";
    }
    ofs << g_scores.size() << "\n";
    for (const auto& sc : g_scores) {
        ofs << sc.stuId << " " << sc.course << " " << sc.value << "\n";
    }
}

void loadTextFile(const std::string& path) {
    std::ifstream ifs(path);
    if (!ifs.is_open()) return;
    size_t n = 0;
    ifs >> n;
    g_students.clear();
    for (size_t i = 0; i < n; ++i) {
        Student s;
        ifs >> s.id >> s.name >> s.cls >> s.age;
        g_students.push_back(s);
    }
    size_t m = 0;
    ifs >> m;
    g_scores.clear();
    for (size_t i = 0; i < m; ++i) {
        Score sc;
        ifs >> sc.stuId >> sc.course >> sc.value;
        g_scores.push_back(sc);
    }
}
