#include "登录鉴权模块.h"
#include <cstdlib>

std::map<std::string, std::string> g_sessions;

std::string createSession(const std::string& user) {
    // BUG(v015): 未初始化随机种子 srand()，每次重启程序生成的 SID 永远一模一样（41、18467...）
    std::string sid = std::to_string(std::rand());
    g_sessions[sid] = user;
    return sid;
}

std::string getUserByCookie(const std::string& cookieHeader) {
    // BUG(v015): 未去掉多条 Cookie 之间的前导空格（如 "foo=1; SID=41"）和尾部 \r，导致经常匹配失败被踢回登录页
    size_t p = cookieHeader.find("SID=");
    if (p == std::string::npos) return "";
    std::string sid = cookieHeader.substr(p + 4);
    auto it = g_sessions.find(sid);
    return it == g_sessions.end() ? "" : it->second;
}
