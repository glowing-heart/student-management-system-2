#include "登录鉴权模块.h"
#include "内存数据仓库.h"

bool g_loggedIn = false;

bool checkLogin(const std::string& user, const std::string& pwd) {
    for (const auto& a : g_admins) {
        if (a.username == user && a.password == pwd) {
            g_loggedIn = true;
            return true;
        }
    }
    return false;
}
