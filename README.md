# 学生信息管理系统2

基于 C++20、Winsock2 HTTP Server 与 JSON 持久化的轻量级学生信息管理系统。

## 功能概览

- 统计展示模块：在校学生、班级信息、成绩记录、课程时段、宿舍记录、任务安排、资料记录、意见反馈
- 内置轻量级 HTTP 服务（默认端口 `8000`）：
  - `GET /` 或 `GET /login`：欢迎与数据统计面板
  - `GET /api/stat`：返回 JSON 格式统计数据
- 本地 JSON 文件（`data.json`）数据持久化

## 环境与依赖

- 操作系统：Windows（依赖 `winsock2.h` / `ws2_32.lib`）
- 编译器：支持 C++20 的 MSVC 或 MinGW-w64
- 第三方头文件：[nlohmann/json](https://github.com/nlohmann/json)（需在同目录或头文件搜索路径中提供 `json.hpp`）

## 参与贡献

欢迎所有人参与改进或上传新功能！具体提交方式请查看 [CONTRIBUTING.md](CONTRIBUTING.md)。

## 开源协议

本项目基于 [MIT License](LICENSE) 开源，你可以自由使用、修改和分发。
