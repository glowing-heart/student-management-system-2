#pragma once
#include <string>

struct Student {
    int id;
    std::string name;
    std::string cls;
    int age;
};

const int MAX_STUDENTS = 50;
extern Student g_students[MAX_STUDENTS];
extern int g_count;

void addStudent();
void listStudents();
void searchStudent();
void deleteStudent();
