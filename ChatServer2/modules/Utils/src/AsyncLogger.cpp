#pragma once
#include <atomic>
#include <vector>
#include <memory>
#include <thread>
#include <string>
#include <fstream>
#include <ostream>
#include <ctime>
#include <mutex>
#include <condition_variable>
#include <type_traits>
#include <iostream>
#include <sstream>

namespace async_log {
	enum class LogLevel {
		TRACE,
		DEBUG,
		INFO,
		WARN,
		ERROR_,	//这个通常存在系统宏冲突，改名进行手动映射
		FATAL,
		NUM_LOG_LEVELS
	};

	//通过指针运算来加速空闲大小以及可用大小的计算
	class FixedBuffer {
	public:
		static constexpr std::size_t kBufferSize = 4 * 1024 * 1024;

		FixedBuffer() :cur_(data_) {}

		size_t length()const { return cur_ - data_; }

		size_t avail()const { return kBufferSize - length(); }

		void append(const char* data, std::size_t len) {
			if (avail() > len) {
				memcpy(cur_, data, len);
				cur_ += len;
			}
		}

		void reset() { cur_ = data_; }
		const char* data() { return data_; }

		void clear() {
			cur_ = data_;
			data_[0] = '\0';
		}

		void bzero() {
			memset(data_, 0, kBufferSize);
			cur_ = data_;
		}

	private:
		char data_[kBufferSize];	//本次缓冲区所拥有的大小，暂且固定为4M
		char* cur_;					//当前空闲的位置
	};

	class LogFile {
	public:
		LogFile(const std::string& basename, std::size_t roll_size)
			:basename_(basename), roll_size_(roll_size) {
			written_bytes_ = 0;
			rollFile();
		}

		void append(const char* data, std::size_t len) {
			if (!file_.is_open())rollFile();
			if (written_bytes_ + len > roll_size_) {
				//如果本次写入之后对应的日志文件的大小大于了对应的总大小，新开一个文件进行储存
				rollFile();
			}
			file_.write(data, len);
			written_bytes_ += len;
		}

		void flush() {
			if (file_.is_open()) {
				file_.flush();
			}
		}

	private:
		//重新初始化当前的日志文件
		void rollFile() {
			if (file_.is_open()) {
				file_.close();
			}
			std::string filename = getFilename();
			file_.open(filename, std::ios::app | std::ios::out);
			written_bytes_ = 0;

			//设置缓冲区
			if (file_.is_open()) {
				file_.rdbuf()->pubsetbuf(io_buffer_, sizeof(io_buffer_));
			}
		}

		//更具指定的前缀名和当前的时间来生成一个日志文件名
		std::string getFilename()
		{
			std::string filename;
			filename.reserve(basename_.size() + 64);	//预分配内存大小避免频繁触发扩展
			filename = basename_;

			char timebuf[32];
			time_t now = time(nullptr);
			struct tm tm;
			localtime_s(&tm, &now);
			strftime(timebuf, sizeof(timebuf), ".%Y%m%d-%H%M%S", &tm);
			filename += timebuf;
			filename += ".log";

			return filename;
		}
		std::string basename_;	//打开的文件的基础名称
		std::size_t roll_size_;	//现已写入的文件的大小
		size_t written_bytes_;	//已经写入的文件的大小
		std::ofstream file_;	//输入输出流
		char io_buffer_[64 * 1024];	//IO缓冲区
	};

	//核心异步日志类的实现
	class AsyncLogger {
	public:
		//初始化基本配置，之后考虑使用配置文件来进行对应的读取
		AsyncLogger(const std::string& basename = "log",
			std::size_t roll_size = 1000 * 1000 * 1024,		//1000M大小，可以酌情修改
			int flush_interval = 3,
			LogLevel min_level = LogLevel::INFO)
			:basename_(basename),
			roll_size_(roll_size),
			flush_interval_(flush_interval),
			min_level_(min_level),
			current_buffer_(std::make_unique<FixedBuffer>()),
			next_buffer_(std::make_unique<FixedBuffer>()),
			running_(false),
			thread_ready_(false)
		{
			current_buffer_->bzero();
			next_buffer_->bzero();
		}

