#include "学生管理.h"
#include <iostream>
#include <limits>

std::vector<Student> g_students;
std::vector<Score> g_scores;

void addStudent() {
    Student s;
    std::cout << "学号: "; std::cin >> s.id;
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    std::cout << "姓名: "; std::getline(std::cin, s.name);
    std::cout << "班级: "; std::getline(std::cin, s.cls);
    std::cout << "年龄: "; std::cin >> s.age;
    g_students.push_back(s);
}

void listStudents() {
    for (size_t i = 0; i < g_students.size(); ++i) {
        std::cout << g_students[i].id << " | " << g_students[i].name
                  << " | " << g_students[i].cls << " | " << g_students[i].age << "\n";
    }
}

void searchStudent() {
    int id; std::cout << "查询学号: "; std::cin >> id;
    for (const auto& s : g_students) {
        if (s.id == id) { std::cout << s.name << " - " << s.cls << "\n"; return; }
    }
    std::cout << "未找到\n";
}

void deleteStudent() {
    int id; std::cout << "删除学号: "; std::cin >> id;
    for (size_t i = 0; i < g_students.size(); ++i) {
        if (g_students[i].id == id) { g_students.erase(g_students.begin() + i); return; }
    }
}

void addScore() {
    Score sc;
    std::cout << "学号: "; std::cin >> sc.stuId;
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    std::cout << "课程名: "; std::getline(std::cin, sc.course);
    std::cout << "成绩: "; std::cin >> sc.value;
    g_scores.push_back(sc);
}

void listScores() {
    for (const auto& sc : g_scores) {
        std::cout << sc.stuId << " | " << sc.course << " | " << sc.value << "\n";
    }
}
