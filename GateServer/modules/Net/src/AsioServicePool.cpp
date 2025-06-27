#include "AsioServicePool.h"
#include "Logger.h"

//直接交由初始化列表来进行对应的io_context的初始化
AsioServicePool::AsioServicePool(std::size_t size)
	:size_(size),next_service_loc(0),pool_(size),running_(false)
{
}

//该函数需要显式调用来进行我们池子的启动
void AsioServicePool::run()
{
	if (running_.exchange(true)) {
		LOG_INFO("AsioServicePool had been started,do not start repeatedly");
		return;
	}
	//启动我们的工作线程，放到这里是合理的，应该此时我们对应的服务还没有run起来
	//等待线程启动才run，所以对应的资源不会被释放掉
	guards_.clear();
	for (int i = 0; i < size_; i++) {
		guards_.emplace_back(std::make_unique<Work>(pool_[i].get_executor()));
	}

	//只捕获对应的io_context进行对应的启动
	threads.clear();
	for (int i = 0; i < size_; i++) {
		threads.emplace_back([io = &pool_[i]]() {
			io->run();
		});
	}
}

//在这个函数中使用互斥量是安全的
// 注意：本线程池不支持 stop 后重新 run，一旦停止将彻底关闭线程和 io_context
//如果之后需要实现重启的操作，需要使用一种更加温和的操作，就比如不直接销毁线程
void AsioServicePool::stop()
{
	if (!running_.exchange(false)) {
		LOG_INFO("AsioServicePool had been stoped,do not close repeatedly");
		return;
	}
	//停止对应的哨兵，使得对应的可以被释放
	std::lock_guard<std::mutex> lock(mutex_);
	for (auto& guard : guards_) {
		guard->reset();
	}

	for (auto& service : pool_) {
		service.stop();
	}

	for (auto& thread : threads) {
		if (thread.joinable()) {
			thread.join();
		}
	}
	
}

//只返回对应的不增加引用计数的智能指针，严格生命周期管理
AsioServicePool::IOService& AsioServicePool::getService()
{
	std::lock_guard<std::mutex> lock(mutex_);
	auto& service = pool_[next_service_loc++];
	if (next_service_loc == size_)
		next_service_loc = 0;
	return service;
}

//为了保证线程安全，我们的资源释放在stop中完成，避免析构中使用互斥量的可能错误
AsioServicePool::~AsioServicePool()
{
	LOG_INFO("AsioServicePool had been closed");
}