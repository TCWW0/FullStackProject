#include "Logger.h"
#include <iostream>
#include <sstream>
#include <iomanip>
#include <chrono>
#include <thread>
#include <cstdarg>
#include <cstdio>
#include <vector>

// 十六进制转储实现
std::string Logger::hexDump(const void* data, size_t length, size_t bytesPerLine) {
    const unsigned char* bytes = static_cast<const unsigned char*>(data);
    std::ostringstream oss;
    oss << std::hex << std::setfill('0');

    for (size_t i = 0; i < length; i += bytesPerLine) {
        // 偏移量
        oss << std::setw(8) << i << "  ";

        // 十六进制
        for (size_t j = 0; j < bytesPerLine; j++) {
            if (i + j < length) {
                oss << std::setw(2) << static_cast<unsigned>(bytes[i + j]) << " ";
            }
            else {
                oss << "   ";
            }

            if (j == 7) oss << " "; // 每8字节加空格
        }

        oss << " ";

        // ASCII
        for (size_t j = 0; j < bytesPerLine; j++) {
            if (i + j < length) {
                unsigned char c = bytes[i + j];
                oss << (c >= 32 && c < 127 ? static_cast<char>(c) : '.');
            }
            else {
                oss << " ";
            }
        }

        oss << "\n";
    }

    return oss.str();
}

void Logger::log(Level level, const char* file, int line, const char* fmt, ...) {
    char contentBuf[4096];
    va_list args;
    va_start(args, fmt);
    vsnprintf(contentBuf, sizeof(contentBuf), fmt, args);
    va_end(args);

    std::ostringstream oss;
    oss << "[" << getTimeStamp() << "]";
    oss << "[TID:" << getThreadId() << "]";
    oss << "[" << levelToString(level) << "]";
    oss << "[" << file << ":" << line << "] ";
    oss << contentBuf;

    std::lock_guard<std::mutex> lock(mutex_);
    std::cout << oss.str() << std::endl;

    if (level == Level::FATAL) {
        abort();
    }
}

std::string Logger::getTimeStamp() {
    auto now = std::chrono::system_clock::now();
    auto time_t_now = std::chrono::system_clock::to_time_t(now);
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        now.time_since_epoch()) % 1000;

    std::tm tm_now;
#ifdef _WIN32
    localtime_s(&tm_now, &time_t_now);
#else
    localtime_r(&time_t_now, &tm_now);
#endif

    std::ostringstream oss;
    oss << std::put_time(&tm_now, "%Y-%m-%d %H:%M:%S");
    oss << "." << std::setw(3) << std::setfill('0') << ms.count();
    return oss.str();
}

unsigned int Logger::getThreadId() {
    static_assert(sizeof(std::thread::id) <= sizeof(unsigned int),
        "Thread ID too large");

    auto id = std::this_thread::get_id();
    return *reinterpret_cast<const unsigned int*>(&id);
}

std::string Logger::levelToString(Level level) {
    switch (level) {
    case Level::DEBUG: return "DEBUG";
    case Level::INFO:  return "INFO";
    case Level::WARN:  return "WARN";
    case Level::ERROR_: return "ERROR";
    case Level::FATAL: return "FATAL";
    default: return "UNKNOWN";
    }
}