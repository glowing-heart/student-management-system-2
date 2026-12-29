#include "学生管理.h"
#include <iostream>
#include <limits>

Student g_students[MAX_STUDENTS];
int g_count = 0;

void addStudent() {
    if (g_count >= MAX_STUDENTS) {
        std::cout << "人数已满!\n";
        return;
    }
    Student s;
    std::cout << "请输入学号(整数): ";
    std::cin >> s.id;
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    std::cout << "请输入姓名: ";
    std::getline(std::cin, s.name);
    std::cout << "请输入班级: ";
    std::getline(std::cin, s.cls);
    std::cout << "请输入年龄: ";
    std::cin >> s.age;
    g_students[g_count++] = s;
    std::cout << "添加成功!\n";
}

void listStudents() {
    std::cout << "=== 学生列表 ===\n";
    // BUG(v002): 越界条件写成 <= g_count，末尾多打印一条未初始化脏数据
    for (int i = 0; i <= g_count; i++) {
        std::cout << g_students[i].id << " | "
                  << g_students[i].name << " | "
                  << g_students[i].cls << " | "
                  << g_students[i].age << "\n";
    }
}

void searchStudent() {
    int target = 0;
    std::cout << "输入要查询的学号: ";
    std::cin >> target;
    for (int i = 0; i < g_count; i++) {
        if (g_students[i].id == target) {
            std::cout << "找到: " << g_students[i].name << " (" << g_students[i].cls << ")\n";
            return;
        }
    }
    std::cout << "未找到该学号\n";
}

void deleteStudent() {
    int target = 0;
    std::cout << "输入要删除的学号: ";
    std::cin >> target;
    for (int i = 0; i < g_count; i++) {
        if (g_students[i].id == target) {
            for (int j = i; j < g_count - 1; j++) g_students[j] = g_students[j + 1];
            g_count--;
            std::cout << "已删除\n";
            return;
        }
    }
    std::cout << "未找到\n";
}
