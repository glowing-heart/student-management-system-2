@echo off
chcp 65001 >nul
rem v001 命令行初版
echo 正在编译学生信息管理系统...
where cl >nul 2>nul
if not errorlevel 1 (
    cl /nologo /std:c++14 /utf-8 /EHsc /I头文件 /Fe:学生信息管理系统.exe 源码\程序主入口.cpp 源码\学生管理.cpp
    goto :eof
)
g++ -std=c++14 -I头文件 -o 学生信息管理系统.exe 源码\程序主入口.cpp 源码\学生管理.cpp
