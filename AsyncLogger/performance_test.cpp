#include "PerformanceTester.h"

int main() {
    // 创建日志器（使用内存文件系统或RAM disk以获得最佳性能）
    async_log::AsyncLogger logger("perf_test", 1024 * 1024 * 1024); // 1GB滚动大小

    std::cout << "启动日志系统...\n";
    logger.start();

    // 等待日志系统完全启动
    std::this_thread::sleep_for(std::chrono::seconds(1));

    std::vector<PerformanceTester::TestResult> throughputResults;
    std::vector<PerformanceTester::TestResult> latencyResults;

    // 吞吐量测试 - 不同线程数下的性能
    const int logs_per_thread = 10000;
    const std::vector<int> thread_counts = { 1, 2, 4, 8 };

    std::cout << "\n=== 开始吞吐量测试 ===" << std::endl;
    for (int threads : thread_counts) {
        std::cout << "测试线程数: " << threads << std::endl;
        auto result = PerformanceTester::runThroughputTest(
            logger, threads, logs_per_thread);
        PerformanceTester::printResult(result, "吞吐量测试 " + std::to_string(threads) + " 线程");
        throughputResults.push_back(result);

        // 测试间暂停让系统恢复
        std::this_thread::sleep_for(std::chrono::seconds(2));
    }

    // 延迟测试
    /*std::cout << "\n=== 开始延迟测试 ===" << std::endl;
    auto latencyResult = PerformanceTester::runLatencyTest(logger, 10000);
    PerformanceTester::printResult(latencyResult, "延迟测试");
    latencyResults.push_back(latencyResult);*/

    // 内存测试
    //PerformanceTester::runMemoryTest(logger, 30);

    // 保存结果
    PerformanceTester::saveResultsToCSV(throughputResults, "throughput_results.csv");
    //PerformanceTester::saveResultsToCSV(latencyResults, "latency_results.csv");

    // 停止日志系统
    std::cout << "停止日志系统...\n";
    logger.stop();

    return 0;
}