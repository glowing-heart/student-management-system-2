cmake_minimum_required(VERSION 3.16)
project(StudentManagementSystem_v074 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(student_system
    源码/程序主入口.cpp
    源码/数据模型定义.cpp
    源码/通用工具函数.cpp
    源码/文本数据库存储.cpp
    源码/应用上下文容器.cpp
    源码/表单数据校验.cpp
    源码/成绩统计与排名分析.cpp
    源码/网页界面渲染.cpp
    源码/HTTP协议解析.cpp
    源码/业务路由分发.cpp
    源码/并发线程池.cpp
    源码/配置文件加载.cpp
    源码/系统运行日志.cpp
    源码/SHA256密码加密.cpp
    源码/防暴力破解限流器.cpp
)
target_include_directories(student_system PRIVATE 头文件)
if(MSVC)
    target_compile_options(student_system PRIVATE /utf-8 /W4 /EHsc)
else()
    target_compile_options(student_system PRIVATE -Wall -Wextra)
endif()
if(WIN32)
    target_link_libraries(student_system PRIVATE ws2_32 shell32)
endif()
