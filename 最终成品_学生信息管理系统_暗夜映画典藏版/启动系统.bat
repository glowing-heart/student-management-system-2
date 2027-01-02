@echo off
chcp 65001 >nul
cd /d "%~dp0"
if not exist "学生信息管理系统_典藏版.exe" (
    echo 未检测到可执行文件，正在自动编译...
    call "%~dp0一键编译.bat"
    if errorlevel 1 pause & exit /b 1
)
"学生信息管理系统_典藏版.exe" %*
