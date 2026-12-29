#pragma once
#include <string>

struct AppConfig {
    int port = 8000;
    int workerThreads = 8;
    int sessionTimeoutSec = 1800;
    int socketTimeoutMs = 5000;
    std::string dataDir = "data";
    std::string logLevel = "INFO";
    bool openBrowser = true;
};

AppConfig loadConfig(const std::string& iniPath, int argc, char** argv);
