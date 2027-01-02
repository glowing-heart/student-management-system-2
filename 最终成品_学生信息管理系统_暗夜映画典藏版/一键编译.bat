@echo off
chcp 65001 >nul
setlocal
cd /d "%~dp0"

set "VCVARS=C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"
if not exist "%VCVARS%" set "VCVARS=C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
if not exist "%VCVARS%" set "VCVARS=C:\Program Files\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"

if not exist "%VCVARS%" (
    echo [错误] 未检测到 Visual Studio MSVC 编译环境，请确认已安装 C++ 桌面开发组件。
    exit /b 1
)

call "%VCVARS%" >nul
echo 正在使用 MSVC x64 编译「学生信息管理系统 · 暗夜映画典藏版」...
cl /nologo /std:c++14 /utf-8 /EHsc /O2 /W4 /WX main.cpp /Fe:"学生信息管理系统_典藏版.exe" ws2_32.lib shell32.lib
if errorlevel 1 (
    echo [失败] 编译未通过，请查看上方错误信息。
    exit /b 1
)

if exist main.obj del /q main.obj
echo.
echo [成功] 已生成：学生信息管理系统_典藏版.exe（零错误、零警告）
endlocal
