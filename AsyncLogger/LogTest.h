#pragma once
#ifndef ASYNC_LOGGER_H
#define ASYNC_LOGGER_H

#include <atomic>
#include <vector>
#include <memory>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <cstring>
#include <chrono>
#include <iomanip>
#include <sstream>
#include <fstream>
#include <string>
#include <cassert>
#include <cstdio>
#include <ctime>
#include <sys/syscall.h>
#include <unistd.h>
#include <functional>
#include <type_traits>
#include <utility>

namespace async_log {

    enum class LogLevel {
        TRACE,
        DEBUG,
        INFO,
        WARN,
        ERROR,
        FATAL,
        NUM_LOG_LEVELS
    };

    // 固定大小缓冲区
    class FixedBuffer {
    public:
        static constexpr size_t kBufferSize = 4 * 1024 * 1024; // 4MB

        FixedBuffer() : cur_(data_) {}

        void append(const char* data, size_t len) {
            if (avail() > len) {
                memcpy(cur_, data, len);
                cur_ += len;
            }
        }

        size_t length() const { return cur_ - data_; }
        size_t avail() const { return kBufferSize - length(); }
        void reset() { cur_ = data_; }
        const char* data() const { return data_; }
        void clear() {
            cur_ = data_;
            data_[0] = '\0';
        }

        void bzero() {
            memset(data_, 0, kBufferSize);
            cur_ = data_;
        }

    private:
        char data_[kBufferSize];
        char* cur_;
    };

    // 异步日志核心类
    class AsyncLogger {
    public:
        AsyncLogger(const std::string& basename = "log",
            size_t roll_size = 1000 * 1000 * 1000, // 1GB
            int flush_interval = 3,
            LogLevel min_level = LogLevel::INFO)
            : basename_(basename),
            roll_size_(roll_size),
            flush_interval_(flush_interval),
            min_level_(min_level),
            running_(false),
            current_buffer_(std::make_unique<FixedBuffer>()),
            next_buffer_(std::make_unique<FixedBuffer>()) {
            current_buffer_->bzero();
            next_buffer_->bzero();
        }

        ~AsyncLogger() {
            if (running_) {
                stop();
            }
        }

        // 安全的启动方法
        void start() {
            if (running_) return;

            running_.store(true, std::memory_order_relaxed);

            // 创建线程但不启动
            thread_ = std::thread([this] { threadFunc(); });

            // 等待后台线程初始化完成
            std::unique_lock<std::mutex> lock(start_mutex_);
            start_cond_.wait(lock, [this] { return thread_ready_; });
        }

        void stop() {
            if (!running_) return;

            running_.store(false, std::memory_order_relaxed);
            cond_.notify_one();

            if (thread_.joinable()) {
                thread_.join();
            }

            flushAll();
        }

        template<typename... Args>
        void log(LogLevel level, const char* file, int line, Args&&... args) {
            if (!running_ || level < min_level_) return;

            // 无锁快速路径（缓冲区未满时）
            if (current_buffer_->avail() > kMaxLogItemSize) {
                formatToBuffer(level, file, line, std::forward<Args>(args)...);
                return;
            }

            // 缓冲区满，需要切换缓冲区
            std::lock_guard<std::mutex> lock(mutex_);
            buffers_to_write_.push_back(std::move(current_buffer_));

            // 尝试复用缓冲区
            if (next_buffer_) {
                current_buffer_ = std::move(next_buffer_);
            }
            else {
                current_buffer_ = std::make_unique<FixedBuffer>();
            }

            // 格式化日志到新缓冲区
            formatToBuffer(level, file, line, std::forward<Args>(args)...);

            // 通知后台线程
            cond_.notify_one();
        }

    private:
        static constexpr size_t kMaxLogItemSize = 4096; // 单条日志最大4KB

        AsyncLogger(const AsyncLogger&) = delete;
        AsyncLogger& operator=(const AsyncLogger&) = delete;

