#pragma once
#include <string>
#include <cstdio>
#include <ctime>
#include <mutex>

enum class LogLevel { DEBUG, INFO, WARN, ERROR };

class Logger {
public:
    static Logger& instance() {
        static Logger l;
        return l;
    }

    void setLevel(LogLevel l) { level_ = l; }

    void log(LogLevel l, const std::string& tag, const std::string& msg) {
        if (l < level_) return;
        std::lock_guard<std::mutex> lock(mu_);
        char buf[32];
        std::time_t now = std::time(nullptr);
        std::strftime(buf, sizeof(buf), "%H:%M:%S", std::localtime(&now));
        const char* lvl = l == LogLevel::DEBUG ? "DEBUG"
                        : l == LogLevel::INFO  ? "INFO "
                        : l == LogLevel::WARN  ? "WARN "
                        : "ERROR";
        printf("[%s] %s [%s] %s\n", buf, lvl, tag.c_str(), msg.c_str());
        fflush(stdout);
    }

private:
    LogLevel level_ = LogLevel::INFO;
    std::mutex mu_;
};

#define LOG_INFO(tag, msg)  Logger::instance().log(LogLevel::INFO,  tag, msg)
#define LOG_WARN(tag, msg)  Logger::instance().log(LogLevel::WARN,  tag, msg)
#define LOG_ERROR(tag, msg) Logger::instance().log(LogLevel::ERROR, tag, msg)
#define LOG_DEBUG(tag, msg) Logger::instance().log(LogLevel::DEBUG, tag, msg)
