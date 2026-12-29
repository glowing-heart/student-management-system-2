#pragma once
#include <mutex>
#include <string>

enum class LogLevel { Debug = 0, Info = 1, Warn = 2, Error = 3 };

class Logger {
public:
    static Logger& instance();
    void configure(const std::string& logPath, LogLevel minLevel);
    void log(LogLevel lv, const std::string& msg);
    void debug(const std::string& msg) { log(LogLevel::Debug, msg); }
    void info(const std::string& msg)  { log(LogLevel::Info, msg); }
    void warn(const std::string& msg)  { log(LogLevel::Warn, msg); }
    void error(const std::string& msg) { log(LogLevel::Error, msg); }

private:
    Logger() = default;
    std::mutex mu_;
    std::string logPath_ = "data/server.log";
    LogLevel minLevel_ = LogLevel::Info;
};
