#include "应用上下文容器.h"
#include "配置文件加载.h"
#include "HTTP协议解析.h"
#include "系统运行日志.h"
#include "网络句柄自动管理.h"
#include "业务路由分发.h"
#include "并发线程池.h"
#include "通用工具函数.h"
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <shellapi.h>
#include <atomic>
#include <cstdlib>
#include <iostream>
#include <string>
#include <thread>
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "shell32.lib")

static std::atomic<bool> g_stopRequested(false);
static SOCKET g_listenSocketForSignal = INVALID_SOCKET;

static BOOL WINAPI consoleCtrlHandler(DWORD signal) {
    if (signal == CTRL_C_EVENT || signal == CTRL_CLOSE_EVENT || signal == CTRL_BREAK_EVENT) {
        g_stopRequested.store(true);
        if (g_listenSocketForSignal != INVALID_SOCKET) {
            closesocket(g_listenSocketForSignal);
            g_listenSocketForSignal = INVALID_SOCKET;
        }
        return TRUE;
    }
    return FALSE;
}

int main(int argc, char** argv) {
    SetConsoleOutputCP(65001);
    AppConfig cfg = loadConfig("系统配置.ini", argc, argv);
    AppContext ctx(cfg);
    int basePort = cfg.port;
    bool openBrowser = cfg.openBrowser;
    int workers = cfg.workerThreads;
    int sockTimeout = cfg.socketTimeoutMs;
    LogLevel lv = LogLevel::Info;
    if (toLower(cfg.logLevel) == "debug") lv = LogLevel::Debug;
    else if (toLower(cfg.logLevel) == "warn") lv = LogLevel::Warn;
    Logger::instance().configure(cfg.dataDir + "/server.log", lv);
    Logger::instance().info(std::string("Starting Student Management System ") + APP_VERSION);
    {
        std::lock_guard<std::mutex> lk(ctx.mu);
        if (!ctx.loadOrInitLocked()) {
            std::cerr << "[错误] 数据库加载初始化失败\n";
            return 1;
        }
    }
    WsaGuard wsa;
    if (!wsa.ok()) {
        std::cerr << "[错误] Winsock2 初始化失败\n";
        return 1;
    }
    ScopedSocket serverFd;
    int boundPort = -1;
    for (int p = basePort; p < basePort + 20; ++p) {
        ScopedSocket s(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
        if (!s.valid()) break;
        u_long opt = 1;
        setsockopt(s.get(), SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = INADDR_ANY;
        addr.sin_port = htons(static_cast<u_short>(p));
        if (bind(s.get(), reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0 && listen(s.get(), 64) == 0) {
            serverFd = std::move(s);
            boundPort = p;
            break;
        }
    }
    if (!serverFd.valid()) {
        std::cerr << "[错误] 连续 20 个端口均被占用\n";
        return 1;
    }
    g_listenSocketForSignal = serverFd.get();
    SetConsoleCtrlHandler(consoleCtrlHandler, TRUE);
    ThreadPool pool(static_cast<size_t>(workers));
    Router router(ctx, pool.workerCount());
    static ThreadPool* s_poolRef = &pool;
    router.setQueueDepthProvider([]() -> size_t { return s_poolRef ? s_poolRef->pendingTasks() : 0; });
    std::string url = "http://127.0.0.1:" + std::to_string(boundPort) + "/login";
    std::cout << "学生信息管理系统 " << APP_VERSION << " 已启动: " << url << " (workers=" << pool.workerCount() << ")\n";
    if (openBrowser) ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);

    while (!g_stopRequested.load()) {
        sockaddr_in cliAddr{};
        int cliLen = sizeof(cliAddr);
        SOCKET c = accept(serverFd.get(), reinterpret_cast<sockaddr*>(&cliAddr), &cliLen);
        if (c == INVALID_SOCKET) {
            if (g_stopRequested.load()) break;
            continue;
        }
        char ipBuf[64]{};
        inet_ntop(AF_INET, &cliAddr.sin_addr, ipBuf, sizeof(ipBuf));
        std::string clientIp = ipBuf[0] ? ipBuf : "127.0.0.1";
        pool.submit([c, clientIp, &router, sockTimeout]() {
            ScopedSocket sc(c);
            HttpRequest req;
            if (readHttpRequest(sc.get(), req, sockTimeout)) {
                req.clientIp = clientIp;
                HttpResponse resp = router.dispatch(req);
                std::string raw = serializeHttpResponse(resp);
                send(sc.get(), raw.c_str(), static_cast<int>(raw.size()), 0);
            }
        });
    }
    pool.shutdown();
    {
        std::lock_guard<std::mutex> lk(ctx.mu);
        ctx.saveLocked();
    }
    std::cout << "服务已优雅停机，数据已安全落盘。\n";
    return 0;
}
