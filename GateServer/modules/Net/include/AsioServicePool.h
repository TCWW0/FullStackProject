#pragma once
#include "Singleton.h"

#include <boost/asio.hpp>
#include <vector>
#include <memory>
#include <mutex>
#include <thread>
#include <optional>
#include <atomic>

//对于这种池，我的推荐都是多段式启动，虽然说你可以在启动阶段排错
//但是这种错误能少排还是少排，直接杜绝对应的发生的可能情况
//同时，我将对应的停止操作也给抽离了出来，避免了在析构中停止的可能竞态
//同时，手动管理开启和关闭能够更好的显示声明周期，方便维护
class AsioServicePool :public Singleton< AsioServicePool>
{
	friend class Singleton< AsioServicePool>;
public:
	using IOService = boost::asio::io_context;
	using Work = boost::asio::executor_work_guard<boost::asio::io_context::executor_type>;
	using WorkPtr = std::unique_ptr<Work>;

	IOService& getService();
	void run();
	void stop();
	~AsioServicePool();

private:
	AsioServicePool(std::size_t size = 2);

	std::mutex mutex_;
	std::size_t size_;
	std::size_t next_service_loc;
	std::vector<IOService> pool_;
	std::vector<WorkPtr> guards_;
	std::vector<std::thread> threads;
	std::atomic<bool> running_;
};
