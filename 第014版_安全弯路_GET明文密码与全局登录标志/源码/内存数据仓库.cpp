#include "内存数据仓库.h"
#include <iostream>

std::vector<Student> g_students;
std::vector<ClassInfo> g_classes;
std::vector<Score> g_scores;
std::vector<Dorm> g_dorms;
std::vector<Course> g_courses;
std::vector<Task> g_tasks;
std::vector<FileRecord> g_files;
std::vector<Feedback> g_feedbacks;
std::vector<Admin> g_admins;

void addSampleRecords() {
    g_admins.push_back({"admin", "123456"});
    g_students.push_back({1, "张伟", "计科2601"});
    g_classes.push_back({1, "计算机科学与技术2601"});
    g_scores.push_back({1, 1, "C++程序设计", 95.0});
}

void printDashboardSummary() {
    // BUG(v006): Windows 默认控制台为 GBK，未调用 SetConsoleOutputCP(65001) 输出 UTF-8 中文乱码
    std::cout << "学生: " << g_students.size()
              << " 班级: " << g_classes.size()
              << " 成绩: " << g_scores.size()
              << " 课程: " << g_courses.size()
              << " 宿舍: " << g_dorms.size()
              << " 任务: " << g_tasks.size()
              << " 资料: " << g_files.size()
              << " 反馈: " << g_feedbacks.size() << "\n";
}
