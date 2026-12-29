#include "网页服务器初版.h"
#include "内存数据仓库.h"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iostream>
#include <cstring>
#pragma comment(lib, "ws2_32.lib")

void startHttpServer(int port) {
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return;
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons((u_short)port);
    bind(s, (sockaddr*)&addr, sizeof(addr));
    listen(s, 5);
    std::cout << "HTTP running at http://127.0.0.1:" << port << "\n";

    while (true) {
        // BUG(v010): 单线程阻塞循环，浏览器 Keep-Alive 或多标签并发请求会互相卡死
        SOCKET c = accept(s, nullptr, nullptr);
        char buf[1024]; // BUG(v010): 未清零且 recv 后没写 buf[n] = '\0'，直接构造 string 读取栈上垃圾字节
        int n = recv(c, buf, sizeof(buf), 0);
        if (n > 0) {
            std::string req(buf);
            std::string body = "<html><meta charset='utf-8'><h1>学生信息管理系统 v010</h1></html>";
            std::string resp = "HTTP/1.1 200 OK\r\nContent-Type: text/html;charset=utf-8\r\n\r\n" + body;
            send(c, resp.c_str(), (int)resp.size(), 0);
        }
        closesocket(c);
    }
}