		void start() {
			if (running_) return;
			running_.store(true, std::memory_order_relaxed);

			// 添加线程创建
			io_thread_ = std::thread(&AsyncLogger::threadFunc, this);

			std::unique_lock<std::mutex> lock(start_mutex_);
			start_cond_.wait(lock, [this] { return thread_ready_; });
		}

		void stop() {
			if (!running_)return;

			running_.store(false, std::memory_order_relaxed);
			cond_.notify_one();		//叫醒休眠线程并退出

			if (io_thread_.joinable()) {
				io_thread_.join();
			}

		}

		template<typename... Args>
		void log(LogLevel level, const char* file, int line, Args&&... args) {
			if (!running_ || static_cast<int>(level) < static_cast<int>(min_level_)) return;

			std::lock_guard<std::mutex> lock(mutex_);

			//缓冲区满，需要切换缓冲区
			if (current_buffer_->avail() < kMaxLogItemSize) {
				buffers_to_write_.push_back(std::move(current_buffer_));

				if (next_buffer_) {
					current_buffer_ = std::move(next_buffer_);
				}
				else {	//一般很少走到这里
					current_buffer_ = std::make_unique<FixedBuffer>();
				}

				//通知后台线程进行处理，注意这里的调用的场景
				cond_.notify_one();
			}

			formatToBuffer(level, file, line, std::forward<Args>(args)...);
		}


	private:
		AsyncLogger(const AsyncLogger&) = delete;
		AsyncLogger& operator=(const AsyncLogger&) = delete;

