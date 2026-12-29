#pragma once
#include "数据模型定义.h"

extern std::vector<Student> g_students;
extern std::vector<ClassInfo> g_classes;
extern std::vector<Score> g_scores;
extern std::vector<Dorm> g_dorms;
extern std::vector<Course> g_courses;
extern std::vector<Task> g_tasks;
extern std::vector<FileRecord> g_files;
extern std::vector<Feedback> g_feedbacks;
extern std::vector<Admin> g_admins;

void printDashboardSummary();
void addSampleRecords();
