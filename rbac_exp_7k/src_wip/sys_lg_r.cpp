#include "系统运行日志.h"
#include "通用工具函数.h"
#include <fstream>
#include <iostream>

Logger& Logger::instance() {
    static Logger inst;
    return inst;
}

void Logger::configure(const std::string& logPath, LogLevel minLevel) {
    std::lock_guard<std::mutex> lk(mu_);
    logPath_ = logPath;
    minLevel_ = minLevel;
}

void Logger::log(LogLevel lv, const std::string& msg) {
    std::lock_guard<std::mutex> lk(mu_);
    if (static_cast<int>(lv) < static_cast<int>(minLevel_)) return;
    const char* tag = "INFO";
    if (lv == LogLevel::Debug) tag = "DEBUG";
    else if (lv == LogLevel::Warn) tag = "WARN";
    else if (lv == LogLevel::Error) tag = "ERROR";
    std::string line = "[" + nowDateTime() + "] [" + tag + "] " + msg;
    if (lv == LogLevel::Error) std::cerr << line << "\n";
    else std::cout << line << "\n";
    if (!logPath_.empty()) {
        std::ofstream f(logPath_, std::ios::app | std::ios::binary);
        if (f.is_open()) f << line << "\n";
    }
}