		//后台运行的日志线程函数
		void threadFunc() {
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

			BufferVector buffers_to_write;	//临时的交换，一次性取出全部的任务
			buffers_to_write.reserve(16);

			while (running_.load(std::memory_order_relaxed)) {
				{
					std::unique_lock<std::mutex> lock(mutex_);
					if (buffers_to_write.empty()) {
						cond_.wait_for(lock,
							std::chrono::seconds(flush_interval_),
							[this]() {
								return !buffers_to_write_.empty() || !running_;
							});
					}

					if (current_buffer_->length() > 0) {
						buffers_to_write_.push_back(std::move(current_buffer_));
						current_buffer_ = std::move(new_buffer1);
					}
					buffers_to_write.swap(buffers_to_write_);

					if (!next_buffer_ && new_buffer2) {
						next_buffer_ = std::move(new_buffer2);
					}
				}

				for (const auto& buffer : buffers_to_write) {
					if (buffer->length() > 0) {
						output.append(buffer->data(), buffer->length());
					}
				}

				//重置缓冲区，复用内存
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

			//程序退出前刷新剩余日志
			flushAll();
			output.flush();
		}

		template<typename... Args>
		void formatToBuffer(LogLevel level, const char* file, int line, Args&&... args) {
			// 添加日志头 [时间][线程ID][日志级别][文件:行号]
			formatHeader(level, file, line);

			//处理每个参数，使用折叠表达式
			(formatArg(std::forward<Args>(args)), ...);

			//每条日志单独一行
			current_buffer_->append("\n", 1);
		}

		//初始化日志头部信息
		void formatHeader(LogLevel level, const char* file, int line) {
			auto now = std::chrono::system_clock::now();
			auto since_epoch = now.time_since_epoch();
			auto secs = std::chrono::duration_cast<std::chrono::seconds>(since_epoch);
			auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(since_epoch - secs);

			time_t t = std::chrono::system_clock::to_time_t(now);
			struct tm tm_time;
			localtime_s(&tm_time, &t);

			//格式化时间字符串
			char time_buf[64];	//之后测试将这个缓冲区持久化出来的代价
			size_t len = snprintf(time_buf, sizeof(time_buf),
				"[%04d-%02d-%02d %02d:%02d:%02d.%03d]",
				tm_time.tm_year + 1900, tm_time.tm_mon + 1, tm_time.tm_mday,
				tm_time.tm_hour, tm_time.tm_min, tm_time.tm_sec,
				static_cast<int>(ms.count()));

			current_buffer_->append(time_buf, len);

			//添加线程ID
			std::ostringstream tid_ss;
			tid_ss << std::this_thread::get_id();
			std::string tid_str = tid_ss.str();

			char tid_buf[64];
			size_t tid_len = snprintf(tid_buf, sizeof(tid_buf), "[%s]", tid_str.c_str());
			current_buffer_->append(tid_buf, tid_len);

			//添加日志级别
			const char* level_str = levelToString(level);
			char level_buf[32];
			len = snprintf(level_buf, sizeof(level_buf), "[%s]", level_str);
			current_buffer_->append(level_buf, len);

			char file_line_buf[256];
			len = snprintf(file_line_buf, sizeof(file_line_buf), "[%s:%d]", file, line);
			current_buffer_->append(file_line_buf, len);
		}

		//格式化日志的每个参数
		template<typename T>
		void formatArg(T&& arg) {
			//类型特化处理，避免运行时的类型检查
			//数字类型统一为32位大小
			if constexpr (std::is_arithmetic_v<std::decay_t<T>>) {
				char buf[32];
				if constexpr (std::is_integral_v<std::decay_t<T>>) {
					snprintf(buf, sizeof(buf), "%ld", static_cast<long>(arg));
				}
				else {
					snprintf(buf, sizeof(buf), "%f", static_cast<double>(arg));
				}
				current_buffer_->append(buf, strlen(buf));
			}
			else if constexpr (std::is_convertible_v <T, std::string_view>) {
				std::string_view sv = arg;
				current_buffer_->append(sv.data(), sv.size());
			}
			else {
				//通用类型处理
				std::ostringstream os;
				os << arg;
				auto str = os.str();
				current_buffer_->append(str.data(), str.size());
			}

			//添加分割符
			current_buffer_->append(" ", 1);
		}

		// 将日志级别转换为字符串
		const char* levelToString(LogLevel level) {
			static const char* const level_names[] = {
				"TRACE", "DEBUG", "INFO", "WARN", "ERROR", "FATAL"
			};
			return level_names[static_cast<int>(level)];
		}

		void flushAll() {
			std::lock_guard<std::mutex> lock(mutex_);

			//将当前缓冲区内的数据全部压入任务队列
			if (current_buffer_ && current_buffer_->length() > 0) {
				buffers_to_write_.push_back(std::move(current_buffer_));
			}

			//将所有任务队列中的数据进行写入,TODO，实现往文件内的写入
			for (auto& buf : buffers_to_write_) {
				if (buf->length() > 0) {
					//先打印到控制台，之后持久化到文件中
					std::cout.write(buf->data(), buf->length());
					std::cout.flush();	//行缓冲的强制刷新
				}
			}
			buffers_to_write_.clear();
		}
	private:
		static constexpr std::size_t kMaxLogItemSize = 4096;	//单条日志的最大大小为4k

		using BufferPtr = std::unique_ptr<FixedBuffer>;
		using BufferVector = std::vector<BufferPtr>;

		std::atomic<bool> running_;
		bool thread_ready_ = false;
		int flush_interval_;
		std::string basename_;
		std::size_t roll_size_;
		LogLevel min_level_;

		//双缓冲实现
		BufferPtr current_buffer_;
		BufferPtr next_buffer_;
		BufferVector buffers_to_write_;

		std::mutex mutex_;
		std::condition_variable cond_;

		//专门为了工作线程启动同步添加的同步原语
		std::mutex start_mutex_;
		std::condition_variable start_cond_;

		std::thread io_thread_;
	};
}

// 日志级别宏
#define ASYNC_LOG_TRACE(logger, ...) logger.log(async_log::LogLevel::TRACE, __FILE__, __LINE__, __VA_ARGS__)
#define ASYNC_LOG_DEBUG(logger, ...) logger.log(async_log::LogLevel::DEBUG, __FILE__, __LINE__, __VA_ARGS__)
#define ASYNC_LOG_INFO(logger, ...)  logger.log(async_log::LogLevel::INFO,  __FILE__, __LINE__, __VA_ARGS__)
#define ASYNC_LOG_WARN(logger, ...)  logger.log(async_log::LogLevel::WARN,  __FILE__, __LINE__, __VA_ARGS__)
#define ASYNC_LOG_ERROR(logger, ...) logger.log(async_log::LogLevel::ERROR_, __FILE__, __LINE__, __VA_ARGS__)
#define ASYNC_LOG_FATAL(logger, ...) logger.log(async_log::LogLevel::FATAL, __FILE__, __LINE__, __VA_ARGS__)

// 检查日志级别是否启用的宏
#define LOG_IS_TRACE_ENABLED(min_level) (static_cast<int>(async_log::LogLevel::TRACE) >= static_cast<int>(min_level))
// 其他级别类似...