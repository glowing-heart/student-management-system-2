@echo off
chcp 65001 >nul
rem v018 架构转折：改用 stu.db
echo 正在编译学生信息管理系统...
where cl >nul 2>nul
if not errorlevel 1 (
    cl /nologo /std:c++14 /utf-8 /EHsc /I头文件 /Fe:学生信息管理系统.exe 源码\程序主入口.cpp 源码\内存数据仓库.cpp 源码\通用工具函数.cpp 源码\登录鉴权模块.cpp 源码\网页界面渲染.cpp 源码\文本数据库存储.cpp 源码\网页服务器初版.cpp ws2_32.lib
    goto :eof
)
g++ -std=c++14 -I头文件 -o 学生信息管理系统.exe 源码\程序主入口.cpp 源码\内存数据仓库.cpp 源码\通用工具函数.cpp 源码\登录鉴权模块.cpp 源码\网页界面渲染.cpp 源码\文本数据库存储.cpp 源码\网页服务器初版.cpp -lws2_32
