#include "学生管理.h"
#include <iostream>

int main() {
    std::cout << "=== 学生信息管理系统 v002 ===\n";
    int op = -1;
    while (op != 0) {
        std::cout << "\n1.添加  2.查看  3.查询  4.删除  0.退出\n请选择: ";
        std::cin >> op;
        switch (op) {
            case 1: addStudent(); break;
            case 2: listStudents(); break;
            case 3: searchStudent(); // BUG(v002): 漏写 break，查完学生立刻掉进删除分支!
            case 4: deleteStudent(); break;
            case 0: break;
            default: std::cout << "无效选项\n";
        }
    }
    return 0;
}