        // 后台线程函数
        void threadFunc() {
            // 通知主线程本线程已准备好
            {
                std::lock_guard<std::mutex> lock(start_mutex_);
                thread_ready_ = true;
            }
            start_cond_.notify_one();

            LogFile output(basename_, roll_size_);
            BufferPtr new_buffer1 = std::make_unique<FixedBuffer>();
            BufferPtr new_buffer2 = std::make_unique<FixedBuffer>();
            new_buffer1->bzero();
            new_buffer2->bzero();

            BufferVector buffers_to_write;
            buffers_to_write.reserve(16);

            while (running_.load(std::memory_order_relaxed)) {
                {
                    std::unique_lock<std::mutex> lock(mutex_);
                    if (buffers_to_write_.empty()) {
                        cond_.wait_for(lock,
                            std::chrono::seconds(flush_interval_),
                            [this] {
                                return !buffers_to_write_.empty() || !running_;
                            });
                    }

                    // 将当前缓冲区加入待写入队列
                    if (current_buffer_->length() > 0) {
                        buffers_to_write_.push_back(std::move(current_buffer_));
                        current_buffer_ = std::move(new_buffer1);
                    }

                    buffers_to_write.swap(buffers_to_write_);

                    if (!next_buffer_ && new_buffer2) {
                        next_buffer_ = std::move(new_buffer2);
                    }
                }

                // 写入文件
                for (const auto& buffer : buffers_to_write) {
                    if (buffer->length() > 0) {
                        output.append(buffer->data(), buffer->length());
                    }
                }

                // 重置缓冲区（复用内存）
                if (!new_buffer1) {
                    if (!buffers_to_write.empty()) {
                        new_buffer1 = std::move(buffers_to_write.back());
                        buffers_to_write.pop_back();
                        new_buffer1->reset();
                    }
                    else {
                        new_buffer1 = std::make_unique<FixedBuffer>();
                    }
                }

                if (!new_buffer2) {
                    if (!buffers_to_write.empty()) {
                        new_buffer2 = std::move(buffers_to_write.back());
                        buffers_to_write.pop_back();
                        new_buffer2->reset();
                    }
                    else {
                        new_buffer2 = std::make_unique<FixedBuffer>();
                    }
                }

                buffers_to_write.clear();
                output.flush();
            }

            // 程序退出前刷新剩余日志
            flushAll();
            output.flush();
        }

        // 格式化日志到缓冲区
        template<typename... Args>
        void formatToBuffer(LogLevel level, const char* file, int line, Args&&... args) {
            // 添加日志头 [时间][线程ID][日志级别][文件:行号]
            formatHeader(level, file, line);

            // 处理每个参数
            (formatArg(std::forward<Args>(args)), ...);

            // 添加换行符
            current_buffer_->append("\n", 1);
        }

        // 格式化日志头
        void formatHeader(LogLevel level, const char* file, int line) {
            // 获取当前时间
            auto now = std::chrono::system_clock::now();
            auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                now.time_since_epoch()) % 1000;

            time_t t = std::chrono::system_clock::to_time_t(now);
            struct tm tm_time;
            localtime_r(&t, &tm_time);

            // 格式化时间字符串
            char time_buf[64];
            size_t len = snprintf(time_buf, sizeof(time_buf),
                "[%04d-%02d-%02d %02d:%02d:%02d.%03d]",
                tm_time.tm_year + 1900, tm_time.tm_mon + 1, tm_time.tm_mday,
                tm_time.tm_hour, tm_time.tm_min, tm_time.tm_sec,
                static_cast<int>(ms.count()));

            current_buffer_->append(time_buf, len);

            // 添加线程ID
            char tid_buf[32];
            len = snprintf(tid_buf, sizeof(tid_buf), "[%ld]",
                static_cast<long>(syscall(SYS_gettid)));
            current_buffer_->append(tid_buf, len);

            // 添加日志级别
            const char* level_str = levelToString(level);
            char level_buf[32];
            len = snprintf(level_buf, sizeof(level_buf), "[%s]", level_str);
            current_buffer_->append(level_buf, len);

            // 添加文件和行号
            char file_line_buf[256];
            len = snprintf(file_line_buf, sizeof(file_line_buf), "[%s:%d] ", file, line);
            current_buffer_->append(file_line_buf, len);
        }

        // 处理单个参数
        template<typename T>
        void formatArg(T&& arg) {
            // 类型特化处理，避免运行时类型检查
            if constexpr (std::is_arithmetic_v<std::decay_t<T>>) {
                char buf[32];
                if constexpr (std::is_integral_v<std::decay_t<T>>) {
                    snprintf(buf, sizeof(buf), "%ld", static_cast<long>(arg));
                }
                else {
                    snprintf(buf, sizeof(buf), "%.2f", static_cast<double>(arg));
                }
                current_buffer_->append(buf, strlen(buf));
            }
            else if constexpr (std::is_convertible_v<T, std::string_view>) {
                std::string_view sv = arg;
                current_buffer_->append(sv.data(), sv.size());
            }
            else {
                // 通用类型处理
                std::ostringstream os;
                os << arg;
                auto str = os.str();
                current_buffer_->append(str.data(), str.size());
            }

            // 添加分隔符
            current_buffer_->append(" ", 1);
        }

