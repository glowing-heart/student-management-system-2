#include "配置文件加载.h"
#include "通用工具函数.h"
#include <cstdlib>
#include <fstream>

AppConfig loadConfig(const std::string& iniPath, int argc, char** argv) {
    AppConfig cfg;
    std::ifstream f(iniPath);
    if (f.is_open()) {
        std::string line;
        while (std::getline(f, line)) {
            line = trim(line);
            if (line.empty() || line[0] == '#' || line[0] == ';' || line[0] == '[') continue;
            size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string k = toLower(trim(line.substr(0, eq)));
            std::string v = trim(line.substr(eq + 1));
            if (k == "port") { int p = std::atoi(v.c_str()); if (p > 0 && p < 65536) cfg.port = p; }
            else if (k == "workers") { int w = std::atoi(v.c_str()); if (w >= 2 && w <= 64) cfg.workerThreads = w; }
            else if (k == "session_timeout_sec") { int s = std::atoi(v.c_str()); if (s >= 60) cfg.sessionTimeoutSec = s; }
            else if (k == "socket_timeout_ms") { int ms = std::atoi(v.c_str()); if (ms >= 500) cfg.socketTimeoutMs = ms; }
            else if (k == "data_dir" && !v.empty()) cfg.dataDir = v;
            else if (k == "log_level" && !v.empty()) cfg.logLevel = v;
            else if (k == "open_browser") cfg.openBrowser = (v == "1" || toLower(v) == "true");
        }
    }
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--no-browser") cfg.openBrowser = false;
        else if (a.rfind("--data=", 0) == 0) cfg.dataDir = a.substr(7);
        else if (a.rfind("--workers=", 0) == 0) {
            int w = std::atoi(a.substr(10).c_str());
            if (w >= 2 && w <= 64) cfg.workerThreads = w;
        } else {
            int p = std::atoi(a.c_str());
            if (p > 0 && p < 65536) cfg.port = p;
        }
    }
    return cfg;
}
