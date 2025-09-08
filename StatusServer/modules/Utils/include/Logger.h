#pragma once
#include "Singleton.h"
#include <string>
#include <mutex>
#include <iomanip>

enum class Level {
    DEBUG,
    INFO,
    WARN,
    ERROR_,
    FATAL
};

class Logger : public Singleton<Logger> {
    friend class Singleton<Logger>;
public:
    void log(Level level, const char* file, int line, const char* fmt, ...);

    // 十六进制转储辅助函数（静态方法）
    static std::string hexDump(const void* data, size_t length, size_t bytesPerLine = 16);

private:
    Logger() = default;

    std::string getTimeStamp();
    unsigned int getThreadId();
    std::string levelToString(Level level);

    std::mutex mutex_;
};

#define DEBUG_
// 日志宏
#ifdef DEBUG_
#define LOG_DEBUG(fmt, ...) Logger::GetInstance().log(Level::DEBUG, __FILE__, __LINE__, fmt, ##__VA_ARGS__)
#else
#define LOG_DEBUG(fmt, ...) ((void)0)
#endif // DEBUG

#define LOG_INFO(fmt, ...)  Logger::GetInstance().log(Level::INFO,  __FILE__, __LINE__, fmt, ##__VA_ARGS__)
#define LOG_WARN(fmt, ...)  Logger::GetInstance().log(Level::WARN,  __FILE__, __LINE__, fmt, ##__VA_ARGS__)
#define LOG_ERROR(fmt, ...) Logger::GetInstance().log(Level::ERROR_, __FILE__, __LINE__, fmt, ##__VA_ARGS__)
#define LOG_FATAL(fmt, ...) Logger::GetInstance().log(Level::FATAL, __FILE__, __LINE__, fmt, ##__VA_ARGS__)