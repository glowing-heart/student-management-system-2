@echo off
chcp 65001 >nul
setlocal enabledelayedexpansion
cd /d "%~dp0"

where cl >nul 2>nul
if not errorlevel 1 goto build_msvc

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" (
    for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
)
if defined VSDIR if exist "!VSDIR!\VC\Auxiliary\Build\vcvars64.bat" (
    call "!VSDIR!\VC\Auxiliary\Build\vcvars64.bat" >nul
    goto build_msvc
)

where g++ >nul 2>nul
if not errorlevel 1 goto build_mingw

echo [错误] 未找到 MSVC(cl) 或 MinGW(g++)
exit /b 1

:build_msvc
echo [v074] 使用 MSVC /W4 编译...
cl /nologo /std:c++14 /utf-8 /EHsc /O2 /W4 /I头文件 /Fe:学生信息管理系统.exe 源码\程序主入口.cpp 源码\数据模型定义.cpp 源码\通用工具函数.cpp 源码\文本数据库存储.cpp 源码\应用上下文容器.cpp 源码\表单数据校验.cpp 源码\成绩统计与排名分析.cpp 源码\网页界面渲染.cpp 源码\HTTP协议解析.cpp 源码\业务路由分发.cpp 源码\并发线程池.cpp 源码\配置文件加载.cpp 源码\系统运行日志.cpp 源码\SHA256密码加密.cpp 源码\防暴力破解限流器.cpp ws2_32.lib shell32.lib
exit /b %errorlevel%

:build_mingw
echo [v074] 使用 MinGW 编译...
g++ -std=c++14 -O2 -Wall -Wextra -I头文件 -o 学生信息管理系统.exe 源码\程序主入口.cpp 源码\数据模型定义.cpp 源码\通用工具函数.cpp 源码\文本数据库存储.cpp 源码\应用上下文容器.cpp 源码\表单数据校验.cpp 源码\成绩统计与排名分析.cpp 源码\网页界面渲染.cpp 源码\HTTP协议解析.cpp 源码\业务路由分发.cpp 源码\并发线程池.cpp 源码\配置文件加载.cpp 源码\系统运行日志.cpp 源码\SHA256密码加密.cpp 源码\防暴力破解限流器.cpp -lws2_32 -lshell32
exit /b %errorlevel%
