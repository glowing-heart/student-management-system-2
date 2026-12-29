#pragma once
#include <string>
extern bool g_loggedIn; // BUG(v014 安全方向错误): 全局布尔标志，一个人登录后所有电脑全部免密进入!
bool checkLogin(const std::string& user, const std::string& pwd);
