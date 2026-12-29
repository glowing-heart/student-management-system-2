// BUG(v006): 故意漏写 #pragma once / include guard，多文件同时包含会引发重定义隐患
#include <string>
#include <vector>

struct Student { int id; std::string name; std::string cls; };
struct ClassInfo { int id; std::string className; };
struct Score { int id; int stuId; std::string subject; double value; };
struct Dorm { int id; std::string dormName; };
struct Course { int id; std::string courseName; };
struct Task { int id; std::string taskName; };
struct FileRecord { int id; std::string title; };
struct Feedback { int id; std::string content; };
struct Admin { std::string username; std::string password; };
