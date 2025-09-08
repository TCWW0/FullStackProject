#include "StatusGrpcClient.h"
#include "Logger.h"
#include "ConfigMgr.h"
#include "const.h"

StatusServerConnPool::StatusServerConnPool():b_stop_(false)
{
	auto& cfgMgr = ConfigMgr::Inst();
	server_ip_ = cfgMgr["StatusServer"]["Host"];
	port_ = cfgMgr["StatusServer"]["Port"];
	poolSize_ = stoi(cfgMgr["StatusServer"]["PoolSize"]);
	std::string uri = server_ip_ + ":" + port_;
	for (int i = 0; i < poolSize_; i++) {
		auto channel = grpc::CreateChannel(uri, grpc::InsecureChannelCredentials());
		auto stub = StatusService::NewStub(channel);
		pool_.emplace(std::move(stub));
	}
	LOG_INFO("StatusServerConnPool  initialization successful");
}

std::unique_ptr<StatusService::Stub> StatusServerConnPool::getStatusStub()
{
	std::unique_lock<std::mutex> lock(mutex_);
	cond_.wait(lock, [this]() {
		if (b_stop_)return true;
		return !pool_.empty();
	});
	if (b_stop_)return nullptr;
	std::unique_ptr<StatusService::Stub> stub = std::move(pool_.front());
	pool_.pop();
	return stub;
}

void StatusServerConnPool::returnStatusStub(std::unique_ptr<StatusService::Stub> stub)
{
	std::lock_guard<std::mutex> lock(mutex_);
	if (b_stop_)
		return;
	pool_.push(std::move(stub));
	cond_.notify_one();
}

void StatusServerConnPool::close()
{
	std::lock_guard<std::mutex> lock(mutex_);
	b_stop_ = true;
	cond_.notify_all();
	while (!pool_.empty()) {
		pool_.pop();
	}
}

StatusServerConnPool::~StatusServerConnPool()
{
}

StatusGrpcClient::StatusGrpcClient()
{
	pool_ = std::make_unique<StatusServerConnPool>();
}


StatusGrpcClient::~StatusGrpcClient()
{
}

GetChatServerRsp StatusGrpcClient::GetChatServer(int uid)
{
	ClientContext context;
	GetChatServerReq request;
	GetChatServerRsp response;
	request.set_uid(uid);
	auto stub = pool_->getStatusStub();
	Defer defer([this,&stub]() {
		pool_->returnStatusStub(std::move(stub));
	});
	auto status = stub->GetChatServer(&context, request, &response);
	if (status.ok()) {
		return response;
	}
	else {
		//注意这里的status是本个服务本身的是否正确，而不是对应的服务内容是否正确
		//当服务本身出错时，对应的业务逻辑的错误码不可信，所以需要覆盖掉
		response.set_error(ErrorCodes::RPCFailed);
		return response;
	}

	return GetChatServerRsp();
}

