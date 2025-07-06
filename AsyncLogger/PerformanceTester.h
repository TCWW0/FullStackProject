// 性能测试工具头文件
#pragma once
#include <chrono>
#include <vector>
#include <thread>
#include <atomic>
#include <iostream>
#include <iomanip>
#include <fstream>
#include <sstream>
#include "Logger.h"

class PerformanceTester {
public:
    struct TestResult {
        size_t total_logs;
        double total_seconds;
        double logs_per_second;
        size_t memory_usage_kb;
        double average_latency_ms;
    };

    static TestResult runThroughputTest(
        async_log::AsyncLogger& logger,
        int thread_count,
        int logs_per_thread,
        int msg_length = 50
    ) {
        std::atomic<size_t> logs_completed(0);
        std::atomic<bool> running(true);
        std::vector<std::thread> threads;

        auto start = std::chrono::high_resolution_clock::now();

        // 启动日志写入线程
        for (int i = 0; i < thread_count; i++) {
            threads.emplace_back([&, i] {
                std::string message(msg_length, 'X'); // 固定长度消息
                for (int j = 0; j < logs_per_thread; j++) {
                    LOG_INFO(logger, "Thread", i, "Log", j, "Msg", message);
                    logs_completed.fetch_add(1, std::memory_order_relaxed);
                }
                });
        }

        // 等待所有线程完成
        for (auto& t : threads) {
            t.join();
        }

        auto end = std::chrono::high_resolution_clock::now();
        double seconds = std::chrono::duration<double>(end - start).count();

        return {
            static_cast<size_t>(thread_count) * logs_per_thread,
            seconds,
            logs_completed.load() / seconds,
            0, // 内存使用量将在另一个测试中测量
            0  // 延迟将在另一个测试中测量
        };
    }

    static TestResult runLatencyTest(
        async_log::AsyncLogger& logger,
        int total_logs,
        int msg_length = 50
    ) {
        std::string message(msg_length, 'X');
        std::vector<double> latencies;
        latencies.reserve(total_logs);

        auto start = std::chrono::high_resolution_clock::now();

        for (int i = 0; i < total_logs; i++) {
            auto log_start = std::chrono::high_resolution_clock::now();
            LOG_INFO(logger, "LatencyTest", i, "Msg", message);
            auto log_end = std::chrono::high_resolution_clock::now();

            double latency_ms = std::chrono::duration<double, std::milli>(
                log_end - log_start).count();
            latencies.push_back(latency_ms);
        }

        auto end = std::chrono::high_resolution_clock::now();
        double total_seconds = std::chrono::duration<double>(end - start).count();

        // 计算平均延迟
        double total_latency = 0;
        for (double latency : latencies) {
            total_latency += latency;
        }
        double avg_latency = total_latency / latencies.size();

        return {
            static_cast<size_t>(total_logs),
            total_seconds,
            total_logs / total_seconds,
            0, // 内存使用量
            avg_latency
        };
    }

    static void runMemoryTest(
        async_log::AsyncLogger& logger,
        int duration_seconds
    ) {
        std::cout << "=== 内存使用测试 ===" << std::endl;
        std::cout << "测试时长: " << duration_seconds << " 秒\n";
        std::cout << "请使用系统监控工具观察内存使用情况\n";
        std::cout << "测试期间将保持高负载日志写入...\n";

        std::atomic<bool> running(true);
        std::thread writer([&] {
            std::string message(100, 'M'); // 内存测试消息
            while (running) {
                LOG_INFO(logger, "MemoryTest", "Message", message);
                std::this_thread::sleep_for(std::chrono::microseconds(100));
            }
            });

        std::this_thread::sleep_for(std::chrono::seconds(duration_seconds));
        running = false;
        writer.join();

        std::cout << "内存测试完成\n";
    }

    static void printResult(const TestResult& result, const std::string& title) {
        std::cout << "\n=== " << title << " ===" << std::endl;
        std::cout << "总日志量: " << result.total_logs << " 条\n";
        std::cout << "总耗时: " << std::fixed << std::setprecision(3)
            << result.total_seconds << " 秒\n";
        std::cout << "吞吐量: " << std::fixed << std::setprecision(0)
            << result.logs_per_second << " 条/秒\n";

        if (result.average_latency_ms > 0) {
            std::cout << "平均延迟: " << std::fixed << std::setprecision(3)
                << result.average_latency_ms << " 毫秒\n";
        }

        if (result.memory_usage_kb > 0) {
            std::cout << "内存使用: " << result.memory_usage_kb << " KB\n";
        }

        std::cout << "===================\n";
    }

    static void saveResultsToCSV(const std::vector<TestResult>& results,
        const std::string& filename) {
        std::ofstream file(filename);
        if (!file.is_open()) {
            std::cerr << "无法打开文件: " << filename << std::endl;
            return;
        }

        file << "Threads,LogsPerThread,TotalLogs,Time(s),Throughput(logs/s),Latency(ms)\n";

        for (const auto& result : results) {
            // 从总日志量反推每个线程的日志量
            size_t logs_per_thread = result.total_logs / (result.total_logs / 10000);

            file << (result.total_logs / logs_per_thread) << ","
                << logs_per_thread << ","
                << result.total_logs << ","
                << result.total_seconds << ","
                << result.logs_per_second << ","
                << result.average_latency_ms << "\n";
        }

        std::cout << "结果已保存到: " << filename << std::endl;
    }
};