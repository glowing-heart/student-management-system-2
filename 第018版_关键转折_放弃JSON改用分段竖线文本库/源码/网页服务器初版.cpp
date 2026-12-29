#include "网页服务器初版.h"
#include "内存数据仓库.h"
#include "通用工具函数.h"
#include "登录鉴权模块.h"
#include "网页界面渲染.h"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iostream>
#include <sstream>
#include <thread>
#pragma comment(lib, "ws2_32.lib")

static std::string getParam(const std::string& q, const std::string& key) {
    size_t p = q.find(key + "=");
    if (p == std::string::npos) return "";
    size_t e = q.find('&', p);
    return urlDecode(q.substr(p + key.size() + 1, e == std::string::npos ? std::string::npos : e - p - key.size() - 1));
}

static void handleConn(SOCKET c) {
    char buf[4096]{};
    int n = recv(c, buf, sizeof(buf) - 1, 0);
    if (n <= 0) { closesocket(c); return; }
    std::string req(buf, n), method, path;
    std::istringstream iss(req);
    iss >> method >> path;

    std::ostringstream html;
    // BUG(v014): 用 GET 明文传密码 /login?user=admin&pwd=123456，密码直接暴露在地址栏和历史记录里!
    if (path.rfind("/login", 0) == 0) {
        size_t qpos = path.find('?');
        if (qpos != std::string::npos) {
            std::string qs = path.substr(qpos + 1);
            createSession(getParam(qs, "user"));
        }
    }
    std::string curUser = getUserByCookie(req);
    if (curUser.empty()) {
        html << "<!DOCTYPE html><html><meta charset='utf-8'><body>"
             << "<h2>登录</h2><form method='get' action='/login'>"
             << "账号:<input name='user'> 密码:<input name='pwd'> <button>登录</button></form></body></html>";
    } else {
        html << "<!DOCTYPE html><html><meta charset='utf-8'><body>"
             << "<h2>欢迎使用学生信息管理系统 v014</h2>"
             << "<p>学生数: " << g_students.size() << "</p></body></html>";
    }
    std::string body = html.str();
    std::ostringstream resp;
    resp << "HTTP/1.1 200 OK\r\nContent-Type: text/html;charset=utf-8\r\nContent-Length: "
         << body.size() << "\r\nConnection: close\r\n\r\n" << body;
    std::string out = resp.str();
    send(c, out.c_str(), (int)out.size(), 0);
    closesocket(c);
}

void startHttpServer(int port) {
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return;
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    sockaddr_in addr{};
    addr.sin_family = AF_INET; addr.sin_addr.s_addr = INADDR_ANY; addr.sin_port = htons((u_short)port);
    bind(s, (sockaddr*)&addr, sizeof(addr));
    listen(s, 10);
    while (true) {
        SOCKET c = accept(s, nullptr, nullptr);
        if (c != INVALID_SOCKET) std::thread(handleConn, c).detach();
    }
}