        // 将日志级别转换为字符串
        const char* levelToString(LogLevel level) {
            static const char* const level_names[] = {
                "TRACE", "DEBUG", "INFO", "WARN", "ERROR", "FATAL"
            };
            return level_names[static_cast<int>(level)];
        }

        // 刷新所有剩余日志
        void flushAll() {
            std::lock_guard<std::mutex> lock(mutex_);

            // 将当前缓冲区加入待写入队列
            if (current_buffer_ && current_buffer_->length() > 0) {
                buffers_to_write_.push_back(std::move(current_buffer_));
            }

            // 处理所有待写入缓冲区
            for (auto& buf : buffers_to_write_) {
                if (buf->length() > 0) {
                    // 在实际实现中这里应该写入文件
                    // 此处简化处理，直接输出到控制台
                    std::cout.write(buf->data(), buf->length());
                    std::cout.flush();
                }
            }
            buffers_to_write_.clear();
        }

        // 日志文件管理类
        class LogFile {
        public:
            LogFile(const std::string& basename, size_t roll_size)
                : basename_(basename), roll_size_(roll_size),
                written_bytes_(0) {
                rollFile();
            }

            void append(const char* data, size_t len) {
                if (!file_.is_open()) rollFile();

                file_.write(data, len);
                written_bytes_ += len;

                if (written_bytes_ > roll_size_) {
                    rollFile();
                }
            }

            void flush() {
                if (file_.is_open()) {
                    file_.flush();
                }
            }

        private:
            void rollFile() {
                if (file_.is_open()) {
                    file_.close();
                }

                std::string filename = getLogFileName();
                file_.open(filename, std::ios::app | std::ios::out);
                written_bytes_ = 0;

                // 设置文件缓冲区（64KB）
                if (file_.is_open()) {
                    file_.rdbuf()->pubsetbuf(io_buffer_, sizeof(io_buffer_));
                }
            }

            std::string getLogFileName() {
                std::string filename;
                filename.reserve(basename_.size() + 64);
                filename = basename_;

                char timebuf[32];
                time_t now = time(nullptr);
                struct tm tm;
                localtime_r(&now, &tm);
                strftime(timebuf, sizeof(timebuf), ".%Y%m%d-%H%M%S", &tm);
                filename += timebuf;
                filename += ".log";

                return filename;
            }

            std::string basename_;
            size_t roll_size_;
            size_t written_bytes_;
            std::ofstream file_;
            char io_buffer_[64 * 1024]; // 64KB文件IO缓冲区
        };

        using BufferPtr = std::unique_ptr<FixedBuffer>;
        using BufferVector = std::vector<BufferPtr>;

        std::atomic<bool> running_;
        bool thread_ready_ = false;
        int flush_interval_;
        std::string basename_;
        size_t roll_size_;
        LogLevel min_level_;

        // 前端缓冲区
        BufferPtr current_buffer_;
        BufferPtr next_buffer_;
        BufferVector buffers_to_write_;

        std::mutex mutex_;
        std::condition_variable cond_;

        // 线程启动同步
        std::mutex start_mutex_;
        std::condition_variable start_cond_;

        std::thread thread_;
    };

    // 日志宏接口
#define LOG_TRACE(...) \
    logger.log(async_log::LogLevel::TRACE, __FILE__, __LINE__, __VA_ARGS__)
#define LOG_DEBUG(...) \
    logger.log(async_log::LogLevel::DEBUG, __FILE__, __LINE__, __VA_ARGS__)
#define LOG_INFO(...) \
    logger.log(async_log::LogLevel::INFO, __FILE__, __LINE__, __VA_ARGS__)
#define LOG_WARN(...) \
    logger.log(async_log::LogLevel::WARN, __FILE__, __LINE__, __VA_ARGS__)
#define LOG_ERROR(...) \
    logger.log(async_log::LogLevel::ERROR, __FILE__, __LINE__, __VA_ARGS__)
#define LOG_FATAL(...) \
    logger.log(async_log::LogLevel::FATAL, __FILE__, __LINE__, __VA_ARGS__)

} // namespace async_log

#endif // ASYNC_LOGGER_H