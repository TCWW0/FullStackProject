#include "VerifyGrpcClient.h"
#include "Logger.h"
#include "ConfigMgr.h"
#include "const.h"

VerifyConnPool::VerifyConnPool()
{
	auto& cfgMgr = ConfigMgr::Inst();
	verify_host_ = cfgMgr["VerifyServer"]["Host"];
	port_ = cfgMgr["VerifyServer"]["Port"];
	std::string uri = verify_host_ + ":" + port_;
	poolsize_ = stoi(cfgMgr["VerifyServer"]["PoolSize"]);
	for (int i = 0; i < poolsize_; i++) {
		auto channel = grpc::CreateChannel(uri, grpc::InsecureChannelCredentials());
		auto stub = VarifyService::NewStub(channel);
		pool_.emplace(std::move(stub));
	}
	LOG_INFO("VerifyServerConnPool  initialization successful");
}

std::unique_ptr<VarifyService::Stub> VerifyConnPool::getVerifyStub()
{
	std::unique_lock<std::mutex> lock(mutex_);
	cond_.wait(lock, [this]() {
		if (b_stop_)return true;
		return !pool_.empty();
		});
	if (b_stop_)return nullptr;
	std::unique_ptr<VarifyService::Stub> stub = std::move(pool_.front());
	pool_.pop();
	return stub;
}

void VerifyConnPool::returnVerifyStub(std::unique_ptr<VarifyService::Stub> stub)
{
	std::lock_guard<std::mutex> lock(mutex_);
	if (b_stop_)
		return;
	pool_.push(std::move(stub));
	cond_.notify_one();
}

void VerifyConnPool::close()
{
	std::lock_guard<std::mutex> lock(mutex_);
	b_stop_ = true;
	cond_.notify_all();
	while (!pool_.empty()) {
		pool_.pop();
	}
}

VerifyConnPool::~VerifyConnPool()
{
}

VerifyGrpcClient::VerifyGrpcClient()
{
}

GetVarifyRsp VerifyGrpcClient::getVerifyCode(std::string email)
{
	ClientContext context;
	GetVarifyReq request;
	GetVarifyRsp response;

	request.set_email(email);
	auto conn = pool_.getVerifyStub();
	Defer defer([this, &conn]() {
		pool_.returnVerifyStub(std::move(conn));
	});
	auto status = conn->GetVarifyCode(&context, request, &response);
	if (!status.ok()) {
		response.set_error(ErrorCodes::RPCFailed);
		return response;
	}
	return response;
}

VerifyGrpcClient::~VerifyGrpcClient()
{
}