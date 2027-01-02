#include "网页服务器初版.h"
#include "内存数据仓库.h"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iostream>
#include <sstream>

// BUG(v009): 1) 忘记 #pragma comment(lib, "ws2_32.lib") 且 build.bat 没链接 ws2_32
//            2) 忘记调用 WSAStartup()
//            3) 端口直接写 addr.sin_port = port 没用 htons(port)（大小端字节序错误）
void startHttpServer(int port) {
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = static_cast<u_short>(port); // BUG: 缺少 htons!
    bind(s, (sockaddr*)&addr, sizeof(addr));
    listen(s, 5);
    std::cout << "Listening on port " << port << "\n";
    SOCKET c = accept(s, nullptr, nullptr);
    const char* resp = "HTTP/1.1 200 OK\r\n\r\n<h1>Hello Student System</h1>";
    send(c, resp, (int)strlen(resp), 0);
    closesocket(c);
    closesocket(s);
}
