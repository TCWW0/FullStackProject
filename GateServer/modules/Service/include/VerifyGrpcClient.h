#pragma once

#include "message.grpc.pb.h"
#include "message.pb.h"
#include "Singleton.h"

#include <grpcpp/grpcpp.h>
#include <queue>
#include <mutex>
#include <condition_variable>
#include <memory>
#include <atomic>
#include <string>

using grpc::Channel;
using grpc::ClientContext;
using grpc::Status;
using message::GetVarifyReq;
using message::GetVarifyRsp;
using message::VarifyService;

class VerifyConnPool
{
public:
	VerifyConnPool();
	std::unique_ptr<VarifyService::Stub> getVerifyStub();
	void returnVerifyStub(std::unique_ptr<VarifyService::Stub>);
	void close();
	~VerifyConnPool();
private:
	std::atomic<bool> b_stop_;
	std::string verify_host_;
	std::string port_;
	int poolsize_;
	std::mutex mutex_;
	std::condition_variable cond_;
	std::queue<std::unique_ptr<VarifyService::Stub>> pool_;
};

class VerifyGrpcClient:public Singleton<VerifyGrpcClient>
{
	friend class Singleton<VerifyGrpcClient>;
public:
	~VerifyGrpcClient();
	GetVarifyRsp getVerifyCode(std::string email);
private:
	VerifyGrpcClient();
	VerifyConnPool pool_;
};